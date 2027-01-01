// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityProjectSync.h"
#include "BlenditySceneFixture.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlenditySharedPreviewTest, "Blendity.LiveLink.SharedPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlenditySharedPreviewTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("scratch world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	World->GetCurrentLevel()->bIsVisible = true;
	{
		FBlendityLinkApplier Link(World);
		FBlendityProjectSync Sync;
		auto Frame = [this](const std::string& Line)
		{
			blendity_link::Message M;
			TestTrue(TEXT("parse frame"), blendity_link::parse_json(Line.data(), Line.size(), M.json));
			M.type = M.json["t"].str;
			return M;
		};
		auto Object = [&](int64 Id)
		{
			return Frame(R"({"t":"object","kind":"mesh","materials":[1,2],"scale":[1,1,1],"id":)" +
				std::to_string(Id) + "}");
		};
		auto Deliver = [&](int64 Id, float Width, const char* Mode = "follow", int64 Source = 42,
			uint64 Revision = 1, const char* Operation = "final")
		{
			auto M = Frame(R"({"t":"mesh","meshSource":"mesh_)" + std::to_string(Source) + R"(","instanceMode":")" +
				std::string(Mode) + R"(","id":)" + std::to_string(Id) + "}");
			M.bin = BlenditySceneFixture::Stairs(Width);
			return Sync.Deliver(Link, M, {Id, Revision, "mesh", Operation, {}, {}});
		};
		auto Mesh = [&](int64 Id) -> UStaticMesh*
		{
			auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Id));
			return Actor ? Actor->GetStaticMeshComponent()->GetStaticMesh().Get() : nullptr;
		};
		for (int64 Id = 42; Id <= 47; ++Id) Link.Apply(Object(Id));
		TestFalse(TEXT("missing canonical source holds"), Deliver(43, 1.f));
		TestTrue(TEXT("canonical wall"), Deliver(42, 1.f));
		UStaticMesh* First = Mesh(42);
		if (TestNotNull(TEXT("first body"), First))
		{
			TestFalse(TEXT("different geometry cannot join by key"), Deliver(43, 2.f));
			for (int64 Id = 43; Id <= 47; ++Id)
				TestTrue(TEXT("join the same body"), Deliver(Id, 1.f) && Mesh(Id) == First);
			TestTrue(TEXT("freeze"), Deliver(46, 1.f, "frozen"));
			TestTrue(TEXT("unlink"), Deliver(47, 1.f, "unlinked") && Sync.State.records[47].unlinked);
			TestFalse(TEXT("unknown mode holds"), Deliver(46, 1.f, "bad"));
			auto Placement = [&](EObjectFlags Flags)
			{
				FActorSpawnParameters Params;
				Params.ObjectFlags = Flags;
				auto* Actor = World->SpawnActor<AStaticMeshActor>(Params);
				auto* Component = Actor->GetStaticMeshComponent();
				Component->SetMobility(EComponentMobility::Movable);
				Component->SetStaticMesh(First);
				Actor->SetActorLocation(FVector(123, 456, 789));
				return Component;
			};
			auto* Copy = Placement(RF_Transient);
			auto* Override = Placement(RF_Transient);
			Override->GetOwner()->Tags.Add(TEXT("BlendityLocalOverride"));
			auto* Retained = Placement(RF_Transactional);
			auto* Persistent = Placement(RF_Transactional);
			// A disconnected package cannot be adopted even if an actor still carries a copied ID.
			Persistent->GetOwner()->Tags.Add(TEXT("BlendityId:42"));
			auto* Saved = DuplicateObject<UStaticMesh>(First, World->GetCurrentLevel());
			Saved->ClearFlags(RF_Transient);
			Persistent->SetStaticMesh(Saved);
			const auto SavedBounds = Saved->GetBounds().BoxExtent;
			const FTransform Pose = Copy->GetComponentTransform();
			TestTrue(TEXT("two edits before flush"), Deliver(42, 2.f) && Deliver(42, 3.f));
			Link.Flush();
			UStaticMesh* Last = Mesh(42);
			TestTrue(TEXT("new geometry"), Last && Last != First &&
				Last->GetBounds().BoxExtent.Y > First->GetBounds().BoxExtent.Y);
			for (int64 Id = 43; Id <= 45; ++Id)
				TestTrue(TEXT("follows newest shared body"), Mesh(Id) == Last);
			TestTrue(TEXT("held placements keep old geometry"), Mesh(46) == First && Mesh(47) == First);
			TestTrue(TEXT("copy keeps component and pose"), Copy->GetStaticMesh().Get() == Last &&
				Copy->GetComponentTransform().Equals(Pose));
			TestTrue(TEXT("local and persistent placements untouched"),
				Override->GetStaticMesh().Get() == First && Retained->GetStaticMesh().Get() == First &&
				Persistent->GetStaticMesh().Get() == Saved &&
				Saved->GetBounds().BoxExtent.Equals(SavedBounds));
			TestTrue(TEXT("resume current source"), Deliver(46, 3.f) && Mesh(46) == Last);
			auto Bad = Frame(R"({"t":"mesh","id":42,"meshSource":"mesh_42"})");
			Bad.bin = {1, 2, 3};
			Link.Apply(Bad);
			Link.Flush();
			TestTrue(TEXT("failed decode preserves followers"), Mesh(42) == Last && Mesh(43) == Last);
			auto Wrong = Frame(R"({"t":"mesh","id":42,"meshSource":"mesh_0042"})");
			Wrong.bin = BlenditySceneFixture::Stairs(9.f);
			Link.Apply(Wrong);
			Link.Flush();
			TestTrue(TEXT("noncanonical route holds"), Mesh(42) == Last && Mesh(43) == Last);
			Sync.State.pair = std::string(32, 'a') + "/" + std::string(32, 'b') + "/" + std::string(32, 'c');
			blendity_link::project126::State Reload;
			Reload.pair = Sync.State.pair;
			TestTrue(TEXT("unlink survives state reload"), Reload.load(Sync.State.save()) && Reload.records[47].unlinked);
			// A placement can advance on its own revision stream while trailing the source.
			for (int64 Id = 17; Id <= 19; ++Id) Link.Apply(Object(Id));
			TestTrue(TEXT("initial group"), Deliver(17, 1.f, "follow", 17) &&
				Deliver(18, 1.f, "follow", 17) && Deliver(19, 1.f, "follow", 17));
			TestTrue(TEXT("newer canonical edit"), Deliver(17, 5.f, "follow", 17, 5));
			Link.Flush();
			auto* Canonical = Mesh(17);
			TestFalse(TEXT("late follower proxy cannot hide newer geometry"),
				Deliver(18, 2.f, "follow", 17, 3, "preview"));
			TestFalse(TEXT("late follower final cannot rewrite source"), Deliver(18, 2.f, "follow", 17, 3));
			Link.Flush();
			TestTrue(TEXT("canonical edit remains visible"), Canonical && Mesh(17) == Canonical &&
				Mesh(18) == Canonical && !Sync.Overlays.Contains(18));
			auto* Native = Placement(RF_Transient);
			Native->SetStaticMesh(Canonical);
			TestTrue(TEXT("freeze lowest owner"), Deliver(17, 5.f, "frozen", 17, 6));
			TestTrue(TEXT("promote next follower"), Deliver(18, 6.f, "follow", 18, 7));
			TestTrue(TEXT("rejoin new canonical"), Deliver(19, 6.f, "follow", 18, 8));
			Link.Flush();
			TestTrue(TEXT("old canonical stays frozen and live copies follow successor"),
				Canonical && Mesh(17) == Canonical && Mesh(18) && Mesh(18) != Canonical &&
				Mesh(19) == Mesh(18) && Native->GetStaticMesh().Get() == Mesh(18) &&
				Mesh(18)->GetBounds().BoxExtent.Y > Canonical->GetBounds().BoxExtent.Y);
			TestTrue(TEXT("successor accepts further edits"), Deliver(18, 7.f, "follow", 18, 9));
			Link.Flush();
			TestTrue(TEXT("frozen geometry survives subsequent edits"), Mesh(17) == Canonical &&
				Mesh(19) == Mesh(18) && Native->GetStaticMesh().Get() == Mesh(18));

			TUniquePtr<FBlendityLinkApplier> Reconnected;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				Reconnected = MakeUnique<FBlendityLinkApplier>(World);
				Reconnected->Apply(Object(42));
				TestFalse(TEXT("inheritance gives no saved refresh proof"),
					Reconnected->CurrentRefreshMesh(42, Copy->GetStaticMesh().Get()));
				auto Legacy = Frame(R"({"t":"mesh","id":42})");
				Legacy.bin = BlenditySceneFixture::Stairs(4.f + Pass);
				Reconnected->Apply(Legacy);
				Reconnected->Flush();
				auto* Actor = CastChecked<AStaticMeshActor>(Reconnected->Alive(42));
				TestTrue(TEXT("native copy still follows on reconnect"),
					Copy->GetStaticMesh() == Actor->GetStaticMeshComponent()->GetStaticMesh());
				TestTrue(TEXT("persistent placement still independent"), Persistent->GetStaticMesh().Get() == Saved &&
					Saved->GetBounds().BoxExtent.Equals(SavedBounds));
				TestTrue(TEXT("unlinked placement stays detached"), Mesh(47) == First);
			}
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityManagedSnapshotTest, "Blendity.LiveLink.ManagedSnapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityManagedSnapshotTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")))
	{
		AddInfo(TEXT("Requires -BlendityDisposableMaps in a scratch project."));
		return true;
	}
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) return false;
	const FString Path = FPaths::ProjectSavedDir() / (FGuid::NewGuid().ToString() + TEXT(".pair"));
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*Path);
		IFileManager::Get().Delete(*(Path + TEXT(".pending")));
	};
	const std::string Project(32, 'a'), Branch(32, 'b'), Scene(32, 'c');
	const auto Pair = Project + "/" + Branch + "/" + Scene;
	const auto Scope = R"("project":")" + Project + R"(","branch":")" + Branch + R"(","scene":")" + Scene + R"(")";
	const std::string Header = R"("peer":"peer","session":"session")";
	TUniquePtr<FBlendityLinkApplier> Link;
	auto Send = [&](const std::string& Line, float Width = 0.f)
	{
		blendity_link::Message M;
		TestTrue(TEXT("parse sender envelope"), blendity_link::parse_json(Line.data(), Line.size(), M.json));
		M.type = M.json["t"].str;
		if (Width) M.bin = BlenditySceneFixture::Stairs(Width);
		Link->Apply(M);
	};
	auto Mesh = [&](int64 Id) -> UStaticMesh*
	{
		auto* Actor = Cast<AStaticMeshActor>(Link->Alive(Id));
		return Actor ? Actor->GetStaticMeshComponent()->GetStaticMesh().Get() : nullptr;
	};
	auto Snapshot = [&](int64 Id, const std::string& Mode, float Width)
	{
		Send(R"({"t":"mesh","id":)" + std::to_string(Id) +
			R"(,"topology":1,"verts":6,"meshSource":"mesh_17","instanceMode":")" + Mode + R"("})", Width);
	};
	UStaticMesh* Frozen = nullptr;
	UStaticMesh* Detached = nullptr;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		Link = MakeUnique<FBlendityLinkApplier>(World);
		Link->InheritedPair = Pair;
		Link->ProjectSync = MakeShared<FBlendityProjectSync>();
		auto& Sync = *Link->ProjectSync;
		Sync.Path = Path;
		Sync.State.pair = Pair;
		if (Pass)
		{
			FString Bytes;
			if (!FFileHelper::LoadFileToString(Bytes, *Path) || !Sync.State.load(TCHAR_TO_UTF8(*Bytes))) return false;
		}
		blendity_link::project126::offer(Link->Session, "Unreal", "peer", {}, Pair);
		Send(R"({"t":"ll125","v":1,"ready":true,"scene":")" + Scene + R"(",)" + Header + "}");
		Send(R"({"t":"sync126","mode":"protect",)" + Scope + "," + Header + "}");
		Send(R"({"t":"sync","scene":"Room","objects":4,"playing":false})");
		for (int64 Id = 17; Id <= 20; ++Id)
			Send(R"({"t":"object","kind":"mesh","materials":[1,2],"id":)" + std::to_string(Id) + "}");
		// The sender queues detached placements first. Mesh workers may finish after sync_end.
		Snapshot(19, "frozen", 1.f + Pass);
		Send(R"({"t":"sync_end"})");
		Snapshot(20, "unlinked", 1.f + Pass);
		auto* Previous = Mesh(17);
		Send(R"({"t":"mesh","id":17,"meshSource":"mesh_17","instanceMode":"follow","peer":"foreign"})", 9.f);
		TestTrue(TEXT("foreign snapshot refused"), Mesh(17) == Previous);
		Snapshot(17, "follow", 1.f + Pass);
		Snapshot(18, "follow", 1.f + Pass);
		Link->Flush();
		TestTrue(TEXT("snapshot binds before any edit"), Mesh(17) && Mesh(17) != Previous && Mesh(18) == Mesh(17));
		if (!Pass)
		{
			Frozen = Mesh(19);
			Detached = Mesh(20);
		}
		TestTrue(TEXT("held snapshots survive reconnect"), Frozen && Detached && Mesh(19) == Frozen &&
			Mesh(20) == Detached && Frozen != Mesh(17) && Detached != Mesh(17) && Sync.State.records[20].unlinked);
		auto* Before = Mesh(17);
		Snapshot(17, "follow", 9.f);
		TestTrue(TEXT("snapshot cannot replay over an accepted body"), Mesh(17) == Before);
	}
	const auto Unlink = [&](const std::string& Source)
	{
		Send(R"({"t":"mesh","id":18,"instanceMode":"unlinked",)" + Source + Header +
			R"(,"revision126":{"type":"revision126",)" + Scope +
			R"(,"object":"18","component":"mesh","asset":"","revision":"9","op":"final"}})", 2.f);
	};
	auto& Record = Link->ProjectSync->State.records[18];
	for (const char* Source : {"", R"("meshSource":"mesh_999",)", R"("meshSource":"mesh_19",)", R"("meshSource":"mesh_18",)"})
	{
		Unlink(Source);
		TestTrue(TEXT("invalid detach keeps binding and revision available"), !Record.unlinked &&
			!Record.high.count("mesh") && Link->Followers.FindRef(18) == 17 && !Link->Held.Contains(18));
	}
	Unlink(R"("meshSource":"mesh_17",)");
	TestTrue(TEXT("right source can retry the same revision"), Record.unlinked &&
		Record.high["mesh"] == 9 && Link->Held.Contains(18) && !Link->Followers.Contains(18));
	Link->ClearPreviews();
	return true;
}
#endif
