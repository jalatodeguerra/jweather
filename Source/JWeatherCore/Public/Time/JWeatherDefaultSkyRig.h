// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Time/JWeatherTimeProvider.h"
#include "JWeatherDefaultSkyRig.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class USceneComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float TimeOfDayHours = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock")
	bool bAdvanceTime = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.01"))
	float DayLengthMinutes = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "-90.0", ClampMax = "90.0"))
	float LatitudeDegrees = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock")
	float SolarAzimuthOffsetDegrees = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.0"))
	float BaseSunIntensity = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Clock", meta = (ClampMin = "0.0"))
	float BaseMoonIntensity = 0.35f;

	/** Wraps TimeOfDayHours into [0, 24) and updates celestial rotations and horizon fading immediately. */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Clock")
	void SetTimeOfDayHours(float NewTimeHours);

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
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void Tick(float DeltaTime) override;

	static float WrapTimeOfDayHours(float Hours);
	static float ComputeTwilightFade(float ElevationDegrees);
	static FVector ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RegisterWithWeatherSubsystem();
	void UnregisterFromWeatherSubsystem();
};
