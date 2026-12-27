// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Modules/JWeatherModule.h"
#include "JWeatherGameplayModule.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FJWeatherOnGameplayLightningStrike, FVector, StrikeLocation, float, DistanceCm, float, FlashIntensity);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FJWeatherOnWeatherThresholdCrossed, FName, ConditionName, bool, bIsActive);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FJWeatherOnGameplayLightningStrikeNative, const FVector&, float, float);
DECLARE_MULTICAST_DELEGATE_TwoParams(FJWeatherOnWeatherThresholdCrossedNative, FName, bool);

/**
 * Gameplay output module providing location-based weather queries, gameplay tag exposure,
 * threshold transition events, and lightning strike dispatch to listeners and audio modules.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherGameplayModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherGameplayModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavyRainThreshold = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeavySnowThreshold = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay", meta = (ClampMin = "0.0"))
	float HighWindThreshold = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay")
	float FreezingTemperatureCelsius = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay", meta = (ClampMin = "0.0"))
	float CustomTagActiveThreshold = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Gameplay", meta = (ClampMin = "5.0"))
	float MaxClearVisibilityMeters = 10000.0f;

	UPROPERTY(BlueprintAssignable, Category = "JWeather|Gameplay")
	FJWeatherOnGameplayLightningStrike OnLightningStrike;

	UPROPERTY(BlueprintAssignable, Category = "JWeather|Gameplay")
	FJWeatherOnWeatherThresholdCrossed OnWeatherThresholdCrossed;

	/** Native C++ mirror of OnLightningStrike for non-dynamic listeners. */
	FJWeatherOnGameplayLightningStrikeNative OnLightningStrikeNative;

	/** Native C++ mirror of OnWeatherThresholdCrossed for non-dynamic listeners. */
	FJWeatherOnWeatherThresholdCrossedNative OnWeatherThresholdCrossedNative;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Gameplay")
	void NotifyLightningStrike(const FVector& StrikeLocation, float DistanceCm, float FlashIntensity);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	float GetTemperatureAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	float GetWetnessAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	float GetVisibilityMetersAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	FGameplayTagContainer GetActiveWeatherTagsAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	bool IsRainingHeavily() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	bool IsSnowingHeavily() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	bool IsHighWind() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Gameplay")
	bool IsFreezing() const;

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	FJWeatherState SampleStateAtLocation(const FVector& WorldLocation) const;
	void UpdateThresholdState(bool& bCurrentState, bool bNewState, FName ConditionName);

	UPROPERTY(Transient)
	FJWeatherState LastResolvedState;

	bool bIsRainingHeavily = false;
	bool bIsSnowingHeavily = false;
	bool bIsHighWind = false;
	bool bIsFreezing = false;
};
