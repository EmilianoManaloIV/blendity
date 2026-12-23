// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "CoreMinimal.h"
#include "BlendityVisit.h"
#include "GameFramework/Actor.h"
#include "BlendityVolumeGroup.generated.h"

USTRUCT(BlueprintType)
struct BLENDITYVOLUMES_API FBlendityVolumeMember
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString MemberId;
	UPROPERTY() FString OwnerId;
	UPROPERTY() FString PartId;
	UPROPERTY() FString SourceId;
	UPROPERTY() TObjectPtr<AActor> SourceActor = nullptr;
	UPROPERTY() FTransform Local = FTransform::Identity;
	UPROPERTY() FVector Half = FVector::ZeroVector;
	UPROPERTY() TArray<FVector> Vertices;
	UPROPERTY() float Radius = 0;
	UPROPERTY() float HalfHeight = 0;
	UPROPERTY() bool bEnabled = true;
};

USTRUCT(BlueprintType)
struct BLENDITYVOLUMES_API FBlendityVolumeEffect
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString ProfileId;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString Purpose;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString Key;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString FieldsJson;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") int64 Version = 1;
};

USTRUCT(BlueprintType)
struct BLENDITYVOLUMES_API FBlendityLocalBinding
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blendity") FString Purpose;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blendity") FString Key;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blendity") int64 Version = 1;
};

USTRUCT(BlueprintType)
struct BLENDITYVOLUMES_API FBlendityPinnedEffect
{
	GENERATED_BODY()
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Blendity") FString GroupId;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Blendity") FBlendityVolumeEffect Effect;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blendity") bool bEnabled = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBlendityVisit, AActor*, Target, const FBlendityVolumeEffect&, Effect);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBlendityWeight, AActor*, Target, const FBlendityVolumeEffect&, Effect, float, Amount);

UCLASS(BlueprintType, Blueprintable)
class BLENDITYVOLUMES_API ABlendityVolumeGroup : public AActor
{
	GENERATED_BODY()
public:
	ABlendityVolumeGroup();
	UPROPERTY(BlueprintReadOnly, Category="Blendity") FString GroupId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blendity") bool bEnabled = true;
	UPROPERTY() bool bActors = true;
	UPROPERTY() bool bCameras = true;
	UPROPERTY() bool bListeners = true;
	UPROPERTY() int32 Mask = -1;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") int32 Priority = 0;
	UPROPERTY() float Weight = 1;
	UPROPERTY() float Distance = 0;
	UPROPERTY() float Transition = 0;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") TArray<FBlendityVolumeMember> Members;
	UPROPERTY(BlueprintReadOnly, Category="Blendity") TArray<FBlendityVolumeEffect> Effects;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Blendity") TArray<FBlendityLocalBinding> LocalBindings;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityVisit OnEnter;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityVisit OnStay;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityVisit OnExit;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityVisit OnCancel;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnAudio;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnPostProcess;
	UFUNCTION(BlueprintPure, Category="Blendity")
	bool IsEffectBound(const FBlendityVolumeEffect& Effect) const;
	// Pin only from a trusted local action after inspecting the baked profile.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blendity") bool bRequirePinnedBindings = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Blendity") TArray<FBlendityPinnedEffect> PinnedEffects;
	UFUNCTION(BlueprintCallable, Category="Blendity")
	bool PinEffect(const FString& ProfileId);
	UFUNCTION(BlueprintCallable, Category="Blendity")
	bool UnpinEffect(const FString& ProfileId);
	UFUNCTION(BlueprintCallable, Category="Blendity")
	void SetCellLoaded(bool bLoaded);
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnStreaming;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnNavigation;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnWeather;
	UPROPERTY(BlueprintAssignable, Category="Blendity") FBlendityWeight OnWater;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(Transient) TArray<TObjectPtr<UPrimitiveComponent>> Proxies;
	enum class ERecipient : uint8 { Actor, Camera, Listener };
	struct FTrackedVisit : blendity_volume::Visit
	{
		ERecipient Recipient = ERecipient::Actor;
	};
	TMap<TWeakObjectPtr<AActor>, FTrackedVisit> Visits;
	TMap<FString, blendity_volume::Trigger> Triggers;
	TMap<TWeakObjectPtr<AActor>, TMap<FString, blendity_volume::TriggerClock>> Clocks;
	int32 ActiveMask = 0;
	friend class FBlendityPinnedVolumeTest;
	TMap<TWeakObjectPtr<AActor>, TSet<FString>> Applied;
	bool bCellLoaded = true;
	bool bRestoreOccupancy = false;
	bool bRetiring = false;
	bool bResetting = false;
	bool bClearTriggersAfterReset = false;
	uint64 VisitGeneration = 0;
	const FBlendityWeight* Adapter(const FString& Purpose, ERecipient& Recipient) const;
	bool MatchesApproval(const FBlendityVolumeEffect& Effect) const;
	void UpdateCollision();
	void ResetVisits();
	void Notify(TWeakObjectPtr<AActor> TargetKey, ERecipient Recipient, FBlendityVisit* Event, float Amount, const FString* Only = nullptr);
};
