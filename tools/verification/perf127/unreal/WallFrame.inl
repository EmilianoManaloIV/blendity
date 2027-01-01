// SPDX-License-Identifier: GPL-2.0-or-later
// Compiled only into the disposable UE 5.8 measurement plugin.
#include "BlendityProjectSync.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture.h"
#include "LevelEditorViewport.h"
#include "SEditorViewport.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StaticMeshResources.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "DynamicRHI.h"
#include "DerivedDataCacheInterface.h"
#include "Misc/CoreMisc.h"
#include "HAL/FileManager.h"
#include "Widgets/SWindow.h"
#include <atomic>

struct FWallFrame
{
	using FCount = std::atomic<uint64>;
	using FList = TArray<TSharedPtr<FJsonValue>>;
	TSharedRef<FCount, ESPMode::ThreadSafe> Frames = MakeShared<FCount, ESPMode::ThreadSafe>(0);
	FDelegateHandle Handle;
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("BLENDITY_UE_EVIDENCE"));
	int32 Stage = -1;
	uint64 LastRevision = 0, ObservedFrame = 0, ObservedRevision = 0;
	float RenderTime = 0;
	TWeakObjectPtr<UStaticMesh> Observed;
	bool bStarted = false;
	int32 LastMessages = -1;
	double Changed = 0;

	void Stop()
	{
		if (Handle.IsValid() && FSlateApplication::IsInitialized())
			FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(Handle);
	}

	bool Start(FBlendityLinkClient& Client)
	{
		if (!GetDerivedDataCache() || FString(GetDerivedDataCache()->GetGraphName()) != TEXT("BlendityMeasure")) return false;
		if (!FBlendityLinkApplier::EditorReady() || !FSlateApplication::IsInitialized() ||
			!GDynamicRHI || FString(GDynamicRHI->GetName()) != TEXT("D3D12")) return false;
		for (auto* View : GEditor->GetLevelViewportClients())
		{
			if (!View || !View->IsPerspective() || View->Viewport != GEditor->GetActiveViewport()) continue;
			const auto Widget = View->GetEditorViewportWidget();
			if (!Widget.IsValid() || !Widget->GetVisibility().IsVisible()) continue;
			auto& App = FSlateApplication::Get();
			const auto Window = App.FindWidgetWindow(Widget.ToSharedRef());
			if (!Window.IsValid()) continue;
			View->SetViewLocation(FVector(0, -150, 150));
			View->SetViewRotation(FRotator::ZeroRotator);
			View->SetRealtime(true);
			Handle = App.GetRenderer()->OnBackBufferReadyToPresent().AddLambda(
				[Count = Frames, Target = Window.Get()](SWindow& Presented, ISlateViewportProvider&)
				{
					if (&Presented == Target) ++(*Count);
				});
			return Client.ConnectTo(FCString::Atoi(*FPlatformMisc::GetEnvironmentVariable(TEXT("BLENDITY_UE_PORT"))));
		}
		return false;
	}

	static bool Corner(UStaticMesh* Mesh, double& X)
	{
		auto* Data = Mesh->GetRenderData();
		if (!Data || !Data->LODResources.Num()) return false;
		const auto& Lod = Data->LODResources[0];
		const auto& Positions = Lod.VertexBuffers.PositionVertexBuffer;
		if (!Positions.GetAllowCPUAccess()) return false;
		bool bFound = false;
		for (uint32 Index : Lod.IndexBuffer.GetArrayView())
		{
			if (Index >= Positions.GetNumVertices()) return false;
			const FVector3f P = Positions.VertexPosition(Index);
			// C5 vertex zero (-1.50,-1.50,-0.10) maps to (-10,-150,-150) cm.
			if (FMath::Abs(P.X + 10.f) > .001f || FMath::Abs(P.Z + 150.f) > .001f || P.Y >= 0) continue;
			if (bFound && FMath::Abs(X - P.Y / 100.) > .00001) return false;
			X = P.Y / 100.;
			bFound = true;
		}
		return bFound;
	}

	bool Sample(const FBlendityLinkApplier& Link, const TSharedRef<FJsonObject>& Row)
	{
		bool bCamera = false;
		for (auto* View : GEditor->GetLevelViewportClients())
			if (View && View->Viewport == GEditor->GetActiveViewport() && View->IsRealtime() && View->IsPerspective() &&
				View->GetViewLocation().Equals(FVector(0, -150, 150), .01) &&
				View->GetViewRotation().Equals(FRotator::ZeroRotator, .01)) bCamera = true;
		if (!bCamera) return false;
		FList Meshes, Materials, Textures;
		UStaticMeshComponent* Wall = nullptr;
		for (int64 Id : {10,11,12,13,14,15,20,21,22,23})
		{
			auto* A = Cast<AStaticMeshActor>(Link.Alive(Id));
			if (!A || A->IsHiddenEd() || !A->HasAnyFlags(RF_Transient)) return false;
			auto* C = A->GetStaticMeshComponent();
			auto* M = C->GetStaticMesh().Get();
			auto* Mat = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0));
			if (!C->IsRegistered() || !C->IsVisible() || !M || !Mat || M->IsCompiling() ||
				C->GetNumMaterials() != 1 || !M->GetRenderData()) return false;
			Meshes.Add(MakeShared<FJsonValueString>(M->GetPathName()));
			Materials.Add(MakeShared<FJsonValueString>(Mat->GetPathName()));
			auto* Texture = Mat->K2_GetTextureParameterValue(TEXT("BaseMap"));
			if (Texture && !Texture->GetPathName().StartsWith(TEXT("/Engine/")))
				Textures.Add(MakeShared<FJsonValueString>(Texture->GetPathName()));
			else if (Id <= 20) return false;
			if (Id == 10 && A->GetActorLabel() == TEXT("Wall 1")) Wall = C;
		}
		double X = 0;
		if (!Wall || !Corner(Wall->GetStaticMesh().Get(), X) ||
			FMath::Abs(X - (Stage > 0 && Stage <= 10 && Stage % 2 ? -1.49 : -1.50)) > .00001) return false;
		const auto Rev = Link.WallRevision;
		if (Stage > 0 && Stage <= 10 && Rev <= LastRevision) return false;
		if (Stage == 11 && Rev != LastRevision) return false;
		if (Observed.Get() != Wall->GetStaticMesh().Get() || ObservedRevision != Rev)
		{
			Observed = Wall->GetStaticMesh().Get();
			ObservedRevision = Rev;
			RenderTime = Wall->GetLastRenderTimeOnScreen();
			ObservedFrame = 0;
			return false;
		}
		if (Wall->GetLastRenderTimeOnScreen() <= RenderTime) return false;
		const auto Presented = Frames->load();
		if (!ObservedFrame) ObservedFrame = Presented;
		if (Presented <= ObservedFrame) return false;
		Row->SetArrayField(TEXT("meshes"), Meshes);
		Row->SetArrayField(TEXT("materials"), Materials);
		Row->SetArrayField(TEXT("textures"), Textures);
		Row->SetNumberField(TEXT("frame"), double(Presented));
		Row->SetNumberField(TEXT("x"), X);
		Row->SetStringField(TEXT("revision"), LexToString(Rev));
		return true;
	}

	static bool MatchesDisk(const FString& Path, const std::string& Expected)
	{
		TArray<uint8> Bytes;
		return !Expected.empty() && FFileHelper::LoadFileToArray(Bytes, *Path) &&
			size_t(Bytes.Num()) == Expected.size() &&
			FMemory::Memcmp(Bytes.GetData(), Expected.data(), Expected.size()) == 0;
	}

	static bool Recovery(const FBlendityProjectSync& Sync, const TSharedRef<FJsonObject>& Row)
	{
		// Do not expose the pairing code in frame receipts.
		const FString Account = FPlatformMisc::GetEnvironmentVariable(TEXT("BLENDITY_UE_ACCOUNT"));
		if (Account.IsEmpty() || !FPaths::IsSamePath(FPlatformProcess::UserSettingsDir(),
			Account / TEXT("AppData/Local/"))) return false;
		Row->SetStringField(TEXT("roaming"), FPlatformMisc::GetEnvironmentVariable(TEXT("APPDATA")));
		Row->SetStringField(TEXT("local"), FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA")));
		const FString Cache = FPlatformMisc::GetEnvironmentVariable(TEXT("BLENDITY_UE_RECOVERY"));
		const FString Folder = Cache / TEXT("Blendity126") / UTF8_TO_TCHAR(Sync.State.pair.c_str());
		const auto State = Sync.State.save();
		if (Cache.IsEmpty() || !Sync.bReady || Sync.bCollect || Sync.bAwaitMesh || !Sync.State.inventory ||
			!FPaths::IsSamePath(Sync.Path, Folder / TEXT("live.txt")) || !MatchesDisk(Sync.Path, State) ||
			!MatchesDisk(Folder / TEXT("catalog126.bin"), Sync.Checkpoint)) return false;
		Row->SetStringField(TEXT("cache_root"), FPaths::ConvertRelativePathToFull(Cache));
		Row->SetStringField(TEXT("saved"), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()));
		Row->SetStringField(TEXT("graph"), GetDerivedDataCache()->GetGraphName());
		Row->SetNumberField(TEXT("state_bytes"), double(State.size()));
		Row->SetNumberField(TEXT("catalog_bytes"), double(Sync.Checkpoint.size()));
		return true;
	}

	void Tick(FBlendityLinkClient& Client)
	{
		if (Root.IsEmpty()) return;
		if (FPaths::FileExists(Root / TEXT("close")))
		{
			FPlatformMisc::RequestExit(false);
			return;
		}
		Client.bAutoConnect = false;
		if (!bStarted)
		{
			if (!Handle.IsValid()) bStarted = Start(Client);
			return;
		}
		Client.Tick();
		if (Client.Messages != LastMessages)
		{
			LastMessages = Client.Messages;
			Changed = FPlatformTime::Seconds();
		}
		if ((Stage <= 0 || Stage == 11) && FPlatformTime::Seconds() - Changed < .75) return;
		const auto* Link = Client.GetApplier();
		if (!Client.IsConnected() || !Link || !Link->IsCurrent() || !Link->bSynchronized ||
			!Link->ProjectSync || Link->ProjectSync->bFailed || Link->ProjectSync->State.mode.empty() ||
			Link->Seen || Link->bNeedsSync || Link->bPlaying || Link->ProjectSync->Overlays.Num() ||
			!Link->ProjectSync->State.pending.empty() || Link->ProjectSync->bDirty ||
			Link->DirtyMesh.Num() || Link->DirtyCollision.Num() || Link->Deforming.Num() || Stage > 11) return;
		const FString Base = Root / FString::FromInt(Stage);
		FString Nonce;
		if (!FPaths::FileExists(Base + TEXT(".arm")) ||
			!FFileHelper::LoadFileToString(Nonce, *(Base + TEXT(".arm")))) return;
		auto Row = MakeShared<FJsonObject>();
		if (!Sample(*Link, Row)) return;
		if ((Stage == 0 || Stage == 11) && !Recovery(*Link->ProjectSync, Row)) return;
		Row->SetStringField(TEXT("nonce"), Nonce);
		Row->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
		Row->SetStringField(TEXT("dll"), FPaths::ConvertRelativePathToFull(
			FModuleManager::Get().GetModuleFilename(TEXT("BlendityLiveLink"))));
		FString Text;
		auto Writer = TJsonWriterFactory<>::Create(&Text);
		if (!FJsonSerializer::Serialize(Row, Writer) ||
			!FFileHelper::SaveStringToFile(Text, *(Base + TEXT(".tmp")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
			!IFileManager::Get().Move(*(Base + TEXT(".json")), *(Base + TEXT(".tmp")), false)) return;
		LastRevision = Link->WallRevision;
		Observed.Reset();
		++Stage;
	}
};
