// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "JWeatherTypes.generated.h"

UENUM(BlueprintType)
enum class EJWeatherBlendMode : uint8
{
	Override,
	Additive,
	Multiply
};

UENUM(BlueprintType)
enum class EJWeatherCloudType : uint8
{
	Cumulus,
	ToweringCumulonimbus,
	AltocumulusMackerel,
	CirrusWisps,
	StratusOvercast
};

UENUM(BlueprintType)
enum class EJWeatherShelterChannel : uint8
{
	Any,
	Precipitation,
	Wetness,
	Audio
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherSurfaceSimState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Wetness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PuddleLevel = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SnowAccumulation = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FrostLevel = 0.0f;

	static FJWeatherSurfaceSimState Lerp(const FJWeatherSurfaceSimState& A, const FJWeatherSurfaceSimState& B, float Alpha)
	{
		const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
		FJWeatherSurfaceSimState Result;
		Result.Wetness = FMath::Lerp(A.Wetness, B.Wetness, ClampedAlpha);
		Result.PuddleLevel = FMath::Lerp(A.PuddleLevel, B.PuddleLevel, ClampedAlpha);
		Result.SnowAccumulation = FMath::Lerp(A.SnowAccumulation, B.SnowAccumulation, ClampedAlpha);
		Result.FrostLevel = FMath::Lerp(A.FrostLevel, B.FrostLevel, ClampedAlpha);
		return Result;
	}
};
