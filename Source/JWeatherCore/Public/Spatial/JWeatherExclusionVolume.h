// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherTypes.h"
#include "GameFramework/Volume.h"
#include "JWeatherExclusionVolume.generated.h"

/**
 * Spatial volume marking sheltered indoor/covered regions that suppress weather effects.
 */
UCLASS(Blueprintable)
class JWEATHERCORE_API AJWeatherExclusionVolume : public AVolume
{
	GENERATED_BODY()

public:
	AJWeatherExclusionVolume();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShelterStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "0.0"))
	float BlendRadius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bSuppressPrecipitation = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bSuppressWetness = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bMuffleAudio = true;

	/** Returns whether this exclusion volume suppresses the requested shelter channel. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	bool AppliesToShelterChannel(EJWeatherShelterChannel Channel) const;

	/**
	 * Computes the smoothstep shelter factor [0, ShelterStrength] at the given world location.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	float ComputeShelterFactorAtLocation(const FVector& WorldLocation) const;

	/**
	 * Computes the smoothstep shelter factor [0, ShelterStrength] for a specific shelter channel.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	float ComputeShelterFactorForChannel(const FVector& WorldLocation, EJWeatherShelterChannel Channel) const;

	// AActor interface
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	virtual void Destroyed() override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UnregisterFromWeatherSubsystem();
};
