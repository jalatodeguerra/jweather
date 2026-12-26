// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "JWeatherStormCell.generated.h"

class UJWeatherPreset;

/**
 * Moving localized storm cell evaluated using horizontal (XY) distance and smoothstep falloff.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherStormCell
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	int32 CellId = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	FVector Origin = FVector::ZeroVector;

	/** Movement velocity in cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	float SpawnTimeSeconds = 0.0f;

	/** Lifetime in seconds. Values <= 0 represent an infinite-lifetime cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	float LifetimeSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm", meta = (ClampMin = "1.0"))
	float Radius = 50000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm", meta = (ClampMin = "0.0"))
	float InnerRadius = 15000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Intensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Storm")
	TObjectPtr<UJWeatherPreset> StormPreset = nullptr;

	FVector GetCurrentLocation(float CurrentTimeSeconds) const;
	bool IsExpired(float CurrentTimeSeconds) const;
	float ComputeWeightAtLocation(const FVector& WorldLocation, float CurrentTimeSeconds) const;
};
