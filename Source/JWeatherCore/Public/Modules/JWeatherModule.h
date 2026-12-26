// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Data/JWeatherState.h"
#include "JWeatherModule.generated.h"

class UJWeatherWorldSubsystem;

/**
 * Base class for pluggable weather modules that consume the resolved weather state each tick.
 */
UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherModule : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Module")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Module")
	int32 ExecutionPriority = 0;

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Module")
	void InitializeModule(UJWeatherWorldSubsystem* InSubsystem);
	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem);

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Module")
	void DeinitializeModule();
	virtual void DeinitializeModule_Implementation();

	UFUNCTION(BlueprintNativeEvent, Category = "JWeather|Module")
	void ApplyWeatherState(const FJWeatherState& ResolvedState, float DeltaTime);
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Module")
	UJWeatherWorldSubsystem* GetWeatherSubsystem() const;

protected:
	TWeakObjectPtr<UJWeatherWorldSubsystem> WeatherSubsystem;
};
