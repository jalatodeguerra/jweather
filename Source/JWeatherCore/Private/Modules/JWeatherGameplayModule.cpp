// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherGameplayModule.h"

#include "Data/JWeatherFragment.h"
#include "Modules/JWeatherAudioModule.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

namespace JWeatherConditionNames
{
	static const FName HeavyRain(TEXT("HeavyRain"));
	static const FName HeavySnow(TEXT("HeavySnow"));
	static const FName HighWind(TEXT("HighWind"));
	static const FName Freezing(TEXT("Freezing"));
}

UJWeatherGameplayModule::UJWeatherGameplayModule()
{
	ExecutionPriority = 60;
}

void UJWeatherGameplayModule::NotifyLightningStrike(const FVector& StrikeLocation, float DistanceCm, float FlashIntensity)
{
	OnLightningStrike.Broadcast(StrikeLocation, DistanceCm, FlashIntensity);
	OnLightningStrikeNative.Broadcast(StrikeLocation, DistanceCm, FlashIntensity);

	if (const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		TArray<TObjectPtr<UJWeatherModule>, TInlineAllocator<16>> ModulesSnapshot;
		ModulesSnapshot.Append(Subsystem->GetModules());
		for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
		{
			if (UJWeatherAudioModule* AudioModule = Cast<UJWeatherAudioModule>(Module.Get()))
			{
				if (IsValid(AudioModule) && AudioModule->bEnabled)
				{
					AudioModule->QueueThunderForStrike(StrikeLocation, DistanceCm, FlashIntensity);
				}
			}
		}
	}
}

float UJWeatherGameplayModule::GetTemperatureAtLocation(const FVector& WorldLocation) const
{
	const FJWeatherState State = SampleStateAtLocation(WorldLocation);
	if (const FJWeatherSurfaceFragment* SurfaceFrag = State.FindFragment<FJWeatherSurfaceFragment>())
	{
		return SurfaceFrag->TemperatureCelsius;
	}

	return 20.0f;
}

float UJWeatherGameplayModule::GetWetnessAtLocation(const FVector& WorldLocation) const
{
	const FJWeatherState State = SampleStateAtLocation(WorldLocation);
	float WetnessShelter = State.ShelterFactor;
	if (const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		WetnessShelter = Subsystem->GetShelterFactorForChannel(WorldLocation, EJWeatherShelterChannel::Wetness);
	}
	const float ExposedFactor = 1.0f - FMath::Clamp(WetnessShelter, 0.0f, 1.0f);
	return FMath::Clamp(State.SurfaceSimState.Wetness * ExposedFactor, 0.0f, 1.0f);
}

float UJWeatherGameplayModule::GetVisibilityMetersAtLocation(const FVector& WorldLocation) const
{
	const FJWeatherState State = SampleStateAtLocation(WorldLocation);
	const FJWeatherFogFragment* FogFrag = State.FindFragment<FJWeatherFogFragment>();
	const FJWeatherPrecipitationFragment* PrecipFrag = State.FindFragment<FJWeatherPrecipitationFragment>();

	const float FogDensity = FogFrag ? FMath::Max(0.0f, FogFrag->FogDensity) : 0.0f;
	const float RainIntensity = PrecipFrag ? FMath::Clamp(PrecipFrag->RainIntensity, 0.0f, 1.0f) : 0.0f;
	const float SnowIntensity = PrecipFrag ? FMath::Clamp(PrecipFrag->SnowIntensity, 0.0f, 1.0f) : 0.0f;
	const float DustIntensity = PrecipFrag ? FMath::Clamp(PrecipFrag->DustIntensity, 0.0f, 1.0f) : 0.0f;

	const float MaxVisibility = FMath::Max(5.0f, MaxClearVisibilityMeters);
	const float ExtinctionFactor = 1.0f
		+ FogDensity * 50.0f
		+ RainIntensity * 8.0f
		+ SnowIntensity * 16.0f
		+ DustIntensity * 20.0f;

	const float VisibilityMeters = MaxVisibility / FMath::Max(1.0f, ExtinctionFactor);
	return FMath::Clamp(VisibilityMeters, 5.0f, MaxVisibility);
}

FGameplayTagContainer UJWeatherGameplayModule::GetActiveWeatherTagsAtLocation(const FVector& WorldLocation) const
{
	const FJWeatherState State = SampleStateAtLocation(WorldLocation);
	FGameplayTagContainer ActiveTags;

	if (State.ActivePresetTag.IsValid())
	{
		ActiveTags.AddTag(State.ActivePresetTag);
	}

	if (const FJWeatherPrecipitationFragment* PrecipFrag = State.FindFragment<FJWeatherPrecipitationFragment>())
	{
		const float TotalPrecipitation = FMath::Max(0.0f, PrecipFrag->RainIntensity)
			+ FMath::Max(0.0f, PrecipFrag->SnowIntensity)
			+ FMath::Max(0.0f, PrecipFrag->DustIntensity);

		if (PrecipFrag->PrecipitationTypeTag.IsValid() && TotalPrecipitation > 0.01f)
		{
			ActiveTags.AddTag(PrecipFrag->PrecipitationTypeTag);
		}
	}

	for (const TPair<FGameplayTag, float>& Pair : State.CustomScalars)
	{
		if (Pair.Key.IsValid() && Pair.Value >= CustomTagActiveThreshold)
		{
			ActiveTags.AddTag(Pair.Key);
		}
	}

	return ActiveTags;
}

bool UJWeatherGameplayModule::IsRainingHeavily() const
{
	return bIsRainingHeavily;
}

bool UJWeatherGameplayModule::IsSnowingHeavily() const
{
	return bIsSnowingHeavily;
}

bool UJWeatherGameplayModule::IsHighWind() const
{
	return bIsHighWind;
}

bool UJWeatherGameplayModule::IsFreezing() const
{
	return bIsFreezing;
}

void UJWeatherGameplayModule::DeinitializeModule_Implementation()
{
	LastResolvedState.Reset();
	bIsRainingHeavily = false;
	bIsSnowingHeavily = false;
	bIsHighWind = false;
	bIsFreezing = false;
	OnLightningStrike.Clear();
	OnWeatherThresholdCrossed.Clear();
	OnLightningStrikeNative.Clear();
	OnWeatherThresholdCrossedNative.Clear();

	Super::DeinitializeModule_Implementation();
}

void UJWeatherGameplayModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	(void)DeltaTime;

	LastResolvedState = ResolvedState;

	const FJWeatherPrecipitationFragment* PrecipFrag = ResolvedState.FindFragment<FJWeatherPrecipitationFragment>();
	const FJWeatherWindFragment* WindFrag = ResolvedState.FindFragment<FJWeatherWindFragment>();
	const FJWeatherSurfaceFragment* SurfaceFrag = ResolvedState.FindFragment<FJWeatherSurfaceFragment>();

	const bool bNewHeavyRain = PrecipFrag && PrecipFrag->RainIntensity >= HeavyRainThreshold;
	const bool bNewHeavySnow = PrecipFrag && PrecipFrag->SnowIntensity >= HeavySnowThreshold;
	const bool bNewHighWind = WindFrag && WindFrag->WindSpeed >= HighWindThreshold;
	const bool bNewFreezing = SurfaceFrag && SurfaceFrag->TemperatureCelsius <= FreezingTemperatureCelsius;

	UpdateThresholdState(bIsRainingHeavily, bNewHeavyRain, JWeatherConditionNames::HeavyRain);
	UpdateThresholdState(bIsSnowingHeavily, bNewHeavySnow, JWeatherConditionNames::HeavySnow);
	UpdateThresholdState(bIsHighWind, bNewHighWind, JWeatherConditionNames::HighWind);
	UpdateThresholdState(bIsFreezing, bNewFreezing, JWeatherConditionNames::Freezing);
}

FJWeatherState UJWeatherGameplayModule::SampleStateAtLocation(const FVector& WorldLocation) const
{
	if (const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		return Subsystem->SampleWeatherAtLocation(WorldLocation);
	}

	return LastResolvedState;
}

void UJWeatherGameplayModule::UpdateThresholdState(bool& bCurrentState, bool bNewState, FName ConditionName)
{
	if (bCurrentState == bNewState)
	{
		return;
	}

	bCurrentState = bNewState;
	OnWeatherThresholdCrossed.Broadcast(ConditionName, bNewState);
	OnWeatherThresholdCrossedNative.Broadcast(ConditionName, bNewState);
}
