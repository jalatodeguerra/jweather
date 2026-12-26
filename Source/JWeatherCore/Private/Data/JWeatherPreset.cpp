// Copyright JWeather. All Rights Reserved.

#include "Data/JWeatherPreset.h"

FJWeatherState UJWeatherPreset::BuildWeatherState() const
{
	FJWeatherState State;
	State.ActivePresetTag = PresetTag;
	State.CustomScalars = CustomScalars;
	State.CustomColors = CustomColors;

	for (const TInstancedStruct<FJWeatherFragment>& Fragment : Fragments)
	{
		if (Fragment.IsValid())
		{
			State.SetFragment(Fragment);
		}
	}

	return State;
}

FPrimaryAssetId UJWeatherPreset::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("JWeatherPreset")), GetFName());
}
