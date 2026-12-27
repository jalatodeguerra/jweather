// Copyright JWeather. All Rights Reserved.

#include "JWeatherVisualVerifyCommandlet.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "JWeatherLog.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Modules/JWeatherStylizedSkyModule.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "RHI.h"
#include "RHICommandList.h"
#include "RHIGlobals.h"
#include "RenderingThread.h"
#include "Scalability.h"
#include "ShaderCompiler.h"
#include "Simulation/JWeatherCloudGeneratorSim.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "TextureResource.h"
#include "Time/JWeatherDefaultSkyRig.h"

UJWeatherVisualVerifyCommandlet::UJWeatherVisualVerifyCommandlet()
{
	IsClient = true;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

namespace JWeatherVisualVerifyInternal
{
	static bool SaveRenderTargetToPNG(UTextureRenderTarget2D* RenderTarget, const FString& FilePath)
	{
		if (!RenderTarget)
		{
			return false;
		}

		FTextureRenderTargetResource* RTResource = RenderTarget->GameThread_GetRenderTargetResource();
		if (!RTResource)
		{
			return false;
		}

		TArray<FColor> Pixels;
		FReadSurfaceDataFlags ReadFlags(RCM_UNorm);
		ReadFlags.SetLinearToGamma(false); // SCS_FinalColorLDR already tone-mapped & gamma-encoded
		if (!RTResource->ReadPixels(Pixels, ReadFlags))
		{
			return false;
		}

		for (FColor& P : Pixels)
		{
			P.A = 255;
		}

		const int32 Width = RenderTarget->SizeX;
		const int32 Height = RenderTarget->SizeY;
		TArray64<uint8> PNGData;
		FImageView View(Pixels.GetData(), Width, Height);
		if (!FImageUtils::CompressImage(PNGData, TEXT(".png"), View))
		{
			return false;
		}

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
		return FFileHelper::SaveArrayToFile(PNGData, *FilePath);
	}

	static double ComputePercentile(TArray<double> Values, double Percentile01)
	{
		if (Values.Num() == 0)
		{
			return 0.0;
		}
		Values.Sort();
		const double Pos = FMath::Clamp(Percentile01, 0.0, 1.0) * static_cast<double>(Values.Num() - 1);
		const int32 Lo = FMath::FloorToInt(Pos);
		const int32 Hi = FMath::Min(Lo + 1, Values.Num() - 1);
		const double Frac = Pos - static_cast<double>(Lo);
		return FMath::Lerp(Values[Lo], Values[Hi], Frac);
	}

	struct FBenchmarkRow
	{
		FString Group;
		FString Name;
		bool bIsBaseline = false;
		FString RenderMode;
		int32 SampleCount = 0;
		int32 ValidGpuSamples = 0;
		double MedianGpuMs = 0.0;
		double P25GpuMs = 0.0;
		double P75GpuMs = 0.0;
		double MinGpuMs = 0.0;
		double MaxGpuMs = 0.0;
		double MedianCpuMs = 0.0;
		double OneTimeSetupMs = -1.0; // < 0 means N/A (pure GPU shader)
		FString OneTimeNote;
		FString Notes;
		bool bReliable = true;
	};

	static FString EscapeJson(const FString& In)
	{
		FString Out = In;
		Out.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		Out.ReplaceInline(TEXT("\""), TEXT("\\\""));
		Out.ReplaceInline(TEXT("\n"), TEXT("\\n"));
		Out.ReplaceInline(TEXT("\r"), TEXT(""));
		return Out;
	}

	static float FindSolarAzimuthOffsetForTargetYaw(float TimeHours, float LatDeg, float DeclDeg, float TargetYawDeg)
	{
		const FVector Dir0 = AJWeatherDefaultSkyRig::ComputeSolarDirection(TimeHours, LatDeg, 0.0f, DeclDeg);
		const float CurrentYawDeg = FMath::RadiansToDegrees(FMath::Atan2(Dir0.Y, Dir0.X));
		return TargetYawDeg - CurrentYawDeg;
	}

	static float FindAfternoonHourForElevation(float LatDeg, float DeclDeg, float TargetElevDeg)
	{
		float BestHour = 17.5f;
		float BestDiff = 999.0f;
		for (int32 i = 0; i <= 400; ++i)
		{
			const float Hour = 15.0f + (static_cast<float>(i) / 400.0f) * 5.0f; // 15:00 -> 20:00
			const FVector Dir = AJWeatherDefaultSkyRig::ComputeSolarDirection(Hour, LatDeg, 0.0f, DeclDeg);
			const float ElevDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(Dir.Z), -1.0f, 1.0f)));
			const float Diff = FMath::Abs(ElevDeg - TargetElevDeg);
			if (Diff < BestDiff)
			{
				BestDiff = Diff;
				BestHour = Hour;
			}
		}
		return BestHour;
	}
}

int32 UJWeatherVisualVerifyCommandlet::Main(const FString& Params)
{
	using namespace JWeatherVisualVerifyInternal;

	FString OutputDir;
	if (!FParse::Value(*Params, TEXT("OutputDir="), OutputDir) || OutputDir.IsEmpty())
	{
		OutputDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/JWeatherVerify"));
	}
	IFileManager::Get().MakeDirectory(*OutputDir, true);

	const bool bSkipCaptures = FParse::Param(*Params, TEXT("SkipCaptures"));
	const bool bSkipBenchmarks = FParse::Param(*Params, TEXT("SkipBenchmarks"));

	UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: starting (SkipCaptures=%d SkipBenchmarks=%d) OutputDir='%s'"),
		bSkipCaptures ? 1 : 0, bSkipBenchmarks ? 1 : 0, *OutputDir);

	// Disable VSync & frame rate caps so GPU timing never hits frame pacing limits
	if (IConsoleVariable* CVarVSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
	{
		CVarVSync->Set(0, ECVF_SetByCode);
	}
	if (IConsoleVariable* CVarMaxFPS = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		CVarMaxFPS->Set(0.0f, ECVF_SetByCode);
	}

	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherVisualVerifyWorld"));
	if (!World)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherVisualVerify: failed to create world."));
		return 1;
	}
	World->AddToRoot();

	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	WorldContext.SetCurrentWorld(World);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Spawn AJWeatherDefaultSkyRig with fixed sun cleanly framed in upper-right sky
	AJWeatherDefaultSkyRig* SkyRig = World->SpawnActor<AJWeatherDefaultSkyRig>(
		AJWeatherDefaultSkyRig::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (!SkyRig)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherVisualVerify: failed to spawn AJWeatherDefaultSkyRig."));
		return 1;
	}

	const float FixedLatDeg = 35.0f;
	const float FixedTimeHours = 8.6f; // ~33 deg solar elevation
	const float DeclDeg = SkyRig->GetSolarDeclinationDegrees();
	// Camera Yaw = +15 deg, Pitch = +18 deg, FOV = 88 deg -> Sun at Yaw +38 deg sits cleanly in upper-right third!
	const float FixedAzimuthOffset = FindSolarAzimuthOffsetForTargetYaw(FixedTimeHours, FixedLatDeg, DeclDeg, 38.0f);
	const float GoldenHourTime = FindAfternoonHourForElevation(FixedLatDeg, DeclDeg, 6.5f);

	SkyRig->bAdvanceTime = false;
	SkyRig->LatitudeDegrees = FixedLatDeg;
	SkyRig->SolarAzimuthOffsetDegrees = FixedAzimuthOffset;
	SkyRig->SetTimeOfDayHours(FixedTimeHours);

	// Ground plane + distant silhouette landscape blocks for clean horizon & lighting reference
	UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (PlaneMesh)
	{
		AStaticMeshActor* Ground = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, 0.0), FRotator::ZeroRotator, SpawnParams);
		if (Ground && Ground->GetStaticMeshComponent())
		{
			Ground->GetStaticMeshComponent()->SetStaticMesh(PlaneMesh);
			Ground->SetActorScale3D(FVector(500.0f, 500.0f, 1.0f));
		}
	}
	if (CubeMesh)
	{
		const FVector PillarLocs[] = {
			FVector(4200.0, -1600.0, 110.0),
			FVector(5400.0,  1100.0, 165.0),
			FVector(6800.0,  -300.0, 200.0)
		};
		const FVector PillarScales[] = {
			FVector(4.0, 8.0, 2.2),
			FVector(5.0, 10.0, 3.3),
			FVector(6.0, 12.0, 4.0)
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(PillarLocs); ++i)
		{
			AStaticMeshActor* Pillar = World->SpawnActor<AStaticMeshActor>(PillarLocs[i], FRotator::ZeroRotator, SpawnParams);
			if (Pillar && Pillar->GetStaticMeshComponent())
			{
				Pillar->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
				Pillar->SetActorScale3D(PillarScales[i]);
			}
		}
	}

	// Fixed Camera: Location (0, 0, 240), Pitch +18 deg, Yaw +15 deg, FOV 88 deg
	const FVector FixedCamLoc(0.0, 0.0, 240.0);
	const FRotator FixedCamRot(18.0, 15.0, 0.0);

	AActor* CaptureActor = World->SpawnActor<AActor>(AActor::StaticClass(), FixedCamLoc, FixedCamRot, SpawnParams);
	USceneCaptureComponent2D* CaptureComp = NewObject<USceneCaptureComponent2D>(CaptureActor, TEXT("VerifyCaptureComp"));
	CaptureComp->RegisterComponent();
	CaptureComp->SetWorldLocationAndRotation(FixedCamLoc, FixedCamRot);
	CaptureComp->FOVAngle = 88.0f;
	CaptureComp->bCaptureEveryFrame = false;
	CaptureComp->bCaptureOnMovement = false;
	CaptureComp->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	CaptureComp->bAlwaysPersistRenderingState = true;
	CaptureComp->ShowFlags.SetAtmosphere(true);
	CaptureComp->ShowFlags.SetFog(true);
	CaptureComp->ShowFlags.SetVolumetricFog(true);
	CaptureComp->ShowFlags.SetSkyLighting(true);
	CaptureComp->ShowFlags.SetTonemapper(true);
	CaptureComp->ShowFlags.SetEyeAdaptation(false);
	CaptureComp->PostProcessSettings.bOverride_AutoExposureMethod = true;
	CaptureComp->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	CaptureComp->PostProcessSettings.bOverride_AutoExposureBias = true;
	CaptureComp->PostProcessSettings.AutoExposureBias = -0.65f;

	// Screenshot RT: 1280x720
	UTextureRenderTarget2D* CaptureRT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
	CaptureRT->AddToRoot();
	CaptureRT->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	CaptureRT->InitAutoFormat(1280, 720);
	CaptureRT->bForceLinearGamma = false;
	CaptureRT->UpdateResourceImmediate(true);
	CaptureComp->TextureTarget = CaptureRT;

	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();

	// Re-apply fixed solar parameters after BeginPlay so registered components have updated world transforms,
	// and read the true live solar direction/elevation for benchmark metadata.
	SkyRig->SolarAzimuthOffsetDegrees = FixedAzimuthOffset;
	SkyRig->SetTimeOfDayHours(FixedTimeHours);
	FVector FixedSunDir = IJWeatherTimeProvider::Execute_GetSunDirection(SkyRig);
	if (FMath::IsNearlyZero(FixedSunDir.Z))
	{
		FixedSunDir = AJWeatherDefaultSkyRig::ComputeSolarDirection(FixedTimeHours, FixedLatDeg, FixedAzimuthOffset, DeclDeg);
	}
	const float FixedSunElevDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(FixedSunDir.Z), -1.0f, 1.0f)));
	UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: FixedTime=%.2fh SunElev=%.2f deg SunDir=(%.3f,%.3f,%.3f) GoldenHour=%.2fh"),
		FixedTimeHours, FixedSunElevDeg, FixedSunDir.X, FixedSunDir.Y, FixedSunDir.Z, GoldenHourTime);

	UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>();
	if (!Subsystem)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherVisualVerify: UJWeatherWorldSubsystem unavailable."));
		return 1;
	}

	auto EnsureModule = [Subsystem](UClass* ModClass)
	{
		for (const TObjectPtr<UJWeatherModule>& M : Subsystem->GetModules())
		{
			if (IsValid(M) && M->IsA(ModClass))
			{
				return;
			}
		}
		UJWeatherModule* NewMod = NewObject<UJWeatherModule>(Subsystem, ModClass);
		Subsystem->RegisterModule(NewMod);
	};
	EnsureModule(UJWeatherSkyAtmosphereModule::StaticClass());
	EnsureModule(UJWeatherStylizedSkyModule::StaticClass());
	EnsureModule(UJWeatherSurfaceModule::StaticClass());

	Subsystem->RegisterTimeProvider(SkyRig);

	auto MakeBaseDayState = []() -> FJWeatherState
	{
		FJWeatherState St;
		FJWeatherAtmosphereFragment& Atmo = St.FindOrAddFragment<FJWeatherAtmosphereFragment>();
		Atmo.SunIntensityMultiplier = 1.0f;
		Atmo.SkyLightIntensityMultiplier = 1.0f;
		Atmo.SunSize = 1.25f;
		FJWeatherCloudFragment& Cloud = St.FindOrAddFragment<FJWeatherCloudFragment>();
		Cloud.Coverage = 0.48f;
		Cloud.Density = 0.65f;
		Cloud.PaintedCloudOpacity = 0.45f;
		Cloud.VolumetricCloudOpacity = 1.0f;
		FJWeatherFogFragment& Fog = St.FindOrAddFragment<FJWeatherFogFragment>();
		Fog.FogDensity = 0.0014f;
		Fog.FogInscatteringColor = FLinearColor(0.48f, 0.72f, 1.0f, 1.0f);
		return St;
	};

	auto ApplyBaseAnimeSky = [](FJWeatherStylizedFragment& Styl, EJWeatherSkyStyle SkyStyle = EJWeatherSkyStyle::Anime)
	{
		Styl.SkyStyle = SkyStyle;
		Styl.StylizedBlend = 1.0f;
		Styl.SkyBandCount = 5.0f;
		Styl.SkyBandSoftness = 0.08f;
		Styl.SunDisc = 1.10f;
		Styl.SunDiscSize = 0.040f;
		Styl.SunHalo = 0.75f;
		Styl.SunGlow = 0.55f;
		Styl.bUseProceduralCloudLayers = true;
		Styl.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;
	};

	auto CaptureShot = [&](const FString& RelPathNoExt, float TimeHours, const FJWeatherState& State, int32 WarmupTicks = 6) -> bool
	{
		SkyRig->SolarAzimuthOffsetDegrees = FixedAzimuthOffset;
		SkyRig->SetTimeOfDayHours(TimeHours);
		Subsystem->SetWeatherStateImmediate(State);

		for (int32 t = 0; t < WarmupTicks; ++t)
		{
			World->Tick(LEVELTICK_All, 0.05f);
			Subsystem->Tick(0.05f);
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}

		for (int32 c = 0; c < 3; ++c)
		{
			CaptureComp->CaptureScene();
			FlushRenderingCommands();
		}

		const FString FullPath = OutputDir / (RelPathNoExt + TEXT(".png"));
		const bool bSaved = SaveRenderTargetToPNG(CaptureRT, FullPath);
		UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: %s -> %s"), bSaved ? TEXT("CAPTURED") : TEXT("FAILED"), *FullPath);
		return bSaved;
	};

	int32 CapturedCount = 0;
	int32 FailedCount = 0;
	auto RunShot = [&](const FString& RelPath, float Hours, const FJWeatherState& State, int32 Warmup = 6)
	{
		if (CaptureShot(RelPath, Hours, State, Warmup)) { ++CapturedCount; } else { ++FailedCount; }
	};

	if (!bSkipCaptures)
	{
		// =====================================================================
		// SET 1: ALL 14 CLOUD SHAPES (ONE Fixed Shader = Anime, Fixed Sky = Anime,
		//        Fixed GenMethod = PerlinWorley, Fixed Seed = 10.0, Fixed Camera/Time/Lighting)
		// =====================================================================
		struct FShapeShotDef
		{
			const TCHAR* File;
			EJWeatherCloudShape Shape;
			float Coverage;
			float AltKm;
			float VertGrowth;
			float Stretch;
			float Size;
			float EdgeErosion;
		};
		const FShapeShotDef ShapeShots[] = {
			{ TEXT("set1_shapes/shape_00_Cotton"),          EJWeatherCloudShape::Cotton,          0.56f, 2.4f, 0.90f, 1.0f, 1.05f, 0.14f },
			{ TEXT("set1_shapes/shape_01_Bubble"),          EJWeatherCloudShape::Bubble,          0.58f, 2.2f, 0.95f, 1.0f, 1.15f, 0.03f },
			{ TEXT("set1_shapes/shape_02_ClassicCumulus"),  EJWeatherCloudShape::ClassicCumulus,  0.54f, 2.5f, 1.00f, 1.0f, 1.05f, 0.16f },
			{ TEXT("set1_shapes/shape_03_ToweringCumulus"), EJWeatherCloudShape::ToweringCumulus, 0.56f, 2.3f, 1.55f, 1.0f, 1.10f, 0.16f },
			{ TEXT("set1_shapes/shape_04_Cumulonimbus"),    EJWeatherCloudShape::Cumulonimbus,    0.60f, 2.4f, 1.75f, 1.0f, 1.20f, 0.18f },
			{ TEXT("set1_shapes/shape_05_Stratus"),         EJWeatherCloudShape::Stratus,         0.64f, 2.0f, 0.45f, 1.4f, 1.20f, 0.14f },
			{ TEXT("set1_shapes/shape_06_Stratocumulus"),   EJWeatherCloudShape::Stratocumulus,   0.58f, 2.2f, 0.70f, 1.2f, 1.05f, 0.18f },
			{ TEXT("set1_shapes/shape_07_Altocumulus"),     EJWeatherCloudShape::Altocumulus,     0.56f, 3.8f, 0.55f, 1.0f, 0.95f, 0.16f },
			{ TEXT("set1_shapes/shape_08_Cirrus"),          EJWeatherCloudShape::Cirrus,          0.58f, 5.8f, 0.40f, 2.2f, 1.10f, 0.22f },
			{ TEXT("set1_shapes/shape_09_Lenticular"),      EJWeatherCloudShape::Lenticular,      0.62f, 3.2f, 0.65f, 1.3f, 1.25f, 0.03f },
			{ TEXT("set1_shapes/shape_10_Ribbon"),          EJWeatherCloudShape::Ribbon,          0.60f, 3.6f, 0.55f, 1.5f, 1.15f, 0.12f },
			{ TEXT("set1_shapes/shape_11_Spiral"),          EJWeatherCloudShape::Spiral,          0.62f, 3.4f, 0.75f, 1.0f, 1.20f, 0.14f },
			{ TEXT("set1_shapes/shape_12_FloatingIslands"), EJWeatherCloudShape::FloatingIslands, 0.62f, 2.5f, 1.10f, 1.0f, 1.20f, 0.10f },
			{ TEXT("set1_shapes/shape_13_CloudSea"),        EJWeatherCloudShape::CloudSea,        0.66f, 1.4f, 0.85f, 1.2f, 1.15f, 0.14f }
		};
		for (const FShapeShotDef& Def : ShapeShots)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = Def.Shape;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = Def.Coverage;
			L.Shape.AltitudeKm = Def.AltKm;
			L.Shape.SeparationKm = 1.2f;
			L.Shape.VerticalGrowth = Def.VertGrowth;
			L.Shape.Stretch = Def.Stretch;
			L.Shape.Size = Def.Size;
			L.Shape.EdgeErosion = Def.EdgeErosion;
			L.Shape.Roundness = 0.75f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.10f;
			L.Shading.SelfShadowStrength = 0.85f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			RunShot(Def.File, FixedTimeHours, St);
		}

		// =====================================================================
		// SET 2: ALL 10 CLOUD SHADERS (SAME Cloud Shape = ClassicCumulus,
		//        Fixed Sky = Anime, Fixed GenMethod = PerlinWorley, Fixed Seed = 10.0,
		//        Fixed Coverage = 0.54, Fixed Camera/Time/Lighting)
		// =====================================================================
		struct FShaderShotDef
		{
			const TCHAR* File;
			EJWeatherCloudShader Shader;
			int32 Bands;
			float Softness;
			float OutlineWidth;
			float RimIntensity;
		};
		const FShaderShotDef ShaderShots[] = {
			{ TEXT("set2_shaders/shader_00_Realistic"),  EJWeatherCloudShader::Realistic,  4, 0.35f, 0.00f, 0.20f },
			{ TEXT("set2_shaders/shader_01_Anime"),      EJWeatherCloudShader::Anime,      3, 0.22f, 0.00f, 1.15f },
			{ TEXT("set2_shaders/shader_02_CelShading"), EJWeatherCloudShader::CelShading, 4, 0.08f, 0.00f, 0.15f },
			{ TEXT("set2_shaders/shader_03_SoftToon"),   EJWeatherCloudShader::SoftToon,   3, 0.58f, 0.00f, 0.30f },
			{ TEXT("set2_shaders/shader_04_FlatToon"),   EJWeatherCloudShader::FlatToon,   2, 0.04f, 0.00f, 0.00f },
			{ TEXT("set2_shaders/shader_05_Outlined"),   EJWeatherCloudShader::Outlined,   3, 0.10f, 0.58f, 0.15f },
			{ TEXT("set2_shaders/shader_06_RimLight"),   EJWeatherCloudShader::RimLight,   3, 0.22f, 0.00f, 2.20f },
			{ TEXT("set2_shaders/shader_07_Gradient"),   EJWeatherCloudShader::Gradient,   4, 0.30f, 0.00f, 0.25f },
			{ TEXT("set2_shaders/shader_08_LowPoly"),    EJWeatherCloudShader::LowPoly,    4, 0.04f, 0.00f, 0.15f },
			{ TEXT("set2_shaders/shader_09_Posterized"), EJWeatherCloudShader::Posterized, 3, 0.04f, 0.00f, 0.00f }
		};
		for (const FShaderShotDef& Def : ShaderShots)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shape.SeparationKm = 1.2f;
			L.Shape.Size = 1.05f;
			L.Shading.Shader = Def.Shader;
			L.Shading.Bands = Def.Bands;
			L.Shading.Softness = Def.Softness;
			L.Shading.OutlineWidth = Def.OutlineWidth;
			L.Shading.OutlineColor = FLinearColor(0.06f, 0.10f, 0.24f, 1.0f);
			L.Shading.RimIntensity = Def.RimIntensity;
			L.Shading.RimWidth = 0.42f;
			L.Shading.RimColor = FLinearColor(1.0f, 0.94f, 0.68f, 1.0f);
			L.Shading.SelfShadowStrength = 0.90f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			RunShot(Def.File, FixedTimeHours, St);
		}

		// =====================================================================
		// SET 3: ALL 7 SKY STYLES (IDENTICAL Clouds = ClassicCumulus + Anime,
		//        Fixed Seed = 10.0, Coverage = 0.40, Fixed Camera/Time/Lighting with Sun in frame!)
		// =====================================================================
		const TPair<const TCHAR*, EJWeatherSkyStyle> SkyShots[] = {
			{ TEXT("set3_skies/sky_00_Physical"),   EJWeatherSkyStyle::Physical },
			{ TEXT("set3_skies/sky_01_Anime"),      EJWeatherSkyStyle::Anime },
			{ TEXT("set3_skies/sky_02_Toon"),       EJWeatherSkyStyle::Toon },
			{ TEXT("set3_skies/sky_03_CelSky"),     EJWeatherSkyStyle::CelSky },
			{ TEXT("set3_skies/sky_04_Gradient"),   EJWeatherSkyStyle::Gradient },
			{ TEXT("set3_skies/sky_05_Fantasy"),    EJWeatherSkyStyle::Fantasy },
			{ TEXT("set3_skies/sky_06_Minimalist"), EJWeatherSkyStyle::Minimalist }
		};
		for (const auto& Entry : SkyShots)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, Entry.Value);

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.40f;
			L.Shape.AltitudeKm = 2.6f;
			L.Shape.SeparationKm = 1.1f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.05f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			RunShot(Entry.Key, FixedTimeHours, St);
		}

		// =====================================================================
		// SET 4: 4 MIXED-LAYER FREE-MIXING EXAMPLES (including Mandatory Bubble+FlatToon & Cirrus+Anime)
		// =====================================================================
		{
			// Mixed 1 (MANDATORY): Anime Sky | Layer 0: Bubble + Flat Toon (Metaballs) + Layer 1: Cirrus + Anime (fBm)
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);

			FJWeatherCloudLayerConfig BubbleFlat;
			BubbleFlat.LayerName = TEXT("Bubble + Flat Toon");
			BubbleFlat.Shape.Shape = EJWeatherCloudShape::Bubble;
			BubbleFlat.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::Metaballs;
			BubbleFlat.Shape.Seed = 21.0f;
			BubbleFlat.Shape.Coverage = 0.68f;
			BubbleFlat.Shape.PuffCount = 10;
			BubbleFlat.Shape.Roundness = 0.94f;
			BubbleFlat.Shape.Size = 1.28f;
			BubbleFlat.Shape.EdgeErosion = 0.02f;
			BubbleFlat.Shape.AltitudeKm = 2.0f;
			BubbleFlat.Shape.SeparationKm = 1.1f;
			BubbleFlat.Shading.Shader = EJWeatherCloudShader::FlatToon;
			BubbleFlat.Shading.HighlightColor = FLinearColor(1.0f, 0.99f, 0.92f, 1.0f);
			BubbleFlat.Shading.ShadowColor = FLinearColor(0.24f, 0.46f, 0.84f, 1.0f);
			BubbleFlat.Shading.Softness = 0.03f;
			BubbleFlat.Shading.OutlineWidth = 0.38f;
			BubbleFlat.Shading.OutlineColor = FLinearColor(0.06f, 0.12f, 0.32f, 1.0f);
			BubbleFlat.Shading.RimIntensity = 0.0f;
			BubbleFlat.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(BubbleFlat);

			FJWeatherCloudLayerConfig CirrusAnime;
			CirrusAnime.LayerName = TEXT("Cirrus + Anime");
			CirrusAnime.Shape.Shape = EJWeatherCloudShape::Cirrus;
			CirrusAnime.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::FractalNoise;
			CirrusAnime.Shape.Seed = 33.0f;
			CirrusAnime.Shape.Coverage = 0.46f;
			CirrusAnime.Shape.Stretch = 2.0f;
			CirrusAnime.Shape.Size = 1.10f;
			CirrusAnime.Shape.AltitudeKm = 6.2f;
			CirrusAnime.Shape.SeparationKm = 0.8f;
			CirrusAnime.Shading.Shader = EJWeatherCloudShader::Anime;
			CirrusAnime.Shading.HighlightColor = FLinearColor(1.0f, 0.96f, 0.88f, 1.0f);
			CirrusAnime.Shading.MidtoneColor = FLinearColor(0.84f, 0.93f, 1.0f, 1.0f);
			CirrusAnime.Shading.ShadowColor = FLinearColor(0.46f, 0.64f, 0.94f, 1.0f);
			CirrusAnime.Shading.RimIntensity = 1.10f;
			CirrusAnime.Shading.Opacity = 0.78f;
			CirrusAnime.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(CirrusAnime);

			RunShot(TEXT("set4_mixed/mixed_01_BubbleFlatToon_Plus_CirrusAnime"), FixedTimeHours, St);
		}
		{
			// Mixed 2 (Composable Rim + Outline on Cel Shading): Fantasy Sky | Layer 0: ToweringCumulus + CelShading + Outline + Rim + Layer 1: Ribbon + Gradient
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Fantasy);

			FJWeatherCloudLayerConfig L0;
			L0.Shape.Shape = EJWeatherCloudShape::ToweringCumulus;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L0.Shape.Seed = 15.0f;
			L0.Shape.Coverage = 0.52f;
			L0.Shape.VerticalGrowth = 1.45f;
			L0.Shape.AltitudeKm = 2.2f;
			L0.Shading.Shader = EJWeatherCloudShader::CelShading;
			L0.Shading.Bands = 4;
			L0.Shading.Softness = 0.06f;
			L0.Shading.OutlineWidth = 0.48f;
			L0.Shading.OutlineColor = FLinearColor(0.08f, 0.08f, 0.24f, 1.0f);
			L0.Shading.RimIntensity = 2.10f;
			L0.Shading.RimWidth = 0.45f;
			L0.Shading.RimColor = FLinearColor(1.0f, 0.90f, 0.48f, 1.0f);
			L0.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L0);

			FJWeatherCloudLayerConfig L1;
			L1.Shape.Shape = EJWeatherCloudShape::Ribbon;
			L1.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::Perlin;
			L1.Shape.Seed = 21.0f;
			L1.Shape.Coverage = 0.58f;
			L1.Shape.AltitudeKm = 5.6f;
			L1.Shading.Shader = EJWeatherCloudShader::Gradient;
			L1.Shading.RimIntensity = 0.85f;
			L1.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L1);

			RunShot(TEXT("set4_mixed/mixed_02_CelShadingOutlineRim_Plus_RibbonGradient"), FixedTimeHours, St);
		}
		{
			// Mixed 3: Cel Sky | Layer 0: Floating Islands + Low Poly + Outline (MeshDisp) + Layer 1: Altocumulus + Rim Light (Worley)
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::CelSky);

			FJWeatherCloudLayerConfig L0;
			L0.Shape.Shape = EJWeatherCloudShape::FloatingIslands;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::MeshDisplacement;
			L0.Shape.Seed = 9.0f;
			L0.Shape.Coverage = 0.56f;
			L0.Shape.AltitudeKm = 2.2f;
			L0.Shading.Shader = EJWeatherCloudShader::LowPoly;
			L0.Shading.Bands = 4;
			L0.Shading.OutlineWidth = 0.34f;
			L0.Shading.OutlineColor = FLinearColor(0.08f, 0.14f, 0.30f, 1.0f);
			L0.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L0);

			FJWeatherCloudLayerConfig L1;
			L1.Shape.Shape = EJWeatherCloudShape::Altocumulus;
			L1.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::WorleyVoronoi;
			L1.Shape.Seed = 42.0f;
			L1.Shape.Coverage = 0.56f;
			L1.Shape.AltitudeKm = 5.4f;
			L1.Shading.Shader = EJWeatherCloudShader::RimLight;
			L1.Shading.RimIntensity = 1.95f;
			L1.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L1);

			RunShot(TEXT("set4_mixed/mixed_03_FloatingIslandsLowPoly_Plus_AltocumulusRimLight"), FixedTimeHours, St);
		}
		{
			// Mixed 4: Toon Sky | Layer 0: Cloud Sea + Posterized (Voxels) + Layer 1: Lenticular + Outlined (SDF)
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Toon);

			FJWeatherCloudLayerConfig L0;
			L0.Shape.Shape = EJWeatherCloudShape::CloudSea;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::VoxelVolumes;
			L0.Shape.Seed = 19.0f;
			L0.Shape.Coverage = 0.56f;
			L0.Shape.AltitudeKm = 2.0f;
			L0.Shape.SeparationKm = 0.9f;
			L0.Shading.Shader = EJWeatherCloudShader::Posterized;
			L0.Shading.Bands = 4;
			L0.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L0);

			FJWeatherCloudLayerConfig L1;
			L1.Shape.Shape = EJWeatherCloudShape::Lenticular;
			L1.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::SignedDistanceField;
			L1.Shape.Seed = 7.0f;
			L1.Shape.Coverage = 0.60f;
			L1.Shape.AltitudeKm = 4.6f;
			L1.Shape.EdgeErosion = 0.02f;
			L1.Shading.Shader = EJWeatherCloudShader::Outlined;
			L1.Shading.OutlineWidth = 0.52f;
			L1.Shading.OutlineColor = FLinearColor(0.08f, 0.14f, 0.34f, 1.0f);
			L1.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L1);

			RunShot(TEXT("set4_mixed/mixed_04_CloudSeaPosterized_Plus_LenticularOutlined"), FixedTimeHours, St);
		}

		// =====================================================================
		// SET 5: Baseline, 3 Render Modes, All 9 Generation Methods, 5 Presets, Golden Hour Sunset
		// =====================================================================
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			Styl.SkyStyle = EJWeatherSkyStyle::Physical;
			Styl.StylizedBlend = 0.0f;
			Styl.bUseProceduralCloudLayers = false;
			RunShot(TEXT("set5_modes_gen_presets/baseline_DefaultPhysicalSky_DefaultClouds"), FixedTimeHours, St);
		}

		// 3 Rendering Modes (identical ClassicCumulus + Anime + PerlinWorley)
		const TPair<const TCHAR*, EJWeatherCloudRenderMode> RenderModeShots[] = {
			{ TEXT("set5_modes_gen_presets/mode_00_Procedural2DLayers"), EJWeatherCloudRenderMode::Procedural2DLayers },
			{ TEXT("set5_modes_gen_presets/mode_01_Stylized3D"),         EJWeatherCloudRenderMode::Stylized3D },
			{ TEXT("set5_modes_gen_presets/mode_02_Volumetric"),         EJWeatherCloudRenderMode::Volumetric }
		};
		for (const auto& Entry : RenderModeShots)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);
			Styl.CloudRenderMode = Entry.Value;

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ToweringCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 14.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.VerticalGrowth = 1.35f;
			L.Shape.AltitudeKm = 2.4f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.25f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			RunShot(Entry.Key, FixedTimeHours, St);
		}

		// All 9 Generation Methods (identical ClassicCumulus + Anime + Stylized3D)
		const TPair<const TCHAR*, EJWeatherCloudGenerationMethod> GenShots[] = {
			{ TEXT("set5_modes_gen_presets/gen_00_Perlin"),           EJWeatherCloudGenerationMethod::Perlin },
			{ TEXT("set5_modes_gen_presets/gen_01_FractalNoise"),     EJWeatherCloudGenerationMethod::FractalNoise },
			{ TEXT("set5_modes_gen_presets/gen_02_Worley"),           EJWeatherCloudGenerationMethod::WorleyVoronoi },
			{ TEXT("set5_modes_gen_presets/gen_03_PerlinWorley"),     EJWeatherCloudGenerationMethod::PerlinWorley },
			{ TEXT("set5_modes_gen_presets/gen_04_Metaballs"),        EJWeatherCloudGenerationMethod::Metaballs },
			{ TEXT("set5_modes_gen_presets/gen_05_SDF"),              EJWeatherCloudGenerationMethod::SignedDistanceField },
			{ TEXT("set5_modes_gen_presets/gen_06_MeshDisplacement"), EJWeatherCloudGenerationMethod::MeshDisplacement },
			{ TEXT("set5_modes_gen_presets/gen_07_CellularAutomata"), EJWeatherCloudGenerationMethod::CellularAutomata },
			{ TEXT("set5_modes_gen_presets/gen_08_VoxelVolumes"),     EJWeatherCloudGenerationMethod::VoxelVolumes }
		};
		for (const auto& Entry : GenShots)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = Entry.Value;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = (Entry.Value == EJWeatherCloudGenerationMethod::CellularAutomata) ? 0.50f : 0.56f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shape.Roundness = 0.78f;
			L.Motion.Evolution = 1.4f;
			L.Motion.Growth = 0.85f;
			L.Motion.Dissipation = 0.35f;
			L.Motion.WindSpeed = 0.0f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.10f;
			Styl.CloudLayers.Add(L);

			RunShot(Entry.Key, FixedTimeHours, St, (Entry.Value == EJWeatherCloudGenerationMethod::CellularAutomata) ? 14 : 6);
		}

		// 5 Editable Example Presets + Golden Hour Sunset
		struct FPresetShotDef
		{
			const TCHAR* Name;
			const TCHAR* AssetPath;
			float TimeOfDayHours;
		};
		const FPresetShotDef PresetShots[] = {
			{ TEXT("set5_modes_gen_presets/preset_01_AnimeSummer"),      TEXT("/JWeather/Presets/DA_JWeather_AnimeSummer.DA_JWeather_AnimeSummer"),           FixedTimeHours },
			{ TEXT("set5_modes_gen_presets/preset_02_CartoonAdventure"), TEXT("/JWeather/Presets/DA_JWeather_CartoonAdventure.DA_JWeather_CartoonAdventure"), FixedTimeHours },
			{ TEXT("set5_modes_gen_presets/preset_03_FantasySunset"),    TEXT("/JWeather/Presets/DA_JWeather_FantasySunset.DA_JWeather_FantasySunset"),       GoldenHourTime },
			{ TEXT("set5_modes_gen_presets/preset_04_AnimeStorm"),       TEXT("/JWeather/Presets/DA_JWeather_AnimeStorm.DA_JWeather_AnimeStorm"),             14.0f },
			{ TEXT("set5_modes_gen_presets/preset_05_Minimalist"),       TEXT("/JWeather/Presets/DA_JWeather_Minimalist.DA_JWeather_Minimalist"),             FixedTimeHours }
		};
		for (const FPresetShotDef& Entry : PresetShots)
		{
			if (UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, Entry.AssetPath))
			{
				RunShot(Entry.Name, Entry.TimeOfDayHours, Preset->BuildWeatherState(), 10);
			}
			else
			{
				UE_LOG(LogJWeather, Error, TEXT("JWeatherVisualVerify: failed to load preset '%s'"), Entry.AssetPath);
				++FailedCount;
			}
		}

		// Golden Hour Sunset Time-of-Day check on Anime Summer preset
		if (UJWeatherPreset* AnimeSummer = LoadObject<UJWeatherPreset>(nullptr, TEXT("/JWeather/Presets/DA_JWeather_AnimeSummer.DA_JWeather_AnimeSummer")))
		{
			RunShot(TEXT("set5_modes_gen_presets/tod_AnimeSummer_GoldenHourSunset"), GoldenHourTime, AnimeSummer->BuildWeatherState(), 10);
		}
	}

	// =========================================================================
	// PART B: REAL-GPU D3D12 HARDWARE TIMESTAMP PERFORMANCE BENCHMARKS (1920x1080)
	// =========================================================================
	if (!bSkipBenchmarks)
	{
		UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: starting real-GPU D3D12 timestamp benchmarks (1920x1080)..."));

		const int32 BenchW = 1920;
		const int32 BenchH = 1080;
		const int32 WarmupFrames = 12;
		const int32 SampleFrames = 45;

		UTextureRenderTarget2D* BenchRT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		BenchRT->AddToRoot();
		BenchRT->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
		BenchRT->InitAutoFormat(BenchW, BenchH);
		BenchRT->bForceLinearGamma = false;
		BenchRT->UpdateResourceImmediate(true);

		UTextureRenderTarget2D* SanitySmallRT = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		SanitySmallRT->AddToRoot();
		SanitySmallRT->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
		SanitySmallRT->InitAutoFormat(256, 144);
		SanitySmallRT->bForceLinearGamma = false;
		SanitySmallRT->UpdateResourceImmediate(true);

		CaptureComp->TextureTarget = BenchRT;

		const bool bTimestampsSupported = GSupportsTimestampRenderQueries && (GDynamicRHI != nullptr);
		UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: RHI=%s GPU=%s TimestampsSupported=%d"),
			GDynamicRHI ? GDynamicRHI->GetName() : TEXT("Unknown"),
			*GRHIAdapterName,
			bTimestampsSupported ? 1 : 0);

		auto MeasureSingleCaptureGpuMs = [&](double& OutGpuMs) -> bool
		{
			OutGpuMs = 0.0;
			if (!bTimestampsSupported)
			{
				return false;
			}

			FRenderQueryRHIRef StartQ;
			FRenderQueryRHIRef EndQ;

			ENQUEUE_RENDER_COMMAND(JWBenchStampBegin)([&StartQ, &EndQ](FRHICommandListImmediate& RHICmdList)
			{
				StartQ = RHICreateRenderQuery(RQT_AbsoluteTime);
				EndQ = RHICreateRenderQuery(RQT_AbsoluteTime);
				if (StartQ.IsValid())
				{
					RHICmdList.EndRenderQuery(StartQ.GetReference());
				}
			});

			CaptureComp->CaptureScene();

			uint64 StartUs = 0;
			uint64 EndUs = 0;
			bool bStartOk = false;
			bool bEndOk = false;
			ENQUEUE_RENDER_COMMAND(JWBenchStampEndAndRead)([&StartQ, &EndQ, &StartUs, &EndUs, &bStartOk, &bEndOk](FRHICommandListImmediate& RHICmdList)
			{
				if (EndQ.IsValid())
				{
					RHICmdList.EndRenderQuery(EndQ.GetReference());
				}
				RHICmdList.SubmitAndBlockUntilGPUIdle();
				if (StartQ.IsValid() && EndQ.IsValid())
				{
					bStartOk = RHIGetRenderQueryResult(StartQ.GetReference(), StartUs, true);
					bEndOk = RHIGetRenderQueryResult(EndQ.GetReference(), EndUs, true);
				}
				StartQ.SafeRelease();
				EndQ.SafeRelease();
			});
			FlushRenderingCommands();

			if (bStartOk && bEndOk && EndUs >= StartUs)
			{
				OutGpuMs = static_cast<double>(EndUs - StartUs) * 0.001; // microseconds -> ms
				return true;
			}
			return false;
		};

		auto RunBenchCase = [&](
			const FString& Group,
			const FString& Name,
			bool bIsBaseline,
			const FString& RenderModeLabel,
			const FJWeatherState& State,
			double OneTimeMs,
			const FString& OneTimeNote,
			const FString& Notes) -> FBenchmarkRow
		{
			FBenchmarkRow Row;
			Row.Group = Group;
			Row.Name = Name;
			Row.bIsBaseline = bIsBaseline;
			Row.RenderMode = RenderModeLabel;
			Row.SampleCount = SampleFrames;
			Row.OneTimeSetupMs = OneTimeMs;
			Row.OneTimeNote = OneTimeNote;
			Row.Notes = Notes;

			SkyRig->SolarAzimuthOffsetDegrees = FixedAzimuthOffset;
			SkyRig->SetTimeOfDayHours(FixedTimeHours);
			Subsystem->SetWeatherStateImmediate(State);

			if (GShaderCompilingManager)
			{
				GShaderCompilingManager->FinishAllCompilation();
			}

			// Discard warmup frames (PSO, caches, steady-state GPU clocks)
			for (int32 w = 0; w < WarmupFrames; ++w)
			{
				Subsystem->Tick(0.016667f);
				double DummyMs = 0.0;
				MeasureSingleCaptureGpuMs(DummyMs);
			}

			TArray<double> GpuSamples;
			TArray<double> CpuSamples;
			GpuSamples.Reserve(SampleFrames);
			CpuSamples.Reserve(SampleFrames);

			for (int32 s = 0; s < SampleFrames; ++s)
			{
				const double CpuT0 = FPlatformTime::Seconds();
				Subsystem->Tick(0.016667f);
				const double CpuT1 = FPlatformTime::Seconds();
				CpuSamples.Add((CpuT1 - CpuT0) * 1000.0);

				double GpuMs = 0.0;
				if (MeasureSingleCaptureGpuMs(GpuMs) && GpuMs > 0.0)
				{
					GpuSamples.Add(GpuMs);
				}
			}

			Row.ValidGpuSamples = GpuSamples.Num();
			Row.MedianCpuMs = ComputePercentile(CpuSamples, 0.50);
			if (GpuSamples.Num() >= SampleFrames / 2)
			{
				Row.MedianGpuMs = ComputePercentile(GpuSamples, 0.50);
				Row.P25GpuMs = ComputePercentile(GpuSamples, 0.25);
				Row.P75GpuMs = ComputePercentile(GpuSamples, 0.75);
				Row.MinGpuMs = ComputePercentile(GpuSamples, 0.0);
				Row.MaxGpuMs = ComputePercentile(GpuSamples, 1.0);
				Row.bReliable = true;
			}
			else
			{
				Row.bReliable = false;
				Row.Notes += TEXT(" [UNRELIABLE: insufficient valid GPU timestamp samples]");
			}

			UE_LOG(LogJWeather, Display, TEXT("BENCH [%s] %-22s | GPU med=%.3f ms (IQR %.3f-%.3f) | CPU med=%.3f ms | Setup=%.3f ms | Mode=%s"),
				*Group, *Name, Row.MedianGpuMs, Row.P25GpuMs, Row.P75GpuMs, Row.MedianCpuMs, Row.OneTimeSetupMs, *RenderModeLabel);
			return Row;
		};

		// Sanity Check: verify GPU timestamps reflect real load (256x144 2D vs 1920x1080 2D vs 1920x1080 4-layer Volumetric)
		double SanitySmallMs = 0.0;
		double SanityFull2DMs = 0.0;
		double SanityFull4VolMs = 0.0;
		{
			FJWeatherState St2D = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl2D = St2D.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl2D, EJWeatherSkyStyle::Anime);
			Styl2D.CloudRenderMode = EJWeatherCloudRenderMode::Procedural2DLayers;
			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			Styl2D.CloudLayers.Add(L);

			CaptureComp->TextureTarget = SanitySmallRT;
			FBenchmarkRow RSmall = RunBenchCase(TEXT("Sanity"), TEXT("256x144_2D_1Layer"), false, TEXT("Procedural2DLayers"), St2D, -1.0, TEXT("N/A"), TEXT("Low-load sanity check"));
			SanitySmallMs = RSmall.MedianGpuMs;

			CaptureComp->TextureTarget = BenchRT;
			FBenchmarkRow RFull2D = RunBenchCase(TEXT("Sanity"), TEXT("1920x1080_2D_1Layer"), false, TEXT("Procedural2DLayers"), St2D, -1.0, TEXT("N/A"), TEXT("Full-HD 2D sanity check"));
			SanityFull2DMs = RFull2D.MedianGpuMs;

			FJWeatherState StVol4 = MakeBaseDayState();
			FJWeatherStylizedFragment& StylVol4 = StVol4.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(StylVol4, EJWeatherSkyStyle::Anime);
			StylVol4.CloudRenderMode = EJWeatherCloudRenderMode::Volumetric;
			for (int32 li = 0; li < 4; ++li)
			{
				FJWeatherCloudLayerConfig VL = L;
				VL.Shape.Seed = 10.0f + li * 7.0f;
				VL.Shape.AltitudeKm = 1.8f + li * 1.4f;
				StylVol4.CloudLayers.Add(VL);
			}
			FBenchmarkRow RVol4 = RunBenchCase(TEXT("Sanity"), TEXT("1920x1080_Volumetric_4Layers"), false, TEXT("Volumetric"), StVol4, -1.0, TEXT("N/A"), TEXT("Heavy-load sanity check"));
			SanityFull4VolMs = RVol4.MedianGpuMs;
		}
		const bool bSanityPassed = (SanitySmallMs > 0.005) && (SanityFull2DMs > SanitySmallMs) && (SanityFull4VolMs > SanityFull2DMs);
		UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: GPU Timestamp Sanity Check -> Small=%.3f ms, 1080p_2D=%.3f ms, 1080p_4Vol=%.3f ms (Passed=%d)"),
			SanitySmallMs, SanityFull2DMs, SanityFull4VolMs, bSanityPassed ? 1 : 0);

		TArray<FBenchmarkRow> AllRows;

		// ---- SUITE 1: All 10 Cloud Shaders (varying ONLY CloudShader; fixed ClassicCumulus, PerlinWorley, Anime Sky, Stylized3D, 1 layer, 1920x1080) ----
		const TPair<const TCHAR*, EJWeatherCloudShader> BenchShaders[] = {
			{ TEXT("Realistic"),  EJWeatherCloudShader::Realistic },
			{ TEXT("Anime"),      EJWeatherCloudShader::Anime },
			{ TEXT("CelShading"), EJWeatherCloudShader::CelShading },
			{ TEXT("SoftToon"),   EJWeatherCloudShader::SoftToon },
			{ TEXT("FlatToon"),   EJWeatherCloudShader::FlatToon },
			{ TEXT("Outlined"),   EJWeatherCloudShader::Outlined },
			{ TEXT("RimLight"),   EJWeatherCloudShader::RimLight },
			{ TEXT("Gradient"),   EJWeatherCloudShader::Gradient },
			{ TEXT("LowPoly"),    EJWeatherCloudShader::LowPoly },
			{ TEXT("Posterized"), EJWeatherCloudShader::Posterized }
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(BenchShaders); ++i)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);
			Styl.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shading.Shader = BenchShaders[i].Value;
			L.Shading.Bands = 4;
			L.Shading.OutlineWidth = (BenchShaders[i].Value == EJWeatherCloudShader::Outlined) ? 0.58f : 0.0f;
			L.Shading.RimIntensity = (BenchShaders[i].Value == EJWeatherCloudShader::RimLight) ? 2.20f : 1.0f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			AllRows.Add(RunBenchCase(
				TEXT("CloudShaders"), BenchShaders[i].Key, i == 0, TEXT("Stylized3D"), St,
				-1.0, TEXT("N/A (pure GPU shader)"),
				(i == 0) ? TEXT("Baseline (1 layer ClassicCumulus + PerlinWorley + Anime Sky)") : TEXT("Identical shape/gen/sky/camera/mode")));
		}

		// ---- SUITE 2: All 7 Sky Styles (varying ONLY SkyStyle; fixed 1 layer ClassicCumulus + Anime + PerlinWorley, Stylized3D, 1920x1080) ----
		const TPair<const TCHAR*, EJWeatherSkyStyle> BenchSkies[] = {
			{ TEXT("Physical"),   EJWeatherSkyStyle::Physical },
			{ TEXT("Anime"),      EJWeatherSkyStyle::Anime },
			{ TEXT("Toon"),       EJWeatherSkyStyle::Toon },
			{ TEXT("CelSky"),     EJWeatherSkyStyle::CelSky },
			{ TEXT("Gradient"),   EJWeatherSkyStyle::Gradient },
			{ TEXT("Fantasy"),    EJWeatherSkyStyle::Fantasy },
			{ TEXT("Minimalist"), EJWeatherSkyStyle::Minimalist }
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(BenchSkies); ++i)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, BenchSkies[i].Value);
			Styl.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.44f;
			L.Shape.AltitudeKm = 2.6f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.05f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			AllRows.Add(RunBenchCase(
				TEXT("SkyStyles"), BenchSkies[i].Key, i == 0, TEXT("Stylized3D"), St,
				-1.0, TEXT("N/A (pure GPU shader)"),
				(i == 0) ? TEXT("Baseline (Physical SkyAtmosphereViewLuminance + identical Anime cloud layer)") : TEXT("Identical cloud layer/camera/mode")));
		}

		// Measure one-time CPU setup costs for the 3 CPU-backed generation methods (median over 15 fresh builds)
		auto MeasureOneTimeSetupMs = [&](EJWeatherCloudGenerationMethod Method, FString& OutNote) -> double
		{
			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = Method;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Motion.Evolution = 1.4f;
			L.Motion.Growth = 0.85f;
			L.Motion.Dissipation = 0.35f;

			TArray<double> Samples;
			const int32 Trials = 15;
			if (Method == EJWeatherCloudGenerationMethod::MeshDisplacement)
			{
				OutNote = TEXT("BuildDisplacedCloudMesh (Subdiv=2 icosphere)");
				for (int32 i = 0; i < Trials; ++i)
				{
					const double T0 = FPlatformTime::Seconds();
					FJWeatherProceduralCloudMeshData Mesh = FJWeatherProceduralCloudEvaluator::BuildDisplacedCloudMesh(L, 2);
					const double T1 = FPlatformTime::Seconds();
					if (Mesh.IsValid())
					{
						Samples.Add((T1 - T0) * 1000.0);
					}
				}
				return ComputePercentile(Samples, 0.50);
			}
			if (Method == EJWeatherCloudGenerationMethod::CellularAutomata)
			{
				OutNote = TEXT("24x24x8 Dobashi CA init + 2 warmup steps + 192x24 atlas pack");
				for (int32 i = 0; i < Trials; ++i)
				{
					FJWeatherCloudCellularAutomata CA;
					TArray<uint8> Atlas;
					int32 AW = 0, AH = 0;
					const double T0 = FPlatformTime::Seconds();
					CA.Initialize(10 + i, L.Shape.Coverage);
					CA.ForceSingleAutomataStep(L);
					CA.ForceSingleAutomataStep(L);
					CA.FillTextureSliceAtlas(Atlas, AW, AH);
					const double T1 = FPlatformTime::Seconds();
					Samples.Add((T1 - T0) * 1000.0);
				}
				return ComputePercentile(Samples, 0.50);
			}
			if (Method == EJWeatherCloudGenerationMethod::VoxelVolumes)
			{
				OutNote = TEXT("24x24x12 discrete voxel grid build + 288x24 atlas pack");
				for (int32 i = 0; i < Trials; ++i)
				{
					FJWeatherCloudVoxelGrid Vox;
					TArray<uint8> Atlas;
					int32 AW = 0, AH = 0;
					const double T0 = FPlatformTime::Seconds();
					Vox.Rebuild(L);
					Vox.FillTextureSliceAtlas(Atlas, AW, AH);
					const double T1 = FPlatformTime::Seconds();
					Samples.Add((T1 - T0) * 1000.0);
				}
				return ComputePercentile(Samples, 0.50);
			}
			OutNote = TEXT("N/A (pure GPU shader)");
			return -1.0;
		};

		// ---- SUITE 3: All 9 Generation Methods (varying ONLY GenMethod; fixed ClassicCumulus, Anime Shader, Anime Sky, Stylized3D, 1 layer, 1920x1080) ----
		const TPair<const TCHAR*, EJWeatherCloudGenerationMethod> BenchGens[] = {
			{ TEXT("Perlin"),           EJWeatherCloudGenerationMethod::Perlin },
			{ TEXT("FractalNoise"),     EJWeatherCloudGenerationMethod::FractalNoise },
			{ TEXT("Worley"),           EJWeatherCloudGenerationMethod::WorleyVoronoi },
			{ TEXT("PerlinWorley"),     EJWeatherCloudGenerationMethod::PerlinWorley },
			{ TEXT("Metaballs"),        EJWeatherCloudGenerationMethod::Metaballs },
			{ TEXT("SDF"),              EJWeatherCloudGenerationMethod::SignedDistanceField },
			{ TEXT("MeshDisplacement"), EJWeatherCloudGenerationMethod::MeshDisplacement },
			{ TEXT("CellularAutomata"), EJWeatherCloudGenerationMethod::CellularAutomata },
			{ TEXT("VoxelVolumes"),     EJWeatherCloudGenerationMethod::VoxelVolumes }
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(BenchGens); ++i)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);
			Styl.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = BenchGens[i].Value;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.10f;
			L.Motion.Evolution = 1.4f;
			L.Motion.Growth = 0.85f;
			L.Motion.Dissipation = 0.35f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			FString SetupNote;
			const double SetupMs = MeasureOneTimeSetupMs(BenchGens[i].Value, SetupNote);
			FString Notes = (i == 0)
				? TEXT("Baseline (1 layer ClassicCumulus + Anime Shader + Anime Sky)")
				: TEXT("Same Stylized3D render mode for 1:1 comparison");
			if (BenchGens[i].Value == EJWeatherCloudGenerationMethod::CellularAutomata)
			{
				Notes = TEXT("Stylized3D sampling live 192x24 PF_G8 CA slice atlas updated per-tick on CPU");
			}
			else if (BenchGens[i].Value == EJWeatherCloudGenerationMethod::VoxelVolumes)
			{
				Notes = TEXT("Stylized3D sampling 288x24 PF_G8 3D voxel slice atlas + snapped cube normals (see RenderModes for Volumetric)");
			}
			else if (BenchGens[i].Value == EJWeatherCloudGenerationMethod::MeshDisplacement)
			{
				Notes = TEXT("Stylized3D polyhedral displaced hull shader + cached displaced 3D mesh builder");
			}

			AllRows.Add(RunBenchCase(TEXT("GenerationMethods"), BenchGens[i].Key, i == 0, TEXT("Stylized3D"), St, SetupMs, SetupNote, Notes));
		}

		// ---- SUITE 4: 3 Render Modes Baseline Comparison (Procedural2DLayers [baseline], Stylized3D, Volumetric + VoxelVolumes in Volumetric) ----
		const TPair<const TCHAR*, EJWeatherCloudRenderMode> BenchModes[] = {
			{ TEXT("Procedural2DLayers"), EJWeatherCloudRenderMode::Procedural2DLayers },
			{ TEXT("Stylized3D"),         EJWeatherCloudRenderMode::Stylized3D },
			{ TEXT("Volumetric"),         EJWeatherCloudRenderMode::Volumetric }
		};
		for (int32 i = 0; i < UE_ARRAY_COUNT(BenchModes); ++i)
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);
			Styl.CloudRenderMode = BenchModes[i].Value;

			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.10f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);

			AllRows.Add(RunBenchCase(
				TEXT("RenderModes"), BenchModes[i].Key, i == 0, BenchModes[i].Key, St,
				-1.0, TEXT("N/A (pure GPU shader)"),
				(i == 0) ? TEXT("Baseline (1 slice + 1 light step)") :
				(i == 1) ? TEXT("8 parallax slices + 2 light steps") :
				           TEXT("14 Beer-Lambert slices + 3 light steps + dual-lobe HG")));
		}

		// Extra transparency row: VoxelVolumes in Volumetric mode
		{
			FJWeatherState St = MakeBaseDayState();
			FJWeatherStylizedFragment& Styl = St.FindOrAddFragment<FJWeatherStylizedFragment>();
			ApplyBaseAnimeSky(Styl, EJWeatherSkyStyle::Anime);
			Styl.CloudRenderMode = EJWeatherCloudRenderMode::Volumetric;
			FJWeatherCloudLayerConfig L;
			L.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::VoxelVolumes;
			L.Shape.Seed = 10.0f;
			L.Shape.Coverage = 0.54f;
			L.Shape.AltitudeKm = 2.5f;
			L.Shading.Shader = EJWeatherCloudShader::Anime;
			L.Shading.RimIntensity = 1.10f;
			L.Motion.WindSpeed = 0.0f;
			Styl.CloudLayers.Add(L);
			FString SetupNote;
			const double SetupMs = MeasureOneTimeSetupMs(EJWeatherCloudGenerationMethod::VoxelVolumes, SetupNote);
			AllRows.Add(RunBenchCase(
				TEXT("RenderModes"), TEXT("VoxelVolumes_Volumetric"), false, TEXT("Volumetric"), St,
				SetupMs, SetupNote, TEXT("VoxelVolumes evaluated in Volumetric 14-slice mode for render-mode transparency")));
		}

		// Serialize complete JSON report
		const Scalability::FQualityLevels Qual = Scalability::GetQualityLevels();
		const FPlatformMemoryConstants MemConst = FPlatformMemory::GetConstants();
		const uint64 RamGB = MemConst.TotalPhysicalGB;

		FString Json;
		Json += TEXT("{\n");
		Json += TEXT("  \"metadata\": {\n");
		Json += FString::Printf(TEXT("    \"gpu\": \"%s\",\n"), *EscapeJson(GRHIAdapterName));
		Json += FString::Printf(TEXT("    \"rhi\": \"%s\",\n"), *EscapeJson(GDynamicRHI ? GDynamicRHI->GetName() : TEXT("Unknown")));
		Json += FString::Printf(TEXT("    \"cpu\": \"%s\",\n"), *EscapeJson(FPlatformMisc::GetCPUBrand()));
		Json += FString::Printf(TEXT("    \"ram_gb\": %llu,\n"), RamGB);
		Json += FString::Printf(TEXT("    \"os\": \"%s\",\n"), *EscapeJson(FPlatformMisc::GetOSVersion()));
		Json += FString::Printf(TEXT("    \"engine_version\": \"%s\",\n"), *EscapeJson(FEngineVersion::Current().ToString()));
		Json += TEXT("    \"build_config\": \"Development Editor Win64 (Commandlet -AllowCommandletRendering)\",\n");
		Json += FString::Printf(TEXT("    \"resolution\": \"%dx%d\",\n"), BenchW, BenchH);
		Json += FString::Printf(TEXT("    \"scalability\": \"Effects=%d PostProcess=%d Shading=%d Shadows=%d GlobalIllumination=%d\",\n"),
			Qual.EffectsQuality, Qual.PostProcessQuality, Qual.ShadingQuality, Qual.ShadowQuality, Qual.GlobalIlluminationQuality);
		Json += FString::Printf(TEXT("    \"camera\": \"Loc=(0,0,240) Rot=(Pitch=18,Yaw=15,Roll=0) FOV=88\",\n"));
		Json += FString::Printf(TEXT("    \"time_of_day_hours\": %.2f,\n"), FixedTimeHours);
		Json += FString::Printf(TEXT("    \"sun_elevation_deg\": %.2f,\n"), FixedSunElevDeg);
		Json += TEXT("    \"seed\": 10,\n");
		Json += TEXT("    \"layer_count\": 1,\n");
		Json += TEXT("    \"vsync\": 0,\n");
		Json += TEXT("    \"max_fps\": 0,\n");
		Json += FString::Printf(TEXT("    \"warmup_frames\": %d,\n"), WarmupFrames);
		Json += FString::Printf(TEXT("    \"sampled_frames\": %d,\n"), SampleFrames);
		Json += TEXT("    \"gpu_timer_api\": \"RHI Hardware Timestamp Queries (RHICreateRenderQuery(RQT_AbsoluteTime) / RHIGetRenderQueryResult microseconds on render thread, zero PNG readback)\",\n");
		Json += TEXT("    \"cpu_timer_api\": \"FPlatformTime::Seconds around UJWeatherWorldSubsystem::Tick(0.016667f)\",\n");
		Json += FString::Printf(TEXT("    \"timestamps_supported\": %s,\n"), bTimestampsSupported ? TEXT("true") : TEXT("false"));
		Json += TEXT("    \"sanity_check\": {\n");
		Json += FString::Printf(TEXT("      \"passed\": %s,\n"), bSanityPassed ? TEXT("true") : TEXT("false"));
		Json += FString::Printf(TEXT("      \"small_256x144_2d_1layer_ms\": %.4f,\n"), SanitySmallMs);
		Json += FString::Printf(TEXT("      \"full_1920x1080_2d_1layer_ms\": %.4f,\n"), SanityFull2DMs);
		Json += FString::Printf(TEXT("      \"full_1920x1080_volumetric_4layers_ms\": %.4f\n"), SanityFull4VolMs);
		Json += TEXT("    }\n");
		Json += TEXT("  },\n");
		Json += TEXT("  \"results\": [\n");

		for (int32 i = 0; i < AllRows.Num(); ++i)
		{
			const FBenchmarkRow& R = AllRows[i];
			Json += TEXT("    {\n");
			Json += FString::Printf(TEXT("      \"group\": \"%s\",\n"), *EscapeJson(R.Group));
			Json += FString::Printf(TEXT("      \"name\": \"%s\",\n"), *EscapeJson(R.Name));
			Json += FString::Printf(TEXT("      \"is_baseline\": %s,\n"), R.bIsBaseline ? TEXT("true") : TEXT("false"));
			Json += FString::Printf(TEXT("      \"render_mode\": \"%s\",\n"), *EscapeJson(R.RenderMode));
			Json += FString::Printf(TEXT("      \"samples\": %d,\n"), R.SampleCount);
			Json += FString::Printf(TEXT("      \"valid_gpu_samples\": %d,\n"), R.ValidGpuSamples);
			Json += FString::Printf(TEXT("      \"median_gpu_ms\": %.4f,\n"), R.MedianGpuMs);
			Json += FString::Printf(TEXT("      \"p25_gpu_ms\": %.4f,\n"), R.P25GpuMs);
			Json += FString::Printf(TEXT("      \"p75_gpu_ms\": %.4f,\n"), R.P75GpuMs);
			Json += FString::Printf(TEXT("      \"min_gpu_ms\": %.4f,\n"), R.MinGpuMs);
			Json += FString::Printf(TEXT("      \"max_gpu_ms\": %.4f,\n"), R.MaxGpuMs);
			Json += FString::Printf(TEXT("      \"median_cpu_ms\": %.4f,\n"), R.MedianCpuMs);
			Json += FString::Printf(TEXT("      \"one_time_setup_ms\": %.4f,\n"), R.OneTimeSetupMs);
			Json += FString::Printf(TEXT("      \"one_time_note\": \"%s\",\n"), *EscapeJson(R.OneTimeNote));
			Json += FString::Printf(TEXT("      \"reliable\": %s,\n"), R.bReliable ? TEXT("true") : TEXT("false"));
			Json += FString::Printf(TEXT("      \"notes\": \"%s\"\n"), *EscapeJson(R.Notes));
			Json += (i + 1 < AllRows.Num()) ? TEXT("    },\n") : TEXT("    }\n");
		}

		Json += TEXT("  ]\n");
		Json += TEXT("}\n");

		const FString BenchPath = OutputDir / TEXT("benchmark_results.json");
		FFileHelper::SaveStringToFile(Json, *BenchPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: saved benchmark JSON -> %s"), *BenchPath);

		CaptureComp->TextureTarget = CaptureRT;
		BenchRT->RemoveFromRoot();
		SanitySmallRT->RemoveFromRoot();
	}

	CaptureRT->RemoveFromRoot();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	World->RemoveFromRoot();

	UE_LOG(LogJWeather, Display, TEXT("JWeatherVisualVerify: complete. Captured=%d Failed=%d OutputDir=%s"), CapturedCount, FailedCount, *OutputDir);
	return (FailedCount == 0 && (bSkipCaptures || CapturedCount > 0)) ? 0 : 1;
}
