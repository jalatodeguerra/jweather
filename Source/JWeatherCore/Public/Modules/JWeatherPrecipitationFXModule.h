// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherPrecipitationFXModule.generated.h"

class UMaterialParameterCollection;
class UNiagaraComponent;
class UNiagaraSystem;
class UTextureRenderTarget2D;
class UWorld;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FJWeatherOnFXLightningStrike, FVector, StrikeLocation, float, DistanceCm, float, FlashIntensity);

/**
 * Output module managing transient Niagara precipitation emitters (rain, snow, dust),
 * occlusion depth map focus updates, and stochastic lightning flashes/strikes.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherPrecipitationFXModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherPrecipitationFXModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	TSoftObjectPtr<UNiagaraSystem> DefaultRainSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	TSoftObjectPtr<UNiagaraSystem> DefaultSnowSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	TSoftObjectPtr<UNiagaraSystem> DefaultDustSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	TSoftObjectPtr<UNiagaraSystem> LightningStrikeSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ActivationThreshold = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	float EmitterHeightOffsetCm = 350.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX", meta = (ClampMin = "0.0"))
	float LightningFlashDecayRate = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	int32 LightningRandomSeed = 9001;

	/** Optional override MPC asset for JW_LightningFlash/JW_LightningColor. Falls back to UJWeatherSettings::WeatherMPC. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|FX")
	TSoftObjectPtr<UMaterialParameterCollection> OverrideMPC;

	UPROPERTY(BlueprintAssignable, Category = "JWeather|FX")
	FJWeatherOnFXLightningStrike OnLightningStrike;

	UFUNCTION(BlueprintCallable, Category = "JWeather|FX")
	void TriggerLightningStrike(const FVector& StrikeLocation, float FlashIntensity = 3.0f);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|FX")
	float GetCurrentLightningFlash() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|FX")
	FVector ResolveFocusLocation() const;

	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	UNiagaraSystem* ResolveNiagaraSystem(const TSoftObjectPtr<UNiagaraSystem>& SoftSystem);
	UMaterialParameterCollection* ResolveTargetMPC();
	void PushLightningToMPC(const UWorld* World);
	void UpdateEmitterComponent(
		TObjectPtr<UNiagaraComponent>& ComponentPtr,
		UNiagaraSystem* SystemAsset,
		float Intensity,
		const FVector& EmitterLocation,
		const FVector& WindVelocity,
		float SizeMultiplier,
		float FallSpeedMultiplier,
		UTextureRenderTarget2D* OcclusionRT,
		UWorld* World);
	void DestroyEmitterComponent(TObjectPtr<UNiagaraComponent>& ComponentPtr);

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> RainComponent;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> SnowComponent;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> DustComponent;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UNiagaraSystem>> CachedNiagaraSystems;

	TSet<FName> FailedNiagaraPaths;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> CachedMPCAsset;

	TWeakObjectPtr<class UMaterialParameterCollectionInstance> CachedMPCInstance;
	FSoftObjectPath CachedMPCPath;
	FSoftObjectPath FailedMPCPath;

	FRandomStream LightningRng;
	FLinearColor CurrentLightningColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);
	float CurrentLightningFlash = 0.0f;
	float NextStrikeTimer = -1.0f;
};
