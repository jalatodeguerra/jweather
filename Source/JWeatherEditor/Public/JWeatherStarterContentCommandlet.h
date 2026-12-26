// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "Templates/Function.h"
#include "JWeatherStarterContentCommandlet.generated.h"

class UJWeatherPreset;
class UJWeatherTransitionGraph;
class UMaterialFunction;
class UMaterialParameterCollection;
class UNiagaraParameterCollection;

/**
 * Generates starter vertical slice assets for JWeather:
 * - MPC_JWeather (global Material Parameter Collection with all JW_* scalars/vectors)
 * - NPC_JWeather (Niagara Parameter Collection sourced from MPC_JWeather)
 * - MF_JWeatherSurface (starter Material Function for wetness darkening/roughness + snow blend)
 * - 6 starter UJWeatherPreset assets (Clear, Overcast, Rain, Thunderstorm, HeavySnow, Foggy)
 * - DA_JWeather_DefaultTransitionGraph (weighted bidirectional transition graph)
 *
 * Usage:
 *   UnrealEditor-Cmd.exe <Project> -run=JWeatherStarterContent [-OutputMount=/JWeather]
 */
UCLASS()
class JWEATHEREDITOR_API UJWeatherStarterContentCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UJWeatherStarterContentCommandlet();

	virtual int32 Main(const FString& Params) override;

private:
	static bool SaveAssetPackage(UPackage* Package, UObject* Asset, const FString& PackageName);

	UMaterialParameterCollection* CreateMaterialParameterCollection(const FString& MountPath);
	UNiagaraParameterCollection* CreateNiagaraParameterCollection(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UMaterialFunction* CreateSurfaceMaterialFunction(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UJWeatherPreset* CreatePresetAsset(const FString& PackagePath, const FString& AssetName, TFunctionRef<void(UJWeatherPreset*)> ConfigureFn);
	UJWeatherTransitionGraph* CreateDefaultTransitionGraph(
		const FString& MountPath,
		UJWeatherPreset* ClearPreset,
		UJWeatherPreset* OvercastPreset,
		UJWeatherPreset* RainPreset,
		UJWeatherPreset* ThunderstormPreset,
		UJWeatherPreset* HeavySnowPreset,
		UJWeatherPreset* FoggyPreset);
};
