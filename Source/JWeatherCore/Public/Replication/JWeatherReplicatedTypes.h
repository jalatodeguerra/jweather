// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherTypes.h"
#include "Engine/NetSerialization.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/WeakObjectPtr.h"
#include "JWeatherReplicatedTypes.generated.h"

class AJWeatherReplicationActor;
struct FJWeatherStormCell;
struct FJWeatherStormCellArray;

/**
 * Replicated global weather transition, seed, and surface simulation snapshot.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherReplicatedGlobalState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	TSoftObjectPtr<UJWeatherPreset> FromPreset;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	TSoftObjectPtr<UJWeatherPreset> TargetPreset;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	float TransitionStartServerTime = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	float TransitionDuration = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	int32 RandomSeed = 1337;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	FJWeatherSurfaceSimState ReplicatedSurfaceState;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	bool bHasValidState = false;
};

/**
 * Replicated surface accumulation snapshot separated from global transitions so periodic surface syncs
 * do not re-trigger preset transition callbacks and zeroed dry states replicate reliably.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherReplicatedSurfaceState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	FJWeatherSurfaceSimState SurfaceState;

	UPROPERTY(BlueprintReadOnly, Category = "JWeather|Replication")
	bool bHasValidState = false;
};

/**
 * Bandwidth-efficient FastArray item representing a single replicated storm cell.
 */
USTRUCT()
struct JWEATHERCORE_API FJWeatherReplicatedStormCellItem : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY()
	int32 CellId = INDEX_NONE;

	UPROPERTY()
	FVector_NetQuantize Origin = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize10 Velocity = FVector::ZeroVector;

	UPROPERTY()
	float SpawnServerTime = 0.0f;

	UPROPERTY()
	float LifetimeSeconds = 0.0f;

	UPROPERTY()
	float Radius = 50000.0f;

	UPROPERTY()
	float InnerRadius = 15000.0f;

	UPROPERTY()
	uint8 QuantizedIntensity = 255;

	UPROPERTY()
	TSoftObjectPtr<UJWeatherPreset> StormPreset;

	static FJWeatherReplicatedStormCellItem FromStormCell(const FJWeatherStormCell& Cell);
	FJWeatherStormCell ToStormCell() const;
};

/**
 * Delta-serialized FastArray container for active storm cells.
 */
USTRUCT()
struct JWEATHERCORE_API FJWeatherStormCellArray : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FJWeatherReplicatedStormCellItem> Items;

	// Plain non-replicated owner pointer used to notify AJWeatherReplicationActor on clients.
	TWeakObjectPtr<AJWeatherReplicationActor> OwnerActor;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FJWeatherReplicatedStormCellItem, FJWeatherStormCellArray>(Items, DeltaParms, *this);
	}

	void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Parameters);

	void AddOrUpdateCell(const FJWeatherStormCell& Cell);
	bool RemoveCellById(int32 CellId);
	void ClearCells();
	void NotifyOwnerChanged() const;
};

template<>
struct TStructOpsTypeTraits<FJWeatherStormCellArray> : public TStructOpsTypeTraitsBase2<FJWeatherStormCellArray>
{
	enum
	{
		WithNetDeltaSerializer = true
	};
};
