// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Data/JWeatherState.h"
#include "JWeatherDriver.generated.h"

class UJWeatherPreset;
class UJWeatherWorldSubsystem;

/**
 * Base class for pluggable weather drivers that generate the global weather state each tick.
 */
UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherDriver : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Driver")
	void InitializeDriver(UJWeatherWorldSubsystem* InSubsystem);
	virtual void InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem);

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Driver")
	void DeinitializeDriver();
	virtual void DeinitializeDriver_Implementation();

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Driver")
	void TickDriver(float DeltaTime);
	virtual void TickDriver_Implementation(float DeltaTime);

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Driver")
	void EvaluateGlobalWeather(FJWeatherState& OutState);
	virtual void EvaluateGlobalWeather_Implementation(FJWeatherState& OutState);

	/** Called by UJWeatherWorldSubsystem::SetWeatherPreset when this driver is active. Return true if handled. */
	virtual bool HandleSetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration) { return false; }

	/** Called by UJWeatherWorldSubsystem::SetWeatherStateImmediate when this driver is active. Return true if handled. */
	virtual bool HandleSetWeatherStateImmediate(const FJWeatherState& NewState) { return false; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver")
	UJWeatherWorldSubsystem* GetWeatherSubsystem() const;

protected:
	TWeakObjectPtr<UJWeatherWorldSubsystem> WeatherSubsystem;
};
