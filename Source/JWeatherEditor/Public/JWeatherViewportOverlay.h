// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"

class UWorld;

/**
 * Lightweight Editor viewport gizmo renderer for active storm cells,
 * weather volumes, and exclusion (shelter) volumes.
 * Ticked via FTSTicker only when enabled; zero runtime cost when disabled.
 */
class FJWeatherViewportOverlay
{
public:
	FJWeatherViewportOverlay() = default;
	~FJWeatherViewportOverlay();

	FJWeatherViewportOverlay(const FJWeatherViewportOverlay&) = delete;
	FJWeatherViewportOverlay& operator=(const FJWeatherViewportOverlay&) = delete;

	void SetEnabled(bool bInEnabled);
	bool IsEnabled() const { return bEnabled; }
	void Shutdown();

private:
	bool Tick(float DeltaTime);
	void DrawStormCells(UWorld* World, float LifeTime) const;
	void DrawWeatherVolumes(UWorld* World, float LifeTime) const;
	void DrawExclusionVolumes(UWorld* World, float LifeTime) const;

	FTSTicker::FDelegateHandle TickerHandle;
	bool bEnabled = false;
};
