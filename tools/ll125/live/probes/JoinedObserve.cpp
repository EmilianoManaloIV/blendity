// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkClient.h"
#include "GameFramework/Actor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/LineBatchComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"

static FAutoConsoleCommand JoinedObserve(TEXT("Blendity.JoinedProbe"), TEXT("Scratch live inspection"),
 FConsoleCommandDelegate::CreateLambda([] {
    static FBlendityLinkClient Client;
    static bool Started = false;
    static int32 Step = 1;
    const FString Dir = FPlatformMisc::GetEnvironmentVariable(TEXT("LL_RUN"));
    if (Dir.IsEmpty()) return;
    Client.bAutoConnect = false;
    if (FPaths::FileExists(Dir / TEXT("done"))) {
        Client.Disconnect();
        return;
    }
    if (!Started) {
        Started = Client.ConnectTo(FCString::Atoi(*FPlatformMisc::GetEnvironmentVariable(TEXT("LL_PORT"))));
        return;
    }
    Client.Tick();
    auto* App = Client.GetApplier();
    if (!App || !Client.IsConnected() ||
        !FPaths::FileExists(Dir / FString::Printf(TEXT("read%d"), Step))) return;
    AActor* Box = App->FindByName(TEXT("LL1130Box"));
    if (!Box) return;
    const FString Session(UTF8_TO_TCHAR(App->GetSession()["session"].str.c_str()));
    if (Session.IsEmpty()) return;
    const auto Now = FDateTime::UtcNow();
    FString Extra;
    int32 SkyCount = 0, ActiveGroups = 0, GrayGroups = 0;
    float Power = -1, Fov = -1;
    FLinearColor SkyColor = FLinearColor::Black, Ground = FLinearColor::Black;
    AActor* CameraOwner = App->FindByName(TEXT("LL1130Camera"));
    for (TActorIterator<AActor> It(Box->GetWorld()); It; ++It) {
        if (auto* Sky = It->FindComponentByClass<USkyLightComponent>(); Sky && Sky->IsVisible()) {
            ++SkyCount;
            Power = Sky->Intensity;
            SkyColor = Sky->GetLightColor();
            Ground = Sky->LowerHemisphereColor;
        }
        if (auto* Cam = It->FindComponentByClass<UCameraComponent>();
            Cam && CameraOwner && It->GetAttachParentActor() == CameraOwner) Fov = Cam->FieldOfView;
        if (auto* Light = It->FindComponentByClass<ULightComponent>(); Light && Light->IsVisible()) {
            if (!Extra.IsEmpty()) Extra += TEXT(",");
            Extra += FString::SanitizeFloat(Light->Intensity);
        }
        if (It->GetActorLabel().StartsWith(TEXT("Volume Preview: "))) {
            auto* Lines = It->FindComponentByClass<ULineBatchComponent>();
            if (Lines && Lines->BatchedLines.Num()) {
                if (Lines->BatchedLines[0].Color.Equals(FLinearColor::Gray)) ++GrayGroups;
                else ++ActiveGroups;
            }
        }
    }
    auto* Component = Box->FindComponentByClass<UStaticMeshComponent>();
    const UStaticMesh* Mesh = Component ? Component->GetStaticMesh().Get() : nullptr;
    const int32 VertexCount = Mesh ? Mesh->GetNumVertices(0) : -1;
    FString Row = FString::Printf(
        TEXT("{\"session\":\"%s\",\"x\":%.6f,\"victim\":%s,\"objects\":%d,\"ms\":%lld}"),
        *Session, FMath::Abs(Box->GetActorLocation().Y)/100.,
        App->FindByName(TEXT("LL1130Delete")) ? TEXT("true") : TEXT("false"),
        App->ObjectCount(), static_cast<long long>(Now.ToUnixTimestamp()*1000 + Now.GetMillisecond()));
    Row.RemoveFromEnd(TEXT("}"));
    Row += FString::Printf(TEXT(",\"skyCount\":%d,\"strength\":%f,\"sky\":[%f,%f,%f],\"ground\":[%f,%f,%f],")
        TEXT("\"lights\":[%s],\"horizontalFov\":%f,\"vertices\":%d,\"groups\":[%d,%d]}"),
        SkyCount, Power, SkyColor.R, SkyColor.G, SkyColor.B, Ground.R, Ground.G, Ground.B,
        *Extra, Fov, VertexCount, ActiveGroups, GrayGroups);
    if (FFileHelper::SaveStringToFile(Row, *(Dir / FString::Printf(TEXT("unreal%d.json"), Step)),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) ++Step;
 }));
