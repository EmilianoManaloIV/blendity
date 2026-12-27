// SPDX-License-Identifier: GPL-2.0-or-later
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Tests/AutomationCommon.h"
#include "Misc/ScopeExit.h"
#include "BlendityLinkClient.h"
#include "BlendityVolumeGroup.h"
#include "EngineUtils.h"
#include "Editor.h"
#if __has_include("HubVolumeHandler.h")
#include "HubVolumeHandler.h"
#define HUB_HAS_VOLUME_HANDLER 1
#else
#define HUB_HAS_VOLUME_HANDLER 0
#endif
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "PhysicsEngine/BodySetup.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"

// The receiver builds collision on its static mesh actors. Share their mesh
// (including BodySetup), without moving editor actors or creating a second
// controller for the empty Walker object. Copy every linked colliding mesh.
static bool CopyWalkCollision(UWorld* EditorWorld, UWorld* Game)
{
    int32 Count = 0;
    for (TActorIterator<AStaticMeshActor> Actor(EditorWorld); Actor; ++Actor) {
        if (!Actor->ActorHasTag(TEXT("BlendityLiveLink")) || !Actor->GetActorEnableCollision()) continue;
        auto* Source = Actor->GetStaticMeshComponent();
        if (!Source->IsQueryCollisionEnabled()) continue;
        const auto Failed = [&]() {
            UE_LOG(LogTemp, Error, TEXT("Walk collision setup failed for %s (%s)"),
                   *Actor->GetActorLabel(), *Actor->GetName());
            return false;
        };
        if (!Source->GetStaticMesh() || !Source->IsRegistered()) return Failed();

        auto* Owner = Game->SpawnActor<AActor>();
        if (!Owner) return Failed();
        auto* Copy = NewObject<UStaticMeshComponent>(Owner);
        Owner->SetRootComponent(Copy);
        Copy->SetWorldTransform(Source->GetComponentTransform());
        if (!Copy->SetStaticMesh(Source->GetStaticMesh())) return Failed();
        Copy->SetCollisionObjectType(Source->GetCollisionObjectType());
        Copy->SetCollisionResponseToChannels(Source->GetCollisionResponseToChannels());
        Copy->SetCollisionEnabled(Source->GetCollisionEnabled());
        Copy->CanCharacterStepUpOn = Source->CanCharacterStepUpOn;
        Copy->RegisterComponent();
        if (!Copy->IsRegistered() || !Copy->IsPhysicsStateCreated()) return Failed();
        ++Count;
    }
    if (!Count) UE_LOG(LogTemp, Error, TEXT("No linked query collision for stair walks"));
    return Count > 0;
}

static bool WalkPath(FTestWorldWrapper& Game, const TArray<FVector>& Path, int32 Index,
                     FString& Samples, int32& Ticks)
{
    if (Path.IsEmpty()) return false;
    FActorSpawnParameters Params;
    Params.ObjectFlags = RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Start = Path[0] + FVector(0,0,100);
    auto* Body = Game.GetTestWorld()->SpawnActor<ACharacter>(Start, FRotator::ZeroRotator, Params);
    if (!Body) return false;
    ON_SCOPE_EXIT { if (IsValid(Body)) Body->Destroy(); };
    Body->GetCapsuleComponent()->SetCapsuleSize(18, 85);
    auto* Motor = Body->GetCharacterMovement();
    Motor->bRunPhysicsWithNoController = true;
    Motor->MaxStepHeight = 26;
    Motor->MaxWalkSpeed = 180;
    Motor->SetMovementMode(MOVE_Walking);
    bool Moved = false;
    for (const auto& Goal : Path) {
        bool Reached = false;
        for (int32 T = 0; T < 60; ++T) {
            FVector Delta = Goal - Body->GetActorLocation();
            Delta.Z = 0;
            Body->AddMovementInput(Delta.GetSafeNormal(), 1.f, true);
            if (!Game.TickTestWorld(1.f/60.f) || !IsValid(Body)) return false;
            const FVector Feet = Body->GetActorLocation() - FVector(0,0,85);
            Samples += FString::Printf(TEXT("%d %d %s\n"), Index, ++Ticks, *Feet.ToString());
            Moved |= FVector::Dist2D(Feet, Start) > 4.5;
            if (Motor->IsMovingOnGround() && Motor->CurrentFloor.IsWalkableFloor() &&
                FVector::Dist2D(Feet,Goal)<4.5 && FMath::Abs(Feet.Z-Goal.Z)<27.) {
                Reached = true;
                break;
            }
        }
        if (!Reached) return false;
    }
    return Moved;
}

static bool WalkFlat(FTestWorldWrapper& Game, const FString& Folder)
{
    auto* Floor = Game.GetTestWorld()->SpawnActor<AActor>();
    if (!Floor) return false;
    ON_SCOPE_EXIT { Floor->Destroy(); };
    auto* Box = NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Box);
    Box->InitBoxExtent(FVector(200,100,10));
    Box->SetWorldLocation(FVector(0,0,-10));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->RegisterComponent();
    const TArray<FVector> Flat{FVector(-60,0,0), FVector(60,0,0)};
    FString Samples;
    int32 Ticks = 0;
    const bool Passed = WalkPath(Game, Flat, -1, Samples, Ticks);
    Samples += Passed ? TEXT("PASS\n") : TEXT("FAIL\n");
    return FFileHelper::SaveStringToFile(Samples, *(Folder / TEXT("unreal-flat.txt")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && Passed;
}

static void ProbeWalks(UWorld* World, const FString& Folder, const TArray<FString>& Rows)
{
    // First eight traces are the four stairs in both directions at 60 Hz.
    TArray<FVector> Paths[8];
    for (const auto& Row : Rows) {
        TArray<FString> V;
        if (Row.ParseIntoArrayWS(V) != 4) continue;
        const int32 Index = FCString::Atoi(*V[0]);
        if (Index < 0 || Index >= 8) continue;
        Paths[Index].Emplace(FCString::Atod(*V[3])*100., FCString::Atod(*V[1])*100.,
                             FCString::Atod(*V[2])*100.);
    }
    // A test world starts a game mode and advances Unreal's frame counter
    // between synchronous ticks. Its destructor ends play and restores it.
    FTestWorldWrapper Game;
    const bool Ready = Game.CreateTestWorld(EWorldType::Game) && Game.BeginPlayInTestWorld() &&
        Game.GetTestWorld()->HasBegunPlay() && WalkFlat(Game, Folder) &&
        CopyWalkCollision(World, Game.GetTestWorld());
    if (!Ready) {
        TArray<FString> Errors;
        Game.AppendErrorMessages(Errors);
        UE_LOG(LogTemp, Error, TEXT("Walk setup failed (begun play: %d). Check unreal-flat.txt and collision logs. %s"),
               Game.GetTestWorld() && Game.GetTestWorld()->HasBegunPlay() ? 1 : 0,
               *FString::Join(Errors, TEXT(" | ")));
    }
    FString Results = TEXT("[");
    FString Samples;
    for (int32 I = 0; I < 8; ++I) {
        int32 Ticks = 0;
        const bool Reached = Ready && WalkPath(Game, Paths[I], I, Samples, Ticks);
        Results += FString::Printf(TEXT("%s{\"stair\":%d,\"direction\":\"%s\",\"method\":\"controller\",\"ticks\":%d,\"reached\":%s}"),
            I ? TEXT(",") : TEXT(""), 1+I/2, I%2 ? TEXT("down") : TEXT("up"), Ticks,
            Reached ? TEXT("true") : TEXT("false"));
    }
    FFileHelper::SaveStringToFile(Results + TEXT("]"), *(Folder / TEXT("unreal-walks.json")),
                                 FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    FFileHelper::SaveStringToFile(Samples, *(Folder / TEXT("unreal-track.txt")));
}

namespace HubVolumes
{
static void Save(const FString& Folder, const TCHAR* Name, const FString& Data)
{
    FFileHelper::SaveStringToFile(Data, *(Folder / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

#if HUB_HAS_VOLUME_HANDLER
// The editor has no begun-play actors during the wire sync. Watch its
// existing actors and the ones created by BakeVolumes, without pinning them.
struct FEditorWindow
{
    FString Lines;
    TWeakObjectPtr<UWorld> Watched;
    FDelegateHandle Spawn;
    TArray<TStrongObjectPtr<UHubVolumeHandler>> Sinks;

    void Attach(AActor* Actor)
    {
        auto* Group = Cast<ABlendityVolumeGroup>(Actor);
        if (!Group || Group->HasAnyFlags(RF_Transient)) return;
        auto* Sink = NewObject<UHubVolumeHandler>();
        Sinks.Emplace(Sink);
        Sink->bEditorWindow = true;
        Sink->Journal = &Lines;
        Sink->Listen(Group);
        Lines += FString::Printf(TEXT("editor-attach %s %d\n"), *Group->GetName(), int32(Sink->Listening()));
    }

    void Start(UWorld* World, int32 Generation, int32 Port)
    {
        Watched = World;
        Spawn = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateRaw(this, &FEditorWindow::Attach));
        Lines = FString::Printf(TEXT("editor-start %d %d %d\n"), Generation, Port, int32(Spawn.IsValid()));
        for (TActorIterator<ABlendityVolumeGroup> It(World); It; ++It) Attach(*It);
        Lines += TEXT("editor-connect\n");
    }

    FString Finish(int32 Messages)
    {
        if (!Spawn.IsValid()) return {};
        if (Watched.IsValid()) Watched->RemoveOnActorSpawnedHandler(Spawn);
        Spawn.Reset();
        for (auto& Sink : Sinks) {
            auto* Group = Sink->Source.Get();
            Lines += FString::Printf(TEXT("editor-detach %s %s %d\n"), *GetNameSafe(Group),
                Group ? *Group->GroupId : TEXT("-"), int32(Sink->Listening()));
            Sink->Detach();
        }
        Lines += FString::Printf(TEXT("editor-end %d %d\n"), Messages, Sinks.Num());
        Sinks.Reset();
        return MoveTemp(Lines);
    }
};
static FEditorWindow EditorWindow;
static void CopySnapshot(ABlendityVolumeGroup* G, const ABlendityVolumeGroup* Snapshot)
{
    G->GroupId = Snapshot->GroupId;
    G->Members = Snapshot->Members;
    for (auto& M : G->Members) M.SourceActor = nullptr;
    G->Effects = Snapshot->Effects;
    G->bEnabled = Snapshot->bEnabled;
    G->bActors = Snapshot->bActors;
    G->bCameras = Snapshot->bCameras;
    G->bListeners = Snapshot->bListeners;
    G->Mask = Snapshot->Mask;
    G->Priority = Snapshot->Priority;
    G->Distance = Snapshot->Distance;
    G->Transition = Snapshot->Transition;
    G->Weight = Snapshot->Weight;
    G->bRequirePinnedBindings = true;
}

// A separate begun-play world follows the actual editor bakes. Its listener
// subscribes before ConnectTo. No volume is invented before the first bake.
struct FGameplayWindow
{
    FString Log;
    TStrongObjectPtr<UHubVolumeHandler> Sink;
    TWeakObjectPtr<UBoxComponent> Pawn;
    FDelegateHandle Subscription;
    FTestWorldWrapper Game;
    TArray<FBlendityPinnedEffect> Pins;
    int32 Frame = 0;
    bool Healthy = true;
    int32 WireGeneration = 0;
    std::string AlarmState;
    int32 InitialPort = 0;
    TWeakObjectPtr<AActor> LastSpawn;

    void Spawned(AActor* Actor)
    {
        LastSpawn = Actor;
        if (auto* G = Cast<ABlendityVolumeGroup>(Actor)) {
            if (G->HasActorBegunPlay() || Sink->Source.IsValid()) Healthy = false;
            Sink->Listen(G);
        }
    }

    bool Start()
    {
        if (!Game.CreateTestWorld(EWorldType::Game) || !Game.BeginPlayInTestWorld()) return false;
        auto* World = Game.GetTestWorld();
        if (!World->HasBegunPlay()) return false;
        Sink.Reset(NewObject<UHubVolumeHandler>());
        Sink->Journal = &Log;
        Sink->bSyncWindow = true;
        // UE 5.8 normally delays OnActorSpawned until FinishSpawning.
        Subscription = World->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateRaw(this, &FGameplayWindow::Spawned));
        auto* Owner = World->SpawnActor<AActor>();
        if (!Owner) return false;
        auto* Box = NewObject<UBoxComponent>(Owner);
        Owner->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(10));
        Box->SetCollisionObjectType(ECC_Pawn);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Overlap);
        Box->SetGenerateOverlapEvents(true);
        Box->SetWorldLocation(FVector(0,-2000,100));
        Box->RegisterComponent();
        Pawn = Box;
        return Subscription.IsValid() && Box->IsPhysicsStateCreated();
    }

    // Slate can deliver several messages in one frame. The tick task
    // manager must see a distinct counter for every advancement of this
    // world, including the pump and the intervening positive controls.
    uint64 RuntimeFrame = 0;
    bool Advance()
    {
        RuntimeFrame = FMath::Max(RuntimeFrame, GFrameCounter) + 1;
        TGuardValue<uint64> Preserve(GFrameCounter, RuntimeFrame);
        if (!Game.TickTestWorld(1.f/60.f)) return false;
        if (!Sink->Source.IsValid()) return WireGeneration == 1 && AlarmState.empty();
        auto* Group = Cast<AHubGameplayGroup>(Sink->Source.Get());
        return Group && Group->CompletedFrame == RuntimeFrame;
    }

    void Tick()
    {
        if (!Healthy) return;
        Sink->Frame = ++Frame;
        Healthy = Advance() && Game.GetTestWorld()->HasBegunPlay() &&
            Pawn.IsValid() && Pawn->IsPhysicsStateCreated() && Subscription.IsValid();
    }

    void Mark(const TCHAR* What, int32 Generation, int32 Value)
    {
        if (!Healthy || !Subscription.IsValid()) return;
        Log += FString::Printf(TEXT("game-%s %d %d %d %u %u %d\n"), What, Generation, Value, Frame,
            Game.GetTestWorld()->GetUniqueID(), Sink->GetUniqueID(), int32(Sink->Listening()));
    }

    // Exercise the actual pre-spawn subscription while no alarm exists.
    // A handle alone stays valid even if its delegate was removed.
    bool Watch(int32 Count)
    {
        if (!Healthy || !Subscription.IsValid() || !Pawn.IsValid()) return false;
        auto* World = Game.GetTestWorld();
        if (!Pawn->IsPhysicsStateCreated() || !World->HasBegunPlay() ||
            Sink->Source.IsValid() || !AlarmState.empty()) return false;
        LastSpawn.Reset();
        auto* Witness = World->SpawnActor<AActor>();
        if (!Witness || LastSpawn.Get() != Witness || !Witness->Destroy() || !Advance()) return false;
        TActorIterator<ABlendityVolumeGroup> Existing(World);
        if (Existing || !Healthy || Sink->Source.IsValid() || !Pawn.IsValid()) return false;
        Log += FString::Printf(TEXT("game-watch %d %d %d %u %u %llu %s\n"),
            WireGeneration, Count, InitialPort, World->GetUniqueID(), Sink->GetUniqueID(),
            (unsigned long long)RuntimeFrame, *Pawn->GetOwner()->GetName());
        return true;
    }

    // Called synchronously by the disposable client after each native
    // application, before the stream can yield the next message. The first
    // VG1 alarm is activated here, never reconstructed from the final bake.
    bool Receive(const blendity_link::vg1::Receiver& Volumes, int32 Count, bool SyncEnd,
        TFunctionRef<bool(const blendity_link::Json&, TArray<FBlendityVolumeMember>&)> Resolve)
    {
        auto* Current = Sink->Source.Get();
        const auto Alarm = Volumes.groups.find("101");
        if (WireGeneration == 2) {
            // The all-disabled reconnect must retain the monitored retired
            // receiver. An active or partial update is not a quiet window.
            if (!Current || Current->GroupId != TEXT("200") || Current->bEnabled ||
                !Current->Effects.IsEmpty() || !Current->Members.IsEmpty() ||
                !Volumes.groups.empty() || Volumes.has_pending()) return false;
        } else if (Alarm != Volumes.groups.end()) {
            const auto& J = Alarm->second;
            if (Volumes.conflicts().count("101") || !J["enabled"].b || J["effects"].arr.size() != 1)
                return false;
            TArray<FBlendityVolumeMember> Members;
            if (!Resolve(J, Members)) return false;
            const auto& E = J["effects"].arr.front();
            const bool Mixed = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_CASE")) == TEXT("mixed");
            if (E["id"].str != (Mixed ? "42" : "43") || E["key"].str != "alarm" ||
                E["purpose"].str != "trigger" || E["version"].num != 1) return false;
            const auto State = blendity_link::vg1::encode(J);
            if (Current) {
                // A second changing alarm during initial sync needs a separate
                // lifecycle. Never silently overwrite a live receiver.
                if (AlarmState != State || Members.Num() != Current->Members.Num()) return false;
                for (int32 I = 0; I < Members.Num(); ++I) {
                    const auto& A = Members[I];
                    const auto& B = Current->Members[I];
                    if (!A.Local.Equals(B.Local) || !A.Half.Equals(B.Half) || A.Half.GetMin() <= 0) return false;
                }
            } else {
                AlarmState = State;
                Current = Game.GetTestWorld()->SpawnActorDeferred<ABlendityVolumeGroup>(
                    AHubGameplayGroup::StaticClass(), FTransform::Identity);
                if (!Current || Sink->Source.Get() != Current || !Sink->Listening() || Current->HasActorBegunPlay())
                    return false;
                Current->GroupId = TEXT("101");
                Sink->GroupId = Current->GroupId;
                Current->Members = MoveTemp(Members);
                Current->bActors = J["actors"].b;
                Current->bCameras = J["cameras"].b;
                Current->bListeners = J["listeners"].b;
                Current->Mask = int32(uint32(J["mask"].num));
                Current->Priority = int32(J["priority"].num);
                Current->Weight = float(J["weight"].num);
                Current->Distance = float(J["distance"].num);
                Current->Transition = float(J["transition"].num);
                Current->bRequirePinnedBindings = true;
                auto& Effect = Current->Effects.AddDefaulted_GetRef();
                Effect.ProfileId = UTF8_TO_TCHAR(E["id"].str.c_str());
                Effect.Key = UTF8_TO_TCHAR(E["key"].str.c_str());
                Effect.Purpose = UTF8_TO_TCHAR(E["purpose"].str.c_str());
                const auto Fields = blendity_link::vg1::encode(E["fields"]);
                Effect.FieldsJson = UTF8_TO_TCHAR(Fields.c_str());
                if (Pins.IsEmpty()) {
                    if (!Current->PinEffect(Effect.ProfileId)) return false;
                    Pins = Current->PinnedEffects;
                } else Current->PinnedEffects = Pins;
                Log += FString::Printf(TEXT("game-bind %d %d %u %u %s %s\n"), WireGeneration,
                    Count, Current->GetUniqueID(), Sink->GetUniqueID(), *Current->GroupId, *Effect.ProfileId);
                Current->FinishSpawning(FTransform::Identity);
                if (Current->Effects.Num() != 1 || !Current->IsEffectBound(Current->Effects[0])) return false;
            }
        } else if (Current || Volumes.has_pending() || Volumes.retired.count("101")) return false;
        if (!Current && !Watch(Count)) return false;
        if (Current && (!Current->HasActorBegunPlay() || !Sink->Listening())) return false;
        if (Current) {
            // Tick the real group between frames, including transient states.
            if (!Advance() || !Sink->Listening()) return false;
        }
        Log += FString::Printf(TEXT("game-wire %d %d %d %u %u %llu\n"), WireGeneration, Count,
            int32(SyncEnd), Current ? Current->GetUniqueID() : 0u, Sink->GetUniqueID(),
            (unsigned long long)(Current ? RuntimeFrame : 0));
        return Healthy;
    }

    bool Apply(UWorld* Editor, int32 Step, bool Mixed)
    {
        if (!Healthy) return false;
        const bool Gallery = Mixed || Step == 1;
        const FString Id = Gallery ? TEXT("101") : TEXT("200");
        const FString Profile = Mixed ? TEXT("42") : TEXT("43");
        ABlendityVolumeGroup* Snapshot = nullptr;
        for (TActorIterator<ABlendityVolumeGroup> It(Editor); It; ++It) {
            if (It->HasAnyFlags(RF_Transient) || It->GroupId != Id) continue;
            if (Snapshot) return false;
            Snapshot = *It;
        }
        if (!Snapshot) return false;
        auto* G = Sink->Source.Get();
        if (!G || !Sink->Listening()) return false;
        if (WireGeneration) {
            // Exercise the very same receiver that processed the wire.
            if (G->GroupId != Id || G->bEnabled != Snapshot->bEnabled) return false;
            WireGeneration = 0;
        } else {
            if (!G->Destroy()) return false;
            G = Game.GetTestWorld()->SpawnActorDeferred<ABlendityVolumeGroup>(
                AHubGameplayGroup::StaticClass(), FTransform::Identity);
            if (!G || Sink->Source.Get() != G || !Sink->Listening() || G->HasActorBegunPlay()) return false;
            CopySnapshot(G, Snapshot);
            Sink->GroupId = Id;
            if (G->bEnabled) {
                if (G->Effects.Num() != 1 || G->Effects[0].ProfileId != Profile ||
                    G->Effects[0].Key != TEXT("alarm") || G->Effects[0].Purpose != TEXT("trigger")) return false;
                if (Step == 2) {
                    if (!G->PinEffect(Profile)) return false;
                    Pins = G->PinnedEffects;
                } else G->PinnedEffects = Pins;
            } else if (!G->Effects.IsEmpty() || !G->Members.IsEmpty()) return false;
            G->FinishSpawning(FTransform::Identity);
        }
        if (!G->HasActorBegunPlay() || !Sink->Listening()) return false;
        Log += FString::Printf(TEXT("game-attach %d %d %u %u\n"), Step, Frame, G->GetUniqueID(), Sink->GetUniqueID());
        const bool Bound = G->bEnabled && G->IsEffectBound(G->Effects[0]);
        Tick();
        if (!Healthy) return false;
        Log += FString::Printf(TEXT("game-ready %d %s %d %d %s %d %s\n"), Step, *Id,
            int32(G->bEnabled), int32(Bound), Bound ? *Profile : TEXT("-"), Frame, *Pawn->GetOwner()->GetName());
        if (!Healthy || !Sink->Listening() || G->bEnabled != Bound) return false;
        if (!Bound) return true;

        const auto* Member = G->Members.FindByPredicate([&](const FBlendityVolumeMember& M) {
            return M.bEnabled && M.OwnerId == (Gallery ? TEXT("10") : TEXT("20")) &&
                M.PartId == (Gallery ? TEXT("2") : TEXT("1"));
        });
        if (!Member) return false;
        Log += FString::Printf(TEXT("game-site %s %s %s\n"), *Member->OwnerId, *Member->PartId,
            *Member->Local.GetLocation().ToString());
        // Positive control is outside the measured sync interval.
        TGuardValue<bool> Control(Sink->bControl, true);
        for (const FVector& Point : {Member->Local.GetLocation(), FVector(0,-2000,100)}) {
            Pawn->SetWorldLocation(Point);
            for (int32 I = 0; I < 3; ++I) {
                Tick();
                if (!Healthy || !Pawn->GetComponentLocation().Equals(Point, 0.1)) return false;
            }
        }
        return Sink->Listening();
    }
};

static TUniquePtr<FGameplayWindow> Gameplay;

static void StopGameplay()
{
    // EndPlayInTestWorld restores its original global counter. This world
    // spans Slate frames, so preserve the editor's current counter instead.
    TGuardValue<uint64> Preserve(GFrameCounter, GFrameCounter);
    if (Gameplay && Gameplay->Subscription.IsValid())
        Gameplay->Game.GetTestWorld()->RemoveOnActorPreSpawnInitialization(Gameplay->Subscription);
    Gameplay.Reset();
}

static FAutoConsoleCommand AbortWindow(TEXT("Blendity.EndHubListeners"), TEXT("Release aborted probe listeners"),
    FConsoleCommandDelegate::CreateLambda([] { EditorWindow.Finish(0); StopGameplay(); }));

static bool Play(UWorld* EditorWorld, const FString& Case, int32 Step, FString& Log)
{
    // Only the initial disposable fixture is approved. Carry its exact pins
    // into the changed-profile window, never approve edits on receipt.
    static TMap<FString, TArray<FBlendityPinnedEffect>> Pins;
    TArray<TStrongObjectPtr<UHubVolumeHandler>> Listeners;
    FTestWorldWrapper Game;
    if (!Game.CreateTestWorld(EWorldType::Game)) return false;
    UWorld* World = Game.GetTestWorld();
    TArray<ABlendityVolumeGroup*> Groups;
    for (TActorIterator<ABlendityVolumeGroup> It(EditorWorld); It; ++It) {
        if (It->HasAnyFlags(RF_Transient)) continue;
        auto* G = World->SpawnActor<ABlendityVolumeGroup>();
        if (!G) return false;
        Groups.Add(G);
        CopySnapshot(G, *It);
        auto* Sink = NewObject<UHubVolumeHandler>();
        Listeners.Emplace(Sink);
        Sink->Journal = &Log;
        Sink->Listen(G);
    }
    if (!Game.BeginPlayInTestWorld() || !World->HasBegunPlay()) return false;
    Log += FString::Printf(TEXT("begin %d\n"), Groups.Num());
    for (auto* G : Groups) {
        for (const auto& E : G->Effects) {
            const bool Missing = G->IsEffectBound(E);
            const bool Gallery = Case == TEXT("controls") && Step == 1;
            const bool Sites = Case == TEXT("controls") && Step == 2;
            const bool Effects = Case == TEXT("effects") && Step == 1;
            const bool Hall = G->GroupId == TEXT("100") && E.ProfileId == TEXT("42") &&
                              E.Purpose == TEXT("post_processing") && E.Key == TEXT("hall");
            const bool Alarm = E.ProfileId == TEXT("43") && E.Purpose == TEXT("trigger") && E.Key == TEXT("alarm");
            const bool Local = (Gallery && (Hall || (G->GroupId == TEXT("101") && Alarm))) ||
                (Sites && G->GroupId == TEXT("200") && Alarm) ||
                (Effects && (Hall || (G->GroupId == TEXT("100") &&
                    ((E.ProfileId == TEXT("44") && E.Purpose == TEXT("environment") && E.Key == TEXT("rain")) ||
                     (E.ProfileId == TEXT("45") && E.Purpose == TEXT("navigation") && E.Key == TEXT("blocked")))) ||
                    (G->GroupId == TEXT("102") && E.ProfileId == TEXT("46") &&
                     E.Purpose == TEXT("water") && E.Key == TEXT("pool"))));
            if (Local) {
                if (G->PinEffect(E.ProfileId)) Pins.Add(G->GroupId, G->PinnedEffects);
            } else if (!Gallery && !Sites && !Effects) {
                G->PinnedEffects = Pins.FindRef(G->GroupId);
            }
            Log += FString::Printf(TEXT("binding %s %s %d %d\n"), *G->GroupId, *E.ProfileId,
                                   int32(Missing), int32(G->IsEffectBound(E)));
        }
    }
    for (auto& Sink : Listeners) {
        auto* G = Sink->Source.Get();
        if (!G || G->GroupId != TEXT("200")) continue;
        const bool Site = G->Members.Num() == 1 && G->Members[0].OwnerId == TEXT("20") &&
            G->Members[0].PartId == TEXT("1") && G->Members[0].bEnabled;
        Log += FString::Printf(TEXT("alarm %d %d %d %d %d\n"), int32(G->bEnabled),
            G->Members.Num(), G->Effects.Num(), int32(Site), int32(Sink->Listening()));
    }
    auto* Body = World->SpawnActor<AActor>();
    if (!Body) return false;
    auto* Box = NewObject<UBoxComponent>(Body);
    Body->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(10));
    Box->SetCollisionObjectType(ECC_Pawn);
    Box->SetCollisionResponseToAllChannels(ECR_Overlap);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetGenerateOverlapEvents(true);
    const FVector Out(0,-2000,100);
    Box->SetWorldLocation(Out);
    Box->RegisterComponent();
    if (!Box->IsRegistered() || !Box->IsPhysicsStateCreated()) return false;
    UCameraComponent* Camera = nullptr;
    APlayerController* PC = nullptr;
    if (Case == TEXT("effects") || (Case == TEXT("controls") && Step == 1)) {
        Camera = NewObject<UCameraComponent>(Body);
        Camera->SetupAttachment(Box);
        Camera->SetPostProcessBlendWeight(0);
        Camera->RegisterComponent();
        for (auto& Sink : Listeners) Sink->Camera = Camera;
        PC = World->SpawnActor<APlayerController>();
        if (PC) PC->SetViewTarget(Body);
    }
    TArray<FVector> Route{Out, FVector(0,0,100), FVector(0,0,100), Out};
    if (Case == TEXT("effects"))
        Route.Append({FVector(0,1000,100), FVector(0,1150,100), FVector(0,1300,100), Out});
    if (Case == TEXT("controls"))
        Route.Append({FVector(0,500,100), Out, FVector(0,1000,100), Out});
    if (Case == TEXT("effects") && Step == 1) Route.Add(FVector(0,0,100));
    int32 Frame = 0;
    for (const FVector& Point : Route) {
        if (Camera && Step == 1 && Frame == 24) {
            for (auto* G : Groups)
                if (G->GroupId == TEXT("100"))
                    Log += FString::Printf(TEXT("unpin %d\n"), int32(G->UnpinEffect(TEXT("42"))));
        }
        Box->SetWorldLocation(Point);
        for (int32 I = 0; I < 3; ++I) {
            ++Frame;
            for (auto& Sink : Listeners) Sink->Frame = Frame;
            if (!Game.TickTestWorld(1.f/60.f) || !Body->GetActorLocation().Equals(Point, 0.1)) return false;
            Log += FString::Printf(TEXT("target %d %s %s\n"), Frame, *Body->GetName(), *Body->GetActorLocation().ToString());
            if (PC && PC->IsLocalController() && PC->PlayerCameraManager && PC->GetViewTarget() == Body) {
                const FVector View = PC->PlayerCameraManager->GetCameraLocation();
                Log += FString::Printf(TEXT("camera %d %.8f %d %s\n"), Frame, Camera->PostProcessBlendWeight,
                    int32(View.Equals(Point, 0.1) && Camera->IsActive()), *View.ToString());
            }
        }
    }
    for (auto& Sink : Listeners)
        if (Sink->GroupId == TEXT("200"))
            Log += FString::Printf(TEXT("alarm-end %d\n"), int32(Sink->Listening()));
    Log += TEXT("local-unload\n");
    for (auto* G : Groups) {
        G->SetCellLoaded(false);
        G->Destroy();
    }
    return true;
}

static UBoxComponent* LocalBox(AActor* Owner, const FVector& Center, const FVector& Half)
{
    auto* Box = NewObject<UBoxComponent>(Owner, TEXT("HubLocalBox"), RF_Transactional);
    Owner->AddInstanceComponent(Box);
    if (Owner->GetRootComponent()) Box->SetupAttachment(Owner->GetRootComponent());
    else Owner->SetRootComponent(Box);
    Box->SetMobility(EComponentMobility::Static);
    Box->SetRelativeLocation(Center);
    Box->SetBoxExtent(Half);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->ComponentTags.Add(FName(*FGuid::NewGuid().ToString(EGuidFormats::Digits)));
    Box->RegisterComponent();
    Owner->MarkPackageDirty();
    return Box;
}

static FString WallTransform(const FTransform& Transform)
{
    const FVector P = Transform.GetTranslation(), S = Transform.GetScale3D();
    const FRotator R = Transform.Rotator();
    return FString::Printf(TEXT("%.9f %.9f %.9f %.9f %.9f %.9f %.9f %.9f %.9f"),
        P.X, P.Y, P.Z, R.Pitch, R.Yaw, R.Roll, S.X, S.Y, S.Z);
}

static void Wall(UWorld* World, FBlendityLinkClient& Client, int32 Step, FString& Log)
{
    if (Step == 1 || Step == 3) {
        auto* Preview = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(10));
        if (Preview && Preview->HasAnyFlags(RF_Transient)) {
            auto Action = FBlendityLinkApplier::Actions().FindRef(Step == 1 ? TEXT("Copy selected mesh") : TEXT("Refresh saved mesh"));
            FString Args = FString::Printf(TEXT("Blendity.Mesh.Copy /Game/Hub v1/hub/asset/wall %d wall%d generate classic"), Step, Step);
            for (int32 I = 0; I < Preview->GetStaticMeshComponent()->GetNumMaterials(); ++I)
                Args += TEXT(" /Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
            GEditor->SelectNone(false, true);
            GEditor->SelectActor(Preview, true, false);
            GEditor->Exec(World, *Args);
            Log += TEXT("copy ") + (Action ? Client.RunAction(Action) : FString(TEXT("Action refused. Missing mesh action."))) + TEXT("\n");
            GEditor->SelectNone(false, true);
        }
    }
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It) {
        if (!It->ActorHasTag(TEXT("BlendityId:10"))) continue;
        const bool Live = It->HasAnyFlags(RF_Transient);
        auto* Mesh = It->GetStaticMeshComponent();
        const TCHAR* Kind = Live ? TEXT("preview") : TEXT("saved");
        Log += FString::Printf(TEXT("owner %s %s %s %d %d %s\n"), Kind, *It->GetName(),
            *GetPathNameSafe(Mesh->GetStaticMesh().Get()), int32(Mesh->GetCollisionEnabled()),
            int32(Mesh->GetCollisionResponseToChannel(ECC_Pawn)), *WallTransform(Mesh->GetComponentTransform()));
        if (auto* Body = Mesh->GetBodySetup()) {
            for (const auto& B : Body->AggGeom.BoxElems)
                Log += FString::Printf(TEXT("box %s %s %.9f %.9f %.9f %.9f %.9f %.9f %.9f %.9f %.9f\n"), Kind,
                    *B.GetName().ToString(), B.Center.X, B.Center.Y, B.Center.Z, B.X, B.Y, B.Z,
                    double(B.Rotation.Pitch), double(B.Rotation.Yaw), double(B.Rotation.Roll));
        }
        if (Live) continue;
        auto* Asset = Mesh->GetStaticMesh().Get();
        if (Asset && Asset->IsAsset() && Mesh->GetBodySetup()) {
            const FString Stamp = Asset->GetPackage()->GetMetaData().GetValue(Asset, TEXT("BlendityStaticAssetV1"));
            const bool Root = It->GetRootComponent() == Mesh && Mesh->IsRegistered() &&
                Mesh->GetComponentTransform().Equals(FTransform::Identity, 0.000001) &&
                !Asset->GetPackage()->IsDirty();
            Log += FString::Printf(TEXT("saved-root %s %s %u %u %d %d %d %s\n"),
                *It->GetActorGuid().ToString(EGuidFormats::Digits), *Mesh->GetName(),
                It->GetUniqueID(), Mesh->GetUniqueID(), int32(Root),
                Mesh->GetBodySetup()->AggGeom.GetElementCount(), Asset->GetStaticMaterials().Num(), *Stamp);
        }
        if (Step == 1) LocalBox(*It, FVector(0,12.5,0), FVector(5));
        TInlineComponentArray<UBoxComponent*> Boxes;
        It->GetComponents(Boxes);
        for (auto* B : Boxes) {
            const bool Local = B->GetAttachParent() == Mesh && B->ComponentTags.Num() == 1 &&
                B->GetRelativeTransform().Equals(FTransform(FVector(0,12.5,0)), 0.000001) &&
                B->GetUnscaledBoxExtent().Equals(FVector(5), 0.000001) &&
                B->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics &&
                B->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
            Log += FString::Printf(TEXT("saved-local %u %d\n"), B->GetUniqueID(), int32(Local));
            Log += FString::Printf(TEXT("manual %s %s %.9f %d %s %.9f %.9f %.9f\n"), *B->GetName(),
                B->ComponentTags.Num() ? *B->ComponentTags[0].ToString() : TEXT("-"),
                B->GetRelativeLocation().Y, int32(B->IsRegistered()), *WallTransform(B->GetRelativeTransform()),
                B->GetUnscaledBoxExtent().X, B->GetUnscaledBoxExtent().Y, B->GetUnscaledBoxExtent().Z);
        }
    }
}

static bool Observe(UWorld* World, FBlendityLinkClient& Client, const FString& Folder, const FString& Early = FString())
{
    FString Request;
    if (!FFileHelper::LoadFileToString(Request, *(Folder / TEXT("ue-step")))) return false;
    const int32 Step = FCString::Atoi(*Request);
    const FString Case = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_CASE"));
    FString Log = FString::Printf(TEXT("step %d %s %d %d\n"), Step, *Case, int32(Client.HasSocket()), Client.Messages);
    Log += Early;
    if (Gameplay && (Case != TEXT("mixed") || Step == 1)) {
        if (!Gameplay->Apply(World, Step, Case == TEXT("mixed"))) Gameplay->Healthy = false;
        Gameplay->Mark(TEXT("seal"), Step, Client.Messages);
        Log += Gameplay->Log;
        Gameplay->Log.Reset();
        if (!Gameplay->Healthy) Log += TEXT("game-failed\n");
        if (Case == TEXT("mixed")) StopGameplay();
    }
    if (Case == TEXT("wall") || Case == TEXT("offline")) Wall(World, Client, Step, Log);
    if (Case == TEXT("mixed")) {
        if (Step == 1) {
            auto* Owner = World->SpawnActor<AActor>();
            if (!Owner) return false;
            Owner->Tags.Add(TEXT("HubIndependent"));
            LocalBox(Owner, FVector(0,3000,100), FVector(50,50,100));
        }
        FHitResult Hit;
        const bool Blocked = World->LineTraceSingleByChannel(Hit, FVector(-150,3000,100),
                                                             FVector(150,3000,100), ECC_Pawn);
        Log += FString::Printf(TEXT("mixed %d %s %s\n"), int32(Blocked && Hit.GetActor() &&
            Hit.GetActor()->ActorHasTag(TEXT("HubIndependent"))), *GetNameSafe(Hit.GetActor()), *Hit.ImpactPoint.ToString());
    }
    if (Case == TEXT("controls") && Step >= 2) {
        for (int32 Id = 20; Id <= 22; ++Id) {
            auto* Owner = Cast<AStaticMeshActor>(Client.GetApplier()->Alive(Id));
            if (!Owner) continue;
            auto* C = Owner->GetStaticMeshComponent();
            const FVector Site(0, (Id-20)*500, 100);
            auto* Setup = C->GetBodySetup();
            Log += FString::Printf(TEXT("shape %d %d %d %d %s\n"), Id, Setup ? int32(Setup->CollisionTraceFlag) : -1,
                Setup ? Setup->AggGeom.GetElementCount() : -1, int32(C->IsPhysicsStateCreated()),
                *C->GetComponentTransform().ToString());
            if (Setup) {
                for (const auto& Part : Setup->AggGeom.BoxElems)
                    Log += FString::Printf(TEXT("part %d %s %s\n"), Id, *Part.GetName().ToString(), *Part.Center.ToString());
            }
            FHitResult Hit;
            const bool Intersect = C->LineTraceComponent(Hit, Site-FVector(200,0,0), Site+FVector(200,0,0),
                                                         FCollisionQueryParams::DefaultQueryParam);
            Log += FString::Printf(TEXT("site %d %d %d %d %d %s %s\n"), Id, int32(Intersect),
                int32(C->IsQueryCollisionEnabled()), int32(C->GetCollisionResponseToChannel(ECC_Pawn)),
                int32(C->IsRegistered()), *C->GetPathName(), *Hit.ImpactPoint.ToString());
        }
    }
    for (TActorIterator<ABlendityVolumeGroup> It(World); It; ++It) {
        if (It->HasAnyFlags(RF_Transient)) continue;
        for (const auto& E : It->Effects)
            Log += FString::Printf(TEXT("profile %s %s %s %s %lld %s\n"), *It->GroupId, *E.ProfileId,
                *E.Purpose, *E.Key, (long long)E.Version, *E.FieldsJson);
    }
    if (Case == TEXT("controls") || Case == TEXT("effects") || Case == TEXT("legacy") ||
        (Case == TEXT("freight") && Step == 2)) {
        const bool Complete = Play(World, Case, Step, Log);
        Log += Complete ? TEXT("end\n") : TEXT("incomplete\n");
    }
    Save(Folder, TEXT("ue-native.txt"), Log);
    return true;
}
#else
static bool Observe(UWorld*, FBlendityLinkClient&, const FString&, const FString& = FString())
{
    UE_LOG(LogTemp, Error, TEXT("Supplement requested without staged handler"));
    return false;
}
#endif
} // namespace HubVolumes

#if HUB_HAS_VOLUME_HANDLER
void HubGameplayApplied(const blendity_link::vg1::Receiver& Volumes, int32 Count, bool SyncEnd,
    TFunctionRef<bool(const blendity_link::Json&, TArray<FBlendityVolumeMember>&)> Resolve)
{
    auto* Game = HubVolumes::Gameplay.Get();
    if (Game && Game->Healthy && Game->WireGeneration && !Game->Receive(Volumes, Count, SyncEnd, Resolve))
        Game->Healthy = false;
}
#endif

static FAutoConsoleCommand HubObserve(TEXT("Blendity.ObserveHub"),TEXT("Isolated handshake"),
 FConsoleCommandDelegate::CreateLambda([]{
  static FBlendityLinkClient Client;
  static bool bStarted = false;
  const FString Folder = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_FOLDER"));
  const FString File = Folder / TEXT("state-unreal.txt");
  if (Folder.IsEmpty()) return;
  Client.bAutoConnect = false;
  const bool Supplement = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_SUPPLEMENT")) == TEXT("1");
  UWorld* World=GEditor->GetEditorWorldContext().World();
  if (FPlatformMisc::GetEnvironmentVariable(TEXT("VG_OFFLINE")) == TEXT("1")) {
    if (Supplement && !Client.HasSocket() && FPlatformMisc::GetEnvironmentVariable(TEXT("VG_CASE")) == TEXT("offline"))
      HubVolumes::Observe(World, Client, Folder);
    return;
  }
  static int32 Generation = 1;
  static int32 ActivePort = 0;
  if (FPaths::FileExists(Folder / TEXT("done.txt"))) {
#if HUB_HAS_VOLUME_HANDLER
    HubVolumes::EditorWindow.Finish(Client.Messages);
    HubVolumes::StopGameplay();
#endif
    Client.Disconnect();
    return;
  }
  if(!bStarted) {
    FString Port;
    if(!FFileHelper::LoadFileToString(Port,*(Folder / (Generation == 1 ? TEXT("port.txt") : TEXT("port2.txt"))))) return;
#if HUB_HAS_VOLUME_HANDLER
    const FString Case = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_CASE"));
    if (Supplement && (Case == TEXT("controls") || Case == TEXT("mixed"))) {
        if (!HubVolumes::Gameplay) {
            HubVolumes::Gameplay = MakeUnique<HubVolumes::FGameplayWindow>();
            HubVolumes::Gameplay->Healthy = HubVolumes::Gameplay->Start();
        }
        HubVolumes::Gameplay->WireGeneration = Generation;
        if (Generation == 1) {
            HubVolumes::Gameplay->InitialPort = FCString::Atoi(*Port);
            HubVolumes::Gameplay->Healthy = HubVolumes::Gameplay->Watch(0);
        }
        HubVolumes::Gameplay->Mark(TEXT("open"), Generation, FCString::Atoi(*Port));
    }
    if (Supplement && (Case == TEXT("mixed") || Case == TEXT("freight") || Case == TEXT("controls") ||
        Case == TEXT("effects") || Case == TEXT("legacy") || Case == TEXT("wall")))
        HubVolumes::EditorWindow.Start(World, Generation, FCString::Atoi(*Port));
#endif
    if(!Client.ConnectTo(FCString::Atoi(*Port))) {
#if HUB_HAS_VOLUME_HANDLER
        HubVolumes::EditorWindow.Finish(0);
        HubVolumes::StopGameplay();
#endif
        return;
    }
    ActivePort = FCString::Atoi(*Port); bStarted=true;
  }
  if(FPaths::FileExists(Folder / TEXT("unreal-reconnect"))){
    Client.Disconnect();
    bStarted=false;
    return;
  }
  Client.Tick();
#if HUB_HAS_VOLUME_HANDLER
  if (HubVolumes::Gameplay) {
    HubVolumes::Gameplay->Tick();
    // Pending ConnectTo still exposes the previous socket's Messages.
    const bool Pending = Client.HasSocket() && !Client.IsConnected();
    HubVolumes::Gameplay->Mark(Pending ? TEXT("pending") : TEXT("pump"), Generation, Client.Messages);
  }
#endif
  if (Supplement && FPaths::FileExists(Folder / TEXT("ue-wait-close")) && !Client.HasSocket() &&
      Generation == 1 && Client.Status == TEXT("Blendity closed the connection")) {
    HubVolumes::Save(Folder, TEXT("ue-closed.txt"), FString::Printf(TEXT("%d %d %s"), Generation, ActivePort, *Client.Status));
#if HUB_HAS_VOLUME_HANDLER
    if (HubVolumes::Gameplay) HubVolumes::Gameplay->Mark(TEXT("closed"), Generation, ActivePort);
#endif
    bStarted = false;
    ++Generation;
    return;
  }
  if(!Client.IsConnected()) return;
  if(!FPaths::FileExists(Folder / TEXT("unreal-request"))) return;
  const FString Status=Client.BakeVolumes();
  if(!Status.EndsWith(TEXT(" volume groups baked or updated."))) {
    UE_LOG(LogTemp, Error, TEXT("Volume probe: %s"),*Status);
    return;
  }
  FString Early;
#if HUB_HAS_VOLUME_HANDLER
  Early = HubVolumes::EditorWindow.Finish(Client.Messages);
#endif
  const int32 Baked=FCString::Atoi(*Status);
  FString S=FString::Printf(TEXT("%d %d\n"),Client.Messages,Baked);

  for(TActorIterator<ABlendityVolumeGroup> A(World);A;++A){
    if(A->HasAnyFlags(RF_Transient)) continue;
    S+=FString::Printf(TEXT("group %s %d %d %d\n"),*A->GroupId,int32(A->bEnabled),A->OnEnter.IsBound()?1:0,A->LocalBindings.Num());
    S+=FString::Printf(TEXT("label %s %d %s\n"),*A->GroupId,A->Priority,*A->GetActorLabel());
    for(const auto& E:A->Effects){
      S+=FString::Printf(TEXT("effect %s %s %s %lld %s\n"),*A->GroupId,*E.Purpose,*E.Key,(long long)E.Version,*E.FieldsJson);
    }
    for(const auto& M:A->Members) {
      const FVector P=M.Local.GetLocation();
      S+=FString::Printf(TEXT("center %s %s %.8f %.8f %.8f\n"),*A->GroupId,*M.OwnerId,P.Y*.01,P.Z*.01,P.X*.01);
    }
    for(const auto& M : A->Members)
      S+=FString::Printf(TEXT("member %s %s %s %s %d\n"),*A->GroupId,*M.OwnerId,*M.PartId,*M.MemberId,int32(M.bEnabled));
  }
  FString Trace;
  if(FFileHelper::LoadFileToString(Trace,*(Folder / TEXT("ue-stairs.txt")))){
    TArray<FString> Lines;
    Trace.ParseIntoArrayLines(Lines);
    ProbeWalks(World, Folder, Lines);
    FString Hits;
    for(const auto& Row:Lines){
      TArray<FString> V;
      if(Row.ParseIntoArrayWS(V)!=4) continue;
      const FVector P(FCString::Atod(*V[3])*100.,FCString::Atod(*V[1])*100.,FCString::Atod(*V[2])*100.);
      FHitResult Hit;
      const bool Ok=World->LineTraceSingleByChannel(Hit,P+FVector(0,0,30),P-FVector(0,0,30),ECC_Visibility);
      Hits+=FString::Printf(TEXT("%s %d %.5f\n"),*V[0],Ok?1:0,Hit.ImpactPoint.Z);
    }
    FFileHelper::SaveStringToFile(Hits,*(Folder / TEXT("ue-support.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  }
  FString Route;
  if(FFileHelper::LoadFileToString(Route,*(Folder / TEXT("ue-route.txt")))){
    TArray<FString> Values;
    Route.ParseIntoArrayWS(Values);
    for(TActorIterator<ABlendityVolumeGroup> A(World);A;++A){
      if(A->HasAnyFlags(RF_Transient)||!A->bEnabled)continue;
      blendity_volume::Visit Visit;
      for(int32 Index=0;Index+2<Values.Num();Index+=3){
        FVector Pos(FCString::Atod(*Values[Index+2])*100.,FCString::Atod(*Values[Index])*100.,FCString::Atod(*Values[Index+1])*100.);
        float Depth=-1;
        for(const auto& M:A->Members){
          if(!M.bEnabled||M.Half.GetMin()<=0)continue;
          const FVector D=M.Half-M.Local.InverseTransformPosition(Pos).GetAbs();
          Depth=FMath::Max(Depth,float(D.GetMin()/100.));
        }
        auto Kind=Visit.advance(Depth,A->Weight,A->Distance,A->Transition,1.f/60.f);
        const TCHAR* Label=Kind==blendity_volume::Change::Enter?TEXT("Enter"):Kind==blendity_volume::Change::Exit?TEXT("Exit"):TEXT("-");
        S+=FString::Printf(TEXT("sample %s %d %.8f %s\n"),*A->GroupId,Index/3,Visit.amount(),Label);
      }
    }
  }
  if (Supplement && FPaths::FileExists(Folder / TEXT("ue-step"))) {
    if (!HubVolumes::Observe(World, Client, Folder, Early)) return;
    S += FString::Printf(TEXT("transport %d %d %d\n"), Generation, ActivePort, Client.Messages);
  }
  FFileHelper::SaveStringToFile(S,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
 }));
