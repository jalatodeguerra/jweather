// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Materials/MaterialParameterCollection.h"
#include "Templates/SubclassOf.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherSettings.generated.h"

class UJWeatherDriver;
class UJWeatherModule;
class UJWeatherPreset;

/**
 * Project-wide developer settings for the JWeather plugin.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "JWeather"))
class JWEATHERCORE_API UJWeatherSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UJWeatherSettings();

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Weather")
	TSoftObjectPtr<UJWeatherPreset> DefaultWeatherPreset;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Rendering")
	TSoftObjectPtr<UMaterialParameterCollection> WeatherMPC;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Editor")
	bool bEnableEditorPreview = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Simulation")
	bool bSimulateSurfaceAccumulation = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Modules")
	TArray<TSubclassOf<UJWeatherModule>> DefaultModuleClasses;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Driver")
	TSubclassOf<UJWeatherDriver> DefaultDriverClass;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Replication")
	bool bAutoSpawnReplicationActor = true;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Replication", meta = (ClampMin = "0.1"))
	float SurfaceSyncIntervalSeconds = 2.0f;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
