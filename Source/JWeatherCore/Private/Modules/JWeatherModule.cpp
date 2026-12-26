// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherModule.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

void UJWeatherModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	WeatherSubsystem = InSubsystem;
}

void UJWeatherModule::DeinitializeModule_Implementation()
{
	WeatherSubsystem.Reset();
}

void UJWeatherModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	(void)ResolvedState;
	(void)DeltaTime;
}

UJWeatherWorldSubsystem* UJWeatherModule::GetWeatherSubsystem() const
{
	return WeatherSubsystem.Get();
}
