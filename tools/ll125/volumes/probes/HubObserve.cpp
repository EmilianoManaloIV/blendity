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
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"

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

static FAutoConsoleCommand HubObserve(TEXT("Blendity.ObserveHub"),TEXT("Isolated handshake"),
 FConsoleCommandDelegate::CreateLambda([]{
  static FBlendityLinkClient Client;
  static bool bStarted = false;
  const FString Folder = FPlatformMisc::GetEnvironmentVariable(TEXT("VG_FOLDER"));
  const FString File = Folder / TEXT("state-unreal.txt");
  if (Folder.IsEmpty()) return;
  Client.bAutoConnect = false;
  if (FPaths::FileExists(Folder / TEXT("done.txt"))) {Client.Disconnect();return;}
  if(!bStarted) {
    FString Port;
    if(!FFileHelper::LoadFileToString(Port,*(Folder / TEXT("port.txt")))) return;
    if(!Client.ConnectTo(FCString::Atoi(*Port))) return;
    bStarted=true;
  }
  if(FPaths::FileExists(Folder / TEXT("unreal-reconnect"))){
    Client.Disconnect();
    bStarted=false;
    return;
  }
  Client.Tick();
  if(!Client.IsConnected()) return;
  if(!FPaths::FileExists(Folder / TEXT("unreal-request"))) return;
  const FString Status=Client.BakeVolumes();
  if(!Status.EndsWith(TEXT(" volume groups baked or updated."))) {
    UE_LOG(LogTemp, Error, TEXT("Volume probe: %s"),*Status);
    return;
  }
  const int32 Baked=FCString::Atoi(*Status);
  FString S=FString::Printf(TEXT("%d %d\n"),Client.Messages,Baked);
  UWorld* World=GEditor->GetEditorWorldContext().World();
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
  FFileHelper::SaveStringToFile(S,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
 }));
