// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherTypes.h"
#include "JWeatherSurfaceSimulator.generated.h"

struct FJWeatherState;

/**
 * Stateful simulator tracking surface wetness, puddles, snow accumulation, and frost over time.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherSurfaceSimulator
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation")
	FJWeatherSurfaceSimState CurrentState;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PuddleWetnessThreshold = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation", meta = (ClampMin = "0.0"))
	float PuddleFillRate = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation", meta = (ClampMin = "0.0"))
	float PuddleDrainRate = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation", meta = (ClampMin = "0.0"))
	float FrostBuildRate = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Simulation", meta = (ClampMin = "0.0"))
	float FrostThawRate = 0.12f;

	void Reset();
	void SetStateImmediate(const FJWeatherSurfaceSimState& InState);
	const FJWeatherSurfaceSimState& GetState() const { return CurrentState; }

	void TickSimulation(
		const FJWeatherState& WeatherState,
		float DeltaTime,
		float SunElevationDegrees = 45.0f,
		bool bSimulateAccumulation = true,
		float ShelterFactor = 0.0f);
};
