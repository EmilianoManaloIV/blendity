// SPDX-License-Identifier: GPL-2.0-or-later
#include "CoreMinimal.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

#include "Async/Async.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CanvasTypes.h"
#include "Containers/Ticker.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineModule.h"
#include "FinalPostProcessSettings.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "LegacyScreenPercentageDriver.h"
#include "Math/InverseRotationMatrix.h"
#include "Math/OrthoMatrix.h"
#include "Math/PerspectiveMatrix.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIGPUReadback.h"
#include "RenderCommandFence.h"
#include "RenderUtils.h"
#include "RendererInterface.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "PixelFormat.h"
#include "Misc/EngineVersion.h"
#include "Misc/SecureHash.h"
#include "TextureResource.h"
#include "Misc/CoreDelegates.h"
#include "RenderingThread.h"
#include "SceneView.h"
#include "UObject/StrongObjectPtr.h"

namespace BlendityRender
{
DEFINE_LOG_CATEGORY_STATIC(LogBlendityCapture, Log, All);

struct FShot
{
	FString Profile;
	int32 Width, Height, X, Y, W, H;
	double Lens, Sensor, EV, Fog, Bloom, Vignette;

	bool Parse(const TArray<FString>& Args)
	{
		if (Args.Num() != 13)
			return false;
		Profile = Args[0];
		if (Profile != TEXT("UnrealStatic") && Profile != TEXT("UnrealLumen") && Profile != TEXT("UnrealPath"))
			return false;
		int32 Index = 1;
		for (int32* Field : {&Width, &Height, &X, &Y, &W, &H})
		{
			const FString& Token = Args[Index++];
			if (Token.IsEmpty() || Token.Len() > 4)
				return false;
			for (TCHAR C : Token)
				if (C < '0' || C > '9')
					return false;
			*Field = FCString::Atoi(*Token);
		}
		for (double* Field : {&Lens, &Sensor, &EV, &Fog, &Bloom, &Vignette})
		{
			const FString& Token = Args[Index++];
			bool HasDigit = false;
			for (TCHAR C : Token)
				HasDigit |= C >= '0' && C <= '9';
			if (!HasDigit || Token.Len() > 24 || !Token.IsNumeric() || !LexTryParseString(*Field, *Token) || !FMath::IsFinite(*Field))
				return false;
		}
		return Width >= 16 && Height >= 16 && Width <= 4096 && Height <= 4096 && Width * Height <= 8388608 &&
			W > 0 && H > 0 && X + W <= Width && Y + H <= Height &&
			Lens >= 0.01 && Lens <= 10000 && (Sensor == 0 || (Sensor >= 1 && Sensor <= 200 && Lens >= 1)) &&
			FMath::Abs(EV) <= 15 && (Fog == 0 || Fog == 1) && Bloom >= 0 && Bloom <= 8 && Vignette >= 0 && Vignette <= 1;
	}

	FMatrix Projection(double Near) const
	{
		// Horizontal film gate, square pixels. Crop only after projection and tonemapping.
		if (Sensor == 0)
			return FReversedZOrthoMatrix(Lens * 50, Lens * 50 * Height / Width, 1.0 / 1000000, -Near);
		return FReversedZPerspectiveMatrix(FMath::Atan(Sensor / (2 * Lens)), Width, Height, Near);
	}
};

static bool Enabled(const TCHAR* Name)
{
	const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
	return Var && Var->GetInt() > 0;
}

static FString CheckProfile(const FShot& Shot, UWorld* World)
{
	if (!FApp::CanEverRender() || GUsingNullRHI || !World->Scene || World->GetFeatureLevel() < ERHIFeatureLevel::SM5)
		return TEXT("Unavailable. Use a rendering desktop editor with SM5 or higher.");
	const EShaderPlatform Platform = World->Scene->GetShaderPlatform();
	if (Shot.Profile == TEXT("UnrealPath"))
	{
		if (!IsRayTracingEnabled(Platform) || !ShouldCompileRayTracingShadersForProject(Platform) ||
			!GRHISupportsRayTracingShaders ||
			!FDataDrivenShaderPlatformInfo::GetSupportsPathTracing(Platform) || !Enabled(TEXT("r.PathTracing")))
			return TEXT("Unavailable. Use a hardware ray tracing project and RHI with path tracing shaders.");
	}
	else if (Shot.Profile == TEXT("UnrealLumen"))
	{
		const bool Hardware = IsRayTracingEnabled(Platform) && Enabled(TEXT("r.Lumen.HardwareRayTracing")) &&
			(GRHISupportsInlineRayTracing || (GRHISupportsRayTracingShaders && GRHISupportsRayTracingDispatchIndirect));
		if (!DoesPlatformSupportLumenGI(Platform) ||
			!UE::PixelFormat::HasCapabilities(PF_R16_UINT, EPixelFormatCapabilities::TypedUAVLoad) ||
			!Enabled(TEXT("r.Lumen.DiffuseIndirect.Allow")) || !Enabled(TEXT("r.Lumen.Reflections.Allow")) ||
			(!DoesProjectSupportDistanceFields() && !Hardware))
			return TEXT("Unavailable. Use a Lumen project with distance fields or hardware tracing and GI/reflections enabled.");
	}
	else if (!IsStaticLightingAllowed() || World->GetWorldSettings()->bForceNoPrecomputedLighting)
		return TEXT("Unavailable. Select a level permitting precomputed lighting.");
	return {};
}

// All overrides live on this one view. Never switch the active viewport or mutate a camera or CVar.
static void Configure(FSceneView& View, const FShot& Shot, UCameraComponent& Camera)
{
	View.OverridePostProcessSettings(Camera.PostProcessSettings, Camera.PostProcessBlendWeight);
	const bool Lumen = Shot.Profile == TEXT("UnrealLumen");
	FPostProcessSettings Post;
	Post.bOverride_DynamicGlobalIlluminationMethod = true;
	Post.DynamicGlobalIlluminationMethod = Lumen ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
	Post.bOverride_ReflectionMethod = true;
	Post.ReflectionMethod = Lumen ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace;
	Post.bOverride_AutoExposureMethod = true;
	Post.AutoExposureMethod = AEM_Manual;
	Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Post.AutoExposureApplyPhysicalCameraExposure = false;
	Post.bOverride_AutoExposureBias = true;
	Post.AutoExposureBias = Shot.EV;
	// ADR 0216 leaves bloom and vignette unmapped for the path profile.
	const bool Raster = Shot.Profile != TEXT("UnrealPath");
	Post.bOverride_BloomIntensity = Raster;
	Post.BloomIntensity = Shot.Bloom;
	Post.bOverride_VignetteIntensity = Raster;
	Post.VignetteIntensity = Shot.Vignette;
	Post.bOverride_PathTracingSamplesPerPixel = true;
	Post.PathTracingSamplesPerPixel = 1;
	Post.bOverride_PathTracingEnableDenoiser = true;
	Post.PathTracingEnableDenoiser = false;
	View.OverridePostProcessSettings(Post, 1);
}

struct FJob
{
	FShot Shot;
	TWeakObjectPtr<UWorld> World;
	TStrongObjectPtr<UTextureRenderTarget2D> Target;
	FSceneViewStateReference State;
	FRHIGPUTextureReadback Readback{TEXT("BlendityFrame")};
	FRenderCommandFence Fence;
	FString Report, Base;
	TFuture<bool> Writer;
	bool Cancelled = false;
	const double Deadline = FPlatformTime::Seconds() + 120.0;
	bool Mapping = false;
	TArray<FColor> Cropped;

	void Submit(UCameraComponent& Camera, const FString& Args)
	{
		UWorld* LevelWorld = Camera.GetWorld();
		World = LevelWorld;
		const auto Feature = LevelWorld->GetFeatureLevel();
		Target.Reset(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
		Target->InitCustomFormat(Shot.Width, Shot.Height, PF_B8G8R8A8, false);
		Target->UpdateResourceImmediate(true);
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		FCanvas Canvas(Resource, nullptr, LevelWorld, Feature);
		FEngineShowFlags Flags(ESFIM_Game);
		Flags.SetPathTracing(Shot.Profile == TEXT("UnrealPath"));
		Flags.SetFog(Shot.Fog != 0);
		Flags.SetVolumetricFog(Shot.Fog != 0);
		Flags.SetScreenPercentage(false);
		Flags.SetMotionBlur(false);
		Flags.SetAntiAliasing(false);
		FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(Resource, LevelWorld->Scene, Flags)
			.SetTime(FGameTime::GetTimeSinceAppStart()).SetRealtimeUpdate(false));
		Family.SetScreenPercentageInterface(new FLegacyScreenPercentageDriver(Family, 1.0f));
		State.Allocate(Feature);
		FSceneViewInitOptions Init;
		Init.ViewFamily = &Family;
		Init.SceneViewStateInterface = State.GetReference();
		Init.SetViewRectangle(FIntRect(0, 0, Shot.Width, Shot.Height));
		Init.ViewOrigin = Camera.GetComponentLocation();
		Init.ViewRotationMatrix = FInverseRotationMatrix(Camera.GetComponentRotation()) * FMatrix(
			FPlane(0,0,1,0), FPlane(1,0,0,0), FPlane(0,1,0,0), FPlane(0,0,0,1));
		Init.ProjectionMatrix = Shot.Projection(GNearClippingPlane);
		FSceneView* View = new FSceneView(Init);
		Family.Views.Add(View);
		View->StartFinalPostprocessSettings(Init.ViewOrigin);
		Configure(*View, Shot, Camera);
		View->EndFinalPostprocessSettings(Init);
		const auto& PP = View->FinalPostProcessSettings;
		Report = FString::Printf(TEXT("preview v1\nrequest=%s\ncamera=%s\npose=%s\nnear_cm=%g\n")
			TEXT("manual=%d bias_ev=%g bloom=%g vignette=%g gi=%d reflections=%d\n")
			TEXT("Display PNG, top-left crop, square pixels, native UE post and scene fog only. ")
			TEXT("One view, no warmup. Path requests one sample without denoise. ")
			TEXT("Bake validity, actual renderer fallback, temporal state, filters, color transform, ")
			TEXT("depth, clock and seed unverified. No parity claim.\n"),
			*Args, *Camera.GetPathName(), *Camera.GetComponentTransform().ToString(), GNearClippingPlane,
			int32(PP.AutoExposureMethod == AEM_Manual), PP.AutoExposureBias, PP.BloomIntensity, PP.VignetteIntensity,
			int32(PP.DynamicGlobalIlluminationMethod), int32(PP.ReflectionMethod));
		Report += FString::Printf(TEXT("engine=%s gpu=%s frame=%llu fog_flag=%d motion_blur=off aa=off\n"),
			*FEngineVersion::Current().ToString(), *GRHIAdapterName, static_cast<unsigned long long>(GFrameCounter),
			int32(Flags.Fog));
		if (Shot.Profile == TEXT("UnrealPath"))
			Report += TEXT("Skipped bloom and vignette translation. Native post retained. Recapture on a raster profile.\n");
		GetRendererModule().BeginRenderingViewFamily(&Canvas, &Family);
		Canvas.Flush_GameThread();
		ENQUEUE_RENDER_COMMAND(BlendityReadFrame)([this, Resource](FRHICommandListImmediate& List)
		{
			Readback.EnqueueCopy(List, Resource->GetRenderTargetTexture().GetReference());
		});
		Fence.BeginFence();
	}

	bool Poll(float)
	{
		Cancelled |= !World.IsValid() || !GEditor || GEditor->PlayWorld ||
			GEditor->GetEditorWorldContext().World() != World.Get();
		if (Writer.IsValid())
		{
			if (!Writer.IsReady())
				return true;
			const bool Saved = Writer.Get();
			IFileManager& Files = IFileManager::Get();
			// Publish the PNG last. A new GUID means no prior capture can be overwritten.
			if (Saved && !Cancelled && Files.Move(*(Base + TEXT(".png")), *(Base + TEXT(".tmp")), false))
			{
				UE_LOG(LogBlendityCapture, Display, TEXT("Preview saved %s.png"), *Base);
			}
			else
			{
				Files.Delete(*(Base + TEXT(".txt")));
				Files.Delete(*(Base + TEXT(".tmp")));
				UE_LOG(LogBlendityCapture, Warning, TEXT("Capture cancelled or output failed."));
			}
			return false;
		}
		if (!Fence.IsFenceComplete())
			return true;
		if (!Mapping && !Readback.IsReady())
		{
			if (FPlatformTime::Seconds() < Deadline)
				return true;
			UE_LOG(LogBlendityCapture, Warning, TEXT("GPU readback timed out. Frame discarded."));
			return false;
		}
		if (Cancelled)
			return false;
		if (!Mapping)
		{
			Mapping = true;
			ENQUEUE_RENDER_COMMAND(BlendityMapFrame)([this](FRHICommandListImmediate&)
			{
				int32 Pitch = 0, Rows = 0;
				const FColor* Source = static_cast<const FColor*>(Readback.Lock(Pitch, &Rows));
				if (Source && Pitch >= Shot.Width && Rows >= Shot.Height)
				{
					Cropped.SetNumUninitialized(Shot.W * Shot.H);
					for (int32 Row = 0; Row < Shot.H; ++Row)
						FMemory::Memcpy(Cropped.GetData() + Row * Shot.W,
							Source + (Row + Shot.Y) * Pitch + Shot.X, Shot.W * sizeof(FColor));
				}
				if (Source)
					Readback.Unlock();
			});
			Fence.BeginFence();
			return true;
		}
		if (Cropped.IsEmpty())
		{
			UE_LOG(LogBlendityCapture, Warning, TEXT("Capture failed during GPU readback."));
			return false;
		}
		Base = FPaths::ProjectSavedDir() / TEXT("BlendityCaptures") / FGuid::NewGuid().ToString();
		Writer = Async(EAsyncExecution::ThreadPool, [this, Pixels = MoveTemp(Cropped)]() mutable
		{
			for (FColor& Pixel : Pixels)
				Pixel.A = 255;
			TArray64<uint8> Data;
			FImageUtils::PNGCompressImageArray(Shot.W, Shot.H, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Data);
			if (Data.IsEmpty())
				return false;
			Report += TEXT("png_sha1=") + FSHA1::HashBuffer(Data.GetData(), Data.Num()).ToString() + TEXT("\n");
			return IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base), true) &&
				FFileHelper::SaveArrayToFile(Data, *(Base + TEXT(".tmp"))) &&
				FFileHelper::SaveStringToFile(Report, *(Base + TEXT(".txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		});
		return true;
	}
};

static TUniquePtr<FJob> Active;
static FTSTicker::FDelegateHandle TickHandle;
static FDelegateHandle ExitHandle;

static void Stop()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Active)
	{
		Active->Fence.Wait();
		if (Active->Writer.IsValid())
		{
			Active->Writer.Wait();
			IFileManager::Get().Delete(*(Active->Base + TEXT(".tmp")));
			IFileManager::Get().Delete(*(Active->Base + TEXT(".txt")));
		}
		Active.Reset();
	}
	FCoreDelegates::OnEnginePreExit.Remove(ExitHandle);
	ExitHandle.Reset();
}

struct FUnloadGuard
{
	~FUnloadGuard()
	{
		if (Active)
			Stop();
	}
};
static FUnloadGuard UnloadGuard;

static FString Start(const TArray<FString>& Args)
{
	FShot Shot{};
	if (Active)
		return TEXT("Capture busy. Wait or use Blendity.CancelCapture.");
	if (!Shot.Parse(Args))
		return TEXT("Invalid capture. Use UnrealLumen|UnrealStatic|UnrealPath width height x y w h lens sensor EV fog bloom vignette.");
	if (!GEditor || GEditor->PlayWorld || GEditor->GetSelectedActors()->Num() != 1)
		return TEXT("Select exactly one CameraActor outside Play.");
	ACameraActor* Actor = Cast<ACameraActor>(GEditor->GetSelectedActors()->GetTop(ACameraActor::StaticClass()));
	if (!IsValid(Actor) || !IsValid(Actor->GetCameraComponent()) || !Actor->GetWorld() ||
		Actor->GetWorld() != GEditor->GetEditorWorldContext().World())
		return TEXT("Select a camera in this editor world.");
	const FString Reason = CheckProfile(Shot, Actor->GetWorld());
	if (!Reason.IsEmpty())
		return Reason;
	Active = MakeUnique<FJob>();
	Active->Shot = Shot;
	Active->Submit(*Actor->GetCameraComponent(), FString::Join(Args, TEXT(" ")));
	ExitHandle = FCoreDelegates::OnEnginePreExit.AddStatic(&Stop);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float Delta)
	{
		if (Active->Poll(Delta))
			return true;
		Active.Reset();
		FCoreDelegates::OnEnginePreExit.Remove(ExitHandle);
		ExitHandle.Reset();
		return false;
	}));
	return TEXT("Preview queued. See LogBlendityCapture for result.");
}

static FAutoConsoleCommand Capture(TEXT("Blendity.Capture"),
	TEXT("Profile width height x y w h lens_mm sensor_mm bias_EV fog bloom vignette. Sensor 0 uses ortho width metres."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UE_LOG(LogBlendityCapture, Display, TEXT("%s"), *Start(Args));
	}));

static FAutoConsoleCommand Cancel(TEXT("Blendity.CancelCapture"), TEXT("Discard pending frame after GPU work drains."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (Active)
		{
			Active->Cancelled = true;
			UE_LOG(LogBlendityCapture, Display, TEXT("Discarding pending capture."));
		}
	}));
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityCaptureTest, "Blendity.LiveLink.Render.Framing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityCaptureTest::RunTest(const FString&)
{
	using BlendityRender::FShot;
	FShot Shot{};
	TArray<FString> Args;
	auto Parse = [&](const TCHAR* Line)
	{
		Args.Reset();
		FString(Line).ParseIntoArrayWS(Args);
		return Shot.Parse(Args);
	};
	auto CheckLandmark = [&](double Depth)
	{
		const FVector4 P = Shot.Projection(10).TransformFVector4(FVector4(180, 90, Depth, 1));
		const double X = (1 + P.X / P.W) * Shot.Width / 2 - Shot.X;
		const double Y = (1 - P.Y / P.W) * Shot.Height / 2 - Shot.Y;
		TestTrue(TEXT("X landmark"), FMath::IsNearlyEqual(X, .75 * Shot.Width - Shot.X, .001));
		TestTrue(TEXT("Y landmark"), FMath::IsNearlyEqual(Y, .5 * Shot.Height - .125 * Shot.Width - Shot.Y, .001));
	};
	if (TestTrue(TEXT("Portrait"), Parse(TEXT("UnrealLumen 1080 1920 0 0 1080 1920 50 36 0 1 0.2 0.4"))))
		CheckLandmark(1000);
	if (TestTrue(TEXT("Wide"), Parse(TEXT("UnrealPath 1920 1080 20 120 1880 840 50 36 -1 0 0 0"))))
		CheckLandmark(1000);
	for (const TCHAR* Bad : {TEXT("."), TEXT("-"), TEXT("nan"), TEXT("inf"), TEXT("1junk"), TEXT("16")})
	{
		Args[9] = Bad;
		TestFalse(TEXT("Invalid exposure"), Shot.Parse(Args));
	}
	TestFalse(TEXT("Crop overflow"), Parse(TEXT("UnrealStatic 1920 1080 0 120 1920 1080 50 36 0 1 0 0")));
	if (TestTrue(TEXT("Recovery"), Parse(TEXT("UnrealStatic 1920 1080 0 0 1920 1080 7.2 0 0 1 0 0"))))
		CheckLandmark(5000);
	return true;
}
#endif
