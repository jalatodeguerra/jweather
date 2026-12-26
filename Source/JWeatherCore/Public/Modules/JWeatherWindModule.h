// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/WeakObjectPtr.h"
#include "JWeatherWindModule.generated.h"

class AWindDirectionalSource;
class UWindDirectionalSourceComponent;

/**
 * Output module that drives a directional wind source component with deterministic gusts
 * and exposes spatial wind sampling with Perlin noise turbulence.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherWindModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherWindModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind")
	bool bAutoDiscoverWindSource = true;

	/** When true, spawns a transient AWindDirectionalSource in Game/PIE worlds if none is found. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind")
	bool bAutoSpawnWindSourceIfMissing = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0"))
	float StrengthScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Wind", meta = (ClampMin = "0.0"))
	float SpeedScale = 1.0f;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Wind")
	void RefreshWindSourceBinding();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Wind")
	FVector GetCurrentWindVelocity() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Wind")
	FVector SampleWindVelocityAtLocation(const FVector& WorldLocation) const;

	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	float EvaluateGustWave() const;

	TWeakObjectPtr<UWindDirectionalSourceComponent> BoundWindComponent;
	TWeakObjectPtr<AWindDirectionalSource> SpawnedWindActor;

	FVector CurrentWindVelocity = FVector::ZeroVector;
	FVector LastWindDirection = FVector::ForwardVector;
	double GustPhase = 0.0;
	float CurrentInstantaneousGust = 0.0f;
	float LastWindSpeed = 0.0f;
	float LastGustStrength = 0.0f;
	float LastTurbulence = 0.0f;
	bool bHasAttemptedDiscovery = false;
};
