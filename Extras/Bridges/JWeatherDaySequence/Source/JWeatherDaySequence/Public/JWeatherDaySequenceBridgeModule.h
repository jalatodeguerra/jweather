// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/WeakObjectPtr.h"
#include "JWeatherDaySequenceBridgeModule.generated.h"

class ADaySequenceActor;
class UDaySequenceSubsystem;
class UDirectionalLightComponent;
class UJWeatherWorldSubsystem;

/**
 * JWeather module that bridges UE 5.9 DaySequence actors as an IJWeatherTimeProvider.
 * Runs at ExecutionPriority 5 (before UJWeatherSkyAtmosphereModule).
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERDAYSEQUENCE_API UJWeatherDaySequenceBridgeModule : public UJWeatherModule, public IJWeatherTimeProvider
{
	GENERATED_BODY()

public:
	UJWeatherDaySequenceBridgeModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DaySequence")
	bool bRegisterAsTimeProvider = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DaySequence", meta = (ClampMin = "-90.0", ClampMax = "90.0"))
	float FallbackLatitudeDegrees = 35.0f;

	UFUNCTION(BlueprintCallable, Category = "JWeather|DaySequence")
	void RefreshDaySequenceBinding();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|DaySequence")
	ADaySequenceActor* GetBoundDaySequenceActor() const;

	// UJWeatherModule interface
	virtual void InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

	// IJWeatherTimeProvider interface
	virtual float GetTimeOfDayHours_Implementation() const override;
	virtual FVector GetSunDirection_Implementation() const override;
	virtual FVector GetMoonDirection_Implementation() const override;
	virtual float GetSunElevationDegrees_Implementation() const override;
	virtual bool IsNightTime_Implementation() const override;

private:
	void BindToDaySequenceSubsystem(UWorld* World);
	void UnbindFromDaySequenceSubsystem();
	void ResolveDirectionalLights(UWorld* World, ADaySequenceActor* Actor);
	void HandleDaySequenceActorSet(ADaySequenceActor* NewActor);

	TWeakObjectPtr<ADaySequenceActor> BoundDaySequenceActor;
	TWeakObjectPtr<UDaySequenceSubsystem> BoundDaySequenceSubsystem;
	TWeakObjectPtr<UDirectionalLightComponent> BoundSunLight;
	TWeakObjectPtr<UDirectionalLightComponent> BoundMoonLight;
	FDelegateHandle DaySequenceActorSetHandle;
	float RetryDiscoveryCooldown = 0.0f;
};
