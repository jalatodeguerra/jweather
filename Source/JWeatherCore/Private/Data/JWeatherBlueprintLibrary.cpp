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

void UJWeatherBlueprintLibrary::SetSkyStylePreservingClouds(FJWeatherState& State, EJWeatherSkyStyle NewSkyStyle)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.SetSkyStylePreservingClouds(NewSkyStyle);
}

void UJWeatherBlueprintLibrary::SetCloudRenderMode(FJWeatherState& State, EJWeatherCloudRenderMode NewRenderMode)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.CloudRenderMode = NewRenderMode;
	Stylized.bUseProceduralCloudLayers = true;
	Stylized.EnsureDefaultCloudLayers(1);
}

void UJWeatherBlueprintLibrary::SetCloudLayerShape(FJWeatherState& State, int32 LayerIndex, EJWeatherCloudShape NewShape)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 ClampedIndex = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(ClampedIndex + 1);
	Stylized.CloudLayers[ClampedIndex].SetShapePreservingShading(NewShape);
}

void UJWeatherBlueprintLibrary::SetCloudLayerShader(FJWeatherState& State, int32 LayerIndex, EJWeatherCloudShader NewShader)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 ClampedIndex = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(ClampedIndex + 1);
	Stylized.CloudLayers[ClampedIndex].SetShaderPreservingShape(NewShader);
}

void UJWeatherBlueprintLibrary::SetCloudLayerGenerationMethod(FJWeatherState& State, int32 LayerIndex, EJWeatherCloudGenerationMethod NewMethod)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 ClampedIndex = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(ClampedIndex + 1);
	Stylized.CloudLayers[ClampedIndex].SetGenerationMethodPreservingAll(NewMethod);
}

int32 UJWeatherBlueprintLibrary::AddOrUpdateCloudLayer(FJWeatherState& State, int32 LayerIndex, const FJWeatherCloudLayerConfig& LayerConfig)
{
	FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	if (LayerIndex >= 0 && Stylized.CloudLayers.IsValidIndex(LayerIndex))
	{
		Stylized.CloudLayers[LayerIndex] = LayerConfig;
		return LayerIndex;
	}
	return Stylized.CloudLayers.Add(LayerConfig);
}

EJWeatherSkyStyle UJWeatherBlueprintLibrary::GetEffectiveSkyStyle(const FJWeatherState& State)
{
	if (const FJWeatherStylizedFragment* Stylized = State.FindFragment<FJWeatherStylizedFragment>())
	{
		return Stylized->ResolveEffectiveSkyStyle();
	}
	return EJWeatherSkyStyle::Physical;
}
