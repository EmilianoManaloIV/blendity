// SPDX-License-Identifier: GPL-2.0-or-later
// Live Link's messages applied to the open level (task 0277). See BlendityLinkApplier.h.
#include "BlendityLinkApplier.h"
#include "BlendityProjectSync.h"
#include "Misc/Paths.h"
#include "BlendityLinkSnapshot.h"
#include "BlendityLinkBulk.h"
#include "PhysicsEngine/BodySetup.h"
#include "BlendityColliderSet.h"
#include "Misc/SecureHash.h"
#include "UObject/UObjectIterator.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SpotLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "LevelUtils.h"
#include "UObject/Package.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Modules/ModuleManager.h"
#include "MeshDescription.h"
#include "StaticMeshResources.h"
#include "StaticMeshAttributes.h"

#include <algorithm>

namespace
{
const FName FolderName(TEXT("Blendity Live Link"));
const FName IdTag(TEXT("BlendityLiveLink"));

FName SectionSlotName(int32 Slot)
{
	return FName(*FString::Printf(TEXT("BlenditySlot_%d"), Slot));
}

void DetachChildren(AActor& Actor)
{
	TArray<AActor*> Children;
	Actor.GetAttachedActors(Children);
	for (AActor* Child : Children) Child->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
}
}

// (FVector from the protocol's Vec3)
static FVector Vec(const blendity_link::Vec3& V) { return FVector(V.x, V.y, V.z); }

// LinkMaterials.cpp (1101), compiled into this editor module.
bool BlendityTranslateMaterial(const blendity_link::Json&, const TMap<int32, TStrongObjectPtr<UTexture2D>>&,
							 TStrongObjectPtr<UMaterialInstanceDynamic>&, bool*);

namespace
{
struct FReceiverFeature
{
	std::string Key;
	int32 Version;
	FBlendityLinkApplier::FReceive Receive;
	FBlendityLinkApplier::FReset Reset;
};

TArray<FReceiverFeature>& ReceiverFeatures()
{
	static TArray<FReceiverFeature> List;
	return List;
}

TMap<FString, FBlendityLinkApplier::FRun>& ReceiverActions()
{
	static TMap<FString, FBlendityLinkApplier::FRun> List;
	return List;
}
}

bool FBlendityLinkApplier::RegisterFeature(const char* Key, int32 Version, FReceive Receive, FReset Reset)
{
	if (!Key || !Receive || std::string(Key) == "materials" ||
		blendity_link::ReceiverSession().offer("", "test", {{Key, Version}}).empty()) return false;
	for (const auto& Item : ReceiverFeatures())
		if (Item.Key == Key) return false;
	ReceiverFeatures().Add(FReceiverFeature{Key, Version, Receive, Reset});
	return true;
}

bool FBlendityLinkApplier::RegisterAction(const TCHAR* Label, FRun Run)
{
	if (!Label || !*Label || !Run || ReceiverActions().Contains(Label)) return false;
	ReceiverActions().Add(Label, Run);
	return true;
}

const TMap<FString, FBlendityLinkApplier::FRun>& FBlendityLinkApplier::Actions()
{
	return ReceiverActions();
}

FBlendityLinkApplier::FBlendityLinkApplier(UWorld* InWorld)
	: Destination(InWorld ? InWorld->GetCurrentLevel() : nullptr), World(InWorld)
{
	// Only a still-live receiver can vouch for a preview. Tags are copied by
	// duplication and are never authority to edit a level actor.
	static TArray<TWeakPtr<FPreviewOwner>> Owners;
	Owners.RemoveAll([](const auto& Token) { return !Token.IsValid(); });
	for (const auto& Token : Owners)
	{
		const auto Previous = Token.Pin();
		const auto& Old = *Previous->Source;
		if (!InWorld || Old.World != World || Old.Destination != Destination) continue;
		InheritedPair = Old.InheritedPair;
		Objects = Old.Objects;
		Displayed = Old.Displayed;
		Held = Old.Held;
		// Keep the old display isolated until the paired sender replays the placement.
		for (const auto& Placement : Old.Followers) Held.Add(Placement.Key);
		Kinds = Old.Kinds;
		Parts = Old.Parts;
		AppliedMaterials = Old.AppliedMaterials;
		Sky = Old.Sky;
		Fog = Old.Fog;
		Post = Old.Post;
	}
	OwnerToken = MakeShared<FPreviewOwner>();
	OwnerToken->Source = this;
	Owners.Add(TWeakPtr<FPreviewOwner>(OwnerToken));
}

UWorld* FBlendityLinkApplier::GetWorld() const { return World.Get(); }

AActor* FBlendityLinkApplier::GetLightPart(int64 Id) const
{
	return Parts.FindRef(Id).Get();
}

bool FBlendityLinkApplier::EditorReady()
{
	if (!IsInGameThread() || !GEditor || GEditor->PlayWorld || GEditor->IsPlaySessionInProgress() ||
		IsGarbageCollecting()) return false;
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION < 8
	if (GIsSavingPackage) return false;
#else
	if (UE::IsSavingPackage()) return false;
#endif
	UWorld* W = GEditor->GetEditorWorldContext().World();
	ULevel* Level = IsValid(W) && W->WorldType == EWorldType::Editor && !W->bIsTearingDown ? W->GetCurrentLevel() : nullptr;
	return IsValid(Level) && !Level->bIsBeingRemoved && !FLevelUtils::IsLevelLocked(Level);
}

bool FBlendityLinkApplier::IsCurrent() const
{
	return EditorReady() && IsForWorld(GEditor->GetEditorWorldContext().World()) &&
		Destination.Get() == World->GetCurrentLevel();
}

bool FBlendityLinkApplier::CanWrite(FString& Reason) const
{
	if (!IsCurrent())
		Reason = TEXT("Stop Play and reconnect in the unlocked destination level.");
	else if (ProjectSync && (ProjectSync->State.mode.empty() || ProjectSync->bFailed || ProjectSync->Overlays.Num()))
		Reason = TEXT("Check project pairing and wait for exact delivery.");
	else if (!bSynchronized || Seen || bNeedsSync || bPlaying)
		Reason = TEXT("Finish syncing and stop Blendity Play first.");
	else if (bAnnounced && GetSession().type == blendity_link::Json::Null)
		Reason = TEXT("No valid Live Link session. Reconnect before writing.");
	else if (GetSession()["scene"].str.rfind("live_", 0) == 0)
		Reason = TEXT("This temporary source supports previews only. Connect a saved scene.");
	else if (Destination->GetOutermost()->IsDirty() || World->GetOutermost()->IsDirty())
		Reason = TEXT("Save local level changes before applying a durable action.");
	else
		return true;
	return false;
}

std::string FBlendityLinkApplier::Hello(const std::string& App)
{
	blendity_link::ReceiverSession::Features Offers{{"materials", 1}, {"ack", 1}, {"assets", 1}, {"atlas", 1}, {"bake127", 1}, {"transport", 1}};
	for (const auto& Feature : ReceiverFeatures())
		Offers.emplace_back(Feature.Key, Feature.Version);
	// Keep all 128 GUID bits in the bounded hello.
	const std::string Peer = TCHAR_TO_UTF8(*FGuid::NewGuid().ToString(EGuidFormats::Short));
	const FString Local = FPaths::ProjectSavedDir() / TEXT("BlendityPair126.txt");
	const bool bInherited = Objects.Num() || Parts.Num() || Sky.IsValid() || Fog.IsValid() || Post.IsValid();
	if (FPaths::FileExists(Local))
	{
		auto Candidate = MakeShared<FBlendityProjectSync>();
		if (!Candidate->Open(Local) ||
			!blendity_link::project126::adopt(InheritedPair,bInherited,Candidate->State.pair)) return {};
		ProjectSync = Candidate;
		auto Line = blendity_link::project126::offer(Session, App, Peer, Offers, ProjectSync->State.pair);
		ProjectSync->bHistoryOffered = Line.find(",history127=1") != std::string::npos;
		return Line;
	}
	if (!blendity_link::project126::adopt(InheritedPair,bInherited,{})) return {};
	return Session.offer(App, Peer, Offers);
}

void FBlendityLinkApplier::Receipt(const blendity_link::Json& J, bool Applied)
{
	// Session tokens and feature names are allowlisted by the protocol layer.
	const auto& Owner = J["owner"].str;
	const auto& Revision = J["revision"].str;
	if (!Session.accepts(J) || (Owner != "0" && !blendity_return::revision(Owner)) ||
		!blendity_return::revision(Revision)) return;
	Outbound += "{\"t\":\"ll125_ack\",\"v\":1,\"version\":1,\"feature\":\"" + J["feature"].str +
		"\",\"peer\":\"" + J["peer"].str + "\",\"scene\":\"" + J["scene"].str +
		"\",\"session\":\"" + J["session"].str + "\",\"revision\":\"" + Revision +
		"\",\"owner\":\"" + Owner + "\",\"status\":\"" + (Applied ? "applied" : "rejected") + "\"}\n";
}

bool FBlendityLinkApplier::SendEdit(const std::string& JsonLine)
{
	blendity_link::Json J;
	FString Reason;
	if (!Outbound.empty() || JsonLine.size() > 4096 || JsonLine.find_first_of("\r\n") != std::string::npos ||
		!CanWrite(Reason) || !blendity_link::parse_json(JsonLine.data(), JsonLine.size(), J) ||
		J["t"].str != "ll125_proposal" || J["feature"].str != "edits" || !Session.accepts(J)) return false;
	Outbound = JsonLine + "\n";
	return true;
}

void FBlendityLinkApplier::ResetFeatures()
{
	if (ProjectSync)
	{
		ProjectSync->Save();
		ProjectSync->Reset();
	}
	for (const auto& Feature : ReceiverFeatures())
		if (Feature.Reset) Feature.Reset(*this);
	if (Bulk)
		for (const auto& Item : Bulk->Instances) Bulk->Restore(*this, Item.Key);
	Bulk.Reset();
	MaterialRevisions.Reset();
	Outbound.clear();
	SentBytes = 0;
}

void FBlendityLinkApplier::ClearPreviews()
{
	ResetFeatures();
	RefreshMeshes.Reset();
	Session = {};
	OwnerToken.Reset();
	if (UWorld* W = World.Get())
	{
		auto Discard = [W](TWeakObjectPtr<AActor> Ref)
		{
			if (AActor* A = Ref.Get())
				if (A->HasAnyFlags(RF_Transient) && A->GetWorld() == W)
				{
					DetachChildren(*A);
					W->DestroyActor(A, false, false);
				}
		};
		for (const auto& Item : Parts) Discard(Item.Value);
		for (const auto& Item : Objects) Discard(Item.Value);
		Discard(Sky);
		Discard(Fog);
		Discard(Post);
	}
	Parts.Reset();
	Objects.Reset();
	Displayed.Reset();
	Held.Reset();
	Followers.Reset();
	ChangedSources.Reset();
	Replaced.Reset();
}

AActor* FBlendityLinkApplier::Alive(int64 Id) const
{
	const TWeakObjectPtr<AActor>* A = Objects.Find(Id);
	return A && A->IsValid() ? A->Get() : nullptr;
}

AActor* FBlendityLinkApplier::FindByName(const FString& Name) const
{
	for (const auto& Kv : Objects)
		if (Kv.Value.IsValid() && Kv.Value->GetActorLabel() == Name)
			return Kv.Value.Get();
	return nullptr;
}

void FBlendityLinkApplier::Apply(const blendity_link::Message& M)
{
	// Paired finals bypass OnMesh. Retire the prior refresh proof before decode,
	// but never let a stale or foreign revision revoke a current binding.
	if (ProjectSync && M.type == "mesh" && M.json.has("revision126") &&
		!ProjectSync->bFailed && IsCurrent() && blendity_link::project126::unique(M.json))
	{
		FBlendityProjectSync::FChange Change;
		if (ProjectSync->State.read(M.json, GetSession(), Change) && Change.component == "mesh" && Change.op == "final")
		{
			if (ImportingSnapshot() && Cast<AStaticMeshActor>(Alive(Change.id))) AttemptedBases.Add(Change.id);
			RefreshMeshes.Remove(Change.id);
		}
	}
	if (ProjectSync && ProjectSync->Consume(*this, M)) return;
	// A scoped revision requires a trusted project/branch binding. Never fall back to a legacy numeric ID.
	if (M.type == "revision126" || M.json["type"].str == "revision126" ||
		std::any_of(M.json.obj.begin(), M.json.obj.end(), [](const auto& Field) { return Field.first == "revision126"; }))
		return;
	if (M.type == "ll125_chunk")
	{
		if (!Bulk) Bulk = MakeShared<FBlendityBulk>();
		Bulk->Consume(*this, M);
		return;
	}
	if (M.type == "ll125")
	{
		ResetFeatures();
		Session.bind(M.json);
		// A first announcement can arrive after a legacy snapshot. Subsequent
		// bindings cannot inherit a completed or in-flight snapshot.
		if (bAnnounced || GetSession().type == blendity_link::Json::Null)
		{
			Seen = nullptr;
			bSynchronized = false;
			ExpectedBases = -1;
			AppliedBases.Reset();
			AttemptedBases.Reset();
			bInitialSnapshot = false;
			ClearVolumePreviews();
		}
		bAnnounced = true;
		if (GetSession().type == blendity_link::Json::Null)
		{
			UE_LOG(LogTemp, Warning, TEXT("Invalid, repeated or busy Live Link session. Reconnect for extended features."));
		}
		return;
	}
	if (M.json.has("feature") || M.json.has("session") || M.json.has("peer"))
	{
		if (!Session.accepts(M.json)) return;
		if (M.json["feature"].str == "materials" && (M.type == "material" || M.type == "ll125_materials"))
		{
			const auto& Key = M.json["key"];
			const uint64 Revision = blendity_return::revision(M.json["revision"].str);
			bool Applied = false;
			const uint64 Owner = blendity_return::revision(M.json["owner"].str);
			const auto* Keys = Owner && Owner <= 9007199254740991ULL ? Slots.Find(int64(Owner)) : nullptr;
			if (Keys && Alive(int64(Owner)) && Key.integer_token && Key.num <= MAX_int32 &&
				Keys->Contains(int32(Key.num)) && M.json["gltf"].type == blendity_link::Json::Obj &&
				M.json["surface"].type == blendity_link::Json::Obj && Revision > MaterialRevisions.FindRef(int32(Key.num)))
			{
				BlendityReturnEdits::Invalidate(*this, M);
				auto Message = M.json;
				if (ProjectSync && !Message.has("material126"))
					if (const auto* Previous = MaterialMsgs.Find(int32(Key.num)); Previous && Previous->has("material126"))
						Message.obj.emplace_back("material126", (*Previous)["material126"]);
				Applied = OnMaterial(Message);
				if (Applied) MaterialRevisions.Add(int32(Key.num), Revision);
			}
			Receipt(M.json, Applied);
		}
		for (const auto& Feature : ReceiverFeatures())
			if (M.json["feature"].str == Feature.Key) Feature.Receive(*this, M);
		return;
	}
	if (M.type == "vg1")
	{
		Volumes.apply(M);
		bVolumesDirty = true;
		return;
	}
	if (!Volumes.groups.empty() &&
		(M.type == "object" || M.type == "transform" || M.type == "pose" ||
		 M.type == "colliderSet" || M.type == "collider" || M.type == "delete" || M.type == "sync_end"))
		bVolumesDirty = true;
	BlendityReturnEdits::Invalidate(*this, M);
	const blendity_link::Json& J = M.json;
	const FString T(UTF8_TO_TCHAR(M.type.c_str()));
	TArray<uint8> Bin(M.bin.data(), M.bin.size());
	if (T == TEXT("sync"))
	{
		if (Bulk) Bulk->Jobs.clear();
		ClearVolumePreviews();
		RefreshMeshes.Reset();
		LastSet.Reset();
		bNeedsSync = false;
		for (const auto& Entry : Objects)
			if (Cast<AStaticMeshActor>(Entry.Value.Get()))
			{
				ColliderMsgs.Add(Entry.Key, blendity_link::Json{});
				DirtyCollision.Add(Entry.Key);
			}
		ExpectedBases = -1;
		AppliedBases.Reset();
		AttemptedBases.Reset();
		bInitialSnapshot = !bSynchronized;
		SeenStorage.Reset();
		Seen = &SeenStorage;
		bPlaying = J["playing"].boolean();
	}
	else if (M.type == "colliderSet") OnColliderSet(J);
	else if (T == TEXT("sync_end"))
	{
		const double Total = J["baseMeshes"].number(-1);
		if (Seen && Total >= 0 && Total <= Seen->Num() && Total == static_cast<int32>(Total))
			ExpectedBases = static_cast<int32>(Total);
		EndSync();
	}
	else if (T == TEXT("play")) bPlaying = J["playing"].boolean();
	else if (T == TEXT("object"))
	{
		if (!Seen) ExpectedBases = -1;
		OnObject(J);
	}
	else if (T == TEXT("transform")) OnTransform(J);
	else if (T == TEXT("pose")) OnPose(J);
	else if (T == TEXT("delete")) Remove(J["id"].id());
	else if (T == TEXT("mesh")) OnMesh(J, Bin);
	else if (T == TEXT("deform")) OnDeform(J, Bin);
	else if (T == TEXT("material")) OnMaterial(J);
	else if (T == TEXT("texture")) OnTexture(J, Bin);
	else if (T == TEXT("light")) OnLight(J);
	else if (T == TEXT("camera")) OnCamera(J);
	else if (T == TEXT("world")) OnWorld(J);
	else if (T == TEXT("render")) OnRender(J);
	else if (T == TEXT("filters")) OnFilters(J);
	else if (T == TEXT("lod")) OnLod(J);  // (round 380)
	else if (T == TEXT("lodmesh")) OnLodMesh(J, Bin);
	else if (T == TEXT("collider")) OnCollider(J);
}

FString FBlendityLinkApplier::MeshProgress() const
{
	if (Seen) return FString::Printf(TEXT("Registering objects: %d"), Seen->Num());
	if (ExpectedBases >= 0 && AppliedBases.Num() < ExpectedBases)
		return FString::Printf(TEXT("Meshes applied: %d / %d%s"), AppliedBases.Num(), ExpectedBases,
			AttemptedBases.Num() >= ExpectedBases ? TEXT(" (unconfirmed)") : TEXT(""));
	if (DirtyMesh.Num() || DirtyCollision.Num()) return TEXT("Finishing meshes and colliders");
	return FString::Printf(TEXT("Meshes applied: %d"), AppliedBases.Num());
}

void FBlendityLinkApplier::EndSync()
{
	if (!Seen)
		return;
	TArray<int64> Gone;
	for (const auto& Kv : Objects)
		if (!ProjectSync && !Seen->Contains(Kv.Key))
			Gone.Add(Kv.Key);
	for (int64 Id : Gone)
		Remove(Id);
	Seen = nullptr;
	bSynchronized = true;
}

void FBlendityLinkApplier::SetTrs(AActor* A, const blendity_link::Json& P, const blendity_link::Json& Q, const blendity_link::Json& S)
{
	const blendity_link::Quat R = blendity_link::rotation_to_unreal(Q);
	const FTransform Xf(FQuat(R.x, R.y, R.z, R.w).GetNormalized(), Vec(blendity_link::position_to_unreal(P)), Vec(blendity_link::scale_to_unreal(S)));
	A->SetActorRelativeTransform(Xf);
}

AActor* FBlendityLinkApplier::Spawn(int64 Id, const FString& Kind)
{
	UWorld* W = World.Get();
	if (!W)
		return nullptr;
	FActorSpawnParameters P;
	P.ObjectFlags = RF_Transient;  // (the level isn't dirtied: Blendity owns these)
	AActor* A = nullptr;
	if (Kind == TEXT("mesh"))
		A = W->SpawnActor<AStaticMeshActor>(P);
	else
	{
		A = W->SpawnActor<AActor>(P);
		if (!A)
			return nullptr;
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
		A->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	if (!A)
		return nullptr;
	A->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	A->Tags.Add(IdTag);
	A->Tags.Add(FName(*FString::Printf(TEXT("BlendityId:%lld"), Id)));
	A->Tags.Add(FName(*(TEXT("BlendityKind:") + Kind)));
	A->SetFolderPath(FolderName);
	return A;
}

void FBlendityLinkApplier::OnObject(const blendity_link::Json& J)
{
	const int64 Id = J["id"].id();
	if (Seen)
		Seen->Add(Id);
	const FString Kind(UTF8_TO_TCHAR(J["kind"].string().c_str()));
	AActor* A = Alive(Id);
	const bool bHadActor = A != nullptr;
	const FString* Was = Kinds.Find(Id);
	if (A && (!Was || *Was != Kind))
	{
		Remove(Id, true);
		A = nullptr;
	}
	if (!A)
	{
		if (Objects.Contains(Id)) Remove(Id, true);  // manually deleted parent
		A = Spawn(Id, Kind);
		if (!A)
			return;
		Objects.Add(Id, A);
		Kinds.Add(Id, Kind);
	}
	// An absent key is an older server. An explicit false retires even an adopted body's old shapes.
	if (!J["hasCollider"].boolean(true) && Kind == TEXT("mesh") && (ColliderMsgs.Contains(Id) || bHadActor))
	{
		ColliderMsgs.Add(Id, blendity_link::Json{});
		DirtyCollision.Add(Id);
	}
	A->SetActorLabel(UTF8_TO_TCHAR(J["name"].string().c_str()), false);
	A->SetActorHiddenInGame(!J["active"].boolean(true));
	A->SetIsTemporarilyHiddenInEditor(!J["active"].boolean(true));
	Parents.Add(Id, J["parent"].id());
	Reparent(Id);
	SetTrs(A, J["position"], J["rotation"], J["scale"]);
	if (LastSet.Contains(Id)) DirtyCollision.Add(Id);
	for (const auto& Kv : Parents)
		if (Kv.Value == Id)
			Reparent(Kv.Key);  // (children that came before their parent)
	if (!J.has("materials"))
		return;
	TArray<int32> Keys;
	for (const blendity_link::Json& K : J["materials"].arr)
		Keys.Add((int32)K.number(0));
	Slots.Add(Id, Keys);
	AssignMaterials(Id);
}

void FBlendityLinkApplier::Reparent(int64 Id)
{
	AActor* A = Alive(Id);
	if (!A)
		return;
	const int64* Pid = Parents.Find(Id);
	if (!Pid || *Pid == 0)
	{
		if (A->GetAttachParentActor())
			A->DetachFromActor(FDetachmentTransformRules::KeepRelativeTransform);
		return;
	}
	AActor* P = Alive(*Pid);
	if (P && A->GetAttachParentActor() != P)
		A->AttachToActor(P, FAttachmentTransformRules::KeepRelativeTransform);
}

void FBlendityLinkApplier::OnTransform(const blendity_link::Json& J)
{
	const int64 Id = J["id"].id();
	if (AActor* A = Alive(Id))
	{
		const FVector Was = A->GetActorScale3D();
		SetTrs(A, J["position"], J["rotation"], J["scale"]);
		if (!Was.Equals(A->GetActorScale3D(), 1.e-6))
			for (const auto& Entry : LastSet)
				if (AActor* Owner = Alive(Entry.Key))
					if (Owner == A || Owner->IsAttachedTo(A)) DirtyCollision.Add(Entry.Key);
	}
}

void FBlendityLinkApplier::OnPose(const blendity_link::Json& J)
{
	for (const blendity_link::Json& B : J["bones"].arr)
	{
		AActor* A = B.size() >= 11 ? Alive(B[0].id()) : nullptr;
		if (!A)
			continue;
		blendity_link::Json P, Q, S;
		P.type = Q.type = S.type = blendity_link::Json::Arr;
		P.arr = {B[1], B[2], B[3]};
		Q.arr = {B[4], B[5], B[6], B[7]};
		S.arr = {B[8], B[9], B[10]};
		SetTrs(A, P, Q, S);
	}
}

void FBlendityLinkApplier::Remove(int64 Id, bool bReplacing)
{
	AppliedBases.Remove(Id);
	AttemptedBases.Remove(Id);
	if (!Seen) ExpectedBases = -1;
	// The sender retires bulk handles explicitly. Stop exposing the old native asset and chart now.
	if (Bulk)
	{
		Bulk->InvalidateGeometry(Id);
		Bulk->Jobs.erase("assets/" + std::to_string(Id));
	}
	if (AActor* Part = Parts.FindRef(Id).Get())
	{
		DetachChildren(*Part);
		Part->Destroy(false, false);
	}
	if (AActor* A = Alive(Id))
	{
		TArray<AActor*> Kids;
		A->GetAttachedActors(Kids);
		for (AActor* K : Kids)
		{
			bool bLinkedChild = false;
			if (bReplacing)
				for (const auto& Link : Parents)
					if (Link.Value == Id && Alive(Link.Key) == K) { bLinkedChild = true; break; }
			K->DetachFromActor(bLinkedChild ? FDetachmentTransformRules::KeepRelativeTransform :
				FDetachmentTransformRules::KeepWorldTransform);
		}
		A->Destroy(false, false);
	}
	if (!bReplacing)
		for (auto It = Parents.CreateIterator(); It; ++It)
			if (It.Value() == Id) It.RemoveCurrent();
	Objects.Remove(Id);
	Displayed.Remove(Id);
	Held.Remove(Id);
	ChangedSources.Remove(Id);
	for (auto It = Followers.CreateIterator(); It; ++It)
		if (It.Key() == Id || It.Value() == Id) It.RemoveCurrent();
	for (auto It = Replaced.CreateIterator(); It; ++It)
		if (It.Value() == Id) It.RemoveCurrent();
	Kinds.Remove(Id);
	Parents.Remove(Id);
	Slots.Remove(Id);
	AppliedMaterials.Remove(Id);
	AppliedBodies.Remove(Id);
	RefreshMeshes.Remove(Id);
	Meshes.Remove(Id);
	Topology.Remove(Id);
	Descriptions.Remove(Id);
	Deforming.Remove(Id);
	LodMsgs.Remove(Id);
	LodDescs.Remove(Id);
	ColliderMsgs.Remove(Id);
	DirtyMesh.Remove(Id);
	DirtyCollision.Remove(Id);
	Parts.Remove(Id);
	if (!bReplacing) InvalidateVolumeOwner(Id);
	else bVolumesDirty |= !Volumes.groups.empty();
}

/* A mesh's description from its glTF: every vertex its own instance (the glTF's split vertices), a polygon group a section.
 * Indexing is suspended while it fills - creating each triangle's edges one by one took 88 ms for 46,000 vertices. */
void FBlendityLinkApplier::FillDescription(const blendity_link::GlbMesh& G, FMeshDescription& Desc)
{
	const bool bHasUV1 = !G.uvs1.empty();
	const int32 NumUVs = bHasUV1 ? 2 : 1;
	Desc.SetNumUVChannels(NumUVs);
	FStaticMeshAttributes Attr(Desc);
	Attr.Register();
	TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attr.GetVertexInstanceUVs();
	Uvs.SetNumChannels(NumUVs);
	size_t Triangles = 0;
	for (const std::vector<int>& Tris : G.sections)
		Triangles += Tris.size() / 3;
	Desc.SuspendVertexInstanceIndexing();
	Desc.SuspendEdgeIndexing();
	Desc.SuspendPolygonIndexing();
	Desc.SuspendPolygonGroupIndexing();
	Desc.SuspendUVIndexing();
	Desc.ReserveNewVertices((int32)G.positions.size());
	Desc.ReserveNewVertexInstances((int32)G.positions.size());
	Desc.ReserveNewTriangles((int32)Triangles);
	Desc.ReserveNewPolygons((int32)Triangles);
	Desc.ReserveNewEdges((int32)Triangles * 3);
	TArray<FVertexInstanceID> Instances;
	Instances.Reserve((int32)G.positions.size());
	for (size_t I = 0; I < G.positions.size(); I++)
	{
		const FVertexID V = Desc.CreateVertex();
		Positions[V] = FVector3f(Vec(G.positions[I]));
		const FVertexInstanceID VI = Desc.CreateVertexInstance(V);
		Normals[VI] = FVector3f(Vec(G.normals[I]));
		Uvs.Set(VI, 0, FVector2f(G.uvs[I * 2], G.uvs[I * 2 + 1]));
		if (bHasUV1) Uvs.Set(VI, 1, FVector2f(G.uvs1[I * 2], G.uvs1[I * 2 + 1]));
		Instances.Add(VI);
	}
	auto SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
	for (size_t Section = 0; Section < G.sections.size(); ++Section)
	{
		const auto& Tris = G.sections[Section];
		const FPolygonGroupID Group = Desc.CreatePolygonGroup();
		SlotNames[Group] = SectionSlotName(G.slots[Section]);
		for (size_t T = 0; T + 2 < Tris.size(); T += 3)
			// The protocol keeps cross products aligned with vertex normals. Unreal mesh
			// descriptions use clockwise front faces for rendering and Chaos queries.
			Desc.CreateTriangle(Group, {Instances[Tris[T]], Instances[Tris[T + 2]], Instances[Tris[T + 1]]});
	}
	Desc.ResumeVertexInstanceIndexing();
	Desc.ResumeEdgeIndexing();
	Desc.ResumePolygonIndexing();
	Desc.ResumePolygonGroupIndexing();
	Desc.ResumeUVIndexing();
}

/* A deform into the kept description: the vertices are in the glTF's order (FillDescription made them so), only their
 * positions and normals change. False when the counts differ (a newer mesh is on its way). */
bool FBlendityLinkApplier::DeformDescription(const blendity_link::GlbMesh& G, FMeshDescription& Desc)
{
	FStaticMeshAttributes Attr(Desc);
	TVertexAttributesRef<FVector3f> Positions = Attr.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attr.GetVertexInstanceNormals();
	if (Desc.Vertices().Num() != (int32)G.positions.size() || Desc.VertexInstances().Num() != (int32)G.positions.size())
		return false;
	for (size_t I = 0; I < G.positions.size(); I++)
	{
		Positions[FVertexID((int32)I)] = FVector3f(Vec(G.positions[I]));
		Normals[FVertexInstanceID((int32)I)] = FVector3f(Vec(G.normals[I]));
	}
	return true;
}

static bool BuildPreviewMesh(UStaticMesh& Mesh, const TArray<FMeshDescription*>& Levels, bool bAllowCpuAccess)
{
	const int32 Count = Levels.Num();
	if (Count < 1 || Count > MAX_STATIC_MESH_LODS) return false;

	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Params.bAllowCpuAccess = bAllowCpuAccess;
	Params.bMarkPackageDirty = false;
	TArray<const FMeshDescription*> BuildLevels;
	BuildLevels.Reserve(Count);
	for (int32 LOD = 0; LOD < Count; ++LOD)
		BuildLevels.Add(Levels[LOD]);

#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 8
	// UE 5.8's fast vertex buffer reads all eight UVs from each build vertex.
	// Commit the authored data first, then zero-fill the extra render channels.
	Mesh.SetNumSourceModels(Count);
	UStaticMesh::FCommitMeshDescriptionParams Commit;
	Commit.bMarkPackageDirty = false;
	TArray<int32, TInlineAllocator<MAX_STATIC_MESH_LODS>> AuthoredChannels;
	for (int32 LOD = 0; LOD < Count; ++LOD)
	{
		FMeshDescription& Desc = *Levels[LOD];
		Mesh.CreateMeshDescription(LOD, Desc);
		Mesh.CommitMeshDescription(LOD, Commit);
		auto UVs = FStaticMeshAttributes(Desc).GetVertexInstanceUVs();
		AuthoredChannels.Add(UVs.GetNumChannels());
		UVs.SetNumChannels(MAX_STATIC_TEXCOORDS);
	}
	Params.bCommitMeshDescription = false;
#endif

	const bool bBuilt = Mesh.BuildFromMeshDescriptions(BuildLevels, Params);
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 8
	for (int32 LOD = 0; LOD < Count; ++LOD)
		FStaticMeshAttributes(*Levels[LOD]).GetVertexInstanceUVs().SetNumChannels(AuthoredChannels[LOD]);
#endif
	return bBuilt;
}

UStaticMesh* FBlendityLinkApplier::BuildMesh(FMeshDescription& Desc, const blendity_link::GlbMesh& G, const FString& Name, bool bCollision) const
{
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), FName(*Name)), RF_Transient);
	for (int32 Slot : G.slots)
	{
		const FName SlotName = SectionSlotName(Slot);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, SlotName, SlotName));
	}
	if (!G.uvs1.empty()) Mesh->SetLightMapCoordinateIndex(1);
	if (!bCollision)
	{
		Mesh->CreateBodySetup();  // (a deforming mesh: no triangles for collision to read, so none asked for)
		Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	}
	BuildPreviewMesh(*Mesh, {&Desc}, bCollision);
	return Mesh;
}

bool FBlendityLinkApplier::AcceptGeometry(const blendity_link::Json& J, int64 Id) const
{
	const auto* Actor = Cast<AStaticMeshActor>(Alive(Id));
	if (!Actor || !Actor->HasAnyFlags(RF_Transient) || Actor->GetLevel() != Destination.Get() ||
		Actor->ActorHasTag(TEXT("BlendityLocalOverride"))) return false;
	// L1 routes by persistent owner. Neither a wire key nor a copied tag proves ownership.
	bool bSource = false, bMode = false;
	for (const auto& Field : J.obj)
	{
		if (Field.first == "meshSource")
		{
			if (bSource || Field.second.str != "mesh_" + std::to_string(Id)) return false;
			bSource = true;
		}
		if (Field.first == "instanceMode")
		{
			if (bMode || Field.second.str != "follow") return false;
			bMode = true;
		}
	}
	const auto* Body = Actor->GetStaticMeshComponent()->GetStaticMesh().Get();
	const auto* Prior = Displayed.Find(Id);
	return !Body || (Prior && Prior->Mesh.Get() == Body &&
		Body->HasAnyFlags(RF_Transient) && Body->GetOuter() == GetTransientPackage());
}

void FBlendityLinkApplier::TrackPreview(int64 Id, UStaticMesh* Before, UStaticMesh* After)
{
	const auto& Scene = GetSession()["scene"].str;
	const auto* Prior = Displayed.Find(Id);
	// When a source freezes, its successor inherits native copies sharing that exact body.
	// A private collider rebuild on a follower cannot take over an active source.
	const int64 OldSource = Followers.FindRef(Id);
	const auto* OldBinding = Displayed.Find(OldSource);
	const bool bPromoted = OldSource && Held.Contains(OldSource) && OldBinding &&
		OldBinding->Mesh.Get() == Before && OldBinding->Scene == Scene;
	if (Before && Prior && (!OldSource || bPromoted) && !Held.Contains(Id) && Prior->Mesh.Get() == Before &&
		Prior->Scene == Scene && Before != After)
		Replaced.Add(Prior->Mesh, Id);
	Displayed.Add(Id, FPreviewBinding{After, Scene, Id});
	ChangedSources.Add(Id);
}

bool FBlendityLinkApplier::FollowPreview(int64 Id, int64 Source, const blendity_link::GlbMesh* Incoming)
{
	if (Id == Source || Followers.Contains(Source) || Held.Contains(Source) ||
		!AcceptGeometry({}, Id) || !AcceptGeometry({}, Source)) return false;
	auto* Component = CastChecked<AStaticMeshActor>(Alive(Id))->GetStaticMeshComponent();
	auto* Active = CastChecked<AStaticMeshActor>(Alive(Source))->GetStaticMeshComponent()->GetStaticMesh().Get();
	const auto* Binding = Displayed.Find(Source);
	const auto* Geometry = Meshes.Find(Source);
	const auto* Keys = Slots.Find(Id);
	if (!Active || !Binding || Binding->Mesh.Get() != Active || Binding->Scene != GetSession()["scene"].str ||
		!Geometry || !Keys || (Incoming && (!FBlendityBulk::Matches(*Incoming, *Geometry) ||
			!FBlendityBulk::SameChartAttributes(*Incoming, *Geometry)))) return false;
	for (int32 Slot : Geometry->slots)
		if (!Keys->IsValidIndex(Slot)) return false;
	auto* Before = Component->GetStaticMesh().Get();
	if (Before && (!Displayed.Contains(Id) || Displayed.FindChecked(Id).Mesh.Get() != Before)) return false;
	if (!Incoming && Before == Active && !ColliderMsgs.Contains(Id)) return true;
	// A body setup belongs to the asset. Never replace an independent collider with a shared one.
	const auto* Collision = ColliderMsgs.Find(Id);
	auto Copy = *Geometry;
	if (Collision && Collision->type != blendity_link::Json::Null &&
		((*Collision)["shape"].str != "none" || (*Collision)["parts"].size()))
	{
		// Unreal stores simple collision on the asset. Keep placement-specific shapes on a private body.
		auto Desc = MakeShared<FMeshDescription>();
		FillDescription(Copy, *Desc);
		if (!Rebuild(Id, Desc, &Copy)) return false;
		RefreshMeshes.Remove(Id);
		Displayed.FindChecked(Id).Source = Source;
		Followers.Add(Id, Source);
		return true;
	}
	if (Before != Active && !Component->SetStaticMesh(Active)) return false;
	if (Component->GetStaticMesh().Get() != Active) return false;
	if (Before != Active) Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Bulk)
	{
		Bulk->Restore(*this, Id);
		Bulk->InvalidateGeometry(Id);
	}
	Meshes.Add(Id, MoveTemp(Copy));
	Descriptions.Remove(Id);
	LodDescs.Remove(Id);
	DirtyMesh.Remove(Id);
	DirtyCollision.Remove(Id);
	RefreshMeshes.Remove(Id);
	AppliedBodies.Add(Id, Active);
	Displayed.Add(Id, FPreviewBinding{Active, GetSession()["scene"].str, Source});
	Followers.Add(Id, Source);
	AssignMaterials(Id);
	return true;
}

void FBlendityLinkApplier::FlushSharedPreviews()
{
	if (ChangedSources.Num())
	{
		auto Changes = MoveTemp(ChangedSources);
		ChangedSources.Reset();
		const auto Placements = Followers;
		for (const auto& Entry : Placements)
			if (Changes.Contains(Entry.Value) && Followers.FindRef(Entry.Key) == Entry.Value)
				FollowPreview(Entry.Key, Entry.Value, nullptr);
	}
	if (!Replaced.Num()) return;
	// Resolve every intermediate body to the last accepted display once per batch.
	// Snapshot candidates before SetStaticMesh can notify editor listeners.
	auto Batch = MoveTemp(Replaced);
	Replaced.Reset();
	ULevel* Level = Destination.Get();
	if (!Level || Level->bIsBeingRemoved || Level->GetWorld() != World.Get()) return;
	TSet<AActor*> Managed;
	for (const auto& Entry : Objects) Managed.Add(Entry.Value.Get());
	TArray<TWeakObjectPtr<AStaticMeshActor>> Copies;
	for (AActor* Item : Level->Actors)
		if (auto* Actor = Cast<AStaticMeshActor>(Item); Actor && Actor->HasAnyFlags(RF_Transient) && !Managed.Contains(Actor))
			Copies.Add(Actor);
	for (const auto& Copy : Copies)
	{
		auto* Actor = Copy.Get();
		if (!Actor || Actor->GetLevel() != Level || !Actor->HasAnyFlags(RF_Transient) ||
			Actor->ActorHasTag(TEXT("BlendityLocalOverride"))) continue;
		auto* Component = Actor->GetStaticMeshComponent();
		auto* Previous = Component->GetStaticMesh().Get();
		if (!Previous || !Previous->HasAnyFlags(RF_Transient) || Previous->GetOuter() != GetTransientPackage()) continue;
		const auto* Id = Batch.Find(TWeakObjectPtr<UStaticMesh>(Previous));
		auto* Source = Id ? Cast<AStaticMeshActor>(Alive(*Id)) : nullptr;
		const auto* Current = Id ? Displayed.Find(*Id) : nullptr;
		if (!Source || !Source->HasAnyFlags(RF_Transient) || Source->GetLevel() != Level ||
			Source->ActorHasTag(TEXT("BlendityLocalOverride")) || !Current || !Current->Mesh.IsValid() ||
			Current->Scene != GetSession()["scene"].str ||
			Source->GetStaticMeshComponent()->GetStaticMesh().Get() != Current->Mesh.Get()) continue;
		Component->SetStaticMesh(Current->Mesh.Get());
	}
}

void FBlendityLinkApplier::OnMesh(const blendity_link::Json& J, const TArray<uint8>& Bin)
{
	const int64 Id = J["id"].id();
	AStaticMeshActor* A = Cast<AStaticMeshActor>(Alive(Id));
	if (A && ImportingSnapshot()) AttemptedBases.Add(Id);
	if (!A || Held.Contains(Id) || Followers.Contains(Id) || !AcceptGeometry(J, Id)) return;
	RefreshMeshes.Remove(Id);
	blendity_link::GlbMesh G;
	if (!blendity_link::read_glb(Bin.GetData(), Bin.Num(), G))
		return;
	TSharedRef<FMeshDescription> Desc = MakeShared<FMeshDescription>();
	FillDescription(G, *Desc);
	if (!Rebuild(Id, Desc, &G)) return;
	Deforming.Remove(Id);
	Topology.Add(Id, FString::Printf(TEXT("%.17g/%.17g"), J["topology"].number(0), J["verts"].number(0)));
	AppliedBases.Add(Id);
	if (ProjectSync) ProjectSync->MeshReady(*this,Id);
}

static bool IsLinkBody(UStaticMesh* Mesh, int64 Id)
{
	return Mesh && Mesh->HasAnyFlags(RF_Transient) && Mesh->GetOuter() == GetTransientPackage() &&
		Mesh->GetName().StartsWith(FString::Printf(TEXT("BlendityBody_%lld_Mesh"), Id));
}

bool FBlendityLinkApplier::ReadRefreshPair(std::string& Out) const
{
	Out.clear();
	if (!ProjectSync) return InheritedPair.empty();
	const auto& State = ProjectSync->State;
	// A configured pair alone is insufficient. Only sync126 binds the mode.
	if (ProjectSync->bFailed || State.mode.empty() || State.pair != InheritedPair ||
		!blendity_link::project126::valid_pair(State.pair) || State.pair.substr(66) != GetSession()["scene"].str)
		return false;
	Out = State.pair;
	return true;
}

// Mesh and collision messages may arrive in either order, even across reconnect.
// A new collider source by itself must not advance the old vertex positions.
std::string FBlendityLinkApplier::PositionStamp(int64 Id) const
{
	const auto* G = Meshes.Find(Id);
	if (!G || G->positions.empty() || G->positions.size() > MAX_int32 / sizeof(blendity_link::Vec3)) return {};
	const auto Bytes = static_cast<int32>(G->positions.size() * sizeof(blendity_link::Vec3));
	const FString Stamp = FMD5::HashBytes(reinterpret_cast<const uint8*>(G->positions.data()), Bytes);
	return TCHAR_TO_UTF8(*Stamp);
}

std::string FBlendityLinkApplier::CompoundSource(int64 Id) const
{
	const auto* Applied = ColliderMsgs.Find(Id);
	return Applied && (*Applied)["t"].str == "colliderSet" ? (*Applied)["source"].str : std::string{};
}

bool FBlendityLinkApplier::CurrentRefreshMesh(int64 Id, UStaticMesh* Mesh) const
{
	if (!IsLinkBody(Mesh, Id) || AppliedBodies.FindRef(Id).Get() != Mesh || RefreshMeshes.FindRef(Id).Get() != Mesh ||
		DirtyMesh.Contains(Id) || DirtyCollision.Contains(Id) || Deforming.Contains(Id)) return false;
	if (const auto* Set = LastSet.Find(Id))
	{
		const auto* Applied = ColliderMsgs.Find(Id);
		if (!Applied || (*Applied)["t"].str != "colliderSet" || !Mesh->GetBodySetup() ||
			(*Set)["parts"].size() != size_t(Mesh->GetBodySetup()->AggGeom.GetElementCount())) return false;
	}
	return true;
}

static bool IsLinkPrimitive(const FKShapeElem& Elem)
{
	return Elem.GetName().ToString().StartsWith(TEXT("BlendityLink:"));
}

// The editor keeps linked actors across reconnects. Keep the original responses with
// the component lifetime so an adopted actor can return to its previous settings.
struct FBlendityResponses
{
	ECollisionChannel Channel;
	FCollisionResponseContainer Responses;
	bool bOverlap;
};

static void LinkResponses(UStaticMeshComponent* Component, const blendity_link::Json* Current)
{
	static TMap<TWeakObjectPtr<UStaticMeshComponent>, FBlendityResponses> Saved;
	const TWeakObjectPtr<UStaticMeshComponent> Key(Component);
	if (!Current || (*Current)["t"].str != "colliderSet")
	{
		FBlendityResponses Original;
		if (Saved.RemoveAndCopyValue(Key, Original))
		{
			Component->SetCollisionObjectType(Original.Channel);
			Component->SetCollisionResponseToChannels(Original.Responses);
			Component->SetGenerateOverlapEvents(Original.bOverlap);
		}
		return;
	}
	if (!Saved.Contains(Key))
	{
		if (Saved.Num() > 128 && Saved.Num() % 128 == 0)
			for (auto It = Saved.CreateIterator(); It; ++It)
				if (!It.Key().IsValid()) It.RemoveCurrent();
		Saved.Add(Key, FBlendityResponses{Component->GetCollisionObjectType(),
			Component->GetCollisionResponseToChannels(), Component->GetGenerateOverlapEvents()});
	}
	const auto& Part = (*Current)["parts"][0];
	const ECollisionChannel Channels[] = { ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn };
	const uint32 Mask = uint32(Part["mask"].num);
	const bool bTrigger = Part["trigger"].b;
	const ECollisionResponse Response = bTrigger ? ECR_Overlap : ECR_Block;
	FCollisionResponseContainer Responses;
	Responses.SetAllChannels(Mask == MAX_uint32 ? Response : ECR_Ignore);
	for (int32 I = 0; I < 3; ++I)
		if (Mask & (1u << I)) Responses.SetResponse(Channels[I], Response);
	Component->SetCollisionObjectType(Channels[int32(Part["layer"].num)]);
	Component->SetCollisionResponseToChannels(Responses);
	Component->SetGenerateOverlapEvents(true); // Both sides need events, including solid peers.
}

// A render mesh alone is never collision. Keep authored simple geometry when the linked set retires.
static void LinkCollisionMode(UStaticMeshComponent* Component, UStaticMesh* Mesh, const blendity_link::Json* Current)
{
	const bool bMesh = Current && (*Current)["shape"].string() == "mesh";
	const bool bSimple = Mesh->GetBodySetup() && Mesh->GetBodySetup()->AggGeom.GetElementCount() > 0;
	Component->SetCollisionEnabled(bMesh || bSimple ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

/* Round 380: rebuild the actor mesh, available LODs and its explicit collision. */
bool FBlendityLinkApplier::Rebuild(int64 Id, TSharedPtr<FMeshDescription> IncomingDesc,
	blendity_link::GlbMesh* Incoming)
{
	AStaticMeshActor* A = Cast<AStaticMeshActor>(Alive(Id));
	const TSharedPtr<FMeshDescription>* Desc = Incoming ? &IncomingDesc : Descriptions.Find(Id);
	const blendity_link::GlbMesh* PreviousGeometry = Meshes.Find(Id);
	const blendity_link::GlbMesh* G = Incoming ? Incoming : PreviousGeometry;
	if (!A || !Desc || !G || !AcceptGeometry(blendity_link::Json{}, Id))
		return false;
	TArray<FMeshDescription*> Levels{Desc->Get()};
	const blendity_link::Json* Lod = LodMsgs.Find(Id);
	const TMap<int32, TSharedPtr<FMeshDescription>>* More = Incoming ? nullptr : LodDescs.Find(Id);
	const size_t ScreenCount = Lod ? (*Lod)["screen"].size() : 0;
	if (ScreenCount > MAX_STATIC_MESH_LODS) return false;
	const int32 N = int32(ScreenCount);
	for (int32 L = 1; L < N && More && More->Contains(L); L++)
		Levels.Add((*More)[L].Get());
	if (Levels.Num() < N)
		Levels.SetNum(1);  // (a level still on its way: the mesh alone until it comes)
	UStaticMeshComponent* Component = A->GetStaticMeshComponent();
	if (G->sections.empty())
	{
		if (Incoming)
		{
			Descriptions.Add(Id, MoveTemp(IncomingDesc));
			Meshes.Add(Id, MoveTemp(*Incoming));
			LodDescs.Remove(Id);
		}
		if (Bulk) Bulk->InvalidateGeometry(Id);
		DirtyMesh.Remove(Id);
		DirtyCollision.Remove(Id);
		LinkResponses(Component, nullptr);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AppliedBodies.Remove(Id);
		RefreshMeshes.Remove(Id);
		Displayed.Remove(Id);
		Component->SetStaticMesh(nullptr);
		AssignMaterials(Id);
		return true;
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UStaticMesh::StaticClass(), FName(*FString::Printf(TEXT("BlendityBody_%lld_Mesh"), Id))), RF_Transient);
	for (int32 Slot : G->slots)
	{
		const FName SlotName = SectionSlotName(Slot);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, SlotName, SlotName));
	}
	if (!G->uvs1.empty()) Mesh->SetLightMapCoordinateIndex(1);
	if (!BuildPreviewMesh(*Mesh, Levels, true)) return false;
	FStaticMeshRenderData* Render = Mesh->GetRenderData();
	if (!Render || Render->LODResources.Num() != Levels.Num()) return false;
	for (int32 L = 1; L < Render->LODResources.Num(); ++L)
		Render->ScreenSize[L].Default = (float)(*Lod)["screen"][L - 1].number(0);

	if (Incoming)
	{
		if (Bulk && Bulk->Charts.Contains(Id) &&
			(!PreviousGeometry || !FBlendityBulk::SameChartAttributes(*PreviousGeometry, *Incoming)))
			Bulk->InvalidateChart(Id);
		Descriptions.Add(Id, MoveTemp(IncomingDesc));
		G = &Meshes.Add(Id, MoveTemp(*Incoming));
		LodDescs.Remove(Id); // Inbound LODs belong to the new base mesh.
	}
	// A full sync rebuilds the transient mesh. Carry over manual simple shapes on that same actor.
	UStaticMesh* Previous = Component->GetStaticMesh().Get();
	if (const auto* Deformation = Deforming.Find(Id)) Previous = Deformation->Original.Get();
	if (IsLinkBody(Previous, Id) && Previous->GetBodySetup())
	{
		if (!Mesh->GetBodySetup()) Mesh->CreateBodySetup();
		auto& To = Mesh->GetBodySetup()->AggGeom;
		const auto& From = Previous->GetBodySetup()->AggGeom;
		auto CopyManual = [](auto& Out, const auto& In) {
			for (const auto& Elem : In)
				if (!IsLinkPrimitive(Elem)) Out.Add(Elem);
		};
		CopyManual(To.BoxElems, From.BoxElems);
		CopyManual(To.SphereElems, From.SphereElems);
		CopyManual(To.SphylElems, From.SphylElems);
		CopyManual(To.ConvexElems, From.ConvexElems);
	}
	const auto* Applied = ApplyCollision(Id, Mesh);
	DirtyMesh.Remove(Id);
	DirtyCollision.Remove(Id);
	// Preserve a bulk binding only when both its native mesh and decoded geometry still match.
	if (Bulk)
	{
		if (auto* Instance = Bulk->Instances.Find(Id); Instance && Instance->Mesh.IsValid())
		{
			const auto* Asset = Instance->Ids.IsEmpty() ? nullptr : Bulk->Assets.Find(Instance->Ids[0]);
			if (Previous && Instance->Mesh.Get() == Previous && Asset && FBlendityBulk::Matches((*Asset)->Geometry, *G))
				Instance->Mesh = Mesh;
			else
			{
				Bulk->Restore(*this, Id);
				Bulk->InvalidateGeometry(Id);
			}
		}
	}
	LinkResponses(Component, Applied);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	auto* Display = Component->GetStaticMesh().Get();
	if (!Component->SetStaticMesh(Mesh) || Component->GetStaticMesh().Get() != Mesh) return false;
	TrackPreview(Id, Display, Mesh);
	AppliedBodies.Add(Id, Mesh);
	// Both ordinary and paired final meshes arrive here. A deferred collision or
	// LOD rebuild may carry forward refresh eligibility, never establish it.
	if (Incoming || RefreshMeshes.Contains(Id)) RefreshMeshes.Add(Id, Mesh);
	LinkCollisionMode(Component, Mesh, Applied);
	AssignMaterials(Id);
	return true;
}

static bool ValidCompound(const blendity_link::Json& Parts)
{
	if (!Parts.size())
		return false;
	TSet<FString> SeenIds;
	auto Scalar = [](const blendity_link::Json& V) {
		return V.type == blendity_link::Json::Num && FMath::Abs(V.num) <= 1.e6;
	};
	auto VectorOf = [&](const blendity_link::Json& V, size_t N) {
		if (V.size() != N) return false;
		for (const auto& X : V.arr)
			if (!Scalar(X)) return false;
		return true;
	};
	for (const auto& P : Parts.arr)
	{
		const std::string& Key = P["part"].string();
		if (Key.empty() || Key.size() > 20 || Key[0] == '0' || Key.find_first_not_of("0123456789") != std::string::npos ||
			(Key.size() == 20 && Key > "18446744073709551615"))
			return false;
		const FString Token(UTF8_TO_TCHAR(Key.c_str()));
		if (SeenIds.Contains(Token)) return false;
		SeenIds.Add(Token);
		if (!VectorOf(P["center"], 3) || !VectorOf(P["size"], 3) || !VectorOf(P["rotation"], 4) ||
			!Scalar(P["radius"]) || !Scalar(P["height"]) || P["radius"].num < 0 || P["height"].num < 0)
			return false;
		double Norm = 0;
		for (const auto& X : P["rotation"].arr) Norm += X.num * X.num;
		if (FMath::Abs(Norm - 1.) > 0.0002) return false;
		const auto& Kind = P["shape"].string();
		if (Kind == "box")
		{
			for (const auto& X : P["size"].arr)
				if (X.num < 0.002) return false;
		}
		else if ((Kind != "sphere" && Kind != "capsule") || P["radius"].num < 0.001 ||
			(Kind == "capsule" && P["height"].num <= 2 * P["radius"].num))
			return false;
	}
	return true;
}

static void AddLinkPrimitive(UBodySetup& Body, const blendity_link::Json& Part, FName Name)
{
	const std::string& Shape = Part["shape"].string();
	const FVector Center = Vec(blendity_link::position_to_unreal(Part["center"]));
	const FVector Size = Vec(blendity_link::scale_to_unreal(Part["size"])) * 100.0;
	const double Radius = Part["radius"].number(0.5) * 100.0, Height = Part["height"].number(2.0) * 100.0;
	const auto R = blendity_link::rotation_to_unreal(Part["rotation"]);
	const FRotator Turn = FQuat(R.x, R.y, R.z, R.w).GetNormalized().Rotator();
	if (Shape == "box")
	{
		FKBoxElem Box((float)Size.X, (float)Size.Y, (float)Size.Z);
		Box.SetName(Name);
		Box.Center = Center;
		Box.Rotation = Turn;
		Body.AggGeom.BoxElems.Add(Box);
	}
	else if (Shape == "sphere")
	{
		FKSphereElem Sphere((float)Radius);
		Sphere.SetName(Name);
		Sphere.Center = Center;
		Body.AggGeom.SphereElems.Add(Sphere);
	}
	else if (Shape == "hull" && Part["part"].type == blendity_link::Json::Str)
	{
		FKConvexElem Hull;
		Hull.SetName(Name);
		const FQuat Rotation = FQuat(R.x, R.y, R.z, R.w).GetNormalized();
		for (const auto& Point : Part["vertices"].arr)
			Hull.VertexData.Add(Center + Rotation.RotateVector(Vec(blendity_link::position_to_unreal(Point))));
		Hull.UpdateElemBox();
		Body.AggGeom.ConvexElems.Add(MoveTemp(Hull));
	}
	else if (Shape == "capsule")
	{
		FKSphylElem Capsule((float)Radius, (float)FMath::Max(0.0, Height - 2.0 * Radius));
		Capsule.SetName(Name);
		Capsule.Center = Center;
		Capsule.Rotation = Turn;
		Body.AggGeom.SphylElems.Add(Capsule);
	}
}

/* The collider as the body's simple collision: a box, sphere or capsule (Unreal's sphyl, up Z as Blendity's is up Y) at
 * its centre, or the mesh's convex hull; a Mesh collider is the triangles themselves (complex as simple). */
const blendity_link::Json* FBlendityLinkApplier::ApplyCollision(int64 Id, UStaticMesh* Mesh) const
{
	const blendity_link::Json* C = ColliderMsgs.Find(Id);
	if (!C)
		return nullptr;
	const blendity_link::Json Empty;
	if ((*C)["t"].str == "colliderSet")
	{
		const FVector Scale = Alive(Id)->GetActorScale3D().GetAbs();
		if (Scale.ContainsNaN() || Scale.GetMin() < 1.e-6 || Scale.GetMax() - Scale.GetMin() > 1.e-6)
		{
			UE_LOG(LogTemp, Warning, TEXT("Blendity unsupported scale on owner %lld"), Id);
			C = &Empty; // Keep the accepted snapshot for a later representable scale.
		}
	}
	const FString Shape = FString(UTF8_TO_TCHAR((*C)["shape"].string().c_str()));
	if (!Mesh->GetBodySetup()) Mesh->CreateBodySetup();
	UBodySetup* Body = Mesh->GetBodySetup();
	// This transient mesh belongs to the actor. Keep hand-added primitives and other components.
	Body->AggGeom.BoxElems.RemoveAll(IsLinkPrimitive);
	Body->AggGeom.SphereElems.RemoveAll(IsLinkPrimitive);
	Body->AggGeom.SphylElems.RemoveAll(IsLinkPrimitive);
	Body->AggGeom.ConvexElems.RemoveAll(IsLinkPrimitive);
	const FName Single(TEXT("BlendityLink:Single"));
	if ((*C)["t"].str == "colliderSet")
	{
		for (const auto& Part : (*C)["parts"].arr)
			AddLinkPrimitive(*Body, Part, FName(*FString::Printf(TEXT("BlendityLink:%s"), UTF8_TO_TCHAR(Part["part"].str.c_str()))));
	}
	else if (Shape == TEXT("none"))
	{
		const auto& ColliderParts = (*C)["parts"];
		if (ValidCompound(ColliderParts))
			for (const auto& Part : ColliderParts.arr)
				AddLinkPrimitive(*Body, Part, FName(*FString::Printf(TEXT("BlendityLink:%s"), UTF8_TO_TCHAR(Part["part"].string().c_str()))));
	}
	else if (Shape == TEXT("convex"))
	{
		FKConvexElem Hull;
		Hull.SetName(Single);
		for (const blendity_link::Vec3& P : Meshes.FindChecked(Id).positions)
			Hull.VertexData.Add(Vec(P));
		Hull.UpdateElemBox();
		Body->AggGeom.ConvexElems.Add(Hull);
	}
	else
		AddLinkPrimitive(*Body, *C, Single);
	// Project defaults may substitute render triangles in the gaps between authored primitives.
	Body->CollisionTraceFlag = Shape == TEXT("mesh") ? CTF_UseComplexAsSimple : CTF_UseSimpleAsComplex;
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	return C == &Empty ? nullptr : C;
}

void FBlendityLinkApplier::OnLod(const blendity_link::Json& J)
{
	const size_t Count = J["screen"].size();
	if (Count > MAX_STATIC_MESH_LODS) return;
	const int64 Id = J["id"].id();
	LodMsgs.Add(Id, J);
	if (TMap<int32, TSharedPtr<FMeshDescription>>* More = LodDescs.Find(Id))
		for (auto It = More->CreateIterator(); It; ++It)
			if (It.Key() >= int32(Count))
				It.RemoveCurrent();
	DirtyMesh.Add(Id);
}

/* Review 380: the actors LOD and collider messages changed, once for the batch - a full rebuild for their levels, the
 * body alone for a collider. */
void FBlendityLinkApplier::Flush()
{
	if (ProjectSync) ProjectSync->Save();
	if (Volumes.has_pending()) Volumes.expire();
	if (bVolumesDirty) RefreshVolumePreviews();
	for (auto It = DirtyMesh.CreateIterator(); It; ++It)
		if (Held.Contains(*It) || Followers.Contains(*It)) It.RemoveCurrent();
	for (auto It = DirtyCollision.CreateIterator(); It; ++It)
	{
		if (const auto* Source = Followers.Find(*It)) ChangedSources.Add(*Source);
		if (Held.Contains(*It) || Followers.Contains(*It)) It.RemoveCurrent();
	}
	for (int64 Id : DirtyMesh.Array())
		if (!Deforming.Contains(Id))  // (a mesh still deforming is rebuilt whole when it settles)
			Rebuild(Id);
	if (DirtyCollision.Num())
	{
		TMap<UStaticMesh*, int32> Uses;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			if (UStaticMesh* Mesh = It->GetStaticMesh().Get()) ++Uses.FindOrAdd(Mesh);
		for (int64 Id : DirtyCollision.Array())
		{
			if (Deforming.Contains(Id)) continue;
			auto* Actor = Cast<AStaticMeshActor>(Alive(Id));
			if (Actor && Uses.FindRef(Actor->GetStaticMeshComponent()->GetStaticMesh().Get()) > 1)
				Rebuild(Id);
			else
				UpdateCollision(Id);
		}
	}
	for (int64 Id : DirtyCollision.Array())
		if (!Deforming.Contains(Id))
			DirtyCollision.Remove(Id);
	FlushSharedPreviews();
}

void FBlendityLinkApplier::UpdateCollision(int64 Id)
{
	AStaticMeshActor* A = Cast<AStaticMeshActor>(Alive(Id));
	UStaticMesh* Mesh = A ? A->GetStaticMeshComponent()->GetStaticMesh().Get() : nullptr;
	if (!IsLinkBody(Mesh, Id))
		return;
	const auto* Current = ColliderMsgs.Find(Id);
	if (Current && (*Current)["shape"].string() == "convex" && !Meshes.Contains(Id))
		return;
	const auto* Applied = ApplyCollision(Id, Mesh);
	LinkResponses(A->GetStaticMeshComponent(), Applied);
	LinkCollisionMode(A->GetStaticMeshComponent(), Mesh, Applied);
	A->GetStaticMeshComponent()->RecreatePhysicsState();
	DirtyCollision.Remove(Id);
}

void FBlendityLinkApplier::OnLodMesh(const blendity_link::Json& J, const TArray<uint8>& Bin)
{
	const int64 Id = J["id"].id();
	if (Held.Contains(Id) || Followers.Contains(Id) || !AcceptGeometry(J, Id)) return;
	const double WireLevel = J["level"].number(0);
	const blendity_link::Json* Lod = LodMsgs.Find(Id);
	if (!Lod || !(WireLevel >= 1 && WireLevel < MAX_STATIC_MESH_LODS)) return;
	const int32 Level = int32(WireLevel);
	if (WireLevel != Level || size_t(Level) >= (*Lod)["screen"].size()) return;
	const auto* Base = Meshes.Find(Id);
	blendity_link::GlbMesh G;
	if (!Alive(Id) || !blendity_link::read_glb(Bin.GetData(), Bin.Num(), G) || G.sections.empty())
		return;
	for (int32 Slot : G.slots)
		if (Base && std::find(Base->slots.begin(), Base->slots.end(), Slot) == Base->slots.end()) return;
	TSharedPtr<FMeshDescription> Desc = MakeShared<FMeshDescription>();
	FillDescription(G, *Desc);
	LodDescs.FindOrAdd(Id).Add(Level, Desc);
	DirtyMesh.Add(Id);
}

void FBlendityLinkApplier::OnColliderSet(const blendity_link::Json& J)
{
	using namespace blendity_link::ac2;
	if (bNeedsSync) return;
	if (J["t"].str != "colliderSet" || !integer(J["v"], 2) || J["v"].num != 2 || J.obj.size() > 32 || !unique(J) ||
		!integer(J["id"], 9007199254740991.) || J["id"].num == 0 || !decimal(J["seq"]))
	{
		bNeedsSync = true;
		UE_LOG(LogTemp, Warning, TEXT("Blendity invalid colliderSet envelope. Resync required."));
		return;
	}
	const int64 Id = J["id"].id();
	if (!Cast<AStaticMeshActor>(Alive(Id))) return;
	const auto& Seq = J["seq"].str;
	if (const auto* Old = LastSet.Find(Id))
	{
		const auto& Prev = (*Old)["seq"].str;
		if (before(Seq, Prev)) return;
		if (Seq == Prev)
		{
			if (!same(J, *Old))
			{
				bNeedsSync = true;
				UE_LOG(LogTemp, Warning, TEXT("Blendity conflicting colliderSet %lld seq %s. Resync required."), Id, UTF8_TO_TCHAR(Seq.c_str()));
			}
			return;
		}
	}
	LastSet.Add(Id, J);
	const bool bSet = supported(J) && Cast<AStaticMeshActor>(Alive(Id));
	const bool bRemove = J["op"].str == "remove" && J.obj.size() == 5;
	const auto& Reason = J["reason"].str;
	const bool bUnavailable = J["op"].str == "unavailable" && J.obj.size() == 6 &&
		!Reason.empty() && Reason.size() <= 64 &&
		Reason.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
	ColliderMsgs.Add(Id, bSet ? J : blendity_link::Json{});
	DirtyCollision.Add(Id);
	if (bSet || bRemove)
		UE_LOG(LogTemp, Display, TEXT("Blendity queued collision %lld seq %s (%s)"), Id, UTF8_TO_TCHAR(Seq.c_str()),
			bSet ? TEXT("set") : TEXT("remove"));
	if (!bSet && !bRemove)
		UE_LOG(LogTemp, Warning, TEXT("Blendity retired collision %lld seq %s (%s)"), Id, UTF8_TO_TCHAR(Seq.c_str()),
			bUnavailable ? UTF8_TO_TCHAR(J["reason"].str.c_str()) : TEXT("invalid or unsupported set"));
}

void FBlendityLinkApplier::OnCollider(const blendity_link::Json& J)
{
	const int64 Id = J["id"].id();
	if (!Cast<AStaticMeshActor>(Alive(Id))) return;
	if (LastSet.Contains(Id) && J.has("parts")) return;
	if (const auto* Active = ColliderMsgs.Find(Id))
		if ((*Active)["t"].str == "colliderSet") return; // Singles require a prior retirement.
	// Json::has treats null as absent. Even a null parts field marks a compound
	// snapshot, so a mixed envelope must never fall back to a single primitive.
	bool bHasParts = false;
	for (const auto& Field : J.obj)
		if (Field.first == "parts")
		{
			bHasParts = true;
			break;
		}
	if (bHasParts && J["shape"].string() != "none")
		ColliderMsgs.Add(Id, blendity_link::Json{});
	else if (J["shape"].str == "hull")
		ColliderMsgs.Add(Id, blendity_link::Json{});
	else
		ColliderMsgs.Add(Id, J);
	DirtyCollision.Add(Id);
}

void FBlendityLinkApplier::OnDeform(const blendity_link::Json& J, const TArray<uint8>& Bin)
{
	const int64 Id = J["id"].id();
	AStaticMeshActor* A = Cast<AStaticMeshActor>(Alive(Id));
	blendity_link::GlbMesh* G = Meshes.Find(Id);
	const FString* Topo = Topology.Find(Id);
	if (Held.Contains(Id) || Followers.Contains(Id) || !AcceptGeometry(J, Id)) return;
	const bool bCurrent = RefreshMeshes.Remove(Id) > 0;
	if (!A || !G || G->sections.empty() || !Topo || J["verts"].number() != Bin.Num() / 12.)
		return;
	if (*Topo != FString::Printf(TEXT("%.17g/%.17g"), J["topology"].number(0), J["verts"].number(0)))
		return;  // (a newer mesh is on its way; a deform follows it)
	if (!blendity_link::apply_deform(*G, Bin.GetData(), Bin.Num()))
		return;
	TSharedPtr<FMeshDescription>* Desc = Descriptions.Find(Id);
	if (!Desc || !DeformDescription(*G, **Desc))
		return;
	if (!Deforming.Contains(Id))
		Deforming.Add(Id, FDeformation{0.0, TStrongObjectPtr<UStaticMesh>(A->GetStaticMeshComponent()->GetStaticMesh().Get())});
	A->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);  // (first: setting the mesh would ask for its collision)
	auto* Before = A->GetStaticMeshComponent()->GetStaticMesh().Get();
	auto* Preview = BuildMesh(**Desc, *G, A->GetActorLabel(), false);
	if (!Preview || !Preview->GetRenderData() || !A->GetStaticMeshComponent()->SetStaticMesh(Preview) ||
		A->GetStaticMeshComponent()->GetStaticMesh().Get() != Preview) return;
	TrackPreview(Id, Before, Preview);
	Deforming.FindChecked(Id).Time = FPlatformTime::Seconds();
	if (bCurrent) RefreshMeshes.Add(Id);
	AssignMaterials(Id);
}

void FBlendityLinkApplier::Settle()
{
	const double Now = FPlatformTime::Seconds();
	for (auto It = Deforming.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().Time < 0.5)
			continue;
		Rebuild(It.Key());  // (round 380: its LODs and collider with it)
		It.RemoveCurrent();
	}
	Flush();  // (round 380)
}

void FBlendityLinkApplier::AssignMaterials(int64 Id)
{
	AStaticMeshActor* A = Cast<AStaticMeshActor>(Alive(Id));
	const TArray<int32>* Keys = Slots.Find(Id);
	if (!A)
		return;
	const blendity_link::GlbMesh* G = Meshes.Find(Id);
	const int32 Count = G ? (int32)G->sections.size() : Keys ? Keys->Num() : 0;
	UStaticMeshComponent* Component = A->GetStaticMeshComponent();
	if (auto* Applied = AppliedMaterials.Find(Id))
		for (auto It = Applied->CreateIterator(); It; ++It)
		{
			const int32 Section = It.Key();
			if (Section < Count && Keys && !Keys->IsEmpty())
			{
				const int32 Slot = G ? G->slots[Section] : Section;
				if (Keys->IsValidIndex(Slot)) continue;
			}
			if (Component->OverrideMaterials.IsValidIndex(Section) && Component->OverrideMaterials[Section] == It.Value().Get())
				Component->SetMaterial(Section, nullptr);
			It.RemoveCurrent();
		}
	if (!Keys || Keys->IsEmpty()) return;
	for (int32 I = 0; I < Count; I++)
	{
		const int32 Slot = G ? G->slots[I] : I;
		if (!Keys->IsValidIndex(Slot)) continue;
		const int32 Key = (*Keys)[Slot];
		const TStrongObjectPtr<UMaterialInstanceDynamic>* M = Materials.Find(Key);
		if (M && M->IsValid())
		{
			auto& Previous = AppliedMaterials.FindOrAdd(Id).FindOrAdd(I);
			if (Component->OverrideMaterials.IsValidIndex(I) && Component->OverrideMaterials[I] &&
				Component->OverrideMaterials[I] != Previous.Get()) continue;
			// Direct and legacy refreshes also arrive for a bulk-managed slot.
			// Keep the exact bound instance (including local edits) until retirement.
			if (Bulk && Previous.IsValid() && Component->GetMaterial(I) == Previous.Get())
				if (const auto* Instance = Bulk->Instances.Find(Id))
					if (Instance->Mesh.IsValid() && Instance->Keys.IsValidIndex(Slot) &&
						Bulk->Materials[Instance->Keys[Slot]].Get() == Previous.Get())
						continue;
			Component->SetMaterial(I, M->Get());
			Previous = M->Get();
		}
	}
}

/* Round 377: the base of Live Link's materials - a Color parameter times a BaseMap texture parameter (white until a
 * texture comes) as the base colour - made once in code (the engine's BasicShapeMaterial has no texture). */
static TStrongObjectPtr<UMaterial> GTexturedBase;  // (released at the module's shutdown, before UObjects go: review 377)

void BlendityReleaseTexturedBase() { GTexturedBase.Reset(); }

static UMaterialInterface* TexturedBase()
{
	TStrongObjectPtr<UMaterial>& Made = GTexturedBase;
	if (Made.IsValid())
		return Made.Get();
	UMaterial* M = NewObject<UMaterial>(GetTransientPackage(), TEXT("BlendityLiveLinkMaterial"), RF_Transient);
	UMaterialExpressionVectorParameter* Col = NewObject<UMaterialExpressionVectorParameter>(M);
	Col->ParameterName = TEXT("Color");
	Col->DefaultValue = FLinearColor::White;
	UMaterialExpressionTextureSampleParameter2D* Tex = NewObject<UMaterialExpressionTextureSampleParameter2D>(M);
	Tex->ParameterName = TEXT("BaseMap");
	Tex->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	UMaterialExpressionMultiply* Mul = NewObject<UMaterialExpressionMultiply>(M);
	Mul->A.Expression = Col;
	Mul->B.Expression = Tex;
	M->GetExpressionCollection().AddExpression(Col);
	M->GetExpressionCollection().AddExpression(Tex);
	M->GetExpressionCollection().AddExpression(Mul);
	M->GetEditorOnlyData()->BaseColor.Expression = Mul;
	M->PreEditChange(nullptr);
	M->PostEditChange();
	Made.Reset(M);
	return M;
}

/* Does a material message name this texture key in one of its maps? */
static bool NamesTexture(const blendity_link::Json& J, int32 Key)
{
	for (const auto& Kv : J["maps"].obj)
		if ((int32)Kv.second["texture"].number(0) == Key)
			return true;
	return false;
}

/* Round 377: a texture's pixels as PNG bytes, decoded into a transient texture of its own; the materials naming its
 * key take it. */
void FBlendityLinkApplier::OnTexture(const blendity_link::Json& J, const TArray<uint8>& Bin)
{
	const int32 Key = (int32)J["key"].number(0);
	IImageWrapperModule& Wrappers = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Png = Wrappers.CreateImageWrapper(EImageFormat::PNG);
	TArray64<uint8> Raw;
	if (!Png.IsValid() || !Png->SetCompressed(Bin.GetData(), Bin.Num()) || !Png->GetRaw(ERGBFormat::BGRA, 8, Raw))
		return;
	/* The key's texture again when its size is the same, its pixels written in place (review 377: a new one each message
	 * held gigabytes until a garbage collection while a texture was dragged). */
	const TStrongObjectPtr<UTexture2D>* Had = Textures.Find(Key);
	UTexture2D* Tex = Had && Had->IsValid() && (*Had)->GetSizeX() == Png->GetWidth() && (*Had)->GetSizeY() == Png->GetHeight() ? Had->Get() : nullptr;
	if (!Tex)
		Tex = UTexture2D::CreateTransient(Png->GetWidth(), Png->GetHeight(), PF_B8G8R8A8);
	if (!Tex)
		return;
	Tex->SRGB = !J["non_color"].boolean();
	void* Data = Tex->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
	FMemory::Memcpy(Data, Raw.GetData(), FMath::Min<int64>(Raw.Num(), Tex->GetPlatformData()->Mips[0].BulkData.GetBulkDataSize()));
	Tex->GetPlatformData()->Mips[0].BulkData.Unlock();
	Tex->UpdateResource();
	Textures.Add(Key, TStrongObjectPtr<UTexture2D>(Tex));
	TArray<blendity_link::Json> Again;
	for (const auto& Kv : MaterialMsgs)
		if (NamesTexture(Kv.Value, Key))
			Again.Add(Kv.Value);
	for (const blendity_link::Json& M : Again)
		OnMaterial(M);
}

bool FBlendityLinkApplier::OnMaterial(const blendity_link::Json& J)
{
	const int32 Key = (int32)J["key"].number(0);
	bool Applied = false;
	if (BlendityTranslateMaterial(J, Textures, Materials.FindOrAdd(Key), &Applied))
	{
		if (Applied || !J.has("feature")) MaterialMsgs.Add(Key, J);
		for (const auto& Kv : Slots)
			if (Kv.Value.Contains(Key)) AssignMaterials(Kv.Key);
		return Applied;
	}
	TStrongObjectPtr<UMaterialInstanceDynamic>* Found = Materials.Find(Key);
	UMaterialInstanceDynamic* M = Found && Found->IsValid() ? Found->Get() : nullptr;
	if (!M)
	{
		UMaterialInterface* Base = TexturedBase();
		if (!Base)
			Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Base)
			return false;
		M = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
		Materials.Add(Key, TStrongObjectPtr<UMaterialInstanceDynamic>(M));  // (kept while the applier lives, freed with it)
	}
	const blendity_link::Json& C = J["gltf"]["pbrMetallicRoughness"]["baseColorFactor"];
	const FLinearColor Color(C.size() > 0 ? C[0].number(0.8) : 0.8, C.size() > 1 ? C[1].number(0.8) : 0.8, C.size() > 2 ? C[2].number(0.8) : 0.8,
							 C.size() > 3 ? C[3].number(1.0) : 1.0);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	const TStrongObjectPtr<UTexture2D>* BaseMap = Textures.Find((int32)J["maps"]["Base Map"]["texture"].number(0));
	UTexture* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	M->SetTextureParameterValue(TEXT("BaseMap"), BaseMap && BaseMap->IsValid() ? BaseMap->Get() : White);  // (a map taken off: white again)
	for (const auto& Kv : Slots)
		if (Kv.Value.Contains(Key))
			AssignMaterials(Kv.Key);
	return false;
}

void FBlendityLinkApplier::OnLight(const blendity_link::Json& J)
{
	const int64 Id = J["id"].id();
	AActor* Obj = Alive(Id);
	UWorld* W = World.Get();
	if (!Obj || !W)
		return;
	const FString Type(UTF8_TO_TCHAR(J["type"].string().c_str()));
	UClass* Want = Type == TEXT("directional") ? ADirectionalLight::StaticClass() : Type == TEXT("spot") ? ASpotLight::StaticClass() : APointLight::StaticClass();
	TWeakObjectPtr<AActor>* Part = Parts.Find(Id);
	AActor* L = Part && Part->IsValid() ? Part->Get() : nullptr;
	if (L && L->GetClass() != Want)
	{
		L->Destroy(false, false);
		L = nullptr;
	}
	if (!L)
	{
		FActorSpawnParameters P;
		P.ObjectFlags = RF_Transient;
		L = W->SpawnActor<AActor>(Want, P);
		if (!L)
			return;
		L->AttachToActor(Obj, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		L->SetFolderPath(FolderName);
		Parts.Add(Id, L);
	}
	const blendity_link::Json& C = J["color"];
	ULightComponent* LC = L->FindComponentByClass<ULightComponent>();
	if (!LC)
		return;
	LC->SetLightColor(FLinearColor(C[0].number(1), C[1].number(1), C[2].number(1)));
	LC->SetIntensity(J["intensity"].number(1) * (Type == TEXT("directional") ? 3.14159265 : 1000.0));  // (lux for a sun, candela-ish for the others)
	if (UPointLightComponent* PL = Cast<UPointLightComponent>(LC))
		PL->SetAttenuationRadius(J["range"].number(10) * 100.0);
	if (USpotLightComponent* SL = Cast<USpotLightComponent>(LC))
	{
		SL->SetOuterConeAngle(J["spot_angle"].number(30) * 0.5);
		SL->SetInnerConeAngle(J["inner_spot_angle"].number(21.8) * 0.5);
	}
}

void FBlendityLinkApplier::OnCamera(const blendity_link::Json& J)
{
	const int64 Id = J["id"].id();
	AActor* Obj = Alive(Id);
	UWorld* W = World.Get();
	if (!Obj || !W)
		return;
	TWeakObjectPtr<AActor>* Part = Parts.Find(Id);
	ACameraActor* Cam = Part && Part->IsValid() ? Cast<ACameraActor>(Part->Get()) : nullptr;
	if (!Cam)
	{
		if (Part && Part->IsValid()) Part->Get()->Destroy(false, false);
		FActorSpawnParameters P;
		P.ObjectFlags = RF_Transient;
		Cam = W->SpawnActor<ACameraActor>(P);
		if (!Cam)
			return;
		Cam->AttachToActor(Obj, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Cam->SetFolderPath(FolderName);
		Parts.Add(Id, Cam);
	}
	UCameraComponent* C = Cam->GetCameraComponent();
	const bool bOrtho = J["orthographic"].boolean();
	C->SetProjectionMode(bOrtho ? ECameraProjectionMode::Orthographic : ECameraProjectionMode::Perspective);
	C->SetOrthoWidth(J["ortho_size"].number(5) * 2.0 * 100.0 * 16.0 / 9.0);
	/* Blendity's fov is vertical, Unreal's horizontal: at 16:9. */
	const double V = FMath::DegreesToRadians(J["fov"].number(60));
	C->SetFieldOfView(FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(V * 0.5) * 16.0 / 9.0)));
	C->SetAspectRatio(16.0f / 9.0f);
}

/* ------------------------------------------------------------------ the look (round 376) */

static FLinearColor Col(const blendity_link::Json& C, float R, float G, float B)
{
	return FLinearColor(C[0].number(R), C[1].number(G), C[2].number(B));
}

/* One of the look's actors: made once (transient, in the Live Link folder, tagged as Blendity's), found after. */
AActor* FBlendityLinkApplier::LookActor(TWeakObjectPtr<AActor>& Slot, UClass* Class, const TCHAR* Label)
{
	UWorld* W = World.Get();
	if (Slot.IsValid() || !W)
		return Slot.Get();
	FActorSpawnParameters P;
	P.ObjectFlags = RF_Transient;
	AActor* A = W->SpawnActor<AActor>(Class, P);
	if (!A)
		return nullptr;
	A->Tags.Add(IdTag);
	A->Tags.Add(FName(TEXT("BlendityKind:look")));
	A->SetActorLabel(Label, false);
	A->SetFolderPath(FolderName);
	Slot = A;
	return A;
}

/* The world: its strength on a SkyLight captured from the level, tinted by the sky colour (a plain colour's), the
 * Gradient's ground as its lower hemisphere (Unreal draws no gradient sky of its own); the distance fog as an
 * ExponentialHeightFog starting where Blendity's starts, its density within Unreal's range and thinner the longer the
 * fog (an approximation: Unreal's fog is exponential). An HDRI isn't loaded here. */
void FBlendityLinkApplier::OnWorld(const blendity_link::Json& J)
{
	const FString Mode(UTF8_TO_TCHAR(J["mode"].string().c_str()));
	if (ASkyLight* S = Cast<ASkyLight>(LookActor(Sky, ASkyLight::StaticClass(), TEXT("Blendity Sky Light"))))
	{
		USkyLightComponent* L = S->GetLightComponent();
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensity(J["strength"].number(1));
		L->SetLightColor(Mode == TEXT("color") ? Col(J["color"], 0.05f, 0.05f, 0.05f) : Col(J["sky"], 0.45f, 0.52f, 0.62f));
		L->bLowerHemisphereIsBlack = false;
		L->SetLowerHemisphereColor(Col(J["ground"], 0.16f, 0.15f, 0.14f));
		L->RecaptureSky();
	}
	const blendity_link::Json& F = J["fog"];
	AExponentialHeightFog* Fg = Cast<AExponentialHeightFog>(LookActor(Fog, AExponentialHeightFog::StaticClass(), TEXT("Blendity Fog")));
	if (!Fg)
		return;
	UExponentialHeightFogComponent* C = Fg->GetComponent();
	const double Start = F["start"].number(10), End = F["end"].number(60);
	C->SetVisibility(F["enabled"].boolean());
	C->SetStartDistance(Start * 100.0);
	C->SetFogDensity(FMath::Clamp(0.5 / FMath::Max(End - Start, 0.1), 0.0, 0.05));  // (Unreal's slider tops at 0.05)
	C->SetFogInscatteringColor(Col(F["color"], 0.6f, 0.65f, 0.75f));
}

void FBlendityLinkApplier::OnRender(const blendity_link::Json& J)
{
	ExposureStops = J["exposure"].number(0);
	ApplyPost();
}

void FBlendityLinkApplier::OnFilters(const blendity_link::Json& J)
{
	Effects = J["effects"];
	GradeStops = 0;
	for (size_t i = 0; i < Effects.size(); i++)
		if (Effects[i]["type"].string() == "Color Grading" && Effects[i]["enabled"].boolean(true))
			GradeStops = Effects[i]["fields"]["Exposure"].number(0);
	ApplyPost();
}

/* An unbound PostProcessVolume: the exposure (the render's and a Color Grading's) as the exposure bias, Bloom, Vignette
 * and the grading's contrast and saturation. Unreal's tone mapper is its own: the view transform isn't changed. */
void FBlendityLinkApplier::ApplyPost()
{
	APostProcessVolume* V = Cast<APostProcessVolume>(LookActor(Post, APostProcessVolume::StaticClass(), TEXT("Blendity Look")));
	if (!V)
		return;
	V->bUnbound = true;
	FPostProcessSettings& S = V->Settings;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = ExposureStops + GradeStops;
	S.bOverride_BloomIntensity = S.bOverride_BloomThreshold = S.bOverride_VignetteIntensity = true;
	S.bOverride_ColorContrast = S.bOverride_ColorSaturation = true;
	S.BloomIntensity = 0, S.VignetteIntensity = 0;
	S.ColorContrast = FVector4(1, 1, 1, 1), S.ColorSaturation = FVector4(1, 1, 1, 1);
	for (size_t i = 0; i < Effects.size(); i++)
	{
		const blendity_link::Json& E = Effects[i];
		const blendity_link::Json& Fd = E["fields"];
		const std::string& Type = E["type"].string();
		if (!E["enabled"].boolean(true))
			continue;
		if (Type == "Bloom")
			S.BloomIntensity = Fd["Intensity"].number(0.6), S.BloomThreshold = Fd["Threshold"].number(1);
		if (Type == "Vignette")
			S.VignetteIntensity = Fd["Intensity"].number(0.4);
		if (Type == "Color Grading")
			S.ColorContrast = FVector4(1, 1, 1, 1 + Fd["Contrast"].number(0)), S.ColorSaturation = FVector4(1, 1, 1, 1 + Fd["Saturation"].number(0));
	}
}

const FMeshDescription* FBlendityLinkApplier::ImportedDescription(AActor* Selected)
{
	auto* Owner = Objects.FindKey(TWeakObjectPtr<AActor>(Selected));
	if (!Owner || !Bulk || !Bulk->Current(*this, *Owner)) return nullptr;
	auto* Chart = Bulk->Charts.Find(*Owner);
	return Chart && Chart->Placement == Bulk->Instances[*Owner].Placement ? Chart->Description.Get() : nullptr;
}

namespace
{
const bool RestoreMissing126 = FBlendityLinkApplier::RegisterAction(TEXT("Restore all missing paired previews"),
	[](FBlendityLinkApplier& Link, FString& Result) { return Link.ResolveMissing126(true,Result); });
const bool UnlinkMissing126 = FBlendityLinkApplier::RegisterAction(TEXT("Unlink all missing paired previews"),
	[](FBlendityLinkApplier& Link, FString& Result) { return Link.ResolveMissing126(false,Result); });
}

bool FBlendityLinkApplier::ResolveMissing126(bool bRestore, FString& Result)
{
	Result = TEXT("Pair this project with a saved Blendity workspace first.");
	return ProjectSync && ProjectSync->Resolve(*this,bRestore,Result);
}
