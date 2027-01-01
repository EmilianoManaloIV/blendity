// SPDX-License-Identifier: GPL-2.0-or-later
// The connection (task 0277). See BlendityLinkClient.h.
#include "BlendityLinkClient.h"
#include "BlendityProjectSync.h"

#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "IPAddress.h"
#include "Misc/EngineVersion.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace
{
constexpr double BudgetSeconds = 0.020;
constexpr double WatchSeconds = 2.0;
constexpr double ConnectSeconds = 0.5;
}

FBlendityLinkClient::~FBlendityLinkClient()
{
	Disconnect();
}

bool FBlendityLinkClient::ConnectTo(int32 InPort, const FString& Scene)
{
	Disconnect(Status);
	if (InPort < 1 || InPort > 65535)
	{
		Status = TEXT("The port must be 1 to 65535.");
		return false;
	}
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	FSocket* S = Subsystem->CreateSocket(NAME_Stream, TEXT("Blendity Live Link"), false);
	if (!S)
	{
		Status = TEXT("Couldn't make a socket.");
		return false;
	}
	S->SetNonBlocking(true);
	S->SetNoDelay(true);
	TSharedRef<FInternetAddr> Addr = Subsystem->CreateInternetAddr();
	bool bValid = false;
	Addr->SetIp(TEXT("127.0.0.1"), bValid);
	Addr->SetPort(InPort);
	S->Connect(*Addr);  // (non-blocking: FinishConnect sees it through)
	Socket = S;
	bPending = true;
	PendingSince = FPlatformTime::Seconds();
	PendingScene = Scene;
	Port = InPort;
	Status = FString::Printf(TEXT("Connecting to 127.0.0.1:%d..."), InPort);
	return true;
}

void FBlendityLinkClient::Disconnect(const FString& Why)
{
	if (Socket)
	{
		Socket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Socket);
	}
	Socket = nullptr;
	bPending = false;
	bResume = false;
	bRetirePending = Applier.IsValid();
	if (bRetirePending && FBlendityLinkApplier::EditorReady()) RetireSession();
	Stream = {};
	Status = Why;
}

void FBlendityLinkClient::RetireSession()
{
	bRetirePending = false;
	// Keep the last saved level and observe successful saves while disconnected.
	if (Applier->ProjectSync && Applier->ProjectSync->SavedReferences)
		SavedReferences = Applier->ProjectSync->SavedReferences;
	Applier->ResetFeatures();
	Applier->Session = {};
	Applier->ClearVolumePreviews();
}

void FBlendityLinkClient::Shutdown()
{
	Disconnect();
	if (Applier)
	{
		if (FBlendityLinkApplier::EditorReady())
			Applier->ClearPreviews();
		else
			Applier->World.Reset();  // destructor must not edit a locked, playing or tearing-down world
	}
	Applier.Reset();
	SavedReferences.Reset();
	bRetirePending = false;
}

void FBlendityLinkClient::Hold()
{
	Disconnect(TEXT("Disconnected (Connect to follow Blendity again)"));
	bHeld = true;
}

bool FBlendityLinkClient::TryAutoConnect()
{
	if (Socket)
		return true;
	blendity_link::Endpoint Found;
	const bool bFound = blendity_link::read_discovery(blendity_link::discovery_path(), Found);
	const int32 Use = ManualPort > 0 ? ManualPort : bFound ? Found.port : 0;
	if (Use == 0)
	{
		Status = TEXT("Waiting for Blendity... (start it, or Window > Live Link > Start)");
		return false;
	}
	return ConnectTo(Use, bFound ? FString(UTF8_TO_TCHAR(Found.scene.c_str())) : FString());
}

void FBlendityLinkClient::FinishConnect()
{
	const ESocketConnectionState State = Socket->GetConnectionState();
	if (State == SCS_Connected)
	{
		bPending = false;
		Applier = MakeUnique<FBlendityLinkApplier>(GEditor->GetEditorWorldContext().World());
		const std::string Hello = Applier->Hello(TCHAR_TO_UTF8(*(TEXT("Unreal ") + FEngineVersion::Current().ToString(EVersionComponent::Patch))));
		if (Applier->ProjectSync) Applier->ProjectSync->SavedReferences = MoveTemp(SavedReferences);
		else SavedReferences.Reset();
		int32 Sent = 0;
		if (Hello.empty() || !Socket->Send((const uint8*)Hello.data(), (int32)Hello.size(), Sent) || Sent != (int32)Hello.size())
		{
			Disconnect(TEXT("Blendity could not send the receiver capabilities"));
			return;
		}
		Stream = blendity_link::Stream();
		Messages = 0;
		bHeld = false;
		Status = PendingScene.IsEmpty() ? FString::Printf(TEXT("Connected to 127.0.0.1:%d"), Port) : FString::Printf(TEXT("Connected to Blendity (%s)"), *PendingScene);
		return;
	}
	if (State != SCS_ConnectionError && FPlatformTime::Seconds() - PendingSince < ConnectSeconds)
		return;
	Disconnect(bAutoConnect ? FString::Printf(TEXT("Waiting for Blendity... (port %d not answering)"), Port) : FString(TEXT("Couldn't connect. Start Live Link in Blendity first.")));
}

bool FBlendityLinkClient::ReadSome()
{
	uint32 Pending = 0;
	if (!Socket->HasPendingData(Pending))
	{
		/* Closed: readable with nothing to read (the peer's end of stream). A non-blocking Recv can't say it - with
		 * nothing yet it also succeeds with 0 bytes, which dropped a quiet link every moment (round 318's live test). */
		const bool bReadable = Socket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::Zero());
		const bool bClosed = Socket->GetConnectionState() != SCS_Connected || (bReadable && !Socket->HasPendingData(Pending));
		if (bClosed)
			Disconnect(bAutoConnect ? TEXT("Blendity closed the connection - waiting for it again") : TEXT("Blendity closed the connection"));
		return false;
	}
	Chunk.SetNumUninitialized(FMath::Min<uint32>(Pending, 1u << 20));
	int32 Read = 0;
	if (!Socket->Recv(Chunk.GetData(), Chunk.Num(), Read) || Read <= 0)
	{
		Disconnect(TEXT("Blendity closed the connection"));
		return false;
	}
	Stream.feed(Chunk.GetData(), (size_t)Read);
	return true;
}

FString FBlendityLinkClient::BakeVolumes()
{
	FString Reason;
	if (bResume || !IsConnected() || !Applier) return TEXT("Connect to Blendity first.");
	if (!Applier->CanWrite(Reason)) return Reason;
	return FString::Printf(TEXT("%d volume groups baked or updated."), Applier->BakeVolumes());
}

FString FBlendityLinkClient::RunAction(FBlendityLinkApplier::FRun Run)
{
	FString Result;
	if (!Run || bResume || !IsConnected() || !Applier) return TEXT("Connect to Blendity first.");
	if (!Applier->CanWrite(Result)) return Result;
	const bool bOk = Run(*Applier, Result);
	if (!bOk) return TEXT("Action refused. ") + Result;
	return Result.IsEmpty() ? FString(TEXT("Action completed.")) : Result;
}

void FBlendityLinkClient::Tick()
{
	// Do not mutate the level during PIE, a save, or a lock. Discard accumulated
	// deltas on resume and request a fresh snapshot, even for a manual connection.
	if (!FBlendityLinkApplier::EditorReady())
	{
		bResume = Socket != nullptr;
		Status = TEXT("Waiting for an unlocked editor level outside Play and save.");
		return;
	}
	if (bRetirePending) RetireSession();
	if (Applier && !Applier->IsCurrent())
	{
		Applier->ClearPreviews();
		Applier.Reset();
		bResume = Socket != nullptr;
	}
	if (IsConnected() && Applier && Applier->ProjectSync && Applier->ProjectSync->Poll(*Applier))
		bResume = true;
	if (bResume)
	{
		ConnectTo(Port, PendingScene);
		return;
	}
	if (IsConnected() && Applier)
		Applier->Settle();  // (round 318: collision back on a mesh that stopped deforming)
	if (!Socket)
	{
		const double Now = FPlatformTime::Seconds();
		if (bAutoConnect && !bHeld && Now >= NextWatch)
		{
			NextWatch = Now + WatchSeconds;
			TryAutoConnect();
		}
		return;
	}
	if (bPending)
	{
		FinishConnect();
		return;
	}
	if (!Applier->Outbound.empty())
	{
		int32 Count = 0;
		const int32 Remaining = static_cast<int32>(Applier->Outbound.size()) - Applier->SentBytes;
		const uint8* Data = reinterpret_cast<const uint8*>(Applier->Outbound.data());
		if (!Socket->Send(Data + Applier->SentBytes, Remaining, Count))
		{
			Disconnect(TEXT("Edit transmission interrupted. Check the sender before retrying."));
			return;
		}
		Applier->SentBytes += Count;
		if (Count == Remaining)
		{
			Applier->Outbound.clear();
			Applier->SentBytes = 0;
		}
	}
	const double Start = FPlatformTime::Seconds();
	double Limit = BudgetSeconds;
	if (Applier->ImportingSnapshot() && FSlateApplication::IsInitialized())
	{
		const auto& Slate = FSlateApplication::Get();
		Limit = Slate.GetCurrentTime() - Slate.GetLastUserInteractionTime() < 0.25 ? 0.004 : 0.028;
	}
	blendity_link::Message M;
	// Apply backpressure rather than dropping receipts or growing the return queue.
	while (Socket && Applier->Outbound.size() < 65536 && FPlatformTime::Seconds() - Start < Limit)
	{
		if (Stream.next(M))
		{
			if (M.type == "ll125" && Applier->SentBytes)
			{
				Disconnect(TEXT("Session changed during an edit. Reconnect to resync."));
				return;
			}
			Applier->Apply(M);
			Messages++;
			continue;
		}
		if (Stream.framing_error())
		{
			Disconnect(TEXT("Invalid Live Link frame. Reconnect to resync."));
			return;
		}
		if (!ReadSome())
			break;
	}
	if (IsConnected() && Applier) Applier->Flush();
}
