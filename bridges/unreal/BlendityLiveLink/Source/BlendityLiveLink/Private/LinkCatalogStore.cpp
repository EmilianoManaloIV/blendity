// SPDX-License-Identifier: GPL-2.0-or-later
#include "LinkCatalogStore.h"
#include "BlendityProjectSync.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/MemoryWriter.h"

namespace {
namespace Wire1319 = blendity_link::project126;

std::filesystem::path CatalogFile1319(const FString& Path)
{
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::GetPath(Path) / TEXT("catalog126.bin"));
#if PLATFORM_WINDOWS
	return std::filesystem::path(*File);
#else
	return std::filesystem::path(TCHAR_TO_UTF8(*File));
#endif
}

bool Local1319(const std::string& Pair, bool Expire)
{
	TArray<FString> Lines;
	const auto Root = FPaths::ProjectSavedDir();
	if (!FFileHelper::LoadFileToStringArray(Lines, *(Root / TEXT("BlendityPair126.txt"))) ||
		Lines.IsEmpty() || Lines.Num() > 2 || Pair != TCHAR_TO_UTF8(*Lines[0])) return false;
	if (!Expire) return true;
	return FFileHelper::LoadFileToStringArray(Lines, *(Root / TEXT("BlendityExpire126.txt"))) &&
		Lines.Num() == 1 && Pair == TCHAR_TO_UTF8(*Lines[0]);
}

std::string Seal1319(const std::string& Data)
{
	const auto Hash = FSHA1::HashBuffer(Data.data(), Data.size()).ToString();
	return std::string(TCHAR_TO_UTF8(*Hash)) + Data;
}

bool Decode1319(const std::string& Data, const std::string& Pair, Wire1319::Catalog& Catalog)
{
	return Data.size() > 40 && Seal1319(Data.substr(40)) == Data && Catalog.load(Data.substr(40),Pair);
}
}

void FBlendityProjectSync::Inventory(FBlendityLinkApplier& Link)
{
	FString Reason;
	if (!Link.CanWrite(Reason) || !State.pending.empty() || !Waiting.empty() ||
		Link.DirtyMesh.Num() || Link.Deforming.Num() || !Link.Outbound.empty()) return;
	// Mesh packets may follow inventory126. Wait for MeshReady before capturing.
	for (const auto& Item : Link.Objects)
		if (Cast<AStaticMeshActor>(Item.Value.Get()) && !Link.Descriptions.Contains(Item.Key))
		{
			bAwaitMesh = true;
			return;
		}
	bCollect = false;
	const auto File = CatalogFile1319(Path);
	std::string Before;
	if (!Local1319(State.pair,false) || !Wire1319::read_catalog(File,Before)) return;
	Wire1319::Catalog Next;
	if (Before.empty())
	{
		Next.pair = State.pair;
		Next.destination = TCHAR_TO_UTF8(*FGuid::NewGuid().ToString(EGuidFormats::Digits));
	}
	else if (!Decode1319(Before,State.pair,Next)) return;

	// Never enumerate by folder or tag alone. Only the applier can attest provenance.
	Next.users.clear();
	TSet<AActor*> Unique;
	size_t Total = 0;
	for (const auto& Entry : Next.meshes) Total += Entry.second.bytes.size();
	for (const auto& Item : State.records)
	{
		const int64 Id = Item.first;
		const auto& R = Item.second;
		auto* Actor = Link.Alive(Id);
		if (!R.source)
		{
			if (Actor || Link.GetLightPart(Id)) return;
			continue;
		}
		if (R.deleted) return;
		if (R.unlinked || R.missing)
		{
			if (Actor) return;
			continue;
		}
		if (!Actor || !Actor->HasAnyFlags(RF_Transient) || Actor->GetLevel() != Link.Destination.Get() ||
			!Actor->ActorHasTag(TEXT("BlendityLiveLink")) || Actor->ActorHasTag(TEXT("BlendityLocalOverride")) ||
			!Actor->ActorHasTag(FName(*FString::Printf(TEXT("BlendityId:%lld"),Id))) || Unique.Contains(Actor)) return;
		Unique.Add(Actor);
		auto& Assets = Next.users[Id];
		auto* MeshActor = Cast<AStaticMeshActor>(Actor);
		if (!MeshActor) continue;
		auto* Component = MeshActor->GetStaticMeshComponent();
		auto* Mesh = Component->GetStaticMesh().Get();
		const auto* Description = Link.Descriptions.Find(Id);
		if (!Mesh && !Description) return;
		if (!IsValid(Mesh) || !Mesh->HasAnyFlags(RF_Transient) || Mesh->GetOuter() != GetTransientPackage() ||
			!Description || !Description->IsValid()) return;
		Assets.insert("Meshes/" + std::to_string(Id));
		if (const auto* Slots = Link.Slots.Find(Id))
		{
			for (int32 Key : *Slots)
			{
				const auto* Msg = Link.MaterialMsgs.Find(Key);
				if (!Msg || !Wire1319::token((*Msg)["material126"].str) || !OwnsSlot(Link,*Component,Id,Key)) continue;
				const auto& Token = (*Msg)["material126"].str;
				Assets.insert("Materials/" + Token);
				for (const auto& Map : (*Msg)["maps"].obj)
				{
					auto Channel = Map.first;
					std::replace(Channel.begin(),Channel.end(),' ','_');
					const auto& Ref = Map.second["texture"];
					if (Wire1319::token(Channel) && Wire1319::owner(Ref) && Ref.num <= INT32_MAX &&
						Link.Textures.Contains(int32(Ref.num)))
						Assets.insert("Textures/" + Token + "/" + Channel);
				}
			}
		}
		// Snapshot the receiver's exact CPU description, never a user's package or preview overlay.
		auto Old = Next.meshes.find(Id);
		if (Old != Next.meshes.end() && Old->second.removed) continue;
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes,true);
		Writer << **Description;
		if (Writer.IsError() || Bytes.IsEmpty()) return;
		if (Old != Next.meshes.end()) Total -= Old->second.bytes.size();
		Total += Bytes.Num();
		if (Total > Wire1319::Catalog::limit) return;
		Next.meshes[Id] = {State.inventory,0,0,std::string(reinterpret_cast<const char*>(Bytes.GetData()),Bytes.Num())};
	}
	for (const auto& Item : Link.Objects)
		if (Item.Value.IsValid() && !Next.users.count(Item.Key)) return;
	const bool Expire = Local1319(State.pair,true);
	if (!Next.reconcile(State,FDateTime::UtcNow().ToUnixTimestamp(),Days,Expire)) return;
	const auto Ready = Next.line(State,Link.GetSession());
	if (Ready.empty() || Next.users.size() > 65536 || Next.meshes.size() > 65536) return;
	const auto After = Seal1319(Next.save());
	if (!Wire1319::commit_catalog(File,Before,After,[&] {
		return !bFailed && Link.CanWrite(Reason) && Local1319(State.pair,Expire) && Next.line(State,Link.GetSession()) == Ready;
	})) return;
	Checkpoint = After;
	Link.Outbound = Ready;
	bReady = true;
}

void FBlendityProjectSync::Revalidate(FBlendityLinkApplier& Link, bool bInvalidate)
{
	if (!RequestedOwner) return;
	FString Reason;
	if (!bInvalidate && bReady && !bFailed && !Link.Alive(RequestedOwner) &&
		Link.CanWrite(Reason) && Local1319(State.pair,false)) return;
	Wire1319::revoke(Link.Outbound,Link.SentBytes,PendingRequest,Cancellation);
	RequestedOwner = 0;
	ConfirmOwner = 0;
	// Preserve the durable missing flag. A revived actor must not be destroyed by a late reply.
}

const bool FBlendityProjectSync::Registered = FBlendityLinkApplier::RegisterAction(
	TEXT("Request source deletion for one locally removed preview (twice to confirm)"), &FBlendityProjectSync::Request);

bool FBlendityProjectSync::Request(FBlendityLinkApplier& Link, FString& Result)
{
	Result = TEXT("Requires two-way sync and one preview you removed after a complete inventory.");
	auto* Sync = Link.ProjectSync.Get();
	if (!Sync || !Sync->bReady || Sync->bFailed || Sync->RequestedOwner || Sync->bRestart ||
		Sync->State.mode != "two_way" || !Link.Outbound.empty() || !Local1319(Sync->State.pair,false)) return false;
	Wire1319::Catalog Next;
	if (!Decode1319(Sync->Checkpoint,Sync->State.pair,Next) || Next.event == UINT64_MAX) return false;
	++Next.event;
	int64 Id = 0;
	for (const auto& Item : Next.users)
	{
		if (Link.Alive(Item.first)) continue;
		if (Id || !Link.Objects.Contains(Item.first) || Next.line(Sync->State,Link.GetSession(),Item.first).empty()) return false;
		Id = Item.first;
	}
	if (!Id) return false;
	if (Sync->ConfirmOwner != Id)
	{
		Sync->ConfirmOwner = Id;
		Result = FString::Printf(TEXT("If you deleted preview %lld yourself, repeat this action to request its deletion in Blendity. Blendity must confirm separately."),Id);
		return true;
	}
	Sync->ConfirmOwner = 0;
	const auto RequestLine = Next.line(Sync->State,Link.GetSession(),Id);
	const auto After = Seal1319(Next.save());
	FString Reason;
	if (RequestLine.empty() || !Wire1319::commit_catalog(CatalogFile1319(Sync->Path),Sync->Checkpoint,After,[&] {
		return Link.CanWrite(Reason) && Sync->bReady && !Link.Alive(Id) && Local1319(Sync->State.pair,false) &&
			Next.line(Sync->State,Link.GetSession(),Id) == RequestLine;
	})) return false;
	Sync->Checkpoint = After;
	Sync->RequestedOwner = Id;
	Sync->PendingRequest = RequestLine;
	Sync->Cancellation = Next.line(Sync->State,Link.GetSession(),Id,true);
	Link.Outbound = RequestLine;
	Result = TEXT("Requested. Confirm or decline in Blendity. Reconnect after declining.");
	return true;
}

bool FBlendityProjectSync::VerifiedMesh(FBlendityLinkApplier& Link, int64 Id, uint64 InventoryRevision, std::string& Bytes)
{
	Bytes.clear();
	std::string Pair;
	FString Reason;
	const auto* Sync = Link.ProjectSync.Get();
	if (!Sync || !Sync->bReady || Sync->bRestart || Sync->RequestedOwner || !InventoryRevision ||
		!Link.CanWrite(Reason) || !Link.ReadRefreshPair(Pair) || !Local1319(Pair,false) ||
		!Sync->State.pending.empty() || !Sync->Waiting.empty()) return false;
	std::string Disk;
	Wire1319::Catalog Data;
	if (!Wire1319::read_catalog(CatalogFile1319(Sync->Path),Disk) || Disk != Sync->Checkpoint ||
		!Decode1319(Disk,Pair,Data)) return false;
	const auto* Copy = Data.history_mesh(Sync->State, Link.GetSession(), Id, InventoryRevision, Link.Alive(Id) != nullptr);
	if (!Copy) return false;
	Bytes = *Copy;
	return true;
}
