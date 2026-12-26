// Copyright JWeather. All Rights Reserved.

#include "Replication/JWeatherReplicatedTypes.h"

#include "Replication/JWeatherReplicationActor.h"
#include "Spatial/JWeatherStormCell.h"

FJWeatherReplicatedStormCellItem FJWeatherReplicatedStormCellItem::FromStormCell(const FJWeatherStormCell& Cell)
{
	FJWeatherReplicatedStormCellItem Item;
	Item.CellId = Cell.CellId;
	Item.Origin = Cell.Origin;
	Item.Velocity = Cell.Velocity;
	Item.SpawnServerTime = Cell.SpawnTimeSeconds;
	Item.LifetimeSeconds = Cell.LifetimeSeconds;
	Item.Radius = Cell.Radius;
	Item.InnerRadius = Cell.InnerRadius;
	Item.QuantizedIntensity = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Cell.Intensity * 255.0f), 0, 255));
	Item.StormPreset = TSoftObjectPtr<UJWeatherPreset>(Cell.StormPreset.Get());
	return Item;
}

FJWeatherStormCell FJWeatherReplicatedStormCellItem::ToStormCell() const
{
	FJWeatherStormCell Cell;
	Cell.CellId = CellId;
	Cell.Origin = Origin;
	Cell.Velocity = Velocity;
	Cell.SpawnTimeSeconds = SpawnServerTime;
	Cell.LifetimeSeconds = LifetimeSeconds;
	Cell.Radius = Radius;
	Cell.InnerRadius = InnerRadius;
	Cell.Intensity = static_cast<float>(QuantizedIntensity) / 255.0f;
	Cell.StormPreset = StormPreset.IsNull() ? nullptr : StormPreset.LoadSynchronous();
	return Cell;
}

void FJWeatherReplicatedStormCellItem::PreReplicatedRemove(const FJWeatherStormCellArray& InArraySerializer)
{
	InArraySerializer.NotifyOwnerChanged();
}

void FJWeatherReplicatedStormCellItem::PostReplicatedAdd(const FJWeatherStormCellArray& InArraySerializer)
{
	InArraySerializer.NotifyOwnerChanged();
}

void FJWeatherReplicatedStormCellItem::PostReplicatedChange(const FJWeatherStormCellArray& InArraySerializer)
{
	InArraySerializer.NotifyOwnerChanged();
}

void FJWeatherStormCellArray::AddOrUpdateCell(const FJWeatherStormCell& Cell)
{
	const FJWeatherReplicatedStormCellItem NewItem = FJWeatherReplicatedStormCellItem::FromStormCell(Cell);

	for (FJWeatherReplicatedStormCellItem& Existing : Items)
	{
		if (Existing.CellId == NewItem.CellId)
		{
			// Update payload fields in place to preserve FFastArraySerializerItem replication IDs/keys.
			Existing.Origin = NewItem.Origin;
			Existing.Velocity = NewItem.Velocity;
			Existing.SpawnServerTime = NewItem.SpawnServerTime;
			Existing.LifetimeSeconds = NewItem.LifetimeSeconds;
			Existing.Radius = NewItem.Radius;
			Existing.InnerRadius = NewItem.InnerRadius;
			Existing.QuantizedIntensity = NewItem.QuantizedIntensity;
			Existing.StormPreset = NewItem.StormPreset;
			MarkItemDirty(Existing);
			return;
		}
	}

	FJWeatherReplicatedStormCellItem& Added = Items.Add_GetRef(NewItem);
	MarkItemDirty(Added);
}

bool FJWeatherStormCellArray::RemoveCellById(int32 CellId)
{
	const int32 RemovedCount = Items.RemoveAll(
		[CellId](const FJWeatherReplicatedStormCellItem& Item)
		{
			return Item.CellId == CellId;
		});

	if (RemovedCount > 0)
	{
		MarkArrayDirty();
		return true;
	}

	return false;
}

void FJWeatherStormCellArray::ClearCells()
{
	if (Items.IsEmpty())
	{
		return;
	}

	Items.Reset();
	MarkArrayDirty();
}

void FJWeatherStormCellArray::NotifyOwnerChanged() const
{
	if (AJWeatherReplicationActor* Owner = OwnerActor.Get())
	{
		Owner->HandleStormCellsReplicated();
	}
}
