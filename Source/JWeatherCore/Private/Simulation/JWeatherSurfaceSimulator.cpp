// Copyright JWeather. All Rights Reserved.

#include "Simulation/JWeatherSurfaceSimulator.h"

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"

void FJWeatherSurfaceSimulator::Reset()
{
	CurrentState = FJWeatherSurfaceSimState();
}

void FJWeatherSurfaceSimulator::SetStateImmediate(const FJWeatherSurfaceSimState& InState)
{
	CurrentState.Wetness = FMath::Clamp(InState.Wetness, 0.0f, 1.0f);
	CurrentState.PuddleLevel = FMath::Clamp(InState.PuddleLevel, 0.0f, 1.0f);
	CurrentState.SnowAccumulation = FMath::Clamp(InState.SnowAccumulation, 0.0f, 1.0f);
	CurrentState.FrostLevel = FMath::Clamp(InState.FrostLevel, 0.0f, 1.0f);
}

void FJWeatherSurfaceSimulator::TickSimulation(
	const FJWeatherState& WeatherState,
	float DeltaTime,
	float SunElevationDegrees,
	bool bSimulateAccumulation,
	float ShelterFactor)
{
	const FJWeatherPrecipitationFragment DefaultPrecip;
	const FJWeatherWindFragment DefaultWind;
	const FJWeatherSurfaceFragment DefaultSurface;

	const FJWeatherPrecipitationFragment* PrecipFrag = WeatherState.FindFragment<FJWeatherPrecipitationFragment>();
	const FJWeatherWindFragment* WindFrag = WeatherState.FindFragment<FJWeatherWindFragment>();
	const FJWeatherSurfaceFragment* SurfaceFrag = WeatherState.FindFragment<FJWeatherSurfaceFragment>();

	const FJWeatherPrecipitationFragment& Precip = PrecipFrag ? *PrecipFrag : DefaultPrecip;
	const FJWeatherWindFragment& Wind = WindFrag ? *WindFrag : DefaultWind;
	const FJWeatherSurfaceFragment& Surface = SurfaceFrag ? *SurfaceFrag : DefaultSurface;

	if (!bSimulateAccumulation)
	{
		CurrentState.Wetness = FMath::Clamp(SurfaceFrag ? SurfaceFrag->TargetWetness : Precip.RainIntensity, 0.0f, 1.0f);
		CurrentState.SnowAccumulation = FMath::Clamp(SurfaceFrag ? SurfaceFrag->TargetSnowAccumulation : Precip.SnowIntensity, 0.0f, 1.0f);
		CurrentState.PuddleLevel = FMath::GetMappedRangeValueClamped(
			FVector2D(PuddleWetnessThreshold, 1.0f),
			FVector2D(0.0f, 1.0f),
			CurrentState.Wetness);
		CurrentState.FrostLevel = (Surface.TemperatureCelsius <= 0.0f && (Surface.Humidity >= 0.45f || CurrentState.Wetness >= 0.1f))
			? FMath::GetMappedRangeValueClamped(FVector2D(0.0f, -10.0f), FVector2D(0.25f, 1.0f), Surface.TemperatureCelsius)
			: 0.0f;

		CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness, 0.0f, 1.0f);
		CurrentState.PuddleLevel = FMath::Clamp(CurrentState.PuddleLevel, 0.0f, 1.0f);
		CurrentState.SnowAccumulation = FMath::Clamp(CurrentState.SnowAccumulation, 0.0f, 1.0f);
		CurrentState.FrostLevel = FMath::Clamp(CurrentState.FrostLevel, 0.0f, 1.0f);
		return;
	}

	if (DeltaTime <= 0.0f)
	{
		return;
	}

	const float Exposure = 1.0f - FMath::Clamp(ShelterFactor, 0.0f, 1.0f);
	const float SunFactor = 1.0f + FMath::Clamp(SunElevationDegrees / 90.0f, 0.0f, 1.0f) * 0.75f;
	const float WindFactor = 1.0f + FMath::Clamp(Wind.WindSpeed / 20.0f, 0.0f, 1.5f);
	const float HumidityDryingFactor = FMath::Clamp(1.0f - Surface.Humidity * 0.5f, 0.25f, 1.0f);

	// Snow accumulation and melting.
	float MeltedSnowAmount = 0.0f;
	if (Precip.SnowIntensity > KINDA_SMALL_NUMBER && Surface.TemperatureCelsius <= 2.0f)
	{
		const float TargetSnow = FMath::Clamp(FMath::Max(Surface.TargetSnowAccumulation, Precip.SnowIntensity), 0.0f, 1.0f);
		if (CurrentState.SnowAccumulation < TargetSnow)
		{
			const float AccumStep = Surface.SnowAccumulationRate * Exposure * Precip.SnowIntensity * DeltaTime;
			CurrentState.SnowAccumulation = FMath::Min(TargetSnow, CurrentState.SnowAccumulation + AccumStep);
		}
	}

	if (Surface.TemperatureCelsius > 0.0f && CurrentState.SnowAccumulation > 0.0f)
	{
		const float MeltTempFactor = FMath::Clamp(Surface.TemperatureCelsius / 10.0f, 0.1f, 3.0f);
		const float MeltStep = Surface.SnowMeltRate * MeltTempFactor * SunFactor * DeltaTime;
		const float PreviousSnow = CurrentState.SnowAccumulation;
		CurrentState.SnowAccumulation = FMath::Max(0.0f, CurrentState.SnowAccumulation - MeltStep);
		MeltedSnowAmount = PreviousSnow - CurrentState.SnowAccumulation;
	}

	// Wetness accumulation, snowmelt contribution, and drying.
	if (MeltedSnowAmount > 0.0f)
	{
		CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness + MeltedSnowAmount * 0.5f, 0.0f, 1.0f);
	}

	const float DryStep = Surface.WetnessDryingRate * WindFactor * SunFactor * HumidityDryingFactor * DeltaTime;
	if (Precip.RainIntensity > KINDA_SMALL_NUMBER)
	{
		const float TargetWet = FMath::Clamp(FMath::Max(Surface.TargetWetness, Precip.RainIntensity), 0.0f, 1.0f);
		if (Exposure <= KINDA_SMALL_NUMBER)
		{
			CurrentState.Wetness = FMath::Max(0.0f, CurrentState.Wetness - DryStep);
		}
		else if (CurrentState.Wetness < TargetWet)
		{
			const float WetStep = Surface.WetnessAccumulationRate * Exposure * Precip.RainIntensity * DeltaTime;
			CurrentState.Wetness = FMath::Min(TargetWet, CurrentState.Wetness + WetStep);
		}
		else if (CurrentState.Wetness > TargetWet)
		{
			CurrentState.Wetness = FMath::Max(TargetWet, CurrentState.Wetness - DryStep);
		}
	}
	else
	{
		CurrentState.Wetness = FMath::Max(0.0f, CurrentState.Wetness - DryStep);
	}

	// Puddle filling and draining.
	const float DrainStep = PuddleDrainRate * WindFactor * SunFactor * DeltaTime;
	if (CurrentState.Wetness > PuddleWetnessThreshold)
	{
		const float PuddleDenom = FMath::Max(1.0f - PuddleWetnessThreshold, KINDA_SMALL_NUMBER);
		const float TargetPuddle = FMath::Clamp((CurrentState.Wetness - PuddleWetnessThreshold) / PuddleDenom, 0.0f, 1.0f);
		if (CurrentState.PuddleLevel < TargetPuddle)
		{
			const float FillStep = PuddleFillRate * TargetPuddle * DeltaTime;
			CurrentState.PuddleLevel = FMath::Min(TargetPuddle, CurrentState.PuddleLevel + FillStep);
		}
		else if (CurrentState.PuddleLevel > TargetPuddle)
		{
			CurrentState.PuddleLevel = FMath::Max(TargetPuddle, CurrentState.PuddleLevel - DrainStep);
		}
	}
	else
	{
		CurrentState.PuddleLevel = FMath::Max(0.0f, CurrentState.PuddleLevel - DrainStep);
	}

	// Frost buildup and thawing.
	if (Surface.TemperatureCelsius <= 0.0f && (Surface.Humidity >= 0.45f || CurrentState.Wetness >= 0.1f))
	{
		const float FreezeIntensity = FMath::Clamp((-Surface.TemperatureCelsius) / 10.0f + 0.25f, 0.25f, 1.0f);
		CurrentState.FrostLevel = FMath::Min(1.0f, CurrentState.FrostLevel + FrostBuildRate * FreezeIntensity * DeltaTime);
	}
	else if (Surface.TemperatureCelsius > 0.5f)
	{
		CurrentState.FrostLevel = FMath::Max(0.0f, CurrentState.FrostLevel - FrostThawRate * SunFactor * DeltaTime);
	}

	CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness, 0.0f, 1.0f);
	CurrentState.PuddleLevel = FMath::Clamp(CurrentState.PuddleLevel, 0.0f, 1.0f);
	CurrentState.SnowAccumulation = FMath::Clamp(CurrentState.SnowAccumulation, 0.0f, 1.0f);
	CurrentState.FrostLevel = FMath::Clamp(CurrentState.FrostLevel, 0.0f, 1.0f);
}
