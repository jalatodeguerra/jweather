// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "JWeatherViewportOverlay.h"
#include "Modules/ModuleManager.h"
#include "Templates/SharedPointer.h"

class FSpawnTabArgs;
class IConsoleObject;
class SDockTab;

class FJWeatherEditorModule : public IModuleInterface
{
public:
	static const FName PreviewTabName;

	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	FJWeatherViewportOverlay& GetViewportOverlay() { return ViewportOverlay; }
	const FJWeatherViewportOverlay& GetViewportOverlay() const { return ViewportOverlay; }

private:
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	void RegisterTabSpawner();
	void UnregisterTabSpawner();
	void RegisterMenus();
	void UnregisterMenus();

	TSharedRef<SDockTab> SpawnPreviewTab(const FSpawnTabArgs& Args);

	void HandleDebugHUDCommand(const TArray<FString>& Args);
	void HandleShowGizmosCommand(const TArray<FString>& Args);
	void HandleOpenPreviewPanelCommand();
	void SetDebugHUDEnabled(bool bEnable);
	bool TickDebugHUD(float DeltaTime);

	TArray<IConsoleObject*> RegisteredConsoleCommands;
	FJWeatherViewportOverlay ViewportOverlay;
	FTSTicker::FDelegateHandle DebugHUDTickerHandle;
	FDelegateHandle ToolMenusStartupHandle;
	TWeakPtr<SDockTab> PreviewTabWeak;
	bool bDebugHUDEnabled = false;
	bool bTabSpawnerRegistered = false;
};
