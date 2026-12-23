// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkClient.h"
#include <algorithm>
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/PackageName.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "IPAddress.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityJoinedReceiver, "Blendity.LiveLink.JoinedReceiver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityJoinedReceiver::RunTest(const FString&)
{
	// Creating two maps is destructive. Only run in the dedicated disposable project.
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")))
	{
		AddInfo(TEXT("Skipped map replacement. Use -BlendityDisposableMaps in an empty sandbox."));
		return true;
	}
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!TestNotNull(TEXT("initial editor map"), World)) return false;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	AActor* Native = World->SpawnActor<AActor>(Params);
	if (!Native) return false;
	Native->Tags.Add(TEXT("BlendityLiveLink"));
	Native->Tags.Add(TEXT("BlendityId:42"));
	Native->Tags.Add(TEXT("BlendityKind:mesh"));
	Native->SetActorLabel(TEXT("Native"), false);
	World->GetOutermost()->SetDirtyFlag(false);

	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FSocket* Listener = Sockets->CreateSocket(NAME_Stream, TEXT("Blendity test"), false);
	if (!Listener) return false;
	FSocket* Peer = nullptr;
	FBlendityLinkClient Client;
	Client.bAutoConnect = false;
	ON_SCOPE_EXIT
	{
		Client.Shutdown();
		if (Peer) Sockets->DestroySocket(Peer);
		Sockets->DestroySocket(Listener);
	};
	auto Address = Sockets->CreateInternetAddr();
	Address->SetIp(0x7f000001);
	Address->SetPort(0);
	if (!Listener->Bind(*Address) || !Listener->Listen(2)) return false;
	Listener->GetAddress(*Address);
	auto Pump = [&](auto Ready)
	{
		const double End = FPlatformTime::Seconds() + 2;
		do
		{
			Client.Tick();
			if (Ready()) return true;
			FPlatformProcess::Sleep(0.001f);
		} while (FPlatformTime::Seconds() < End);
		AddError(Client.Status);
		return false;
	};
	auto Accept = [&]() -> std::string
	{
		if (!Pump([&]() { return Client.IsConnected(); })) return {};
		Peer = Listener->Accept(TEXT("Test peer"));
		if (!Peer) return {};
		uint8 Bytes[512];
		blendity_link::Stream Stream;
		blendity_link::Message M;
		while (!Stream.next(M))
		{
			int32 Count = 0;
			if (Stream.pending() >= 512 || !Peer->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromSeconds(2)) ||
				!Peer->Recv(Bytes, sizeof(Bytes), Count) || Count <= 0) return {};
			Stream.feed(Bytes, Count);
		}
		const auto& Offer = M.json["ll125"].str;
		if (Offer.rfind("1|", 0) != 0 || Offer.find('|', 2) == std::string::npos) return {};
		for (const char* Key : {"ack=1", "lights=1", "environment=1", "probes=1", "materials=1", "edits=1"})
			TestTrue(TEXT("joined capability"), Offer.find(Key) != std::string::npos);
		return Offer.substr(2, Offer.find('|', 2) - 2);
	};
	auto Send = [&](const std::string& Data)
	{
		int32 Count = 0;
		const int32 Expected = Client.Messages + static_cast<int32>(std::count(Data.begin(), Data.end(), '\n'));
		return Peer->Send(reinterpret_cast<const uint8*>(Data.data()), static_cast<int32>(Data.size()), Count) &&
			Count == static_cast<int32>(Data.size()) && Pump([&]() { return Client.Messages == Expected; });
	};
	if (!Client.ConnectTo(Address->GetPort())) return false;
	const std::string Id = Accept();
	if (Id.empty()) return false;
	const std::string Bind = R"({"t":"ll125","peer":")" + Id + R"(","v":1,"scene":"room","session":"one","ready":true})" "\n";
	if (!Send(Bind + R"({"t":"sync"}
{"t":"object","id":42,"kind":"mesh","name":"Preview","materials":[7]}
{"t":"object","id":43,"kind":"empty","name":"Wall","position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]}
{"t":"sync_end"}
)")) return false;
	auto* Link = Client.GetApplier();
	FString Reason;
	TestTrue(TEXT("clean destination"), Link->CanWrite(Reason));
	TestTrue(TEXT("transient preview"), Link->Alive(42) && Link->Alive(42)->HasAnyFlags(RF_Transient));
	TestTrue(TEXT("copied tags are inert"), Link->Alive(42) != Native && Native->GetActorLabel() == TEXT("Native"));
	TestTrue(TEXT("copy and reverse actions"), Link->Actions().Num() >= 2);
	for (const TCHAR* Command : {TEXT("Blendity.Bake.Check"), TEXT("Blendity.Atlas.Inspect"), TEXT("Blendity.Capture")})
		TestNotNull(Command, IConsoleManager::Get().FindConsoleObject(Command));
	const std::string Header = R"("v":1,"version":1,"peer":")" + Id + R"(","scene":"room","session":"one")";
	if (!Send(R"({"t":"ll125_edit_base","feature":"edits",)" + Header +
		R"(,"project":"room","sequence":"9","origin":")" + Id + R"(","id":"43","target":"v1/room/object/43/root","topology":"7","field":"transform","base":"7","bases":{"transform":"7"}})" "\n")) return false;
	AActor* Wall = Link->Alive(43);
	if (!TestNotNull(TEXT("editable wall"), Wall)) return false;
	GEditor->SelectNone(false, true);
	GEditor->SelectActor(Wall, true, false);
	Wall->SetActorLocation(FVector(0, 100, 0));
	const auto Action = Link->Actions().FindRef(TEXT("Propose selected actor edits"));
	const FString Result = Client.RunAction(Action);
	if (!TestTrue(*Result, Result.StartsWith(TEXT("Sent")))) return false;
	Client.Tick();
	blendity_link::Stream Return;
	blendity_link::Message Edit;
	if (!Pump([&]()
	{
		uint32 Pending = 0;
		if (!Peer->HasPendingData(Pending)) return false;
		uint8 Buffer[1024];
		int32 Read = 0;
		if (!Peer->Recv(Buffer, sizeof(Buffer), Read)) return false;
		Return.feed(Buffer, Read);
		return Return.next(Edit);
	})) return false;
	TestTrue(TEXT("reverse proposal on bound connection"), Edit.type == "ll125_proposal" && Edit.json["peer"].str == Id &&
		Edit.json["changes"].size() == 1 && Edit.json["changes"][0]["field"].str == "transform");
	TestTrue(TEXT("no duplicate pending proposal"), Client.RunAction(Action).StartsWith(TEXT("Action refused")));
	const auto& Change = Edit.json["changes"][0];
	TestTrue(TEXT("authored transform only"), Edit.json["sequence"].str == "9" &&
		Change["target"].str == "v1/room/object/43/root" && Change["base"].str == "7" &&
		Change["value"].str == "[1,0,0,0,0,0,1,1,1,1]");
	if (!Send(R"({"t":"ll125_ack","feature":"edits",)" + Header +
		R"(,"kind":"ack","project":"room","origin":")" + Id + R"(","sequence":"9","status":"applied","revision":"8"})" "\n" +
		R"({"t":"ll125_edit_base","feature":"edits",)" + Header +
		R"(,"project":"room","sequence":"10","origin":")" + Id + R"(","id":"43","target":"v1/room/object/43/root","topology":"7","field":"transform","base":"8","bases":{"transform":"8"}})" "\n"))
		return false;
	TestTrue(TEXT("authoritative baseline"), Client.RunAction(Action).Contains(TEXT("No supported change")));
	if (!Send(R"({"t":"transform","id":43,"position":[-2,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]})" "\n"))
		return false;
	TestTrue(TEXT("incoming transform not echoed"), Wall->GetActorLocation().Equals(FVector(0, 200, 0)) &&
		Client.RunAction(Action).StartsWith(TEXT("Action refused")));
	GEditor->SelectNone(false, true);
	const std::string Material = R"({"t":"ll125_materials","feature":"materials",)" + Header +
		R"(,"owner":"42","revision":"1","key":7,"surface":{"version":1,"scale":[1,1],"offset":[0,0]},"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}})" "\n";
	const std::string Lights = R"({"t":"ll125_lights","feature":"lights",)" + Header +
		R"(,"owner":"43","revision":"2","body":{"type":"lights","lights":[]}})" "\n";
	std::string Malformed = Material;
	Malformed.replace(Malformed.find("\"42\""), 4, "\"bad\"");
	if (!Send(Malformed + Material + Material + Lights)) return false;
	for (const char* Expected : {"applied", "rejected", "applied"})
	{
		if (!Pump([&]()
		{
			if (Return.next(Edit)) return true;
			uint32 Pending = 0;
			if (!Peer->HasPendingData(Pending)) return false;
			uint8 Buffer[1024];
			int32 Read = 0;
			if (!Peer->Recv(Buffer, sizeof(Buffer), Read)) return false;
			Return.feed(Buffer, Read);
			return Return.next(Edit);
		})) return false;
		TestEqual(TEXT("receipt message"), FString(UTF8_TO_TCHAR(Edit.type.c_str())), FString(TEXT("ll125_ack")));
		TestEqual(*FString::Printf(TEXT("receipt for %s"), UTF8_TO_TCHAR(Edit.json["feature"].str.c_str())),
			FString(UTF8_TO_TCHAR(Edit.json["status"].str.c_str())), FString(UTF8_TO_TCHAR(Expected)));
	}
	auto* Preview = Cast<AStaticMeshActor>(Link->Alive(42));
	TestTrue(TEXT("material bound on receiver"), Preview && Preview->GetStaticMeshComponent()->GetMaterial(0));
	World->GetOutermost()->SetDirtyFlag(true);
	TestFalse(TEXT("dirty destination"), Link->CanWrite(Reason));
	World->GetOutermost()->SetDirtyFlag(false);
	World->GetCurrentLevel()->bLocked = true;
	TestFalse(TEXT("locked destination"), Link->CanWrite(Reason));
	World->GetCurrentLevel()->bLocked = false;
	if (!Send("{\"t\":\"sync\"}\n")) return false;
	TestFalse(TEXT("partial snapshot"), Link->CanWrite(Reason));
	if (!FAutomationEditorCommonUtils::CreateNewMap()) return false;
	Client.Tick();
	Sockets->DestroySocket(Peer);
	Peer = nullptr;
	const std::string Next = Accept();
	if (Next.empty()) return false;
	TestTrue(TEXT("fresh connection"), Next != Id && Client.GetApplier()->ObjectCount() == 0);
	if (!Send(Bind + "{\"t\":\"sync\"}\n{\"t\":\"sync_end\"}\n")) return false;
	TestFalse(TEXT("old peer rejected"), Client.GetApplier()->CanWrite(Reason));
	std::string Fresh = Bind;
	Fresh.replace(Fresh.find(Id), Id.size(), Next);
	if (!Send(Fresh + R"({"t":"sync"}
{"t":"object","id":42,"kind":"mesh","name":"FloorA","materials":[7]}
{"t":"object","id":43,"kind":"mesh","name":"FloorB","materials":[7],"position":[3,0,0]}
{"t":"sync_end"}
)")) return false;
	TestTrue(TEXT("fresh map recovers"), Client.GetApplier()->CanWrite(Reason));
	// Exercise the real copy action on two previews backed by one known editor mesh.
	World = GEditor->GetEditorWorldContext().World();
	const FString Room = TEXT("/Game/BlendityStage/Owners_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("fixture mesh"), Cube)) return false;
	const auto Copy = Client.GetApplier()->Actions().FindRef(TEXT("Copy selected mesh"));
	GEditor->Exec(World, TEXT("Blendity.Mesh.Copy /Game/BlendityStage v1/room/asset/sharedfloor 1 floor1 generate classic /Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"));
	for (const int64 Owner : {42, 43})
	{
		auto* Floor = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(Owner));
		if (!TestNotNull(TEXT("floor preview"), Floor)) return false;
		Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Floor->Tags.Add(TEXT("GameplayFloor"));
		Floor->Tags.Add(TEXT("BlendityId:999"));
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Floor, true, false);
		const FString Status = Client.RunAction(Copy);
		if (!TestTrue(*Status, Status.Contains(TEXT(" copied.")))) return false;
		if (!TestTrue(TEXT("save owner"), UEditorLoadingAndSavingUtils::SaveMap(World, Room))) return false;
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Floor, true, false);
		const FString Duplicate = Client.RunAction(Copy);
		if (!TestTrue(*Duplicate, Duplicate.Contains(TEXT("Ambiguous owner")))) return false;
	}
	Client.Disconnect();
	Client.Shutdown();
	auto VerifyOwners = [this](UWorld* Level)
	{
		TSet<FName> Owners;
		UStaticMesh* Shared = nullptr;
		int32 Count = 0;
		for (TActorIterator<AStaticMeshActor> It(Level); It; ++It)
		{
			++Count;
			TestFalse(TEXT("durable"), It->HasAnyFlags(RF_Transient));
			TestTrue(TEXT("user tag retained"), It->ActorHasTag(TEXT("GameplayFloor")));
			TestFalse(TEXT("no preview marker"), It->ActorHasTag(TEXT("BlendityLiveLink")));
			TestFalse(TEXT("no preview kind"), It->ActorHasTag(TEXT("BlendityKind:mesh")));
			int32 Ids = 0;
			for (const FName& Tag : It->Tags)
				if (Tag.ToString().StartsWith(TEXT("BlendityId:")))
				{
					++Ids;
					Owners.Add(Tag);
				}
			TestEqual(TEXT("single owner"), Ids, 1);
			UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh().Get();
			if (!Shared) Shared = Mesh;
			TestTrue(TEXT("shared saved asset"), Mesh && Mesh == Shared && Mesh->GetPathName().StartsWith(TEXT("/Game/BlendityStage/")));
		}
		TestEqual(TEXT("two durable actors"), Count, 2);
		TestTrue(TEXT("both receiver IDs"), Owners.Contains(FName(TEXT("BlendityId:42"))) && Owners.Contains(FName(TEXT("BlendityId:43"))));
	};
	VerifyOwners(World);
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room) || !FAutomationEditorCommonUtils::CreateNewMap()) return false;
	const FString Filename = FPackageName::LongPackageNameToFilename(Room, FPackageName::GetMapPackageExtension());
	UWorld* Reopened = UEditorLoadingAndSavingUtils::LoadMap(Filename);
	if (!TestNotNull(TEXT("reload saved owners"), Reopened)) return false;
	VerifyOwners(Reopened);
	AddInfo(Room);
	return true;
}
#endif
