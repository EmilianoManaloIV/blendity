// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityReferenceInventory.h"
#include "BlendityProjectSync.h"
#include "Misc/Base64.h"
#include "Engine/Level.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "StaticMeshResources.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/UObjectHash.h"

// Only the intersection of a user Delete command and an actual actor
// destruction counts. Streaming a level out also removes actors from the world.
struct FBlendityReferenceDeletes
{
	TWeakObjectPtr<ULevel> Level;
	std::string Pair, Session;
	TMap<FGuid, FGuid> Observed, Removed;
	FDelegateHandle Begin, End, Deleted;
	bool bDeleting = false;

	FBlendityReferenceDeletes(ULevel* InLevel, const std::string& InPair, const std::string& InSession)
		: Level(InLevel), Pair(InPair), Session(InSession)
	{
		Begin = FEditorDelegates::OnDeleteActorsBegin.AddLambda([this] { bDeleting = true; });
		End = FEditorDelegates::OnDeleteActorsEnd.AddLambda([this] { bDeleting = false; });
		Deleted = GEngine->OnLevelActorDeleted().AddLambda([this](AActor* Actor)
		{
			if (!bDeleting || !Actor || !Level.IsValid() || Actor->GetLevel() != Level.Get()) return;
			const FGuid Id = Actor->GetActorInstanceGuid();
			if (const auto* Asset = Observed.Find(Id)) Removed.Add(Id, *Asset);
		});
	}

	~FBlendityReferenceDeletes()
	{
		FEditorDelegates::OnDeleteActorsBegin.Remove(Begin);
		FEditorDelegates::OnDeleteActorsEnd.Remove(End);
		if (GEngine) GEngine->OnLevelActorDeleted().Remove(Deleted);
	}

	static FString Deletion(const TPair<FGuid, FGuid>& Item)
	{
		return !Item.Value.IsValid() ?
			FString::Printf(TEXT("{\"object\":\"%s\",\"component\":\"instance1544\",\"asset\":\"%s\"}"),
				*Item.Key.ToString(EGuidFormats::Digits), *Item.Key.ToString(EGuidFormats::Digits)) :
			FString::Printf(TEXT("{\"object\":\"%s\",\"component\":\"root\",\"asset\":\"mesh_%s\"}"),
			*Item.Key.ToString(EGuidFormats::Digits), *Item.Value.ToString(EGuidFormats::Digits));
	}

	void Append(blendity_link::project126::ReferenceDocument& Snapshot) const
	{
		for (const auto& Item : Removed)
		{
			const FString Row = Deletion(Item);
			if (!Snapshot.confirm(TCHAR_TO_UTF8(*Row))) break;
		}
	}
};

namespace BlendityReferences
{
static bool NativeTree(const AActor* Actor)
{
	TSet<const AActor*> Seen;
	for (; Actor; Actor = Actor->GetAttachParentActor())
	{
		if (!IsValid(Actor) || Actor->HasAnyFlags(RF_Transient) || Seen.Contains(Actor) ||
			Actor->ActorHasTag(TEXT("BlendityLiveLink")) || Actor->ActorHasTag(TEXT("BlendityVolumePreview")))
			return false;
		Seen.Add(Actor);
		for (FName Tag : Actor->Tags)
			if (Tag.ToString().StartsWith(TEXT("BlendityId:"))) return false;
	}
	return true;
}

static bool AppendGeometry(const FStaticMeshLODResources& Lod, FString& Row)
{
	const auto& Vertices = Lod.VertexBuffers.PositionVertexBuffer;
	const uint32 Count = Vertices.GetNumVertices();
	// Only read resident CPU buffers. Never trigger a cook, rebuild or GPU readback.
	if (Count < 3 || Count > 65536 || !Vertices.GetAllowCPUAccess() || !Vertices.GetVertexData() ||
		!Lod.IndexBuffer.GetAllowCPUAccess() || !Lod.IndexBuffer.GetNumIndices() || Lod.IndexBuffer.GetNumIndices() > 393216 ||
		Lod.IndexBuffer.GetNumIndices() % 3) return false;
	const FIndexArrayView Indices = Lod.IndexBuffer.GetArrayView();
	if (Indices.Num() != Lod.IndexBuffer.GetNumIndices()) return false;
	Row += TEXT("],\"positions\":[");
	for (uint32 I = 0; I < Count; ++I)
	{
		const FVector3f P = Vertices.VertexPosition(I);
		if (P.ContainsNaN()) return false;
		Row.Appendf(TEXT("%s%.9g,%.9g,%.9g"), I ? TEXT(",") : TEXT(""), P.Y * .01, P.Z * .01, P.X * .01);
	}
	// Both spaces are left handed. The cyclic axis permutation preserves winding.
	Row += TEXT("],\"triangles\":[");
	for (int32 I = 0; I < Indices.Num(); I += 3)
	{
		const uint32 A = Indices[I], B = Indices[I+1], C = Indices[I+2];
		if (A >= Count || B >= Count || C >= Count || A == B || A == C || B == C) return false;
		Row.Appendf(TEXT("%s%u,%u,%u"), I ? TEXT(",") : TEXT(""), A, B, C);
	}
	Row += TEXT("]}");
	return true;
}

static bool MatrixValues(const FMatrix& World, FString& Next)
{
	for (int32 Axis : {1, 2, 0, 3})
	{
		const double Scale = Axis == 3 ? .01 : 1.;
		for (int32 Out : {1, 2, 0, 3})
		{
			const double Value = World.M[Axis][Out] * (Out == 3 ? 1. : Scale);
			if (!FMath::IsFinite(Value)) return false;
			Next.Appendf(TEXT("%s%.17g"), Axis == 1 && Out == 1 ? TEXT("") : TEXT(","), Value);
		}
	}
	return true;
}

static bool ReadPart(AActor& Actor, UStaticMeshComponent* Body, int32 Part, int32 Count, FString& Row)
{
	if (!IsValid(Body) || !Body->IsRegistered() || Body->IsA<UInstancedStaticMeshComponent>()) return false;
	UStaticMesh* Mesh = Body->GetStaticMesh().Get();
	if (!IsValid(Mesh) || !Mesh->IsAsset() || Mesh->IsCompiling() || Mesh->HasAnyFlags(RF_Transient)) return false;
	UPackage* Package = Mesh->GetPackage();
	if (!Package->GetPersistentGuid().IsValid() || Mesh->GetFName() != FName(*FPackageName::GetShortName(Package)) ||
		!Package->GetMetaData().GetValue(Mesh, TEXT("BlendityStaticAssetV1")).IsEmpty()) return false;
	auto* Render = Mesh->GetRenderData();
	if (!Render || Render->LODResources.IsEmpty() || Render->CurrentFirstLODIdx != 0) return false;
	const FString Placement = Actor.GetActorInstanceGuid().ToString(EGuidFormats::Digits);
	const FString Label = Actor.GetActorLabel(false);
	for (TCHAR Ch : Label) if (Ch < 32) return false;
	const FString Escaped = Label.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\""));
	FString Next = FString::Printf(TEXT("{\"object\":\"%s\",\"name\":\"%s\",\"component\":\"%s\",\"asset\":\"mesh_%s\",\"visible\":%s,\"layers\":["),
		*Placement, *Escaped, Count ? *FString::Printf(TEXT("part%d"), Part) : TEXT("root"),
		*Package->GetPersistentGuid().ToString(EGuidFormats::Digits),
		Body->IsVisible() && !Actor.IsHiddenEd() ? TEXT("true") : TEXT("false"));
	for (int32 I = 0; I < Actor.Layers.Num(); ++I)
	{
		FString Layer = Actor.Layers[I].ToString();
		for (TCHAR Ch : Layer)
			if (Ch < 32) return false;
		Next.Appendf(TEXT("%s\"%s\""), I ? TEXT(",") : TEXT(""), *Layer.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")));
	}
	if (Count)
	{
		Next.Appendf(TEXT("],\"group\":\"%s\",\"groupCount\":%d,\"groupWorld\":["), *Placement, Count);
		if (!MatrixValues(Actor.GetActorTransform().ToMatrixWithScale(), Next)) return false;
	}
	Next += TEXT("],\"world\":[");
	if (!MatrixValues(Body->GetComponentTransform().ToMatrixWithScale(), Next)) return false;
	const TRefCountPtr<FStaticMeshLODResources> Lod(&Render->LODResources[0]);
	if (!AppendGeometry(*Lod, Next)) return false;
	Row = MoveTemp(Next);
	return true;
}

bool Read(AStaticMeshActor& Actor, FString& Row)
{
	Row.Reset();
	if (!IsInGameThread() || !NativeTree(&Actor) || !Actor.GetActorInstanceGuid().IsValid()) return false;
	return ReadPart(Actor,Actor.GetStaticMeshComponent(),0,0,Row);
}

static bool Walk(FBlendityLinkApplier& Link, TFunctionRef<bool(const FString&)> Visitor,
	FBlendityReferenceDeletes* Evidence)
{
	std::string Pair;
	FString Reason;
	if (!IsInGameThread() || !Link.CanWrite(Reason) ||
		!Link.ReadRefreshPair(Pair) || Pair.empty()) return false;
	UWorld* World = Link.GetWorld();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->GetLevel() != World->GetCurrentLevel()) continue;
		FString Row;
		const FGuid Id = It->GetActorInstanceGuid();
		if (Evidence) Evidence->Removed.Remove(Id); // Undo, even if geometry is now unsupported.
		if (!Id.IsValid() || !NativeTree(*It)) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
		Parts.RemoveAll([](UStaticMeshComponent* Part) { return !IsValid(Part) || !Part->GetStaticMesh(); });
		if (Parts.IsEmpty()) continue;
		auto* StaticActor = Cast<AStaticMeshActor>(*It);
		if (!StaticActor || Parts.Num() != 1 || Parts[0] != StaticActor->GetStaticMeshComponent())
		{
			if (Evidence && (Evidence->Observed.Num() < 32768 || Evidence->Observed.Contains(Id)))
				Evidence->Observed.Add(Id, FGuid());
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				if (!ReadPart(**It,Parts[Part],Part,Parts.Num(),Row)) break;
				if (!Visitor(Row)) return false;
			}
			continue;
		}
		if (!Read(*StaticActor, Row)) continue;
		if (Evidence && (Evidence->Observed.Num() < 32768 || Evidence->Observed.Contains(Id)))
			Evidence->Observed.Add(Id, StaticActor->GetStaticMeshComponent()->GetStaticMesh()->GetPackage()->GetPersistentGuid());
		if (!Visitor(Row)) return false;
	}
	return true;
}

bool Visit(FBlendityLinkApplier& Link, TFunctionRef<bool(const FString&)> Visitor)
{
	return Walk(Link, Visitor, nullptr);
}
}

// The poll grants transmission only. Freeze native actor data before returning
// from the package callback, so later edits cannot slip into an earlier save.
struct FBlenditySavedReferences : FBlendityReferenceDeletes
{
	using FDocument = blendity_link::project126::ReferenceDocument;
	struct FEntry
	{
		std::string Bytes;
		bool bDeleted = false;
	};
	using FRow = TSharedPtr<const FEntry>;
	TMap<FGuid, FRow> Saved, Offered, Accepted;
	TMap<FGuid, FName> Owners;
	FName Map;
	FDelegateHandle Handle;
	bool bAutosaves = false, bNotify = false, bStarted = false, bAnnounced = false;
	int64 Bytes = 0;
#if WITH_DEV_AUTOMATION_TESTS
	int32 Visits = 0;
#endif

	FBlenditySavedReferences(ULevel* InLevel, const std::string& InPair, const std::string& Epoch)
		: FBlendityReferenceDeletes(InLevel, InPair, Epoch), Map(InLevel->GetOutermost()->GetFName())
	{
		auto* Package = InLevel->GetOutermost();
		if (!Package->IsDirty() && FPackageName::DoesPackageExist(Package->GetName())) Capture(nullptr);
		Handle = UPackage::PackageSavedWithContextEvent.AddRaw(this, &FBlenditySavedReferences::OnSave);
	}

	~FBlenditySavedReferences()
	{
		UPackage::PackageSavedWithContextEvent.Remove(Handle);
	}

	void OnSave(const FString&, UPackage* Package, FObjectPostSaveContext Context)
	{
		if (!IsInGameThread() || !Package || !Context.SaveSucceeded() || !Level.IsValid() || !GEditor || GEditor->PlayWorld ||
			Level->GetOutermost()->GetFName() != Map || Context.IsCooking() || Context.IsProceduralSave()) return;
		if (Context.IsFromAutoSave() ? !bAutosaves :
			(!Context.IsUpdatingLoadedPath() || (Context.GetSaveFlags() & SAVE_KeepDirty))) return;
		if (Package == Level->GetOutermost())
			Capture(Package);
		else if (Package->GetName().StartsWith(ULevel::GetExternalActorsPath(Map.ToString()) + TEXT("/")))
		{
			ForEachObjectWithPackage(Package, [this, Package](UObject* Object)
			{
				auto* Actor = Cast<AActor>(Object);
				if (IsValid(Actor) && Actor->GetLevel() == Level.Get()) CaptureActor(Actor, Package);
				return true;
			});
			CaptureDeletes(Package);
		}
	}

	void Store(FGuid Id, std::string Data, bool bDeleted)
	{
		auto Old = Saved.FindRef(Id);
		if (Old && Old->Bytes == Data) return;
		const int64 Total = Bytes + int64(Data.size()) - (Old ? int64(Old->Bytes.size()) : 0);
		if (Total > 64 * 1024 * 1024 || (!Old && Saved.Num() >= 32768)) return;
		Bytes = Total;
		auto Prior = Accepted.FindRef(Id);
		if (Prior && Prior->Bytes == Data) Saved.Add(Id, Prior);
		else Saved.Add(Id, MakeShared<FEntry>(FEntry{std::move(Data), bDeleted}));
		bNotify = true;
	}

	void CaptureActor(AActor* Actor, UPackage* Package)
	{
#if WITH_DEV_AUTOMATION_TESTS
		++Visits;
#endif
		const FGuid Id = Actor->GetActorInstanceGuid();
		Removed.Remove(Id); // Undo cancels pending Delete evidence.
		if (!Id.IsValid() || !BlendityReferences::NativeTree(Actor)) return;
		for (auto* Parent = Actor->GetAttachParentActor(); Parent; Parent = Parent->GetAttachParentActor())
			if (Parent->GetPackage() != Package && Parent->GetPackage()->IsDirty()) return;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		Parts.RemoveAll([](UStaticMeshComponent* Part) { return !IsValid(Part) || !Part->GetStaticMesh(); });
		if (Parts.IsEmpty()) return;
		auto* Single = Cast<AStaticMeshActor>(Actor);
		const bool bRoot = Single && Parts.Num() == 1 && Parts[0] == Single->GetStaticMeshComponent();
		std::string Data;
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			FString Row;
			if (Parts[I]->GetStaticMesh()->GetPackage()->IsDirty() ||
				!BlendityReferences::ReadPart(*Actor, Parts[I], I, bRoot ? 0 : Parts.Num(), Row)) return;
			if (I) Data += ',';
			Data += TCHAR_TO_UTF8(*Row);
			if (Data.size() > FDocument::limit - 64) return; // Never split a prefab.
		}
		Store(Id, std::move(Data), false);
		if (!Saved.Contains(Id)) return;
		Owners.Add(Id, Actor->GetPackage()->GetFName());
		Observed.Add(Id, bRoot ? Parts[0]->GetStaticMesh()->GetPackage()->GetPersistentGuid() : FGuid());
	}

	void Capture(UPackage* Package)
	{
		for (AActor* Actor : Level->Actors)
		{
			if (!IsValid(Actor) || Actor->GetLevel() != Level.Get()) continue;
			auto* Owner = Actor->GetPackage();
			if (Package ? Owner == Package : !Owner->IsDirty()) CaptureActor(Actor, Package);
		}
		if (Package) CaptureDeletes(Package);
	}

	void CaptureDeletes(UPackage* Package)
	{
		// Saving a map does not prove an external actor package was saved.
		for (const auto& Item : Removed)
			if (Owners.FindRef(Item.Key) == Package->GetFName())
				Store(Item.Key, TCHAR_TO_UTF8(*Deletion(Item)), true);
	}

	bool Changed(const FGuid& Id, const FRow& Row) const
	{
		auto Prior = Accepted.FindRef(Id);
		return !Prior || (Prior != Row && Prior->Bytes != Row->Bytes);
	}

	void Fill(FDocument& Snapshot)
	{
		bStarted = true;
		bAnnounced = bNotify = false;
		Offered.Reset();
		for (const auto& Item : Saved)
		{
			if (!Changed(Item.Key, Item.Value)) continue;
			const auto& Data = Item.Value->Bytes;
			if (!(Item.Value->bDeleted ? Snapshot.confirm(Data) : Snapshot.add(Data.data(), Data.size()))) break;
			Offered.Add(Item.Key, Item.Value);
		}
	}

	bool Pending() const
	{
		for (const auto& Item : Saved)
			if (Changed(Item.Key, Item.Value)) return true;
		return false;
	}
};

void FBlendityProjectSync::ConfigureReferences(FBlendityLinkApplier& Link, const FJson& Settings)
{
	auto* Level = Link.Destination.Get();
	const auto& Epoch = Settings["epoch"].str;
	std::string Pair;
	if (!Level || !GEngine || !Link.ReadRefreshPair(Pair) || Pair.empty()) return;
	if (!SavedReferences || SavedReferences->Level.Get() != Level || SavedReferences->Pair != Pair ||
		SavedReferences->Map != Level->GetOutermost()->GetFName())
		SavedReferences = MakeShared<FBlenditySavedReferences>(Level, Pair, Epoch);
	if (SavedReferences->Session != Epoch || (Epoch.empty() && !bOnSave))
	{
		SavedReferences->Session = Epoch;
		SavedReferences->Accepted.Reset();
		bOnSave = false;
	}
	if (!bOnSave)
	{
		SavedReferences->Offered.Reset();
		SavedReferences->bStarted = false;
		ReferenceTransfer = {};
	}
	SavedReferences->bAutosaves = Settings["autosaves"].b;
	bOnSave = true;
}

#if WITH_DEV_AUTOMATION_TESTS
void FBlendityProjectSync::ReferenceSaveTest(UPackage* Package, uint32 Flags, bool bSuccess)
{
	FObjectSaveContextData Data;
	Data.SaveFlags = Flags;
	Data.bUpdatingLoadedPath = true;
	Data.bSaveSucceeded = bSuccess;
	if (SavedReferences) SavedReferences->OnSave(FString(), Package, FObjectPostSaveContext(Data));
}

int32 FBlendityProjectSync::ReferenceVisits() const
{
	return SavedReferences ? SavedReferences->Visits : 0;
}
#endif

void FBlendityProjectSync::ConfirmReferences(uint64 Ticket)
{
	if (!Ticket || Ticket != ReferenceTransfer.request || !ReferenceTransfer.next ||
		!ReferenceTransfer.document.empty() || !SavedReferences) return;
	ReferenceTransfer.next = 0; // A duplicate acknowledgement cannot re-arm a notification.
	auto& Cache = *SavedReferences;
	for (const auto& Item : Cache.Offered) Cache.Accepted.Add(Item.Key, Item.Value);
	Cache.Offered.Reset();
	Cache.bNotify = !Cache.bAnnounced && Cache.Pending();
}

void FBlendityProjectSync::NotifyReferences(FBlendityLinkApplier& Link)
{
	if (!SavedReferences || !SavedReferences->bNotify || !SavedReferences->bStarted ||
		!Link.IsCurrent() ||
		SavedReferences->Map != Link.Destination->GetOutermost()->GetFName()) return;
	SavedReferences->bNotify = false;
	// A new save can wake a channel whose previous receipt was lost. If
	// the old page is still in flight its acknowledgement rechecks Pending.
	if (SavedReferences->Pending())
	{
		SavedReferences->bAnnounced = true;
		Link.Outbound += "{\"t\":\"saved1549\"}\n";
	}
}

void FBlendityProjectSync::ReferencePoll(FBlendityLinkApplier& Link, const FJson& Poll)
{
	FString Reason;
	std::string Pair;
	if (bRestart || Link.ProjectSync.Get() != this || (bOnSave ? !Link.IsCurrent() : !Link.CanWrite(Reason)) ||
		!Link.ReadRefreshPair(Pair) || Pair != State.pair ||
		(!bOnSave && !FPackageName::DoesPackageExist(Link.Destination->GetOutermost()->GetName())))
	{
		// CanWrite also pauses while the level is dirty. Keep native Delete
		// events until save, but never carry them into another destination.
		if (bRestart || Link.ProjectSync.Get() != this || !Link.IsCurrent()) ReferenceDeletes.Reset();
		ReferenceTransfer = {};
		return;
	}
	// Leave room for one grant without starving acknowledgements or edit traffic.
	if (Link.Outbound.size() > 16384) return;
	auto Capture = [&](blendity_link::project126::ReferenceDocument& Snapshot)
	{
		ULevel* Level = Link.GetWorld()->GetCurrentLevel();
		if (bOnSave)
		{
			if (!SavedReferences || SavedReferences->Pair != Pair || SavedReferences->Level.Get() != Level ||
				SavedReferences->Map != Level->GetOutermost()->GetFName()) return false;
			SavedReferences->Fill(Snapshot);
			return true;
		}
		const auto SessionId = Link.GetSession()["session"].str;
		if (!Level || !GEngine || SessionId.empty()) return false;
		if (!ReferenceDeletes || ReferenceDeletes->Level.Get() != Level ||
			ReferenceDeletes->Pair != Pair || ReferenceDeletes->Session != SessionId)
			ReferenceDeletes = MakeShared<FBlendityReferenceDeletes>(Level, Pair, SessionId);
		const bool bRead = BlendityReferences::Walk(Link, [&](const FString& Row)
		{
			const FTCHARToUTF8 Utf8(*Row);
			Snapshot.add(Utf8.Get(), Utf8.Length());
			return true;
		}, ReferenceDeletes.Get());
		if (bRead) ReferenceDeletes->Append(Snapshot);
		return bRead;
	};
	auto Encode = [](const char* Bytes, size_t Length)
	{
		const FString Encoded = FBase64::Encode(reinterpret_cast<const uint8*>(Bytes), uint32(Length));
		return std::string(TCHAR_TO_UTF8(*Encoded));
	};
	Link.Outbound += ReferenceTransfer.reply(State, Link.GetSession(), Poll, Capture, Encode);
}
