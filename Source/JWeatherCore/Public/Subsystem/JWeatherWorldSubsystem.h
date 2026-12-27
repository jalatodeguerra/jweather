// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "Simulation/JWeatherSurfaceSimulator.h"
#include "Spatial/JWeatherStormCell.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "JWeatherWorldSubsystem.generated.h"

class AGameStateBase;
class AJWeatherExclusionVolume;
class AJWeatherReplicationActor;
class AJWeatherVolume;
class UCurveFloat;
class UJWeatherDriver;
class UJWeatherModule;
class UJWeatherOcclusionComponent;
class UJWeatherPreset;
struct FJWeatherReplicatedGlobalState;
struct FJWeatherReplicatedSurfaceState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJWeatherOnPresetChanged, UJWeatherPreset*, NewPreset);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJWeatherOnStateUpdated, const FJWeatherState&, ResolvedState);
DECLARE_MULTICAST_DELEGATE_OneParam(FJWeatherOnStateUpdatedNative, const FJWeatherState&);

/**
 * Per-world orchestrator for weather presets, transitions, drivers, modules, time providers,
 * surface simulation, spatial volumes, storm cells, occlusion, and multiplayer replication.
 */
UCLASS()
class JWEATHERCORE_API UJWeatherWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// USubsystem interface
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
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

	// Independent Sky Style, Render Mode & Per-Layer Cloud Stack controls
	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	void SetSkyStyle(EJWeatherSkyStyle NewSkyStyle);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Stylized")
	EJWeatherSkyStyle GetSkyStyle() const;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	void SetCloudRenderMode(EJWeatherCloudRenderMode NewRenderMode);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Stylized")
	EJWeatherCloudRenderMode GetCloudRenderMode() const;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	void SetCloudLayerShape(int32 LayerIndex, EJWeatherCloudShape NewShape);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	void SetCloudLayerShader(int32 LayerIndex, EJWeatherCloudShader NewShader);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	void SetCloudLayerGenerationMethod(int32 LayerIndex, EJWeatherCloudGenerationMethod NewMethod);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	FJWeatherState SampleWeatherAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Spatial")
	float GetWeatherTimeSeconds() const;

	/** Returns the monotonically integrated cloud wind drift phase shared by sky and surface MPC modules. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Subsystem")
	float GetAccumulatedCloudWindDrift() const { return AccumulatedCloudWindDrift; }

	/** Called by active UJWeatherDriver subclasses when they initiate or reset to a preset transition. */
	void NotifyDriverPresetTransition(
		UJWeatherPreset* FromPreset,
		UJWeatherPreset* TargetPreset,
		float TransitionDuration,
		const FJWeatherState& DriverState,
		bool bUpdateSeed = false,
		int32 NewSeed = 0);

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

	// Spatial volumes
	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	void RegisterWeatherVolume(AJWeatherVolume* Volume);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	void UnregisterWeatherVolume(AJWeatherVolume* Volume);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	void RegisterExclusionVolume(AJWeatherExclusionVolume* Volume);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	void UnregisterExclusionVolume(AJWeatherExclusionVolume* Volume);

	// Moving storm cells
	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	int32 AddStormCell(const FJWeatherStormCell& Cell);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	bool RemoveStormCell(int32 CellId);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Spatial")
	void ClearStormCells();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Spatial")
	const TArray<FJWeatherStormCell>& GetStormCells() const;

	// Surface simulator
	UFUNCTION(BlueprintCallable, Category = "JWeather|Simulation")
	void SetSurfaceSimulationEnabled(bool bEnable);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Simulation")
	bool IsSurfaceSimulationEnabled() const;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Simulation")
	void SetSurfaceSimStateImmediate(const FJWeatherSurfaceSimState& NewState);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Simulation")
	const FJWeatherSurfaceSimState& GetSurfaceSimState() const;

	// Occlusion
	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void RegisterOcclusionComponent(UJWeatherOcclusionComponent* Component);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void UnregisterOcclusionComponent(UJWeatherOcclusionComponent* Component);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	UJWeatherOcclusionComponent* GetOcclusionComponent() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	float GetShelterFactorAtLocation(const FVector& WorldLocation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	float GetShelterFactorForChannel(const FVector& WorldLocation, EJWeatherShelterChannel Channel) const;

	// Multiplayer replication
	UFUNCTION(BlueprintCallable, Category = "JWeather|Replication")
	void RegisterReplicationActor(AJWeatherReplicationActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Replication")
	void UnregisterReplicationActor(AJWeatherReplicationActor* Actor);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Replication")
	AJWeatherReplicationActor* GetReplicationActor() const;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Replication")
	AJWeatherReplicationActor* EnsureReplicationActor();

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

	/** Native C++ mirror of OnWeatherStateUpdated for non-dynamic listeners. */
	FJWeatherOnStateUpdatedNative OnWeatherStateUpdatedNative;

protected:
	// UWorldSubsystem interface
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	void HandleReplicatedGlobalStateChanged(const FJWeatherReplicatedGlobalState& State);
	void HandleReplicatedSurfaceStateChanged(const FJWeatherReplicatedSurfaceState& State);
	void HandleReplicatedStormCellsChanged(const TArray<FJWeatherStormCell>& Cells);
	void HandleGameStateSet(AGameStateBase* InGameState);
	void PruneExpiredStormCells(float CurrentWeatherTime);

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

	UPROPERTY(Transient)
	TArray<FJWeatherStormCell> ActiveStormCells;

	UPROPERTY(Transient)
	FJWeatherSurfaceSimulator SurfaceSimulator;

	TArray<TWeakObjectPtr<AJWeatherVolume>> WeatherVolumes;
	TArray<TWeakObjectPtr<AJWeatherExclusionVolume>> ExclusionVolumes;

	TWeakObjectPtr<UObject> TimeProvider;
	TWeakObjectPtr<UJWeatherOcclusionComponent> OcclusionComponent;
	TWeakObjectPtr<AJWeatherReplicationActor> ReplicationActor;

	FDelegateHandle ReplicatedGlobalStateHandle;
	FDelegateHandle ReplicatedSurfaceStateHandle;
	FDelegateHandle ReplicatedStormCellsHandle;
	FDelegateHandle GameStateSetHandle;

	FSoftObjectPath LastReplicatedFromPresetPath;
	FSoftObjectPath LastReplicatedTargetPresetPath;
	float LastReplicatedTransitionStartTime = -1.0f;
	float LastReplicatedTransitionDuration = -1.0f;
	int32 LastReplicatedRandomSeed = 0;
	bool bHasAppliedReplicatedGlobalState = false;
	bool bPendingGameStateClockResync = false;
	bool bDriverNotifiedTransition = false;

	int32 NextStormCellId = 1;
	int32 CurrentSeed = 1337;
	float WeatherTimeSeconds = 0.0f;
	float AccumulatedCloudWindDrift = 0.0f;
	float TransitionElapsed = 0.0f;
	float ActiveTransitionDuration = 0.0f;
	float SurfaceSyncAccumulator = 0.0f;
	float SurfaceSyncIntervalSeconds = 2.0f;
	bool bIsTransitioning = false;
	bool bEditorPreviewEnabled = true;
	bool bSimulateSurfaceAccumulation = true;
	bool bAutoSpawnReplicationActor = true;
};
