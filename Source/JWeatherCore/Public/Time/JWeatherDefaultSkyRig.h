// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Time/JWeatherCalendarTypes.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherDefaultSkyRig.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInterface;
class USceneComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;

/**
 * Lightweight standalone 24-hour solar/lunar sky rig implementing IJWeatherTimeProvider.
 */
UCLASS(Blueprintable)
class JWEATHERCORE_API AJWeatherDefaultSkyRig : public AActor, public IJWeatherTimeProvider
{
	GENERATED_BODY()

public:
	AJWeatherDefaultSkyRig();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UDirectionalLightComponent> SunLightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UDirectionalLightComponent> MoonLightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphereComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<USkyLightComponent> SkyLightComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UExponentialHeightFogComponent> ExponentialHeightFogComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UVolumetricCloudComponent> VolumetricCloudComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UStaticMeshComponent> MoonDiscComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "JWeather|SkyRig")
	TObjectPtr<UStaticMeshComponent> SkyBackdropComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_CelestialClock, Category = "JWeather|Clock", meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float TimeOfDayHours = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "JWeather|Clock")
	bool bAdvanceTime = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "JWeather|Clock", meta = (ClampMin = "0.01"))
	float DayLengthMinutes = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "-90.0", ClampMax = "90.0"))
	float LatitudeDegrees = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock")
	float SolarAzimuthOffsetDegrees = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.0"))
	float BaseSunIntensity = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.0"))
	float BaseMoonIntensity = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_CelestialClock, Category = "JWeather|Moon", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MoonPhase = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_CelestialClock, Category = "JWeather|Moon")
	bool bAutoLunarPhaseFromCalendar = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon")
	FLinearColor MoonLightColor = FLinearColor(0.58f, 0.72f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon", meta = (ClampMin = "0.0"))
	float NightSkyLightMinimumIntensity = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon", meta = (ClampMin = "0.0"))
	float MoonDiscDistanceCm = 350000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon", meta = (ClampMin = "0.0"))
	float MoonDiscScale = 140.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon")
	bool bShowMoonDiscMesh = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Moon")
	TSoftObjectPtr<UMaterialInterface> MoonDiscMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|SkyRig")
	TSoftObjectPtr<UMaterialInterface> SkyBackdropMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|SkyRig")
	TSoftObjectPtr<UMaterialInterface> VolumetricCloudMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	bool bEnableSeasonalDeclination = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_CelestialClock, Category = "JWeather|Calendar", meta = (ClampMin = "1"))
	int32 Year = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_CelestialClock, Category = "JWeather|Calendar", meta = (ClampMin = "1", ClampMax = "365"))
	int32 DayOfYear = 80;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Calendar")
	TMap<EJWeatherSeason, float> SeasonalTemperatureOffsets;

	/** Wraps TimeOfDayHours into [0, 24) and updates celestial rotations and horizon fading immediately. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Clock")
	void SetTimeOfDayHours(float NewTimeHours);

	/** Wraps DayOfYear into [1, 365] and updates celestial transforms immediately. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Calendar")
	void SetDayOfYear(int32 NewDayOfYear);

	/** Returns the current calendar date struct derived from Year, DayOfYear, and TimeOfDayHours. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Calendar")
	FJWeatherCalendarDate GetCalendarDate() const;

	/** Returns the active season based on DayOfYear and hemisphere (LatitudeDegrees < 0 = southern). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Calendar")
	EJWeatherSeason GetCurrentSeason() const;

	/** Returns active solar declination in degrees, or 0.0 when seasonal declination is disabled. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Calendar")
	float GetSolarDeclinationDegrees() const;

	/** Returns the Celsius temperature offset configured for the current season. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Calendar")
	float GetSeasonalTemperatureOffset() const;

	/** Sets MoonPhase in [0, 1], disables calendar auto-phase, and updates celestial transforms immediately. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Moon")
	void SetMoonPhase(float NewPhase);

	/** Returns the active lunar phase in [0, 1] (manual MoonPhase or continuous 29.53-day calendar cycle). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Moon")
	float GetEffectiveMoonPhase() const;

	/** Returns 0.0 in full day (sun >= +5 deg), ramping smoothly to 1.0 at full night (sun <= -8 deg). */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Moon")
	float GetNightFactor() const;

	/** Updates sun and moon component orientations, twilight intensities, and visibility from current clock properties. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Clock")
	void UpdateCelestialTransforms();

	// IJWeatherTimeProvider interface
	virtual float GetTimeOfDayHours_Implementation() const override;
	virtual FVector GetSunDirection_Implementation() const override;
	virtual FVector GetMoonDirection_Implementation() const override;
	virtual float GetSunElevationDegrees_Implementation() const override;
	virtual bool IsNightTime_Implementation() const override;

	// AActor interface
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	virtual void Destroyed() override;
	virtual void Tick(float DeltaTime) override;

	static float WrapTimeOfDayHours(float Hours);
	static float ComputeTwilightFade(float ElevationDegrees);
	static float ComputeNightFactor(float SunElevationDegrees);
	static FVector ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg);
	static FVector ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg, float DeclinationDeg);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnRep_CelestialClock();

private:
	bool IsDrivenBySkyAtmosphereModule() const;
	void ApplyMoonDiscMaterialIfNeeded();
	void ApplySkyBackdropMaterialIfNeeded();
	void ApplyVolumetricCloudMaterialIfNeeded();
	void RegisterWithWeatherSubsystem();
	void UnregisterFromWeatherSubsystem();

	FSoftObjectPath CachedMoonDiscMaterialPath;
	FSoftObjectPath CachedSkyBackdropMaterialPath;
	FSoftObjectPath CachedVolumetricCloudMaterialPath;
};
