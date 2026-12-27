// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherSkyAtmosphereModule.generated.h"

class AJWeatherDefaultSkyRig;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UTexture2D;
class UVolumetricCloudComponent;
class UJWeatherWorldSubsystem;
struct FJWeatherStylizedFragment;

/**
 * Weather module driving SkyAtmosphere, ExponentialHeightFog, SkyLight, directional sun/moon lights,
 * volumetric cloud MPC parameters, and a cached UMaterialInstanceDynamic on UVolumetricCloudComponent
 * using UE 5.9 fast paths only (no RecaptureSky or per-tick cloud component setters).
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
	float BaseMoonIntensityFallback = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseSkyLightIntensityFallback = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float NightSkyLightMinimumFallback = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor BaseRayleighScattering = FLinearColor(0.175287f, 0.409607f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky", meta = (ClampMin = "0.0"))
	float BaseMieScatteringScale = 0.003996f;

	/** Drives UVolumetricCloudComponent via a single cached UMaterialInstanceDynamic created once on binding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	bool bDriveVolumetricCloudMID = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudCoverageParamName = TEXT("Cloud_GlobalCoverage");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudDensityParamName = TEXT("Cloud_GlobalDensity");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName StormCloudsParamName = TEXT("StormClouds");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudAlbedoParamName = TEXT("Cloud_AlbedoColor");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName WindControlsParamName = TEXT("Layout_WindControls");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName LightningColorParamName = TEXT("Storm_LightningColor");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName LightningAnimParamName = TEXT("Storm_LightningAnim");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudTypeParamName = TEXT("Layout_CloudType");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudTypeMaskParamName = TEXT("Layout_CloudTypeMask");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName CloudGlobalScaleParamName = TEXT("Layout_CloudGlobalScale");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName MultiscatterParamName = TEXT("Multiscatter_Controls");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName StormAlbedoParamName = TEXT("Storm_AlbedoColor");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName GlobalTexturePlacementParamName = TEXT("Layout_GlobalTexturePlacement");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName NoiseBiasParamName = TEXT("Noise_Bias");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FName NoiseStrengthParamName = TEXT("Noise_Strength");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	float CoverageOutputMin = -0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	float CoverageOutputMax = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	float DensityOutputMin = 0.006f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	float DensityOutputMax = 0.020f;

	/** Binds to the registered AJWeatherDefaultSkyRig or discovers scene sky/fog/light components via actor iteration. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Sky")
	void RefreshSceneBindings();

	/** Applies a transient one-frame intensity boost to SkyLight and SunLight (e.g. from lightning flashes). */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Sky")
	void SetLightningFlashBoost(float FlashBoost);

	/** Called by UJWeatherStylizedSkyModule so volumetric cloud visibility has a single authoritative owner. */
	void SetStylizedCloudHideRequested(bool bShouldHide);

	/** Returns true if this module is currently driving the specified sky rig actor. */
	bool IsDrivingSkyRig(const AJWeatherDefaultSkyRig* SkyRig) const;

	/** Returns the currently bound directional sun light component, if any. */
	UDirectionalLightComponent* GetBoundSunLight() const { return BoundSunLight.Get(); }

	/** Returns the currently bound directional moon light component, if any. */
	UDirectionalLightComponent* GetBoundMoonLight() const { return BoundMoonLight.Get(); }

	// UJWeatherModule interface
	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	UMaterialParameterCollectionInstance* ResolveMPCInstance(UWorld* World);
	void ResetBindings();
	void RestoreBoundComponentBaselines();
	void RestoreCloudMaterial();
	void RestoreSkyBackdropMaterial();
	void ApplyEffectiveCloudVisibility();
	void UpdateSkyBackdropTexture(const FJWeatherStylizedFragment* StylizedFrag);

	TWeakObjectPtr<AJWeatherDefaultSkyRig> BoundSkyRig;
	TWeakObjectPtr<USkyAtmosphereComponent> BoundSkyAtmosphere;
	TWeakObjectPtr<UExponentialHeightFogComponent> BoundHeightFog;
	TWeakObjectPtr<USkyLightComponent> BoundSkyLight;
	TWeakObjectPtr<UDirectionalLightComponent> BoundSunLight;
	TWeakObjectPtr<UDirectionalLightComponent> BoundMoonLight;

	TWeakObjectPtr<UVolumetricCloudComponent> CachedCloudComponent;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CloudMID;

	TWeakObjectPtr<UMaterialInterface> OriginalCloudMaterial;

	TWeakObjectPtr<UStaticMeshComponent> CachedSkyBackdropComponent;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SkyBackdropMID;

	TWeakObjectPtr<UMaterialInterface> OriginalSkyBackdropMaterial;

	FSoftObjectPath CachedSkyBackdropTexturePath;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CachedSkyBackdropTexture;

	TWeakObjectPtr<UMaterialParameterCollection> CachedMPCAsset;
	FSoftObjectPath FailedMPCPath;
	TWeakObjectPtr<UMaterialParameterCollectionInstance> CachedMPCInstance;

	FLinearColor CachedBaseRayleighScattering = FLinearColor(0.175287f, 0.409607f, 1.0f, 1.0f);
	float CachedBaseMieScatteringScale = 0.003996f;
	float CachedBaseSunIntensity = 10.0f;
	float CachedBaseMoonIntensity = 2.2f;
	float CachedBaseSkyLightIntensity = 1.0f;
	FLinearColor CachedBaseSkyLightColor = FLinearColor::White;
	bool bSavedOriginalCloudVisibility = true;
	bool bHasSavedOriginalCloudVisibility = false;
	bool bSavedOriginalBackdropVisibility = true;
	bool bHasSavedOriginalBackdropVisibility = false;

	float PendingLightningFlashBoost = 0.0f;
	float RetryDiscoveryCooldown = 0.0f;
	bool bPendingRetryDiscovery = false;
	bool bPrevDriveVolumetricCloudMID = true;
	bool bCloudHiddenByOpacity = false;
	bool bCloudHiddenByStylized = false;
};
