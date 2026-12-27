// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Volume.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"
#include "JWeatherVolume.generated.h"

class UJWeatherPreset;

/**
 * Spatial volume that blends a weather preset and/or fragment overrides into the active weather state.
 */
UCLASS(Blueprintable)
class JWEATHERCORE_API AJWeatherVolume : public AVolume
{
	GENERATED_BODY()

public:
	AJWeatherVolume();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	bool bUnbound = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume", meta = (ClampMin = "0.0"))
	float BlendRadius = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BlendWeight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	TObjectPtr<UJWeatherPreset> WeatherPreset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume", meta = (ExcludeBaseStruct))
	TArray<TInstancedStruct<FJWeatherFragment>> OverrideFragments;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	TMap<FGameplayTag, float> OverrideCustomScalars;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Volume")
	TMap<FGameplayTag, FLinearColor> OverrideCustomColors;

	/**
	 * Computes the smoothstep blend weight [0, BlendWeight] of this volume at the given world location.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Volume")
	float ComputeBlendWeightAtLocation(const FVector& WorldLocation) const;

	/**
	 * Builds the weather state override produced by WeatherPreset layered with local fragment and parameter overrides.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Volume")
	FJWeatherState BuildOverrideState() const;

	// AActor interface
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	virtual void Destroyed() override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UnregisterFromWeatherSubsystem();
};
