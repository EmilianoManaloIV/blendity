// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "CoreMinimal.h"
#include "BlendityVolumeGroup.h"
#include "Camera/CameraComponent.h"
#include "HubVolumeHandler.generated.h"

// Receipt only after the production group's post-physics Tick returned.
UCLASS(Transient)
class AHubGameplayGroup : public ABlendityVolumeGroup
{
    GENERATED_BODY()
public:
    uint64 CompletedFrame = 0;

    virtual void Tick(float DeltaSeconds) override
    {
        Super::Tick(DeltaSeconds);
        CompletedFrame = GFrameCounter;
    }
};

// One sink per group. The journal lives through EndPlay in the disposable world.
UCLASS(Transient)
class UHubVolumeHandler : public UObject
{
    GENERATED_BODY()
public:
    FString GroupId;
    TWeakObjectPtr<ABlendityVolumeGroup> Source;
    bool bEditorWindow = false;
    bool bSyncWindow = false;
    bool bControl = false;

    bool Listening()
    {
        auto* G = Source.Get();
        return G && G->OnEnter.IsAlreadyBound(this, &UHubVolumeHandler::HandleEnter) &&
            G->OnStay.IsAlreadyBound(this, &UHubVolumeHandler::HandleStay) &&
            G->OnExit.IsAlreadyBound(this, &UHubVolumeHandler::HandleExit) &&
            G->OnCancel.IsAlreadyBound(this, &UHubVolumeHandler::HandleCancel);
    }

    FString* Journal = nullptr;
    int32 Frame = 0;
    TWeakObjectPtr<UCameraComponent> Camera;

    void Record(const TCHAR* Kind, AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        if (Journal)
            *Journal += FString::Printf(TEXT("%s %d %s %s %s %s %.8f\n"),
                bEditorWindow ? TEXT("editor-callback") :
                    bSyncWindow ? (bControl ? TEXT("game-control") : TEXT("game-event")) : TEXT("callback"),
                Frame, Kind,
                bEditorWindow ? *GetNameSafe(Source.Get()) : *GroupId, *GetNameSafe(Target), *Effect.ProfileId, Amount);
    }

    UFUNCTION()
    void HandleEnter(AActor* Target, const FBlendityVolumeEffect& Effect)
    {
        Record(TEXT("Enter"), Target, Effect, -1.f);
    }
    UFUNCTION()
    void HandleStay(AActor* Target, const FBlendityVolumeEffect& Effect)
    {
        Record(TEXT("Stay"), Target, Effect, -1.f);
    }
    UFUNCTION()
    void HandleExit(AActor* Target, const FBlendityVolumeEffect& Effect)
    {
        Record(TEXT("Exit"), Target, Effect, -1.f);
    }
    UFUNCTION()
    void HandleCancel(AActor* Target, const FBlendityVolumeEffect& Effect)
    {
        Record(TEXT("Cancel"), Target, Effect, -1.f);
    }
    UFUNCTION()
    void HandlePostProcess(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        if (Camera.IsValid() && GroupId == TEXT("100") && Effect.ProfileId == TEXT("42") &&
            Effect.Key == TEXT("hall"))
            Camera->SetPostProcessBlendWeight(Amount);
        Record(TEXT("PostProcess"), Target, Effect, Amount);
    }
    UFUNCTION()
    void HandleWeather(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        Record(TEXT("Weather"), Target, Effect, Amount);
    }
    UFUNCTION()
    void HandleNavigation(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        Record(TEXT("Navigation"), Target, Effect, Amount);
    }
    UFUNCTION()
    void HandleWater(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        Record(TEXT("Water"), Target, Effect, Amount);
    }
    UFUNCTION()
    void HandleAudio(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        Record(TEXT("Audio"), Target, Effect, Amount);
    }
    UFUNCTION()
    void HandleStreaming(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount)
    {
        Record(TEXT("Streaming"), Target, Effect, Amount);
    }

    void Listen(ABlendityVolumeGroup* Group)
    {
        Source = Group;
        GroupId = Group->GroupId;
        Group->OnEnter.AddDynamic(this, &UHubVolumeHandler::HandleEnter);
        Group->OnStay.AddDynamic(this, &UHubVolumeHandler::HandleStay);
        Group->OnExit.AddDynamic(this, &UHubVolumeHandler::HandleExit);
        Group->OnCancel.AddDynamic(this, &UHubVolumeHandler::HandleCancel);
        Group->OnPostProcess.AddDynamic(this, &UHubVolumeHandler::HandlePostProcess);
        Group->OnWeather.AddDynamic(this, &UHubVolumeHandler::HandleWeather);
        Group->OnNavigation.AddDynamic(this, &UHubVolumeHandler::HandleNavigation);
        Group->OnWater.AddDynamic(this, &UHubVolumeHandler::HandleWater);
        Group->OnAudio.AddDynamic(this, &UHubVolumeHandler::HandleAudio);
        Group->OnStreaming.AddDynamic(this, &UHubVolumeHandler::HandleStreaming);
    }

    void Detach()
    {
        Journal = nullptr;
        if (auto* G = Source.Get()) {
            G->OnEnter.RemoveAll(this);
            G->OnStay.RemoveAll(this);
            G->OnExit.RemoveAll(this);
            G->OnCancel.RemoveAll(this);
            G->OnPostProcess.RemoveAll(this);
            G->OnWeather.RemoveAll(this);
            G->OnWater.RemoveAll(this);
            G->OnAudio.RemoveAll(this);
            G->OnNavigation.RemoveAll(this);
            G->OnStreaming.RemoveAll(this);
        }
    }
};
