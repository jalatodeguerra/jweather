// Copyright JWeather. All Rights Reserved.

#pragma once

#include "Modules/ModuleManager.h"

class FJWeatherDynamicWindModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
