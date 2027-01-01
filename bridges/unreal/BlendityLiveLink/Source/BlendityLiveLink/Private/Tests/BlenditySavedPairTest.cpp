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
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Tests/AutomationEditorCommon.h"
#include "StaticMeshCompiler.h"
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
		if (Link.ProjectSync)
		{
			const auto Offer = blendity_link::project126::offer(Link.Session, "Unreal", Peer, {}, Link.InheritedPair);
			Link.ProjectSync->bHistoryOffered = Offer.find(",history127=1") != std::string::npos;
			Link.ProjectSync->Path = FPaths::ProjectSavedDir() / (Key + TEXT(".history"));
		}
		else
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
		if (First)
		{
			const std::string Poll = R"({"t":"referencePoll127","project":")" + ProjectId +
				R"(","branch":")" + BranchId + R"(","request":"1","offset":0,)" + Header + "}";
			auto Stale = Poll;
			Stale.replace(Stale.find(BranchId), BranchId.size(), std::string(32,'d'));
			Link.Apply(Frame(Stale));
			if (!TestTrue(TEXT("foreign request cannot read a saved level"), Link.Outbound.empty())) return false;
			Link.Apply(Frame(Poll));
			if (!TestTrue(TEXT("one grant for generated-only scene"), !Link.Outbound.empty() &&
				Link.Outbound.size() <= 4096 && Link.Outbound.back() == '\n')) return false;
			const auto Response = Frame(Link.Outbound);
			FString Document;
			if (!TestTrue(TEXT("partial inventory cannot delete absent native references"),
				Response.type == "referenceChunk127" && Response.json["request"].str == "1" &&
				Response.json["peer"].str == Peer && Response.json["session"].str == "session" &&
				Response.json["offset"].num == 0 &&
				FBase64::Decode(UTF8_TO_TCHAR(Response.json["data"].str.c_str()),Document) &&
				Document == TEXT("{\"complete\":false,\"rows\":[],\"deleted\":[]}") &&
				Response.json["total"].num == Document.Len())) return false;
			Link.Outbound.clear();
			Link.Apply(Frame(Poll));
			if (!TestTrue(TEXT("replayed grant ignored"), Link.Outbound.empty())) return false;

			auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (!Cube) return false;
			UStaticMesh* PendingMeshes[] = {Cube};
			FStaticMeshCompilingManager::Get().FinishCompilation(PendingMeshes);
			auto* Native = World->SpawnActor<AStaticMeshActor>();
			if (!Native) return false;
			auto* Body = Native->GetStaticMeshComponent();
			Body->SetMobility(EComponentMobility::Movable);
			if (!Body->SetStaticMesh(Cube)) return false;
			Body->SetVisibility(false);
			const FString Id = Native->GetActorInstanceGuid().ToString(EGuidFormats::Digits);
			if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
			auto Request = [&](char Ticket)
			{
				auto Next = Poll;
				const std::string Field = "\"request\":\"";
				Next[Next.find(Field) + Field.size()] = Ticket;
				Link.Outbound.clear();
				Link.Apply(Frame(Next));
			};
			Request('2');
			if (!TestFalse(TEXT("hidden native mesh captured"), Link.Outbound.empty())) return false;
			FEditorDelegates::OnDeleteActorsBegin.Broadcast();
			const bool bDestroyed = World->EditorDestroyActor(Native, true);
			FEditorDelegates::OnDeleteActorsEnd.Broadcast();
			if (!bDestroyed) return false;
			Request('3');
			if (!TestTrue(TEXT("dirty level pauses evidence"), Link.Outbound.empty())) return false;
			if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
			Request('4');
			const auto Removal = Frame(Link.Outbound);
			if (!TestTrue(TEXT("saved native Delete reaches partial inventory"),
				FBase64::Decode(UTF8_TO_TCHAR(Removal.json["data"].str.c_str()), Document) &&
				Document.StartsWith(TEXT("{\"complete\":false,\"rows\":[],\"deleted\":[{\"object\":\"") + Id + TEXT("\""))))
				return false;
			Link.Outbound.clear();
			Link.Apply(Frame(R"({"t":"save1549","autosaves":false,"epoch":"test"})"));
			Request('5');
			if (!TestTrue(TEXT("first saved-only grant contains no generated actors"),
				FBase64::Decode(UTF8_TO_TCHAR(Frame(Link.Outbound).json["data"].str.c_str()), Document) &&
				Document == TEXT("{\"complete\":false,\"rows\":[],\"deleted\":[]}"))) return false;
			Link.Apply(Frame(R"({"t":"savedAck1549","request":"5"})"));
			Link.Outbound.clear();
			auto* Local = World->SpawnActor<AStaticMeshActor>();
			if (!Local) return false;
			Local->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			if (!Local->GetStaticMeshComponent()->SetStaticMesh(Cube)) return false;
			Local->SetActorLabel(TEXT("Saved native"));
			const int32 Initial = Link.ProjectSync->ReferenceVisits();
			Link.ProjectSync->ReferenceSaveTest(Main->GetOutermost(), SAVE_FromAutosave, true);
			Link.ProjectSync->ReferenceSaveTest(Main->GetOutermost(), SAVE_KeepDirty, true);
			Link.ProjectSync->ReferenceSaveTest(Main->GetOutermost(), 0, false);
			Link.ProjectSync->ReferenceSaveTest(Other->GetLoadedLevel()->GetOutermost(), 0, true);
			for (int32 I = 0; I < 50; ++I) Link.ProjectSync->Poll(Link);
			if (!TestTrue(TEXT("idle and edits do not enumerate or send"),
				Initial == Link.ProjectSync->ReferenceVisits() && Link.Outbound.empty())) return false;
			if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
			Link.ProjectSync->Poll(Link);
			if (!TestTrue(TEXT("map save wakes the sender once"), Link.Outbound == "{\"t\":\"saved1549\"}\n")) return false;
			Local->SetActorLabel(TEXT("Unsaved change"));
			const int32 AfterSave = Link.ProjectSync->ReferenceVisits();
			Request('6');
			if (!TestTrue(TEXT("poll reads only saved geometry while level is dirty"),
				FBase64::Decode(UTF8_TO_TCHAR(Frame(Link.Outbound).json["data"].str.c_str()), Document) &&
				Document.Contains(TEXT("Saved native")) && !Document.Contains(TEXT("Unsaved change")) &&
				AfterSave == Link.ProjectSync->ReferenceVisits())) return false;
			Link.Apply(Frame(R"({"t":"savedAck1549","request":"6"})"));
			Link.Outbound.clear();
			Local->SetActorLabel(TEXT("Saved native"));
			if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
			Link.ProjectSync->Poll(Link);
			if (!TestTrue(TEXT("unchanged save stays silent"), Link.Outbound.empty())) return false;
			Request('7');
			if (!TestTrue(TEXT("acknowledged rows never repeat on a fresh grant"),
				FBase64::Decode(UTF8_TO_TCHAR(Frame(Link.Outbound).json["data"].str.c_str()), Document) &&
				Document == TEXT("{\"complete\":false,\"rows\":[],\"deleted\":[]}"))) return false;
			Link.Outbound.clear();
			Link.Apply(Frame(R"({"t":"save1549","autosaves":true,"epoch":"test"})"));
			Local->SetActorLabel(TEXT("Eligible autosave"));
			Link.ProjectSync->ReferenceSaveTest(Main->GetOutermost(), SAVE_FromAutosave | SAVE_KeepDirty, true);
			Link.ProjectSync->Poll(Link);
			if (!TestTrue(TEXT("opted in autosave signals a change"), Link.Outbound == "{\"t\":\"saved1549\"}\n")) return false;
			Request('8');
			if (!TestTrue(TEXT("changed saved row survives until acknowledged"),
				FBase64::Decode(UTF8_TO_TCHAR(Frame(Link.Outbound).json["data"].str.c_str()), Document) &&
				Document.Contains(TEXT("Eligible autosave")))) return false;
			Link.Apply(Frame(R"({"t":"savedAck1549","request":"8"})"));
			Link.Apply(Frame(R"({"t":"save1549","autosaves":false,"epoch":"restart"})"));
			Request('9');
			if (!TestTrue(TEXT("new sender epoch receives saved baseline"),
				FBase64::Decode(UTF8_TO_TCHAR(Frame(Link.Outbound).json["data"].str.c_str()), Document) &&
				Document.Contains(TEXT("Eligible autosave")))) return false;
			Link.Outbound.clear();
			if (!World->EditorDestroyActor(Local, true) || !UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
		}
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Link.Alive(42), true, false);
		const FString Options = FString::Printf(TEXT("Blendity.Mesh.Copy /Game/BlendityStage %s %d pair generate classic /Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"),
			*Family, First ? 1 : 2);
		GEditor->Exec(World, *Options);
		const bool Applied = (First ? Copy : Refresh)(Link, Reason);
		GEditor->SelectNone(false, true);
		if (Allowed)
		{
			auto* PreviewActor = Cast<AStaticMeshActor>(Link.Alive(42));
			if (!PreviewActor) return false;
			auto* Body = PreviewActor->GetStaticMeshComponent();
			auto* Before = Body->GetStaticMesh().Get();
			const auto Baseline = Link.ProjectSync->State.save();
			const auto Scope = R"("project":")" + ProjectId + R"(","branch":")" + BranchId + R"(","scene":")" + Scene + "\"";
			std::string Revision = "7";
			auto Send = [&](bool Prepare)
			{
				const std::string Prefix = R"({"t":"mesh","id":42,"meshSource":"mesh_42","instanceMode":"follow","history127":true,"guard127":true,)";
				auto Packet = Frame(Prefix + (Prepare ? R"("prepare127":true,)" : "") +
					R"("peer":")" + Peer + R"(","session":"session","revision126":{"type":"revision126",)" +
					Scope + R"(,"object":"42","revision":")" + Revision + R"(","asset":"","component":"mesh","op":")" +
					(Prepare ? "preview" : "final") + "\"}}");
				Packet.bin = BlenditySceneFixture::Stairs(3.f, false, false);
				Link.Outbound.clear();
				Link.Apply(Packet);
			};
			auto Receipt = [&](const char* Status)
			{
				if (Link.Outbound.empty()) return false;
				const auto Ack = Frame(Link.Outbound);
				return Ack.type == "ll125_ack" && Ack.json["status"].str == Status &&
					Ack.json["feature"].str == "history127" && Ack.json["owner"].str == "42" &&
					Ack.json["revision"].str == Revision && Ack.json["scene"].str == Scene &&
					Ack.json["peer"].str == Peer && Ack.json["session"].str == "session";
			};
			for (int32 Retry = 0; Retry < 2; ++Retry)
			{
				Send(true);
				if (!TestTrue(TEXT("lost prepare reply can be retried without changing live geometry or revision"),
					Receipt("prepared") && Frame(Link.Outbound).json["phase"].str == "prepare" &&
					Before && Body->GetStaticMesh().Get() == Before && Body->IsVisible() &&
					Link.ProjectSync->State.save() == Baseline && Link.ProjectSync->State.pending.empty())) return false;
			}
			// The first connection ends before a final. Retry after reconnect and reject a stale replay.
			if (!First)
			{
				PreviewActor->Tags.Add(TEXT("BlendityLocalOverride"));
				Send(false);
				PreviewActor->Tags.Remove(TEXT("BlendityLocalOverride"));
				if (!TestTrue(TEXT("guarded final refuses new local override"),
					Receipt("rejected") && Frame(Link.Outbound).json["phase"].str == "final" &&
					Body->GetStaticMesh().Get() == Before)) return false;
				Send(false);
				if (!TestTrue(TEXT("removed override cannot revive refused revision"),
					Link.Outbound.empty() && Body->GetStaticMesh().Get() == Before)) return false;
				Revision = "8";
				Send(true);
				if (!TestTrue(TEXT("new prepare after refusal"), Receipt("prepared") &&
					Frame(Link.Outbound).json["phase"].str == "prepare" &&
					Body->GetStaticMesh().Get() == Before)) return false;
				Send(false);
				if (!TestTrue(TEXT("reconnected final publishes exactly once"), Receipt("applied") && Body->GetStaticMesh().Get() != Before &&
					Link.ProjectSync->State.records.count(42) &&
					Link.ProjectSync->State.records.at(42).high.count("mesh") &&
					Link.ProjectSync->State.records.at(42).high.at("mesh") == 8)) return false;
				auto* Published = Body->GetStaticMesh().Get();
				Send(false);
				if (!TestTrue(TEXT("stale final does not publish twice"),
					Link.Outbound.empty() && Published && Body->GetStaticMesh().Get() == Published)) return false;
			}
		}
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
