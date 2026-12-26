// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkClient.h"
#include "BlendityLinkBulk.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LinkSceneMaterials.h"
#include "LinkStaticAssets.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StaticMeshResources.h"

bool BlendityUneditedMaterial(UMaterialInstanceDynamic* Material);

bool FBlendityLinkClient::BakeScene(FString& Error)
{
	Error.Reset();
	if (bResume || !IsConnected() || !Applier)
	{
		Error = TEXT("Connect to Blendity first.");
		return false;
	}
	auto* Link = Applier.Get();
	if (!Link->CanWrite(Error)) return false;
	if (Link->Objects.IsEmpty() || Link->Deforming.Num() || Link->DirtyMesh.Num() || Link->DirtyCollision.Num() ||
		(Link->Bulk && !Link->Bulk->Jobs.empty()) || Link->GetWorld()->IsPartitionedWorld())
	{
		Error = TEXT("Wait for a settled scene in a non-partitioned level.");
		return false;
	}

	struct FBody
	{
		UStaticMeshComponent* Component;
		UStaticMesh* Original;
		TArray<UMaterialInstanceDynamic*> Slots;
		UStaticMesh* Saved = nullptr;
	};
	TArray<FBody> Bodies;
	TSet<AActor*> Actors;
	TMap<UMaterialInstanceDynamic*, UMaterialInterface*> Instances;
	// A copied tag is never authority. Accept only the current applier's own live references.
	auto Owned = [Link](AActor* Actor)
	{
		return IsValid(Actor) && Actor->GetLevel() == Link->Destination.Get() &&
			Actor->HasAnyFlags(RF_Transient) && !Actor->ActorHasTag(TEXT("BlendityLocalOverride")) &&
			IsValid(Actor->GetRootComponent());
	};
	Error = TEXT("Incomplete or locally changed scene. Check owners, attachments and material overrides.");
	TSet<FName> OwnerTags;
	for (const auto& Pair : Link->Objects)
	{
		const int64 Id = Pair.Key;
		AActor* Actor = Pair.Value.Get();
		const FName Tag(*FString::Printf(TEXT("BlendityId:%lld"), Id));
		const auto* Parent = Link->Parents.Find(Id);
		if (Id <= 0 || !Owned(Actor) || !Actor->ActorHasTag(TEXT("BlendityLiveLink")) ||
			!Actor->ActorHasTag(Tag) || !Parent || (*Parent && !Link->Alive(*Parent)) ||
			Actor->GetAttachParentActor() != Link->Alive(*Parent)) return false;
		Actors.Add(Actor);
		OwnerTags.Add(Tag);
		auto* MeshActor = Cast<AStaticMeshActor>(Actor);
		if (!MeshActor) continue;
		auto* Component = MeshActor->GetStaticMeshComponent();
		auto* Mesh = Component->GetStaticMesh().Get();
		const auto* Applied = Link->AppliedMaterials.Find(Id);
		if (!IsValid(Mesh) || !Mesh->HasAnyFlags(RF_Transient) || Mesh->GetOuter() != GetTransientPackage() ||
			Link->AppliedBodies.FindRef(Id).Get() != Mesh ||
			!Mesh->GetRenderData() || !Mesh->GetNumLODs() || !Applied) return false;
		// A deletion can leave null trailing entries in Unreal's override array.
		for (int32 I = Mesh->GetStaticMaterials().Num(); I < Component->OverrideMaterials.Num(); ++I)
			if (Component->OverrideMaterials[I]) return false;
		const auto* Geometry = Link->Meshes.Find(Id);
		const auto* Keys = Link->Slots.Find(Id);
		const auto* Instance = Link->Bulk ? Link->Bulk->Instances.Find(Id) : nullptr;
		if (!Geometry || int32(Geometry->slots.size()) != Mesh->GetStaticMaterials().Num()) return false;
		FBody Body{Component, Mesh, {}};
		for (int32 I = 0; I < Mesh->GetStaticMaterials().Num(); ++I)
		{
			auto* Mid = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(I));
			if (!Mid || Applied->FindRef(I).Get() != Mid || !BlendityUneditedMaterial(Mid)) return false;
			// A previous binding may still be displayed while its replacement is in flight.
			const int32 Slot = Geometry->slots[I];
			if (Instance && Instance->Mesh.IsValid())
			{
				if (!Link->Bulk->Current(*Link, Id) || !Instance->Keys.IsValidIndex(Slot)) return false;
				const auto* Expected = Link->Bulk->Materials.Find(Instance->Keys[Slot]);
				if (!Expected || Expected->Get() != Mid) return false;
			}
			else
			{
				if (!Keys || !Keys->IsValidIndex(Slot)) return false;
				const auto* Expected = Link->Materials.Find((*Keys)[Slot]);
				if (!Expected || Expected->Get() != Mid) return false;
			}
			Body.Slots.Add(Mid);
			Instances.FindOrAdd(Mid);
		}
		Bodies.Add(MoveTemp(Body));
	}
	for (const auto& Pair : Link->Parts)
	{
		AActor* Part = Pair.Value.Get();
		if (!Owned(Part) || !Link->Alive(Pair.Key) || Part->GetAttachParentActor() != Link->Alive(Pair.Key))
			return false;
		Actors.Add(Part);
	}
	for (TActorIterator<AActor> It(Link->GetWorld()); It; ++It)
	{
		if (Actors.Contains(*It)) continue;
		if (Actors.Contains(It->GetAttachParentActor()) && !It->HasAnyFlags(RF_Transient)) return false;
		for (FName Tag : It->Tags)
			if (OwnerTags.Contains(Tag)) return false;
	}

	Error.Reset();
	const FString Batch = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Folder = TEXT("/Game/Blendity/Scene_") + Batch;
	if (!BlenditySurface::SaveInstances(Folder, Instances, Error)) return false;
	int32 Number = 0;
	for (auto& Body : Bodies)
	{
		BlendityStaticAssets::FRequest Request;
		Request.Folder = Folder;
		Request.AssetKey = FString::Printf(TEXT("v1/%s/asset/%d"), *Batch, ++Number);
		Request.ContentId = Batch;
		Request.Revision = TEXT("1");
		Request.bGenerateMissing = true;
		Request.Collision = Body.Original->GetBodySetup();
		for (const auto& Slot : Body.Original->GetStaticMaterials())
			Request.MaterialSlots.Add(Slot.ImportedMaterialSlotName);
		for (auto* Mid : Body.Slots) Request.Materials.Add(Instances.FindRef(Mid));
		for (int32 I = 0; I < Body.Original->GetNumLODs(); ++I)
		{
			Request.Lods.Add(Body.Original->GetMeshDescription(I));
			Request.ScreenSizes.Add(Body.Original->GetRenderData()->ScreenSize[I].Default);
		}
		Body.Saved = BlendityStaticAssets::Save(Request, Error);
		if (!Body.Saved) return false;
	}

	// Package saves run editor callbacks. Check again before committing any actor changes.
	Error = TEXT("The preview changed while saving assets. Reconnect before baking.");
	if (Applier.Get() != Link || !IsConnected() || !Link->CanWrite(Error)) return false;
	for (auto* Actor : Actors)
		if (!Owned(Actor)) return false;
	for (const auto& Body : Bodies)
	{
		if (!IsValid(Body.Component) || Body.Component->GetStaticMesh() != Body.Original) return false;
		for (int32 I = 0; I < Body.Slots.Num(); ++I)
			if (Body.Component->GetMaterial(I) != Body.Slots[I] || !BlendityUneditedMaterial(Body.Slots[I])) return false;
	}
	int32 Assigned = 0;
	for (const auto& Body : Bodies)
	{
		if (!Body.Component->SetStaticMesh(Body.Saved))
		{
			for (int32 I = 0; I < Assigned; ++I) Bodies[I].Component->SetStaticMesh(Bodies[I].Original);
			Error = TEXT("Could not bind a saved scene mesh.");
			return false;
		}
		++Assigned;
	}
	for (const auto& Body : Bodies) Body.Component->EmptyOverrideMaterials();
	for (auto* Actor : Actors)
	{
		Actor->ClearFlags(RF_Transient);
		Actor->SetFlags(RF_Transactional);
		auto* Root = Actor->GetRootComponent();
		Root->SetFlags(RF_Transactional);
		if (Actor->GetClass() == AActor::StaticClass()) Actor->AddInstanceComponent(Root);
	}
	Link->Destination->MarkPackageDirty();
	// Release ownership before another session can inherit these actors or delete them.
	Hold();
	Link->ClearPreviews();
	Applier.Reset();
	Error.Reset();
	return true;
}
