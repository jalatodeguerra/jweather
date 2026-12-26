// Copyright JWeather. All Rights Reserved.

#include "JWeatherDynamicWindModule.h"
#include "JWeatherLog.h"

#define LOCTEXT_NAMESPACE "FJWeatherDynamicWindModule"

void FJWeatherDynamicWindModule::StartupModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherDynamicWind module started."));
}

void FJWeatherDynamicWindModule::ShutdownModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherDynamicWind module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherDynamicWindModule, JWeatherDynamicWind)
