// Copyright JWeather. All Rights Reserved.

#include "Replication/JWeatherReplicationActor.h"

#include "Data/JWeatherPreset.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "JWeatherLog.h"
#include "Net/Core/PushModel/PushModel.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

AJWeatherReplicationActor::AJWeatherReplicationActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(2.0f);
	SetMinNetUpdateFrequency(0.5f);

	ReplicatedStormCells.OwnerActor = this;
}

void AJWeatherReplicationActor::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->RegisterReplicationActor(this);
			}
		}
	}
}

void AJWeatherReplicationActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->UnregisterReplicationActor(this);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void AJWeatherReplicationActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	FDoRepLifetimeParams Params;
	Params.bIsPushBased = true;

	DOREPLIFETIME_WITH_PARAMS_FAST(AJWeatherReplicationActor, ReplicatedGlobalState, Params);
	DOREPLIFETIME_WITH_PARAMS_FAST(AJWeatherReplicationActor, ReplicatedSurfaceState, Params);
	DOREPLIFETIME_WITH_PARAMS_FAST(AJWeatherReplicationActor, ReplicatedStormCells, Params);
}

void AJWeatherReplicationActor::ServerSetWeatherTransition(
	UJWeatherPreset* FromPreset,
	UJWeatherPreset* TargetPreset,
	float TransitionDuration,
	int32 RandomSeed)
{
	if (!HasAuthority())
	{
		UE_LOG(LogJWeather, Warning, TEXT("ServerSetWeatherTransition called without authority on %s."), *GetName());
		return;
	}

	ReplicatedGlobalState.FromPreset = FromPreset;
	ReplicatedGlobalState.TargetPreset = TargetPreset;
	ReplicatedGlobalState.TransitionStartServerTime = GetServerTimeSeconds();
	ReplicatedGlobalState.TransitionDuration = FMath::Max(0.0f, TransitionDuration);
	ReplicatedGlobalState.RandomSeed = RandomSeed;
	ReplicatedGlobalState.bHasValidState = true;

	MARK_PROPERTY_DIRTY_FROM_NAME(AJWeatherReplicationActor, ReplicatedGlobalState, this);
}

void AJWeatherReplicationActor::ServerSyncSurfaceState(const FJWeatherSurfaceSimState& SurfaceState)
{
	if (!HasAuthority())
	{
		UE_LOG(LogJWeather, Warning, TEXT("ServerSyncSurfaceState called without authority on %s."), *GetName());
		return;
	}

	ReplicatedSurfaceState.SurfaceState = SurfaceState;
	ReplicatedSurfaceState.bHasValidState = true;
	MARK_PROPERTY_DIRTY_FROM_NAME(AJWeatherReplicationActor, ReplicatedSurfaceState, this);
}

void AJWeatherReplicationActor::ServerAddOrUpdateStormCell(const FJWeatherStormCell& Cell)
{
	if (!HasAuthority())
	{
		UE_LOG(LogJWeather, Warning, TEXT("ServerAddOrUpdateStormCell called without authority on %s."), *GetName());
		return;
	}

	ReplicatedStormCells.AddOrUpdateCell(Cell);
	MARK_PROPERTY_DIRTY_FROM_NAME(AJWeatherReplicationActor, ReplicatedStormCells, this);
}

void AJWeatherReplicationActor::ServerRemoveStormCell(int32 CellId)
{
	if (!HasAuthority())
	{
		UE_LOG(LogJWeather, Warning, TEXT("ServerRemoveStormCell called without authority on %s."), *GetName());
		return;
	}

	if (ReplicatedStormCells.RemoveCellById(CellId))
	{
		MARK_PROPERTY_DIRTY_FROM_NAME(AJWeatherReplicationActor, ReplicatedStormCells, this);
	}
}

void AJWeatherReplicationActor::ServerClearStormCells()
{
	if (!HasAuthority())
	{
		UE_LOG(LogJWeather, Warning, TEXT("ServerClearStormCells called without authority on %s."), *GetName());
		return;
	}

	if (!ReplicatedStormCells.Items.IsEmpty())
	{
		ReplicatedStormCells.ClearCells();
		MARK_PROPERTY_DIRTY_FROM_NAME(AJWeatherReplicationActor, ReplicatedStormCells, this);
	}
}

TArray<FJWeatherStormCell> AJWeatherReplicationActor::BuildStormCellsSnapshot() const
{
	TArray<FJWeatherStormCell> Snapshot;
	Snapshot.Reserve(ReplicatedStormCells.Items.Num());
	for (const FJWeatherReplicatedStormCellItem& Item : ReplicatedStormCells.Items)
	{
		Snapshot.Add(Item.ToStormCell());
	}
	return Snapshot;
}

float AJWeatherReplicationActor::GetServerTimeSeconds() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}

	if (const AGameStateBase* GameState = World->GetGameState())
	{
		return static_cast<float>(GameState->GetServerWorldTimeSeconds());
	}

	return static_cast<float>(World->GetTimeSeconds());
}

bool AJWeatherReplicationActor::HasReplicatedGameStateClock() const
{
	const UWorld* World = GetWorld();
	return World != nullptr && World->GetGameState() != nullptr;
}

void AJWeatherReplicationActor::HandleStormCellsReplicated()
{
	OnReplicatedStormCellsChanged.Broadcast(BuildStormCellsSnapshot());
}

void AJWeatherReplicationActor::OnRep_GlobalState()
{
	OnReplicatedGlobalStateChanged.Broadcast(ReplicatedGlobalState);
}

void AJWeatherReplicationActor::OnRep_SurfaceState()
{
	OnReplicatedSurfaceStateChanged.Broadcast(ReplicatedSurfaceState);
}
