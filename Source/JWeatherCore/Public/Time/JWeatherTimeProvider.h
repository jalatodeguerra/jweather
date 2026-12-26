// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "JWeatherTimeProvider.generated.h"

UINTERFACE(MinimalAPI, BlueprintType)
class UJWeatherTimeProvider : public UInterface
{
	GENERATED_BODY()
};

/**
 * Interface for external time-of-day systems to supply astronomical and solar timing to JWeather.
 */
class JWEATHERCORE_API IJWeatherTimeProvider
{
	GENERATED_BODY()

public:
	/** Returns the current time of day in hours [0, 24). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "JWeather|Time")
	float GetTimeOfDayHours() const;

	/** Returns the unit direction vector pointing toward the sun. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "JWeather|Time")
	FVector GetSunDirection() const;

	/** Returns the unit direction vector pointing toward the moon. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "JWeather|Time")
	FVector GetMoonDirection() const;

	/** Returns the sun elevation angle in degrees. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "JWeather|Time")
	float GetSunElevationDegrees() const;

	/** Returns true if it is currently night time. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "JWeather|Time")
	bool IsNightTime() const;
};
