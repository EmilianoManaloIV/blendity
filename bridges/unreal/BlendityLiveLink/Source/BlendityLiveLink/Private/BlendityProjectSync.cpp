// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityProjectSync.h"
#include "BlendityLinkSnapshot.h"
#include "LinkCatalogWire.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Modules/ModuleManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool BlendityTranslateMaterial(const blendity_link::Json&, const TMap<int32,TStrongObjectPtr<UTexture2D>>&,
	TStrongObjectPtr<UMaterialInstanceDynamic>&, bool*);
bool BlendityUneditedMaterial(UMaterialInstanceDynamic*);

namespace ProjectWire = blendity_link::project126;

bool FBlendityProjectSync::Open(const FString& Local)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Local) || Lines.IsEmpty() || Lines.Num() > 2) return false;
	State.pair = TCHAR_TO_UTF8(*Lines[0]);
	if (!ProjectWire::valid_pair(State.pair)) return false;
	bAutomatic = Lines.Num() == 2 && Lines[1] == TEXT("automatic");
	Path = FPaths::ProjectSavedDir() / TEXT("Blendity126") / Lines[0] / TEXT("live.txt");
	auto& Files = IFileManager::Get();
	if (!Files.MakeDirectory(*FPaths::GetPath(Path), true)) return false;
	if (!Files.FileExists(*Path))
	{
		bDirty = true;
		return Save();
	}
	FString Bytes;
	return FFileHelper::LoadFileToString(Bytes,*Path) && State.load(TCHAR_TO_UTF8(*Bytes));
}

bool FBlendityProjectSync::Save()
{
	if (bFailed || !bDirty) return !bFailed;
	const auto Bytes = State.save();
	const FString Temp = Path + TEXT(".pending");
	if (!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Bytes.c_str()), *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
		!IFileManager::Get().Move(*Path, *Temp, true, false))
	{
		bFailed = true;
		UE_LOG(LogTemp, Error, TEXT("Blendity pairing paused. Check project Saved/Blendity126 and reconnect."));
		Reset();
		return false;
	}
	bDirty = false;
	return true;
}

void FBlendityProjectSync::Drop(int64 Id, const std::string& Route)
{
	const auto* Overlay = Overlays.Find(Id);
	if (!Overlay || (!Route.empty() && Route != Overlay->Route)) return;
	if (auto* Preview = Overlay->Preview.Get()) Preview->DestroyComponent();
	if (auto* Body = Overlay->Exact.Get()) Body->SetVisibility(true);
	Overlays.Remove(Id);
}

void FBlendityProjectSync::Reset()
{
	TArray<int64> Ids;
	Overlays.GetKeys(Ids);
	for (auto Id : Ids) Drop(Id);
	Waiting.clear();
	WaitingBytes = 0;
	State.pending.clear();
	State.mode.clear();
	bAwaitMesh = bCollect = bReady = false; RequestedOwner = 0;
	ConfirmOwner = 0;
	Checkpoint.clear();
	PendingRequest.clear();
	Cancellation.clear();
}

void FBlendityProjectSync::Forget(int64 Id)
{
	auto It = Waiting.lower_bound({Id,{}});
	while (It != Waiting.end() && It->first.first == Id)
	{
		WaitingBytes -= It->second.bin.size();
		It = Waiting.erase(It);
	}
}

void FBlendityProjectSync::MeshReady(FBlendityLinkApplier& Link, int64 Id)
{
	bAwaitMesh = false;
	// A texture can beat the first GLB. Repeat every session, revision and native binding check.
	auto It = Waiting.lower_bound({Id,{}});
	while (It != Waiting.end() && It->first.first == Id)
	{
		auto Packet = std::move(It->second);
		WaitingBytes -= Packet.bin.size();
		It = Waiting.erase(It);
		Consume(Link,Packet);
	}
}

void FBlendityProjectSync::Missing(FBlendityLinkApplier& Link, int64 Id)
{
	auto& Record = State.records[Id];
	if (Record.deleted || Record.missing || Record.unlinked || !Link.Objects.Contains(Id) || Link.Alive(Id)) return;
	Drop(Id);
	Forget(Id);
	Record.missing = true;
	bDirty = true;
	UE_LOG(LogTemp, Warning, TEXT("Linked preview %lld removed locally. Use Restore or Unlink in Live Link. Source unchanged."), Id);
}

bool FBlendityProjectSync::Poll(FBlendityLinkApplier& Link)
{
	Revalidate(Link);
	if (bFailed || State.mode.empty() || !Link.bSynchronized || Link.Seen) return false;
	if (bRestart) return Save();
	if (bCollect && !bAwaitMesh && Link.Outbound.empty() && Save()) Inventory(Link);
	// Bound native liveness checks even while the sender is idle.
	auto It = State.records.upper_bound(Cursor);
	for (int32 Count = 0; Count < 64 && It != State.records.end(); ++Count, ++It)
	{
		Cursor = It->first;
		Missing(Link, Cursor);
		auto& R = It->second;
		if (R.source && R.missing && !R.deleted && !Link.bNeedsSync && Link.IsCurrent() && !R.unlinked && bAutomatic && State.mode == "automatic")
		{
			R.missing = false;
			Link.Objects.Remove(Cursor);
			bDirty = bRestart = true;
		}
	}
	if (It == State.records.end()) Cursor = 0;
	return Save() && bRestart;
}

bool FBlendityProjectSync::Resolve(FBlendityLinkApplier& Link, bool bRestore, FString& Result)
{
	if (State.mode.empty() || bFailed || RequestedOwner || !Link.IsCurrent() || !Link.bSynchronized || Link.Seen) return false;
	ConfirmOwner = 0;
	int32 Count = 0;
	for (auto& Item : State.records)
	{
		auto& R = Item.second;
		if (!R.missing || R.unlinked || !R.source || R.deleted || Link.Alive(Item.first)) continue;
		R.missing = false;
		R.unlinked = !bRestore;
		Link.Objects.Remove(Item.first);
		++Count;
	}
	if (Count)
	{
		bDirty = true;
		if (!Save()) return false;
		bRestart = bRestore;
	}
	Result = FString::Printf(TEXT("%d missing previews %s. Source unchanged."), Count,
		bRestore ? TEXT("requested from Blendity") : TEXT("unlinked"));
	return true;
}

bool FBlendityProjectSync::Consume(FBlendityLinkApplier& Link, const FMessage& M)
{
	const auto& J = M.json;
	const auto& T = M.type;
	if (bFailed || !ProjectWire::unique(J) || J["t"].str != T) return true;
	if (T == "ll125") return false;
	if (T == "sync126")
	{
		if (!State.bind(J, Link.GetSession()))
		{
			Reset();
			bFailed = true;
			UE_LOG(LogTemp, Warning, TEXT("Blendity pairing mismatch. Check the saved workspace and reconnect."));
		}
		return true;
	}
	if (State.mode.empty() || !Link.IsCurrent()) return true;
	if (T == "sync" || T == "inventory126") Revalidate(Link,true);
	else if (T == "delete") Revalidate(Link);
	if (T == "inventory126")
	{
		bAwaitMesh = bCollect = bReady = false;
		ConfirmOwner = 0;
		if (Link.bSynchronized && !Link.Seen && !Link.bNeedsSync && State.reconcile(J, Link.GetSession()))
		{
			bDirty = true;
			const auto& Retention = J["retention_days"];
			const auto& Version = J["catalog126"];
			if (Save() && Version.integer_token && Version.num == 1 &&
				(!J.has("retention_days") || (Retention.integer_token && Retention.num >= 0 && Retention.num <= 36500)))
			{
				Days = J.has("retention_days") ? int32(Retention.num) : 7;
				bCollect = true;
			}
		}
		return true;
	}
	if (J.has("revision126"))
	{
		FChange Change;
		if (!State.read(J, Link.GetSession(), Change)) return true;
		if (Change.component == "root")
		{
			bAwaitMesh = bCollect = bReady = false;
			ConfirmOwner = 0;
			const auto Known = State.records.find(Change.id);
			if (Known != State.records.end() && Known->second.unlinked) return true;
			auto* Actor = Link.Alive(Change.id);
			auto* Part = Link.GetLightPart(Change.id);
			if (Change.op == "delete" && !ProjectWire::current_delete(State,Change.id,Change.revision,Actor || Part)) return true;
			if ((Actor && (!Actor->HasAnyFlags(RF_Transient) || Actor->ActorHasTag(TEXT("BlendityLocalOverride")))) ||
				(Part && !Part->HasAnyFlags(RF_Transient))) return true;
			if (Change.id == RequestedOwner && Change.op == "delete")
			{
				RequestedOwner = 0;
				State.records[Change.id].missing = false;
			}
			State.commit(Change);
			bDirty = true;
			if (!Save()) return true;
			Drop(Change.id);
			Forget(Change.id);
			if (Change.op == "delete")
			{
				BlendityReturnEdits::Invalidate(Link, M);
				Link.Remove(Change.id);
			}
			return true;
		}
		if (T == "texture" && Change.op == "final" && !Link.Meshes.Contains(Change.id) && Link.Alive(Change.id))
		{
			ProjectWire::defer(Waiting, WaitingBytes, Change, M);
			return true;
		}
		if (Change.op == "cancel") Drop(Change.id, Change.component);
		else if (!Deliver(Link,M,Change))
		{
			if (Change.op == "final") Drop(Change.id, Change.component);
			return true;
		}
		State.commit(Change);
		if (T == "mesh" && Change.op == "final") MeshReady(Link,Change.id);
		bDirty = true;
		return true;
	}
	if (T == "delete" || T == "restore126" || T == "revision126") return true;
	if (T == "sync")
	{
		bAwaitMesh = bCollect = bReady = false; ConfirmOwner = 0;
		Waiting.clear();
		WaitingBytes = 0;
	}
	if (T == "sync" || T == "material" || T == "ll125_materials" || T == "texture" || T == "ll125_chunk")
	{
		TArray<int64> Ids;
		Overlays.GetKeys(Ids);
		for (auto Id : Ids) Drop(Id);
	}
	if (J.has("id"))
	{
		if (!ProjectWire::owner(J["id"])) return true;
		const auto Id = J["id"].id();
		if (T == "object")
		{
			Forget(Id);
			Missing(Link,Id);
		}
		auto It = State.records.find(Id);
		if (It != State.records.end() && (It->second.deleted || It->second.missing || It->second.unlinked)) return true;
		if (T == "mesh" || T == "object" || T == "deform" || T == "lod" || T == "lodmesh") Drop(Id);
	}
	return false;
}

bool FBlendityProjectSync::Display(FBlendityLinkApplier& Link, const FChange& Change, UStaticMeshComponent& Body,
	UStaticMesh* Mesh, const blendity_link::GlbMesh& Geometry, int32 Key, UMaterialInstanceDynamic* Material)
{
	const auto* Keys = Link.Slots.Find(Change.id);
	if (!Mesh || !Mesh->GetRenderData() || !Keys || Geometry.sections.empty()) return false;
	Drop(Change.id);
	if (!Body.IsVisible()) return false;
	// Never swap the exact component, descriptions, collision, LOD or material cache for a proxy.
	auto* Preview = NewObject<UStaticMeshComponent>(Body.GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient);
	Preview->SetMobility(EComponentMobility::Movable);
	Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Preview->SetCanEverAffectNavigation(false);
	Preview->SetHiddenInGame(true);
	Preview->SetupAttachment(&Body);
	Preview->SetStaticMesh(Mesh);
	for (int32 Section = 0; Section < int32(Geometry.slots.size()); ++Section)
	{
		int32 Slot = Geometry.slots[Section];
		if (!Keys->IsValidIndex(Slot)) continue;
		const int32 Bound = (*Keys)[Slot];
		const auto* Exact = Link.Materials.Find(Bound);
		if (Material && Key == Bound) Preview->SetMaterial(Section, Material);
		else if (Material) Preview->SetMaterial(Section,Body.GetMaterial(Section));
		else if (Exact && Exact->IsValid()) Preview->SetMaterial(Section, Exact->Get());
	}
	Preview->RegisterComponent();
	if (!Preview->IsRegistered())
	{
		Preview->DestroyComponent();
		return false;
	}
	Body.SetVisibility(false);
	Overlays.Add(Change.id, FOverlay{Preview, &Body, Change.component});
	return true;
}

bool FBlendityProjectSync::Deliver(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change)
{
	auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Change.id));
	if (!Actor || !Actor->HasAnyFlags(RF_Transient) || Actor->GetWorld() != Link.GetWorld() ||
		M.bin.empty() || M.bin.size() > (64u<<20) || Link.bPlaying) return false;
	auto& Body = *Actor->GetStaticMeshComponent();
	if (M.type == "texture") return Texture(Link,M,Change,Body);
	blendity_link::GlbMesh G;
	const auto* Slots = Link.Slots.Find(Change.id);
	if (!Slots || !blendity_link::read_glb(M.bin.data(), M.bin.size(), G) ||
		G.sections.empty() || G.slots.size() != G.sections.size()) return false;
	for (int32 Slot : G.slots)
		if (!Slots->IsValidIndex(Slot)) return false;
	auto Desc = MakeShared<FMeshDescription>();
	Link.FillDescription(G,*Desc);
	if (Change.op == "preview")
		return Display(Link,Change,Body,Link.BuildMesh(*Desc,G,TEXT("BlendityProxy"),false),G);
	if (!Link.Rebuild(Change.id,Desc,&G)) return false;
	Drop(Change.id);
	Link.Deforming.Remove(Change.id);
	Link.Topology.Add(Change.id,FString::Printf(TEXT("%.17g/%.17g"),M.json["topology"].number(0),M.json["verts"].number(0)));
	BlendityReturnEdits::Invalidate(Link,M);
	Link.bVolumesDirty = true;
	return true;
}

bool FBlendityProjectSync::OwnsSlot(FBlendityLinkApplier& Link, UStaticMeshComponent& Body, int64 Id, int32 Bound) const
{
	const auto* Geometry = Link.Meshes.Find(Id);
	const auto* Slots = Link.Slots.Find(Id);
	const auto* Applied = Link.AppliedMaterials.Find(Id);
	const auto* Existing = Link.Materials.Find(Bound);
	if (!Geometry || !Slots || !Applied || !Existing || !Existing->IsValid() ||
		!BlendityUneditedMaterial(Existing->Get()) || !Body.GetStaticMesh()) return false;
	bool bFound = false;
	for (int32 Section = 0; Section < int32(Geometry->slots.size()); ++Section)
	{
		const int32 Slot = Geometry->slots[Section];
		if (!Slots->IsValidIndex(Slot) || (*Slots)[Slot] != Bound) continue;
		if (Applied->FindRef(Section).Get() != Existing->Get() || Body.GetMaterial(Section) != Existing->Get() ||
			!Body.OverrideMaterials.IsValidIndex(Section) || Body.OverrideMaterials[Section] != Existing->Get()) return false;
		bFound = true;
	}
	return bFound;
}

bool FBlendityProjectSync::Texture(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change,
	UStaticMeshComponent& Body)
{
	const int32 Key = int32(M.json["key"].num);
	const auto* Slots = Link.Slots.Find(Change.id);
	if (!Slots) return false;
	int32 Bound = 0;
	for (const auto& Entry : Link.MaterialMsgs)
	{
		for (const auto& Map : Entry.Value["maps"].obj)
		{
			if (Map.second["texture"].num != Key) continue;
			if (Bound || !Slots->Contains(Entry.Key) || !ProjectWire::map_matches(Entry.Value,Change,Key)) return false;
			Bound = Entry.Key;
		}
	}
	if (!Bound || !ProjectWire::png(M,Change)) return false;
	for (const auto& Pair : Link.Slots)
		if (Pair.Key != Change.id && Pair.Value.Contains(Bound)) return false;
	if (!OwnsSlot(Link,Body,Change.id,Bound)) return false;

	auto& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	auto Image = Module.CreateImageWrapper(EImageFormat::PNG);
	TArray64<uint8> Raw;
	if (!Image.IsValid() || !Image->SetCompressed(M.bin.data(),M.bin.size()) ||
		Image->GetWidth() != M.json["width"].num || Image->GetHeight() != M.json["height"].num ||
		!Image->GetRaw(ERGBFormat::BGRA,8,Raw) || Raw.Num() != int64(Image->GetWidth())*Image->GetHeight()*4) return false;
	TStrongObjectPtr<UTexture2D> Candidate(UTexture2D::CreateTransient(Image->GetWidth(),Image->GetHeight(),PF_B8G8R8A8));
	if (!Candidate.IsValid()) return false;
	Candidate->SRGB = !M.json["non_color"].b;
	auto& Pixels = Candidate->GetPlatformData()->Mips[0].BulkData;
	if (Pixels.GetBulkDataSize() != Raw.Num()) return false;
	void* Dest = Pixels.Lock(LOCK_READ_WRITE);
	if (Dest) FMemory::Memcpy(Dest,Raw.GetData(),Raw.Num());
	Pixels.Unlock();
	if (!Dest) return false;
	Candidate->UpdateResource();

	// Translate against the candidate without mutating any previously displayed instance.
	const auto& Message = Link.MaterialMsgs[Bound];
	TMap<int32,TStrongObjectPtr<UTexture2D>> Images;
	for (const auto& Map : Message["maps"].obj)
	{
		const auto& Ref = Map.second["texture"];
		if (!ProjectWire::owner(Ref) || Ref.num > MAX_int32) return false;
		const int32 Other = int32(Ref.num);
		if (auto* Known = Link.Textures.Find(Other)) Images.Add(Other,*Known);
	}
	Images.Add(Key,Candidate);
	TStrongObjectPtr<UMaterialInstanceDynamic> Next;
	bool Applied = false;
	BlendityTranslateMaterial(Message, Images, Next, &Applied);
	if (!Applied || !Next.IsValid() || !OwnsSlot(Link,Body,Change.id,Bound)) return false;
	if (Change.op == "preview")
	{
		auto* Geometry = Link.Meshes.Find(Change.id);
		return Geometry && Display(Link,Change,Body,Body.GetStaticMesh().Get(),*Geometry,Bound,Next.Get());
	}
	Drop(Change.id);
	Link.Textures.Add(Key,MoveTemp(Candidate));
	Link.Materials.Add(Bound,MoveTemp(Next));
	Link.AssignMaterials(Change.id);
	BlendityReturnEdits::Invalidate(Link,M);
	return true;
}
