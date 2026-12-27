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

	UJWeatherWorldSubsystem* WeatherSubsystem = CachedWeatherSubsystem.Get();
	if (!WeatherSubsystem)
	{
		if (UWorld* World = GetWorld())
		{
			WeatherSubsystem = World->GetSubsystem<UJWeatherWorldSubsystem>();
		}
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
		WeatherStateUpdatedHandle = WeatherSubsystem->OnWeatherStateUpdatedNative.AddUObject(
			this,
			&UJWeatherDaySequenceConditionTag::HandleWeatherStateUpdated);
		LastEvaluatedResult = Evaluate_Implementation();
	}
}

void UJWeatherDaySequenceConditionTag::BeginDestroy()
{
	CleanupBindings();
	Super::BeginDestroy();
}

void UJWeatherDaySequenceConditionTag::HandleWeatherStateUpdated(const FJWeatherState& ResolvedState) const
{
	(void)ResolvedState;

	const bool bNewResult = Evaluate_Implementation();
	if (!LastEvaluatedResult.IsSet() || LastEvaluatedResult.GetValue() != bNewResult)
	{
		LastEvaluatedResult = bNewResult;
		BroadcastOnConditionValueChanged();
	}
}

void UJWeatherDaySequenceConditionTag::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources) const
{
	(void)bSessionEnded;
	(void)bCleanupResources;

	UWorld* TargetWorld = GetWorld();
	if (!TargetWorld)
	{
		if (const UJWeatherWorldSubsystem* WeatherSubsystem = CachedWeatherSubsystem.Get())
		{
			TargetWorld = WeatherSubsystem->GetWorld();
		}
	}

	if (!World || World == TargetWorld)
	{
		CleanupBindings();
	}
}

void UJWeatherDaySequenceConditionTag::CleanupBindings() const
{
	if (UJWeatherWorldSubsystem* WeatherSubsystem = CachedWeatherSubsystem.Get())
	{
		if (WeatherStateUpdatedHandle.IsValid())
		{
			WeatherSubsystem->OnWeatherStateUpdatedNative.Remove(WeatherStateUpdatedHandle);
		}
	}
	WeatherStateUpdatedHandle.Reset();
	CachedWeatherSubsystem.Reset();
	LastEvaluatedResult.Reset();

	if (WorldCleanupHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		WorldCleanupHandle.Reset();
	}
}
