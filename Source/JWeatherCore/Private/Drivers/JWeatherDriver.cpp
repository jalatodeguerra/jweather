// Copyright JWeather. All Rights Reserved.

#include "Drivers/JWeatherDriver.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

void UJWeatherDriver::InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	WeatherSubsystem = InSubsystem;
}

void UJWeatherDriver::DeinitializeDriver_Implementation()
{
	WeatherSubsystem.Reset();
}

void UJWeatherDriver::TickDriver_Implementation(float DeltaTime)
{
	(void)DeltaTime;
}

void UJWeatherDriver::EvaluateGlobalWeather_Implementation(FJWeatherState& OutState)
{
	(void)OutState;
}

UJWeatherWorldSubsystem* UJWeatherDriver::GetWeatherSubsystem() const
{
	return WeatherSubsystem.Get();
}
