// Copyright JWeather. All Rights Reserved.

#include "Drivers/JWeatherManualDriver.h"

#include "Curves/CurveFloat.h"
#include "Data/JWeatherPreset.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

void UJWeatherManualDriver::InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeDriver_Implementation(InSubsystem);

	if (!bHasExplicitState && IsValid(InSubsystem))
	{
		TargetPreset = InSubsystem->GetCurrentPreset();
		CurrentState = InSubsystem->GetCurrentGlobalWeather();
		TransitionFromState = CurrentState;
		TransitionTargetState = CurrentState;
	}
}

void UJWeatherManualDriver::TickDriver_Implementation(float DeltaTime)
{
	if (!bIsTransitioning || bManualBlendActive)
	{
		return;
	}

	TransitionElapsed += FMath::Max(DeltaTime, 0.0f);
	const float NormalizedAlpha = (ActiveTransitionDuration > KINDA_SMALL_NUMBER)
		? FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f)
		: 1.0f;
	const float BlendAlpha = IsValid(ActiveTransitionCurve)
		? FMath::Clamp(ActiveTransitionCurve->GetFloatValue(NormalizedAlpha), 0.0f, 1.0f)
		: NormalizedAlpha;

	TransitionAlpha = NormalizedAlpha;
	CurrentState = FJWeatherState::Blend(TransitionFromState, TransitionTargetState, BlendAlpha);

	if (NormalizedAlpha >= 1.0f)
	{
		bIsTransitioning = false;
		CurrentState = TransitionTargetState;
		ActiveTransitionCurve = nullptr;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		TransitionAlpha = 1.0f;
	}
}

void UJWeatherManualDriver::EvaluateGlobalWeather_Implementation(FJWeatherState& OutState)
{
	OutState = CurrentState;
}

bool UJWeatherManualDriver::HandleSetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration)
{
	SetTargetPreset(Preset, TransitionDuration);
	return true;
}

bool UJWeatherManualDriver::HandleSetWeatherStateImmediate(const FJWeatherState& NewState)
{
	SetWeatherStateImmediate(NewState);
	return true;
}

void UJWeatherManualDriver::SetTargetPreset(UJWeatherPreset* Preset, float TransitionDuration)
{
	if (!IsValid(Preset))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherManualDriver::SetTargetPreset called with null or invalid preset."));
		return;
	}

	const float EffectiveDuration = (TransitionDuration < 0.0f) ? Preset->DefaultTransitionDuration : TransitionDuration;
	const FJWeatherState TargetState = Preset->BuildWeatherState();
	UJWeatherPreset* PreviousPreset = TargetPreset;

	TargetPreset = Preset;
	bManualBlendActive = false;
	bHasExplicitState = true;

	if (EffectiveDuration <= 0.0f)
	{
		bIsTransitioning = false;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		ActiveTransitionCurve = nullptr;
		TransitionAlpha = 1.0f;
		CurrentState = TargetState;
		TransitionFromState = TargetState;
		TransitionTargetState = TargetState;
	}
	else
	{
		TransitionFromState = CurrentState;
		TransitionTargetState = TargetState;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = EffectiveDuration;
		ActiveTransitionCurve = Preset->TransitionCurve;
		TransitionAlpha = 0.0f;
		bIsTransitioning = true;
	}

	if (UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
	{
		Subsystem->NotifyDriverPresetTransition(PreviousPreset, Preset, FMath::Max(0.0f, EffectiveDuration), CurrentState, false);
	}
}

void UJWeatherManualDriver::SetWeatherStateImmediate(const FJWeatherState& NewState)
{
	bIsTransitioning = false;
	bManualBlendActive = false;
	bHasExplicitState = true;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	ActiveTransitionCurve = nullptr;
	TransitionAlpha = 1.0f;
	CurrentState = NewState;
	TransitionFromState = NewState;
	TransitionTargetState = NewState;
}

void UJWeatherManualDriver::SetManualBlend(UJWeatherPreset* PresetA, UJWeatherPreset* PresetB, float Alpha)
{
	const bool bValidA = IsValid(PresetA);
	const bool bValidB = IsValid(PresetB);

	if (!bValidA && !bValidB)
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherManualDriver::SetManualBlend called with no valid presets."));
		return;
	}

	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);

	if (bValidA && bValidB)
	{
		CurrentState = FJWeatherState::Blend(PresetA->BuildWeatherState(), PresetB->BuildWeatherState(), ClampedAlpha);
		TargetPreset = (ClampedAlpha >= 0.5f) ? PresetB : PresetA;
	}
	else if (bValidA)
	{
		CurrentState = PresetA->BuildWeatherState();
		TargetPreset = PresetA;
	}
	else
	{
		CurrentState = PresetB->BuildWeatherState();
		TargetPreset = PresetB;
	}

	bIsTransitioning = false;
	bManualBlendActive = true;
	bHasExplicitState = true;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	ActiveTransitionCurve = nullptr;
	TransitionAlpha = ClampedAlpha;
	TransitionFromState = CurrentState;
	TransitionTargetState = CurrentState;
}

UJWeatherPreset* UJWeatherManualDriver::GetTargetPreset() const
{
	return TargetPreset;
}

bool UJWeatherManualDriver::IsTransitioning() const
{
	return bIsTransitioning;
}

float UJWeatherManualDriver::GetTransitionAlpha() const
{
	return TransitionAlpha;
}
