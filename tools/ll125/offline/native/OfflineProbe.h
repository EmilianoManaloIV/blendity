// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "CoreMinimal.h"
#include "BlendityVolumeGroup.h"
#include "Subsystems/WorldSubsystem.h"
#include "OfflineProbe.generated.h"

UCLASS()
class UOfflineProbe : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UOfflineProbe, STATGROUP_Tickables); }
private:
    UFUNCTION() void Enter(AActor* Actor, const FBlendityVolumeEffect& Effect);
    UFUNCTION() void Leave(AActor* Actor, const FBlendityVolumeEffect& Effect);
    UPROPERTY() TObjectPtr<ABlendityVolumeGroup> Group;
    UPROPERTY() TObjectPtr<AActor> Body;
    UPROPERTY() TObjectPtr<AActor> Marker;
    FVector Inside, Outside;
    TArray<FString> Events;
    int32 Frame = 0;
    bool bFloor = false;
    bool StartProbe();
    bool Capture();
    bool Save();
};
