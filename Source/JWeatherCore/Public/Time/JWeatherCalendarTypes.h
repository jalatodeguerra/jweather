// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "JWeatherCalendarTypes.generated.h"

class UJWeatherPreset;

/**
 * Astronomical season derived from day of year and hemisphere.
 */
UENUM(BlueprintType)
enum class EJWeatherSeason : uint8
{
	Spring,
	Summer,
	Autumn,
	Winter
};

/**
 * Calendar date and solar clock state supporting year/day rollover and seasonal astronomy.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCalendarDate
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar", meta = (ClampMin = "1"))
	int32 Year = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar", meta = (ClampMin = "1", ClampMax = "365"))
	int32 DayOfYear = 80;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar", meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float TimeOfDayHours = 10.0f;

	/** Returns the astronomical season for the given hemisphere (Spring equinox at day 80). */
	EJWeatherSeason GetSeason(bool bSouthernHemisphere = false) const;

	/** Returns solar declination in degrees via Cooper's equation (0 at equinox, +/-23.44 at solstices). */
	float GetSolarDeclinationDegrees() const;

	/** Advances time by DeltaHours, rolling over DayOfYear (1..365) and Year (clamped >= 1). */
	void AdvanceHours(float DeltaHours);
};

/**
 * Single predicted upcoming weather transition returned by deterministic forecast lookahead.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherForecastEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	TObjectPtr<UJWeatherPreset> Preset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	float EstimatedStartOffsetSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	float EstimatedHoldDurationSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	float EstimatedTransitionDurationSeconds = 0.0f;
};
