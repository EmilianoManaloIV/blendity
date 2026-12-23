// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkApplier.h"
#include "LobbyProbe.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"

// In a disposable blank editor world only. The wrapper must check VG_RESULT before cooking.
static FAutoConsoleCommand BakeLobby(TEXT("Blendity.BakeLobby"), TEXT("Bake verification map"),
    FConsoleCommandDelegate::CreateLambda([] {
        if (FPlatformMisc::GetEnvironmentVariable(TEXT("VG_PHASE")) != TEXT("bake")) return;
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes, *FPlatformMisc::GetEnvironmentVariable(TEXT("VG_STREAM")))) return;
        UWorld* World = GEditor->GetEditorWorldContext().World();
        FBlendityLinkApplier Link(World);
        blendity_link::Stream Stream;
        Stream.feed(Bytes.GetData(), Bytes.Num());
        blendity_link::Message Message;
        ALobbyProbe* Probe = World->SpawnActor<ALobbyProbe>();
        Probe->SetActorLocation(FVector(200, -100, 200));
        for (int32 Index = 0; Index < 3; ++Index)
        {
            if (!Stream.next(Message)) return;
            Link.Apply(Message);
            if (Index == 0) continue;
            Link.Flush();
            if (Link.BakeVolumes() != 1) return;
            if (Index == 1)
            {
                for (TActorIterator<ABlendityVolumeGroup> It(World); It; ++It)
                    if (!It->HasAnyFlags(RF_Transient) && It->GroupId == TEXT("100")) Probe->Group = *It;
                if (!Probe->Group) return;
                auto& Trigger = Probe->Group->LocalBindings.AddDefaulted_GetRef();
                Trigger.Purpose = TEXT("trigger");
                Trigger.Key = TEXT("lobby.bound");
                auto& Audio = Probe->Group->LocalBindings.AddDefaulted_GetRef();
                Audio.Purpose = TEXT("audio");
                Audio.Key = TEXT("lobby.audio");
            }
        }
        Link.ClearVolumePreviews();
        if (UEditorLoadingAndSavingUtils::SaveMap(World, TEXT("/Game/PackagedLobby"))) Probe->Report();
    }));
