// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherWindModule.h"

#include "Components/WindDirectionalSourceComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

UJWeatherWindModule::UJWeatherWindModule()
{
	ExecutionPriority = 30;
}

void UJWeatherWindModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	CurrentWindVelocity = FVector::ZeroVector;
	LastWindDirection = FVector::ForwardVector;
	GustPhase = 0.0;
	CurrentInstantaneousGust = 0.0f;
	LastWindSpeed = 0.0f;
	LastGustStrength = 0.0f;
	LastTurbulence = 0.0f;
	RetryDiscoveryCooldown = 0.0f;

	if (bAutoDiscoverWindSource || bAutoSpawnWindSourceIfMissing)
	{
		RefreshWindSourceBinding();
	}
}

void UJWeatherWindModule::DeinitializeModule_Implementation()
{
	if (AWindDirectionalSource* Spawned = SpawnedWindActor.Get())
	{
		if (IsValid(Spawned))
		{
			Spawned->Destroy();
		}
	}

	SpawnedWindActor.Reset();
	BoundWindComponent.Reset();
	CurrentWindVelocity = FVector::ZeroVector;
	LastWindDirection = FVector::ForwardVector;
	GustPhase = 0.0;
	CurrentInstantaneousGust = 0.0f;
	LastWindSpeed = 0.0f;
	LastGustStrength = 0.0f;
	LastTurbulence = 0.0f;
	RetryDiscoveryCooldown = 0.0f;

	Super::DeinitializeModule_Implementation();
}

void UJWeatherWindModule::RefreshWindSourceBinding()
{
	BoundWindComponent.Reset();

	const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	if (bAutoDiscoverWindSource)
	{
		for (TActorIterator<AWindDirectionalSource> It(World); It; ++It)
		{
			AWindDirectionalSource* SourceActor = *It;
			if (IsValid(SourceActor))
			{
				if (UWindDirectionalSourceComponent* WindComp = SourceActor->GetComponent())
				{
					BoundWindComponent = WindComp;
					return;
				}
			}
		}
	}

	if (bAutoSpawnWindSourceIfMissing && World->IsGameWorld() && World->HasBegunPlay())
	{
		if (AWindDirectionalSource* ExistingSpawned = SpawnedWindActor.Get())
		{
			if (UWindDirectionalSourceComponent* WindComp = ExistingSpawned->GetComponent())
			{
				BoundWindComponent = WindComp;
				return;
			}
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (AWindDirectionalSource* NewWindActor = World->SpawnActor<AWindDirectionalSource>(
			AWindDirectionalSource::StaticClass(),
			FTransform::Identity,
			SpawnParams))
		{
			SpawnedWindActor = NewWindActor;
			BoundWindComponent = NewWindActor->GetComponent();
		}
	}
}

FVector UJWeatherWindModule::GetCurrentWindVelocity() const
{
	return CurrentWindVelocity;
}

FVector UJWeatherWindModule::SampleWindVelocityAtLocation(const FVector& WorldLocation) const
{
	FVector WindDirection = LastWindDirection;
	float WindSpeed = LastWindSpeed;
	float GustStrength = LastGustStrength;
	float Turbulence = LastTurbulence;

	if (const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
	{
		const FJWeatherState LocalState = Subsystem->SampleWeatherAtLocation(WorldLocation);
		if (const FJWeatherWindFragment* LocalWind = LocalState.FindFragment<FJWeatherWindFragment>())
		{
			WindDirection = LocalWind->GetWindDirectionVector();
			WindSpeed = FMath::Max(LocalWind->WindSpeed, 0.0f);
			GustStrength = FMath::Max(LocalWind->GustStrength, 0.0f);
			Turbulence = FMath::Max(LocalWind->Turbulence, 0.0f);
		}
	}

	const float InstantaneousGust = WindSpeed * GustStrength * EvaluateGustWave();
	FVector Velocity = WindDirection * (WindSpeed + InstantaneousGust);

	if (Turbulence > KINDA_SMALL_NUMBER && WindSpeed > KINDA_SMALL_NUMBER)
	{
		constexpr double SpatialScale = 0.001; // ~10m wavelength in cm
		const double TimeOffset = GustPhase * 0.1;
		const FVector SamplePos = WorldLocation * SpatialScale + FVector(TimeOffset, TimeOffset * 0.7, 0.0);
		const float TurbX = FMath::PerlinNoise3D(SamplePos);
		const float TurbY = FMath::PerlinNoise3D(SamplePos + FVector(37.1, 17.3, 11.7));
		const float TurbZ = FMath::PerlinNoise3D(SamplePos + FVector(73.9, 53.1, 29.3));
		Velocity += FVector(TurbX, TurbY, TurbZ) * (WindSpeed * Turbulence);
	}

	return Velocity;
}

void UJWeatherWindModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	Super::ApplyWeatherState_Implementation(ResolvedState, DeltaTime);

	const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);

	FVector WindDirection = FVector::ForwardVector;
	float WindSpeed = 0.0f;
	float GustStrength = 0.0f;
	float GustFrequency = 0.0f;
	float Turbulence = 0.0f;

	if (const FJWeatherWindFragment* Wind = ResolvedState.FindFragment<FJWeatherWindFragment>())
	{
		WindDirection = Wind->GetWindDirectionVector();
		WindSpeed = FMath::Max(Wind->WindSpeed, 0.0f);
		GustStrength = FMath::Max(Wind->GustStrength, 0.0f);
		GustFrequency = FMath::Max(Wind->GustFrequency, 0.0f);
		Turbulence = FMath::Max(Wind->Turbulence, 0.0f);
	}

	GustPhase += static_cast<double>(SafeDeltaTime) * static_cast<double>(GustFrequency) * UE_DOUBLE_TWO_PI;
	CurrentInstantaneousGust = WindSpeed * GustStrength * EvaluateGustWave();

	LastWindDirection = WindDirection;
	LastWindSpeed = WindSpeed;
	LastGustStrength = GustStrength;
	LastTurbulence = Turbulence;
	CurrentWindVelocity = WindDirection * (WindSpeed + CurrentInstantaneousGust);

	if (!BoundWindComponent.IsValid() && (bAutoDiscoverWindSource || bAutoSpawnWindSourceIfMissing))
	{
		RetryDiscoveryCooldown -= SafeDeltaTime;
		if (RetryDiscoveryCooldown <= 0.0f)
		{
			RefreshWindSourceBinding();
			RetryDiscoveryCooldown = BoundWindComponent.IsValid() ? 0.0f : 1.0f;
		}
	}

	if (UWindDirectionalSourceComponent* WindComp = BoundWindComponent.Get())
	{
		WindComp->SetWorldRotation(WindDirection.Rotation());

		const float EffectiveWindSpeed = WindSpeed + CurrentInstantaneousGust;
		const float ScaledSpeed = EffectiveWindSpeed * FMath::Max(SpeedScale, 0.0f);
		const float ScaledStrength = EffectiveWindSpeed * FMath::Max(StrengthScale, 0.0f);

		WindComp->SetSpeed(ScaledSpeed);
		WindComp->SetStrength(ScaledStrength);
		// Gust modulation is driven deterministically via CurrentInstantaneousGust; keep
		// engine random gust bounds fixed at 1.0 to avoid stacking a second gust multiplier.
		WindComp->SetMinimumGustAmount(1.0f);
		WindComp->SetMaximumGustAmount(1.0f);
	}
}

float UJWeatherWindModule::EvaluateGustWave() const
{
	const double Wave = 0.5 + 0.35 * FMath::Sin(GustPhase) + 0.15 * FMath::Sin(GustPhase * 1.73 + 0.8);
	return FMath::Clamp(static_cast<float>(Wave), 0.0f, 1.0f);
}
