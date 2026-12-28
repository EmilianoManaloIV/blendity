// SPDX-License-Identifier: GPL-2.0-or-later
// Send to Blendity (round 374, task 0351): see BlendityLinkSnapshot.h.
#include "BlendityLinkSnapshot.h"

#include "BlendityLinkProtocol.h"
#include "BlendityLinkApplier.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "AssetExportTask.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "EngineUtils.h"
#include "Engine/Blueprint.h"
#include "Exporters/Exporter.h"
#include "Exporters/FbxExportOption.h"
#include "HAL/FileManager.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
const FName LiveLinkTag(TEXT("BlendityLiveLink"));  // (the applier's: Blendity's own actors, never sent back)

std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

FString AttachPath(const AActor* A)
{
	FString Path = A->GetActorLabel();
	for (const AActor* P = A->GetAttachParentActor(); P; P = P->GetAttachParentActor())
		Path = P->GetActorLabel() + TEXT("/") + Path;
	return Path;
}

void ReadLight(const AActor* A, blendity_link::SnapActor& S)
{
	const ULightComponent* L = A->FindComponentByClass<ULightComponent>();
	if (!L)
		return;
	const FLinearColor C = L->GetLightColor();
	S.color[0] = C.R, S.color[1] = C.G, S.color[2] = C.B;
	S.intensity = L->Intensity;
	S.light = Cast<UDirectionalLightComponent>(L) ? 1 : Cast<USpotLightComponent>(L) ? 3 : Cast<UPointLightComponent>(L) ? 2 : Cast<URectLightComponent>(L) ? 4 : 0;
	const USpotLightComponent* Spot = Cast<USpotLightComponent>(L);
	if (Spot)
		S.outer_deg = Spot->OuterConeAngle, S.inner_deg = Spot->InnerConeAngle;
	if (const ULocalLightComponent* Local = Cast<ULocalLightComponent>(L))  // (lumens, EV or unitless: candela, as the snapshot's - review 374)
	{
		S.radius_cm = Local->AttenuationRadius;
		const float CosHalf = Spot ? FMath::Cos(FMath::DegreesToRadians(Spot->OuterConeAngle)) : -1.0f;
		S.intensity = L->Intensity * ULocalLightComponent::GetUnitsConversionFactor(Local->IntensityUnits, ELightUnits::Candelas, CosHalf);
	}
	if (const URectLightComponent* Rect = Cast<URectLightComponent>(L))
		S.width_cm = Rect->SourceWidth, S.height_cm = Rect->SourceHeight;
}

void ReadCamera(const AActor* A, blendity_link::SnapActor& S)
{
	const UCameraComponent* C = A->FindComponentByClass<UCameraComponent>();
	if (!C)
		return;
	S.camera = true;
	S.hfov_deg = C->FieldOfView, S.aspect = C->AspectRatio;
	S.ortho = C->ProjectionMode == ECameraProjectionMode::Orthographic, S.ortho_width_cm = C->OrthoWidth;
	S.near_cm = GNearClippingPlane;
}

/* Whether an actor goes: one with a mesh, a light or a camera, or a Blueprint's (not WorldSettings, brushes, fog...). */
bool Sendable(const AActor* A)
{
	return A->FindComponentByClass<UStaticMeshComponent>() || A->FindComponentByClass<USkeletalMeshComponent>() || A->FindComponentByClass<ULightComponent>() ||
	       A->FindComponentByClass<UCameraComponent>() || UBlueprint::GetBlueprintFromClass(A->GetClass());
}

blendity_link::SnapActor ReadActor(const AActor* A)
{
	blendity_link::SnapActor S;
	S.name = Utf8(A->GetActorLabel()), S.path = Utf8(AttachPath(A));
	if (UBlueprint::GetBlueprintFromClass(A->GetClass()))  // (a Blueprint's: its path, so the way back finds the same class)
		S.cls = Utf8(A->GetClass()->GetPathName());
	const USceneComponent* Placed = A->FindComponentByClass<ULightComponent>();  // (a light's or camera's own place in a Blueprint)
	Placed = Placed ? Placed : A->FindComponentByClass<UCameraComponent>();
	const FTransform T = Placed ? Placed->GetComponentTransform() : A->GetActorTransform();
	const FVector L = T.GetLocation(), Sc = T.GetScale3D();
	const FQuat Q = T.GetRotation();
	S.loc[0] = L.X, S.loc[1] = L.Y, S.loc[2] = L.Z;
	S.quat[0] = Q.X, S.quat[1] = Q.Y, S.quat[2] = Q.Z, S.quat[3] = Q.W;
	S.scale[0] = Sc.X, S.scale[1] = Sc.Y, S.scale[2] = Sc.Z;
	ReadLight(A, S);
	ReadCamera(A, S);
	return S;
}

/* The sent actors' model through Unreal's FBX exporter, as an automated task (no options dialog) with its options set
 * here, not the user's last ones (the axes model_rotation assumes); exactly the sent actors selected for it (Live
 * Link's own never in it: review 374), the user's selection put back after. */
bool ExportActors(UWorld* World, const FString& File, const TArray<AActor*>& Sent)
{
	TArray<AActor*> Was;
	GEditor->GetSelectedActors()->GetSelectedObjects<AActor>(Was);
	GEditor->SelectNone(false, true, false);
	for (AActor* A : Sent)
		GEditor->SelectActor(A, true, false, true);
	UFbxExportOption* Options = NewObject<UFbxExportOption>();
	Options->bASCII = false, Options->bForceFrontXAxis = false, Options->LevelOfDetail = false, Options->Collision = false;
	Options->VertexColor = true, Options->bExportMorphTargets = true;
	UAssetExportTask* Task = NewObject<UAssetExportTask>();
	Task->Object = World;
	Task->Filename = File;
	Task->bSelected = true;
	Task->bReplaceIdentical = true;
	Task->bPrompt = false;
	Task->bAutomated = true;
	Task->Options = Options;
	const bool bOk = UExporter::RunAssetExportTask(Task);
	GEditor->SelectNone(false, true, false);
	for (AActor* A : Was)
		GEditor->SelectActor(A, true, false, true);
	GEditor->NoteSelectionChange();
	return bOk;
}
}

bool BlendityWriteSnapshot(bool bSelectedOnly, FString& Message)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
		return Message = TEXT("Send to Blendity: no level is open"), false;
	blendity_link::Endpoint Found;
	const bool bLinked = blendity_link::read_discovery(blendity_link::discovery_path(), Found) && !Found.inbox.empty();
	const FString Inbox = bLinked ? FString(UTF8_TO_TCHAR(Found.inbox.c_str())) : FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Blendity"));
	const FString Name = World->GetMapName();
	const FString Folder = Inbox / (Name + TEXT(".blendity-snapshot")), Json = Folder / TEXT("snapshot.json");
	IFileManager::Get().MakeDirectory(*Folder, true);
	IFileManager::Get().Delete(*Json);  // (an earlier send's: never read half-written)
	std::vector<blendity_link::SnapActor> Actors;
	TArray<AActor*> Sent;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* A = *It;
		if (A->ActorHasTag(LiveLinkTag) || (bSelectedOnly && !A->IsSelected()) || A->IsEditorOnly() || !Sendable(A))
			continue;
		Actors.push_back(ReadActor(A));
		Sent.Add(A);
	}
	if (Actors.empty())
		return Message = bSelectedOnly ? TEXT("Send to Blendity: select the actors to send") : TEXT("Send to Blendity: the level has no meshes, lights or cameras"), false;
	if (!ExportActors(World, Folder / (Name + TEXT(".fbx")), Sent))
		return Message = TEXT("Send to Blendity: Unreal's FBX export failed (see the Output Log)"), false;
	const std::string Text = blendity_link::snapshot_json(Utf8(TEXT("Unreal ") + FEngineVersion::Current().ToString(EVersionComponent::Minor)), Utf8(Name),
	                                                      Utf8(Name + TEXT(".fbx")), Actors);
	const FString Tmp = Json + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Text.c_str())), *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) || !IFileManager::Get().Move(*Json, *Tmp))
		return Message = TEXT("Send to Blendity: couldn't write ") + Json, false;
	Message = bLinked ? FString::Printf(TEXT("Sent to Blendity: %s (%d actors)"), *Name, (int)Actors.size())
	                  : FString::Printf(TEXT("Blendity's Live Link isn't running: the snapshot is in %s - drop it on Blendity"), *Folder);
	return true;
}

// Return proposals are a separate, explicitly initiated path. The legacy snapshot never grants write access.
namespace BlendityReturnEdits
{
using namespace blendity_return;
struct FSource
{
	int64 Id = 0;
	bool Active = true;
	bool Inbound = false;
	std::string Target, Topology;
	Fields Bases, Before;
	TWeakObjectPtr<AActor> Actor, Part;
	TWeakObjectPtr<ULevel> Level;
	TWeakObjectPtr<UStaticMesh> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
};

struct FState
{
	Session Wire;
	TMap<AActor*, FSource> Sources;
};

static TMap<FBlendityLinkApplier*, FState> States;

// An authoritative update must never be mistaken for a local edit. Retain
// stamps until the sender supplies a fresh base, including across full sync.
void Invalidate(FBlendityLinkApplier& App, const blendity_link::Message& M)
{
	auto* State = States.Find(&App);
	if (!State) return;
	auto Retire = [](FSource& Source)
	{
		Source.Active = false;
		Source.Inbound = true;
	};
	const auto& T = M.type;
	if (T == "sync" || T == "material" || T == "ll125_materials" || T == "texture")
	{
		for (auto& Pair : State->Sources)
			if (T == "sync" || Pair.Value.Bases.count("material")) Retire(Pair.Value);
		return;
	}
	auto RetireOwner = [&](int64 Id)
	{
		if (auto* Source = State->Sources.Find(App.Alive(Id))) Retire(*Source);
	};
	if (T == "pose")
	{
		for (const auto& Bone : M.json["bones"].arr) RetireOwner(Bone[0].id());
	}
	else if (T == "object" || T == "transform" || T == "delete" || T == "camera" || T == "light" || T == "mesh")
		RetireOwner(M.json["id"].id());
}

static bool Eligible(FBlendityLinkApplier& App, AActor* Actor)
{
	return App.GetWorld() && IsValid(Actor) && !Actor->IsEditorOnly() && Actor->GetWorld() == App.GetWorld() &&
	       Actor->GetLevel() == App.GetWorld()->GetCurrentLevel() && Actor->ActorHasTag(LiveLinkTag) &&
	       Actor->HasAnyFlags(RF_Transient) && Actor->GetRootComponent();
}

static bool ReadPart(FBlendityLinkApplier& App, FSource& Source, Fields& Values, bool Initial)
{
	const bool Light = Source.Bases.count("light") != 0;
	if (!Light && !Source.Bases.count("camera"))
		return true;
	AActor* Part = App.GetLightPart(Source.Id);
	if (!IsValid(Part) || Part->IsEditorOnly() || !Part->HasAnyFlags(RF_Transient) ||
	    Part->GetAttachParentActor() != Source.Actor.Get() || Part->GetLevel() != Source.Level.Get() ||
	    (!Initial && Source.Part.Get() != Part))
		return false;
	if (Initial)
		Source.Part = Part;
	if (Light)
	{
		auto* L = Part->FindComponentByClass<ULightComponent>();
		if (!L || Source.Bases.count("camera"))
			return false;
		auto* Point = Cast<UPointLightComponent>(L);
		auto* Spot = Cast<USpotLightComponent>(L);
		if (!Point && !Cast<UDirectionalLightComponent>(L))
			return false;
		const FLinearColor C = L->GetLightColor();
		Values["light"] = numbers({L->Intensity / (Point ? 1000.0 : 3.14159265), C.R, C.G, C.B,
		                           Point ? Point->AttenuationRadius / 100.0 : 0.0,
		                           Spot ? Spot->OuterConeAngle * 2.0 : 0.0, Spot ? Spot->InnerConeAngle * 2.0 : 0.0});
		return !Values["light"].empty();
	}
	auto* Camera = Part->FindComponentByClass<UCameraComponent>();
	if (!Camera || !FMath::IsNearlyEqual(Camera->AspectRatio, 16.f / 9.f) ||
	    Camera->FieldOfView <= 0 || Camera->FieldOfView >= 180 || Camera->OrthoWidth <= 0)
		return false;
	const double Vertical = 2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * .5)) * 9.0 / 16.0);
	Values["camera"] = numbers({Camera->ProjectionMode == ECameraProjectionMode::Orthographic ? 1.0 : 0.0,
	                            FMath::RadiansToDegrees(Vertical), Camera->OrthoWidth * 9.0 / 3200.0});
	return !Values["camera"].empty();
}

static bool Capture(FBlendityLinkApplier& App, FState& State, FSource& Source, Fields& Values, bool Initial)
{
	AActor* Actor = Source.Actor.Get();
	if (!Eligible(App, Actor) || App.Alive(Source.Id) != Actor || Actor->GetLevel() != Source.Level.Get())
		return false;
	auto* Root = Actor->GetRootComponent();
	if (!Root->GetAttachSocketName().IsNone() || Root->IsUsingAbsoluteLocation() ||
	    Root->IsUsingAbsoluteRotation() || Root->IsUsingAbsoluteScale())
		return false;
	Values["hierarchy"] = "root";
	if (auto* Parent = Actor->GetAttachParentActor())
	{
		auto* Binding = State.Sources.Find(Parent);
		if (!Binding || !Binding->Active || !Eligible(App, Parent) || Binding->Actor.Get() != Parent || App.Alive(Binding->Id) != Parent ||
		    Root->GetAttachParent() != Parent->GetRootComponent() || Parent->IsAttachedTo(Actor))
			return false;
		Values["hierarchy"] = Binding->Target;
	}
	const auto T = Root->GetRelativeTransform();
	const auto P = T.GetLocation(), S = T.GetScale3D();
	const auto Q = T.GetRotation();
	Values["transform"] = transform(P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z);
	if (Values["transform"].empty())
		return false;

	// The applier allocates a new transient mesh on every topology rebuild.
	auto* Component = Cast<UStaticMeshComponent>(Root);
	UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
	if (Component && (!IsValid(Mesh) || !Mesh->HasAnyFlags(RF_Transient)))
		return false;
	if (Initial)
		Source.Mesh = Mesh;
	else if (Source.Mesh.IsStale() || Source.Mesh.Get() != Mesh)
		return false;
	if (Source.Bases.count("material"))
	{
		auto* Mat = Component ? Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0)) : nullptr;
		if (!IsValid(Mat) || (!Initial && Source.Material.Get() != Mat))
			return false;
		if (Initial)
			Source.Material = Mat;
		const FLinearColor Color = Mat->K2_GetVectorParameterValue(TEXT("Color"));
		Values["material"] = numbers({0, Color.R, Color.G, Color.B, Color.A});
		if (Values["material"].empty())
			return false;
	}
	return ReadPart(App, Source, Values, Initial);
}

static void Reset(FBlendityLinkApplier& App)
{
	States.Remove(&App);
}

// Keep the prior weak references even when refreshing fails. Repeating the same
// source packet must never bless a replacement mesh, material or attached part.
static bool Refresh(const FSource& Previous, FSource& Source)
{
	if (Previous.Target != Source.Target || Previous.Level != Source.Level ||
	    revision(Previous.Topology) > revision(Source.Topology))
		return false;
	if (Previous.Topology == Source.Topology && (Previous.Mesh.IsStale() || Previous.Mesh != Source.Mesh))
		return false;
	for (const auto& Base : Source.Bases)
	{
		auto Old = Previous.Bases.find(Base.first);
		if (Old == Previous.Bases.end())
			continue;
		if (revision(Old->second) > revision(Base.second))
			return false;
		if (Old->second != Base.second)
			continue;
		if (Base.first == "material" && (Previous.Material.IsStale() || Previous.Material != Source.Material))
			return false;
		if ((Base.first == "light" || Base.first == "camera") && (Previous.Part.IsStale() || Previous.Part != Source.Part))
			return false;
		if (Previous.Inbound && Source.Before.at(Base.first) != Previous.Before.at(Base.first))
			return false;
		Source.Before[Base.first] = Previous.Before.at(Base.first);
	}
	return true;
}

static void Receive(FBlendityLinkApplier& App, const blendity_link::Message& M)
{
	const Json& J = M.json;
	auto& State = States.FindOrAdd(&App);
	auto& Wire = State.Wire;
	if (M.type == "edit_ack" || M.type == "ll125_ack")
	{
		Wire.acknowledge(J);
		return;
	}
	const bool Joined = M.type == "ll125_edit_base";
	if (!Joined && M.type != "edit_source")
		return;
	Session Offered{J["project"].string(), J["peer"].string(), J["scene"].string(), J["session"].string(),
	                revision(J["sequence"].string())};
	const double Id = Joined ? static_cast<double>(revision(J["id"].str)) : J["id"].number();
	if (Joined && (J["origin"].str != Offered.Peer || Offered.Project != Offered.Scene ||
		J["field"].str != "transform" || J["base"].str != J["bases"]["transform"].str ||
		J["target"].str != "v1/" + Offered.Scene + "/object/" + J["id"].str + "/root")) return;
	if (!Wire.accepts_source(Offered) || (!Joined && !J["id"].integer_token) || !(Id > 0 && Id <= 9007199254740991.0))
		return;
	FSource Source;
	Source.Id = static_cast<int64>(Id);
	AActor* Actor = App.Alive(Source.Id);
	auto* Previous = State.Sources.Find(Actor);
	if (Previous)
		Previous->Active = false;
	Source.Target = J["target"].string();
	Source.Topology = J["topology"].string();
	if (!Eligible(App, Actor) || !identity(Source.Target, Offered.Scene) || !revision(Source.Topology))
		return;
	Source.Actor = Actor;
	Source.Level = Actor->GetLevel();
	for (const char* Field : {"transform", "hierarchy", "material", "camera", "light"})
	{
		if (Joined && FCStringAnsi::Strcmp(Field, "transform") != 0) continue;
		const auto& Base = J["bases"][Field].string();
		if (revision(Base))
			Source.Bases.emplace(Field, Base);
	}
	if (Source.Bases.empty() || !Capture(App, State, Source, Source.Before, true))
		return;
	// A repeated source stamp must not turn an unsent local change into the new baseline.
	if (Previous && Previous->Actor.Get() == Actor && !Refresh(*Previous, Source))
		return;
	Wire = Offered;
	State.Sources.Add(Actor, MoveTemp(Source));
}

static bool Propose(FBlendityLinkApplier& App, FString& Result)
{
	auto* State = States.Find(&App);
	if (!App.CanWrite(Result))
		return false;
	if (!GEditor || !State || State->Wire.Pending || App.IsPlaying() || GEditor->PlayWorld)
		return Result = TEXT("Wait for an active edit source outside Play and any pending decision."), false;
	TArray<AActor*> Selected;
	GEditor->GetSelectedActors()->GetSelectedObjects<AActor>(Selected);
	auto* Source = Selected.Num() == 1 ? State->Sources.Find(Selected[0]) : nullptr;
	Fields Now;
	if (!Source || !Source->Active || !Capture(App, *State, *Source, Now, false))
		return Result = TEXT("Select one current generated actor. Refresh changed meshes, levels or attachments."), false;
	const auto Line = State->Wire.proposal(Source->Target, Source->Topology, Source->Bases, Source->Before, Now);
	if (Line.empty())
		return Result = TEXT("No supported change with current source revisions."), false;
	if (!App.SendEdit(Line))
		return Result = TEXT("Proposal could not be queued. Check the connection."), false;
	// Retire only this actor until its authoritative refresh. Other actors may have unsent edits.
	Source->Active = false;
	State->Wire.Pending = true;
	Result = TEXT("Sent for Blendity review. Local changes retained.");
	return true;
}

static const bool Registered = FBlendityLinkApplier::RegisterFeature("edits", 1, Receive, Reset) &&
                               FBlendityLinkApplier::RegisterAction(TEXT("Propose selected actor edits"), Propose);
}
