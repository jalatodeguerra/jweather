// Copyright JWeather. All Rights Reserved.

#include "JWeatherDaySequenceConditionTag.h"

#include "Data/JWeatherPreset.h"
#include "Engine/World.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

UJWeatherDaySequenceConditionTag::UJWeatherDaySequenceConditionTag()
{
	ConditionName = TEXT("JWeather Preset Condition");
}

bool UJWeatherDaySequenceConditionTag::Evaluate_Implementation() const
{
	if (!RequiredWeatherTag.IsValid())
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	UJWeatherWorldSubsystem* WeatherSubsystem = CachedWeatherSubsystem.Get();
	if (!WeatherSubsystem)
	{
		WeatherSubsystem = World->GetSubsystem<UJWeatherWorldSubsystem>();
	}

	if (!WeatherSubsystem)
	{
		return false;
	}

	FGameplayTag ActivePresetTag = WeatherSubsystem->GetCurrentGlobalWeather().ActivePresetTag;
	if (!ActivePresetTag.IsValid())
	{
		if (const UJWeatherPreset* CurrentPreset = WeatherSubsystem->GetCurrentPreset())
		{
			ActivePresetTag = CurrentPreset->PresetTag;
		}
	}

	if (!ActivePresetTag.IsValid())
	{
		return false;
	}

	return bRequireExactMatch
		? ActivePresetTag.MatchesTagExact(RequiredWeatherTag)
		: ActivePresetTag.MatchesTag(RequiredWeatherTag);
}

void UJWeatherDaySequenceConditionTag::SetupOnConditionValueChanged_Implementation() const
{
	CleanupBindings();

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this,
		&UJWeatherDaySequenceConditionTag::HandleWorldCleanup);

	if (UJWeatherWorldSubsystem* WeatherSubsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
	{
		CachedWeatherSubsystem = WeatherSubsystem;
		WeatherSubsystem->OnWeatherPresetChanged.AddUniqueDynamic(
			this,
			&UJWeatherDaySequenceConditionTag::HandleWeatherPresetChanged);
	}
}

void UJWeatherDaySequenceConditionTag::BeginDestroy()
{
	CleanupBindings();
	Super::BeginDestroy();
}

void UJWeatherDaySequenceConditionTag::HandleWeatherPresetChanged(UJWeatherPreset* NewPreset) const
{
	(void)NewPreset;
	BroadcastOnConditionValueChanged();
}

void UJWeatherDaySequenceConditionTag::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources) const
{
	(void)bSessionEnded;
	(void)bCleanupResources;

	if (!World || World == GetWorld())
	{
		CleanupBindings();
	}
}

void UJWeatherDaySequenceConditionTag::CleanupBindings() const
{
	if (UJWeatherWorldSubsystem* WeatherSubsystem = CachedWeatherSubsystem.Get())
	{
		WeatherSubsystem->OnWeatherPresetChanged.RemoveDynamic(
			this,
			&UJWeatherDaySequenceConditionTag::HandleWeatherPresetChanged);
	}
	CachedWeatherSubsystem.Reset();

	if (WorldCleanupHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		WorldCleanupHandle.Reset();
	}
}
