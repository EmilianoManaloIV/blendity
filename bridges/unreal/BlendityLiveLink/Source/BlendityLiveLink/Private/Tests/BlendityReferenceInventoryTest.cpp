// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityReferenceInventory.h"
#include "BlendityProjectSync.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "StaticMeshCompiler.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityReferenceInventoryTest, "Blendity.LiveLink.ReferenceInventory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityReferenceInventoryTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!World) return false;
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	World->GetCurrentLevel()->bIsVisible = true;
	FBlendityLinkApplier Link(World);
	FString Text;
	std::string Bytes = "stale";
	TestFalse(TEXT("unpaired history refused"), FBlendityProjectSync::VerifiedMesh(Link,42,1,Bytes));
	TestTrue(TEXT("no stale recovery bytes"), Bytes.empty());
	TestFalse(TEXT("unpaired texture inspection refused"), FBlendityProjectSync::TextureReport(Link,Text));
	TestFalse(TEXT("unpaired reference visit refused"), BlendityReferences::Visit(Link, [](const FString&) { return true; }));

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("engine test cube"), Cube)) return false;
	UStaticMesh* Pending[] = {Cube};
	FStaticMeshCompilingManager::Get().FinishCompilation(Pending);
	auto* A = World->SpawnActor<AStaticMeshActor>();
	auto* B = World->SpawnActor<AStaticMeshActor>();
	if (!A || !B) return false;
	TestFalse(TEXT("absent mesh skipped"), BlendityReferences::Read(*A,Text));
	for (auto* Placement : {A,B})
	{
		auto* Body = Placement->GetStaticMeshComponent();
		Body->SetMobility(EComponentMobility::Movable);
		if (!Body->SetStaticMesh(Cube)) return false;
	}
	A->SetActorLocation(FVector(100,200,300));
	A->SetActorScale3D(FVector(2,-3,4));
	A->Layers.Add(TEXT("Room"));
	B->AttachToActor(A, FAttachmentTransformRules::KeepRelativeTransform);
	B->SetActorRelativeLocation(FVector(10,0,0));
	B->GetStaticMeshComponent()->SetVisibility(false);
	auto Capture = [&](AStaticMeshActor& Placement, blendity_link::Json& Row)
	{
		if (!BlendityReferences::Read(Placement,Text)) return false;
		const std::string Json = TCHAR_TO_UTF8(*Text);
		return blendity_link::parse_json(Json.data(),Json.size(),Row);
	};
	blendity_link::Json First, Other, Repeat;
	if (!TestTrue(TEXT("native placements exported"), Capture(*A,First) && Capture(*B,Other))) return false;
	TestTrue(TEXT("shared resource with distinct native placements"), First["asset"].str == Other["asset"].str &&
		First["object"].str != Other["object"].str && First["component"].str == "root");
	TestTrue(TEXT("axes, metres, inherited transform and reflection"), First["world"].size() == 16 &&
		First["world"][0].num == -3 && First["world"][5].num == 4 && First["world"][10].num == 2 &&
		First["world"][12].num == 2 && First["world"][13].num == 3 &&
		FMath::IsNearlyEqual(Other["world"][14].num,1.2));
	TestTrue(TEXT("geometry and filter metadata only"), First.obj.size() == 9 && First["positions"].size() >= 9 &&
		First["triangles"].size() >= 3 && First["layers"][0].str == "Room" && !Other["visible"].b);
	A->SetActorLabel(TEXT("Renamed"),false);
	TestTrue(TEXT("rename retains identity"), Capture(*A,Repeat) && Repeat["name"].str == "Renamed" && Repeat["object"].str == First["object"].str);
	A->Tags.Add(TEXT("BlendityLiveLink"));
	TestFalse(TEXT("generated ancestor excluded"), BlendityReferences::Read(*B,Text));
	TestTrue(TEXT("no previous data returned"), Text.IsEmpty());
	TestTrue(TEXT("local mesh and parent unchanged"), B->GetAttachParentActor() == A && B->GetStaticMeshComponent()->GetStaticMesh() == Cube);
	return true;
}
#endif
