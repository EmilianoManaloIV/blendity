// SPDX-License-Identifier: GPL-2.0-or-later
// Included at the end of the staged LinkCatalogStore.cpp only.
#include "BlendityLinkClient.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"

struct FPair1335
{
    FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    FString PairFile = FPaths::ProjectSavedDir() / TEXT("BlendityPair126.txt");
    FString Run;
    std::string Report, Destination, FirstSession;
    TWeakObjectPtr<UStaticMeshComponent> Edited;
    uint64 Epoch = 0;
    bool Started = false, Connecting = false, Finished = false;

    bool Authorized()
    {
        FString Approval;
        return FPaths::IsSamePath(Root, TEXT("@PROJECT@")) &&
            FParse::Value(FCommandLine::Get(), TEXT("Pair1335="), Run) && Run == TEXT("@RUN@") &&
            FFileHelper::LoadFileToString(Approval, *(Root / TEXT("approval.txt"))) && Approval == Run &&
            !FPaths::FileExists(FPaths::ProjectSavedDir() / TEXT("BlendityExpire126.txt"));
    }

    void End(bool Ok, bool Cold = false)
    {
        Finished = true;
        if (Ok)
        {
            const FString Output = Run + TEXT("\n") + UTF8_TO_TCHAR(Report.c_str());
            FFileHelper::SaveStringToFile(Output, *(Root / (Cold ? TEXT("cold.txt") : TEXT("live-report.txt"))),
                FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        }
        else UE_LOG(LogTemp, Error, TEXT("Pair1335 failed after %s"), UTF8_TO_TCHAR(Report.c_str()));
        FPlatformMisc::RequestExit(false);
    }

    bool Reopen()
    {
        FBlendityProjectSync Sync;
        Wire1319::Catalog Catalog;
        std::string Bytes;
        if (!Sync.Open(PairFile) || !Wire1319::read_catalog(CatalogFile1319(Sync.Path), Bytes) ||
            !Decode1319(Bytes, Sync.State.pair, Catalog) || Catalog.epoch != Sync.State.inventory ||
            !Catalog.meshes.count(30) || !Catalog.meshes.count(10) || Catalog.event != 1 ||
            !Sync.State.records.count(30) || !Sync.State.records.count(10)) return false;
        const auto& Ramp = Sync.State.records.at(30);
        const auto& Room = Sync.State.records.at(10);
        Report = Catalog.destination + "\n" + std::to_string(Catalog.epoch) + "\nunlinked 30 retained 10\n";
        return Ramp.source && Ramp.unlinked && !Ramp.deleted && !Ramp.missing &&
            Room.source && !Room.unlinked && !Room.deleted && !Room.missing;
    }

    // Exercise a recovery move on a copy, interrupt after writing pending bytes.
    bool Interrupt(FBlendityProjectSync& Sync, Wire1319::Catalog Copy)
    {
        auto State = Sync.State;
        auto& Record = State.records[30];
        Record.source = false;
        Record.deleted = true;
        Record.root = ++State.inventory;
        Copy.users.erase(30);
        if (!Copy.reconcile(State, 100, 7, false) || Copy.meshes.at(30).removed != Record.root) return false;
        bool Reached = false;
        const auto File = CatalogFile1319(Sync.Path);
        std::string Original;
        return !Wire1319::commit_catalog(File, Sync.Checkpoint, Seal1319(Copy.save()),
            [&] { Reached = true; return false; }) && Reached &&
            Wire1319::read_catalog(File, Original) && Original == Sync.Checkpoint;
    }

    // No client tick between mode injection and draining both lines. Any failure ends the trial.
    bool Reverse(FBlendityLinkApplier& Link, FBlendityProjectSync& Sync)
    {
        FString Reason;
        if (Sync.Request(Link, Reason) || !Link.Outbound.empty()) return false;
        Sync.State.mode = "two_way";
        if (!Sync.Request(Link, Reason) || Sync.ConfirmOwner != 30 || !Link.Outbound.empty() ||
            !Sync.Request(Link, Reason) || Sync.RequestedOwner != 30) return false;
        Report += Link.Outbound;
        Link.Outbound.clear();
        Sync.Revalidate(Link, true);
        Report += Link.Outbound;
        Link.Outbound.clear();
        Sync.State.mode = "protect";
        return !Sync.RequestedOwner;
    }

    bool Exercise(FBlendityLinkApplier& Link, FBlendityProjectSync& Sync)
    {
        Wire1319::Catalog Catalog;
        FString Reason;
        if (!Authorized() || !Link.CanWrite(Reason) || Sync.State.mode != "protect" || Sync.Days != 7 ||
            !Decode1319(Sync.Checkpoint, Sync.State.pair, Catalog) || Catalog.epoch <= Epoch ||
            Catalog.event != (Epoch ? 1u : 0u) || Catalog.users.size() != Sync.State.records.size() ||
            !Catalog.meshes.count(30) || !Catalog.meshes.count(10) || !Catalog.meshes.count(20) ||
            Sync.ProbeReady.empty() || Sync.ProbeReady != Catalog.line(Sync.State, Link.GetSession())) return false;
        if (Catalog.users.size() != 10) return false;
        for (int64 Id : {10, 11, 12, 20, 21, 22, 23, 30, 40, 41})
            if (!Catalog.users.count(Id) || !Link.Alive(Id)) return false;
        const bool Restore = !Epoch;
        const auto SessionId = Link.GetSession()["session"].str;
        if (!Restore && (Destination != Catalog.destination || FirstSession == SessionId)) return false;
        Epoch = Catalog.epoch;
        Destination = Catalog.destination;
        FirstSession = SessionId;
        Report += Sync.ProbeReady;
        if (Restore && !Interrupt(Sync, Catalog)) return false;
        auto* Ramp = Cast<AStaticMeshActor>(Link.Alive(30));
        auto* Room = Cast<AStaticMeshActor>(Link.Alive(10));
        if (!Ramp || !Room || Room == Ramp || Ramp->GetWorld() != Link.GetWorld() ||
            !Ramp->HasAnyFlags(RF_Transient) || !Ramp->ActorHasTag(TEXT("BlendityId:30")) ||
            !Ramp->ActorHasTag(TEXT("BlendityLiveLink")) || Ramp->ActorHasTag(TEXT("BlendityLocalOverride")) ||
            !Ramp->GetStaticMeshComponent()->GetStaticMesh()) return false;
        auto* Body = Room->GetStaticMeshComponent();
        auto* Mesh = Body->GetStaticMesh().Get();
        auto* Material = Body->GetMaterial(0);
        if (!Mesh || !Material) return false;
        if (Restore)
        {
            if (Body->ComponentHasTag(TEXT("PairLocalEdit"))) return false;
            Edited = Body;
            Body->ComponentTags.Add(TEXT("PairLocalEdit"));
        }
        else if (Edited.Get() != Body || !Body->ComponentHasTag(TEXT("PairLocalEdit"))) return false;
        if (!Link.GetWorld()->DestroyActor(Ramp, false, false) || Link.Alive(30)) return false;
        Sync.Cursor = 29;
        if (Sync.Poll(Link) || Sync.bFailed || !Sync.State.records[30].missing) return false;
        if (!Restore && !Reverse(Link, Sync)) return false;
        if (!Link.ResolveMissing126(Restore, Reason) || Sync.bRestart != Restore ||
            Sync.State.records[30].missing || Sync.State.records[30].unlinked == Restore ||
            Link.Alive(10) != Room || Body->GetStaticMesh().Get() != Mesh || Body->GetMaterial(0) != Material ||
            !Body->ComponentHasTag(TEXT("PairLocalEdit"))) return false;
        if (!Restore) Body->ComponentTags.Remove(TEXT("PairLocalEdit"));
        Report += Restore ? "interrupted restore retained\n" : "cancelled unlink retained\n";
        return true;
    }

    void Tick(FBlendityLinkClient& Client)
    {
        Client.bAutoConnect = false;
        if (Finished || !GIsRunning || !FBlendityLinkApplier::EditorReady()) return;
        if (!Started)
        {
            Started = true;
            if (!Authorized() || Client.HasSocket()) return End(false);
            if (FParse::Param(FCommandLine::Get(), TEXT("Cold1335"))) return End(Reopen(), true);
            const FString Temp = Root / TEXT("ready1335.part");
            const FString Ready = Root / TEXT("ready1335.txt");
            if (!FFileHelper::SaveStringToFile(Run, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
                !IFileManager::Get().Move(*Ready, *Temp, false)) return End(false);
        }
        if (!Connecting)
        {
            const FString File = Root / TEXT("port1335.txt");
            if (!FPaths::FileExists(File)) return;
            FString Ticket;
            if (!Authorized() || Client.HasSocket() || !FPaths::FileExists(PairFile) ||
                !FFileHelper::LoadFileToString(Ticket, *File)) return End(false);
            const FString Digits = Ticket.Mid(Run.Len() + 1);
            const int32 Port = FCString::Atoi(*Digits);
            if (Port < 1 || Port > 65535 || Ticket != Run + TEXT(":") + FString::FromInt(Port) ||
                !Client.ConnectTo(Port)) return End(false);
            Connecting = true;
        }
        Client.Tick();
        if (!Client.IsConnected() || !Client.Applier) return;
        auto& Link = *Client.Applier;
        auto* Sync = Link.ProjectSync.Get();
        if (!Sync || Sync->bFailed) return End(false);
        if (!Sync->bReady || Sync->bRestart || !Link.Outbound.empty()) return;
        const bool Final = Epoch != 0;
        if (!Exercise(Link, *Sync)) return End(false);
        if (Final) End(true);
    }
};

void TickPair1335(FBlendityLinkClient& Client)
{
    static FPair1335 Probe;
    Probe.Tick(Client);
}
