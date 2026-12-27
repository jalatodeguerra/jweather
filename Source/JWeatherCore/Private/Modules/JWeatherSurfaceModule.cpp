// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherSurfaceModule.h"

#include "Data/JWeatherFragment.h"
#include "Engine/World.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Modules/JWeatherPrecipitationFXModule.h"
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

	// Stylized fragment (defaults to StylizedBlend = 0.0f when absent)
	const FJWeatherStylizedFragment DefaultStylized;
	const FJWeatherStylizedFragment* FoundStylized = ResolvedState.FindFragment<FJWeatherStylizedFragment>();
	const FJWeatherStylizedFragment& Stylized = FoundStylized ? *FoundStylized : DefaultStylized;

	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_StylizedBlend, Stylized.StylizedBlend);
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

	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_ZenithColor, Stylized.ZenithColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_HorizonColor, Stylized.HorizonColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_NadirColor, Stylized.NadirColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_SunDiscColor, Stylized.SunDiscColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudLitColor, Stylized.CloudLitColor);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudShadowColor, Stylized.CloudShadowColor);

	FVector SunDirection(0.0, 0.5, 0.866);
	if (UObject* TimeProvider = Subsystem->GetTimeProvider())
	{
		if (TimeProvider->GetClass()->ImplementsInterface(UJWeatherTimeProvider::StaticClass()))
		{
#if WITH_EDITOR
			FEditorScriptExecutionGuard ScriptGuard;
#endif
			SunDirection = IJWeatherTimeProvider::Execute_GetSunDirection(TimeProvider);
		}
	}
	MPCInstance->SetVectorParameterValue(
		FJWeatherMPCParams::JW_SunDirection,
		FLinearColor(static_cast<float>(SunDirection.X), static_cast<float>(SunDirection.Y), static_cast<float>(SunDirection.Z), 0.0f));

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
