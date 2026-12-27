// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/WeakObjectPtr.h"
#include "JWeatherCelestialVaultBridgeModule.generated.h"

class ACelestialVaultDaySequenceActor;
class ADaySequenceActor;
class UDaySequenceSubsystem;
class UJWeatherWorldSubsystem;

/**
 * JWeather module that bridges UE 5.9 CelestialVaultDaySequenceActor as an IJWeatherTimeProvider
 * and applies post-update weather attenuation after CelestialVault::UpdateBodiesMotion().
 * Runs at ExecutionPriority 15 (after UJWeatherSkyAtmosphereModule).
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCELESTIALVAULT_API UJWeatherCelestialVaultBridgeModule : public UJWeatherModule, public IJWeatherTimeProvider
{
	GENERATED_BODY()

public:
	UJWeatherCelestialVaultBridgeModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|CelestialVault")
	bool bRegisterAsTimeProvider = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|CelestialVault")
	bool bApplyPostUpdateAttenuation = true;

	UFUNCTION(BlueprintCallable, Category = "JWeather|CelestialVault")
	void RefreshCelestialVaultBinding();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|CelestialVault")
	ACelestialVaultDaySequenceActor* GetBoundCelestialVaultActor() const;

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
	void BindToCelestialVaultActor(ACelestialVaultDaySequenceActor* Actor);
	void UnbindFromCelestialVaultActor(bool bRestoreLights);
	void HandleDaySequenceActorSet(ADaySequenceActor* NewActor);
	void HandleDaySequenceUpdate();
	void ApplyPostUpdateAttenuation(bool bForceCaptureBaselines);
	void RestoreActorLightDefaults();

	TWeakObjectPtr<ACelestialVaultDaySequenceActor> BoundCelestialVaultActor;
	TWeakObjectPtr<UDaySequenceSubsystem> BoundDaySequenceSubsystem;
	FDelegateHandle DaySequenceActorSetHandle;
	FDelegateHandle DaySequenceUpdateHandle;

	FLinearColor CachedBaseSunColor = FLinearColor::White;
	FLinearColor CachedBaseMoonColor = FLinearColor::White;
	FLinearColor LastWrittenSunColor = FLinearColor::White;
	FLinearColor LastWrittenMoonColor = FLinearColor::White;
	FLinearColor CachedAtmosphereTint = FLinearColor::White;
	float CachedBaseSunIntensity = 10.0f;
	float LastWrittenSunIntensity = -1.0f;
	float CachedBaseMoonIntensity = 0.1f;
	float LastWrittenMoonIntensity = -1.0f;
	float CachedSunIntensityMultiplier = 1.0f;
	float CachedMoonIntensityMultiplier = 1.0f;
	float RetryDiscoveryCooldown = 0.0f;
	bool bHasCapturedBaseColors = false;
	bool bHasLastWrittenSunColor = false;
	bool bHasLastWrittenMoonColor = false;
	bool bHasAppliedAttenuation = false;
};
