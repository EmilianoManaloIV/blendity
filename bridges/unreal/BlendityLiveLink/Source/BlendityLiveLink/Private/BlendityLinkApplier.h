// SPDX-License-Identifier: GPL-2.0-or-later
// Live Link's messages applied to the open level (task 0277): actors in a "Blendity Live Link" folder of the World
// Outliner, meshes as transient static meshes built from FMeshDescription (a deform rebuilds the positions), materials
// as dynamic instances of the engine's BasicShapeMaterial (its colour), lights and cameras as attached actors.
// Unreal's +X forward is Blendity's front, so a light or a camera needs no turn.
#pragma once

#include "BlendityLinkProtocol.h"
#include "BlendityVolumeWire.h"
#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UMaterialInterface;
class UWorld;
class UStaticMesh;
struct FBlendityVolumeMember;
class UMaterialInstanceDynamic;
struct FMeshDescription;

class FBlendityLinkApplier
{
public:
	explicit FBlendityLinkApplier(UWorld* InWorld);
	~FBlendityLinkApplier();
	using FReceive = void (*)(FBlendityLinkApplier&, const blendity_link::Message&);
	using FReset = void (*)(FBlendityLinkApplier&);
	using FRun = bool (*)(FBlendityLinkApplier&, FString&);
	static bool RegisterFeature(const char* Key, int32 Version, FReceive Receive, FReset Reset = nullptr);
	static bool RegisterAction(const TCHAR* Label, FRun Run);
	static const TMap<FString, FRun>& Actions();
	static bool EditorReady();
	bool IsCurrent() const;
	bool CanWrite(FString& Reason) const;
	UWorld* GetWorld() const;
	AActor* Alive(int64 Id) const;
	AActor* GetLightPart(int64 Id) const;
	const blendity_link::Json& GetSession() const { return Session.current(); }
	std::string Hello(const std::string& App);
	void Receipt(const blendity_link::Json& J, bool Applied);
	bool SendEdit(const std::string& JsonLine);
	const FMeshDescription* ImportedDescription(AActor* Selected);
	bool ReadRefreshPair(std::string& Out) const;
	std::string PositionStamp(int64 Id) const;
	std::string CompoundSource(int64 Id) const;
	bool CurrentRefreshMesh(int64 Id, UStaticMesh* Mesh) const;
	void ClearPreviews();
	bool ResolveMissing126(bool bRestore, FString& Result);
	void Apply(const blendity_link::Message& M);
	bool IsForWorld(const UWorld* InWorld) const;
	int32 BakeVolumes();
	void ClearVolumePreviews();

	bool ImportingSnapshot() const { return bInitialSnapshot && (Seen || (ExpectedBases >= 0 && AttemptedBases.Num() < ExpectedBases)); }
	FString MeshProgress() const;
	int32 ObjectCount() const { return Objects.Num(); }
	bool IsPlaying() const { return bPlaying; }
	AActor* FindByName(const FString& Name) const;
	/* Round 376: the look's own actors (a SkyLight, an ExponentialHeightFog, an unbound PostProcessVolume), made as the
	 * world, render and filters messages first come. */
	AActor* GetSky() const { return Sky.Get(); }
	AActor* GetFog() const { return Fog.Get(); }
	AActor* GetPost() const { return Post.Get(); }
	const TMap<int64, TWeakObjectPtr<AActor>>& GetObjects() const { return Objects; }
	/* Each tick (round 318): a mesh whose deforms have stopped for half a second is built once more with its CPU data
	 * and gets its collision back - while it deforms it has neither, as cooking it each time cost 259 ms a frame on a
	 * 32,000-vertex mesh. */
	void Settle();
	/** Round 380: the meshes and collisions LOD and collider messages changed, rebuilt once for the batch. */
	void Flush();

private:
	friend class FBlendityLinkClient;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FBlenditySavedPairTest;
	friend class FBlendityManagedSnapshotTest;
#endif
	friend struct FBlendityProjectSync;
	TSharedPtr<struct FBlendityProjectSync> ProjectSync;
	std::string InheritedPair;
	friend struct FBlendityBulk;
	TSharedPtr<struct FBlendityBulk> Bulk;
	// Lifetime token for handing transient references to a replacement applier.
	struct FPreviewOwner
	{
		FBlendityLinkApplier* Source;
	};
	TSharedPtr<FPreviewOwner> OwnerToken;
	bool bSynchronized = false;
	bool bAnnounced = false;
	blendity_link::ReceiverSession Session;
	std::string Outbound;
	int32 SentBytes = 0;
	TMap<int32, uint64> MaterialRevisions;
	TWeakObjectPtr<class ULevel> Destination;
	TMap<int64, TMap<int32, TWeakObjectPtr<UMaterialInterface>>> AppliedMaterials;
	void ResetFeatures();
	bool ResolveVolumeMembers(const blendity_link::Json& Group, TArray<FBlendityVolumeMember>& Members) const;
	void RefreshVolumePreviews();
	void InvalidateVolumeOwner(int64 Id);
	blendity_link::vg1::Receiver Volumes;
	TMap<FString, TWeakObjectPtr<AActor>> VolumePreviews;
	bool bVolumesDirty = false;

	void OnObject(const blendity_link::Json& J);
	void OnTransform(const blendity_link::Json& J);
	void OnPose(const blendity_link::Json& J);
	void OnMesh(const blendity_link::Json& J, const TArray<uint8>& Bin);
	void OnDeform(const blendity_link::Json& J, const TArray<uint8>& Bin);
	bool OnMaterial(const blendity_link::Json& J);
	void OnTexture(const blendity_link::Json& J, const TArray<uint8>& Bin);
	void OnLight(const blendity_link::Json& J);
	void OnCamera(const blendity_link::Json& J);
	void OnWorld(const blendity_link::Json& J);
	void OnRender(const blendity_link::Json& J);
	void OnFilters(const blendity_link::Json& J);
	void OnLod(const blendity_link::Json& J);  // (round 380)
	void OnLodMesh(const blendity_link::Json& J, const TArray<uint8>& Bin);
	void OnColliderSet(const blendity_link::Json& J);
	TMap<int64, blendity_link::Json> LastSet;
	bool bNeedsSync = false;
	void OnCollider(const blendity_link::Json& J);
	bool Rebuild(int64 Id, TSharedPtr<FMeshDescription> IncomingDesc = {}, blendity_link::GlbMesh* Incoming = nullptr);
	void UpdateCollision(int64 Id);
	const blendity_link::Json* ApplyCollision(int64 Id, UStaticMesh* Mesh) const;
	AActor* LookActor(TWeakObjectPtr<AActor>& Slot, UClass* Class, const TCHAR* Label);
	void ApplyPost();
	void Remove(int64 Id, bool bReplacing = false);
	void EndSync();
	void Reparent(int64 Id);
	void AssignMaterials(int64 Id);
	AActor* Spawn(int64 Id, const FString& Kind);
	static void FillDescription(const blendity_link::GlbMesh& G, FMeshDescription& Desc);
	static bool DeformDescription(const blendity_link::GlbMesh& G, FMeshDescription& Desc);
	UStaticMesh* BuildMesh(FMeshDescription& Desc, const blendity_link::GlbMesh& G, const FString& Name, bool bCollision = true) const;
	static void SetTrs(AActor* A, const blendity_link::Json& P, const blendity_link::Json& Q, const blendity_link::Json& S);

	TWeakObjectPtr<UWorld> World;
	TMap<int64, TWeakObjectPtr<AActor>> Objects;
	TMap<int64, FString> Kinds;
	TMap<int64, int64> Parents;
	TMap<int64, TArray<int32>> Slots;
	// The exact body installed by this session. A name or copied actor tag cannot establish ownership.
	TMap<int64, TWeakObjectPtr<UStaticMesh>> AppliedBodies;
	// Display identity may survive a reconnect. It never authorizes a saved refresh.
	struct FPreviewBinding
	{
		TWeakObjectPtr<UStaticMesh> Mesh;
		std::string Scene;
		int64 Source;
	};
	TMap<int64, FPreviewBinding> Displayed;
	TMap<TWeakObjectPtr<UStaticMesh>, int64> Replaced;
	TMap<int64, int64> Followers;
	TSet<int64> ChangedSources, Held;
	bool FollowPreview(int64 Id, int64 Source, const blendity_link::GlbMesh* Incoming);
	bool AcceptGeometry(const blendity_link::Json& J, int64 Id) const;
	void TrackPreview(int64 Id, UStaticMesh* Before, UStaticMesh* After);
	void FlushSharedPreviews();
	TMap<int64, blendity_link::GlbMesh> Meshes;
	// Only a successful mesh frame in the current sync can authorize a saved refresh.
	TMap<int64, TWeakObjectPtr<UStaticMesh>> RefreshMeshes;
	TMap<int64, FString> Topology;
	struct FDeformation
	{
		double Time;
		TStrongObjectPtr<UStaticMesh> Original;
	};
	TMap<int64, FDeformation> Deforming;
	TMap<int64, TSharedPtr<FMeshDescription>> Descriptions;  // (round 318: a deform changes the positions in place)
	TMap<int64, blendity_link::Json> LodMsgs;                           // (round 380: each LOD Group's last message)
	TMap<int64, TMap<int32, TSharedPtr<FMeshDescription>>> LodDescs;    // (...its levels past 0)
	TMap<int64, blendity_link::Json> ColliderMsgs;                      // (...each collider's last message)
	TSet<int64> DirtyMesh, DirtyCollision;  // (review 380: rebuilt once a batch (Flush), not once a message)
	TMap<int32, TStrongObjectPtr<UMaterialInstanceDynamic>> Materials;
	TMap<int32, TStrongObjectPtr<class UTexture2D>> Textures;  // (round 377: by texture key, from PNG bytes)
	TMap<int32, blendity_link::Json> MaterialMsgs;               // (round 377: each material's last message)
	TMap<int64, TWeakObjectPtr<AActor>> Parts;  // (a light's or a camera's own actor, attached to its object)
	TSet<int64>* Seen = nullptr;
	TSet<int64> SeenStorage;
	TSet<int64> AppliedBases, AttemptedBases;
	bool bInitialSnapshot = false;
	int32 ExpectedBases = -1;
	bool bPlaying = false;
	TWeakObjectPtr<AActor> Sky, Fog, Post;
	double ExposureStops = 0, GradeStops = 0;
	blendity_link::Json Effects;  // (the last filters message's effects)
};
