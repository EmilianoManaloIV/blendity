// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityReferenceWire.h"
#include "BlendityLinkApplier.h"

class UStaticMeshComponent;

struct FBlendityProjectSync
{
	using FChange = blendity_link::project126::Change;
	using FJson = blendity_link::Json;
	using FMessage = blendity_link::Message;
	blendity_link::project126::State State;
	FString Path;
	bool bAutomatic = false;
	bool bHistoryOffered = false;
	bool bDirty = false;
	bool bFailed = false;
	bool bRestart = false;
	int64 Cursor = 0;
	blendity_link::project126::ReferenceTransfer ReferenceTransfer;
	TSharedPtr<struct FBlendityReferenceDeletes> ReferenceDeletes;
	TSharedPtr<struct FBlenditySavedReferences> SavedReferences;
	bool bOnSave = false;
	void ConfigureReferences(FBlendityLinkApplier& Link, const FJson& Settings);
#if WITH_DEV_AUTOMATION_TESTS
	int32 ReferenceVisits() const;
	void ReferenceSaveTest(UPackage* Package, uint32 Flags, bool bSuccess);
#endif
	void ConfirmReferences(uint64 Ticket);
	void NotifyReferences(FBlendityLinkApplier& Link);
	void ReferencePoll(FBlendityLinkApplier& Link, const FJson& Poll);

	struct FOverlay
	{
		TWeakObjectPtr<UStaticMeshComponent> Preview;
		TWeakObjectPtr<UStaticMeshComponent> Exact;
		std::string Route;
	};
	TMap<int64,FOverlay> Overlays;

	// Read-only handoff to history. Catalog revisions are inventory stamps,
	// not permission to replay an older revision into the live scene.
	static bool VerifiedMesh(FBlendityLinkApplier& Link, int64 Id, uint64 InventoryRevision, std::string& Bytes);
	static bool TextureReport(FBlendityLinkApplier& Link, FString& Result);

	bool Open(const FString& Local);
	bool Save();
	void Reset();
	void Drop(int64 Id, const std::string& Route = {});
	bool Consume(FBlendityLinkApplier& Link, const FMessage& M);
	bool Poll(FBlendityLinkApplier& Link);
	void MeshReady(FBlendityLinkApplier& Link, int64 Id);
	bool Resolve(FBlendityLinkApplier& Link, bool bRestore, FString& Result);

private:
	friend class FBlendityProjectSyncTest;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FBlenditySharedPreviewTest;
#endif
	bool bCollect = false, bReady = false, bAwaitMesh = false;
	int32 Days = 7;
	int64 ConfirmOwner = 0, RequestedOwner = 0;
	std::string Checkpoint, PendingRequest, Cancellation;
	void Revalidate(FBlendityLinkApplier& Link, bool bInvalidate = false);
	void Inventory(FBlendityLinkApplier& Link);
	static bool Request(FBlendityLinkApplier& Link, FString& Result);
	static const bool Registered;
	// Snapshot GLBs are asynchronous and may arrive after sync_end.
	TSet<int64> SnapshotMeshes;
	blendity_link::project126::WaitingMaps Waiting;
	size_t WaitingBytes = 0;
	void Forget(int64 Id);
	bool OwnsSlot(FBlendityLinkApplier& Link, UStaticMeshComponent& Body, int64 Id, int32 Bound) const;
	void Missing(FBlendityLinkApplier& Link, int64 Id);
	bool Deliver(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change, bool* Unchanged = nullptr);
	bool Texture(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change,
		UStaticMeshComponent& Body);
	bool Display(FBlendityLinkApplier& Link, const FChange& Change, UStaticMeshComponent& Body,
		UStaticMesh* Mesh, const blendity_link::GlbMesh& Geometry, int32 Key = 0,
		UMaterialInstanceDynamic* Material = nullptr);
};
