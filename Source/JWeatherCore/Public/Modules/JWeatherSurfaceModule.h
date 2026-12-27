// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherSurfaceModule.generated.h"

class UMaterialParameterCollection;

/**
 * Canonical Material Parameter Collection parameter names shared across JWeather modules.
 */
namespace FJWeatherMPCParams
{
	static constexpr int32 MaxGPUCloudLayers = 4;

	// Scalars
	static const FName JW_Wetness(TEXT("JW_Wetness"));
	static const FName JW_PuddleLevel(TEXT("JW_PuddleLevel"));
	static const FName JW_SnowAccumulation(TEXT("JW_SnowAccumulation"));
	static const FName JW_FrostLevel(TEXT("JW_FrostLevel"));
	static const FName JW_PuddleRippleMultiplier(TEXT("JW_PuddleRippleMultiplier"));
	static const FName JW_RainIntensity(TEXT("JW_RainIntensity"));
	static const FName JW_SnowIntensity(TEXT("JW_SnowIntensity"));
	static const FName JW_DustIntensity(TEXT("JW_DustIntensity"));
	static const FName JW_WindSpeed(TEXT("JW_WindSpeed"));
	static const FName JW_WindGust(TEXT("JW_WindGust"));
	static const FName JW_WindTurbulence(TEXT("JW_WindTurbulence"));
	static const FName JW_CloudCoverage(TEXT("JW_CloudCoverage"));
	static const FName JW_CloudDensity(TEXT("JW_CloudDensity"));
	static const FName JW_CloudAltitudeKm(TEXT("JW_CloudAltitudeKm"));
	static const FName JW_CloudLayerHeightKm(TEXT("JW_CloudLayerHeightKm"));
	static const FName JW_CloudWindDrift(TEXT("JW_CloudWindDrift"));
	static const FName JW_CloudLightAttenuation(TEXT("JW_CloudLightAttenuation"));
	static const FName JW_TemperatureCelsius(TEXT("JW_TemperatureCelsius"));
	static const FName JW_ShelterFactor(TEXT("JW_ShelterFactor"));
	static const FName JW_LightningFlash(TEXT("JW_LightningFlash"));
	static const FName JW_StylizedBlend(TEXT("JW_StylizedBlend"));
	static const FName JW_HorizonExponent(TEXT("JW_HorizonExponent"));
	static const FName JW_SunDiscSize(TEXT("JW_SunDiscSize"));
	static const FName JW_SunDiscSharpness(TEXT("JW_SunDiscSharpness"));
	static const FName JW_CelShadingBands(TEXT("JW_CelShadingBands"));
	static const FName JW_CloudEdgeCrispness(TEXT("JW_CloudEdgeCrispness"));
	static const FName JW_RimLightStrength(TEXT("JW_RimLightStrength"));
	static const FName JW_StarfieldIntensity(TEXT("JW_StarfieldIntensity"));
	static const FName JW_CloudType(TEXT("JW_CloudType"));
	static const FName JW_CirrusCoverage(TEXT("JW_CirrusCoverage"));
	static const FName JW_CloudScaleMultiplier(TEXT("JW_CloudScaleMultiplier"));
	static const FName JW_NightCloudVisibility(TEXT("JW_NightCloudVisibility"));
	static const FName JW_RainbowIntensity(TEXT("JW_RainbowIntensity"));
	static const FName JW_MilkyWayIntensity(TEXT("JW_MilkyWayIntensity"));
	static const FName JW_CumulusWeight(TEXT("JW_CumulusWeight"));
	static const FName JW_ToweringWeight(TEXT("JW_ToweringWeight"));
	static const FName JW_MackerelWeight(TEXT("JW_MackerelWeight"));
	static const FName JW_StratusWeight(TEXT("JW_StratusWeight"));
	static const FName JW_PaintedCloudOpacity(TEXT("JW_PaintedCloudOpacity"));
	static const FName JW_VolumetricCloudOpacity(TEXT("JW_VolumetricCloudOpacity"));
	static const FName JW_SkyboxBlend(TEXT("JW_SkyboxBlend"));
	static const FName JW_SkyboxExposure(TEXT("JW_SkyboxExposure"));
	static const FName JW_SkyboxRotationRad(TEXT("JW_SkyboxRotationRad"));
	static const FName JW_SunSize(TEXT("JW_SunSize"));
	static const FName JW_MoonSize(TEXT("JW_MoonSize"));
	static const FName JW_CloudVariationSeed(TEXT("JW_CloudVariationSeed"));
	static const FName JW_CloudShapeWarp(TEXT("JW_CloudShapeWarp"));
	static const FName JW_AnvilStormWeight(TEXT("JW_AnvilStormWeight"));
	static const FName JW_LenticularWeight(TEXT("JW_LenticularWeight"));
	static const FName JW_MoonPhase(TEXT("JW_MoonPhase"));
	static const FName JW_NightFactor(TEXT("JW_NightFactor"));

	// Procedural Sky & Multi-Layer Cloud Stack Scalars
	static const FName JW_SkyStyle(TEXT("JW_SkyStyle"));
	static const FName JW_SkyBandCount(TEXT("JW_SkyBandCount"));
	static const FName JW_SkyBandSoftness(TEXT("JW_SkyBandSoftness"));
	static const FName JW_GradientPosA(TEXT("JW_GradientPosA"));
	static const FName JW_GradientPosB(TEXT("JW_GradientPosB"));
	static const FName JW_GradientSoftness(TEXT("JW_GradientSoftness"));
	static const FName JW_SunDiscIntensity(TEXT("JW_SunDiscIntensity"));
	static const FName JW_SunHaloIntensity(TEXT("JW_SunHaloIntensity"));
	static const FName JW_SunGlowIntensity(TEXT("JW_SunGlowIntensity"));
	static const FName JW_UseProceduralCloudLayers(TEXT("JW_UseProceduralCloudLayers"));
	static const FName JW_CloudRenderMode(TEXT("JW_CloudRenderMode"));
	static const FName JW_ActiveCloudLayerCount(TEXT("JW_ActiveCloudLayerCount"));
	static const FName JW_WeatherTimeSeconds(TEXT("JW_WeatherTimeSeconds"));

	// Vectors
	static const FName JW_WindDirection(TEXT("JW_WindDirection"));
	static const FName JW_CloudTint(TEXT("JW_CloudTint"));
	static const FName JW_AtmosphereTint(TEXT("JW_AtmosphereTint"));
	static const FName JW_LightningColor(TEXT("JW_LightningColor"));
	static const FName JW_ZenithColor(TEXT("JW_ZenithColor"));
	static const FName JW_MiddleSkyColor(TEXT("JW_MiddleSkyColor"));
	static const FName JW_HorizonColor(TEXT("JW_HorizonColor"));
	static const FName JW_NadirColor(TEXT("JW_NadirColor"));
	static const FName JW_SunDiscColor(TEXT("JW_SunDiscColor"));
	static const FName JW_SunGlowColor(TEXT("JW_SunGlowColor"));
	static const FName JW_CloudLitColor(TEXT("JW_CloudLitColor"));
	static const FName JW_CloudShadowColor(TEXT("JW_CloudShadowColor"));
	static const FName JW_SunDirection(TEXT("JW_SunDirection"));
	static const FName JW_MoonDirection(TEXT("JW_MoonDirection"));
	static const FName JW_MoonColor(TEXT("JW_MoonColor"));

	// Per-Layer Procedural Cloud Stack Vector Parameter Helpers (Layers 0..3)
	static FORCEINLINE FName GetCloudLayerParamName(int32 LayerIndex, const TCHAR* Suffix)
	{
		return FName(*FString::Printf(TEXT("JW_CL%d_%s"), LayerIndex, Suffix));
	}
}

class UMaterialParameterCollectionInstance;

/**
 * Output module that pushes resolved weather state parameters to the per-world
 * Material Parameter Collection instance (never mutating asset defaults).
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherSurfaceModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherSurfaceModule();

	/** Optional override MPC asset. Falls back to UJWeatherSettings::WeatherMPC when unset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface")
	TSoftObjectPtr<UMaterialParameterCollection> OverrideMPC;

	/** When true, pushes resolved custom gameplay tag scalars and colors using their tag names as MPC parameter names. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface")
	bool bPushCustomTagChannelsToMPC = true;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Surface")
	UMaterialParameterCollection* ResolveTargetMPC() const;

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	UMaterialParameterCollectionInstance* ResolveMPCInstance(const UWorld* World);

	mutable TWeakObjectPtr<UMaterialParameterCollection> CachedMPCAsset;
	mutable FSoftObjectPath CachedMPCPath;
	mutable FSoftObjectPath FailedMPCPath;
	TWeakObjectPtr<UMaterialParameterCollectionInstance> CachedMPCInstance;
};
