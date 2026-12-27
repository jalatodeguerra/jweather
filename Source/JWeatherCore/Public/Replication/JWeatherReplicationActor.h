// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherTypes.h"
#include "GameFramework/Info.h"
#include "Replication/JWeatherReplicatedTypes.h"
#include "Spatial/JWeatherStormCell.h"
#include "JWeatherReplicationActor.generated.h"

class UJWeatherPreset;

DECLARE_MULTICAST_DELEGATE_OneParam(FJWeatherOnReplicatedGlobalStateChanged, const FJWeatherReplicatedGlobalState&);
DECLARE_MULTICAST_DELEGATE_OneParam(FJWeatherOnReplicatedSurfaceStateChanged, const FJWeatherReplicatedSurfaceState&);
DECLARE_MULTICAST_DELEGATE_OneParam(FJWeatherOnReplicatedStormCellsChanged, const TArray<FJWeatherStormCell>&);

/**
 * Always-relevant transient actor replicating global weather transitions, surface state, and storm cells.
 */
UCLASS(NotPlaceable, Transient)
class JWEATHERCORE_API AJWeatherReplicationActor : public AInfo
{
	GENERATED_BODY()

public:
	AJWeatherReplicationActor(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void ServerSetWeatherTransition(
		UJWeatherPreset* FromPreset,
		UJWeatherPreset* TargetPreset,
		float TransitionDuration,
		int32 RandomSeed);

	void ServerSyncSurfaceState(const FJWeatherSurfaceSimState& SurfaceState);
	void ServerAddOrUpdateStormCell(const FJWeatherStormCell& Cell);
	void ServerRemoveStormCell(int32 CellId);
	void ServerClearStormCells();

	const FJWeatherReplicatedGlobalState& GetReplicatedGlobalState() const { return ReplicatedGlobalState; }
	const FJWeatherReplicatedSurfaceState& GetReplicatedSurfaceState() const { return ReplicatedSurfaceState; }
	TArray<FJWeatherStormCell> BuildStormCellsSnapshot() const;
	float GetServerTimeSeconds() const;
	bool HasReplicatedGameStateClock() const;
	void HandleStormCellsReplicated();

	FJWeatherOnReplicatedGlobalStateChanged OnReplicatedGlobalStateChanged;
	FJWeatherOnReplicatedSurfaceStateChanged OnReplicatedSurfaceStateChanged;
	FJWeatherOnReplicatedStormCellsChanged OnReplicatedStormCellsChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnRep_GlobalState();

	UFUNCTION()
	void OnRep_SurfaceState();

	UPROPERTY(ReplicatedUsing = OnRep_GlobalState)
	FJWeatherReplicatedGlobalState ReplicatedGlobalState;

	UPROPERTY(ReplicatedUsing = OnRep_SurfaceState)
	FJWeatherReplicatedSurfaceState ReplicatedSurfaceState;

	UPROPERTY(Replicated)
	FJWeatherStormCellArray ReplicatedStormCells;
};
