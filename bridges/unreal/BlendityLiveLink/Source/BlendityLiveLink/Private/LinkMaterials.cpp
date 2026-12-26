// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkSceneMaterials.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "TextureCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "BlendityLinkProtocol.h"
#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/StrongObjectPtr.h"

namespace BlenditySurface
{
using blendity_link::Json;
using FImages = TMap<int32, TStrongObjectPtr<UTexture2D>>;
using FMid = UMaterialInstanceDynamic;

static UTexture2D* LinearImage(int32 Width, int32 Height, const FColor* Pixels)
{
	auto* Image = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
	if (!Image)
		return nullptr;
	Image->SRGB = false;
	auto& Bulk = Image->GetPlatformData()->Mips[0].BulkData;
	FMemory::Memcpy(Bulk.Lock(LOCK_READ_WRITE), Pixels, int64(Width) * Height * sizeof(FColor));
	Bulk.Unlock();
	Image->UpdateResource();
	return Image;
}

// Six shared graphs at most. The instances keep their graph and its fallback images alive.
struct FGraph
{
	UMaterial* Material;

	template<class T> T* Node()
	{
		auto* Expression = NewObject<T>(Material);
		Material->GetExpressionCollection().AddExpression(Expression);
		return Expression;
	}

	template<class T> T* Binary(UMaterialExpression* Left, UMaterialExpression* Right)
	{
		auto* Op = Node<T>();
		Op->A.Expression = Left;
		Op->B.Expression = Right;
		return Op;
	}

	UMaterialExpression* Product(UMaterialExpression* Left, UMaterialExpression* Right)
	{
		return Binary<UMaterialExpressionMultiply>(Left, Right);
	}

	UMaterialExpression* Parameter(FName Name)
	{
		auto* P = Node<UMaterialExpressionVectorParameter>();
		P->ParameterName = Name;
		return P;
	}

	UMaterialExpression* Scalar(FName Name)
	{
		auto* P = Node<UMaterialExpressionScalarParameter>();
		P->ParameterName = Name;
		return P;
	}

	UMaterialExpression* XY(UMaterialExpression* V)
	{
		auto* Mask = Node<UMaterialExpressionComponentMask>();
		Mask->Input.Expression = V;
		Mask->R = Mask->G = true;
		Mask->B = Mask->A = false;
		return Mask;
	}

	UMaterialExpression* Channel(UMaterialExpression* Texture, int32 Index)
	{
		auto* Mask = Node<UMaterialExpressionComponentMask>();
		Mask->Input.Connect(5, Texture); // RGBA output of TextureSample
		Mask->R = Index == 0;
		Mask->G = Index == 1;
		Mask->B = Index == 2;
		Mask->A = Index == 3;
		return Mask;
	}

	void Build(UTexture2D* White, UTexture2D* Linear)
	{
		auto* UV = Binary<UMaterialExpressionAdd>(
			Product(Node<UMaterialExpressionTextureCoordinate>(), XY(Parameter(TEXT("Tiling")))),
			XY(Parameter(TEXT("Offset"))));
		auto Sample = [&](FName Name, bool Data)
		{
			auto* Tex = Node<UMaterialExpressionTextureSampleParameter2D>();
			Tex->ParameterName = Name;
			Tex->Texture = Data ? Linear : White;
			Tex->SamplerType = Data ? SAMPLERTYPE_LinearColor : SAMPLERTYPE_Color;
			Tex->Coordinates.Expression = UV;
			return Tex;
		};
		auto* Out = Material->GetEditorOnlyData();
		auto* Base = Sample(TEXT("BaseMap"), false);
		auto* Masks = Sample(TEXT("ORM"), true);
		Out->BaseColor.Expression = Product(Base, Parameter(TEXT("Color")));
		Out->AmbientOcclusion.Expression = Channel(Masks, 0);
		Out->Roughness.Expression = Product(Channel(Masks, 1), Scalar(TEXT("Roughness")));
		Out->Metallic.Expression = Product(Channel(Masks, 2), Scalar(TEXT("Metallic")));
		Out->EmissiveColor.Expression = Product(Sample(TEXT("EmissionMap"), false), Parameter(TEXT("Emission")));
		auto* Normal = Node<UMaterialExpressionNormalize>();
		Normal->VectorInput.Expression = Binary<UMaterialExpressionAdd>(
			Product(Sample(TEXT("NormalMap"), true), Parameter(TEXT("NormalScale"))), Parameter(TEXT("NormalBias")));
		Out->Normal.Expression = Normal;
		auto* Alpha = Product(Product(Channel(Base, 3), Channel(Masks, 3)), Scalar(TEXT("Opacity")));
		if (Material->BlendMode == BLEND_Masked)
		{
			Material->OpacityMaskClipValue = 0;
			Out->OpacityMask.Expression = Binary<UMaterialExpressionSubtract>(Alpha, Scalar(TEXT("Cutoff")));
		}
		else if (Material->BlendMode == BLEND_Translucent)
		{
			Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
			Out->Opacity.Expression = Alpha;
		}
		Material->PreEditChange(nullptr);
		Material->PostEditChange();
	}
};

static UMaterial* Parent(EBlendMode Mode, bool TwoSided, UTexture2D* White, UTexture2D* Linear)
{
	static TMap<int32, TWeakObjectPtr<UMaterial>> Parents;
	auto& Entry = Parents.FindOrAdd(int32(Mode) * 2 + int32(TwoSided));
	if (!Entry.IsValid())
	{
		auto* M = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
		M->BlendMode = Mode;
		M->TwoSided = TwoSided;
		FGraph{M}.Build(White, Linear);
		Entry = M;
	}
	return Entry.Get();
}

struct FValues
{
	TMap<FName, FLinearColor> Vectors;
	TMap<FName, float> Scalars;
	TMap<FName, TWeakObjectPtr<UTexture>> Images;
	TWeakObjectPtr<UMaterial> Graph;

	bool Edited(FMid* Instance) const
	{
		if (Instance->Parent != Graph.Get())
			return true;
		for (const auto& Pair : Vectors)
			if (Instance->K2_GetVectorParameterValue(Pair.Key) != Pair.Value)
				return true;
		for (const auto& Pair : Scalars)
			if (Instance->K2_GetScalarParameterValue(Pair.Key) != Pair.Value)
				return true;
		for (const auto& Pair : Images)
			if (Instance->K2_GetTextureParameterValue(Pair.Key) != Pair.Value.Get())
				return true;
		return false;
	}

	void Apply(FMid* Instance) const
	{
		for (const auto& Pair : Vectors)
			Instance->SetVectorParameterValue(Pair.Key, Pair.Value);
		for (const auto& Pair : Scalars)
			Instance->SetScalarParameterValue(Pair.Key, Pair.Value);
		for (const auto& Pair : Images)
			Instance->SetTextureParameterValue(Pair.Key, Pair.Value.Get());
	}
};

static uint8 Component(const FColor& Pixel, int32 Index)
{
	return Index == 0 ? Pixel.R : Index == 1 ? Pixel.G : Index == 2 ? Pixel.B : Pixel.A;
}

// Pack one plane at a time so a single source ORM image can serve several channels.
static UTexture2D* Pack(UTexture2D* const* Sources, const int32* Components, UTexture2D* Linear, UTexture2D* Previous)
{
	int32 Width = 0, Height = 0;
	TArray<FColor> Pixels;
	for (int32 I = 0; I < 4; ++I)
	{
		auto* Source = Sources[I];
		if (!Source)
			continue;
		auto* Data = Source->GetPlatformData();
		if (!Data || Data->PixelFormat != PF_B8G8R8A8 || Data->Mips.IsEmpty())
			return nullptr;
		if (!Width)
		{
			Width = Source->GetSizeX();
			Height = Source->GetSizeY();
			if (Width <= 0 || Height <= 0 || int64(Width) * Height > 4096 * 4096)
				return nullptr;
			Pixels.Init(FColor::White, Width * Height);
		}
		auto& Bulk = Data->Mips[0].BulkData;
		if (Width != Source->GetSizeX() || Height != Source->GetSizeY() ||
			Bulk.GetBulkDataSize() != int64(Pixels.Num()) * sizeof(FColor))
			return nullptr;
		const FColor* In = static_cast<const FColor*>(Bulk.LockReadOnly());
		if (In)
			for (int32 P = 0; P < Pixels.Num(); ++P)
			{
				FColor& Out = Pixels[P];
				uint8 Value = Component(In[P], Components[I]);
				if (I == 0) Out.R = Value;
				else if (I == 1) Out.G = Value;
				else if (I == 2) Out.B = Value;
				else Out.A = Value;
			}
		Bulk.Unlock();
		if (!In)
			return nullptr;
	}
	if (!Width)
		return Linear;
	if (Previous && Previous != Linear && Previous->GetSizeX() == Width && Previous->GetSizeY() == Height)
	{
		auto& Bulk = Previous->GetPlatformData()->Mips[0].BulkData;
		const void* Old = Bulk.LockReadOnly();
		bool Same = Old && !FMemory::Memcmp(Old, Pixels.GetData(), Pixels.Num() * sizeof(FColor));
		Bulk.Unlock();
		if (Same)
			return Previous;
	}
	return LinearImage(Width, Height, Pixels.GetData());
}

static bool Numbers(const Json& Array, size_t Count)
{
	if (Array.type == Json::Null)
		return true;
	if (Array.size() != Count)
		return false;
	for (const auto& V : Array.arr)
		if (V.type != Json::Num || !(V.num >= -65536 && V.num <= 65536))
			return false;
	return true;
}

static bool Unit(const Json& V)
{
	return V.type == Json::Null || (V.type == Json::Num && V.num >= 0 && V.num <= 1);
}

static TMap<TWeakObjectPtr<FMid>, FValues>& Registry()
{
	static TMap<TWeakObjectPtr<FMid>, FValues> Values;
	return Values;
}

static bool Translate(const Json& J, const FImages& Textures, TStrongObjectPtr<FMid>& Target)
{
	const auto& S = J["surface"];
	const auto& G = J["gltf"];
	const auto& P = G["pbrMetallicRoughness"];
	const auto& C = P["baseColorFactor"];
	const auto& E = G["emissiveFactor"];
	const auto& Strength = G["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"];
	const auto& Mode = G["alphaMode"];
	const auto& Scale = S["scale"];
	const auto& Offset = S["offset"];
	if (G.type != Json::Obj || P.type != Json::Obj || (J.has("maps") && J["maps"].type != Json::Obj) ||
		(G.has("doubleSided") && G["doubleSided"].type != Json::Bool) ||
		(J.has("surface") && S["version"].number() != 1) || !Numbers(Scale, 2) || !Numbers(Offset, 2) ||
		!Numbers(C, 4) || !Numbers(E, 3) || !Unit(P["roughnessFactor"]) || !Unit(P["metallicFactor"]) ||
		!Unit(G["alphaCutoff"]) || !Unit(S["opacity"]) || (S.has("flip_green") && S["flip_green"].type != Json::Bool) ||
		(G.has("alphaMode") && Mode.str != "MASK" && Mode.str != "OPAQUE" && Mode.str != "BLEND") ||
		(Strength.type != Json::Null && !(Strength.number(-1) >= 0 && Strength.num <= 65536)))
		return false;
	for (const auto& V : C.arr)
		if (!Unit(V)) return false;
	for (const auto& V : E.arr)
		if (!Unit(V)) return false;
	for (const auto& Field : S.obj)
		if (Field.first != "version" && Field.first != "scale" && Field.first != "offset" &&
			Field.first != "flip_green" && Field.first != "opacity")
			return false;

	auto& Applied = Registry();
	static uint32 Updates = 0;
	if (++Updates % 128 == 0)
		for (auto It = Applied.CreateIterator(); It; ++It)
			if (!It.Key().IsValid()) It.RemoveCurrent();
	const auto* Last = Applied.Find(Target.Get());
	// Keep the entire locally edited preview intact until explicitly rebound.
	if (Target.IsValid() && (!Last || Last->Edited(Target.Get())))
		return false;

	const char* Names[] = {"Occlusion Map", "Roughness Map", "Metallic Map", "Opacity Map",
		"Base Map", "Emission Map", "Normal Map"};
	for (const auto& Pair : J["maps"].obj)
	{
		bool Known = false;
		for (const auto* Name : Names)
			Known |= Pair.first == Name;
		if (!Known)
		{
			UE_LOG(LogTemp, Warning, TEXT("Blendity preview needs baked detail, seam or other unsupported maps"));
			if (J.has("surface")) return false;
		}
		if (Pair.second.has("scale") || Pair.second.has("offset") || Pair.second.has("rotation") ||
			Pair.second.has("uv") || Pair.second.has("flip_green"))
			return false;
	}
	UTexture2D* Sources[7] = {};
	int32 Components[7] = {};
	for (int32 I = 0; I < 7; ++I)
	{
		const auto& Map = J["maps"][Names[I]];
		if (Map.type == Json::Null)
			continue;
		double Key = Map["texture"].number();
		double Channel = Map["component"].number(0);
		if (!(Key >= 1 && Key <= MAX_int32 && Key == int32(Key)) ||
			!(Channel >= 0 && Channel <= 3 && Channel == int32(Channel)) ||
			(Map.has("component") && Map["component"].type != Json::Num))
			return false;
		const auto* Found = Textures.Find(int32(Key));
		if (!Found || !Found->IsValid() || Found->Get()->SRGB != (I == 4 || I == 5))
		{
			if (J.has("surface")) return false;
			UE_LOG(LogTemp, Warning, TEXT("Blendity legacy preview awaiting a compatible texture"));
			continue;
		}
		Sources[I] = Found->Get();
		Components[I] = int32(Channel);
	}

	auto* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	static TWeakObjectPtr<UTexture2D> Fallback;
	if (!Fallback.IsValid())
		Fallback = LinearImage(1, 1, &FColor::White);
	auto* Linear = Fallback.Get();
	if (!White || !Linear)
		return false;
	auto* Old = Last ? Cast<UTexture2D>(Last->Images.FindRef(TEXT("ORM")).Get()) : nullptr;
	auto* Packed = Pack(Sources, Components, Linear, Old);
	if (!Packed)
		return false;

	FValues Next;
	const EBlendMode Blend = Mode.str == "MASK" ? BLEND_Masked : Mode.str == "BLEND" ? BLEND_Translucent : BLEND_Opaque;
	Next.Graph = Parent(Blend, G["doubleSided"].boolean(), White, Linear);
	Next.Images.Add(TEXT("ORM"), Packed);
	Next.Images.Add(TEXT("BaseMap"), Sources[4] ? Sources[4] : White);
	Next.Images.Add(TEXT("EmissionMap"), Sources[5] ? Sources[5] : White);
	Next.Images.Add(TEXT("NormalMap"), Sources[6] ? Sources[6] : Linear);
	Next.Vectors.Add(TEXT("Color"), FLinearColor(C[0].number(1), C[1].number(1), C[2].number(1), C[3].number(1)));
	Next.Vectors.Add(TEXT("Emission"), FLinearColor(E[0].number(), E[1].number(), E[2].number()) * float(Strength.number(1)));
	float Sign = S["flip_green"].boolean() ? 1.f : -1.f;
	Next.Vectors.Add(TEXT("NormalScale"), Sources[6] ? FLinearColor(2, 2 * Sign, 2) : FLinearColor::Black);
	Next.Vectors.Add(TEXT("NormalBias"), Sources[6] ? FLinearColor(-1, -Sign, -1) : FLinearColor(0, 0, 1));
	// glTF already flipped mesh V. Conjugate the lower-left transform by v -> 1-v.
	Next.Vectors.Add(TEXT("Tiling"), FLinearColor(Scale[0].number(1), Scale[1].number(1), 0));
	Next.Vectors.Add(TEXT("Offset"), FLinearColor(Offset[0].number(), 1 - Scale[1].number(1) - Offset[1].number(), 0));
	Next.Scalars.Add(TEXT("Roughness"), P["roughnessFactor"].number(1));
	Next.Scalars.Add(TEXT("Metallic"), P["metallicFactor"].number(1));
	if (Blend != BLEND_Opaque)
		Next.Scalars.Add(TEXT("Opacity"), C[3].number(1) * S["opacity"].number(1));
	if (Blend == BLEND_Masked)
		Next.Scalars.Add(TEXT("Cutoff"), G["alphaCutoff"].number(.5));
	if (!Last || Last->Graph != Next.Graph)
	{
		auto* Instance = FMid::Create(Next.Graph.Get(), GetTransientPackage());
		if (!Instance)
			return false;
		Target.Reset(Instance);
	}
	Next.Apply(Target.Get());
	Applied.Add(Target.Get(), MoveTemp(Next));
	return true;
}
}

bool BlendityUneditedMaterial(UMaterialInstanceDynamic* Material)
{
	const auto* Last = BlenditySurface::Registry().Find(Material);
	return Last && !Last->Edited(Material);
}

bool BlendityTranslateMaterial(const blendity_link::Json& J, const BlenditySurface::FImages& Textures,
	TStrongObjectPtr<UMaterialInstanceDynamic>& Target, bool* Applied = nullptr)
{
	if (!J.has("surface") && !J.has("gltf"))
	{
		// Track legacy gray in the same registry so later glTF packets can upgrade it.
		blendity_link::Json Legacy;
		constexpr char Gray[] = R"({"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[0.8,0.8,0.8,1],"metallicFactor":0}}})";
		if (!blendity_link::parse_json(Gray, sizeof(Gray) - 1, Legacy))
			return false;
		Legacy.obj.emplace_back("maps", J["maps"]);
		return BlendityTranslateMaterial(Legacy, Textures, Target, Applied);
	}
	const bool Ok = BlenditySurface::Translate(J, Textures, Target);
	if (Applied) *Applied = Ok;
	if (!Ok)
		UE_LOG(LogTemp, Warning, TEXT("Blendity material %g kept previous preview (pending maps, unsupported surface or local edits)"), J["key"].number());
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlenditySurfaceTest, "Blendity.LiveLink.Surface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlenditySurfaceTest::RunTest(const FString&)
{
	using namespace BlenditySurface;
	const std::string Fixture = R"({
		"key":7,"surface":{"version":1,"scale":[2,3],"offset":[0.25,0.5]},
		"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[1,1,1,0.5],"roughnessFactor":0.4},
			"emissiveFactor":[1,0,0],"extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}},
			"alphaMode":"MASK"},
		"maps":{"Occlusion Map":{"texture":1,"component":2},"Metallic Map":{"texture":1},
			"Roughness Map":{"texture":1,"component":1},"Normal Map":{"texture":1}}
	})";
	blendity_link::Json Message;
	if (!blendity_link::parse_json(Fixture.data(), Fixture.size(), Message))
		return false;
	FImages Images;
	TStrongObjectPtr<UMaterialInstanceDynamic> Mid;
	TestFalse(TEXT("texture pending"), Translate(Message, Images, Mid));
	const FColor Pixel(32, 64, 192);
	Images.Add(1, TStrongObjectPtr<UTexture2D>(LinearImage(1, 1, &Pixel)));
	if (!TestTrue(TEXT("valid surface"), Translate(Message, Images, Mid)))
		return false;
	auto* Packed = Cast<UTexture2D>(Mid->K2_GetTextureParameterValue(TEXT("ORM")));
	if (!TestNotNull(TEXT("packed texture"), Packed))
		return false;
	auto& Bulk = Packed->GetPlatformData()->Mips[0].BulkData;
	const auto* Data = static_cast<const FColor*>(Bulk.LockReadOnly());
	TestTrue(TEXT("reordered ORM"), Data && *Data == FColor(192, 64, 32));
	Bulk.Unlock();
	TestTrue(TEXT("mask"), Mid->GetBlendMode() == BLEND_Masked);
	TestEqual(TEXT("alpha"), Mid->K2_GetScalarParameterValue(TEXT("Opacity")), .5f);
	TestEqual(TEXT("normal Y"), Mid->K2_GetVectorParameterValue(TEXT("NormalScale")).G, -2.f);
	TestEqual(TEXT("UV offset"), Mid->K2_GetVectorParameterValue(TEXT("Offset")).G, -2.5f);
	TestEqual(TEXT("HDR"), Mid->K2_GetVectorParameterValue(TEXT("Emission")).R, 4.f);
	auto* First = Mid.Get();
	TestTrue(TEXT("repeat"), Translate(Message, Images, Mid) && Mid.Get() == First);
	Mid->SetScalarParameterValue(TEXT("Roughness"), .8f);
	TestFalse(TEXT("local edit"), Translate(Message, Images, Mid));
	TestEqual(TEXT("override retained"), Mid->K2_GetScalarParameterValue(TEXT("Roughness")), .8f);

	TStrongObjectPtr<UMaterialInstanceDynamic> Legacy;
	blendity_link::Json Empty;
	BlendityTranslateMaterial(Empty, Images, Legacy);
	if (!TestTrue(TEXT("legacy gray"), Legacy.IsValid()))
		return false;
	constexpr char Pending[] = R"({"gltf":{"pbrMetallicRoughness":{"roughnessFactor":0.3}},
		"maps":{"Base Map":{"texture":2},"Normal Map":{"texture":3}}})";
	if (!blendity_link::parse_json(Pending, sizeof(Pending) - 1, Message))
		return false;
	TestTrue(TEXT("legacy upgrade"), Translate(Message, Images, Legacy));
	TestEqual(TEXT("roughness upgraded"), Legacy->K2_GetScalarParameterValue(TEXT("Roughness")), .3f);
	auto* Base = LinearImage(1, 1, &Pixel);
	if (!Base) return false;
	Base->SRGB = true;
	Base->UpdateResource();
	Images.Add(2, TStrongObjectPtr<UTexture2D>(Base));
	TestTrue(TEXT("legacy partial arrival"), Translate(Message, Images, Legacy));
	TestTrue(TEXT("base before normal"), Legacy->K2_GetTextureParameterValue(TEXT("BaseMap")) == Base);
	return true;
}
#endif
namespace BlenditySurface
{
// A bake uses one new directory. Neither the folder nor any package name comes from the sender.
struct FSceneAssets
{
	FString Folder;
	int32 Serial = 0;
	TMap<UTexture2D*, UTexture2D*> Images;
	TMap<UMaterial*, UMaterial*> Parents;

	template<class T> T* Create(const TCHAR* Prefix)
	{
		const FString Name = FString::Printf(TEXT("%s_%d"), Prefix, ++Serial);
		const FString Path = Folder / Name;
		if (FindPackage(nullptr, *Path) || FPackageName::DoesPackageExist(Path)) return nullptr;
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		return NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	}

	static bool Write(UObject* Asset)
	{
		UPackage* Package = Asset->GetPackage();
		FString Filename;
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		if (FPackageName::TryConvertLongPackageNameToFilename(Package->GetName(), Filename,
				FPackageName::GetAssetPackageExtension()) && !IFileManager::Get().FileExists(*Filename) &&
			UPackage::SavePackage(Package, Asset, *Filename, Args))
		{
			FAssetRegistryModule::AssetCreated(Asset);
			return true;
		}
		Asset->ClearFlags(RF_Public | RF_Standalone);
		Asset->MarkAsGarbage();
		Package->SetDirtyFlag(false);
		return false;
	}

	UTexture2D* SaveImage(UTexture2D* Source)
	{
		if (!Source) return nullptr;
		if (auto* Existing = Images.Find(Source)) return *Existing;
		if (Source->GetOuter() != GetTransientPackage()) return nullptr;
		auto* Data = Source->GetPlatformData();
		if (!Data || Data->PixelFormat != PF_B8G8R8A8 || Data->Mips.IsEmpty()) return nullptr;
		auto& Mip = Data->Mips[0];
		auto& Bulk = Mip.BulkData;
		if (Mip.SizeX <= 0 || Mip.SizeY <= 0 || Bulk.GetBulkDataSize() != int64(Mip.SizeX) * Mip.SizeY * 4)
			return nullptr;
		auto* Image = Create<UTexture2D>(TEXT("T"));
		if (!Image) return nullptr;
		const auto* Bytes = static_cast<const uint8*>(Bulk.LockReadOnly());
		if (Bytes) Image->Source.Init(Mip.SizeX, Mip.SizeY, 1, 1, TSF_BGRA8, Bytes);
		Bulk.Unlock();
		if (!Bytes)
		{
			Image->ClearFlags(RF_Public | RF_Standalone);
			Image->MarkAsGarbage();
			return nullptr;
		}
		Image->SRGB = Source->SRGB;
		Image->CompressionSettings = TC_EditorIcon;
		Image->MipGenSettings = TMGS_NoMipmaps;
		Image->NeverStream = true;
		Image->PostEditChange();
		UTexture* Pending[] = {Image};
		FTextureCompilingManager::Get().FinishCompilation(Pending);
		if (!Write(Image)) return nullptr;
		Images.Add(Source, Image);
		return Image;
	}

	bool Save(const FValues& Values, UMaterialInterface*& Out)
	{
		TMap<FName, UTexture2D*> Maps;
		for (const auto& Pair : Values.Images)
		{
			auto* Texture = SaveImage(Cast<UTexture2D>(Pair.Value.Get()));
			if (!Texture) return false;
			Maps.Add(Pair.Key, Texture);
		}
		auto* Graph = Values.Graph.Get();
		auto*& Saved = Parents.FindOrAdd(Graph);
		if (!Saved)
		{
			auto* Base = Maps.FindRef(TEXT("BaseMap"));
			auto* Linear = Maps.FindRef(TEXT("ORM"));
			if (!Graph || !Base || !Linear) return false;
			Saved = Create<UMaterial>(TEXT("M"));
			if (!Saved) return false;
			Saved->BlendMode = Graph->BlendMode;
			Saved->TwoSided = Graph->TwoSided;
			FGraph{Saved}.Build(Base, Linear);
			if (!Write(Saved)) return false;
		}
		auto* Instance = Create<UMaterialInstanceConstant>(TEXT("MI"));
		if (!Instance) return false;
		Instance->SetParentEditorOnly(Saved);
		for (const auto& Pair : Values.Vectors)
			Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Pair.Key), Pair.Value);
		for (const auto& Pair : Values.Scalars)
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Pair.Key), Pair.Value);
		for (const auto& Pair : Maps)
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(Pair.Key), Pair.Value);
		Instance->PostEditChange();
		if (!Write(Instance)) return false;
		Out = Instance;
		return true;
	}
};

bool SaveInstances(const FString& Folder, TMap<FMid*, UMaterialInterface*>& Instances, FString& Error)
{
	auto* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	if (!White)
	{
		Error = TEXT("Missing engine fallback texture.");
		return false;
	}
	FSceneAssets Assets;
	Assets.Folder = Folder;
	Assets.Images.Add(White, White);
	for (auto& Pair : Instances)
	{
		const auto* Values = Registry().Find(Pair.Key);
		if (!Values || Values->Edited(Pair.Key) || !Assets.Save(*Values, Pair.Value))
		{
			Error = TEXT("Could not save the linked material or its texture sources.");
			return false;
		}
	}
	return true;
}
}
