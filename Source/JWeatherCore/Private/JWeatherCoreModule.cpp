// Copyright JWeather. All Rights Reserved.

#include "JWeatherCoreModule.h"
#include "JWeatherLog.h"

#define LOCTEXT_NAMESPACE "FJWeatherCoreModule"

void FJWeatherCoreModule::StartupModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCore module started."));
}

void FJWeatherCoreModule::ShutdownModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCore module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherCoreModule, JWeatherCore)
