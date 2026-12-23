// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkClient.h"
#include "GameFramework/Actor.h"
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
    const auto Row = FString::Printf(
        TEXT("{\"session\":\"%s\",\"x\":%.6f,\"victim\":%s,\"objects\":%d,\"ms\":%lld}"),
        *Session, FMath::Abs(Box->GetActorLocation().Y)/100.,
        App->FindByName(TEXT("LL1130Delete")) ? TEXT("true") : TEXT("false"),
        App->ObjectCount(), static_cast<long long>(Now.ToUnixTimestamp()*1000 + Now.GetMillisecond()));
    if (FFileHelper::SaveStringToFile(Row, *(Dir / FString::Printf(TEXT("unreal%d.json"), Step)),
        FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) ++Step;
 }));
