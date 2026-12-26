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

	void PreReplicatedRemove(const FJWeatherStormCellArray& InArraySerializer);
	void PostReplicatedAdd(const FJWeatherStormCellArray& InArraySerializer);
	void PostReplicatedChange(const FJWeatherStormCellArray& InArraySerializer);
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
