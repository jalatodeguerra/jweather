// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherState.h"
#include "Drivers/JWeatherDriver.h"
#include "UObject/ObjectPtr.h"
#include "JWeatherManualDriver.generated.h"

class UCurveFloat;
class UJWeatherPreset;
class UJWeatherWorldSubsystem;

/**
 * Weather driver supporting smooth preset transitions and direct two-preset manual/Sequencer blending.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherManualDriver : public UJWeatherDriver
{
	GENERATED_BODY()

public:
	virtual void InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void TickDriver_Implementation(float DeltaTime) override;
	virtual void EvaluateGlobalWeather_Implementation(FJWeatherState& OutState) override;
	virtual bool HandleSetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration) override;
	virtual bool HandleSetWeatherStateImmediate(const FJWeatherState& NewState) override;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Manual")
	void SetTargetPreset(UJWeatherPreset* Preset, float TransitionDuration = -1.0f);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Manual")
	void SetWeatherStateImmediate(const FJWeatherState& NewState);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Manual")
	void SetManualBlend(UJWeatherPreset* PresetA, UJWeatherPreset* PresetB, float Alpha);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Manual")
	UJWeatherPreset* GetTargetPreset() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Manual")
	bool IsTransitioning() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Manual")
	float GetTransitionAlpha() const;

private:
	UPROPERTY(Transient)
	TObjectPtr<UJWeatherPreset> TargetPreset;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> ActiveTransitionCurve;

	UPROPERTY(Transient)
	FJWeatherState CurrentState;

	UPROPERTY(Transient)
	FJWeatherState TransitionFromState;

	UPROPERTY(Transient)
	FJWeatherState TransitionTargetState;

	float TransitionElapsed = 0.0f;
	float ActiveTransitionDuration = 0.0f;
	float TransitionAlpha = 0.0f;
	bool bIsTransitioning = false;
	bool bManualBlendActive = false;
	bool bHasExplicitState = false;
};
