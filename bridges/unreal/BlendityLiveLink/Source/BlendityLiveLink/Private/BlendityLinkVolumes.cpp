// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkApplier.h"

#include "BlendityVolumeGroup.h"
#include "Components/LineBatchComponent.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "LevelUtils.h"
#include "Math/RotationMatrix.h"
#include "ScopedTransaction.h"

#include <cstdlib>

namespace
{
using blendity_link::Json;
namespace vg1 = blendity_link::vg1;
const FName PreviewTag(TEXT("BlendityVolumePreview"));
const FName BakeFolder(TEXT("Blendity Volumes"));

FString Text(const Json& Value)
{
	return FString(UTF8_TO_TCHAR(Value.str.c_str()));
}

FVector GltfPosition(const Json& Value)
{
	const auto P = blendity_link::position_to_unreal(Value);
	return FVector(P.x, P.y, P.z);
}

FVector NativeAxes(double X, double Y, double Z)
{
	// vg1 analytic geometry is still in Blendity's native basis (no glTF X reflection).
	return FVector(Z, X, Y);
}

bool StoreBox(const FVector& Center, const FVector& X, const FVector& Y, const FVector& Z,
			  const FVector& Half, FBlendityVolumeMember& Out)
{
	const FVector Length(X.Size(), Y.Size(), Z.Size());
	if (Center.ContainsNaN() || Length.ContainsNaN() || Length.GetMin() < 1.e-8) return false;
	const FVector U = X / Length.X, V = Y / Length.Y, W = Z / Length.Z;
	if (FMath::Abs(FVector::DotProduct(FVector::CrossProduct(U, V), W)) < 1.e-8) return false;
	Out.Local.SetTranslation(Center);
	if (FMath::Abs(FVector::DotProduct(U, V)) < 1.e-8 &&
		FMath::Abs(FVector::DotProduct(U, W)) < 1.e-8 &&
		FMath::Abs(FVector::DotProduct(V, W)) < 1.e-8)
	{
		// A reflected box has the same support after flipping one of its axes.
		Out.Local.SetRotation(FRotationMatrix::MakeFromXY(U, V).ToQuat());
		Out.Half = Half * Length;
		return !Out.Half.ContainsNaN() && Out.Half.GetMin() > 0;
	}
	// Shear cannot be represented by an Unreal box. Keep its exact eight corners.
	for (int32 I = 0; I < 8; ++I)
	{
		const FVector Corner = X * (I & 1 ? Half.X : -Half.X) +
			Y * (I & 2 ? Half.Y : -Half.Y) + Z * (I & 4 ? Half.Z : -Half.Z);
		if (Corner.ContainsNaN()) return false;
		Out.Vertices.Add(Corner);
	}
	return true;
}

bool FullDimensional(const TArray<FVector>& Vertices)
{
	if (Vertices.Num() < 4) return false;
	const FVector A = Vertices[0];
	FVector Edge = FVector::ZeroVector;
	for (const FVector& Point : Vertices)
	{
		const FVector Delta = Point - A;
		if (Delta.SizeSquared() > Edge.SizeSquared()) Edge = Delta;
	}
	const double Span = Edge.Size();
	if (!FMath::IsFinite(Span) || Span < 1.e-6) return false;
	const FVector Axis = Edge / Span;
	FVector Normal = FVector::ZeroVector;
	for (const FVector& Point : Vertices)
	{
		const FVector Cross = FVector::CrossProduct(Axis, Point - A);
		if (Cross.SizeSquared() > Normal.SizeSquared()) Normal = Cross;
	}
	const double Width = Normal.Size();
	const double Tolerance = FMath::Max(1.e-6, 1.e-8 * Span);
	if (!FMath::IsFinite(Width) || Width < Tolerance) return false;
	Normal /= Width;
	return Vertices.ContainsByPredicate([A, Normal, Tolerance](const FVector& Point)
	{
		return FMath::Abs(FVector::DotProduct(Normal, Point - A)) > Tolerance;
	});
}

bool StoreAnalytic(const Json& Member, const FTransform& Owner, FBlendityVolumeMember& Out)
{
	const auto& L = Member["local"];
	const FVector X = Owner.TransformVector(NativeAxes(L[8].num, L[9].num, L[10].num));
	const FVector Y = Owner.TransformVector(NativeAxes(L[0].num, L[1].num, L[2].num));
	const FVector Z = Owner.TransformVector(NativeAxes(L[4].num, L[5].num, L[6].num));
	const FVector Center = Owner.TransformPosition(100 * NativeAxes(L[12].num, L[13].num, L[14].num));
	const FVector I = X.GetSafeNormal(), J = Y.GetSafeNormal(), K = Z.GetSafeNormal();
	if (Center.ContainsNaN() || X.ContainsNaN() || Y.ContainsNaN() || Z.ContainsNaN() ||
		FMath::Abs(FVector::DotProduct(FVector::CrossProduct(I, J), K)) < 1.e-8)
		return false;
	if (Member["shape"].str == "box")
	{
		const auto& Half = Member["half"];
		return StoreBox(Center, X, Y, Z, 100 * NativeAxes(Half[0].num, Half[1].num, Half[2].num), Out);
	}

	Out.Local.SetTranslation(Center);
	for (const auto& Point : Member["vertices"].arr)
	{
		const FVector V = 100 * (Point[2].num * X + Point[0].num * Y + Point[1].num * Z);
		if (V.ContainsNaN()) return false;
		Out.Vertices.Add(V);
	}
	return FullDimensional(Out.Vertices);
}

bool StoreTrigger(const Json& Part, const FTransform& Owner, FBlendityVolumeMember& Out)
{
	const FVector Scale = Owner.GetScale3D().GetAbs();
	// Match the existing AC2 receiver, including its supported scale domain.
	if (Scale.ContainsNaN() || Scale.GetMin() < 1.e-6 || Scale.GetMax() - Scale.GetMin() > 1.e-6)
		return false;
	const FVector Center = Owner.TransformPosition(GltfPosition(Part["center"]));
	if (Center.ContainsNaN()) return false;
	const auto Q = blendity_link::rotation_to_unreal(Part["rotation"]);
	const FQuat R = FQuat(Q.x, Q.y, Q.z, Q.w).GetNormalized();
	const FVector X = Owner.TransformVector(R.GetAxisX());
	const FVector Y = Owner.TransformVector(R.GetAxisY());
	const FVector Z = Owner.TransformVector(R.GetAxisZ());
	const auto& Shape = Part["shape"].str;
	if (Shape == "box")
	{
		const auto S = blendity_link::scale_to_unreal(Part["size"]);
		return StoreBox(Center, X, Y, Z, 50 * FVector(S.x, S.y, S.z), Out);
	}
	Out.Local.SetTranslation(Center);
	if (Shape == "hull")
	{
		for (const auto& Point : Part["vertices"].arr)
		{
			const FVector V = Owner.TransformVector(R.RotateVector(GltfPosition(Point)));
			if (V.ContainsNaN()) return false;
			Out.Vertices.Add(V);
		}
		return true;
	}
	Out.Radius = Part["radius"].num * 100 * Scale.X;
	if (Shape == "capsule")
	{
		Out.HalfHeight = Part["height"].num * 50 * Scale.X;
		Out.Local.SetRotation(FRotationMatrix::MakeFromZ(Z).ToQuat());
		return FMath::IsFinite(Out.HalfHeight) && Out.HalfHeight > Out.Radius && Out.Radius > 0;
	}
	return Shape == "sphere" && FMath::IsFinite(Out.Radius) && Out.Radius > 0;
}

void DrawMember(ULineBatchComponent& Lines, const FBlendityVolumeMember& Shape, FLinearColor Color)
{
	const FVector Center = Shape.Local.GetTranslation();
	const FQuat Rotation = Shape.Local.GetRotation();
	if (Shape.Vertices.Num())
	{
		for (const FVector& Point : Shape.Vertices)
			Lines.DrawPoint(Shape.Local.TransformPosition(Point), Color, 5, SDPG_World, -1);
	}
	else if (Shape.HalfHeight > 0)
		Lines.DrawCapsule(Center, Shape.HalfHeight, Shape.Radius, Rotation, Color, -1, SDPG_World, 0);
	else if (Shape.Radius > 0)
		Lines.DrawSphere(Center, Shape.Radius, 8, Color, -1, SDPG_World, 0);
	else
		Lines.DrawBox(Center, Shape.Half, Rotation, Color, -1, SDPG_World, 0);
}

void SetBakedGroup(ABlendityVolumeGroup& Actor, const Json& Group, TArray<FBlendityVolumeMember>&& Members)
{
	Actor.GroupId = Text(Group["group"]);
	Actor.bEnabled = Group["enabled"].b;
	Actor.bActors = Group["actors"].b;
	Actor.bCameras = Group["cameras"].b;
	Actor.bListeners = Group["listeners"].b;
	Actor.Mask = static_cast<int32>(static_cast<uint32>(Group["mask"].num));
	Actor.Priority = static_cast<int32>(Group["priority"].num);
	Actor.Weight = Group["weight"].num;
	Actor.Distance = Group["distance"].num;
	Actor.Transition = Group["transition"].num;
	Actor.Members = MoveTemp(Members);
	Actor.Effects.Reset();
	for (const auto& Effect : Group["effects"].arr)
	{
		auto& E = Actor.Effects.AddDefaulted_GetRef();
		E.ProfileId = Text(Effect["id"]);
		E.Purpose = Text(Effect["purpose"]);
		E.Key = Text(Effect["key"]);
		E.Version = static_cast<int64>(Effect["version"].num);
		const std::string Fields = vg1::encode(Effect["fields"]);
		E.FieldsJson = FString(UTF8_TO_TCHAR(Fields.c_str()));
	}
	Actor.SetActorLabel(Text(Group["name"]));
}
}

FBlendityLinkApplier::~FBlendityLinkApplier()
{
	ClearVolumePreviews();
}

bool FBlendityLinkApplier::ResolveVolumeMembers(const Json& Group, TArray<FBlendityVolumeMember>& Members) const
{
	constexpr int32 MaxExpandedMembers = 65535;
	for (const auto& Member : Group["members"].arr)
	{
		const uint64 WireOwner = std::strtoull(Member["owner"].str.c_str(), nullptr, 10);
		// Existing object messages carry JSON numeric IDs. No lossy conversion to that identity space.
		if (WireOwner == 0 || WireOwner > 9007199254740991ULL) return false;
		const int64 Id = static_cast<int64>(WireOwner);
		const AActor* Owner = Alive(Id);
		if (!Owner) return false;
		FBlendityVolumeMember Base;
		Base.MemberId = Text(Member["id"]);
		Base.OwnerId = Text(Member["owner"]);
		Base.PartId = Text(Member["part"]);
		Base.SourceId = Text(Member["source"]);
		Base.bEnabled = Member["enabled"].b;
		if (Member["shape"].str == "box" || Member["shape"].str == "convex")
		{
			if (Members.Num() == MaxExpandedMembers || !StoreAnalytic(Member, Owner->GetActorTransform(), Base))
				return false;
			Members.Add(MoveTemp(Base));
			continue;
		}
		const Json* Collision = ColliderMsgs.Find(Id);
		std::vector<const Json*> ResolvedParts;
		if (bNeedsSync || !Collision || !vg1::parts(Member, *Collision, ResolvedParts, true) ||
			ResolvedParts.size() > static_cast<size_t>(MaxExpandedMembers - Members.Num()))
			return false;
		for (const Json* Part : ResolvedParts)
		{
			auto& Baked = Members.Add_GetRef(Base);
			Baked.PartId = Text((*Part)["part"]);
			if (!StoreTrigger(*Part, Owner->GetActorTransform(), Baked)) return false;
		}
	}
	return true;
}

bool FBlendityLinkApplier::IsForWorld(const UWorld* InWorld) const
{
	return World.Get() == InWorld;
}

void FBlendityLinkApplier::InvalidateVolumeOwner(int64 Id)
{
	// A newly created actor may reuse a legacy numeric ID. Only a new group
	// snapshot can authorize a replacement preview. Baked actors are explicit copies.
	bVolumesDirty |= Volumes.remove_owner(std::to_string(Id));
}

void FBlendityLinkApplier::ClearVolumePreviews()
{
	if (UWorld* W = World.Get())
		for (const auto& Entry : VolumePreviews)
			if (AActor* Actor = Entry.Value.Get()) W->DestroyActor(Actor, false, false);
	VolumePreviews.Reset();
	Volumes.reset();
	bVolumesDirty = false;
}

void FBlendityLinkApplier::RefreshVolumePreviews()
{
	bVolumesDirty = false;
	UWorld* W = World.Get();
	if (!W || W->WorldType != EWorldType::Editor) return;

	const auto Conflicts = Volumes.conflicts();
	TSet<FString> SeenPreviews;
	for (const auto& Entry : Volumes.groups)
	{
		const Json& Group = Entry.second;
		TArray<FBlendityVolumeMember> Members;
		if (Conflicts.count(Entry.first) || !ResolveVolumeMembers(Group, Members)) continue;
		const FString Id(UTF8_TO_TCHAR(Entry.first.c_str()));
		AActor* Preview = VolumePreviews.FindRef(Id).Get();
		if (!Preview)
		{
			FActorSpawnParameters Params;
			Params.ObjectFlags = RF_Transient | RF_DuplicateTransient;
			Params.bTemporaryEditorActor = true;
			Params.bCreateActorPackage = false;
			Preview = W->SpawnActor<AActor>(Params);
			if (!Preview) continue;
			Preview->bIsEditorOnlyActor = true;
			Preview->Tags.Add(FName(TEXT("BlendityLiveLink")));  // Excluded from Send to Blendity.
			Preview->Tags.Add(PreviewTag);
			auto* Lines = NewObject<ULineBatchComponent>(Preview, NAME_None, RF_Transient);
			Lines->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Lines->SetHiddenInGame(true);
			Lines->SetCanEverAffectNavigation(false);
			Preview->SetRootComponent(Lines);
			Lines->RegisterComponent();
			VolumePreviews.Add(Id, Preview);
		}
		auto* Lines = Cast<ULineBatchComponent>(Preview->GetRootComponent());
		if (!IsValid(Lines)) continue;
		SeenPreviews.Add(Id);
		Preview->SetActorLabel(FString(TEXT("Volume Preview: ")) + Text(Group["name"]), false);
		Lines->Flush();
		const auto& Color = Group["color"];
		for (const auto& Member : Members)
			DrawMember(*Lines, Member, Group["enabled"].b && Member.bEnabled ?
				FLinearColor(Color[0].num, Color[1].num, Color[2].num, 1) : FLinearColor::Gray);
	}
	for (auto It = VolumePreviews.CreateIterator(); It; ++It)
	{
		if (SeenPreviews.Contains(It.Key())) continue;
		if (AActor* Preview = It.Value().Get()) W->DestroyActor(Preview, false, false);
		It.RemoveCurrent();
	}
}

int32 FBlendityLinkApplier::BakeVolumes()
{
	UWorld* W = World.Get();
	ULevel* Level = W ? W->GetCurrentLevel() : nullptr;
	if (!W || W->WorldType != EWorldType::Editor || !IsValid(Level) || !Level->bIsVisible ||
		Level->bIsBeingRemoved || FLevelUtils::IsLevelLocked(Level) || W->IsPartitionedWorld() ||
		(GEditor && GEditor->PlayWorld) || Seen)
	{
		UE_LOG(LogTemp, Warning, TEXT("Blendity volume bake requires a loaded, unlocked non-partitioned level, outside Play, and a complete sync."));
		return 0;
	}

	TMap<FString, ABlendityVolumeGroup*> Existing;
	TSet<FString> Ambiguous;
	for (AActor* A : Level->Actors)
	{
		auto* Group = Cast<ABlendityVolumeGroup>(A);
		if (!IsValid(Group) || Group->HasAnyFlags(RF_Transient) || Group->GroupId.IsEmpty()) continue;
		if (Existing.Contains(Group->GroupId)) Ambiguous.Add(Group->GroupId);
		else Existing.Add(Group->GroupId, Group);
	}

	FScopedTransaction Tx(NSLOCTEXT("BlendityLiveLink", "BakeVolumeGroups", "Bake or Update Blendity Volumes"));
	const auto Conflicts = Volumes.conflicts();
	int32 Updated = 0;
	for (const auto& Entry : Volumes.groups)
	{
		const FString Id(UTF8_TO_TCHAR(Entry.first.c_str()));
		TArray<FBlendityVolumeMember> Members;
		if (Conflicts.count(Entry.first) || Ambiguous.Contains(Id) || !ResolveVolumeMembers(Entry.second, Members))
		{
			UE_LOG(LogTemp, Warning, TEXT("Blendity skipped unresolved or ambiguous volume group %s"), *Id);
			continue;
		}
		ABlendityVolumeGroup* Actor = Existing.FindRef(Id);
		if (!Actor)
		{
			FActorSpawnParameters Params;
			Params.OverrideLevel = Level;
			Params.ObjectFlags |= RF_Transactional;
			Level->Modify();
			Actor = W->SpawnActor<ABlendityVolumeGroup>(Params);
			if (!Actor) continue;
			Actor->SetFolderPath(BakeFolder);
		}
		Actor->Modify();
		SetBakedGroup(*Actor, Entry.second, MoveTemp(Members));
		Actor->MarkPackageDirty();
		++Updated;
	}
	for (const auto& Retired : Volumes.retired)
	{
		const FString Id(UTF8_TO_TCHAR(Retired.c_str()));
		ABlendityVolumeGroup* Actor = Existing.FindRef(Id);
		if (!Actor || Ambiguous.Contains(Id) ||
			(!Actor->bEnabled && !Actor->Members.Num() && !Actor->Effects.Num()))
			continue;
		Actor->Modify();
		Actor->bEnabled = false;
		Actor->Members.Reset();
		Actor->Effects.Reset();
		Actor->MarkPackageDirty();
		++Updated;
	}
	if (Updated == 0) Tx.Cancel();
	return Updated;
}
