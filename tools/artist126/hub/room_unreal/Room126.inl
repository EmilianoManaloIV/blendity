// SPDX-License-Identifier: GPL-2.0-or-later
// Included only by the disposable editor module. Observe after its normal client tick.
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace BlendityLighting
{
    AActor* RoomEnvironment(const FBlendityLinkApplier& Link);
}

struct FRoom126
{
    using FRow = TSharedPtr<FJsonObject>;
    using FList = TArray<TSharedPtr<FJsonValue>>;
    FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../"));
    TWeakObjectPtr<UWorld> World;
    TSet<TWeakObjectPtr<AActor>> Initial;
    TWeakObjectPtr<AActor> FirstSky;
    TWeakObjectPtr<AActor> RestoredSky;
    FRow Request;
    int32 Stage = 0;
    int32 LastCount = -1;
    double Changed = 0;
    bool Finished = false;

    static FString Pixels(UMaterialInstanceDynamic* Mid, FName Name)
    {
        auto* Image = Cast<UTexture2D>(Mid->K2_GetTextureParameterValue(Name));
        if (!Image) return TEXT("invalid");
        if (Image->GetPathName() == TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"))
            return TEXT("white");
        auto* Data = Image->GetPlatformData();
        if (!Data || Data->PixelFormat != PF_B8G8R8A8 || !Data->Mips.Num()) return TEXT("invalid");
        auto& Mip = Data->Mips[0];
        auto& Bulk = Mip.BulkData;
        const int64 Count = int64(Mip.SizeX) * Mip.SizeY;
        if (Count <= 0 || Count > 65536 || Bulk.GetBulkDataSize() != Count * 4) return TEXT("invalid");
        FString Out = FString::Printf(TEXT("%dx%d:"), Mip.SizeX, Mip.SizeY);
        const auto* Colors = static_cast<const FColor*>(Bulk.LockReadOnly());
        if (Colors)
            for (int64 I = 0; I < Count; ++I) Out += Colors[I].ToHex();
        Bulk.Unlock();
        return Out;
    }

    static bool Geometry(const FBlendityLinkApplier& Link, int64 Id, UStaticMeshComponent* Component, FRow Row)
    {
        UStaticMesh* Asset = Component->GetStaticMesh();
        const auto Desc = Link.Descriptions.FindRef(Id);
        const auto* Keys = Link.Slots.Find(Id);
        const auto* Mesh = Link.Meshes.Find(Id);
        if (!Asset || !Desc || !Keys || !Mesh || !Asset->GetRenderData() || !Asset->GetNumLODs() ||
            !Component->IsVisible() || Component->GetOwner()->IsTemporarilyHiddenInEditor()) return false;
        const auto& Lod = Asset->GetRenderData()->LODResources[0];
        const auto& Positions = Lod.VertexBuffers.PositionVertexBuffer;
        const auto& UV = Lod.VertexBuffers.StaticMeshVertexBuffer;
        const FStaticMeshConstAttributes Attributes(*Desc);
        const auto Coords = Attributes.GetVertexInstanceUVs();
        if (!Coords.IsValid() || Coords.GetNumChannels() != 1 || UV.GetNumTexCoords() < 1 ||
            UV.GetNumVertices() != Positions.GetNumVertices() || !Mesh->uvs1.empty() ||
            Lod.Sections.Num() != Asset->GetStaticMaterials().Num()) return false;
        const double Y = Id == 10 ? 0.0 : Id == 20 ? 1200.0 : -150.0;
        if (!Component->GetComponentTransform().Equals(FTransform(FVector(0, Y, 0)), 0.01)) return false;
        Row->SetStringField(TEXT("asset"), Asset->GetPathName());
        Row->SetNumberField(TEXT("channels"), Coords.GetNumChannels());
        FList Sections;
        for (const auto& Section : Lod.Sections)
        {
            const int32 Index = Section.MaterialIndex;
            if (Index < 0 || size_t(Index) >= Mesh->slots.size() ||
                !Asset->GetStaticMaterials().IsValidIndex(Index)) return false;
            const int32 Slot = Mesh->slots[Index];
            if (!Keys->IsValidIndex(Slot) || Asset->GetStaticMaterials()[Index].MaterialSlotName !=
                FName(*FString::Printf(TEXT("BlenditySlot_%d"), Slot))) return false;
            const int32 Key = (*Keys)[Slot];
            auto* Mid = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(Index));
            const auto* Material = Link.Materials.Find(Key);
            const auto* Message = Link.MaterialMsgs.Find(Key);
            if (!Mid || !Material || Material->Get() != Mid || !Message) return false;
            auto Part = MakeShared<FJsonObject>();
            FLinearColor Color;
            if (!Mid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color) ||
                !FMath::IsFinite(Color.R) || !FMath::IsFinite(Color.G) || !FMath::IsFinite(Color.B)) return false;
            FList Tint;
            for (float Value : {Color.R, Color.G, Color.B}) Tint.Add(MakeShared<FJsonValueNumber>(Value));
            Part->SetArrayField(TEXT("color"), Tint);
            Part->SetNumberField(TEXT("slot"), Slot);
            Part->SetStringField(TEXT("name"), UTF8_TO_TCHAR((*Message)["gltf"]["name"].string().c_str()));
            Part->SetStringField(TEXT("pixels"), Pixels(Mid, TEXT("BaseMap")));
            if (Slot == 1)
            {
                Part->SetStringField(TEXT("normal"), Pixels(Mid, TEXT("NormalMap")));
                Part->SetStringField(TEXT("orm"), Pixels(Mid, TEXT("ORM")));
            }
            FList Corners;
            if (uint64(Section.FirstIndex) + uint64(Section.NumTriangles) * 3 > uint64(Lod.IndexBuffer.GetNumIndices()))
                return false;
            for (uint32 I = 0; I < Section.NumTriangles * 3; ++I)
            {
                const uint32 V = Lod.IndexBuffer.GetIndex(Section.FirstIndex + I);
                if (V >= Positions.GetNumVertices()) return false;
                const auto P = Positions.VertexPosition(V);
                const auto T = UV.GetVertexUV(V, 0);
                if (P.ContainsNaN() || T.ContainsNaN()) return false;
                FList Values;
                for (float Value : {P.X, P.Y, P.Z, T.X, T.Y})
                    Values.Add(MakeShared<FJsonValueNumber>(Value));
                Corners.Add(MakeShared<FJsonValueArray>(Values));
            }
            Part->SetArrayField(TEXT("corners"), Corners);
            Sections.Add(MakeShared<FJsonValueObject>(Part));
        }
        Row->SetArrayField(TEXT("sections"), Sections);
        return true;
    }

    bool Capture(const FBlendityLinkApplier& Link, int32 Count)
    {
        if (!Link.bSynchronized || Link.Seen || Link.GetWorld() != World.Get() ||
            Link.Objects.Contains(12) != (Stage < 2)) return false;
        auto Report = MakeShared<FJsonObject>();
        Report->SetObjectField(TEXT("request"), Request);
        Report->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
        Report->SetNumberField(TEXT("stage"), Stage);
        Report->SetNumberField(TEXT("messages"), Count);
        Report->SetNumberField(TEXT("sync"), Link.RoomSync);
        Report->SetNumberField(TEXT("deletes"), Link.RoomDeletes);
        FList Items;
        TSet<AActor*> Known;
        for (const auto& Pair : Link.Objects)
        {
            AActor* Actor = Pair.Value.Get();
            if (!Actor || Known.Contains(Actor) || Actor->GetWorld() != World.Get() ||
                !Actor->ActorHasTag(TEXT("BlendityLiveLink")) ||
                !Actor->ActorHasTag(FName(*FString::Printf(TEXT("BlendityId:%lld"), Pair.Key)))) return false;
            const int64* Parent = Link.Parents.Find(Pair.Key);
            if (!Parent || (*Parent && !Link.Alive(*Parent)) ||
                Actor->GetAttachParentActor() != (*Parent ? Link.Alive(*Parent) : nullptr)) return false;
            Known.Add(Actor);
            auto Item = MakeShared<FJsonObject>();
            Item->SetNumberField(TEXT("id"), Pair.Key);
            Item->SetNumberField(TEXT("parent"), *Parent);
            Item->SetStringField(TEXT("label"), Actor->GetActorLabel());
            Item->SetStringField(TEXT("actor"), Actor->GetActorGuid().ToString());
            TInlineComponentArray<UStaticMeshComponent*> Components(Actor);
            const bool IsMesh = Pair.Key == 10 || Pair.Key == 20 || Pair.Key == 30;
            if (Components.Num() != int32(IsMesh) ||
                (IsMesh && !Geometry(Link, Pair.Key, Components[0], Item))) return false;
            Items.Add(MakeShared<FJsonValueObject>(Item));
        }
        Report->SetArrayField(TEXT("items"), Items);
        if (Link.Parts.Num() != 2) return false;
        for (const auto& Part : Link.Parts)
        {
            if ((Part.Key != 40 && Part.Key != 41) || !Cast<ACameraActor>(Part.Value.Get()) ||
                Part.Value->GetAttachParentActor() != Link.Alive(Part.Key)) return false;
            Known.Add(Part.Value.Get());
        }
        Known.Add(Link.GetSky());
        Known.Add(Link.GetFog());
        Known.Add(Link.GetPost());
        Known.Remove(nullptr);
        AActor* Environment = BlendityLighting::RoomEnvironment(Link);
        if (!Environment || Known.Contains(Environment) || Initial.Contains(TWeakObjectPtr<AActor>(Environment)) ||
            !Environment->GetActorGuid().IsValid()) return false;
        if (Stage > 0 && FirstSky.IsValid()) return false;
        if (Stage == 2 && RestoredSky.Get() != Environment) return false;
        Known.Add(Environment);
        Report->SetStringField(TEXT("environment"), Environment->GetActorGuid().ToString());
        FList Extras;
        for (TActorIterator<AActor> It(World.Get()); It; ++It)
            if (!Known.Remove(*It) && !Initial.Contains(TWeakObjectPtr<AActor>(*It)))
                Extras.Add(MakeShared<FJsonValueString>(It->GetPathName()));
        if (Known.Num()) return false;
        Report->SetArrayField(TEXT("extras"), Extras);
        FString Text;
        auto Writer = TJsonWriterFactory<>::Create(&Text);
        const FString File = Root / FString::Printf(TEXT("%d.json"), Stage);
        const FString Temp = File + TEXT(".tmp");
        if (Stage == 0) FirstSky = Environment;
        if (Stage == 1) RestoredSky = Environment;
        return FJsonSerializer::Serialize(Report, Writer) &&
            FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
            IFileManager::Get().Move(*File, *Temp, false);
    }

    void Tick(FBlendityLinkClient& Client)
    {
        if (Finished || !GIsRunning || !FBlendityLinkApplier::EditorReady()) return;
        if (!World.IsValid() || (!Request && !Stage && World.Get() != GEditor->GetEditorWorldContext().World()))
        {
            if (Request || Stage) return;
            Initial.Reset();
            World = GEditor->GetEditorWorldContext().World();
            if (!World.IsValid() || World->WorldType != EWorldType::Editor) return;
            for (TActorIterator<AActor> It(World.Get()); It; ++It) Initial.Add(TWeakObjectPtr<AActor>(*It));
            FFileHelper::SaveStringToFile(TEXT("ready"), *(Root / TEXT("ready")));
        }
        if (!Request)
        {
            FString Input;
            const FString File = Root / FString::Printf(TEXT("connect%d.json"), Stage);
            if (!FFileHelper::LoadFileToString(Input, *File)) return;
            auto Reader = TJsonReaderFactory<>::Create(Input);
            if (!FJsonSerializer::Deserialize(Reader, Request) || !Request ||
                !Client.ConnectTo(int32(Request->GetNumberField(TEXT("port"))))) Finished = true;
            LastCount = -1;
            return;
        }
        if (!Client.IsConnected() || !Client.GetApplier()) return;
        if (Client.RoomConnections != (Stage == 0 ? 1 : 2))
        {
            Finished = true;
            return;
        }
        if (LastCount != Client.Messages)
        {
            Changed = FPlatformTime::Seconds();
            LastCount = Client.Messages;
        }
        if (LastCount <= 0 || FPlatformTime::Seconds() - Changed < 0.35 ||
            !Capture(*Client.GetApplier(), LastCount)) return;
        if (Stage == 0) Request.Reset();
        if (++Stage == 3)
        {
            Finished = true;
            FPlatformMisc::RequestExit(false);
        }
    }
};
