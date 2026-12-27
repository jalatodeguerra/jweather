// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherSurfaceModule.h"

#include "Algo/Sort.h"
#include "Components/DirectionalLightComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Modules/JWeatherPrecipitationFXModule.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Simulation/JWeatherCloudGeneratorSim.h"
#include "Subsystem/JWeatherSettings.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Script.h"

UJWeatherSurfaceModule::UJWeatherSurfaceModule()
{
	ExecutionPriority = 20;
}

UMaterialParameterCollection* UJWeatherSurfaceModule::ResolveTargetMPC() const
{
	const TSoftObjectPtr<UMaterialParameterCollection>* DesiredSoftMPC = nullptr;
	if (!OverrideMPC.IsNull())
	{
		DesiredSoftMPC = &OverrideMPC;
	}
	else
	{
		const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>();
		if (Settings && !Settings->WeatherMPC.IsNull())
		{
			DesiredSoftMPC = &Settings->WeatherMPC;
		}
	}

	if (!DesiredSoftMPC)
	{
		CachedMPCAsset.Reset();
		CachedMPCPath.Reset();
		FailedMPCPath.Reset();
		return nullptr;
	}

	const FSoftObjectPath DesiredPath = DesiredSoftMPC->ToSoftObjectPath();
	if (UMaterialParameterCollection* Cached = CachedMPCAsset.Get())
	{
		if (CachedMPCPath == DesiredPath)
		{
			return Cached;
		}
	}

	if (FailedMPCPath == DesiredPath)
	{
		return nullptr;
	}

	UMaterialParameterCollection* Loaded = DesiredSoftMPC->LoadSynchronous();
	if (Loaded)
	{
		CachedMPCAsset = Loaded;
		CachedMPCPath = DesiredPath;
		FailedMPCPath.Reset();
	}
	else
	{
		CachedMPCAsset.Reset();
		CachedMPCPath.Reset();
		FailedMPCPath = DesiredPath;
	}

	return Loaded;
}

void UJWeatherSurfaceModule::DeinitializeModule_Implementation()
{
	CachedMPCAsset.Reset();
	CachedMPCPath.Reset();
	FailedMPCPath.Reset();
	CachedMPCInstance.Reset();

	Super::DeinitializeModule_Implementation();
}

UMaterialParameterCollectionInstance* UJWeatherSurfaceModule::ResolveMPCInstance(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	UMaterialParameterCollection* MPC = ResolveTargetMPC();
	if (!MPC)
	{
		CachedMPCInstance.Reset();
		return nullptr;
	}

	UMaterialParameterCollectionInstance* Instance = CachedMPCInstance.Get();
	if (!Instance || Instance->GetCollection() != MPC)
	{
		Instance = World->GetParameterCollectionInstance(MPC);
		CachedMPCInstance = Instance;
	}

	return Instance;
}

void UJWeatherSurfaceModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	Super::ApplyWeatherState_Implementation(ResolvedState, DeltaTime);

	const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	const UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	UMaterialParameterCollectionInstance* MPCInstance = ResolveMPCInstance(World);
	if (!MPCInstance)
	{
		return;
	}

	// Surface simulation state
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_Wetness, ResolvedState.SurfaceSimState.Wetness);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_PuddleLevel, ResolvedState.SurfaceSimState.PuddleLevel);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SnowAccumulation, ResolvedState.SurfaceSimState.SnowAccumulation);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_FrostLevel, ResolvedState.SurfaceSimState.FrostLevel);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_ShelterFactor, ResolvedState.ShelterFactor);

	// Surface fragment
	if (const FJWeatherSurfaceFragment* Surface = ResolvedState.FindFragment<FJWeatherSurfaceFragment>())
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_TemperatureCelsius, Surface->TemperatureCelsius);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_PuddleRippleMultiplier, Surface->PuddleRippleMultiplier);
	}
	else
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_TemperatureCelsius, 20.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_PuddleRippleMultiplier, 1.0f);
	}

	// Precipitation fragment
	if (const FJWeatherPrecipitationFragment* Precip = ResolvedState.FindFragment<FJWeatherPrecipitationFragment>())
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_RainIntensity, Precip->RainIntensity);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SnowIntensity, Precip->SnowIntensity);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_DustIntensity, Precip->DustIntensity);
	}
	else
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_RainIntensity, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SnowIntensity, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_DustIntensity, 0.0f);
	}

	// Wind fragment
	if (const FJWeatherWindFragment* Wind = ResolvedState.FindFragment<FJWeatherWindFragment>())
	{
		const FVector WindDir = Wind->GetWindDirectionVector();
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindSpeed, Wind->WindSpeed);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindGust, Wind->GustStrength);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindTurbulence, Wind->Turbulence);
		MPCInstance->SetVectorParameterValue(
			FJWeatherMPCParams::JW_WindDirection,
			FLinearColor(static_cast<float>(WindDir.X), static_cast<float>(WindDir.Y), static_cast<float>(WindDir.Z), 0.0f));
	}
	else
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindSpeed, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindGust, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WindTurbulence, 0.0f);
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_WindDirection, FLinearColor(1.0f, 0.0f, 0.0f, 0.0f));
	}

	// Clouds fragment (JW_CloudWindDrift uses the subsystem's integrated phase to prevent UV jumps on transitions)
	const float AccumulatedCloudDrift = Subsystem->GetAccumulatedCloudWindDrift();
	if (const FJWeatherCloudFragment* Clouds = ResolvedState.FindFragment<FJWeatherCloudFragment>())
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudCoverage, Clouds->Coverage);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudDensity, Clouds->Density);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudAltitudeKm, Clouds->AltitudeKm);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLayerHeightKm, Clouds->LayerHeightKm);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudWindDrift, AccumulatedCloudDrift);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLightAttenuation, Clouds->LightAttenuation);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudType, static_cast<float>(Clouds->CloudType));
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CirrusCoverage, Clouds->CirrusCoverage);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudScaleMultiplier, Clouds->CloudScaleMultiplier);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_NightCloudVisibility, Clouds->NightCloudVisibility);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CumulusWeight, Clouds->CumulusWeight);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_ToweringWeight, Clouds->ToweringWeight);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MackerelWeight, Clouds->MackerelWeight);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_StratusWeight, Clouds->StratusWeight);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_PaintedCloudOpacity, Clouds->PaintedCloudOpacity);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_VolumetricCloudOpacity, Clouds->VolumetricCloudOpacity);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudVariationSeed, Clouds->CloudVariationSeed);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudShapeWarp, Clouds->CloudShapeWarp);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_AnvilStormWeight, Clouds->AnvilStormWeight);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_LenticularWeight, Clouds->LenticularWeight);
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudTint, Clouds->CloudTint);
	}
	else
	{
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudCoverage, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudDensity, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudAltitudeKm, 2.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLayerHeightKm, 4.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudWindDrift, AccumulatedCloudDrift);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLightAttenuation, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudType, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CirrusCoverage, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudScaleMultiplier, 1.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_NightCloudVisibility, 0.65f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CumulusWeight, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_ToweringWeight, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MackerelWeight, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_StratusWeight, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_PaintedCloudOpacity, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_VolumetricCloudOpacity, 1.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudVariationSeed, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudShapeWarp, 0.35f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_AnvilStormWeight, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_LenticularWeight, 0.0f);
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudTint, FLinearColor::White);
	}

	// Atmosphere fragment
	if (const FJWeatherAtmosphereFragment* Atmosphere = ResolvedState.FindFragment<FJWeatherAtmosphereFragment>())
	{
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_AtmosphereTint, Atmosphere->AtmosphereTint);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_RainbowIntensity, Atmosphere->RainbowIntensity);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunSize, Atmosphere->SunSize);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MoonSize, Atmosphere->MoonSize);
	}
	else
	{
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_AtmosphereTint, FLinearColor::White);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_RainbowIntensity, 0.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunSize, 1.0f);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MoonSize, 1.0f);
	}

	// Lightning flash (query registered precipitation FX module if present to avoid zero-flicker)
	float CurrentFlash = 0.0f;
	for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
	{
		if (const UJWeatherPrecipitationFXModule* FXModule = Cast<UJWeatherPrecipitationFXModule>(Module.Get()))
		{
			CurrentFlash = FXModule->GetCurrentLightningFlash();
			break;
		}
	}
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_LightningFlash, CurrentFlash);

	if (const FJWeatherLightningFragment* Lightning = ResolvedState.FindFragment<FJWeatherLightningFragment>())
	{
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_LightningColor, Lightning->FlashColor);
	}
	else
	{
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_LightningColor, FLinearColor(0.85f, 0.92f, 1.0f, 1.0f));
	}

	// Stylized fragment (defaults to Physical Sky + legacy StylizedBlend = 0.0f when absent)
	const FJWeatherStylizedFragment DefaultStylized;
	const FJWeatherStylizedFragment* FoundStylized = ResolvedState.FindFragment<FJWeatherStylizedFragment>();
	const FJWeatherStylizedFragment& Stylized = FoundStylized ? *FoundStylized : DefaultStylized;

	FVector SunDirection(0.0, 0.5, 0.866);
	float SunElevationDegrees = 45.0f;
	float TimeOfDayHours = 12.0f;
	bool bResolvedSunFromScene = false;
	if (UObject* TimeProvider = Subsystem->GetTimeProvider())
	{
		if (TimeProvider->GetClass()->ImplementsInterface(UJWeatherTimeProvider::StaticClass()))
		{
#if WITH_EDITOR
			FEditorScriptExecutionGuard ScriptGuard;
#endif
			SunDirection = IJWeatherTimeProvider::Execute_GetSunDirection(TimeProvider).GetSafeNormal();
			SunElevationDegrees = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(TimeProvider);
			TimeOfDayHours = IJWeatherTimeProvider::Execute_GetTimeOfDayHours(TimeProvider);
			bResolvedSunFromScene = !SunDirection.IsNearlyZero();
		}
	}

	// Fallback when no AJWeatherDefaultSkyRig / TimeProvider is registered:
	// read the authoritative scene AtmosphereSunLight (or visible DirectionalLight) so JW_SunDirection
	// NEVER diverges from Unreal's SkyAtmosphere / DirectionalLight to create duplicate misaligned suns.
	if (!bResolvedSunFromScene)
	{
		const UDirectionalLightComponent* SceneSun = nullptr;
		for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
		{
			if (const UJWeatherSkyAtmosphereModule* SkyAtmoMod = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
			{
				if (SkyAtmoMod->bEnabled)
				{
					SceneSun = SkyAtmoMod->GetBoundSunLight();
					break;
				}
			}
		}

		if (!SceneSun && World)
		{
			float BestLum = -1.0f;
			const UDirectionalLightComponent* AnyVisibleDir = nullptr;
			float AnyLum = -1.0f;
			for (TActorIterator<ADirectionalLight> It(const_cast<UWorld*>(World)); It; ++It)
			{
				if (const UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
				{
					if (!Comp->IsVisible())
					{
						continue;
					}
					const float Lum = Comp->Intensity * FLinearColor(Comp->GetLightColor()).GetLuminance();
					if (Comp->IsUsedAsAtmosphereSunLight() && Comp->GetAtmosphereSunLightIndex() == 0)
					{
						if (!SceneSun || Lum > BestLum)
						{
							SceneSun = Comp;
							BestLum = Lum;
						}
					}
					if (!AnyVisibleDir || Lum > AnyLum)
					{
						AnyVisibleDir = Comp;
						AnyLum = Lum;
					}
				}
			}
			if (!SceneSun)
			{
				SceneSun = AnyVisibleDir;
			}
		}

		if (SceneSun)
		{
			const FVector Fwd = SceneSun->GetForwardVector();
			if (!Fwd.IsNearlyZero())
			{
				SunDirection = (-Fwd).GetSafeNormal();
				SunElevationDegrees = FMath::RadiansToDegrees(
					FMath::Asin(FMath::Clamp(static_cast<float>(SunDirection.Z), -1.0f, 1.0f)));
				TimeOfDayHours = (SunElevationDegrees < 0.0f) ? 0.0f : ((SunElevationDegrees < 18.0f) ? 17.5f : 12.0f);
			}
		}
	}

	MPCInstance->SetVectorParameterValue(
		FJWeatherMPCParams::JW_SunDirection,
		FLinearColor(static_cast<float>(SunDirection.X), static_cast<float>(SunDirection.Y), static_cast<float>(SunDirection.Z), 0.0f));

	const EJWeatherSkyStyle EffectiveSkyStyle = Stylized.ResolveEffectiveSkyStyle();
	const bool bHasProceduralLayers = Stylized.HasActiveProceduralCloudLayers();
	const FJWeatherSkyTimeOfDayPalette ResolvedSkyPalette =
		FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(Stylized, SunElevationDegrees, TimeOfDayHours);

	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_StylizedBlend, Stylized.StylizedBlend);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyStyle, static_cast<float>(EffectiveSkyStyle));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyBandCount, FMath::Clamp(Stylized.SkyBandCount, 2.0f, 12.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyBandSoftness, FMath::Clamp(Stylized.SkyBandSoftness, 0.0f, 1.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_GradientPosA, FMath::Clamp(static_cast<float>(Stylized.GradientPositions.X), 0.02f, 0.90f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_GradientPosB, FMath::Clamp(static_cast<float>(Stylized.GradientPositions.Y), 0.08f, 0.98f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_GradientSoftness, FMath::Clamp(Stylized.GradientSoftness, 0.0f, 1.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunDiscIntensity, FMath::Clamp(Stylized.SunDisc, 0.0f, 3.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunHaloIntensity, FMath::Clamp(Stylized.SunHalo, 0.0f, 3.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunGlowIntensity, FMath::Clamp(Stylized.SunGlow, 0.0f, 3.0f));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_UseProceduralCloudLayers, bHasProceduralLayers ? 1.0f : 0.0f);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudRenderMode, static_cast<float>(Stylized.CloudRenderMode));
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_WeatherTimeSeconds, Subsystem->GetWeatherTimeSeconds());

	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_HorizonExponent, Stylized.HorizonExponent);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunDiscSize, Stylized.SunDiscSize);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SunDiscSharpness, Stylized.SunDiscSharpness);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CelShadingBands, Stylized.CelShadingBands);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudEdgeCrispness, Stylized.CloudEdgeCrispness);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_RimLightStrength, Stylized.RimLightStrength);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_StarfieldIntensity, Stylized.StarfieldIntensity);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MilkyWayIntensity, Stylized.MilkyWayIntensity);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyboxBlend, Stylized.SkyboxBlend);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyboxExposure, Stylized.SkyboxExposure);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_SkyboxRotationRad, FMath::DegreesToRadians(Stylized.SkyboxRotationDegrees));

	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_ZenithColor, ResolvedSkyPalette.ZenithColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_MiddleSkyColor, ResolvedSkyPalette.MiddleColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_HorizonColor, ResolvedSkyPalette.HorizonColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_NadirColor, Stylized.NadirColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_SunDiscColor, ResolvedSkyPalette.SunColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_SunGlowColor, ResolvedSkyPalette.SunGlowColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudLitColor, Stylized.CloudLitColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudShadowColor, Stylized.CloudShadowColor);

	// Resolve, sort back-to-front by AltitudeKm (highest first -> lowest in front), and pack up to 4 GPU cloud layers
	TArray<FJWeatherCloudLayerConfig> EffectiveLayers;
	Stylized.ResolveEffectiveCloudLayers(EffectiveLayers, ResolvedState.FindFragment<FJWeatherCloudFragment>());
	Algo::StableSort(EffectiveLayers, [](const FJWeatherCloudLayerConfig& A, const FJWeatherCloudLayerConfig& B)
	{
		return A.Shape.AltitudeKm > B.Shape.AltitudeKm;
	});

	const int32 ActiveCount = FMath::Min(EffectiveLayers.Num(), FJWeatherMPCParams::MaxGPUCloudLayers);
	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_ActiveCloudLayerCount, static_cast<float>(ActiveCount));

	const float WeatherTime = Subsystem->GetWeatherTimeSeconds();
	for (int32 LayerIdx = 0; LayerIdx < FJWeatherMPCParams::MaxGPUCloudLayers; ++LayerIdx)
	{
		if (LayerIdx < ActiveCount)
		{
			const FJWeatherCloudLayerConfig& L = EffectiveLayers[LayerIdx];
			const float WindDirRad = FMath::DegreesToRadians(L.Motion.WindDirectionDegrees);
			const float DriftDist = WeatherTime * L.Motion.WindSpeed * 0.035f;
			const float DriftX = FMath::Cos(WindDirRad) * DriftDist;
			const float DriftY = FMath::Sin(WindDirRad) * DriftDist;
			const float EvoPhase = WeatherTime * L.Motion.Evolution * 0.25f;
			const float GrowthNet = FMath::Clamp(L.Motion.Growth - L.Motion.Dissipation, -2.0f, 2.0f);

			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("Meta")),
				FLinearColor(L.bEnabled ? 1.0f : 0.0f, static_cast<float>(L.Shape.Shape), static_cast<float>(L.Shading.Shader), static_cast<float>(L.Shape.GenerationMethod)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeA")),
				FLinearColor(L.Shape.Seed, FMath::Clamp(L.Shape.Coverage, 0.0f, 1.0f), static_cast<float>(FMath::Clamp(L.Shape.PuffCount, 1, 32)), FMath::Clamp(L.Shape.Size, 0.15f, 5.0f)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeB")),
				FLinearColor(FMath::Clamp(L.Shape.Roundness, 0.0f, 1.0f), FMath::Clamp(L.Shape.Stretch, 0.2f, 5.0f), FMath::Clamp(L.Shape.VerticalGrowth, 0.0f, 2.0f), FMath::Clamp(L.Shape.BaseFlatness, 0.0f, 1.0f)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeC")),
				FLinearColor(FMath::Clamp(L.Shape.EdgeErosion, 0.0f, 1.0f), FMath::Clamp(L.Shape.AltitudeKm, 0.2f, 20.0f), FMath::Clamp(L.Shape.SeparationKm, 0.1f, 8.0f), FMath::Clamp(L.Shading.Opacity, 0.0f, 1.0f)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShadeA")),
				FLinearColor(static_cast<float>(FMath::Clamp(L.Shading.Bands, 1, 12)), FMath::Clamp(L.Shading.Softness, 0.0f, 1.0f), FMath::Clamp(L.Shading.SelfShadowStrength, 0.0f, 2.0f), FMath::Clamp(L.Shading.OutlineWidth, 0.0f, 1.0f)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShadeB")),
				FLinearColor(FMath::Clamp(L.Shading.RimIntensity, 0.0f, 3.0f), FMath::Clamp(L.Shading.RimWidth, 0.05f, 1.0f), FMath::Clamp(L.Motion.Deformation, 0.0f, 1.0f), FMath::Clamp(L.Motion.Turbulence, 0.0f, 1.0f)));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("Motion")),
				FLinearColor(DriftX, DriftY, EvoPhase, GrowthNet));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColLit")),
				FLinearColor(L.Shading.HighlightColor.R, L.Shading.HighlightColor.G, L.Shading.HighlightColor.B, L.Motion.Growth));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColMid")),
				FLinearColor(L.Shading.MidtoneColor.R, L.Shading.MidtoneColor.G, L.Shading.MidtoneColor.B, L.Motion.Dissipation));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColShad")),
				FLinearColor(L.Shading.ShadowColor.R, L.Shading.ShadowColor.G, L.Shading.ShadowColor.B, L.Motion.WindSpeed));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColOut")),
				FLinearColor(L.Shading.OutlineColor.R, L.Shading.OutlineColor.G, L.Shading.OutlineColor.B, WindDirRad));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColRim")),
				FLinearColor(L.Shading.RimColor.R, L.Shading.RimColor.G, L.Shading.RimColor.B, 1.0f));
		}
		else
		{
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("Meta")), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeC")), FLinearColor(0.0f, 2.0f, 1.0f, 0.0f));
		}
	}

	// Custom gameplay tag channels
	if (bPushCustomTagChannelsToMPC)
	{
		for (const TPair<FGameplayTag, float>& Pair : ResolvedState.CustomScalars)
		{
			if (Pair.Key.IsValid())
			{
				MPCInstance->SetScalarParameterValue(Pair.Key.GetTagName(), Pair.Value);
			}
		}

		for (const TPair<FGameplayTag, FLinearColor>& Pair : ResolvedState.CustomColors)
		{
			if (Pair.Key.IsValid())
			{
				MPCInstance->SetVectorParameterValue(Pair.Key.GetTagName(), Pair.Value);
			}
		}
	}
}
