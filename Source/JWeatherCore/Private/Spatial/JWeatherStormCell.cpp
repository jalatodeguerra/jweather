// Copyright JWeather. All Rights Reserved.

#include "Spatial/JWeatherStormCell.h"

FVector FJWeatherStormCell::GetCurrentLocation(float CurrentTimeSeconds) const
{
	const float ElapsedSeconds = FMath::Max(0.0f, CurrentTimeSeconds - SpawnTimeSeconds);
	return Origin + (Velocity * static_cast<double>(ElapsedSeconds));
}

bool FJWeatherStormCell::IsExpired(float CurrentTimeSeconds) const
{
	return LifetimeSeconds > 0.0f && (CurrentTimeSeconds - SpawnTimeSeconds) >= LifetimeSeconds;
}

float FJWeatherStormCell::ComputeWeightAtLocation(const FVector& WorldLocation, float CurrentTimeSeconds) const
{
	if (IsExpired(CurrentTimeSeconds) || Intensity <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const float ClampedIntensity = FMath::Clamp(Intensity, 0.0f, 1.0f);
	const float EffectiveRadius = FMath::Max(Radius, 1.0f);
	const float EffectiveInnerRadius = FMath::Clamp(InnerRadius, 0.0f, EffectiveRadius);

	const double DistanceXY = FVector::Dist2D(WorldLocation, GetCurrentLocation(CurrentTimeSeconds));
	if (DistanceXY <= static_cast<double>(EffectiveInnerRadius))
	{
		return ClampedIntensity;
	}

	if (DistanceXY >= static_cast<double>(EffectiveRadius))
	{
		return 0.0f;
	}

	// FMath::SmoothStep requires A < B; invert to fall off smoothly from 1 at InnerRadius to 0 at Radius.
	return (1.0f - FMath::SmoothStep(EffectiveInnerRadius, EffectiveRadius, static_cast<float>(DistanceXY))) * ClampedIntensity;
}
