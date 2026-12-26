// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef BLENDITY_BAKE_CPU_TEST
#include "CoreMinimal.h"
#include "BlendityLinkBulk.h"
#include "Algo/AllOf.h"
#include "HAL/FileManager.h"
#include "LevelUtils.h"
#include "Runtime/Launch/Resources/Version.h"
#include "Misc/Paths.h"
#include "Async/Async.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/Interface_PostProcessVolume.h"
#include "LightingBuildOptions.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#endif

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace BlendityBake
{
struct Stage
{
	bool Saved, Partition, Lumen, StaticLighting, Mesh, InvalidMesh, Light;
};

const char* Reject(const Stage& S)
{
	if (!S.Saved) return "Use an isolated, clean, saved /Game/BlendityStage/ map without sublevels";
	if (S.Partition) return "World Partition requires a separate build workflow";
	if (S.Lumen) return "Lumen GI or unknown GI settings. Keep dynamic lighting or inspect the atlas";
	if (!S.StaticLighting) return "Precomputed static lighting unavailable";
	if (S.InvalidMesh || !S.Mesh) return "Require saved static mesh and material references with lightmap coordinate 1 and UV2";
	if (!S.Light) return "Require an enabled static or stationary light";
	return nullptr;
}

using Bytes = std::vector<uint8_t>;
constexpr size_t MaxPage = 48 + 2048 * 2048 * 12;
struct Reader
{
	const uint8_t* Data;
	uint32_t Word() const
	{
		return uint32_t(Data[0]) | uint32_t(Data[1]) << 8 | uint32_t(Data[2]) << 16 | uint32_t(Data[3]) << 24;
	}
	uint64_t Id() const { return Word() | uint64_t(Reader{Data + 4}.Word()) << 32; }
	float Scalar() const
	{
		uint32_t Bits = Word();
		float Value;
		std::memcpy(&Value, &Bits, 4);
		return Value;
	}
};

struct Expected { uint64_t Geometry, Placement, Lighting; };
struct Preview
{
	Bytes Bitmap;
	bool Direct = false;
};

// Positive-height 32-bit BMP stores the bottom scanline first, just like BAP1.
// Display-only Reinhard compression followed by the sRGB transfer function.
const char* Inspect(const Bytes& Page, const Bytes& Binding, Expected E, Preview& Out,
                    const std::atomic<bool>& Stop, bool KnownPage = false)
{
	if (Binding.size() != 56 || std::memcmp(Binding.data(), "BAB1", 4)) return "Invalid BAB1";
	const auto B = [&](size_t Offset) { return Reader{Binding.data() + Offset}; };
	if (!E.Geometry || !E.Placement || !E.Lighting || B(12).Id() != E.Geometry ||
	    B(20).Id() != E.Placement || B(28).Id() != E.Lighting) return "Stale revisions";
	// Unreal may compile with finite-math assumptions. Check IEEE exponents as integers.
	for (size_t I = 36; I < 56; I += 4)
		if ((B(I).Word() & 0x7f800000u) == 0x7f800000u) return "Nonfinite binding";
	const float Density = B(36).Scalar();
	if (!(Density > 0)) return "Invalid density";
	for (size_t I : {40u, 44u})
	{
		const float Scale = B(I).Scalar(), Offset = B(I + 8).Scalar();
		if (!(Offset >= 0 && Scale > 0 && Scale <= 1 - Offset && Offset + Scale > Offset))
			return "Invalid atlas rectangle";
	}
	// Cached pages are immutable and indexed by the verified BAB1 page ID.
	if (KnownPage) return nullptr;
	if (Page.size() < 48 || std::memcmp(Page.data(), "BAP1", 4)) return "Invalid BAP1";
	const auto P = [&](size_t Offset) { return Reader{Page.data() + Offset}; };
	const uint32_t Width = P(4).Word(), Height = P(8).Word(), Flags = P(12).Word();
	if (Flags & ~4u) return "Only RGB pages supported. Export without direction or masks";
	for (size_t I = 16; I < 48; I += 8)
		if (P(I).Id()) return "Unexpected mask light";
	if (!Width || Width > 2048 || !Height || Height > 2048 || Page.size() != 48 + Width * Height * 12)
		return "Invalid page size";
	uint64_t Hash = 14695981039346656037ULL;
	for (size_t I = 0; I < Page.size(); ++I)
	{
		if (!(I % 65536) && Stop.load()) return "Cancelled";
		Hash = (Hash ^ Page[I]) * 1099511628211ULL;
	}
	if (!Hash || B(4).Id() != Hash) return "Wrong page";
	Bytes Image(54 + Width * Height * 4, 0);
	auto Put = [&](size_t At, uint32_t Value)
	{
		for (unsigned I = 0; I < 4; ++I) Image[At + I] = uint8_t(Value >> (8 * I));
	};
	Image[0] = 'B';
	Image[1] = 'M';
	Put(2, uint32_t(Image.size()));
	Put(10, 54);
	Put(14, 40);
	Put(18, Width);
	Put(22, Height);
	Image[26] = 1;
	Image[28] = 32;
	for (size_t I = 0; I < Width * Height; ++I)
	{
		if (!(I % 4096) && Stop.load()) return "Cancelled";
		for (size_t C = 0; C < 3; ++C)
		{
			const Reader Sample = P(48 + I * 12 + C * 4);
			if ((Sample.Word() & 0x7f800000u) == 0x7f800000u || Sample.Scalar() < 0)
				return "Invalid linear sample";
			const double X = Sample.Scalar() / (1.0 + Sample.Scalar());
			const double Y = X <= 0.0031308 ? X * 12.92 : 1.055 * std::pow(X, 1.0 / 2.4) - 0.055;
			Image[54 + I * 4 + 2 - C] = uint8_t(Y * 255 + 0.5);
		}
		Image[57 + I * 4] = 255;
	}
	Out.Bitmap.swap(Image);
	Out.Direct = Flags == 4;
	return nullptr;
}

#ifndef BLENDITY_BAKE_CPU_TEST
DEFINE_LOG_CATEGORY_STATIC(LogBlendityBake, Log, All);

// Reuse the standalone inspector. Shared pages need pixel conversion once,
// but each owner must still pass the binding and rectangle checks.
bool DecodeBulkPage(const Bytes& Page, const Bytes& Binding, Bytes& Bitmap)
{
	if (Binding.size() != 56) return false;
	Expected E{Reader{Binding.data()+12}.Id(), Reader{Binding.data()+20}.Id(), Reader{Binding.data()+28}.Id()};
	Preview Result;
	const std::atomic<bool> Stop{false};
	if (!Bitmap.empty()) return !Inspect(Page, Binding, E, Result, Stop, true);
	if (Inspect(Page, Binding, E, Result, Stop)) return false;
	Bitmap.swap(Result.Bitmap);
	return true;
}

static bool EditorReady()
{
	return IsInGameThread() && GEditor && !GEditor->PlayWorld && !GEditor->IsPlaySessionInProgress()
		&& !IsRunningCommandlet();
}

static bool Saved(UPackage* Package)
{
	return Package && !Package->IsDirty() && FPackageName::DoesPackageExist(Package->GetName());
}

static bool SavedMaterialReferences(const UStaticMeshComponent& Renderer)
{
	for (int32 Index = 0; Index < Renderer.GetNumMaterials(); ++Index)
	{
		const UMaterialInterface* Material = Renderer.GetMaterial(Index);
		if (Material && (!Material->IsAsset() || Material->HasAnyFlags(RF_Transient) ||
			!Saved(Material->GetPackage()))) return false;
	}
	return true;
}

static Stage Qualify(UWorld& World)
{
	const AWorldSettings* Settings = World.GetWorldSettings();
	Stage S{};
	S.Partition = World.IsPartitionedWorld();
	const auto* GI = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicGlobalIlluminationMethod"));
	S.Lumen = !GI || GI->GetInt() == EDynamicGlobalIlluminationMethod::Lumen;
#if ENGINE_MAJOR_VERSION > 5 || ENGINE_MINOR_VERSION >= 8
	for (auto& Volume : World.GetPostProcessVolumeIterator())
	{
		const auto Props = Volume.GetProperties();
#else
	for (auto* Volume : World.PostProcessVolumes)
	{
		if (!Volume) continue;
		const auto Props = Volume->GetProperties();
#endif
		if (Props.bIsEnabled && Props.BlendWeight > 0 && Props.Settings &&
		    Props.Settings->bOverride_DynamicGlobalIlluminationMethod &&
		    Props.Settings->DynamicGlobalIlluminationMethod == EDynamicGlobalIlluminationMethod::Lumen)
			S.Lumen = true;
	}
	const auto* Allow = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowStaticLighting"));
	S.StaticLighting = Allow && Allow->GetInt() == 1 && Settings && !Settings->bForceNoPrecomputedLighting;
	S.Saved = World.GetPackage()->GetName().StartsWith(TEXT("/Game/BlendityStage/")) &&
		Saved(World.GetPackage()) && World.GetLevels().Num() == 1 && World.GetStreamingLevels().IsEmpty() &&
		!FLevelUtils::IsLevelLocked(World.PersistentLevel);
	if (!S.Saved || S.Partition || S.Lumen || !S.StaticLighting) return S;

	TSet<UStaticMesh*> Checked;
	for (TActorIterator<AActor> It(&World); It; ++It)
	{
		if (It->IsEditorOnly()) continue;
		for (UActorComponent* Component : It->GetComponents())
		{
			auto* Scene = Cast<USceneComponent>(Component);
			if (!Scene || !Scene->IsRegistered() || Scene->Mobility == EComponentMobility::Movable ||
			    Scene->IsEditorOnly()) continue;
			if (auto* Light = Cast<ULightComponent>(Scene))
			{
				if (It->HasAnyFlags(RF_Transient) || Scene->HasAnyFlags(RF_Transient))
					S.Saved = false;
				S.Light |= Light->IsVisible() && Light->bAffectsWorld && Light->Intensity > 0;
			}
			if (auto* Renderer = Cast<UStaticMeshComponent>(Scene))
			{
				if (Scene->Mobility != EComponentMobility::Static) continue;
				UStaticMesh* Mesh = Renderer->GetStaticMesh();
				if (!Mesh) continue;
				S.Mesh = true;
				S.InvalidMesh |= It->HasAnyFlags(RF_Transient) || Scene->HasAnyFlags(RF_Transient) ||
					!SavedMaterialReferences(*Renderer);
				if (Checked.Contains(Mesh)) continue;
				Checked.Add(Mesh);
				S.InvalidMesh |= Mesh->HasAnyFlags(RF_Transient) || !Saved(Mesh->GetPackage()) ||
					Mesh->IsCompiling() || Mesh->GetNumLODs() < 1 ||
					Mesh->GetLightMapCoordinateIndex() != 1 || Mesh->GetNumTexCoords(0) < 2;
			}
		}
	}
	return S;
}

// Invalidate cancellation ownership whenever another native build starts.
struct NativeJob
{
	TWeakObjectPtr<UWorld> Owner;
	FDelegateHandle Listener;
	~NativeJob() { FEditorDelegates::OnLightingBuildStarted.Remove(Listener); }
};
static NativeJob Native;

static void Run(const TArray<FString>& Args, bool Start)
{
	UWorld* World = EditorReady() ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || World != GWorld.GetReference() || Args.Num() != 1 || World->GetPackage()->GetName() != Args[0] ||
	    GEditor->IsLightingBuildCurrentlyRunning())
	{
		UE_LOG(LogBlendityBake, Warning, TEXT("Specify the current staged map outside Play with no build running"));
		return;
	}
	if (const char* Error = Reject(Qualify(*World)))
	{
		UE_LOG(LogBlendityBake, Warning, TEXT("%s"), UTF8_TO_TCHAR(Error));
		return;
	}
	UE_LOG(LogBlendityBake, Display, TEXT("Eligible for CPU Lightmass preview. Verify UV padding and Swarm availability."));
	if (!Start) return;
	FEditorDelegates::OnLightingBuildStarted.Remove(Native.Listener);
	Native.Owner.Reset();
	GEditor->SetMapBuildCancelled(false);
	GEditor->BuildLighting(FLightingBuildOptions());
	if (GEditor->IsLightingBuildCurrentlyRunning())
	{
		Native.Owner = World;
		Native.Listener = FEditorDelegates::OnLightingBuildStarted.AddLambda([] { Native.Owner.Reset(); });
	}
}

static void Cancel()
{
	if (EditorReady() && Native.Owner.IsValid() && Native.Owner.Get() == GEditor->GetEditorWorldContext().World() &&
	    GEditor->IsLightingBuildCurrentlyRunning())
	{
		GEditor->SetMapBuildCancelled(true);
		UE_LOG(LogBlendityBake, Display, TEXT("Requested Lightmass cancellation. Wait for native completion."));
	}
	else UE_LOG(LogBlendityBake, Warning, TEXT("No Blendity lighting build for this map"));
}

static bool Read(const FString& Path, int64 Limit, Bytes& Result)
{
	TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
	if (!File || File->TotalSize() <= 0 || File->TotalSize() > Limit) return false;
	Result.resize(size_t(File->TotalSize()));
	File->Serialize(Result.data(), int64(Result.size()));
	return !File->IsError();
}

struct AtlasJob
{
	std::atomic<bool> Stop{false};
	TFuture<void> Work;
	~AtlasJob()
	{
		Stop = true;
		if (Work.IsValid()) Work.Wait();
	}
};
static AtlasJob Atlas;

static bool Decimal(const FString& Text, uint64_t& Value)
{
	Value = 0;
	for (TCHAR C : Text)
	{
		if (C < '0' || C > '9' || Value > (UINT64_MAX - (C - '0')) / 10) return false;
		Value = Value * 10 + (C - '0');
	}
	return Value != 0;
}

static void Import(const TArray<FString>& Args)
{
	Expected E{};
	if (!EditorReady() || (Atlas.Work.IsValid() && !Atlas.Work.IsReady()))
	{
		UE_LOG(LogBlendityBake, Warning, TEXT("Inspect outside Play with no atlas inspection running"));
		return;
	}
	if (Args.Num() != 4 || Args[0].IsEmpty() || Args[0].Len() > 64 ||
	    !Algo::AllOf(Args[0], [](TCHAR C) { return C <= 127 && FChar::IsAlnum(C); }) ||
	    !Decimal(Args[1], E.Geometry) || !Decimal(Args[2], E.Placement) || !Decimal(Args[3], E.Lighting))
	{
		UE_LOG(LogBlendityBake, Warning, TEXT("Expected alphanumeric stem and decimal geometry placement lighting IDs"));
		return;
	}
	const FString Base = FPaths::ProjectSavedDir() / TEXT("BlendityAtlas") / Args[0];
	Atlas.Stop = false;
	Atlas.Work = Async(EAsyncExecution::ThreadPool, [Base, E]
	{
		Bytes Binding, Page;
		if (!Read(Base + TEXT(".bab"), 56, Binding) || !Read(Base + TEXT(".bap"), MaxPage, Page))
		{
			UE_LOG(LogBlendityBake, Warning, TEXT("Missing or oversized RGB atlas pair at %s"), *Base);
			return;
		}
		Preview Result;
		if (const char* Error = Inspect(Page, Binding, E, Result, Atlas.Stop))
		{
			UE_LOG(LogBlendityBake, Warning, TEXT("%s"), UTF8_TO_TCHAR(Error));
			return;
		}
		if (Atlas.Stop.load()) return;
		const FString Path = Base + TEXT("-") + FGuid::NewGuid().ToString() + TEXT(".bmp");
		TUniquePtr<FArchive> File(IFileManager::Get().CreateFileWriter(*Path, FILEWRITE_NoReplaceExisting));
		if (!File)
		{
			UE_LOG(LogBlendityBake, Warning, TEXT("Cannot create preview"));
			return;
		}
		File->Serialize(Result.Bitmap.data(), int64(Result.Bitmap.size()));
		if (!File->Close() || File->IsError() || Atlas.Stop.load())
		{
			File.Reset();
			IFileManager::Get().Delete(*Path);
			UE_LOG(LogBlendityBake, Warning, TEXT("Cancelled or failed preview write"));
			return;
		}
		UE_LOG(LogBlendityBake, Display, TEXT("Tone-mapped page (%s), no GI applied. Open %s"),
			Result.Direct ? TEXT("includes direct") : TEXT("indirect only"), *FPaths::ConvertRelativePathToFull(Path));
	});
}

static FAutoConsoleCommand CheckCommand(TEXT("Blendity.Bake.Check"), TEXT("Check staged map by package name"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) { Run(Args, false); }));
static FAutoConsoleCommand BuildCommand(TEXT("Blendity.Bake.Build"), TEXT("Build CPU Lightmass on named staged map"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) { Run(Args, true); }));
static FAutoConsoleCommand CancelCommand(TEXT("Blendity.Bake.Cancel"), TEXT("Cancel own native build"),
	FConsoleCommandDelegate::CreateStatic(&Cancel));
static FAutoConsoleCommand InspectCommand(TEXT("Blendity.Atlas.Inspect"), TEXT("Stem Geometry Placement Lighting"),
	FConsoleCommandWithArgsDelegate::CreateStatic(&Import));
static FAutoConsoleCommand StopCommand(TEXT("Blendity.Atlas.Cancel"), TEXT("Cancel atlas inspection"),
	FConsoleCommandDelegate::CreateLambda([] { Atlas.Stop = true; }));
#endif
}
