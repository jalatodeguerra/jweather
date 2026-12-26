// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"

class IConsoleObject;

class FJWeatherEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	void HandleDebugHUDCommand(const TArray<FString>& Args);
	void SetDebugHUDEnabled(bool bEnable);
	bool TickDebugHUD(float DeltaTime);

	TArray<IConsoleObject*> RegisteredConsoleCommands;
	FTSTicker::FDelegateHandle DebugHUDTickerHandle;
	bool bDebugHUDEnabled = false;
};
