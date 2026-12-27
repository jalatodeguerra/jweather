// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "Templates/Function.h"
#include "JWeatherStarterContentCommandlet.generated.h"

class UJWeatherPreset;
class UJWeatherTransitionGraph;
class UMaterial;
class UMaterialFunction;
class UMaterialParameterCollection;
class UNiagaraParameterCollection;
class UTexture2D;
enum TextureAddress : int;

/**
 * Generates starter vertical slice assets for JWeather:
 * - MPC_JWeather (global Material Parameter Collection with all JW_* scalars and vectors)
 * - NPC_JWeather (Niagara Parameter Collection sourced from MPC_JWeather)
 * - 6 imported sky/cloud/moon textures under /JWeather/Textures/
 * - 3 optional equirectangular skybox textures under /JWeather/Skyboxes/
 * - MF_JWeatherSurface (wetness, puddles with animated ripples, snow top-projection, frost sheen)
 * - MF_JWeatherFoliageWind (WorldPositionOffset sway + leaf flutter driven by wind MPC parameters)
 * - M_JWeather_SkyBackdrop (bIsSky physical sky backdrop behind volumetric clouds: SkyAtmosphereViewLuminance, SkyAtmosphereLightDiskLuminance with scalable sun disk, solar corona, Procedural Starry Night, Optional Skybox, scalable Moon, Double Rainbow, optional painted clouds)
 * - M_JWeather_AnimeSky (bIsSky stylized sky dome with gradient, scalable crisp sun disc/halo, Procedural Starry Night, Optional Skybox, scalable textured Moon, double rainbow, optional painterly clouds)
 * - M_JWeather_VolumetricClouds (MD_Volume real 3D raymarched volumetric cloud material using UE 5.9 3D noise textures, 6 3D cloud shapes, domain warp, storm sculpting, anime/toon cel shading, rim light, moonlit night visibility, and lightning flash)
 * - MF_JWeatherStylizedSurface (cel-banded wetness darkening and crisp step-edge snow accumulation)
 * - 11 starter UJWeatherPreset assets (Clear, Overcast, Rain, Thunderstorm, HeavySnow, Foggy, AnimeClear, AnimeSunset, ToonStorm, StarryNight, AfterRainRainbow)
 * - DA_JWeather_DefaultTransitionGraph (weighted bidirectional transition graph)
 * - GPU Niagara FX assets (NS_JWeather_Rain, NS_JWeather_Snow, NS_JWeather_Dust, NS_JWeather_Lightning)
 * - Procedural MetaSound ambience source (MS_JWeather_Ambience)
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

	UTexture2D* ImportTextureFromPNG(
		const FString& MountPath,
		const FString& AssetName,
		const FString& FileName,
		TextureAddress AddressX,
		TextureAddress AddressY,
		bool bSRGB,
		const FString& SourceSubDir = TEXT("Resources/SourceTextures"),
		const FString& DestSubFolder = TEXT("/Textures/"));
	UMaterialParameterCollection* CreateMaterialParameterCollection(const FString& MountPath);
	UNiagaraParameterCollection* CreateNiagaraParameterCollection(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UMaterialFunction* CreateSurfaceMaterialFunction(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UMaterialFunction* CreateFoliageWindMaterialFunction(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UMaterial* CreateSkyBackdropMaterial(
		const FString& MountPath,
		UMaterialParameterCollection* SourceMPC,
		UTexture2D* CumulusTex,
		UTexture2D* CirrusTex,
		UTexture2D* AnvilTex,
		UTexture2D* LenticularTex,
		UTexture2D* MoonTex,
		UTexture2D* DefaultSkyboxTex);
	UMaterial* CreateAnimeSkyMaterial(
		const FString& MountPath,
		UMaterialParameterCollection* SourceMPC,
		UTexture2D* CumulusTex,
		UTexture2D* CirrusTex,
		UTexture2D* AnvilTex,
		UTexture2D* LenticularTex,
		UTexture2D* MoonTex,
		UTexture2D* DefaultSkyboxTex);
	UMaterial* CreateVolumetricCloudsMaterial(
		const FString& MountPath,
		UMaterialParameterCollection* SourceMPC);
	UMaterial* CreateMoonDiscMaterial(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UMaterialFunction* CreateStylizedSurfaceMaterialFunction(const FString& MountPath, UMaterialParameterCollection* SourceMPC);
	UJWeatherPreset* CreatePresetAsset(const FString& PackagePath, const FString& AssetName, TFunctionRef<void(UJWeatherPreset*)> ConfigureFn);
	UJWeatherTransitionGraph* CreateDefaultTransitionGraph(
		const FString& MountPath,
		UJWeatherPreset* ClearPreset,
		UJWeatherPreset* OvercastPreset,
		UJWeatherPreset* RainPreset,
		UJWeatherPreset* ThunderstormPreset,
		UJWeatherPreset* HeavySnowPreset,
		UJWeatherPreset* FoggyPreset);

	// Wave 2 hooks: extend starter content generation with Niagara FX and MetaSound assets.
	bool GenerateStarterNiagaraSystems(const FString& MountPath, UNiagaraParameterCollection* SourceNPC);
	bool GenerateStarterMetaSounds(const FString& MountPath);
};
