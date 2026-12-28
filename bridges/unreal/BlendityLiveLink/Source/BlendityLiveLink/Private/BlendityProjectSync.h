// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityProjectWire.h"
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
	bool bDirty = false;
	bool bFailed = false;
	bool bRestart = false;
	int64 Cursor = 0;

	struct FOverlay
	{
		TWeakObjectPtr<UStaticMeshComponent> Preview;
		TWeakObjectPtr<UStaticMeshComponent> Exact;
		std::string Route;
	};
	TMap<int64,FOverlay> Overlays;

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
	bool bCollect = false, bReady = false, bAwaitMesh = false;
	int32 Days = 7;
	int64 ConfirmOwner = 0, RequestedOwner = 0;
	std::string Checkpoint, PendingRequest, Cancellation;
	void Revalidate(FBlendityLinkApplier& Link, bool bInvalidate = false);
	void Inventory(FBlendityLinkApplier& Link);
	static bool Request(FBlendityLinkApplier& Link, FString& Result);
	static const bool Registered;
	blendity_link::project126::WaitingMaps Waiting;
	size_t WaitingBytes = 0;
	void Forget(int64 Id);
	bool OwnsSlot(FBlendityLinkApplier& Link, UStaticMeshComponent& Body, int64 Id, int32 Bound) const;
	void Missing(FBlendityLinkApplier& Link, int64 Id);
	bool Deliver(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change);
	bool Texture(FBlendityLinkApplier& Link, const FMessage& M, const FChange& Change,
		UStaticMeshComponent& Body);
	bool Display(FBlendityLinkApplier& Link, const FChange& Change, UStaticMeshComponent& Body,
		UStaticMesh* Mesh, const blendity_link::GlbMesh& Geometry, int32 Key = 0,
		UMaterialInstanceDynamic* Material = nullptr);
};
