// Copyright JWeather. All Rights Reserved.

#include "JWeatherCoreModule.h"
#include "Interfaces/IPluginManager.h"
#include "JWeatherLog.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

#define LOCTEXT_NAMESPACE "FJWeatherCoreModule"

void FJWeatherCoreModule::StartupModule()
{
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("JWeather")))
	{
		const FString ShaderDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders"));
		if (FPaths::DirectoryExists(ShaderDir) && !AllShaderSourceDirectoryMappings().Contains(TEXT("/Plugin/JWeather")))
		{
			AddShaderSourceDirectoryMapping(TEXT("/Plugin/JWeather"), ShaderDir);
			UE_LOG(LogJWeather, Log, TEXT("JWeatherCore mapped /Plugin/JWeather -> %s"), *ShaderDir);
		}
	}
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCore module started."));
}

void FJWeatherCoreModule::ShutdownModule()
{
	UE_LOG(LogJWeather, Log, TEXT("JWeatherCore module shut down."));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherCoreModule, JWeatherCore)
