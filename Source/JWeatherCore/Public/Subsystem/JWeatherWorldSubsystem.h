// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Data/JWeatherState.h"
#include "JWeatherWorldSubsystem.generated.h"

class UCurveFloat;
class UJWeatherDriver;
class UJWeatherModule;
class UJWeatherPreset;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJWeatherOnPresetChanged, UJWeatherPreset*, NewPreset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJWeatherOnStateUpdated, const FJWeatherState&, ResolvedState);

/**
 * Per-world orchestrator for weather presets, transitions, drivers, modules, and time providers.
 */
UCLASS()
class JWEATHERCORE_API UJWeatherWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// FTickableGameObject interface
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return true; }
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// Presets & state
	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void SetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration = -1.0f);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void SetWeatherStateImmediate(const FJWeatherState& NewState);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	UJWeatherPreset* GetCurrentPreset() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	const FJWeatherState& GetCurrentGlobalWeather() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	FJWeatherState SampleWeatherAtLocation(const FVector& WorldLocation) const;

	// Driver
	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void SetActiveDriver(UJWeatherDriver* NewDriver);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	UJWeatherDriver* GetActiveDriver() const;

	// Modules
	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void RegisterModule(UJWeatherModule* Module);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void UnregisterModule(UJWeatherModule* Module);

	// C++ accessor (UE 5.9 UHT disallows TObjectPtr inside UFUNCTION return types)
	const TArray<TObjectPtr<UJWeatherModule>>& GetModules() const;

	// Time provider
	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void RegisterTimeProvider(UObject* Provider);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	UObject* GetTimeProvider() const;

	// Editor preview
	UFUNCTION(BlueprintCallable, Category = "JWeather|Subsystem")
	void SetEditorPreviewEnabled(bool bEnable);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	bool IsEditorPreviewEnabled() const;

	// Events
	UPROPERTY(BlueprintAssignable, Category = "JWeather|Events")
	FJWeatherOnPresetChanged OnWeatherPresetChanged;

	UPROPERTY(BlueprintAssignable, Category = "JWeather|Events")
	FJWeatherOnStateUpdated OnWeatherStateUpdated;

protected:
	// UWorldSubsystem interface
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UJWeatherPreset> CurrentPreset;

	UPROPERTY(Transient)
	FJWeatherState CurrentGlobalWeather;

	UPROPERTY(Transient)
	FJWeatherState TransitionFromState;

	UPROPERTY(Transient)
	FJWeatherState TransitionTargetState;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> ActiveTransitionCurve;

	UPROPERTY(Transient)
	TObjectPtr<UJWeatherDriver> ActiveDriver;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UJWeatherModule>> Modules;

	TWeakObjectPtr<UObject> TimeProvider;

	float TransitionElapsed = 0.0f;
	float ActiveTransitionDuration = 0.0f;
	bool bIsTransitioning = false;
	bool bEditorPreviewEnabled = true;
};
