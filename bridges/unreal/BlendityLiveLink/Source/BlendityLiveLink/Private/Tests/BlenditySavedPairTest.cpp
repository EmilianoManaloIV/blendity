// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityProjectSync.h"
#include "BlenditySceneFixture.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EditorLevelUtils.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlenditySavedPairTest, "Blendity.LiveLink.SavedPair1423",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlenditySavedPairTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")))
	{
		AddInfo(TEXT("Skipped. Requires -BlendityDisposableMaps in a disposable project."));
		return true;
	}
	const FString Key = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Room = TEXT("/Game/BlendityStage/Pair_") + Key;
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) return false;
	ULevel* Main = World->GetCurrentLevel();
	auto* Other = UEditorLevelUtils::CreateNewStreamingLevel(ULevelStreamingAlwaysLoaded::StaticClass(),
		Room + TEXT("_Other"), false);
	if (!Other || !Other->GetLoadedLevel()) return false;
	World->SetCurrentLevel(Main);
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;

	const FString Family = TEXT("v1/room/asset/") + Key;
	const FString RevisionTwo = TEXT("/Game/BlendityStage/SM_Blendity_") + FMD5::HashAnsiString(*Family) + TEXT("_2");
	const std::string Scene(32, 'c'), Project(32, 'a'), Branch(32, 'b');
	const auto Copy = FBlendityLinkApplier::Actions().FindRef(TEXT("Copy selected mesh"));
	const auto Refresh = FBlendityLinkApplier::Actions().FindRef(TEXT("Refresh saved mesh"));
	if (!Copy || !Refresh) return false;
	UStaticMeshComponent* Target = nullptr;
	UStaticMesh* Original = nullptr;
	int32 Connection = 0;
	auto Attempt = [&](const std::string& ProjectId, const std::string& BranchId, bool First, bool Allowed)
	{
		FBlendityLinkApplier Link(World);
		const std::string Peer = "peer" + std::to_string(++Connection);
		const std::string Header = R"("peer":")" + Peer + R"(","session":"session","scene":")" + Scene + "\"";
		auto Frame = [this](const std::string& Text)
		{
			blendity_link::Message M;
			TestTrue(TEXT("parse fixture"), blendity_link::parse_json(Text.data(), Text.size(), M.json));
			M.type = M.json["t"].str;
			return M;
		};
		// Supply the local configuration in memory. Never touch the editor's pairing file.
		if (!ProjectId.empty())
		{
			Link.InheritedPair = ProjectId + "/" + BranchId + "/" + Scene;
			Link.ProjectSync = MakeShared<FBlendityProjectSync>();
			Link.ProjectSync->State.pair = Link.InheritedPair;
		}
		Link.Session.offer("Unreal", Peer, {});
		Link.Apply(Frame(R"({"t":"ll125","v":1,"ready":true,)" + Header + "}"));
		if (Link.ProjectSync)
		{
			std::string Pair;
			if (!TestFalse(TEXT("unbound pair refused"), Link.ReadRefreshPair(Pair))) return false;
			Link.Apply(Frame(R"({"t":"sync126","mode":"protect","project":")" + ProjectId +
				R"(","branch":")" + BranchId + "\"," + Header + "}"));
			if (!Link.ReadRefreshPair(Pair) || Pair != Link.InheritedPair) return false;
		}
		Link.Apply(Frame(R"({"t":"sync"})"));
		Link.Apply(Frame(R"({"t":"object","kind":"mesh","id":42,"name":"Floor","materials":[1,2]})"));
		auto Mesh = Frame(R"({"t":"mesh","id":42})");
		Mesh.bin = BlenditySceneFixture::Stairs(First ? 1.f : 2.f, false, false);
		Link.Apply(Mesh);
		Link.Apply(Frame(R"({"t":"sync_end"})"));
		Link.Flush();
		FString Reason;
		if (!Link.Alive(42) || !Link.CanWrite(Reason)) return false;
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Link.Alive(42), true, false);
		const FString Options = FString::Printf(TEXT("Blendity.Mesh.Copy /Game/BlendityStage %s %d pair generate classic /Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"),
			*Family, First ? 1 : 2);
		GEditor->Exec(World, *Options);
		const bool Applied = (First ? Copy : Refresh)(Link, Reason);
		GEditor->SelectNone(false, true);
		Link.ClearPreviews();
		if (!TestTrue(*Reason, Applied == Allowed)) return false;
		if (First) return true;
		if (Allowed) return Target->GetStaticMesh().Get() != Original && FPackageName::DoesPackageExist(RevisionTwo);
		return TestTrue(TEXT("scope refusal before package creation"), Reason.Contains(TEXT("Refresh needs")) &&
			!FPackageName::DoesPackageExist(RevisionTwo) && Target->GetStaticMesh().Get() == Original &&
			!World->GetOutermost()->IsDirty());
	};
	if (!Attempt(Project, Branch, true, true) || !UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		if (!It->HasAnyFlags(RF_Transient) && It->ActorHasTag(TEXT("BlendityId:42")))
			Target = It->GetStaticMeshComponent();
	if (!Target) return false;
	Original = Target->GetStaticMesh().Get();
	World->SetCurrentLevel(Other->GetLoadedLevel());
	if (World->GetCurrentLevel() == Main) return false;
	World->SetCurrentLevel(Main);
	if (!IsValid(Target) || !Original || World->GetCurrentLevel() != Main) return false;
	return Attempt(Project, std::string(32, 'd'), false, false) &&
		Attempt(std::string(32, 'e'), Branch, false, false) &&
		Attempt({}, {}, false, false) && Attempt(Project, Branch, false, true);
}
#endif
