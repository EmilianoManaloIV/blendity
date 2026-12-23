// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityVolumeGroup.h"
#include "LobbyProbe.generated.h"

UCLASS()
class BLENDITYVOLUMES_API ALobbyProbe : public AActor
{
    GENERATED_BODY()
public:
    ALobbyProbe();
    UPROPERTY() TObjectPtr<ABlendityVolumeGroup> Group;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    bool Report() const;
private:
    UFUNCTION() void Enter(AActor* Target, const FBlendityVolumeEffect& Effect);
    UFUNCTION() void Exit(AActor* Target, const FBlendityVolumeEffect& Effect);
    UFUNCTION() void Audio(AActor* Target, const FBlendityVolumeEffect& Effect, float Amount);
    void Record(AActor* Target, const FBlendityVolumeEffect& Effect, const TCHAR* Kind);
    int32 Step = 0, Frames = 0;
    float Weight = 0;
    TArray<FString> Events, Actions, Samples;
};
