// SPDX-License-Identifier: GPL-2.0-or-later
#include "LobbyProbe.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"

ALobbyProbe::ALobbyProbe()
{
    auto* Body = CreateDefaultSubobject<USphereComponent>(TEXT("Visitor"));
    SetRootComponent(Body);
    Body->InitSphereRadius(1);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Body->SetCollisionResponseToAllChannels(ECR_Overlap);
    Body->SetGenerateOverlapEvents(true);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ALobbyProbe::BeginPlay()
{
    Super::BeginPlay();
    Group->OnEnter.AddDynamic(this, &ALobbyProbe::Enter);
    Group->OnExit.AddDynamic(this, &ALobbyProbe::Exit);
    Group->OnAudio.AddDynamic(this, &ALobbyProbe::Audio);
    AddTickPrerequisiteActor(Group);
    GetWorld()->GetFirstPlayerController()->SetAudioListenerOverride(GetRootComponent(),
        FVector::ZeroVector, FRotator::ZeroRotator);
}

void ALobbyProbe::Enter(AActor* T, const FBlendityVolumeEffect& E) { Record(T, E, TEXT("Enter")); }
void ALobbyProbe::Exit(AActor* T, const FBlendityVolumeEffect& E) { Record(T, E, TEXT("Exit")); }
void ALobbyProbe::Audio(AActor* T, const FBlendityVolumeEffect& E, float Amount)
{
    if (T == GetWorld()->GetFirstPlayerController() && E.Key == TEXT("lobby.audio")) Weight = Amount;
}

void ALobbyProbe::Record(AActor* Target, const FBlendityVolumeEffect& Effect, const TCHAR* Kind)
{
    if (Target != this || Effect.Purpose != TEXT("trigger")) return;
    FString Row = FString::Printf(TEXT("[%d,\"200\",\"%s\",\"%s\""), Step, *Group->GroupId, Kind);
    Events.Add(Row + TEXT("]"));
    Actions.Add(Row + TEXT(",\"") + Effect.Key + TEXT("\"]"));
}

void ALobbyProbe::Tick(float Delta)
{
    Super::Tick(Delta);
    static const double Path[] = {-100, 50, 200, 375, 400, 425, 750, 900};
    if (Step >= 8 || ++Frames < 6) return;
    Frames = 0;
    Samples.Add(FString::SanitizeFloat(Weight));
    if (++Step < 8) SetActorLocation(FVector(200, Path[Step], 200));
    else FPlatformMisc::RequestExitWithStatus(false, Report() ? 0 : 1);
}

bool ALobbyProbe::Report() const
{
    TArray<FString> Profiles, Keys;
    for (const auto& E : Group->Effects)
        Profiles.Add(FString::Printf(TEXT("[\"%s\",\"%s\",%lld,\"%s\"]"),
            *E.ProfileId, *E.Purpose, (long long)E.Version, *E.Key));
    for (const auto& B : Group->LocalBindings)
        if (B.Purpose == TEXT("trigger")) Keys.Add(FString::Printf(TEXT("\"%s\""), *B.Key));
    FString Data = FString::Printf(TEXT("{\"group\":\"%s\",\"profiles\":[%s],\"handlers\":[%s],")
        TEXT("\"events\":[%s],\"actions\":[%s],\"weights\":[[\"200\",\"%s\",[%s]]]}"),
        *Group->GroupId, *FString::Join(Profiles,TEXT(",")), *FString::Join(Keys,TEXT(",")),
        *FString::Join(Events,TEXT(",")), *FString::Join(Actions,TEXT(",")),
        *Group->GroupId, *FString::Join(Samples,TEXT(",")));
    return FFileHelper::SaveStringToFile(Data, *FPlatformMisc::GetEnvironmentVariable(TEXT("VG_RESULT")),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
