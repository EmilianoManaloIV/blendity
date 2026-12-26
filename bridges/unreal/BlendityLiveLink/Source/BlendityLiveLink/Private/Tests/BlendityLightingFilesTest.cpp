// SPDX-License-Identifier: GPL-2.0-or-later
#if WITH_DEV_AUTOMATION_TESTS
#include "LinkStaticAssets.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
const TCHAR* StageMap = TEXT("/Game/BlendityStage/Room1207");
const TCHAR* MeshFolder = TEXT("/Game/BlendityStage/Meshes");
const TCHAR* AssetKey = TEXT("v1/room1207/asset/ceiling");
const TCHAR* Wall = TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial");
const TCHAR* Ceiling = TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial");
const FName WallSlot(TEXT("BlenditySlot_0"));
const FName CeilingSlot(TEXT("BlenditySlot_1"));
const FName RoomMeshTag(TEXT("Blendity1207RoomMesh"));

FString MeshName()
{
	return TEXT("SM_Blendity_") + FMD5::HashAnsiString(AssetKey) + TEXT("_1");
}

bool Disposable()
{
	return FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")) &&
		FPaths::FileExists(FPaths::ProjectDir() / TEXT("Probe1207.scratch"));
}

void Triangle(FMeshDescription& Desc, FName Slot, float X, float U)
{
	FStaticMeshAttributes Attr(Desc);
	auto UV = Attr.GetVertexInstanceUVs();
	UV.SetNumChannels(2);
	const FPolygonGroupID Group = Desc.CreatePolygonGroup();
	Attr.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	TArray<FVertexInstanceID> Vertices;
	for (const FVector2f Corner : {FVector2f(0, 0), FVector2f(0, 1), FVector2f(1, 0)})
	{
		const FVertexID V = Desc.CreateVertex();
		Attr.GetVertexPositions()[V] = FVector3f(X + 100 * Corner.X, 100 * Corner.Y, 0);
		const FVertexInstanceID VI = Desc.CreateVertexInstance(V);
		Attr.GetVertexInstanceNormals()[VI] = FVector3f(0, 0, 1);
		UV.Set(VI, 0, Corner);
		UV.Set(VI, 1, FVector2f(U + .25f * Corner.X, .125f + .25f * Corner.Y));
		Vertices.Add(VI);
	}
	Desc.CreateTriangle(Group, Vertices);
}

bool SaveMesh(UStaticMesh& Mesh)
{
	UPackage* Package = Mesh.GetPackage();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	return UPackage::SavePackage(Package, &Mesh, *Filename, Args);
}

void CheckReferences(FAutomationTestBase& Test, UStaticMesh& Mesh)
{
	UStaticMesh* Pending[] = {&Mesh};
	FStaticMeshCompilingManager::Get().FinishCompilation(Pending);
	const FString PackageName = FString(MeshFolder) / MeshName();
	Test.TestEqual(TEXT("generated Content object path"), Mesh.GetPathName(), PackageName + TEXT(".") + MeshName());
	Test.TestTrue(TEXT("mesh package is a clean saved reference"),
		!Mesh.GetPackage()->IsDirty() && FPackageName::DoesPackageExist(PackageName));
	Test.TestTrue(TEXT("native source fingerprint matches the saved package"),
		BlendityStaticAssets::MatchesSavedNativeState(Mesh));
	const auto& Materials = Mesh.GetStaticMaterials();
	if (Test.TestEqual(TEXT("two saved material slots"), Materials.Num(), 2))
	{
		Test.TestEqual(TEXT("wall material reference"), GetPathNameSafe(Materials[0].MaterialInterface.Get()), FString(Wall));
		Test.TestEqual(TEXT("ceiling material reference"), GetPathNameSafe(Materials[1].MaterialInterface.Get()), FString(Ceiling));
		Test.TestEqual(TEXT("wall slot name"), Materials[0].MaterialSlotName, WallSlot);
		Test.TestEqual(TEXT("wall source slot name"), Materials[0].ImportedMaterialSlotName, WallSlot);
		Test.TestEqual(TEXT("ceiling slot name"), Materials[1].MaterialSlotName, CeilingSlot);
		Test.TestEqual(TEXT("ceiling source slot name"), Materials[1].ImportedMaterialSlotName, CeilingSlot);
	}
	const auto* Render = Mesh.GetRenderData();
	if (Test.TestTrue(TEXT("two renderable static LODs"), Render && Render->LODResources.Num() == 2))
	{
		const auto& Base = Render->LODResources[0].Sections;
		if (Test.TestEqual(TEXT("base LOD has two sections"), Base.Num(), 2))
		{
			Test.TestEqual(TEXT("wall base section index"), Base[0].MaterialIndex, 0);
			Test.TestEqual(TEXT("ceiling base section index"), Base[1].MaterialIndex, 1);
		}
		const auto& Lower = Render->LODResources[1].Sections;
		if (Test.TestEqual(TEXT("lower LOD has a single ceiling section"), Lower.Num(), 1))
			Test.TestEqual(TEXT("lower LOD retains second-slot index"), Lower[0].MaterialIndex, 1);
		for (const FMeshSectionInfoMap* Sections : {&Mesh.GetSectionInfoMap(), &Mesh.GetOriginalSectionInfoMap()})
		{
			const TCHAR* Kind = Sections == &Mesh.GetSectionInfoMap() ? TEXT("current") : TEXT("original");
			Test.TestTrue(*FString::Printf(TEXT("%s map stores both base sections and the lower section"), Kind),
				Sections->IsValidSection(0, 0) && Sections->IsValidSection(0, 1) && Sections->IsValidSection(1, 0));
			Test.TestEqual(*FString::Printf(TEXT("%s wall base section mapping"), Kind),
				Sections->Get(0, 0).MaterialIndex, 0);
			Test.TestEqual(*FString::Printf(TEXT("%s ceiling base section mapping"), Kind),
				Sections->Get(0, 1).MaterialIndex, 1);
			Test.TestEqual(*FString::Printf(TEXT("%s lower LOD section mapping"), Kind),
				Sections->Get(1, 0).MaterialIndex, 1);
		}
	}
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityStage1207, "Blendity.LiveLink.Stage1207",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityStage1207::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityStage1207"))) return true;
	if (!TestTrue(TEXT("explicitly marked disposable project with a new fixture path"),
		Disposable() && !FPackageName::DoesPackageExist(StageMap) &&
		!FPackageName::DoesPackageExist(FString(MeshFolder) / MeshName()))) return false;

	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!TestNotNull(TEXT("temporary fixture map"), World)) return false;
	FMeshDescription Base, Lower;
	Base.SetNumUVChannels(2);
	Lower.SetNumUVChannels(2);
	FStaticMeshAttributes(Base).Register();
	FStaticMeshAttributes(Lower).Register();
	Triangle(Base, WallSlot, 0, .125f);
	Triangle(Base, CeilingSlot, 200, .625f);
	Triangle(Lower, CeilingSlot, 200, .625f);
	BlendityStaticAssets::FRequest Request;
	Request.Folder = MeshFolder;
	Request.AssetKey = AssetKey;
	Request.Revision = TEXT("1");
	Request.ContentId = TEXT("room1207");
	Request.Lods = {&Base, &Lower};
	Request.ScreenSizes = {1.f, .3f};
	Request.MaterialSlots = {WallSlot, CeilingSlot};
	Request.Materials = {LoadObject<UMaterialInterface>(nullptr, Wall), LoadObject<UMaterialInterface>(nullptr, Ceiling)};
	FString Error;
	UStaticMesh* Mesh = BlendityStaticAssets::Save(Request, Error);
	if (!TestNotNull(*FString(TEXT("saved fixture mesh ") + Error), Mesh)) return false;
	CheckReferences(*this, *Mesh);
	TestTrue(TEXT("identical copy reuses the existing package"), BlendityStaticAssets::Save(Request, Error) == Mesh);

	Request.ContentId = TEXT("different");
	TestNull(TEXT("conflicting revision refuses to overwrite"), BlendityStaticAssets::Save(Request, Error));
	Request.ContentId = TEXT("room1207");
	Mesh->SetMaterial(1, Request.Materials[0]);
	if (!TestTrue(TEXT("local override saved to a clean package"), SaveMesh(*Mesh) && !Mesh->GetPackage()->IsDirty()))
		return false;
	TestNull(TEXT("saved local material override refuses reuse"), BlendityStaticAssets::Save(Request, Error));
	TestTrue(TEXT("local material retained"), Mesh->GetMaterial(1) == Request.Materials[0]);
	Mesh->SetMaterial(1, Request.Materials[1]);
	if (!TestTrue(TEXT("restore the original material"), SaveMesh(*Mesh))) return false;

	UBodySetup* Body = Mesh->GetBodySetup();
	if (!TestNotNull(TEXT("saved mesh body setup"), Body)) return false;
	FKBoxElem LocalBox;
	LocalBox.Center = FVector(5, 10, 15);
	LocalBox.X = LocalBox.Y = LocalBox.Z = 20;
	Body->AggGeom.BoxElems.Add(LocalBox);
	Mesh->MarkPackageDirty();
	if (!TestTrue(TEXT("local collision edit saved to a clean package"), SaveMesh(*Mesh) && !Mesh->GetPackage()->IsDirty()))
		return false;
	TestNull(TEXT("saved local collision edit refuses reuse"), BlendityStaticAssets::Save(Request, Error));
	TestTrue(TEXT("local collision edit survives the refusal"),
		Body->AggGeom.BoxElems.Num() == 1 && Body->AggGeom.BoxElems[0].Center.Equals(LocalBox.Center));
	Body->AggGeom.BoxElems.Reset();
	Mesh->MarkPackageDirty();
	if (!TestTrue(TEXT("restore the pristine disposable fixture"), SaveMesh(*Mesh))) return false;
	for (FMeshSectionInfoMap* Sections : {&Mesh->GetSectionInfoMap(), &Mesh->GetOriginalSectionInfoMap()})
	{
		const TCHAR* MapName = Sections == &Mesh->GetSectionInfoMap() ? TEXT("current") : TEXT("original");
		FMeshSectionInfoMap Initial = *Sections;
		FMeshSectionInfo LocalSection = Sections->Get(1, 0);
		LocalSection.bEnableCollision = !LocalSection.bEnableCollision;
		Sections->Set(1, 0, LocalSection);
		Mesh->MarkPackageDirty();
		if (!TestTrue(*FString::Printf(TEXT("save %s section collision change"), MapName),
			SaveMesh(*Mesh) && !Mesh->GetPackage()->IsDirty())) return false;
		TestNull(*FString::Printf(TEXT("saved %s section collision toggle refuses reuse"), MapName),
			BlendityStaticAssets::Save(Request, Error));
		TestEqual(*FString::Printf(TEXT("%s section collision remains as edited"), MapName),
			Sections->Get(1, 0).bEnableCollision, LocalSection.bEnableCollision);
		*Sections = MoveTemp(Initial);
		Mesh->MarkPackageDirty();
		if (!TestTrue(*FString::Printf(TEXT("restore pristine %s section map"), MapName), SaveMesh(*Mesh)))
			return false;
	}
	TestTrue(TEXT("pristine native state can be reused again"), BlendityStaticAssets::Save(Request, Error) == Mesh);

	auto* Actor = World->SpawnActor<AStaticMeshActor>();
	if (!TestNotNull(TEXT("room mesh actor"), Actor) ||
		!TestTrue(TEXT("bind saved asset to room"), BlendityStaticAssets::Bind(*Actor->GetStaticMeshComponent(), *Mesh, Error)))
		return false;
	Actor->Tags.Add(RoomMeshTag);
	auto* Light = World->SpawnActor<APointLight>();
	if (!TestNotNull(TEXT("stage point light"), Light)) return false;
	Light->GetRootComponent()->SetMobility(EComponentMobility::Static);
	Light->SetActorLocation(FVector(0, 0, 100));
	return TestTrue(TEXT("save the disposable fixture map"), UEditorLoadingAndSavingUtils::SaveMap(World, StageMap));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityReopen1207, "Blendity.LiveLink.Reopen1207",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityReopen1207::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityVerifySavedMap1207"))) return true;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!TestTrue(TEXT("launch a fresh process on the saved disposable fixture map"),
		Disposable() && World && World->GetPackage()->GetName() == StageMap &&
		!World->GetPackage()->IsDirty() && FPackageName::DoesPackageExist(StageMap))) return false;

	int32 Rooms = 0;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		if (!It->ActorHasTag(RoomMeshTag)) continue;
		++Rooms;
		TestFalse(TEXT("fixture actor reopened as a saved actor"), It->HasAnyFlags(RF_Transient));
		UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
		if (TestNotNull(TEXT("actor references its saved mesh on reopen"), Mesh)) CheckReferences(*this, *Mesh);
	}
	return TestEqual(TEXT("one saved fixture actor"), Rooms, 1);
}
#endif
