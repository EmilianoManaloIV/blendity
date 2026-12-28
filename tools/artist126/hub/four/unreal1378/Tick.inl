// SPDX-License-Identifier: GPL-2.0-or-later
// Replaces only the disposable P4 ticker. Capture, geometry and bake stay in FRoom126.
    FString Mode, Run, Phase;
    int32 Step = 0;
    int32 Previous = 0;
    int32 Connections = 0;
    double Sender = 0;
    double Port = 0;
    bool Ready = false;
    FRow DurableReport;

    void Stop()
    {
        Finished = true;
        FPlatformMisc::RequestExit(false);
    }

    bool Publish(FRow Report)
    {
        Report->SetStringField(TEXT("phase"), Phase);
        Report->SetStringField(TEXT("run"), Run);
        Report->SetObjectField(TEXT("request"), Request);
        return Write(Report, Root / (Phase + TEXT(".result.json")));
    }

    void Tick(FBlendityLinkClient& Client)
    {
        if (Finished) return;
        if (IFileManager::Get().FileExists(*(Root / TEXT("abort")))) return Stop();
        if (!GIsRunning || !FBlendityLinkApplier::EditorReady()) return;
        UWorld* Current = GEditor->GetEditorWorldContext().World();
        if (!Current || Current->WorldType != EWorldType::Editor) return;
        if (!Ready)
        {
            if (!FParse::Value(FCommandLine::Get(), TEXT("FourMode="), Mode) ||
                !FParse::Value(FCommandLine::Get(), TEXT("FourRun="), Run) ||
                (Offline ? Mode != TEXT("offline") || OfflineRun != Run :
                    !SaveRoom || (Mode != TEXT("live") && Mode != TEXT("clean")))) return Stop();
            if (Offline && Current->GetPackage()->GetName() != MapName) return;
            World = Offline ? Current : UEditorLoadingAndSavingUtils::NewBlankMap(false);
            if (!World.IsValid() || (!Offline && !UEditorLoadingAndSavingUtils::SaveMap(World.Get(), MapName)))
                return Stop();
            for (TActorIterator<AActor> It(World.Get()); It; ++It) Initial.Add(TWeakObjectPtr<AActor>(*It));
            FRow Startup = MakeShared<FJsonObject>();
            Startup->SetStringField(TEXT("run"), Run);
            Startup->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
            if (!Write(Startup, Root / (Mode + TEXT(".ready")))) return Stop();
            Ready = true;
            return;
        }
        if (Current != World.Get() || Current->GetPackage()->GetName() != MapName) return Stop();
        if (!Request && Step && !Client.IsConnected()) return Stop();
        const bool Clean = Mode == TEXT("clean");
        if (!Request)
        {
            const TCHAR* Steps[] = {TEXT("initial"), TEXT("changed"), TEXT("reconnect"), TEXT("deleted"), TEXT("saved")};
            Phase = Offline ? TEXT("reopened") : Clean ? TEXT("clean") : Steps[Step];
            FString Input;
            if (!FFileHelper::LoadFileToString(Input, *(Root / (Phase + TEXT(".request.json"))))) return;
            auto Reader = TJsonReaderFactory<>::Create(Input);
            if (!FJsonSerializer::Deserialize(Reader, Request) || !Request ||
                Request->GetStringField(TEXT("run")) != Run || Request->GetStringField(TEXT("phase")) != Phase)
                return Stop();
            double RequestedPort = 0, RequestedSender = 0;
            if (!Request->TryGetNumberField(TEXT("port"), RequestedPort) ||
                !Request->TryGetNumberField(TEXT("sender"), RequestedSender)) return Stop();
            if (!Step)
            {
                Port = RequestedPort;
                Sender = RequestedSender;
            }
            if (Port != RequestedPort || Sender != RequestedSender) return Stop();
            if (Offline)
            {
                if (!Port && !Sender && !Client.HasSocket() && !Client.GetApplier() && ReadLevel(Client)) Publish(DurableReport);
                return Stop();
            }
            if (Port < 1 || Port > 65535 || int32(Port) != Port || Sender <= 0) return Stop();
            Stage = Clean ? 2 : Step < 2 ? 0 : Step - 1;
            LastCount = -1;
            if (Step == 0 || Step == 2)
            {
                if (!Client.ConnectTo(int32(Port))) return Stop();
                Previous = 0;
                return;
            }
        }
        if (!Client.IsConnected() || !Client.GetApplier()) return;
        if (Client.RoomConnections != (Step < 2 ? 1 : 2)) return Stop();
        Connections = Client.RoomConnections;
        if (Step == 4)
        {
            if (Client.Messages != Previous) return Stop();
            SaveLevel(Client);
            if (DurableReport && IFileManager::Get().FileExists(*(Root / TEXT("saved.txt"))))
                Publish(DurableReport);
            return Stop();
        }
        if (LastCount != Client.Messages)
        {
            Changed = FPlatformTime::Seconds();
            LastCount = Client.Messages;
        }
        if (LastCount <= Previous || FPlatformTime::Seconds() - Changed < 0.35 ||
            !Capture(*Client.GetApplier(), LastCount)) return;
        if (Clean) return Stop();
        Previous = LastCount;
        Request.Reset();
        ++Step;
    }
};
