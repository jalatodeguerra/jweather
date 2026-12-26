// Copyright JWeather. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

class FJWeatherCoreModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
