// Copyright JWeather. All Rights Reserved.

#include "JWeatherDaySequenceModule.h"
#include "JWeatherLog.h"

#define LOCTEXT_NAMESPACE "FJWeatherDaySequenceModule"

void FJWeatherDaySequenceModule::StartupModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherDaySequence bridge module started."));
}

void FJWeatherDaySequenceModule::ShutdownModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherDaySequence bridge module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherDaySequenceModule, JWeatherDaySequence)
