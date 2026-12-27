// Copyright JWeather. All Rights Reserved.

#include "JWeatherDynamicWindBridgeModule.h"

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"
#include "DynamicWindParameters.h"
#include "DynamicWindSubsystem.h"
#include "Engine/World.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

UJWeatherDynamicWindBridgeModule::UJWeatherDynamicWindBridgeModule()
{
	ExecutionPriority = 35;
}

bool UJWeatherDynamicWindBridgeModule::IsDynamicWindAvailable() const
{
	const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	const UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	return World != nullptr && World->GetSubsystem<UDynamicWindSubsystem>() != nullptr;
}

void UJWeatherDynamicWindBridgeModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	GustPhase = 0.0;
	bLoggedUnavailable = false;

	const UWorld* World = InSubsystem ? InSubsystem->GetWorld() : nullptr;
	if (World != nullptr && World->GetSubsystem<UDynamicWindSubsystem>() == nullptr)
	{
		bLoggedUnavailable = true;
		UE_LOG(
			LogJWeather,
			Log,
			TEXT("JWeatherDynamicWindBridgeModule: UDynamicWindSubsystem is unavailable in world '%s' (requires SM6 and DynamicWind.Enable=1). Bridge will remain inactive."),
			*World->GetName());
	}
}

void UJWeatherDynamicWindBridgeModule::DeinitializeModule_Implementation()
{
	if (const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
	{
		if (UWorld* World = Subsystem->GetWorld())
		{
			if (UDynamicWindSubsystem* DynamicWind = World->GetSubsystem<UDynamicWindSubsystem>())
			{
				FDynamicWindParameters CalmParams;
				CalmParams.WindDirection = FVector::ForwardVector;
				CalmParams.WindSpeed = 0.0f;
				CalmParams.WindAmplitude = 0.0f;
				DynamicWind->UpdateWindParameters(CalmParams);
			}
		}
	}

	GustPhase = 0.0;
	bLoggedUnavailable = false;

	Super::DeinitializeModule_Implementation();
}

void UJWeatherDynamicWindBridgeModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	Super::ApplyWeatherState_Implementation(ResolvedState, DeltaTime);

	const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	const UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	UDynamicWindSubsystem* DynamicWind = World->GetSubsystem<UDynamicWindSubsystem>();
	if (!DynamicWind)
	{
		if (!bLoggedUnavailable)
		{
			bLoggedUnavailable = true;
			UE_LOG(
				LogJWeather,
				Log,
				TEXT("JWeatherDynamicWindBridgeModule: UDynamicWindSubsystem is unavailable in world '%s' (requires SM6 and DynamicWind.Enable=1). Skipping updates."),
				*World->GetName());
		}
		return;
	}

	bLoggedUnavailable = false;

	FVector WindDirection = FVector::ForwardVector;
	float WindSpeed = 0.0f;
	float GustStrength = 0.0f;
	float GustFrequency = 0.0f;

	if (const FJWeatherWindFragment* Wind = ResolvedState.FindFragment<FJWeatherWindFragment>())
	{
		WindDirection = Wind->GetWindDirectionVector();
		WindSpeed = FMath::Max(Wind->WindSpeed, 0.0f);
		GustStrength = FMath::Max(Wind->GustStrength, 0.0f);
		GustFrequency = FMath::Max(Wind->GustFrequency, 0.0f);
	}

	float EffectiveSpeed = WindSpeed;
	if (bIncludeGustModulation)
	{
		const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);
		GustPhase += static_cast<double>(SafeDeltaTime) * static_cast<double>(GustFrequency) * UE_DOUBLE_TWO_PI;
		EffectiveSpeed += WindSpeed * GustStrength * EvaluateGustWave();
	}

	const float ScaledSpeed = FMath::Max(EffectiveSpeed * FMath::Max(WindSpeedScale, 0.0f), 0.0f);
	const float CalmRamp = (ScaledSpeed <= KINDA_SMALL_NUMBER) ? 0.0f : FMath::Clamp(ScaledSpeed, 0.0f, 1.0f);

	FDynamicWindParameters Params;
	Params.WindDirection = WindDirection;
	Params.WindSpeed = ScaledSpeed;
	Params.WindAmplitude = FMath::Max(WindAmplitudeScale, 0.0f) * CalmRamp;

	DynamicWind->UpdateWindParameters(Params);
}

float UJWeatherDynamicWindBridgeModule::EvaluateGustWave() const
{
	const double Wave = 0.5 + 0.35 * FMath::Sin(GustPhase) + 0.15 * FMath::Sin(GustPhase * 1.73 + 0.8);
	return FMath::Clamp(static_cast<float>(Wave), 0.0f, 1.0f);
}
