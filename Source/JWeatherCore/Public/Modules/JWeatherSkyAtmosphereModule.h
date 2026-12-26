// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherSkyAtmosphereModule.generated.h"

class AJWeatherDefaultSkyRig;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UJWeatherWorldSubsystem;

/**
 * Weather module driving SkyAtmosphere, ExponentialHeightFog, SkyLight, directional sun/moon lights,
 * and volumetric cloud MPC parameters using UE 5.9 fast paths only (no RecaptureSky or per-tick cloud setters).
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherSkyAtmosphereModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherSkyAtmosphereModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	bool bAutoDiscoverSceneComponents = true;

	/** Optional MPC override for cloud and atmosphere tint parameters; falls back to UJWeatherSettings::WeatherMPC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	TSoftObjectPtr<UMaterialParameterCollection> CloudMPC;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseSunIntensityFallback = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseMoonIntensityFallback = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseSkyLightIntensityFallback = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor BaseRayleighScattering = FLinearColor(0.175287f, 0.409607f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseMieScatteringScale = 0.003996f;

	/** Binds to the registered AJWeatherDefaultSkyRig or discovers scene sky/fog/light components via actor iteration. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Sky")
	void RefreshSceneBindings();

	/** Applies a transient one-frame intensity boost to SkyLight and SunLight (e.g. from lightning flashes). */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Sky")
	void SetLightningFlashBoost(float FlashBoost);

	// UJWeatherModule interface
	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	UMaterialParameterCollectionInstance* ResolveMPCInstance(UWorld* World);
	void ResetBindings();

	TWeakObjectPtr<AJWeatherDefaultSkyRig> BoundSkyRig;
	TWeakObjectPtr<USkyAtmosphereComponent> BoundSkyAtmosphere;
	TWeakObjectPtr<UExponentialHeightFogComponent> BoundHeightFog;
	TWeakObjectPtr<USkyLightComponent> BoundSkyLight;
	TWeakObjectPtr<UDirectionalLightComponent> BoundSunLight;
	TWeakObjectPtr<UDirectionalLightComponent> BoundMoonLight;

	TWeakObjectPtr<UMaterialParameterCollection> CachedMPCAsset;
	TWeakObjectPtr<UMaterialParameterCollectionInstance> CachedMPCInstance;

	FLinearColor CachedBaseRayleighScattering = FLinearColor(0.175287f, 0.409607f, 1.0f, 1.0f);
	float CachedBaseMieScatteringScale = 0.003996f;
	float CachedBaseSunIntensity = 10.0f;
	float CachedBaseMoonIntensity = 0.35f;
	float CachedBaseSkyLightIntensity = 1.0f;

	float PendingLightningFlashBoost = 0.0f;
	float AccumulatedCloudWindDrift = 0.0f;
	bool bPendingRetryDiscovery = false;
};
