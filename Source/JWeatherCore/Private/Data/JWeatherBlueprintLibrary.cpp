// Copyright JWeather. All Rights Reserved.

#include "Data/JWeatherBlueprintLibrary.h"

namespace
{
	template <typename TFragment>
	bool TryGetFragment(const FJWeatherState& State, TFragment& OutFragment)
	{
		if (const TFragment* Found = State.FindFragment<TFragment>())
		{
			OutFragment = *Found;
			return true;
		}
		OutFragment = TFragment();
		return false;
	}
}

FJWeatherState UJWeatherBlueprintLibrary::BlendWeatherStates(const FJWeatherState& From, const FJWeatherState& To, float Alpha)
{
	return FJWeatherState::Blend(From, To, Alpha);
}

void UJWeatherBlueprintLibrary::ApplyWeatherOverlay(FJWeatherState& Target, const FJWeatherState& Overlay, float Weight)
{
	Target.ApplyOverlay(Overlay, Weight);
}

float UJWeatherBlueprintLibrary::GetWeatherCustomScalar(const FJWeatherState& State, FGameplayTag Tag, float DefaultValue)
{
	return State.GetCustomScalar(Tag, DefaultValue);
}

FLinearColor UJWeatherBlueprintLibrary::GetWeatherCustomColor(const FJWeatherState& State, FGameplayTag Tag, FLinearColor DefaultValue)
{
	return State.GetCustomColor(Tag, DefaultValue);
}

bool UJWeatherBlueprintLibrary::GetAtmosphereFragment(const FJWeatherState& State, FJWeatherAtmosphereFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetCloudFragment(const FJWeatherState& State, FJWeatherCloudFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetFogFragment(const FJWeatherState& State, FJWeatherFogFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetPrecipitationFragment(const FJWeatherState& State, FJWeatherPrecipitationFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetWindFragment(const FJWeatherState& State, FJWeatherWindFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetSurfaceFragment(const FJWeatherState& State, FJWeatherSurfaceFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetAudioFragment(const FJWeatherState& State, FJWeatherAudioFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetLightningFragment(const FJWeatherState& State, FJWeatherLightningFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}

bool UJWeatherBlueprintLibrary::GetStylizedFragment(const FJWeatherState& State, FJWeatherStylizedFragment& OutFragment)
{
	return TryGetFragment(State, OutFragment);
}
