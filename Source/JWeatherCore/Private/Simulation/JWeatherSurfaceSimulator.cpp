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

	const float SafeShelter = FMath::IsFinite(ShelterFactor) ? FMath::Clamp(ShelterFactor, 0.0f, 1.0f) : 0.0f;
	const float Exposure = 1.0f - SafeShelter;
	const float SafeSunElevation = FMath::IsFinite(SunElevationDegrees) ? SunElevationDegrees : 0.0f;
	const float ClampedThreshold = FMath::Clamp(PuddleWetnessThreshold, 0.0f, 1.0f);

	if (!bSimulateAccumulation)
	{
		const float RawWetness = FMath::Clamp(SurfaceFrag ? SurfaceFrag->TargetWetness : Precip.RainIntensity, 0.0f, 1.0f);
		const float RawSnow = FMath::Clamp(SurfaceFrag ? SurfaceFrag->TargetSnowAccumulation : Precip.SnowIntensity, 0.0f, 1.0f);

		CurrentState.Wetness = FMath::Clamp(RawWetness * Exposure, 0.0f, 1.0f);
		CurrentState.SnowAccumulation = FMath::Clamp(RawSnow * Exposure, 0.0f, 1.0f);
		if (ClampedThreshold >= 1.0f - KINDA_SMALL_NUMBER || CurrentState.Wetness <= ClampedThreshold)
		{
			CurrentState.PuddleLevel = 0.0f;
		}
		else
		{
			CurrentState.PuddleLevel = FMath::Clamp(
				(CurrentState.Wetness - ClampedThreshold) / (1.0f - ClampedThreshold),
				0.0f,
				1.0f);
		}
		CurrentState.FrostLevel = (Surface.TemperatureCelsius <= 0.0f && (Surface.Humidity >= 0.45f || CurrentState.Wetness >= 0.1f))
			? FMath::GetMappedRangeValueClamped(FVector2D(0.0f, -10.0f), FVector2D(0.25f, 1.0f), Surface.TemperatureCelsius)
			: 0.0f;

		CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness, 0.0f, 1.0f);
		CurrentState.PuddleLevel = FMath::Clamp(CurrentState.PuddleLevel, 0.0f, 1.0f);
		CurrentState.SnowAccumulation = FMath::Clamp(CurrentState.SnowAccumulation, 0.0f, 1.0f);
		CurrentState.FrostLevel = FMath::Clamp(CurrentState.FrostLevel, 0.0f, 1.0f);
		return;
	}

	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}

	constexpr float MaxSubstepSeconds = 0.25f;
	constexpr int32 MaxSubsteps = 256;

	const float SunFactor = 1.0f + FMath::Clamp(SafeSunElevation / 90.0f, 0.0f, 1.0f) * 0.75f;
	const float WindFactor = 1.0f + FMath::Clamp(FMath::Max(0.0f, Wind.WindSpeed) / 20.0f, 0.0f, 1.5f);
	const float HumidityDryingFactor = FMath::Clamp(1.0f - FMath::Clamp(Surface.Humidity, 0.0f, 1.0f) * 0.5f, 0.25f, 1.0f);

	const float SafeSnowAccumRate = FMath::Max(0.0f, Surface.SnowAccumulationRate);
	const float SafeSnowMeltRate = FMath::Max(0.0f, Surface.SnowMeltRate);
	const float SafeWetAccumRate = FMath::Max(0.0f, Surface.WetnessAccumulationRate);
	const float SafeWetDryRate = FMath::Max(0.0f, Surface.WetnessDryingRate);
	const float SafePuddleFillRate = FMath::Max(0.0f, PuddleFillRate);
	const float SafePuddleDrainRate = FMath::Max(0.0f, PuddleDrainRate);
	const float SafeFrostBuildRate = FMath::Max(0.0f, FrostBuildRate);
	const float SafeFrostThawRate = FMath::Max(0.0f, FrostThawRate);
	const float SafeRainIntensity = FMath::Clamp(Precip.RainIntensity, 0.0f, 1.0f);
	const float SafeSnowIntensity = FMath::Clamp(Precip.SnowIntensity, 0.0f, 1.0f);

	float RemainingTime = FMath::Min(DeltaTime, MaxSubstepSeconds * static_cast<float>(MaxSubsteps));
	int32 StepCount = 0;

	while (RemainingTime > KINDA_SMALL_NUMBER && StepCount < MaxSubsteps)
	{
		const float StepDt = FMath::Min(RemainingTime, MaxSubstepSeconds);
		RemainingTime -= StepDt;
		++StepCount;

		// Snow accumulation and melting.
		float MeltedSnowAmount = 0.0f;
		if (SafeSnowIntensity > KINDA_SMALL_NUMBER && Surface.TemperatureCelsius <= 2.0f)
		{
			const float TargetSnow = FMath::Clamp(FMath::Max(Surface.TargetSnowAccumulation, SafeSnowIntensity), 0.0f, 1.0f);
			if (CurrentState.SnowAccumulation < TargetSnow)
			{
				const float AccumStep = SafeSnowAccumRate * Exposure * SafeSnowIntensity * StepDt;
				CurrentState.SnowAccumulation = FMath::Min(TargetSnow, CurrentState.SnowAccumulation + AccumStep);
			}
		}

		if (Surface.TemperatureCelsius > 0.0f && CurrentState.SnowAccumulation > 0.0f)
		{
			const float MeltTempFactor = FMath::Clamp(Surface.TemperatureCelsius / 10.0f, 0.1f, 3.0f);
			const float MeltStep = SafeSnowMeltRate * MeltTempFactor * SunFactor * StepDt;
			const float PreviousSnow = CurrentState.SnowAccumulation;
			CurrentState.SnowAccumulation = FMath::Max(0.0f, CurrentState.SnowAccumulation - MeltStep);
			MeltedSnowAmount = PreviousSnow - CurrentState.SnowAccumulation;
		}

		// Wetness accumulation, snowmelt contribution, and drying.
		if (MeltedSnowAmount > 0.0f)
		{
			CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness + MeltedSnowAmount * 0.5f, 0.0f, 1.0f);
		}

		const float DryStep = SafeWetDryRate * WindFactor * SunFactor * HumidityDryingFactor * StepDt;
		if (SafeRainIntensity > KINDA_SMALL_NUMBER)
		{
			const float TargetWet = FMath::Clamp(FMath::Max(Surface.TargetWetness, SafeRainIntensity), 0.0f, 1.0f);
			if (Exposure <= KINDA_SMALL_NUMBER)
			{
				CurrentState.Wetness = FMath::Max(0.0f, CurrentState.Wetness - DryStep);
			}
			else
			{
				const float WetStep = SafeWetAccumRate * Exposure * SafeRainIntensity * StepDt;
				const float NetWetStep = WetStep - DryStep;
				if (NetWetStep >= 0.0f)
				{
					if (CurrentState.Wetness < TargetWet)
					{
						CurrentState.Wetness = FMath::Min(TargetWet, CurrentState.Wetness + NetWetStep);
					}
					else if (CurrentState.Wetness > TargetWet)
					{
						CurrentState.Wetness = FMath::Max(TargetWet, CurrentState.Wetness - DryStep);
					}
				}
				else
				{
					CurrentState.Wetness = FMath::Max(0.0f, CurrentState.Wetness + NetWetStep);
				}
			}
		}
		else
		{
			CurrentState.Wetness = FMath::Max(0.0f, CurrentState.Wetness - DryStep);
		}

		// Puddle filling and draining.
		const float DrainStep = SafePuddleDrainRate * WindFactor * SunFactor * StepDt;
		if (ClampedThreshold < 1.0f - KINDA_SMALL_NUMBER && CurrentState.Wetness > ClampedThreshold)
		{
			const float TargetPuddle = FMath::Clamp((CurrentState.Wetness - ClampedThreshold) / (1.0f - ClampedThreshold), 0.0f, 1.0f);
			if (CurrentState.PuddleLevel < TargetPuddle)
			{
				const float FillStep = SafePuddleFillRate * TargetPuddle * StepDt;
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
			CurrentState.FrostLevel = FMath::Min(1.0f, CurrentState.FrostLevel + SafeFrostBuildRate * FreezeIntensity * StepDt);
		}
		else if (Surface.TemperatureCelsius > 0.5f)
		{
			CurrentState.FrostLevel = FMath::Max(0.0f, CurrentState.FrostLevel - SafeFrostThawRate * SunFactor * StepDt);
		}

		CurrentState.Wetness = FMath::Clamp(CurrentState.Wetness, 0.0f, 1.0f);
		CurrentState.PuddleLevel = FMath::Clamp(CurrentState.PuddleLevel, 0.0f, 1.0f);
		CurrentState.SnowAccumulation = FMath::Clamp(CurrentState.SnowAccumulation, 0.0f, 1.0f);
		CurrentState.FrostLevel = FMath::Clamp(CurrentState.FrostLevel, 0.0f, 1.0f);
	}
}
