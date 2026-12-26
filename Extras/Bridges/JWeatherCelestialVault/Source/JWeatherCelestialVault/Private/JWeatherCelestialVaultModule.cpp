// Copyright JWeather. All Rights Reserved.

#include "JWeatherCelestialVaultModule.h"
#include "JWeatherLog.h"

#define LOCTEXT_NAMESPACE "FJWeatherCelestialVaultModule"

void FJWeatherCelestialVaultModule::StartupModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCelestialVault bridge module started."));
}

void FJWeatherCelestialVaultModule::ShutdownModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCelestialVault bridge module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherCelestialVaultModule, JWeatherCelestialVault)
