// SPDX-License-Identifier: GPL-2.0-or-later
// Included only in the disposable HubObserve.cpp translation unit.
#include "BlendityLinkApplier.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/EngineVersion.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"

namespace BlendityLighting {
AActor* JoinedEmitter(const FBlendityLinkApplier& Link, int64 Id);
}

struct FJoinedReadback
{
    using FRow = TSharedPtr<FJsonObject>;
    TWeakObjectPtr<AActor> Local;
    TWeakObjectPtr<AActor> Victim;
    FString Original;
    int64 VictimId = 0;
    int32 Ticks = 0;

    void Prepare()
    {
        UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
        if (!World || World->WorldType != EWorldType::Editor || Local.IsValid()) return;
        FActorSpawnParameters Params;
        Params.ObjectFlags = RF_Transient;
        Params.bTemporaryEditorActor = true;
        Params.bCreateActorPackage = false;
        AActor* Actor = World->SpawnActor<AStaticMeshActor>(FVector(531, 279, 83), FRotator::ZeroRotator, Params);
        if (!Actor) return;
        Actor->SetActorLabel(TEXT("LL1135Local"), false);
        Local = Actor;
        Original = Control();
    }

    FString Control() const
    {
        return Local->GetPathName() + TEXT("|") + Local->GetActorLabel() + TEXT("|") +
            Local->GetActorTransform().ToString();
    }

    static int64 Identify(const FBlendityLinkApplier& Link, const TCHAR* Label)
    {
        int64 Found = 0;
        for (const auto& Pair : Link.GetObjects())
            if (Pair.Value.IsValid() && Pair.Value->GetActorLabel() == Label)
            {
                if (Found) return 0;
                Found = Pair.Key;
            }
        return Found;
    }

    static TSharedPtr<FJsonValue> Vector(double X, double Y, double Z)
    {
        TArray<TSharedPtr<FJsonValue>> Values;
        for (double Value : {X, Y, Z}) Values.Add(MakeShared<FJsonValueNumber>(Value));
        return MakeShared<FJsonValueArray>(Values);
    }

    static void Geometry(FRow Out, AActor* Box, int64 Id)
    {
        auto* Component = Box->FindComponentByClass<UStaticMeshComponent>();
        UStaticMesh* Asset = Component ? Component->GetStaticMesh().Get() : nullptr;
        if (!Asset || !Id || !Asset->GetRenderData() || !Asset->GetNumLODs()) return;
        Out->SetStringField(TEXT("box"), LexToString(Id));
        Out->SetStringField(TEXT("assetPath"), Asset->GetPathName());
        FLinearColor Color;
        auto* Material = Component->GetMaterial(0);
        if (Material && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color))
            Out->SetField(TEXT("color"), Vector(Color.R, Color.G, Color.B));
        const auto& Buffers = Asset->GetRenderData()->LODResources[0].VertexBuffers;
        const auto& Positions = Buffers.PositionVertexBuffer;
        const auto& UV = Buffers.StaticMeshVertexBuffer;
        const uint32 Count = Positions.GetNumVertices();
        if (!Count || Count > 65536 || UV.GetNumVertices() != Count) return;
        TArray<TSharedPtr<FJsonValue>> Points, Charts;
        for (uint32 I = 0; I < Count; ++I)
        {
            const auto P = Positions.VertexPosition(I);
            Points.Add(Vector(P.X, P.Y, P.Z));
            if (UV.GetNumTexCoords() < 2) continue;
            const auto Pair = UV.GetVertexUV(I, 1);
            TArray<TSharedPtr<FJsonValue>> Values;
            Values.Add(MakeShared<FJsonValueNumber>(Pair.X));
            Values.Add(MakeShared<FJsonValueNumber>(Pair.Y));
            Charts.Add(MakeShared<FJsonValueArray>(Values));
        }
        Out->SetNumberField(TEXT("channels"), UV.GetNumTexCoords());
        Out->SetArrayField(TEXT("cm"), Points);
        Out->SetArrayField(TEXT("channel1"), Charts);
    }

    static void Optics(FRow Out, const FBlendityLinkApplier& Link)
    {
        const int64 CameraId = Identify(Link, TEXT("LL1130Camera"));
        AActor* Part = CameraId ? Link.GetLightPart(CameraId) : nullptr;
        auto* Camera = Part ? Part->FindComponentByClass<UCameraComponent>() : nullptr;
        if (Camera && Camera->ProjectionMode == ECameraProjectionMode::Perspective)
        {
            Out->SetNumberField(TEXT("horizontal"), Camera->FieldOfView);
            Out->SetNumberField(TEXT("aspect"), Camera->AspectRatio);
        }
        const int64 Id = Identify(Link, TEXT("LL1130Light"));
        if (!Id) return;
        AActor* Actor = BlendityLighting::JoinedEmitter(Link, Id);
        auto* Light = Actor ? Actor->FindComponentByClass<UPointLightComponent>() : nullptr;
        if (Light && Light->IsVisible())
        {
            Out->SetNumberField(TEXT("nativeIntensity"), Light->Intensity);
            Out->SetStringField(TEXT("lightClass"), Light->GetClass()->GetName());
            // 1130 white point fixture, assumed candelas in ll125_emitters.cpp.
            if (Light->GetClass() == UPointLightComponent::StaticClass() &&
                Light->IntensityUnits == ELightUnits::Candelas)
                Out->SetNumberField(TEXT("point"), Light->Intensity);
            Out->SetNumberField(TEXT("units"), static_cast<int32>(Light->IntensityUnits));
            Out->SetStringField(TEXT("lightOwner"), LexToString(Id));
        }
    }

    bool Append(FString& Row, const FBlendityLinkApplier& Link, AActor* Box, int32 Messages)
    {
        FRow Root;
        if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Row), Root)) return false;
        FRow Out = MakeShared<FJsonObject>();
        Root->SetObjectField(TEXT("native"), Out);
        Root->SetNumberField(TEXT("seq"), Ticks);
        Root->SetNumberField(TEXT("messages"), Messages);
        Root->SetStringField(TEXT("project"), FPaths::GetProjectFilePath());
        Root->SetStringField(TEXT("version"), FEngineVersion::Current().ToString());
        if (FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
            Root->SetStringField(TEXT("profile"), TEXT("NullRHI"));
        const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("BlendityLiveLink"));
        if (Plugin.IsValid())
            Root->SetStringField(TEXT("bridgeVersion"), Plugin->GetDescriptor().VersionName);
        Root->SetStringField(TEXT("peer"), UTF8_TO_TCHAR(Link.GetSession()["peer"].str.c_str()));
        Root->SetStringField(TEXT("binding"), UTF8_TO_TCHAR(Link.GetSession()["scene"].str.c_str()));
        if (Local.IsValid() && Local->GetWorld() == Box->GetWorld() && Control() == Original)
            Out->SetStringField(TEXT("control"), Control());
        const int64 Id = Identify(Link, TEXT("LL1130Delete"));
        if (Id)
        {
            if (!VictimId) { VictimId = Id; Victim = Link.Alive(Id); }
            Out->SetStringField(TEXT("victim"), LexToString(Id));
        }
        else if (VictimId && !Victim.IsValid() && !Link.Alive(VictimId) && !Link.FindByName(TEXT("LL1130Delete")))
            Out->SetField(TEXT("victim"), MakeShared<FJsonValueNull>());
        Out->SetNumberField(TEXT("yCm"), Box->GetActorLocation().Y);
        Geometry(Out, Box, Identify(Link, TEXT("LL1130Box")));
        Optics(Out, Link);
        FRow Groups = MakeShared<FJsonObject>();
        for (const auto& Entry : Link.Volumes.groups)
        {
            const FString Key(UTF8_TO_TCHAR(Entry.first.c_str()));
            if (Link.VolumePreviews.FindRef(Key).IsValid())
                Groups->SetBoolField(Key, Entry.second["enabled"].b);
        }
        Out->SetObjectField(TEXT("groups"), Groups);
        Row.Reset();
        return FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Row));
    }
};
