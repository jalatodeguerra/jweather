// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "JWeatherDynamicWindBridgeModule.generated.h"

/**
 * Optional weather module bridging JWeather wind state into UE 5.9 experimental DynamicWind
 * (SM6 Nanite foliage). Gracefully no-ops when UDynamicWindSubsystem is unavailable.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERDYNAMICWIND_API UJWeatherDynamicWindBridgeModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherDynamicWindBridgeModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DynamicWind", meta = (ClampMin = "0.0"))
	float WindSpeedScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DynamicWind", meta = (ClampMin = "0.0"))
	float WindAmplitudeScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DynamicWind")
	bool bIncludeGustModulation = true;

	/** Returns true if the world currently hosts a UDynamicWindSubsystem (SM6 and DynamicWind.Enable=1). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|DynamicWind")
	bool IsDynamicWindAvailable() const;

	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	float EvaluateGustWave() const;

	double GustPhase = 0.0;
	bool bLoggedUnavailable = false;
};
