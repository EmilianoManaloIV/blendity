// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityVolumeGroup.h"
#include "BlendityBoxDepth.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "GameFramework/PlayerController.h"
#include "Modules/ModuleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, BlendityVolumes)

namespace
{
bool ReadTrigger(const FString& Json, blendity_volume::Trigger& Policy)
{
	TSharedPtr<FJsonObject> Fields;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Fields) || !Fields) return false;
	for (const auto& Pair : Fields->Values)
	{
		const TSharedPtr<FJsonObject>* Field = nullptr;
		FString Type;
		if (!Pair.Value || !Pair.Value->TryGetObject(Field) || !Field || !Field->IsValid() ||
			!(*Field)->TryGetStringField(TEXT("type"), Type)) return false;
		if (Pair.Key == TEXT("cooldown"))
		{
			if (Type != TEXT("number") || !(*Field)->TryGetNumberField(TEXT("value"), Policy.cooldown) ||
				!FMath::IsFinite(Policy.cooldown) || Policy.cooldown < 0 || Policy.cooldown > 86400) return false;
			continue;
		}
		bool Flag = false;
		if (Type != TEXT("bool") || !(*Field)->TryGetBoolField(TEXT("value"), Flag)) return false;
		if (Pair.Key == TEXT("enter")) Policy.enter = Flag;
		else if (Pair.Key == TEXT("stay")) Policy.stay = Flag;
		else if (Pair.Key == TEXT("exit")) Policy.exit = Flag;
		else if (Pair.Key == TEXT("once_per_visit")) Policy.once = Flag;
		else return false;
	}
	return true;
}
// A proxy owns exactly one selected primitive. Never enable or query the render mesh aggregate.
UPrimitiveComponent* MakeProxy(AActor* Group, const FBlendityVolumeMember& Member)
{
	if (!Member.bEnabled || Member.MemberId.IsEmpty() || !Member.Local.IsValid() ||
		Member.Local.GetScale3D().GetMin() <= 0 || Member.Half.ContainsNaN() ||
		!FMath::IsFinite(Member.Radius) || !FMath::IsFinite(Member.HalfHeight) ||
		Member.Radius < 0 || Member.HalfHeight < 0)
		return nullptr;

	if (!Member.Vertices.IsEmpty())
	{
		if (Member.Vertices.Num() < 4 ||
			Member.Vertices.ContainsByPredicate([](const FVector& V) { return V.ContainsNaN(); }))
			return nullptr;
		auto* Hull = NewObject<UProceduralMeshComponent>(Group);
		Hull->bUseComplexAsSimpleCollision = false;
		Hull->AddCollisionConvexMesh(Member.Vertices);
		return Hull;
	}
	if (Member.HalfHeight > 0)
	{
		if (Member.Radius <= 0 || Member.HalfHeight < Member.Radius) return nullptr;
		auto* Capsule = NewObject<UCapsuleComponent>(Group);
		Capsule->InitCapsuleSize(Member.Radius, Member.HalfHeight);
		return Capsule;
	}
	if (Member.Radius > 0)
	{
		auto* Sphere = NewObject<USphereComponent>(Group);
		Sphere->InitSphereRadius(Member.Radius);
		return Sphere;
	}
	if (Member.Half.GetMin() <= 0) return nullptr;
	auto* Box = NewObject<UBoxComponent>(Group);
	Box->InitBoxExtent(Member.Half);
	return Box;
}

// Signed distance to the nearest supporting face in centimetres.
double Depth(UPrimitiveComponent* Proxy, FVector Point)
{
	const FTransform& World = Proxy->GetComponentTransform();
	const FVector Offset = World.InverseTransformPositionNoScale(Point);
	if (auto* Box = Cast<UBoxComponent>(Proxy))
		return (Box->GetScaledBoxExtent() - Offset.GetAbs()).GetMin();
	if (auto* Sphere = Cast<USphereComponent>(Proxy))
		return Sphere->GetScaledSphereRadius() - Offset.Size();
	if (auto* Capsule = Cast<UCapsuleComponent>(Proxy))
	{
		const double Segment = Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere();
		return Capsule->GetScaledCapsuleRadius() -
			(Offset - FVector(0, 0, FMath::Clamp(Offset.Z, -Segment, Segment))).Size();
	}
	UBodySetup* Body = Proxy->GetBodySetup();
	if (!Body || Body->AggGeom.ConvexElems.Num() != 1) return -1;
	TArray<FPlane> Planes;
	Body->AggGeom.ConvexElems[0].GetPlanes(Planes);
	if (Planes.Num() < 4) return -1;
	double Result = MAX_dbl;
	for (const FPlane& Plane : Planes)
		Result = FMath::Min(Result, -Plane.TransformBy(World.ToMatrixWithScale()).PlaneDot(Point));
	return Result;
}

struct FSample
{
	float Best = 0;
	FVector Point = FVector::ZeroVector;
};
using FDepths = TMap<TWeakObjectPtr<AActor>, FSample>;

blendity_volume::Vec3 Coordinates(FVector P)
{
	return {P.X, P.Y, P.Z};
}

void CollectBox(UPrimitiveComponent* Proxy, std::vector<blendity_volume::BlendBox>& Boxes)
{
	const auto* Box = Cast<UBoxComponent>(Proxy);
	if (!Box) return;
	const FVector Half = Box->GetScaledBoxExtent();
	const FQuat Rotation = Box->GetComponentQuat();
	const FVector Extent = Rotation.GetAxisX().GetAbs() * Half.X +
		Rotation.GetAxisY().GetAbs() * Half.Y + Rotation.GetAxisZ().GetAbs() * Half.Z;
	// Axis permutations from coordinate conversion are also world-aligned.
	if (!FMath::IsNearlyEqual(Extent.X * Extent.Y * Extent.Z, Half.X * Half.Y * Half.Z,
		Half.X * Half.Y * Half.Z * 1.e-8)) return;
	const FVector Center = Box->GetComponentLocation();
	Boxes.push_back({Coordinates(Center - Extent), Coordinates(Center + Extent)});
}

void Sample(FDepths& Depths, UPrimitiveComponent* Proxy, AActor* Target, FVector Point, bool bOverlap)
{
	const double D = Depth(Proxy, Point);
	if (!bOverlap && D < 0) return;
	FSample& Hit = Depths.FindOrAdd(Target);
	Hit.Point = Point;
	Hit.Best = FMath::Max(Hit.Best, float(D * 0.01));
}
}

ABlendityVolumeGroup::ABlendityVolumeGroup()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("VolumeRoot")));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ABlendityVolumeGroup::BeginPlay()
{
	for (const auto& Effect : Effects)
	{
		blendity_volume::Trigger Policy;
		if (Effect.Purpose == TEXT("trigger") && ReadTrigger(Effect.FieldsJson, Policy))
			Triggers.Add(Effect.ProfileId, Policy);
	}
	Super::BeginPlay();
	if (GroupId.IsEmpty()) return;
	for (const auto& Member : Members)
	{
		UPrimitiveComponent* Proxy = MakeProxy(this, Member);
		if (!Proxy) continue;
		Proxy->SetCanEverAffectNavigation(false);
		Proxy->SetHiddenInGame(true);
		Proxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Proxy->SetCollisionObjectType(ECC_WorldDynamic);
		Proxy->SetGenerateOverlapEvents(false);
		Proxy->SetupAttachment(GetRootComponent());
		Proxy->SetRelativeTransform(Member.Local.GetRelativeTransform(GetActorTransform()));
		Proxy->RegisterComponent();
		Proxies.Add(Proxy);
	}
	UpdateCollision();
}

void ABlendityVolumeGroup::UpdateCollision()
{
	const int32 Desired = bCellLoaded && bEnabled && bActors ? Mask : 0;
	if (ActiveMask == Desired) return;
	ActiveMask = Desired;
	FCollisionResponseContainer Responses;
	Responses.SetAllChannels(ECR_Ignore);
	for (int32 Index = 0; Index < ECC_MAX && Index < 32; ++Index)
		if (uint32(Desired) & (1u << Index))
			Responses.SetResponse(ECollisionChannel(Index), ECR_Overlap);
	for (UPrimitiveComponent* Proxy : Proxies)
	{
		if (!IsValid(Proxy)) continue;
		Proxy->SetCollisionResponseToChannels(Responses);
		Proxy->SetGenerateOverlapEvents(Desired != 0);
		Proxy->SetCollisionEnabled(Desired ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
}

void ABlendityVolumeGroup::SetCellLoaded(bool bLoaded)
{
	if (bCellLoaded == bLoaded) return;
	bCellLoaded = bLoaded;
	if (bLoaded) bRestoreOccupancy = true;
	if (!HasActorBegunPlay()) return;
	UpdateCollision();
	if (!bLoaded) ResetVisits();
}

bool ABlendityVolumeGroup::PinEffect(const FString& ProfileId)
{
	if (bRetiring || GroupId.IsEmpty() || ProfileId.IsEmpty()) return false;
	for (const auto& Pin : PinnedEffects)
		if (Pin.GroupId == GroupId && Pin.Effect.ProfileId == ProfileId) return false;
	const FBlendityVolumeEffect* Candidate = nullptr;
	for (const auto& Effect : Effects)
	{
		if (Effect.ProfileId != ProfileId) continue;
		if (Candidate || Effect.Version != 1 || Effect.Key.IsEmpty()) return false;
		Candidate = &Effect;
	}
	if (!Candidate) return false;
	const auto Approved = *Candidate;
#if WITH_EDITOR
	if (!HasActorBegunPlay()) Modify();
#endif
	if (!bRequirePinnedBindings) ResetVisits();
	bRequirePinnedBindings = true;
	auto& Pin = PinnedEffects.AddDefaulted_GetRef();
	Pin.GroupId = GroupId;
	Pin.Effect = Approved;
	return true;
}

bool ABlendityVolumeGroup::UnpinEffect(const FString& ProfileId)
{
	if (bRetiring) return false;
	const FString Id = ProfileId;
	const auto Matches = [&](const FBlendityPinnedEffect& Pin) {
		return Pin.GroupId == GroupId && Pin.Effect.ProfileId == Id;
	};
	if (!PinnedEffects.ContainsByPredicate(Matches)) return false;
#if WITH_EDITOR
	if (!HasActorBegunPlay()) Modify();
#endif
	if (bRequirePinnedBindings)
	{
		TGuardValue<bool> Guard(bRetiring, true);
		const uint64 Generation = VisitGeneration;
		const auto Snapshot = Visits;
		for (const auto& Pair : Snapshot)
		{
			if (Generation != VisitGeneration) break;
			Notify(Pair.Key, Pair.Value.Recipient, &OnCancel, 0, &Id);
		}
	}
	PinnedEffects.RemoveAll(Matches);
	return true;
}

bool ABlendityVolumeGroup::MatchesApproval(const FBlendityVolumeEffect& Effect) const
{
	if (!bRequirePinnedBindings)
		return LocalBindings.ContainsByPredicate([&](const FBlendityLocalBinding& Binding) {
			return Binding.Version == Effect.Version && Binding.Key.Equals(Effect.Key, ESearchCase::CaseSensitive)
				&& Binding.Purpose.Equals(Effect.Purpose, ESearchCase::CaseSensitive);
		});

	const FBlendityPinnedEffect* Match = nullptr;
	for (const auto& Pin : PinnedEffects)
	{
		if (Pin.GroupId != GroupId || Pin.Effect.ProfileId != Effect.ProfileId) continue;
		if (Match || !Pin.bEnabled) return false;
		Match = &Pin;
	}
	if (!Match || GroupId.IsEmpty() || Effect.ProfileId.IsEmpty()) return false;
	const auto& Approved = Match->Effect;
	return Approved.Version == Effect.Version &&
		Approved.Key.Equals(Effect.Key, ESearchCase::CaseSensitive) &&
		Approved.Purpose.Equals(Effect.Purpose, ESearchCase::CaseSensitive) &&
		Approved.FieldsJson.Equals(Effect.FieldsJson, ESearchCase::CaseSensitive);
}

const FBlendityWeight* ABlendityVolumeGroup::Adapter(const FString& Purpose, ERecipient& Recipient) const
{
	Recipient = ERecipient::Listener;
	if (Purpose == TEXT("audio")) return &OnAudio;
	Recipient = ERecipient::Camera;
	if (Purpose == TEXT("post_processing")) return &OnPostProcess;
	// Old maps used generic actor events for these purposes.
	if (!bRequirePinnedBindings) return nullptr;
	if (Purpose == TEXT("environment")) return &OnWeather;
	if (Purpose == TEXT("water")) return &OnWater;
	Recipient = ERecipient::Actor;
	if (Purpose == TEXT("streaming")) return &OnStreaming;
	if (Purpose == TEXT("navigation")) return &OnNavigation;
	return nullptr;
}

bool ABlendityVolumeGroup::IsEffectBound(const FBlendityVolumeEffect& Effect) const
{
	static const TArray<FString> Known = {
		TEXT("post_processing"), TEXT("trigger"), TEXT("audio"), TEXT("environment"),
		TEXT("water"), TEXT("damage"), TEXT("healing"), TEXT("interaction"),
		TEXT("checkpoint"), TEXT("streaming"), TEXT("navigation"), TEXT("occlusion"), TEXT("custom")
	};
	if (Effect.Key.IsEmpty() || Effect.Version != 1 || !Known.ContainsByPredicate(
		[&](const FString& Purpose) { return Purpose.Equals(Effect.Purpose, ESearchCase::CaseSensitive); })) return false;
	if (!MatchesApproval(Effect)) return false;
	ERecipient Recipient;
	if (const auto* Handler = Adapter(Effect.Purpose, Recipient)) return Handler->IsBound();
	if (Effect.Purpose == TEXT("trigger"))
	{
		const auto* Policy = Triggers.Find(Effect.ProfileId);
		return Policy && ((Policy->enter && OnEnter.IsBound()) || (Policy->stay && OnStay.IsBound()) ||
			(Policy->exit && OnExit.IsBound()));
	}
	return OnEnter.IsBound() || OnStay.IsBound() || OnExit.IsBound();
}

void ABlendityVolumeGroup::Notify(TWeakObjectPtr<AActor> TargetKey, ERecipient Recipient, FBlendityVisit* Event, float Amount, const FString* Only)
{
	using blendity_volume::Change;
	const uint64 Generation = VisitGeneration;
	for (const auto& Effect : Effects)
	{
		if (Generation != VisitGeneration) return;
		if (Only && Effect.ProfileId != *Only) continue;
		AActor* Target = TargetKey.Get();
		if (!IsEffectBound(Effect)) continue;
		ERecipient Expected;
		if (const auto* Handler = Adapter(Effect.Purpose, Expected))
		{
			if (Recipient != Expected) continue;
			if (bRequirePinnedBindings)
			{
				// Remove before dispatch so nested unload or EndPlay cannot release twice.
				if (Amount > 0) Applied.FindOrAdd(TargetKey).Add(Effect.ProfileId);
				else if (auto* Active = Applied.Find(TargetKey))
				{
					if (!Active->Remove(Effect.ProfileId)) continue;
				}
				else continue;
			}
			Handler->Broadcast(Target, Effect, Amount);
			continue;
		}
		if (Recipient != ERecipient::Actor || !Event) continue;
		if (bRequirePinnedBindings)
		{
			if (Event == &OnEnter || Event == &OnStay) Applied.FindOrAdd(TargetKey).Add(Effect.ProfileId);
			else
			{
				auto* Active = Applied.Find(TargetKey);
				if (!Active || !Active->Remove(Effect.ProfileId)) continue;
			}
		}
		if (Effect.Purpose == TEXT("trigger") && Event != &OnCancel)
		{
			if (!IsValid(Target)) continue;
			const Change Kind = Event == &OnEnter ? Change::Enter : Event == &OnStay ? Change::Stay : Change::Exit;
			auto& Clock = Clocks.FindOrAdd(Target).FindOrAdd(Effect.ProfileId);
			if (!Clock.allow(Triggers.FindChecked(Effect.ProfileId), Kind, GetWorld()->GetTimeSeconds(),
				Event->IsBound())) continue;
		}
		Event->Broadcast(Target, Effect);
	}
}
void ABlendityVolumeGroup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateCollision();
	if (!bCellLoaded || !bEnabled || !Mask)
	{
		ResetVisits();
		return;
	}

	for (auto It = Clocks.CreateIterator(); It; ++It)
		if (!It.Key().IsValid()) It.RemoveCurrent();
	FDepths Depths;
	std::vector<blendity_volume::BlendBox> Boxes;
	for (UPrimitiveComponent* Proxy : Proxies)
	{
		if (!IsValid(Proxy)) continue;
		if (Distance > 0) CollectBox(Proxy, Boxes);
		TArray<UPrimitiveComponent*> Contacts;
		if (bActors) Proxy->GetOverlappingComponents(Contacts);
		for (UPrimitiveComponent* Other : Contacts)
		{
			if (!IsValid(Other) || !(uint32(Mask) & (1u << Other->GetCollisionObjectType()))) continue;
			AActor* Target = Other->GetOwner();
			if (!IsValid(Target) || Target->IsA<ABlendityVolumeGroup>() ||
				Target->IsA<APlayerController>() || Target->IsA<APlayerCameraManager>()) continue;
			Sample(Depths, Proxy, Target, Target->GetActorLocation(), true);
		}
		if ((!bCameras || !(OnPostProcess.IsBound() || OnWeather.IsBound() || OnWater.IsBound())) && (!bListeners || !OnAudio.IsBound())) continue;
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (!IsValid(PC) || !PC->IsLocalController()) continue;
			if (bCameras && IsValid(PC->PlayerCameraManager))
				Sample(Depths, Proxy, PC->PlayerCameraManager, PC->PlayerCameraManager->GetCameraLocation(), false);
			if (!bListeners) continue;
			FVector Location, Front, Right;
			PC->GetAudioListenerPosition(Location, Front, Right);
			Sample(Depths, Proxy, PC, Location, false);
		}
	}

	// Broadcast only after committing the complete snapshot. Blueprint callbacks may end play.
	for (auto& Pair : Depths)
	{
		auto& State = Visits.FindOrAdd(Pair.Key);
		if (Cast<APlayerCameraManager>(Pair.Key.Get())) State.Recipient = ERecipient::Camera;
		if (Cast<APlayerController>(Pair.Key.Get())) State.Recipient = ERecipient::Listener;
		if (Boxes.size() < 2 || Pair.Value.Best >= Distance) continue;
		const double Union = blendity_volume::union_depth(Coordinates(Pair.Value.Point), Boxes);
		Pair.Value.Best = FMath::Max(Pair.Value.Best, float(Union * 0.01));
	}
	struct FPending { TWeakObjectPtr<AActor> Target; ERecipient Recipient; FBlendityVisit* Event; float Amount; };
	TArray<FPending> Pending;
	for (auto It = Visits.CreateIterator(); It; ++It)
	{
		auto& State = It.Value();
		const FSample* D = Depths.Find(It.Key());
		const auto Delta = State.advance(D ? D->Best : -1.f, Weight, Distance, Transition, DeltaSeconds,
			bRestoreOccupancy, !It.Key().IsValid());
		using blendity_volume::Change;
		if (bRestoreOccupancy && State.inside && State.Recipient == ERecipient::Actor)
		{
			auto& Restored = Clocks.FindOrAdd(It.Key());
			for (const auto& Policy : Triggers)
				if (Policy.Value.once) Restored.FindOrAdd(Policy.Key).fired = true;
		}
		FBlendityVisit* Event = nullptr;
		switch (Delta)
		{
		case Change::Enter: Event = &OnEnter; break;
		case Change::Stay: Event = &OnStay; break;
		case Change::Exit: Event = &OnExit; break;
		case Change::Cancel: Event = &OnCancel; break;
		default: break;
		}
		Pending.Add({It.Key(), State.Recipient, Event, State.amount()});
		// Keep final recipients reachable if a callback unloads the cell.
	}
	bRestoreOccupancy = false;
	const uint64 Generation = VisitGeneration;
	for (const auto& Item : Pending)
	{
		if (!HasActorBegunPlay() || Generation != VisitGeneration) break;
		Notify(Item.Target, Item.Recipient, Item.Event, Item.Amount);
		const auto* State = Visits.Find(Item.Target);
		if (State && !State->inside && State->envelope <= 0)
		{
			Visits.Remove(Item.Target);
			Applied.Remove(Item.Target);
		}
	}
}

void ABlendityVolumeGroup::ResetVisits()
{
	if (bResetting) return;
	TGuardValue<bool> ResetGuard(bResetting, true);
	++VisitGeneration;
	TGuardValue<bool> Guard(bRetiring, true);
	Clocks.Reset();
	auto Previous = MoveTemp(Visits);
	for (const auto& Pair : Previous)
		Notify(Pair.Key, Pair.Value.Recipient, (bRequirePinnedBindings || Pair.Value.inside) ? &OnCancel : nullptr, 0);
	Applied.Reset();
	// A cancellation callback may already have run EndPlay.
	if (bClearTriggersAfterReset) Triggers.Reset();
	bClearTriggersAfterReset = false;
}

void ABlendityVolumeGroup::EndPlay(const EEndPlayReason::Type Reason)
{
	ResetVisits();
	for (UPrimitiveComponent* Proxy : Proxies) if (IsValid(Proxy)) Proxy->DestroyComponent();
	if (bResetting) bClearTriggersAfterReset = true;
	else Triggers.Reset();
	Proxies.Reset();
	ActiveMask = 0;
	bRestoreOccupancy = true;
	Super::EndPlay(Reason);
}
