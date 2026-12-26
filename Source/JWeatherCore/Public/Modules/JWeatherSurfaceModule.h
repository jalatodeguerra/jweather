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

	// Vectors
	static const FName JW_WindDirection(TEXT("JW_WindDirection"));
	static const FName JW_CloudTint(TEXT("JW_CloudTint"));
	static const FName JW_AtmosphereTint(TEXT("JW_AtmosphereTint"));
	static const FName JW_LightningColor(TEXT("JW_LightningColor"));
}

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

	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;
};
