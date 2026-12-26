// SPDX-License-Identifier: GPL-2.0-or-later
// Included only by the disposable editor module. Observe after its normal client tick.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "StaticMeshCompiler.h"
#include "TextureCompiler.h"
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
#include "UObject/Package.h"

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

    const bool SaveRoom = FParse::Param(FCommandLine::Get(), TEXT("RoomSave"));
    FString OfflineRun;
    const bool Offline = FParse::Value(FCommandLine::Get(), TEXT("RoomOffline="), OfflineRun);
    static constexpr const TCHAR* MapName = TEXT("/Game/Room1312");

    static FString Pixels(UMaterialInterface* Mid, const TCHAR* Parameter, FRow Part, bool Durable)
    {
        const FName Name(Parameter);
        UTexture* Texture = nullptr;
        if (auto* Dynamic = Cast<UMaterialInstanceDynamic>(Mid))
            Texture = Dynamic->K2_GetTextureParameterValue(Name);
        else if (!Mid->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Texture)) return TEXT("invalid");
        auto* Image = Cast<UTexture2D>(Texture);
        if (!Image) return TEXT("invalid");
        if (Image->GetPathName() == TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"))
            return TEXT("white");
        if (Durable)
        {
            UTexture* Pending[] = {Image};
            FTextureCompilingManager::Get().FinishCompilation(Pending);
            if (Image->HasAnyFlags(RF_Transient) || Image->GetPackage()->IsDirty()) return TEXT("invalid");
            Part->SetStringField(FString(Parameter) + TEXT("Asset"), Image->GetPathName());
        }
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

    bool Geometry(const FBlendityLinkApplier* Link, int64 Id, UStaticMeshComponent* Component, FRow Row)
    {
        UStaticMesh* Asset = Component->GetStaticMesh();
        const auto* Desc = Link ? Link->Descriptions.FindRef(Id).Get() : Asset ? Asset->GetMeshDescription(0) : nullptr;
        const auto* Keys = Link ? Link->Slots.Find(Id) : nullptr;
        const auto* Mesh = Link ? Link->Meshes.Find(Id) : nullptr;
        if (!Asset || !Desc || (Link && (!Keys || !Mesh)) || !Asset->GetRenderData() || !Asset->GetNumLODs() ||
            !Component->IsVisible() || Component->GetOwner()->IsTemporarilyHiddenInEditor()) return false;
        if (!Link && (Asset->HasAnyFlags(RF_Transient) || Asset->GetPackage()->IsDirty())) return false;
        const auto& Lod = Asset->GetRenderData()->LODResources[0];
        const auto& Positions = Lod.VertexBuffers.PositionVertexBuffer;
        const auto& UV = Lod.VertexBuffers.StaticMeshVertexBuffer;
        const FStaticMeshConstAttributes Attributes(*Desc);
        const auto Coords = Attributes.GetVertexInstanceUVs();
        if (!Coords.IsValid() || Coords.GetNumChannels() != 1 || UV.GetNumTexCoords() < 1 ||
            UV.GetNumVertices() != Positions.GetNumVertices() || (Mesh && !Mesh->uvs1.empty()) ||
            Lod.Sections.Num() != Asset->GetStaticMaterials().Num()) return false;
        const double Y = Id == 10 ? 0.0 : Id == 20 ? 1200.0 : -150.0;
        if (!Component->GetComponentTransform().Equals(FTransform(FVector(0, Y, 0)), 0.01)) return false;
        Row->SetStringField(TEXT("asset"), Asset->GetPathName());
        Row->SetNumberField(TEXT("channels"), Coords.GetNumChannels());
        FList Sections;
        for (const auto& Section : Lod.Sections)
        {
            const int32 Index = Section.MaterialIndex;
            if (!Asset->GetStaticMaterials().IsValidIndex(Index)) return false;
            const FName SlotName = Asset->GetStaticMaterials()[Index].MaterialSlotName;
            int32 Slot = -1;
            if (Mesh)
            {
                if (size_t(Index) >= Mesh->slots.size()) return false;
                Slot = Mesh->slots[Index];
            }
            else
            {
                FString Number = SlotName.ToString();
                if (!Number.RemoveFromStart(TEXT("BlenditySlot_")) || !LexTryParseString(Slot, *Number)) return false;
            }
            if (SlotName != FName(*FString::Printf(TEXT("BlenditySlot_%d"), Slot))) return false;
            UMaterialInterface* Mid = Component->GetMaterial(Index);
            if (!Mid || (!Link && (Mid->HasAnyFlags(RF_Transient) || Mid->GetPackage()->IsDirty()))) return false;
            auto Part = MakeShared<FJsonObject>();
            if (Link)
            {
                if (!Keys->IsValidIndex(Slot)) return false;
                const int32 Key = (*Keys)[Slot];
                const auto* Material = Link->Materials.Find(Key);
                const auto* Message = Link->MaterialMsgs.Find(Key);
                if (!Cast<UMaterialInstanceDynamic>(Mid) || !Material || Material->Get() != Mid || !Message) return false;
                Part->SetStringField(TEXT("name"), UTF8_TO_TCHAR((*Message)["gltf"]["name"].string().c_str()));
            }
            if (Offline || SaveRoom) Part->SetStringField(TEXT("binding"), Mid->GetPathName());
            FLinearColor Color;
            if (!Mid->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), Color) ||
                !FMath::IsFinite(Color.R) || !FMath::IsFinite(Color.G) || !FMath::IsFinite(Color.B)) return false;
            FList Tint;
            for (float Value : {Color.R, Color.G, Color.B}) Tint.Add(MakeShared<FJsonValueNumber>(Value));
            Part->SetArrayField(TEXT("color"), Tint);
            Part->SetNumberField(TEXT("slot"), Slot);
            Part->SetStringField(TEXT("pixels"), Pixels(Mid, TEXT("BaseMap"), Part, !Link));
            if (Slot == 1)
            {
                Part->SetStringField(TEXT("normal"), Pixels(Mid, TEXT("NormalMap"), Part, !Link));
                Part->SetStringField(TEXT("orm"), Pixels(Mid, TEXT("ORM"), Part, !Link));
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

    static void Camera(FList& Cameras, int64 Parent, AActor* Actor)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->SetNumberField(TEXT("parent"), Parent);
        Row->SetStringField(TEXT("actor"), Actor->GetActorGuid().ToString());
        Cameras.Add(MakeShared<FJsonValueObject>(Row));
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
                (IsMesh && !Geometry(&Link, Pair.Key, Components[0], Item))) return false;
            Items.Add(MakeShared<FJsonValueObject>(Item));
        }
        Report->SetArrayField(TEXT("items"), Items);
        FList Cameras;
        if (Link.Parts.Num() != 2) return false;
        for (const auto& Part : Link.Parts)
        {
            if ((Part.Key != 40 && Part.Key != 41) || !Cast<ACameraActor>(Part.Value.Get()) ||
                Part.Value->GetAttachParentActor() != Link.Alive(Part.Key)) return false;
            Known.Add(Part.Value.Get());
            if (SaveRoom) Camera(Cameras, Part.Key, Part.Value.Get());
        }
        if (SaveRoom) Report->SetArrayField(TEXT("cameras"), Cameras);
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
        if (Stage == 0) FirstSky = Environment;
        if (Stage == 1) RestoredSky = Environment;
        return Write(Report, Root / FString::Printf(TEXT("%d.json"), Stage));
    }

    static bool Write(FRow Report, const FString& File)
    {
        FString Text;
        auto Writer = TJsonWriterFactory<>::Create(&Text);
        const FString Temp = File + TEXT(".tmp");
        return FJsonSerializer::Serialize(Report, Writer) &&
            FFileHelper::SaveStringToFile(Text, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) &&
            IFileManager::Get().Move(*File, *Temp, false);
    }

    static int64 OwnerId(AActor* Actor)
    {
        int64 Id = 0;
        for (const FName& Tag : Actor->Tags)
        {
            FString Value = Tag.ToString();
            if (!Value.RemoveFromStart(TEXT("BlendityId:"))) continue;
            if (Id || !LexTryParseString(Id, *Value) || Id <= 0 || LexToString(Id) != Value) return -1;
        }
        return Id;
    }

    bool ReadLevel(FBlendityLinkClient& Client)
    {
        UWorld* Loaded = GEditor->GetEditorWorldContext().World();
        if (!Loaded || Loaded->WorldType != EWorldType::Editor || Loaded->GetPackage()->GetName() != MapName) return false;
        Finished = true;
        FStaticMeshCompilingManager::Get().FinishAllCompilation();
        auto Report = MakeShared<FJsonObject>();
        Report->SetStringField(TEXT("run"), Offline ? OfflineRun : Request->GetStringField(TEXT("run")));
        Report->SetStringField(TEXT("map"), Loaded->GetPackage()->GetName());
        Report->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
        Report->SetNumberField(TEXT("connections"), Client.RoomConnections);
        Report->SetNumberField(TEXT("messages"), Client.Messages);
        FList Items, Extras, Background, Cameras;
        bool Durable = true;
        for (TActorIterator<AActor> It(Loaded); It; ++It)
        {
            AActor* Actor = *It;
            const int64 Id = OwnerId(Actor);
            TInlineComponentArray<UStaticMeshComponent*> Components(Actor);
            AActor* Parent = Actor->GetAttachParentActor();
            const int64 ParentId = Parent ? OwnerId(Parent) : 0;
            auto Reject = [&](const TCHAR* Reason)
            {
                UE_LOG(LogTemp, Error, TEXT("Room1339 %s owner %lld parent %lld: %s"),
                    *Actor->GetPathName(), Id, ParentId, Reason);
                Extras.Add(MakeShared<FJsonValueString>(Actor->GetPathName()));
                Durable = false;
            };
            auto SavedComponent = [Actor](USceneComponent* Component)
            {
                return IsValid(Component) && Component->GetOuter() == Actor && Component->GetOwner() == Actor &&
                    !Component->HasAnyFlags(RF_Transient);
            };
            auto* RootComponent = Actor->GetRootComponent();
            auto* CameraActor = Cast<ACameraActor>(Actor);
            if (Id || CameraActor)
            {
                UE_LOG(LogTemp, Display, TEXT("Room1339 %s %s owner %lld parent %lld root %s flags %x"),
                    *Actor->GetPathName(), *Actor->GetActorGuid().ToString(), Id, ParentId,
                    *GetPathNameSafe(RootComponent), RootComponent ? uint32(RootComponent->GetFlags()) : 0u);
            }
            if ((Id || CameraActor) && (!SavedComponent(RootComponent) ||
                (Parent && RootComponent->GetAttachParent() != Parent->GetRootComponent())))
            {
                Reject(TEXT("invalid root ownership, flags or attachment"));
                continue;
            }
            if (CameraActor)
            {
                auto* Lens = CameraActor->GetCameraComponent();
                UE_LOG(LogTemp, Display, TEXT("Room1339 camera %s flags %x attached to %s"),
                    *GetPathNameSafe(Lens), Lens ? uint32(Lens->GetFlags()) : 0u,
                    *GetPathNameSafe(Lens ? Lens->GetAttachParent() : nullptr));
                if (!SavedComponent(Lens) || Lens->GetAttachParent() != RootComponent || Id ||
                    Actor->HasAnyFlags(RF_Transient) || Actor->Tags.Num() || (ParentId != 40 && ParentId != 41))
                {
                    Reject(TEXT("invalid camera component or owner attachment"));
                    continue;
                }
                Camera(Cameras, ParentId, Actor);
                continue;
            }
            if (!Id && !Components.Num() && !Actor->ActorHasTag(TEXT("BlendityLiveLink")) &&
                !Actor->GetActorLabel().Contains(TEXT("Stair")) && !Actor->GetAttachParentActor() &&
                !Actor->Tags.Num() && (Offline || Initial.Contains(TWeakObjectPtr<AActor>(Actor))))
            {
                FString Identity = Actor->GetClass()->GetPathName();
                if (!Actor->HasAnyFlags(RF_Transient) && Actor->GetActorGuid().IsValid())
                    Identity += FString::Printf(TEXT(":%s"), *Actor->GetActorGuid().ToString());
                Background.Add(MakeShared<FJsonValueString>(Identity));
                continue;
            }
            auto Item = MakeShared<FJsonObject>();
            const bool IsMesh = Id == 10 || Id == 20 || Id == 30;
            if (Id <= 0 || !Actor->ActorHasTag(TEXT("BlendityLiveLink")) ||
                Actor->HasAnyFlags(RF_Transient) || (Parent && ParentId <= 0) ||
                Components.Num() != int32(IsMesh) || (IsMesh && Components[0] != RootComponent))
            {
                Reject(TEXT("invalid owner, attachment or component count"));
                continue;
            }
            if (IsMesh && !Geometry(nullptr, Id, Components[0], Item))
            {
                Reject(TEXT("invalid mesh geometry, package or material"));
                continue;
            }
            Item->SetNumberField(TEXT("id"), Id);
            Item->SetNumberField(TEXT("parent"), ParentId);
            Item->SetStringField(TEXT("actor"), Actor->GetActorGuid().ToString());
            Item->SetStringField(TEXT("label"), Actor->GetActorLabel());
            Items.Add(MakeShared<FJsonValueObject>(Item));
        }
        Report->SetArrayField(TEXT("items"), Items);
        Report->SetArrayField(TEXT("extras"), Extras);
        Report->SetArrayField(TEXT("background"), Background);
        Report->SetArrayField(TEXT("cameras"), Cameras);
        return Write(Report, Root / (Offline ? TEXT("offline.json") : TEXT("baked.json"))) && (Offline || Durable);
    }

    void SaveLevel(FBlendityLinkClient& Client)
    {
        FString Error;
        if (!Client.BakeScene(Error))
        {
            UE_LOG(LogTemp, Error, TEXT("Room1314 BakeScene failed: %s"), *Error);
            return;
        }
        // Observe the disconnect as delivered. Probe-side cleanup would hide leaked previews.
        if (Client.bHeld && !Client.HasSocket() && !Client.GetApplier() && World.IsValid() &&
            World.Get() == GEditor->GetEditorWorldContext().World() && ReadLevel(Client) &&
            UEditorLoadingAndSavingUtils::SaveMap(World.Get(), MapName))
            FFileHelper::SaveStringToFile(Request->GetStringField(TEXT("run")), *(Root / TEXT("saved.txt")),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }

    void Tick(FBlendityLinkClient& Client)
    {
        if (Finished || !GIsRunning || !FBlendityLinkApplier::EditorReady()) return;
        if (Offline)
        {
            if (!Client.HasSocket() && !Client.GetApplier() && ReadLevel(Client))
                FPlatformMisc::RequestExit(false);
            return;
        }
        if (!World.IsValid() || (!Request && !Stage && World.Get() != GEditor->GetEditorWorldContext().World()))
        {
            if (Request || Stage) return;
            Initial.Reset();
            World = SaveRoom ? UEditorLoadingAndSavingUtils::NewBlankMap(false) :
                GEditor->GetEditorWorldContext().World();
            if (SaveRoom && (!World.IsValid() || !UEditorLoadingAndSavingUtils::SaveMap(World.Get(), MapName)))
            {
                Finished = true;
                FPlatformMisc::RequestExit(false);
                return;
            }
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
            if (SaveRoom) SaveLevel(Client);
            FPlatformMisc::RequestExit(false);
        }
    }
};
