// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkBulk.h"
#include "BlendityLinkApplier.h"
#include "BlendityLinkSnapshot.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Crc.h"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <set>

namespace BlendityBulkWire
{
using blendity_link::Json;
using blendity_return::revision;
constexpr size_t Budget = 64u << 20;

bool Unique(const Json& J)
{
	std::set<std::string> Names;
	for (const auto& Field : J.obj)
		if (!Names.insert(Field.first).second || !Unique(Field.second)) return false;
	for (const auto& Item : J.arr)
		if (!Unique(Item)) return false;
	return true;
}

bool Number(const Json& V, uint32 Limit)
{
	return V.integer_token && V.num >= 0 && V.num <= Limit;
}

bool Append(FBlendityBulk::FJob& Job, const blendity_link::Message& M)
{
	const Json& J = M.json;
	const size_t Old = Job.Data.size();
	if (!Number(J["offset"], Job.Total) || J["offset"].num != Old ||
		!Number(J["raw"], 65536) || !J["raw"].num || J["raw"].num > Job.Total - Old ||
		J["total"].num != Job.Total || J["crc"].num != Job.Checksum) return false;
	const size_t Raw = size_t(J["raw"].num);
	if (J["codec"].str == "raw" && M.bin.size() == Raw)
		Job.Data.insert(Job.Data.end(), M.bin.begin(), M.bin.end());
	else if (J["codec"].str == "rle" && M.bin.size() < Raw && M.bin.size() % 2 == 0)
	{
		for (size_t I = 0; I < M.bin.size(); I += 2)
		{
			if (!M.bin[I] || Job.Data.size() + M.bin[I] > Old + Raw) return false;
			Job.Data.insert(Job.Data.end(), M.bin[I], M.bin[I + 1]);
		}
	}
	if (Job.Data.size() != Old + Raw) return false;
	Job.Running = FCrc::MemCrc32(Job.Data.data() + Old, int32(Raw), Job.Running);
	return Job.Data.size() != Job.Total || Job.Running == Job.Checksum;
}

Json Text(const std::string& Value)
{
	Json J;
	J.type = Json::Str;
	J.str = Value;
	return J;
}

Json Numeric(double Value)
{
	Json J;
	J.type = Json::Num;
	J.num = Value;
	J.integer_token = true;
	return J;
}
}

void FBlendityBulk::Consume(FBlendityLinkApplier& Link, const blendity_link::Message& M)
{
	using namespace BlendityBulkWire;
	const auto& J = M.json;
	const auto& Bound = Link.GetSession();
	const auto& Key = J["key"].str;
	const bool Atlas = Key == "atlas";
	const std::string Owner = Atlas ? "0" : Key.substr(FMath::Min<size_t>(7, Key.size()));
	const uint64 Rev = revision(J["rev"].str);
	if ((!Atlas && (Key.find("assets/") != 0 || !revision(Owner) || revision(Owner) > 9007199254740991ULL)) ||
		!Rev || Bound.type != Json::Obj || J["peer"].str != Bound["peer"].str ||
		J["scene"].str != Bound["scene"].str || J["session"].str != Bound["session"].str || !Unique(J)) return;

	Json Reply = Bound;
	Reply.obj.emplace_back("version", Numeric(1));
	Reply.obj.emplace_back("feature", Text(Atlas ? "atlas" : "assets"));
	Reply.obj.emplace_back("owner", Text(Owner));
	Reply.obj.emplace_back("revision", J["rev"]);
	if (!Link.Session.accepts(Reply)) return;
	uint64& Latest = Atlas ? AtlasRevision : AssetRevision;
	auto Reject = [&]() { Link.Receipt(Reply, false); };
	auto Found = Jobs.find(Key);
	const bool Replay = Atlas && Rev == Latest && !AtlasContent.empty();
	if ((!Replay && Rev <= Latest) || (Found != Jobs.end() && Rev < Found->second.Revision))
	{
		// A replay is one rejected transaction, not one receipt per chunk.
		if (J["offset"].num == 0) Reject();
		return;
	}
	if (Found != Jobs.end() && Rev > Found->second.Revision)
	{
		Jobs.erase(Found);
		Found = Jobs.end();
	}
	if (!Number(J["total"], Atlas ? Budget : 65536) || !J["total"].num || !Number(J["crc"], MAX_uint32))
	{
		Jobs.erase(Key);
		return Reject();
	}
	if (Found == Jobs.end())
	{
		size_t Total = size_t(J["total"].num);
		for (const auto& Item : Jobs) Total += Item.second.Total;
		if (Jobs.size() >= 64 || Total > Budget || J["offset"].num != 0) return Reject();
		Found = Jobs.emplace(Key, FJob{Rev, uint32(J["total"].num), uint32(J["crc"].num), 0, {}}).first;
	}
	auto& Job = Found->second;
	if (!Append(Job, M))
	{
		Jobs.erase(Found);
		return Reject();
	}
	if (Job.Data.size() < Job.Total) return;
	FBytes Data = std::move(Job.Data);
	Jobs.erase(Found);
	const auto End = std::find(Data.begin(), Data.end(), '\n');
	const size_t N = End - Data.begin();
	Json Inner;
	if (End == Data.end() || N > (1u << 20) ||
		!blendity_link::parse_json(reinterpret_cast<const char*>(Data.data()), N, Inner) || !Unique(Inner) ||
		!Link.Session.accepts(Inner) || Inner["t"].str != (Atlas ? "ll125_atlas" : "ll125_assets") ||
		Inner["feature"].str != Reply["feature"].str || Inner["owner"].str != Owner ||
		Inner["revision"].str != J["rev"].str || Inner.has("bin") || !Number(Inner["v"], 1) || !Inner["v"].num)
		return Reject();
	if (Replay && Inner["body"]["bake127"].str != AtlasContent) return Reject();
	const bool Ok = Atlas ? AtlasDelta(Link, Inner["body"], Data.data() + N + 1, Data.size() - N - 1, Replay) :
		Data.size() == N + 1 && AssetsDelta(Link, int64(revision(Owner)), Inner["body"]);
	if (Ok)
	{
		Latest = Rev;
		if (Atlas) AtlasContent = Inner["body"]["bake127"].str;
	}
	Link.Receipt(Reply, Ok);
}

namespace BlendityBulkWire
{
using FAsset = FBlendityBulk::FAsset;
using FImages = TMap<int32, TStrongObjectPtr<UTexture2D>>;
using FMid = UMaterialInstanceDynamic;

bool DecodeAsset(const Json& Entry, FAsset& Out)
{
	const auto& Hex = Entry["hex"].str;
	if (Hex.empty() || Hex.size() % 2) return false;
	auto Digit = [](char C) { return C >= '0' && C <= '9' ? C - '0' : C >= 'a' && C <= 'f' ? C - 'a' + 10 : -1; };
	for (size_t I = 0; I < Hex.size(); I += 2)
	{
		int A = Digit(Hex[I]), B = Digit(Hex[I + 1]);
		if (A < 0 || B < 0) return false;
		Out.Bytes.push_back(uint8(A * 16 + B));
	}
	Out.Kind = Entry["kind"].str;
	if (Out.Kind == "geometry")
		return blendity_link::read_glb(Out.Bytes.data(), Out.Bytes.size(), Out.Geometry);
	if (Out.Kind == "material")
		return blendity_link::parse_json(reinterpret_cast<const char*>(Out.Bytes.data()), Out.Bytes.size(), Out.Template) &&
			Unique(Out.Template) && Out.Template["channels"].type == Json::Arr;
	return Out.Kind == "texture";
}

UTexture2D* Texture(const FAsset& Asset)
{
	const char* Ptr = reinterpret_cast<const char*>(Asset.Bytes.data());
	const char* End = Ptr + Asset.Bytes.size();
	int W = 0, H = 0;
	for (int* Dimension : {&W, &H})
	{
		auto Parse = std::from_chars(Ptr, End, *Dimension);
		if (Parse.ec != std::errc{} || *Dimension < 1 || *Dimension > 8192 || Parse.ptr == End || *Parse.ptr != ' ') return nullptr;
		Ptr = Parse.ptr + 1;
	}
	if (End - Ptr != 2 + W * H * 4 || (Ptr[0] != '0' && Ptr[0] != '1') || Ptr[1] != '\n') return nullptr;
	auto* Image = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (!Image) return nullptr;
	Image->SRGB = Ptr[0] == '1';
	auto& Bytes = Image->GetPlatformData()->Mips[0].BulkData;
	auto* Pixels = static_cast<FColor*>(Bytes.Lock(LOCK_READ_WRITE));
	const uint8* RGBA = reinterpret_cast<const uint8*>(Ptr + 2);
	for (int I = 0; I < W * H; ++I, RGBA += 4)
		Pixels[I] = FColor(RGBA[0], RGBA[1], RGBA[2], RGBA[3]);
	Bytes.Unlock();
	Image->UpdateResource();
	return Image;
}

Json Object(std::initializer_list<std::pair<std::string, Json>> Fields)
{
	Json J;
	J.type = Json::Obj;
	J.obj = Fields;
	return J;
}

bool Placement(const Json& Matrix, const FTransform& Pose, uint64& Hash)
{
	if (Matrix.size() != 16 || Matrix[15].number() != 1) return false;
	Hash = 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
	for (int I = 0; I < 16; ++I)
	{
		const auto& V = Matrix[I];
		if (V.type != Json::Num || !(V.num >= -32000000 && V.num <= 32000000)) return false;
		float Sample = float(V.num);
		uint32 Bits;
		FMemory::Memcpy(&Bits, &Sample, 4);
		Hash = (Hash ^ Bits) * 1099511628211ull;
		Hash ^= Hash >> 29;
	}
	if (!Hash) Hash = 1;
	const FVector Axes[] = {FVector::RightVector, FVector::UpVector, FVector::ForwardVector};
	for (int I = 0; I < 4; ++I)
	{
		const int K = I * 4;
		const FVector V(Matrix[K+2].num, Matrix[K].num, Matrix[K+1].num);
		if (I == 3 ? !Pose.GetLocation().Equals(V * 100., .01) :
			Matrix[K+3].num != 0 || !Pose.TransformVector(Axes[I]).Equals(V, .0001)) return false;
	}
	return !Pose.ContainsNaN() && FMath::Abs(Pose.GetDeterminant()) > SMALL_NUMBER;
}
}

bool BlendityTranslateMaterial(const blendity_link::Json&, const BlendityBulkWire::FImages&,
	TStrongObjectPtr<UMaterialInstanceDynamic>&, bool*);

namespace BlendityBulkWire
{
// Resolve the template and its ordered texture IDs together. A template alone
// must never alias a different set of images on a second owner.
bool Surface(const Json& Template, const TArray<const FAsset*>& Images, TStrongObjectPtr<FMid>& Target)
{
	const auto& S = Template["ll125_surface"];
	Json Color = S["base"], Maps = Object({}), SurfaceFields = Object({{"version", S["version"]}, {"opacity", S["opacity"]}});
	if (Color.size() != 3 || !Number(S["alpha"], 2) || S["emission"].size() != 3 || S["version"].num != 1) return false;
	Color.arr.push_back(Numeric(1));
	const char* Modes[] = {"OPAQUE","MASK","BLEND"};
	auto Pbr = Object({{"baseColorFactor", Color}, {"metallicFactor", S["metallic"]}, {"roughnessFactor", S["roughness"]}});
	auto GlTF = Object({{"pbrMetallicRoughness", Pbr}, {"doubleSided", S["double_sided"]},
		{"emissiveFactor", S["emission"]}, {"alphaMode", Text(Modes[int(S["alpha"].num)])}, {"alphaCutoff", S["cutoff"]},
		{"extensions", Object({{"KHR_materials_emissive_strength", Object({{"emissiveStrength", S["emission_strength"]}})}})}});
	const char* Names[] = {"Base Map", "Emission Map", nullptr, "Normal Map", nullptr, "Metallic Map",
		"Roughness Map", "Occlusion Map", "Opacity Map"};
	FImages Local;
	int Last = -1;
	for (int32 I = 0; I < Images.Num(); ++I)
	{
		const auto& Channel = Template["channels"][I];
		if (!Number(Channel, 8) || Channel.num <= Last) return false;
		Last = int(Channel.num);
		const auto& Map = S["maps"][Last];
		if (!Names[Last] || Map["uv"].num || Map["radians"].num || Map["scale"].size() != 2 || Map["offset"].size() != 2) return false;
		for (auto Field : {"scale", "offset"})
		{
			if (!I) SurfaceFields.obj.emplace_back(Field, Map[Field]);
			else for (int J = 0; J < 2; ++J)
				if (SurfaceFields[Field][J].num != Map[Field][J].num) return false;
		}
		if (Last == 3 && S["normal_strength"].number(1) != 1) return false;
		if (Last == 3) SurfaceFields.obj.emplace_back("flip_green", Map["flip_green"]);
		auto* Image = Texture(*Images[I]);
		if (!Image || Image->SRGB != Map["srgb"].boolean()) return false;
		Local.Add(I + 1, TStrongObjectPtr<UTexture2D>(Image));
		Maps.obj.emplace_back(Names[Last], Object({{"texture", Numeric(I + 1)}, {"component", Map["component"]}}));
	}
	bool Applied = false;
	BlendityTranslateMaterial(Object({{"surface", SurfaceFields}, {"gltf", GlTF}, {"maps", Maps}}), Local, Target, &Applied);
	return Applied;
}
}

bool BlendityUneditedMaterial(UMaterialInstanceDynamic* Material);

void FBlendityBulk::InvalidateGeometry(int64 Owner)
{
	if (auto* Instance = Instances.Find(Owner)) Instance->Mesh.Reset();
	InvalidateChart(Owner);
}

void FBlendityBulk::InvalidateChart(int64 Owner)
{
	const auto* Chart = Charts.Find(Owner);
	if (!Chart) return;
	AtlasContent.clear();
	const uint64 Page = Chart->Page;
	Charts.Remove(Owner);
	for (const auto& Entry : Charts)
		if (Entry.Value.Page == Page) return;
	Pages.Remove(Page);
}

void FBlendityBulk::Restore(FBlendityLinkApplier& Link, int64 Owner)
{
	auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Owner));
	const auto* Instance = Instances.Find(Owner);
	if (!Actor || !Instance || !Actor->HasAnyFlags(RF_Transient) || Actor->ActorHasTag(TEXT("BlendityLocalOverride"))) return;
	auto* Component = Actor->GetStaticMeshComponent();
	auto* Previous = Link.AppliedMaterials.Find(Owner);
	if (!Previous) return;
	for (auto& Slot : *Previous)
	{
		auto* Existing = Cast<UMaterialInstanceDynamic>(Slot.Value.Get());
		if (!Existing || Existing != Component->GetMaterial(Slot.Key)) continue;
		for (const auto& Key : Instance->Keys)
			if (Materials.FindChecked(Key).Get() == Existing)
			{
				Slot.Value.Reset();
				if (BlendityUneditedMaterial(Existing)) Component->SetMaterial(Slot.Key, nullptr);
				break;
			}
	}
	Link.AssignMaterials(Owner);
}

bool FBlendityBulk::SameChartAttributes(const blendity_link::GlbMesh& G, const blendity_link::GlbMesh& Other)
{
	return G.uvs1 == Other.uvs1 &&
		std::equal(G.normals.begin(), G.normals.end(), Other.normals.begin(), Other.normals.end(),
			[](const auto& A, const auto& B) { return A.x == B.x && A.y == B.y && A.z == B.z; });
}

bool FBlendityBulk::Matches(const blendity_link::GlbMesh& G, const blendity_link::GlbMesh& Other)
{
	if (G.vertex_of != Other.vertex_of || G.sections != Other.sections || G.slots != Other.slots ||
		G.positions.size() != Other.positions.size() || G.uvs != Other.uvs ||
		(!G.uvs1.empty() && G.uvs1 != Other.uvs1)) return false;
	for (size_t I = 0; I < G.positions.size(); ++I)
	{
		const auto A = G.positions[I], B = Other.positions[I];
		if (!FVector(A.x,A.y,A.z).Equals(FVector(B.x,B.y,B.z), .001)) return false;
	}
	return true;
}

bool FBlendityBulk::Current(FBlendityLinkApplier& Link, int64 Owner) const
{
	const auto* Item = Instances.Find(Owner);
	auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Owner));
	return Item && Link.Meshes.Contains(Owner) && Actor && Actor->HasAnyFlags(RF_Transient) && !Actor->ActorHasTag(TEXT("BlendityLocalOverride")) &&
		Item->Mesh.IsValid() && Item->Mesh.Get() == Actor->GetStaticMeshComponent()->GetStaticMesh().Get() &&
		Item->Pose.Equals(Actor->GetActorTransform());
}

bool FBlendityBulk::AssetsDelta(FBlendityLinkApplier& Link, int64 Owner, const FJson& Body)
{
	using namespace BlendityBulkWire;
	if (Body["remove"].type != Json::Bool) return false;
	for (auto Field : {"create","material_keys","ids","retire"})
		if (Body[Field].type != Json::Arr) return false;
	auto Next = Assets;
	auto NextMaterials = Materials;
	uint64 MaxId = LastHandle;
	for (const auto& Entry : Body["create"].arr)
	{
		uint64 Id = revision(Entry["id"].str);
		auto Item = MakeShared<FAsset>();
		if (Id <= LastHandle || Next.Contains(Id) || !DecodeAsset(Entry, *Item)) return false;
		Next.Add(Id, Item);
		MaxId = FMath::Max(MaxId, Id);
	}
	FInstance New;
	const bool Remove = Body["remove"].boolean();
	auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Owner));
	auto* Component = Actor ? Actor->GetStaticMeshComponent() : nullptr;
	if (!Remove)
	{
		const auto* Existing = Link.Meshes.Find(Owner);
		if (!Actor || !Actor->HasAnyFlags(RF_Transient) || Actor->ActorHasTag(TEXT("BlendityLocalOverride")) ||
			!Existing || Link.Deforming.Contains(Owner) || Body["triggers"].type != Json::Bool) return false;
		New.Pose = Actor->GetActorTransform();
		New.Mesh = Component->GetStaticMesh().Get();
		if (!New.Mesh.IsValid() || !New.Mesh->HasAnyFlags(RF_Transient) || !Placement(Body["world"], New.Pose, New.Placement)) return false;
		for (const auto& Handle : Body["ids"].arr)
		{
			const uint64 Id = revision(Handle.str);
			if (!Next.Contains(Id)) return false;
			New.Ids.Add(Id);
		}
		if (New.Ids.Num() < 2 || Next[New.Ids[0]]->Kind != "geometry") return false;
		const auto& G = Next[New.Ids[0]]->Geometry;
		if (!Matches(G, *Existing)) return false;
		for (int32 I = 1; I < New.Ids.Num();)
		{
			const auto& Item = *Next[New.Ids[I]];
			if (Item.Kind != "material" || New.Keys.Num() >= 8) return false;
			FString Key = LexToString(New.Ids[I++]);
			TArray<const FAsset*> Images;
			for (size_t J = 0; J < Item.Template["channels"].size(); ++J)
			{
				if (!New.Ids.IsValidIndex(I) || Next[New.Ids[I]]->Kind != "texture") return false;
				Images.Add(Next[New.Ids[I]].Get());
				Key += TEXT("/") + LexToString(New.Ids[I++]);
			}
			if (Body["material_keys"][New.Keys.Num()].str != TCHAR_TO_UTF8(*Key)) return false;
			if (!NextMaterials.Contains(Key) && !Surface(Item.Template, Images, NextMaterials.FindOrAdd(Key))) return false;
			if (!BlendityUneditedMaterial(NextMaterials[Key].Get())) return false;
			New.Keys.Add(Key);
		}
		if (New.Keys.Num() != int32(Body["material_keys"].size())) return false;
		for (int Slot : Existing->slots)
			if (!New.Keys.IsValidIndex(Slot)) return false;
	}
	else if (Body["ids"].size() || Body["material_keys"].size() || Body["create"].size()) return false;

	TSet<uint64> Used;
	TSet<FString> UsedKeys;
	auto Keep = [&](const FInstance& Item)
	{
		for (auto Id : Item.Ids) Used.Add(Id);
		for (const auto& Key : Item.Keys) UsedKeys.Add(Key);
	};
	for (const auto& Pair : Instances)
		if (Pair.Key != Owner) Keep(Pair.Value);
	Keep(New);
	for (const auto& Retired : Body["retire"].arr)
	{
		uint64 Id = revision(Retired.str);
		if (Used.Contains(Id) || !Assets.Contains(Id) || !Next.Remove(Id)) return false;
	}
	if (Used.Num() != Next.Num() || Next.Num() > 16384) return false;
	size_t Bytes = 0;
	for (const auto& Pair : Next) Bytes += Pair.Value->Bytes.size();
	if (Bytes > Budget) return false;
	for (auto It = NextMaterials.CreateIterator(); It; ++It)
		if (!UsedKeys.Contains(It.Key())) It.RemoveCurrent();

	// Apply only to an empty slot or the exact material previously managed by the link.
	if (Component && Actor->HasAnyFlags(RF_Transient))
	{
		auto& Previous = Link.AppliedMaterials.FindOrAdd(Owner);
		const auto* G = Link.Meshes.Find(Owner);
		if (!Remove)
		{
			for (int I = 0; I < int(G->slots.size()); ++I)
				if (Component->OverrideMaterials.IsValidIndex(I) && Component->OverrideMaterials[I] &&
					(Component->OverrideMaterials[I] != Previous.FindRef(I).Get() ||
					 !BlendityUneditedMaterial(Cast<UMaterialInstanceDynamic>(Component->OverrideMaterials[I])))) return false;
			for (int I = 0; I < int(G->slots.size()); ++I)
			{
				auto* Mat = NextMaterials[New.Keys[G->slots[I]]].Get();
				Component->SetMaterial(I, Mat);
				Previous.Add(I, Mat);
			}
		}
		else Restore(Link, Owner);
	}
	// A move invalidates lighting, not the confirmed corner stream. Keep UV2 for a placement-only rebake.
	if (Remove || !Instances.Contains(Owner) ||
		Instances[Owner].Ids[0] != New.Ids[0]) Charts.Remove(Owner);
	if (Remove) Instances.Remove(Owner);
	else Instances.Add(Owner, MoveTemp(New));
	Assets = MoveTemp(Next);
	Materials = MoveTemp(NextMaterials);
	LastHandle = MaxId;
	return true;
}
