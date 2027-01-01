// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkClient.h"
#include "LinkStaticAssets.h"
#include "StaticMeshCompiler.h"
#include "Components/LightComponent.h"
#include "Materials/MaterialInterface.h"
#include <algorithm>
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/Level.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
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
	const std::string Bind = R"({"t":"ll125","peer":")" + Id + R"(","v":1,"scene":"0123456789abcdef0123456789abcdef","session":"one","ready":true})" "\n";
	if (!Send(Bind + R"({"t":"sync"}
{"t":"object","id":42,"kind":"mesh","name":"Preview","materials":[7]}
{"t":"object","id":43,"kind":"empty","name":"Wall","position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]}
{"t":"sync_end","baseMeshes":1}
)")) return false;
	auto* Link = Client.GetApplier();
	TestTrue(TEXT("registration does not complete the delayed mesh"), Link->ImportingSnapshot());
	TestEqual(TEXT("applied progress"), Link->MeshProgress(), FString(TEXT("Meshes applied: 0 / 1")));
	if (!Send("{\"t\":\"mesh\",\"id\":42}\n")) return false;
	TestFalse(TEXT("rejected base releases import budget"), Link->ImportingSnapshot());
	TestTrue(TEXT("failed geometry stays unconfirmed"), Link->MeshProgress().Contains(TEXT("unconfirmed")));
	FString Reason;
	TestTrue(TEXT("clean destination"), Link->CanWrite(Reason));
	TestTrue(TEXT("transient preview"), Link->Alive(42) && Link->Alive(42)->HasAnyFlags(RF_Transient));
	TestTrue(TEXT("copied tags are inert"), Link->Alive(42) != Native && Native->GetActorLabel() == TEXT("Native"));
	TestTrue(TEXT("copy and reverse actions"), Link->Actions().Num() >= 2);
	for (const TCHAR* Command : {TEXT("Blendity.Bake.Check"), TEXT("Blendity.Atlas.Inspect"), TEXT("Blendity.Capture")})
		TestNotNull(Command, IConsoleManager::Get().FindConsoleObject(Command));
	const std::string Header = R"("v":1,"version":1,"peer":")" + Id + R"(","scene":"0123456789abcdef0123456789abcdef","session":"one")";
	if (!Send(R"({"t":"ll125_edit_base","feature":"edits",)" + Header +
		R"(,"project":"0123456789abcdef0123456789abcdef","sequence":"9","origin":")" + Id + R"(","id":"43","target":"v1/0123456789abcdef0123456789abcdef/object/43/root","topology":"7","field":"transform","base":"7","bases":{"transform":"7"}})" "\n")) return false;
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
		Change["target"].str == "v1/0123456789abcdef0123456789abcdef/object/43/root" && Change["base"].str == "7" &&
		Change["value"].str == "[1,0,0,0,0,0,1,1,1,1]");
	if (!Send(R"({"t":"ll125_ack","feature":"edits",)" + Header +
		R"(,"kind":"ack","project":"0123456789abcdef0123456789abcdef","origin":")" + Id + R"(","sequence":"9","status":"applied","revision":"8"})" "\n" +
		R"({"t":"ll125_edit_base","feature":"edits",)" + Header +
		R"(,"project":"0123456789abcdef0123456789abcdef","sequence":"10","origin":")" + Id + R"(","id":"43","target":"v1/0123456789abcdef0123456789abcdef/object/43/root","topology":"7","field":"transform","base":"8","bases":{"transform":"8"}})" "\n"))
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
	// Exercise the real copy action on two previews backed by identical incoming meshes.
	World = GEditor->GetEditorWorldContext().World();
	const FString Room = TEXT("/Game/BlendityStage/Owners_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	auto SendTriangle = [&](int64 OwnerId, float Width, const char* Center)
	{
		// Feed a single triangle with UV0 through the socket. Binary attachments
		// may contain newlines, so await one decoded message instead of counting LF.
		std::string Doc = R"({"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3}]}],)"
			R"("bufferViews":[{"byteOffset":0},{"byteOffset":36},{"byteOffset":72},{"byteOffset":96}],)"
			R"("accessors":[{"type":"VEC3","componentType":5126,"count":3,"bufferView":0},{"type":"VEC3","componentType":5126,"count":3,"bufferView":1},)"
			R"({"type":"VEC2","componentType":5126,"count":3,"bufferView":2},{"type":"SCALAR","componentType":5125,"count":3,"bufferView":3}]})";
		while (Doc.size() % 4) Doc += ' ';
		const float Vertices[] = {0,0,0, Width,0,0, 0,1,0, 0,0,1, 0,0,1, 0,0,1, 0,0, 1,0, 0,1};
		const uint32 Indices[] = {0,1,2};
		const uint32 BinSize = sizeof(Vertices) + sizeof(Indices);
		const uint32 DocSize = static_cast<uint32>(Doc.size());
		const uint32 GlbHeader[] = {0x46546c67, 2, 28 + DocSize + BinSize, DocSize, 0x4e4f534a};
		const uint32 BinHeader[] = {BinSize, 0x004e4942};
		std::string Frame = R"({"t":"mesh","id":)" + std::to_string(OwnerId) + R"(,"bin":)" + std::to_string(GlbHeader[2]) + "}\n";
		Frame.append(reinterpret_cast<const char*>(GlbHeader), sizeof(GlbHeader));
		Frame += Doc;
		Frame.append(reinterpret_cast<const char*>(BinHeader), sizeof(BinHeader));
		Frame.append(reinterpret_cast<const char*>(Vertices), sizeof(Vertices));
		Frame.append(reinterpret_cast<const char*>(Indices), sizeof(Indices));
		const int32 PreviousMessages = Client.Messages;
		int32 Sent = 0;
		if (!Peer->Send(reinterpret_cast<const uint8*>(Frame.data()), static_cast<int32>(Frame.size()), Sent) ||
			Sent != static_cast<int32>(Frame.size()) || !Pump([&]() { return Client.Messages == PreviousMessages + 1; })) return false;
		return Send(R"({"t":"collider","id":)" + std::to_string(OwnerId) +
			R"(,"shape":"box","size":[1,1,1],"center":[)" + Center + ",0,0]}\n");
	};
	const FString Family = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	auto Stage = [&](int32 Revision)
	{
		const FString Options = FString::Printf(TEXT("Blendity.Mesh.Copy /Game/BlendityStage v1/0123456789abcdef0123456789abcdef/asset/%s %d floor%d generate classic /Engine/EngineMaterials/DefaultMaterial.DefaultMaterial"), *Family, Revision, Revision);
		GEditor->Exec(World, *Options);
	};
	const auto Copy = Client.GetApplier()->Actions().FindRef(TEXT("Copy selected mesh"));
	Stage(1);
	for (const int64 Owner : {42, 43})
	{
		auto* Floor = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(Owner));
		if (!TestNotNull(TEXT("floor preview"), Floor)) return false;
		if (!SendTriangle(Owner, 1.f, "0")) return false;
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
	// The two copies share revision 1. Only the selected preview's owner may advance.
	const auto Refresh = Client.GetApplier()->Actions().FindRef(TEXT("Refresh saved mesh"));
	if (!TestTrue(TEXT("refresh action registered"), Refresh != nullptr)) return false;
	AStaticMeshActor* SavedA = nullptr;
	AStaticMeshActor* SavedB = nullptr;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		if (It->HasAnyFlags(RF_Transient)) continue;
		if (It->ActorHasTag(TEXT("BlendityId:42"))) SavedA = *It;
		if (It->ActorHasTag(TEXT("BlendityId:43"))) SavedB = *It;
	}
	if (!SavedA || !SavedB) return false;
	UStaticMeshComponent* Target = SavedA->GetStaticMeshComponent();
	UStaticMesh* OriginalMesh = Target->GetStaticMesh().Get();
	if (!TestTrue(TEXT("copies share revision one"), OriginalMesh &&
		SavedB->GetStaticMeshComponent()->GetStaticMesh().Get() == OriginalMesh)) return false;
	const FString OriginalPath = OriginalMesh->GetPathName();
	const FTransform OriginalTransform = SavedA->GetActorTransform();
	auto* SourceA = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(42));
	auto* Child = World->SpawnActor<APointLight>();
	if (!SourceA || !Child) return false;
	Child->Tags.Add(TEXT("ManualFixture"));
	Child->SetActorLocation(FVector(25, 35, 150));
	Child->AttachToActor(SavedA, FAttachmentTransformRules::KeepWorldTransform);
	if (!TestTrue(TEXT("manual child attached"), Child->GetAttachParentActor() == SavedA)) return false;
	const FTransform ChildTransform = Child->GetActorTransform();
	if (!SendTriangle(42, 1.25f, "-0.25")) return false;
	auto* NewPreview = SourceA->GetStaticMeshComponent()->GetStaticMesh().Get();
	if (!TestTrue(TEXT("received updated geometry"), NewPreview && NewPreview->HasAnyFlags(RF_Transient))) return false;
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
	auto RefreshA = [&]()
	{
		if (!GEditor->GetSelectedActors()->IsSelected(SourceA))
		{
			GEditor->SelectNone(false, true);
			GEditor->SelectActor(SourceA, true, false);
		}
		return Client.RunAction(Refresh);
	};
	const FString Stale = RefreshA();
	if (!TestTrue(*Stale, Stale.StartsWith(TEXT("Action refused")) &&
		Target->GetStaticMesh().Get() == OriginalMesh && !World->GetOutermost()->IsDirty())) return false;
	Stage(3);
	const FString Updated = RefreshA();
	UStaticMesh* Replacement = Target->GetStaticMesh().Get();
	if (!TestTrue(*Updated, Replacement && Replacement != OriginalMesh &&
		World->GetOutermost()->IsDirty())) return false;
	const FString ReplacementPath = Replacement->GetPathName();
	auto CheckBox = [&](UStaticMesh* Mesh, double Distance)
	{
		const auto* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
		return Body && Body->AggGeom.BoxElems.Num() == 1 &&
			FMath::IsNearlyEqual(Body->AggGeom.BoxElems[0].Center.Size(), Distance);
	};
	TestTrue(TEXT("only replacement has shifted collision"), CheckBox(OriginalMesh, 0.) && CheckBox(Replacement, 25.));
	auto CheckSwap = [&](UStaticMesh* Expected)
	{
		TestTrue(TEXT("same actor and component"), IsValid(SavedA) && SavedA->GetStaticMeshComponent() == Target &&
			Target->GetStaticMesh().Get() == Expected && SavedA->GetActorTransform().Equals(OriginalTransform));
		TestTrue(TEXT("other owner unchanged"), SavedB->GetStaticMeshComponent()->GetStaticMesh().Get() == OriginalMesh);
		TestTrue(TEXT("local tag and child unchanged"), SavedA->ActorHasTag(TEXT("GameplayFloor")) &&
			Child->GetAttachParentActor() == SavedA && Child->GetActorTransform().Equals(ChildTransform));
	};
	CheckSwap(Replacement);
	GEditor->UndoTransaction();
	CheckSwap(OriginalMesh);
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
	Stage(2);
	const FString Older = RefreshA();
	if (!TestTrue(*Older, Older.StartsWith(TEXT("Action refused")) && !World->GetOutermost()->IsDirty())) return false;
	CheckSwap(OriginalMesh);
	GEditor->RedoTransaction();
	CheckSwap(Replacement);
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, Room)) return false;
	Stage(3);
	const FString Repeated = RefreshA();
	if (!TestTrue(*Repeated, Repeated.StartsWith(TEXT("Action refused")) && !World->GetOutermost()->IsDirty())) return false;
	CheckSwap(Replacement);
	GEditor->SelectNone(false, true);
	Client.Disconnect();
	Client.Shutdown();
	auto VerifyOwners = [&](UWorld* Level)
	{
		TSet<FName> Owners;
		AStaticMeshActor* RefreshedOwner = nullptr;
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
			const bool IsAOwner = It->ActorHasTag(TEXT("BlendityId:42"));
			TestTrue(TEXT("saved revision matches owner"), Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/BlendityStage/")) &&
				Mesh->GetPathName() == (IsAOwner ? ReplacementPath : OriginalPath));
			TestTrue(TEXT("saved collision center"), CheckBox(Mesh, IsAOwner ? 25. : 0.));
			if (IsAOwner)
			{
				RefreshedOwner = *It;
				TestTrue(TEXT("saved transform"), It->GetActorTransform().Equals(OriginalTransform));
			}
		}
		int32 ManualChildren = 0;
		for (TActorIterator<APointLight> It(Level); It; ++It)
			if (It->ActorHasTag(TEXT("ManualFixture")) && RefreshedOwner && It->GetAttachParentActor() == RefreshedOwner &&
				It->GetActorTransform().Equals(ChildTransform)) ++ManualChildren;
		TestEqual(TEXT("saved manual attachment"), ManualChildren, 1);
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
	// Use a fresh disposable level and the same socket path as normal delivery.
	// A scene bake must retire receiver ownership before the next handshake.
	World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) return false;
	auto* Lamp = World->SpawnActor<APointLight>();
	if (!Lamp) return false;
	Lamp->Tags.Add(TEXT("NativeLamp"));
	const float OriginalIntensity = Lamp->GetLightComponent()->Intensity;
	const FString BakeRoom = TEXT("/Game/BlendityStage/Bake_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, BakeRoom)) return false;
	auto ConnectRoom = [&]()
	{
		if (Peer) Sockets->DestroySocket(Peer);
		Peer = nullptr;
		if (!Client.ConnectTo(Address->GetPort())) return false;
		const std::string Token = Accept();
		if (Token.empty()) return false;
		std::string Binding = Bind;
		Binding.replace(Binding.find(Id), Id.size(), Token);
		return Send(Binding + R"({"t":"sync"}
{"t":"object","id":42,"kind":"mesh","name":"Stair","materials":[7],"position":[1,2,3],"scale":[1,1,1]}
{"t":"material","key":7,"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}}
{"t":"sync_end"}
)");
	};
	if (!ConnectRoom() || !SendTriangle(42, 1.f, "0")) return false;
	auto* Baked = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(42));
	if (!Baked || !Baked->HasAnyFlags(RF_Transient)) return false;
	const FTransform Pose = Baked->GetActorTransform();
	const bool DidBake = Client.BakeScene(Reason);
	if (!TestTrue(*Reason, DidBake && !Client.HasSocket() && Client.bHeld && !Client.GetApplier())) return false;
	auto* SavedBody = Baked->GetStaticMeshComponent();
	UStaticMesh* Asset = SavedBody->GetStaticMesh().Get();
	if (!TestTrue(TEXT("bake owns a persistent mesh and material"), Asset && Asset->IsAsset() &&
		SavedBody->GetMaterial(0) && SavedBody->GetMaterial(0)->IsAsset() && !Baked->HasAnyFlags(RF_Transient))) return false;
	const FString AssetPath = Asset->GetPathName();
	const FString SurfacePath = SavedBody->GetMaterial(0)->GetPathName();
	const FGuid BakedId = Baked->GetActorGuid();
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, BakeRoom) || !FAutomationEditorCommonUtils::CreateNewMap()) return false;
	World = UEditorLoadingAndSavingUtils::LoadMap(FPackageName::LongPackageNameToFilename(BakeRoom, FPackageName::GetMapPackageExtension()));
	if (!World) return false;
	Baked = nullptr;
	Lamp = nullptr;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		if (It->GetActorGuid() == BakedId) Baked = *It;
	for (TActorIterator<APointLight> It(World); It; ++It)
		if (It->ActorHasTag(TEXT("NativeLamp"))) Lamp = *It;
	if (!Baked || !Lamp) return false;
	SavedBody = Baked->GetStaticMeshComponent();
	Asset = SavedBody->GetStaticMesh().Get();
	if (!Asset) return false;
	UStaticMesh* PendingBake[] = {Asset};
	FStaticMeshCompilingManager::Get().FinishCompilation(PendingBake);
	auto Preserved = [&]()
	{
		return IsValid(Baked) && IsValid(Asset) && Baked->GetActorTransform().Equals(Pose) &&
			Baked->GetStaticMeshComponent() == SavedBody && SavedBody->GetStaticMesh().Get() == Asset &&
			Asset->GetPathName() == AssetPath && BlendityStaticAssets::MatchesSavedNativeState(*Asset) &&
			Asset->GetLightMapCoordinateIndex() == 1 && SavedBody->GetMaterial(0) &&
			SavedBody->GetMaterial(0)->GetPathName() == SurfacePath && !Asset->GetPackage()->IsDirty() &&
			IsValid(Lamp) && Lamp->GetLightComponent()->Intensity == OriginalIntensity;
	};
	if (!TestTrue(TEXT("map reload keeps native bake"), Preserved())) return false;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		if (!ConnectRoom() || !SendTriangle(42, 2.f + Pass, "-0.25")) return false;
		auto* Live = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(42));
		if (!TestTrue(TEXT("fresh preview has changed geometry"), Live && Live != Baked &&
			Live->HasAnyFlags(RF_Transient) && Live->GetStaticMeshComponent()->GetStaticMesh() &&
			Live->GetStaticMeshComponent()->GetStaticMesh()->GetBoundingBox().GetSize().Y > 150.)) return false;
		if (!Send(R"({"t":"object","id":43,"kind":"light","name":"NativeLamp"}
{"t":"light","id":43,"type":"point","intensity":17}
{"t":"transform","id":42,"position":[9,0,0]}
)")) return false;
		AActor* PreviewLamp = Client.GetApplier()->GetLightPart(43);
		TestTrue(TEXT("linked light is a transient preview separate from the native lamp"),
			PreviewLamp && PreviewLamp != Lamp && PreviewLamp->HasAnyFlags(RF_Transient) && Preserved());
		if (!Send("{\"t\":\"delete\",\"id\":42}\n")) return false;
		Client.Shutdown();
		if (!TestTrue(TEXT("delete and disconnect preserve saved bake and native lamp"), Preserved())) return false;
	}
	AddInfo(BakeRoom);
	return true;
}
#endif
