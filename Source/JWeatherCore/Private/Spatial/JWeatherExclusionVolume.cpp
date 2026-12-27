// Copyright JWeather. All Rights Reserved.

#include "Spatial/JWeatherExclusionVolume.h"
#include "Components/BrushComponent.h"
#include "Engine/World.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

AJWeatherExclusionVolume::AJWeatherExclusionVolume()
{
}

void AJWeatherExclusionVolume::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->RegisterExclusionVolume(this);
			}
		}
	}
}

void AJWeatherExclusionVolume::PostUnregisterAllComponents()
{
	UnregisterFromWeatherSubsystem();
	Super::PostUnregisterAllComponents();
}

void AJWeatherExclusionVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromWeatherSubsystem();
	Super::EndPlay(EndPlayReason);
}

void AJWeatherExclusionVolume::Destroyed()
{
	UnregisterFromWeatherSubsystem();
	Super::Destroyed();
}

void AJWeatherExclusionVolume::UnregisterFromWeatherSubsystem()
{
	if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		if (UWorld* World = GetWorld())
		{
			if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
			{
				Subsystem->UnregisterExclusionVolume(this);
			}
		}
	}
}

bool AJWeatherExclusionVolume::AppliesToShelterChannel(EJWeatherShelterChannel Channel) const
{
	switch (Channel)
	{
	case EJWeatherShelterChannel::Precipitation:
		return bSuppressPrecipitation;
	case EJWeatherShelterChannel::Wetness:
		return bSuppressWetness;
	case EJWeatherShelterChannel::Audio:
		return bMuffleAudio;
	case EJWeatherShelterChannel::Any:
	default:
		return bSuppressPrecipitation || bSuppressWetness || bMuffleAudio;
	}
}

float AJWeatherExclusionVolume::ComputeShelterFactorForChannel(const FVector& WorldLocation, EJWeatherShelterChannel Channel) const
{
	if (!AppliesToShelterChannel(Channel))
	{
		return 0.0f;
	}

	return ComputeShelterFactorAtLocation(WorldLocation);
}

float AJWeatherExclusionVolume::ComputeShelterFactorAtLocation(const FVector& WorldLocation) const
{
	if (!bEnabled || ShelterStrength <= KINDA_SMALL_NUMBER || !AppliesToShelterChannel(EJWeatherShelterChannel::Any))
	{
		return 0.0f;
	}

	const float ClampedStrength = FMath::Clamp(ShelterStrength, 0.0f, 1.0f);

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
		return ClampedStrength;
	}

	if (BlendRadius > 0.0f && DistanceToPoint >= 0.0f)
	{
		if (DistanceToPoint >= BlendRadius)
		{
			return 0.0f;
		}

		// FMath::SmoothStep requires A < B; invert to fall off smoothly from 1 at distance 0 to 0 at BlendRadius.
		return (1.0f - FMath::SmoothStep(0.0f, BlendRadius, DistanceToPoint)) * ClampedStrength;
	}

	return 0.0f;
}
