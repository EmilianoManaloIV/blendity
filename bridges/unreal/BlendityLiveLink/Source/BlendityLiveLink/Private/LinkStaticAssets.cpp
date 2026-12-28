// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkStaticAssets.h"
#include "LinkUntexturedCharts.h"
#include "LinkRefreshIdentity.h"

#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "BlendityLinkApplier.h"
#include "LevelUtils.h"
#include "Engine/Selection.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "MeshReductionSettings.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "NaniteSceneProxy.h"
#include "PhysicsEngine/BodySetup.h"
#include "ScopedTransaction.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshComponentLODInfo.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace BlendityStaticAssets
{
static bool Token(const FString& Value, int32 Limit = 128)
{
	if (Value.IsEmpty() || Value.Len() > Limit) return false;
	for (TCHAR C : Value)
		if (!(C >= 'a' && C <= 'z') && !(C >= 'A' && C <= 'Z') &&
			!(C >= '0' && C <= '9') && C != '_' && C != '-') return false;
	return true;
}

static bool ValidKey(const FRequest& R)
{
	TArray<FString> Parts;
	R.AssetKey.ParseIntoArray(Parts, TEXT("/"), false);
	uint64 Revision = 0;
	return Parts.Num() == 4 && Parts[0].Equals(TEXT("v1")) && Token(Parts[1]) &&
		Parts[2].Equals(TEXT("asset")) && Token(Parts[3]) && Token(R.ContentId) &&
		R.Revision.Len() <= 20 && LexTryParseString(Revision, *R.Revision) && Revision &&
		LexToString(Revision) == R.Revision;
}

static FName SlotName(const FRequest& R, int32 Index)
{
	return R.MaterialSlots.IsEmpty() ? FName(*FString::Printf(TEXT("Slot_%d"), Index)) : R.MaterialSlots[Index];
}

static int32 MaterialIndex(const FRequest& R, FName GroupName, int32 GroupIndex)
{
	if (!R.MaterialSlots.IsEmpty())
		return GroupName.IsNone() ? INDEX_NONE : R.MaterialSlots.IndexOfByKey(GroupName);
	return GroupName.IsNone() && R.Materials.IsValidIndex(GroupIndex) ? GroupIndex : INDEX_NONE;
}

static bool ValidLod(const FMeshDescription* Lod, const FRequest& R)
{
	if (!Lod || !Lod->Triangles().Num()) return false;
	const FStaticMeshConstAttributes Attributes(*Lod);
	const auto UV = Attributes.GetVertexInstanceUVs();
	if (!UV.IsValid() || UV.GetNumChannels() < (R.bGenerateMissing ? 1 : 2) ||
		!Attributes.GetPolygonGroupMaterialSlotNames().IsValid()) return false;
	const auto Names = Attributes.GetPolygonGroupMaterialSlotNames();
	TSet<int32> UsedSlots;
	for (FPolygonGroupID Group : Lod->PolygonGroups().GetElementIDs())
	{
		const int32 Slot = MaterialIndex(R, Names[Group], Group.GetValue());
		if (Slot == INDEX_NONE || UsedSlots.Contains(Slot)) return false;
		UsedSlots.Add(Slot);
	}
	for (FVertexID V : Lod->Vertices().GetElementIDs())
		if (Attributes.GetVertexPositions()[V].ContainsNaN()) return false;
	for (FVertexInstanceID V : Lod->VertexInstances().GetElementIDs())
	{
		if (UV.Get(V, 0).ContainsNaN()) return false;
		if (UV.GetNumChannels() < 2) continue;
		const FVector2f P = UV.Get(V, 1);
		if (P.ContainsNaN() || P.X < 0 || P.Y < 0 || P.X > 1 || P.Y > 1) return false;
	}
	if (UV.GetNumChannels() >= 2)
	{
		for (FTriangleID Triangle : Lod->Triangles().GetElementIDs())
		{
			const auto Corners = Lod->GetTriangleVertexInstances(Triangle);
			const FVector2f A = UV.Get(Corners[0], 1);
			const FVector2f B = UV.Get(Corners[1], 1) - A;
			const FVector2f C = UV.Get(Corners[2], 1) - A;
			if (B.X * C.Y == B.Y * C.X) return false;
		}
	}
	return true;
}

static bool Validate(const FRequest& R, FString& Error)
{
	if (!IsInGameThread() || !GEditor || GEditor->PlayWorld || !ValidKey(R) ||
		!R.Folder.StartsWith(TEXT("/Game/"), ESearchCase::CaseSensitive) ||
		!FPackageName::IsValidLongPackageName(R.Folder) || R.Folder.Contains(TEXT(".")))
		Error = TEXT("Choose a /Game subfolder and valid asset identity outside Play.");
	else if (R.Lods.IsEmpty() || R.Lods.Num() > MAX_STATIC_MESH_LODS ||
		(!R.ScreenSizes.IsEmpty() && R.ScreenSizes.Num() != R.Lods.Num()))
		Error = TEXT("Invalid LOD count or screen thresholds.");
	else if (!R.MaterialSlots.IsEmpty() && R.MaterialSlots.Num() != R.Materials.Num())
		Error = TEXT("Provide one source slot name per material.");
	else if (R.bNanite && R.Collision && R.Collision->CollisionTraceFlag == CTF_UseComplexAsSimple)
		Error = TEXT("Use simple collision before enabling Nanite to avoid fallback mesh collision.");
	if (!Error.IsEmpty()) return false;

	TSet<FName> UniqueNames;
	for (FName Slot : R.MaterialSlots)
	{
		if (Slot.IsNone() || UniqueNames.Contains(Slot))
		{
			Error = TEXT("Source material slot names must be unique and nonempty.");
			return false;
		}
		UniqueNames.Add(Slot);
	}
	for (UMaterialInterface* Material : R.Materials)
	{
		if (!IsValid(Material) || !Material->IsAsset() || Material->HasAnyFlags(RF_Transient) ||
			!FPackageName::DoesPackageExist(Material->GetOutermost()->GetName()) ||
			Material->GetPackage()->IsDirty() || !Material->GetMaterial() ||
			Material->GetMaterial()->MaterialDomain != MD_Surface ||
			(R.bNanite && (!Nanite::IsSupportedBlendMode(*Material) ||
				!Nanite::IsSupportedShadingModel(Material->GetShadingModels()))))
		{
			Error = TEXT("Provide saved materials compatible with the requested mesh mode.");
			return false;
		}
	}
	float Previous = MAX_flt;
	for (int32 I = 0; I < R.Lods.Num(); ++I)
	{
		if (!ValidLod(R.Lods[I], R))
		{
			Error = TEXT("Check triangles, source material slot names, UV0 and normalized UV2.");
			return false;
		}
		if (R.ScreenSizes.IsEmpty()) continue;
		const float Size = R.ScreenSizes[I];
		if (!(Size >= 0 && Size < Previous))
		{
			Error = TEXT("LOD screen sizes must decrease.");
			return false;
		}
		Previous = Size;
	}
	return true;
}

// A failed native unwrap can still leave a second channel filled with zeroes.
static bool BuiltCharts(const FStaticMeshLODResources& Level)
{
	const auto& Buffer = Level.VertexBuffers.StaticMeshVertexBuffer;
	if (!Level.GetNumTriangles() || Buffer.GetNumTexCoords() < 2) return false;
	const auto Indices = Level.IndexBuffer.GetArrayView();
	if (!Indices.Num() || Indices.Num() % 3 || Indices.Num() / 3 != Level.GetNumTriangles()) return false;
	for (int32 I = 0; I < Indices.Num(); I += 3)
	{
		FVector2f UV[3];
		for (int32 J = 0; J < 3; ++J)
		{
			if (Indices[I + J] >= Buffer.GetNumVertices()) return false;
			const FVector2f P = Buffer.GetVertexUV(Indices[I + J], 1);
			if (P.ContainsNaN() || P.X < 0 || P.Y < 0 || P.X > 1 || P.Y > 1) return false;
			UV[J] = P;
		}
		const FVector2f B = UV[1] - UV[0];
		const FVector2f C = UV[2] - UV[0];
		if (B.X * C.Y == B.Y * C.X) return false;
	}
	return true;
}

static FString MaterialMismatch(const UStaticMesh& Mesh, const FRequest& R)
{
	const FStaticMeshRenderData* Render = Mesh.GetRenderData();
	if (Mesh.IsCompiling() || !Render)
		return TEXT("Mesh has no completed render data.");
	if (Mesh.GetNumLODs() != R.Lods.Num())
		return FString::Printf(TEXT("Expected %d LODs, mesh reports %d."), R.Lods.Num(), Mesh.GetNumLODs());
	if (Render->LODResources.Num() != R.Lods.Num() || Mesh.GetNumSourceModels() != R.Lods.Num())
		return FString::Printf(TEXT("Expected %d authored LODs, found %d source and %d render LODs."),
			R.Lods.Num(), Mesh.GetNumSourceModels(), Render->LODResources.Num());
	if (Mesh.GetStaticMaterials().Num() != R.Materials.Num())
		return FString::Printf(TEXT("Expected %d material slots, found %d."),
			R.Materials.Num(), Mesh.GetStaticMaterials().Num());
	for (int32 Index = 0; Index < R.Materials.Num(); ++Index)
	{
		const FStaticMaterial& Slot = Mesh.GetStaticMaterials()[Index];
		const FName Name = SlotName(R, Index);
		if (Slot.MaterialInterface != R.Materials[Index] || Slot.MaterialSlotName != Name ||
			Slot.ImportedMaterialSlotName != Name)
			return FString::Printf(TEXT("Slot %d expected %s (%s), found %s imported as %s (%s)."),
				Index, *Name.ToString(), *GetPathNameSafe(R.Materials[Index]),
				*Slot.MaterialSlotName.ToString(), *Slot.ImportedMaterialSlotName.ToString(),
				*GetPathNameSafe(Slot.MaterialInterface.Get()));
	}
	const auto& Current = Mesh.GetSectionInfoMap();
	const auto& Original = Mesh.GetOriginalSectionInfoMap();
	for (int32 LOD = 0; LOD < R.Lods.Num(); ++LOD)
	{
		const auto Names = FStaticMeshConstAttributes(*R.Lods[LOD]).GetPolygonGroupMaterialSlotNames();
		const auto& Sections = Render->LODResources[LOD].Sections;
		const int32 Expected = R.Lods[LOD]->PolygonGroups().Num();
		if (Sections.Num() != Expected)
			return FString::Printf(TEXT("LOD %d expected %d sections, found %d."), LOD, Expected, Sections.Num());
		int32 Section = 0;
		for (FPolygonGroupID Group : R.Lods[LOD]->PolygonGroups().GetElementIDs())
		{
			const int32 Slot = MaterialIndex(R, Names[Group], Group.GetValue());
			const int32 CurrentSlot = Current.IsValidSection(LOD, Section) ?
				Current.Get(LOD, Section).MaterialIndex : INDEX_NONE;
			const int32 OriginalSlot = Original.IsValidSection(LOD, Section) ?
				Original.Get(LOD, Section).MaterialIndex : INDEX_NONE;
			if (Sections[Section].MaterialIndex != Slot || CurrentSlot != Slot || OriginalSlot != Slot)
				return FString::Printf(TEXT("LOD %d section %d expected slot %d, found render %d, current %d, original %d."),
					LOD, Section, Slot, Sections[Section].MaterialIndex, CurrentSlot, OriginalSlot);
			++Section;
		}
	}
	return {};
}

static void Build(UStaticMesh& Mesh, const FRequest& R, FString& Error)
{
	Mesh.InitResources();
	Mesh.SetLightingGuid();
	for (int32 I = 0; I < R.Materials.Num(); ++I)
	{
		const FName Slot = SlotName(R, I);
		Mesh.GetStaticMaterials().Add(FStaticMaterial(R.Materials[I], Slot, Slot));
	}
	Mesh.SetNumSourceModels(R.Lods.Num());
	Mesh.SetAutoComputeLODScreenSize(R.ScreenSizes.IsEmpty());
	for (int32 I = 0; I < R.Lods.Num(); ++I)
	{
		FStaticMeshSourceModel& Source = Mesh.GetSourceModel(I);
		// SetNumSourceModels seeds generated LODs with reduction from the base mesh.
		Source.ReductionSettings = FMeshReductionSettings();
		Source.ReductionSettings.BaseLODModel = I;
		if (!R.ScreenSizes.IsEmpty()) Source.ScreenSize.Default = R.ScreenSizes[I];
		FMeshDescription* Desc = Mesh.CreateMeshDescription(I, *R.Lods[I]);
		FStaticMeshAttributes Attributes(*Desc);
		auto Names = Attributes.GetPolygonGroupMaterialSlotNames();
		int32 Section = 0;
		for (FPolygonGroupID Group : Desc->PolygonGroups().GetElementIDs())
		{
			const int32 Slot = MaterialIndex(R, Names[Group], Group.GetValue());
			Names[Group] = SlotName(R, Slot);
			const FMeshSectionInfo Info(Slot);
			Mesh.GetSectionInfoMap().Set(I, Section, Info);
			Mesh.GetOriginalSectionInfoMap().Set(I, Section, Info);
			++Section;
		}
		Source.BuildSettings.bRecomputeNormals = false;
		Source.BuildSettings.bRecomputeTangents = true;
		Source.BuildSettings.bUseFullPrecisionUVs = true;
		int32 Resolution = Mesh.GetLightMapResolution();
		if (R.bGenerateMissing && !PrepareUntexturedCharts(*Desc, Resolution))
		{
			Error = FString::Printf(TEXT("LOD %d needs usable UV0 or supplied UV2 for this geometry."), I);
			return;
		}
		if (Resolution != Mesh.GetLightMapResolution()) Mesh.SetLightMapResolution(Resolution);
		Source.BuildSettings.bGenerateLightmapUVs = Attributes.GetVertexInstanceUVs().GetNumChannels() == 1;
		Source.BuildSettings.SrcLightmapIndex = 0;
		Source.BuildSettings.DstLightmapIndex = 1;
		Mesh.CommitMeshDescription(I);
	}
	Mesh.SetLightMapCoordinateIndex(1);
	Mesh.GetNaniteSettings().bEnabled = R.bNanite;
	Mesh.CreateBodySetup();
	UBodySetup* Body = Mesh.GetBodySetup();
	Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	if (R.Collision)
	{
		Body->AggGeom = R.Collision->AggGeom;
		Body->CollisionTraceFlag = R.Collision->CollisionTraceFlag;
		Body->bDoubleSidedGeometry = R.Collision->bDoubleSidedGeometry;
	}
	Body->InvalidatePhysicsData();
	TArray<FText> Problems;
	Mesh.Build(true, &Problems);
	UStaticMesh* Pending[] = {&Mesh};
	FStaticMeshCompilingManager::Get().FinishCompilation(Pending);
	int32 LOD = 0;
	if (!Problems.IsEmpty()) Error = Problems[0].ToString();
	else if (R.bNanite && !Mesh.HasValidNaniteData()) Error = TEXT("Nanite build unavailable for this mesh.");
	else if (Mesh.GetLightMapCoordinateIndex() != 1) Error = TEXT("Mesh build changed the lightmap channel.");
	else Error = MaterialMismatch(Mesh, R);
	if (Error.IsEmpty())
		for (const FStaticMeshLODResources& Level : Mesh.GetRenderData()->LODResources)
		{
			const int32 Expected = R.Lods[LOD]->Triangles().Num();
			if ((!R.bNanite && Level.GetNumTriangles() != Expected) || !BuiltCharts(Level))
			{
				Error = FString::Printf(TEXT("LOD %d failed chart validation (%d source triangles, %d built, %d UV channels)."),
					LOD, Expected, Level.GetNumTriangles(), int32(Level.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords()));
				return;
			}
			++LOD;
		}
}

static void WriteDescription(FArchive& Archive, const FMeshDescription& Description)
{
	FMeshDescription Copy(Description);
	Copy.Serialize(Archive);
}

static void WriteSimpleCollision(FArchive& Archive, const UBodySetup& Body)
{
	FKAggregateGeom Shapes = Body.AggGeom;
	FKAggregateGeom::StaticStruct()->SerializeItem(Archive, &Shapes, nullptr);
	uint8 Trace = uint8(Body.CollisionTraceFlag);
	uint8 DoubleSided = Body.bDoubleSidedGeometry;
	Archive << Trace << DoubleSided;
}

// Compare the actual payload as well as the sender's revision. A second instance
// with different collision or materials must not silently reuse the first body.
static FString Payload(const FRequest& R)
{
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	FObjectAndNameAsStringProxyArchive Archive(Writer, false);
	for (const FMeshDescription* Lod : R.Lods)
		WriteDescription(Archive, *Lod);
	auto Sizes = R.ScreenSizes;
	Archive << Sizes;
	if (!R.MaterialSlots.IsEmpty())
	{
		auto Names = R.MaterialSlots;
		Archive << Names;
	}
	if (R.Collision) WriteSimpleCollision(Archive, *R.Collision);
	Bytes.Add(R.bGenerateMissing);
	Bytes.Add(R.bNanite);
	FString Stamp = R.AssetKey + TEXT(":") + R.Revision + TEXT(":") + R.ContentId;
	for (const UMaterialInterface* Material : R.Materials)
		Stamp += TEXT(":") + Material->GetPathName();
	return Stamp + TEXT(":") + FMD5::HashBytes(Bytes.GetData(), Bytes.Num());
}

static void WriteSectionMap(FArchive& Archive, const FMeshSectionInfoMap& Sections)
{
	TArray<uint32> Keys;
	Sections.Map.GetKeys(Keys);
	Keys.Sort();
	Archive << Keys;
	for (const uint32 Key : Keys)
	{
		FMeshSectionInfo Info = Sections.Map.FindChecked(Key);
		FMeshSectionInfo::StaticStruct()->SerializeItem(Archive, &Info, nullptr);
	}
}

// The source stamp alone cannot distinguish a saved local edit from the original
// build. Fingerprint the native source state, excluding generated render/cook caches.
static FString NativeFingerprint(UStaticMesh& Mesh)
{
	const UBodySetup* Body = Mesh.GetBodySetup();
	if (!Body || !Mesh.GetNumSourceModels()) return {};

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes, true);
	FObjectAndNameAsStringProxyArchive Archive(Writer, false);
	int32 Count = Mesh.GetNumSourceModels();
	int32 LightmapCoordinate = Mesh.GetLightMapCoordinateIndex();
	int32 LightmapResolution = Mesh.GetLightMapResolution();
	bool AutoScreenSize = Mesh.GetAutoComputeLODScreenSize();
	bool CustomCollision = Mesh.GetCustomizedCollision();
	Archive << Count << LightmapCoordinate << LightmapResolution << AutoScreenSize << CustomCollision;
	auto Nanite = Mesh.GetNaniteSettings();
	FMeshNaniteSettings::StaticStruct()->SerializeItem(Archive, &Nanite, nullptr);
	for (int32 LOD = 0; LOD < Count; ++LOD)
	{
		const FMeshDescription* Description = Mesh.GetMeshDescription(LOD);
		if (!Description) return {};
		WriteDescription(Archive, *Description);
		const FStaticMeshSourceModel& Model = Mesh.GetSourceModel(LOD);
		auto BuildSettings = Model.BuildSettings;
		auto ReductionSettings = Model.ReductionSettings;
		auto ScreenSize = Model.ScreenSize;
		FMeshBuildSettings::StaticStruct()->SerializeItem(Archive, &BuildSettings, nullptr);
		FMeshReductionSettings::StaticStruct()->SerializeItem(Archive, &ReductionSettings, nullptr);
		FPerPlatformFloat::StaticStruct()->SerializeItem(Archive, &ScreenSize, nullptr);
	}
	WriteSectionMap(Archive, Mesh.GetSectionInfoMap());
	WriteSectionMap(Archive, Mesh.GetOriginalSectionInfoMap());
	WriteSimpleCollision(Archive, *Body);
	FBodyInstance Settings;
	Settings.CopyBodyInstancePropertiesFrom(&Body->DefaultInstance);
	FBodyInstance::StaticStruct()->SerializeItem(Archive, &Settings, nullptr);
	auto Slope = Body->WalkableSlopeOverride;
	FWalkableSlopeOverride::StaticStruct()->SerializeItem(Archive, &Slope, nullptr);
	FString PhysicalMaterial = GetPathNameSafe(Body->PhysMaterial.Get());
	Archive << PhysicalMaterial;
	return Archive.IsError() ? FString() : FMD5::HashBytes(Bytes.GetData(), Bytes.Num());
}

static constexpr const TCHAR* NativeTag = TEXT("BlendityStaticAssetNativeV1");

bool MatchesSavedNativeState(UStaticMesh& Mesh)
{
	const FString Stored = Mesh.GetPackage()->GetMetaData().GetValue(&Mesh, NativeTag);
	return !Stored.IsEmpty() && Stored.Equals(NativeFingerprint(Mesh));
}

// Never adopt preexisting package metadata as refresh authority. Remember only
// bytes we actually wrote during this editor session, including shared revisions.
static TMap<TWeakObjectPtr<UStaticMesh>, FMD5Hash> Written;

static bool Unchanged(UStaticMesh* Mesh)
{
	if (!IsValid(Mesh) || !Mesh->IsAsset() || Mesh->GetPackage()->IsDirty()) return false;
	const auto* Hash = Written.Find(TWeakObjectPtr<UStaticMesh>(Mesh));
	FString Filename;
	return Hash && Hash->IsValid() && MatchesSavedNativeState(*Mesh) &&
		FPackageName::DoesPackageExist(Mesh->GetPackage()->GetName(), &Filename) &&
		FMD5Hash::HashFile(*Filename) == *Hash;
}

UStaticMesh* Save(const FRequest& R, FString& Error)
{
	Error.Reset();
	if (!Validate(R, Error)) return nullptr;
	const FString Name = TEXT("SM_Blendity_") + FMD5::HashAnsiString(*R.AssetKey) + TEXT("_") + R.Revision;
	const FString Path = R.Folder / Name;
	FString Filename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(Path, Filename, FPackageName::GetAssetPackageExtension()))
	{
		Error = TEXT("Invalid Content destination.");
		return nullptr;
	}
	const TCHAR* Tag = TEXT("BlendityStaticAssetV1");
	const FString Stamp = Payload(R);
	if (FPackageName::DoesPackageExist(Path))
	{
		UStaticMesh* Existing = LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name));
		if (Existing && Existing->IsAsset() && Existing->GetPackage()->GetName() == Path &&
			!Existing->GetPackage()->IsDirty() &&
			Existing->GetPackage()->GetMetaData().GetValue(Existing, Tag).Equals(Stamp))
		{
			UStaticMesh* Pending[] = {Existing};
			FStaticMeshCompilingManager::Get().FinishCompilation(Pending);
			if (MaterialMismatch(*Existing, R).IsEmpty() && MatchesSavedNativeState(*Existing) &&
				!Existing->GetPackage()->IsDirty()) return Existing;
		}
		Error = TEXT("Asset revision occupied or modified. Choose a new revision.");
		return nullptr;
	}
	if (FindPackage(nullptr, *Path) || IFileManager::Get().FileExists(*Filename))
	{
		Error = TEXT("An existing file or unsaved package already owns this path.");
		return nullptr;
	}
	UPackage* Package = CreatePackage(*Path);
	Package->FullyLoad();
	UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	Build(*Mesh, R, Error);
	if (Error.IsEmpty() && (FPackageName::DoesPackageExist(Path) || IFileManager::Get().FileExists(*Filename)))
		Error = TEXT("The Content destination became occupied during the build.");
	const FString NativeStamp = Error.IsEmpty() ? NativeFingerprint(*Mesh) : FString();
	if (Error.IsEmpty() && NativeStamp.IsEmpty())
		Error = TEXT("Could not fingerprint the native mesh source state.");
	if (Error.IsEmpty())
	{
		Package->GetMetaData().SetValue(Mesh, Tag, *Stamp);
		Package->GetMetaData().SetValue(Mesh, NativeTag, *NativeStamp);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		if (UPackage::SavePackage(Package, Mesh, *Filename, Args))
		{
			for (auto It = Written.CreateIterator(); It; ++It)
				if (!It.Key().IsValid()) It.RemoveCurrent();
			Written.Add(TWeakObjectPtr<UStaticMesh>(Mesh), FMD5Hash::HashFile(*Filename));
			return Mesh;
		}
		Error = TEXT("Could not save the mesh package. Check folder permissions and free space.");
	}
	Mesh->ClearFlags(RF_Public | RF_Standalone);
	Mesh->MarkAsGarbage();
	Package->SetDirtyFlag(false);
	Package->MarkAsGarbage();
	return nullptr;
}

bool Bind(UStaticMeshComponent& Target, UStaticMesh& Mesh, FString& Error)
{
	Error.Reset();
	if (!IsInGameThread() || !GEditor || GEditor->PlayWorld || !Target.GetOwner() ||
		Target.GetOwner()->HasAnyFlags(RF_Transient) || Target.HasAnyFlags(RF_Transient) ||
		!Mesh.IsAsset() || Mesh.GetPackage()->GetMetaData().GetValue(&Mesh, TEXT("BlendityStaticAssetV1")).IsEmpty() ||
		(Target.GetAttachParent() && Target.GetAttachParent()->Mobility != EComponentMobility::Static))
	{
		Error = TEXT("Choose a durable editor component with a static parent and saved Blendity asset.");
		return false;
	}
	const FScopedTransaction Transaction(NSLOCTEXT("Blendity", "BindMesh", "Bind Blendity static mesh"));
	Target.Modify();
	if (Target.GetStaticMesh() != &Mesh && !Target.SetStaticMesh(&Mesh))
	{
		Error = TEXT("Cannot assign static mesh.");
		return false;
	}
	Target.SetMobility(EComponentMobility::Static);
	return true;
}

struct FOwnerProof
{
	FRefreshIdentity Identity;
	TWeakObjectPtr<UStaticMeshComponent> Component;
	TWeakObjectPtr<UStaticMesh> Mesh;
	FTransform Placement;
};

// Weak native identities deliberately expire on level reload. Copying tags,
// duplicating an actor or swapping its mesh never grants write authority.
static TMap<TWeakObjectPtr<AStaticMeshActor>, FOwnerProof> Copies;

static FRefreshIdentity IdentityFor(const FBlendityLinkApplier& Link, int64 Owner, const TArray<FString>& Args)
{
	FRefreshIdentity Id;
	Id.Scene = Link.GetSession()["scene"].str;
	Id.Owner = Owner;
	Id.Compound = Link.CompoundSource(Owner);
	Id.Positions = Link.PositionStamp(Owner);
	LexTryParseString(Id.Revision, *Args[2]);
	for (int32 I = 0; I < Args.Num(); ++I)
	{
		if (I == 2 || I == 3) continue; // revision and content change together
		Id.Family += TCHAR_TO_UTF8(*Args[I]);
		Id.Family += '\0';
	}
	return Id;
}

static bool MatchesCopy(AStaticMeshActor* Actor, AStaticMeshActor* Preview, UWorld* World,
	const FRefreshIdentity& Next, const FName& OwnerTag, UStaticMesh* Original)
{
	if (!IsValid(Actor) || Actor->GetLevel() != World->GetCurrentLevel() ||
		Actor->GetPackage()->IsDirty() || Actor->ActorHasTag(TEXT("BlendityLiveLink")) ||
		!Actor->ActorHasTag(OwnerTag) || Actor->IsLockLocation() || Actor->GetAttachParentActor()) return false;
	int32 Ids = 0;
	for (const auto& Tag : Actor->Tags)
		if (Tag.ToString().StartsWith(TEXT("BlendityId:"))) ++Ids;
	const auto* Proof = Copies.Find(TWeakObjectPtr<AStaticMeshActor>(Actor));
	auto* Target = Actor->GetStaticMeshComponent();
	if (Ids != 1 || !Proof || !Proof->Identity.Accepts(Next) || !IsValid(Target) ||
		Proof->Component.Get() != Target || Actor->GetRootComponent() != Target ||
		Target->Mobility != EComponentMobility::Static || Target->GetNumOverrideMaterials() ||
		Target->GetMeshPaintTexture() ||
		!Actor->GetActorTransform().Equals(Proof->Placement) ||
		!Preview->GetActorTransform().Equals(Proof->Placement)) return false;
	for (const auto& LOD : Target->LODData)
		if (LOD.OverrideVertexColors || LOD.PaintedVertices.Num() || LOD.OverrideMapBuildData ||
			Target->GetMeshMapBuildData(LOD)) return false;
	UStaticMesh* Old = Target->GetStaticMesh().Get();
	if (!Old || Proof->Mesh.Get() != Old || !Unchanged(Old)) return false;
	const auto* Prior = Old->GetBodySetup();
	const auto* Body = Original->GetBodySetup();
	return !Prior || !Prior->AggGeom.GetElementCount() ||
		(Body && Body->AggGeom.GetElementCount() == Prior->AggGeom.GetElementCount());
}

static bool CopySelected(const TArray<FString>& Args, FBlendityLinkApplier& Link, FString& Result, bool bRefresh)
{
	if (!IsInGameThread() || !GEditor || GEditor->PlayWorld || Args.Num() < 7 ||
		(Args[4] != TEXT("generate") && Args[4] != TEXT("preserve")) ||
		(Args[5] != TEXT("classic") && Args[5] != TEXT("nanite")))
	{
		Result = TEXT("Outside Play use Blendity.Mesh.Copy /Game/Rooms v1/house/asset/mesh7 1 room7v1 generate classic /Game/Materials/Brick.Brick (one saved path per slot)");
		return false;
	}
	TArray<AActor*> Selected;
	GEditor->GetSelectedActors()->GetSelectedObjects<AActor>(Selected);
	AStaticMeshActor* Preview = Selected.Num() == 1 ? Cast<AStaticMeshActor>(Selected[0]) : nullptr;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	const int64* FoundId = IsValid(Preview) ? Link.GetObjects().FindKey(TWeakObjectPtr<AActor>(Preview)) : nullptr;
	if (!World || !IsValid(Preview) || Preview->GetWorld() != World ||
		!Preview->HasAnyFlags(RF_Transient) || !Preview->ActorHasTag(TEXT("BlendityLiveLink")) ||
		FLevelUtils::IsLevelLocked(World->GetCurrentLevel()) || !FoundId || *FoundId <= 0)
	{
		Result = TEXT("Select one Blendity mesh preview in an unlocked editor level.");
		return false;
	}
	// Snapshot the receiver identity before save/spawn callbacks can change the map.
	const int64 OwnerId = *FoundId;
	const FName OwnerTag(*FString::Printf(TEXT("BlendityId:%lld"), OwnerId));
	auto FindOwner = [&]() -> AActor*
	{
		AActor* Found = nullptr;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->HasAnyFlags(RF_Transient) || !It->ActorHasTag(OwnerTag)) continue;
			if (Found) return Preview; // ambiguous, never eligible as a durable actor
			Found = *It;
		}
		return Found;
	};
	AActor* Found = FindOwner();
	if (Found == Preview || (Found && !bRefresh))
	{
		Result = FString::Printf(TEXT("Ambiguous owner %lld. A saved actor already has this ID."), OwnerId);
		return false;
	}
	auto* Existing = Cast<AStaticMeshActor>(Found);
	auto Next = IdentityFor(Link, OwnerId, Args);
	if (!Link.ReadRefreshPair(Next.Pair))
	{
		Result = TEXT("Reconnect to the paired project and branch before copying or refreshing.");
		return false;
	}
	auto SameSource = [&]()
	{
		std::string Pair;
		return Link.ReadRefreshPair(Pair) && Next.SameSource(Link.GetSession()["scene"].str, Pair);
	};
	UStaticMeshComponent* Source = Preview->GetStaticMeshComponent();
	UStaticMesh* Original = Source->GetStaticMesh().Get();
	if (!Original || !Original->GetRenderData() || Args.Num() - 6 != Original->GetStaticMaterials().Num())
	{
		Result = TEXT("Wait for a complete preview and specify a saved material for each slot.");
		return false;
	}
	FRequest Request;
	Request.Folder = Args[0];
	Request.AssetKey = Args[1];
	Request.Revision = Args[2];
	Request.ContentId = Args[3];
	Request.bGenerateMissing = Args[4] == TEXT("generate");
	Request.bNanite = Args[5] == TEXT("nanite");
	Request.Collision = Original->GetBodySetup();
	for (const FStaticMaterial& Material : Original->GetStaticMaterials())
		Request.MaterialSlots.Add(Material.ImportedMaterialSlotName);
	for (int32 I = 6; I < Args.Num(); ++I)
		Request.Materials.Add(LoadObject<UMaterialInterface>(nullptr, *Args[I]));
	for (int32 I = 0; I < Original->GetNumLODs(); ++I)
	{
		const auto* Imported = I == 0 && !Request.bGenerateMissing ? Link.ImportedDescription(Preview) : nullptr;
		Request.Lods.Add(Imported ? Imported : Original->GetMeshDescription(I));
		Request.ScreenSizes.Add(Original->GetRenderData()->ScreenSize[I].Default);
	}
	auto CanRefresh = [&]()
	{
		return IsValid(Preview) && Link.Alive(OwnerId) == Preview && IsValid(Original) &&
			Preview->GetStaticMeshComponent()->GetStaticMesh().Get() == Original &&
			Link.CurrentRefreshMesh(OwnerId, Original) &&
			Link.CompoundSource(OwnerId) == Next.Compound && Link.PositionStamp(OwnerId) == Next.Positions &&
			FindOwner() == Existing && MatchesCopy(Existing, Preview, World, Next, OwnerTag, Original);
	};
	auto CanSave = [&]()
	{
		if (!Link.CanWrite(Result)) return false;
		if (SameSource()) return true;
		Result = TEXT("Project, branch or scene changed. Reconnect before copying or refreshing.");
		return false;
	};
	if (!CanSave()) return false;
	if (bRefresh && !CanRefresh())
	{
		Result = TEXT("Refresh needs the original unchanged saved copy, current preview, same project, branch, scene and asset options, and a newer revision.");
		return false;
	}
	UStaticMesh* Saved = Save(Request, Result);
	if (!Saved) return false;
	// Package save can invoke editor callbacks. Recheck both copy and refresh.
	if (!CanSave()) return false;
	if (bRefresh)
	{
		if (!CanRefresh() || !Unchanged(Saved))
		{
			Result = TEXT("Owner or revision changed during save. No actor was updated.");
			return false;
		}
		auto* Component = Existing->GetStaticMeshComponent();
		FScopedTransaction Refresh(NSLOCTEXT("Blendity", "RefreshMesh", "Refresh saved Blendity mesh"));
		Component->Modify();
		if (!Component->SetStaticMesh(Saved))
		{
			Refresh.Cancel();
			Result = TEXT("Could not assign the new mesh revision.");
			return false;
		}
		auto& Proof = Copies.FindChecked(TWeakObjectPtr<AStaticMeshActor>(Existing));
		Proof.Mesh = Saved;
		Proof.Identity = Next; // Undo never lowers the accepted revision.
		Existing->MarkPackageDirty();
		Result = Saved->GetPathName() + TEXT(" refreshed. Save the level to retain the change.");
		return true;
	}

	FScopedTransaction Transaction(NSLOCTEXT("Blendity", "CopyMesh", "Copy Blendity mesh preview"));
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transactional;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Preview->GetActorTransform(), Params);
	if (!Actor)
	{
		Result = TEXT("Asset saved but actor creation failed.");
		return false;
	}
	UStaticMeshComponent* Target = Actor->GetStaticMeshComponent();
	if (!Bind(*Target, *Saved, Result))
	{
		World->EditorDestroyActor(Actor, true);
		Transaction.Cancel();
		return false;
	}
	// Carry user tags, never copied preview identity or receiver control markers.
	for (const FName& Tag : Preview->Tags)
	{
		const FString Name = Tag.ToString();
		if (Tag != TEXT("BlendityLiveLink") && Tag != TEXT("BlendityVolumePreview") &&
			!Name.StartsWith(TEXT("BlendityId:")) && !Name.StartsWith(TEXT("BlendityKind:")))
			Actor->Tags.AddUnique(Tag);
	}
	Actor->Tags.AddUnique(OwnerTag);
	// Collision response and trigger ownership are per instance, never mesh defaults.
	Target->SetCollisionObjectType(Source->GetCollisionObjectType());
	Target->SetCollisionResponseToChannels(Source->GetCollisionResponseToChannels());
	Target->SetGenerateOverlapEvents(Source->GetGenerateOverlapEvents());
	Target->SetCollisionEnabled(Source->GetCollisionEnabled());
	Target->SetVisibility(Source->IsVisible());
	Actor->SetActorHiddenInGame(Preview->IsHidden());
	Actor->SetActorLabel(Preview->GetActorLabel() + TEXT(" (Static)"));
	for (auto It = Copies.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	if (SameSource() && Link.CurrentRefreshMesh(OwnerId, Original) && Link.Alive(OwnerId) == Preview &&
		Source->GetStaticMesh().Get() == Original)
		Copies.Add(TWeakObjectPtr<AStaticMeshActor>(Actor), FOwnerProof{Next, Target, Saved, Actor->GetActorTransform()});
	Actor->MarkPackageDirty();
	Result = Saved->GetPathName() + TEXT(" copied. Disconnect previews and save the level to retain the new actor.");
	return true;
}

static TArray<FString> CopyOptions;

static bool CopyAction(FBlendityLinkApplier& Link, FString& Result)
{
	return Link.CanWrite(Result) && CopySelected(CopyOptions, Link, Result, false);
}

static bool RefreshAction(FBlendityLinkApplier& Link, FString& Result)
{
	return Link.CanWrite(Result) && CopySelected(CopyOptions, Link, Result, true);
}

static const bool RegisteredRefresh = FBlendityLinkApplier::RegisterAction(TEXT("Refresh saved mesh"), RefreshAction);
static const bool RegisteredCopy = FBlendityLinkApplier::RegisterAction(TEXT("Copy selected mesh"), CopyAction);

// Stage arguments only. The receiver owns the connection and level-write checks.
static FAutoConsoleCommand CopyCommand(TEXT("Blendity.Mesh.Copy"),
	TEXT("Prepare Copy selected mesh or Refresh saved mesh: Folder AssetKey Revision ContentId preserve|generate classic|nanite MaterialPath [...]"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		CopyOptions = Args;
		UE_LOG(LogTemp, Display, TEXT("Select a preview and choose Copy selected mesh or Refresh saved mesh in Live Link."));
	}));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "FileHelpers.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityStaticAssetTest, "Blendity.LiveLink.StaticAsset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityStaticAssetTest::RunTest(const FString&)
{
	using namespace BlendityStaticAssets;
	FRequest R;
	R.AssetKey = TEXT("v1/house/asset/mesh7");
	R.ContentId = TEXT("room7v1");
	R.Revision = TEXT("1");
	TestTrue(TEXT("Stable asset key"), ValidKey(R));
	R.Revision = TEXT("18446744073709551616");
	TestFalse(TEXT("Reject overflow"), ValidKey(R));
	R.Revision = TEXT("1");
	R.AssetKey = TEXT("v1/house/asset/../mesh7");
	TestFalse(TEXT("Reject path segments"), ValidKey(R));
	R.AssetKey = TEXT("v1/house/asset/mesh7");

	FMeshDescription Desc;
	FStaticMeshAttributes Attributes(Desc);
	Attributes.Register();
	auto UV = Attributes.GetVertexInstanceUVs();
	UV.SetNumChannels(2);
	TArray<FVertexInstanceID> Corners;
	for (const FVector2f Point : {FVector2f(.25f, .25f), FVector2f(.75f, .25f), FVector2f(.25f, .75f)})
	{
		const FVertexID Vertex = Desc.CreateVertex();
		Attributes.GetVertexPositions()[Vertex] = FVector3f(Point.X, Point.Y, 0);
		const FVertexInstanceID Corner = Desc.CreateVertexInstance(Vertex);
		UV.Set(Corner, 0, Point);
		UV.Set(Corner, 1, Point);
		Corners.Add(Corner);
	}
	Desc.CreateTriangle(Desc.CreatePolygonGroup(), Corners);
	R.Lods.Add(&Desc);
	R.Materials.Add(UMaterial::GetDefaultMaterial(MD_Surface));
	TestTrue(TEXT("1075 custom chart"), ValidLod(&Desc, R));
	// Stage the real asset and map only in a deliberately marked disposable project.
	const FString Room = TEXT("/Game/BlendityStage/Room");
	if (FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")) &&
		FPaths::FileExists(FPaths::ProjectDir() / TEXT("Probe1131.scratch")) && !FPackageName::DoesPackageExist(Room))
	{
		UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
		if (!TestNotNull(TEXT("stage world"), World)) return false;
		R.Folder = TEXT("/Game/BlendityStage");
		FString Error;
		UStaticMesh* SavedMesh = Save(R, Error);
		if (!TestNotNull(*FString(TEXT("saved mesh ") + Error), SavedMesh)) return false;
		TestTrue(TEXT("reuse immutable asset"), Save(R, Error) == SavedMesh);
		auto* Actor = World->SpawnActor<AStaticMeshActor>();
		if (!Actor || !Bind(*Actor->GetStaticMeshComponent(), *SavedMesh, Error))
		{
			AddError(Error);
			return false;
		}
		auto* Light = World->SpawnActor<APointLight>();
		if (!Light) return false;
		Light->SetActorLocation(FVector(0, 0, 100));
		Light->GetRootComponent()->SetMobility(EComponentMobility::Static);
		TestTrue(TEXT("save isolated room"), UEditorLoadingAndSavingUtils::SaveMap(World, Room));
	}
	const FString First = Payload(R);
	TestTrue(TEXT("Replay matches original payload"), Payload(R).Equals(First));
	UV.Set(Corners[2], 1, FVector2f(.25f, .25f));
	TestFalse(TEXT("Reject collapsed lightmap triangle"), ValidLod(&Desc, R));
	TestFalse(TEXT("Changed UV2 conflicts at same revision"), Payload(R).Equals(First));
	UV.SetNumChannels(1);
	TestFalse(TEXT("Preserve requires UV2"), ValidLod(&Desc, R));
	R.bGenerateMissing = true;
	TestTrue(TEXT("Native generation accepts UV0 only"), ValidLod(&Desc, R));
	int32 Resolution = 64;
	TestTrue(TEXT("Keep native repacking"), PrepareUntexturedCharts(Desc, Resolution));
	TestEqual(TEXT("Usable UV0 stays single channel"), UV.GetNumChannels(), 1);
	const FVertexID Fourth = Desc.CreateVertex();
	Attributes.GetVertexPositions()[Fourth] = FVector3f(.75f, .75f, 0);
	Corners.Add(Desc.CreateVertexInstance(Fourth));
	Desc.CreateTriangle(Desc.CreatePolygonGroup(), {Corners[1], Corners[3], Corners[2]});
	for (auto V : Corners) UV.Set(V, 0, FVector2f::ZeroVector);
	FMeshDescription Folded(Desc);
	FStaticMeshAttributes(Folded).GetVertexPositions()[Fourth] = FVector3f(.35f, .35f, 0);
	TestFalse(TEXT("Refuse folded face"), PrepareUntexturedCharts(Folded, Resolution));
	TestTrue(TEXT("Project shared diagonal"), PrepareUntexturedCharts(Desc, Resolution));
	TestEqual(TEXT("Generated channel count"), UV.GetNumChannels(), 2);
	TestEqual(TEXT("Keep both triangles"), Desc.Triangles().Num(), 2);
	for (auto V : Corners)
		TestTrue(TEXT("Keep constant material UV"), UV.Get(V, 0) == FVector2f::ZeroVector);
	const FString Projected = Payload(R);
	TestTrue(TEXT("Accept supplied charts"), PrepareUntexturedCharts(Desc, Resolution));
	TestTrue(TEXT("Do not rewrite UV2"), Payload(R).Equals(Projected));
	return true;
}
#endif
