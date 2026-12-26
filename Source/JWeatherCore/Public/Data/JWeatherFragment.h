// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "JWeatherFragment.generated.h"

class UNiagaraSystem;
class USoundBase;

/**
 * Base struct for modular, polymorphic weather state fragments stored inside TInstancedStruct.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherFragment
{
	GENERATED_BODY()

	FJWeatherFragment() = default;
	FJWeatherFragment(const FJWeatherFragment&) = default;
	FJWeatherFragment& operator=(const FJWeatherFragment&) = default;
	FJWeatherFragment(FJWeatherFragment&&) = default;
	FJWeatherFragment& operator=(FJWeatherFragment&&) = default;
	virtual ~FJWeatherFragment() = default;

	/**
	 * Blends this fragment in-place toward Other by Alpha (expected to share the same UScriptStruct).
	 */
	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) {}
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherAtmosphereFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float SunIntensityMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float MoonIntensityMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float SkyLightIntensityMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float RayleighScatteringMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float MieScatteringMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere", meta = (ClampMin = "0.0"))
	float AerialPerspectiveDistanceScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Atmosphere")
	FLinearColor AtmosphereTint = FLinearColor::White;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCloudFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Coverage = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Density = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds", meta = (ClampMin = "0.0"))
	float AltitudeKm = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds", meta = (ClampMin = "0.0"))
	float LayerHeightKm = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	float WindDriftSpeed = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LightAttenuation = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clouds")
	FLinearColor CloudTint = FLinearColor::White;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherFogFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float FogDensity = 0.005f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float FogHeightFalloff = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float StartDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float EndDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog")
	FLinearColor FogInscatteringColor = FLinearColor(0.447f, 0.638f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float VolumetricFogScatteringDistribution = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float VolumetricFogExtinctionScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Fog", meta = (ClampMin = "0.0"))
	float SkyLightInscatteringStrength = 1.0f;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherPrecipitationFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation")
	FGameplayTag PrecipitationTypeTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RainIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SnowIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DustIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation", meta = (ClampMin = "0.0"))
	float ParticleSizeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation", meta = (ClampMin = "0.0"))
	float FallSpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Precipitation")
	TSoftObjectPtr<UNiagaraSystem> NiagaraSystemOverride;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherWindFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float WindDirectionDegrees = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0"))
	float WindSpeed = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GustStrength = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0"))
	float GustFrequency = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Turbulence = 0.1f;

	FVector GetWindDirectionVector() const;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherSurfaceFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetWetness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0"))
	float WetnessAccumulationRate = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0"))
	float WetnessDryingRate = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetSnowAccumulation = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0"))
	float SnowAccumulationRate = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0"))
	float SnowMeltRate = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface")
	float TemperatureCelsius = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Humidity = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Surface", meta = (ClampMin = "0.0"))
	float PuddleRippleMultiplier = 1.0f;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherAudioFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> RainLoopSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> WindLoopSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> ThunderSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float AmbientVolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "20.0", ClampMax = "20000.0"))
	float IndoorLowPassCutoffHz = 1200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float MinThunderDelaySeconds = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float MaxThunderDelaySeconds = 5.0f;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherLightningFragment : public FJWeatherFragment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning")
	bool bEnabled = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning", meta = (ClampMin = "0.0"))
	float StrikesPerMinute = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning", meta = (ClampMin = "0.0"))
	float FlashIntensity = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning")
	FLinearColor FlashColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning", meta = (ClampMin = "0.0"))
	float MinStrikeRadiusCm = 15000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning", meta = (ClampMin = "0.0"))
	float MaxStrikeRadiusCm = 80000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Lightning")
	bool bTriggerGameplayEvents = true;

	virtual void BlendWith(const FJWeatherFragment& Other, float Alpha) override;
};
