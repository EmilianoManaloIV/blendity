// SPDX-License-Identifier: GPL-2.0-or-later
#include "OfflineProbe.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshResources.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

namespace
{
FString ProbeEnv(const TCHAR* Key)
{
    return FPlatformMisc::GetEnvironmentVariable(Key);
}

FString LinkedId(const AActor* Actor)
{
    if (Actor)
        for (const FName& Tag : Actor->Tags)
        {
            FString Value = Tag.ToString();
            if (Value.RemoveFromStart(TEXT("BlendityId:"))) return Value;
        }
    return {};
}
}

bool UOfflineProbe::StartProbe()
{
    AActor* Goal = nullptr;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("OfflineActor"))) Body = *It;
        if (It->ActorHasTag(TEXT("OfflineInside"))) Goal = *It;
        if (It->ActorHasTag(TEXT("OfflineEffect"))) Marker = *It;
        auto* Candidate = Cast<ABlendityVolumeGroup>(*It);
        if (Candidate && Candidate->GroupId == ProbeEnv(TEXT("BLENDITY_GROUP"))) Group = Candidate;
    }
    if (!Body || !Goal || !Marker || !Group || !Group->bRequirePinnedBindings ||
        Group->OnEnter.IsBound() || Group->OnExit.IsBound()) return false;
    Outside = Body->GetActorLocation();
    Inside = Goal->GetActorLocation();
    return true;
}

void UOfflineProbe::Enter(AActor* Actor, const FBlendityVolumeEffect& Effect)
{
    if (Actor != Body || Effect.Purpose != TEXT("trigger")) return;
    Events.Add(TEXT("enter"));
    Marker->SetActorHiddenInGame(false);
}

void UOfflineProbe::Leave(AActor* Actor, const FBlendityVolumeEffect& Effect)
{
    if (Actor != Body || Effect.Purpose != TEXT("trigger")) return;
    Events.Add(TEXT("exit"));
    Marker->SetActorHiddenInGame(true);
}

bool UOfflineProbe::Capture()
{
    auto* Client = GetWorld()->GetGameViewport();
    if (!Client || !Client->Viewport) return false;
    TArray<FColor> Pixels;
    if (!Client->Viewport->ReadPixels(Pixels)) return false;
    for (auto& Pixel : Pixels) Pixel.A = 255;
    FIntPoint Size = Client->Viewport->GetSizeXY();
    TArray64<uint8> Bytes;
    FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Bytes);
    return FFileHelper::SaveArrayToFile(Bytes, *ProbeEnv(TEXT("BLENDITY_FRAME")));
}

bool UOfflineProbe::Save()
{
    auto Data = MakeShared<FJsonObject>();
    Data->SetStringField(TEXT("target"), TEXT("unreal"));
    Data->SetStringField(TEXT("nonce"), ProbeEnv(TEXT("BLENDITY_NONCE")));
    Data->SetStringField(TEXT("group"), Group->GroupId);
    Data->SetBoolField(TEXT("floor"), bFloor);
    Data->SetStringArrayField(TEXT("events"), Events);
    TArray<FString> Groups, Lights;
    TArray<TSharedPtr<FJsonValue>> Meshes;
    for (TActorIterator<ABlendityVolumeGroup> It(GetWorld()); It; ++It)
        if (It->bEnabled) Groups.Add(It->GroupId);
    for (TActorIterator<ALight> It(GetWorld()); It; ++It)
        Lights.Add(FString::Printf(TEXT("%s:%.4f"), *It->GetName(), It->GetLightComponent()->Intensity));
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        FString Id = LinkedId(*It);
        if (Id.IsEmpty()) continue;
        auto* Component = It->GetStaticMeshComponent();
        auto* Mesh = Component->GetStaticMesh();
        if (!Mesh) return false;
        auto Row = MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("id"), Id);
        Row->SetStringField(TEXT("geometry"), Mesh->GetPathName());
        Row->SetStringField(TEXT("lighting"), FString::Printf(TEXT("%d:%d:%d"),
            Mesh->GetLightMapCoordinateIndex(), Mesh->GetLightMapResolution(),
            Component->CastShadow ? 1 : 0));
        TArray<FString> Materials;
        for (int32 I = 0; I < Component->GetNumMaterials(); ++I)
        {
            auto* Material = Component->GetMaterial(I);
            if (!Material) return false;
            Materials.Add(Material->GetPathName());
        }
        Row->SetStringArrayField(TEXT("materials"), Materials);
        TArray<TSharedPtr<FJsonValue>> Lods;
        if (!Mesh->GetRenderData()) return false;
        for (const auto& Level : Mesh->GetRenderData()->LODResources)
            Lods.Add(MakeShared<FJsonValueNumber>(Level.GetNumVertices()));
        Row->SetArrayField(TEXT("lods"), Lods);
        Meshes.Add(MakeShared<FJsonValueObject>(Row));
    }
    Data->SetArrayField(TEXT("meshes"), Meshes);
    Data->SetStringArrayField(TEXT("lights"), Lights);
    Data->SetStringArrayField(TEXT("groups"), Groups);
    FString Json;
    auto Writer = TJsonWriterFactory<>::Create(&Json);
    return FJsonSerializer::Serialize(Data, Writer) &&
        FFileHelper::SaveStringToFile(Json, *ProbeEnv(TEXT("BLENDITY_OBSERVATION")),
                                    FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UOfflineProbe::Tick(float)
{
    if (!GetWorld()->HasBegunPlay() || ProbeEnv(TEXT("BLENDITY_NONCE")).IsEmpty()) return;
    ++Frame;
    if (Frame == 1 && !StartProbe())
    {
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return;
    }
    if (!IsValid(Body) || !IsValid(Group) || !IsValid(Marker)) return;
    const bool Touch = Group->IsOverlappingActor(Body);
    switch (Frame)
    {
    case 60:
        if (!Touch && Marker->IsHidden()) Events.Add(TEXT("outside"));
        Body->SetActorLocation(Inside);
        break;
    case 90:
        if (Touch && Marker->IsHidden()) Events.Add(TEXT("unbound"));
        Body->SetActorLocation(Outside);
        break;
    case 120:
        if (!Touch && Marker->IsHidden()) Events.Add(TEXT("reset"));
        Group->OnEnter.AddDynamic(this, &UOfflineProbe::Enter);
        Group->OnExit.AddDynamic(this, &UOfflineProbe::Leave);
        Body->SetActorLocation(Inside);
        break;
    case 150:
    {
        if (Touch && !Marker->IsHidden()) Events.Add(TEXT("visible"));
        FHitResult Hit;
        FCollisionQueryParams Params;
        Params.AddIgnoredActor(Body);
        bFloor = GetWorld()->LineTraceSingleByChannel(Hit, Inside, Inside - FVector(0,0,500),
            ECC_Visibility, Params) && !LinkedId(Hit.GetActor()).IsEmpty();
        if (!Capture()) FPlatformMisc::RequestExitWithStatus(false, 2);
        Body->SetActorLocation(Outside);
        break;
    }
    case 180:
        if (!Touch && Marker->IsHidden()) Events.Add(TEXT("restored"));
        FPlatformMisc::RequestExitWithStatus(false, Save() ? 0 : 2);
        break;
    }
}
