// Copyright JWeather. All Rights Reserved.

#include "Spatial/JWeatherVolume.h"
#include "Components/BrushComponent.h"
#include "Data/JWeatherPreset.h"
#include "Engine/World.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

AJWeatherVolume::AJWeatherVolume()
{
}

void AJWeatherVolume::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->RegisterWeatherVolume(this);
			}
		}
	}
}

void AJWeatherVolume::PostUnregisterAllComponents()
{
	UnregisterFromWeatherSubsystem();
	Super::PostUnregisterAllComponents();
}

void AJWeatherVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromWeatherSubsystem();
	Super::EndPlay(EndPlayReason);
}

void AJWeatherVolume::Destroyed()
{
	UnregisterFromWeatherSubsystem();
	Super::Destroyed();
}

void AJWeatherVolume::UnregisterFromWeatherSubsystem()
{
	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->UnregisterWeatherVolume(this);
			}
		}
	}
}

float AJWeatherVolume::ComputeBlendWeightAtLocation(const FVector& WorldLocation) const
{
	if (!bEnabled || BlendWeight <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const float ClampedWeight = FMath::Clamp(BlendWeight, 0.0f, 1.0f);
	if (bUnbound)
	{
		return ClampedWeight;
	}

	float DistanceToPoint = -1.0f;
	bool bInside = false;

	if (GetBrushComponent() != nullptr)
	{
		bInside = EncompassesPoint(WorldLocation, 0.0f, &DistanceToPoint);
	}

	if (!bInside && DistanceToPoint < 0.0f)
	{
		const FBox Bounds = GetComponentsBoundingBox(true);
		if (!Bounds.IsValid)
		{
			return 0.0f;
		}

		const double DistSq = Bounds.ComputeSquaredDistanceToPoint(WorldLocation);
		bInside = (DistSq <= 0.0);
		DistanceToPoint = static_cast<float>(FMath::Sqrt(FMath::Max(0.0, DistSq)));
	}

	if (bInside)
	{
		return ClampedWeight;
	}

	if (BlendRadius > 0.0f && DistanceToPoint >= 0.0f)
	{
		if (DistanceToPoint >= BlendRadius)
		{
			return 0.0f;
		}

		// FMath::SmoothStep requires A < B; invert to fall off smoothly from 1 at distance 0 to 0 at BlendRadius.
		return (1.0f - FMath::SmoothStep(0.0f, BlendRadius, DistanceToPoint)) * ClampedWeight;
	}

	return 0.0f;
}

FJWeatherState AJWeatherVolume::BuildOverrideState() const
{
	FJWeatherState State = WeatherPreset ? WeatherPreset->BuildWeatherState() : FJWeatherState();

	for (const TInstancedStruct<FJWeatherFragment>& Fragment : OverrideFragments)
	{
		if (Fragment.IsValid())
		{
			State.SetFragment(Fragment);
		}
	}

	for (const TPair<FGameplayTag, float>& Pair : OverrideCustomScalars)
	{
		State.CustomScalars.Add(Pair.Key, Pair.Value);
	}

	for (const TPair<FGameplayTag, FLinearColor>& Pair : OverrideCustomColors)
	{
		State.CustomColors.Add(Pair.Key, Pair.Value);
	}

	return State;
}
