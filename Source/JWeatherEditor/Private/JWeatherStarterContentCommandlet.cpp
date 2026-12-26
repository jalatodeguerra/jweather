// Copyright JWeather. All Rights Reserved.

#include "JWeatherStarterContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "JWeatherLog.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "NiagaraParameterCollection.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace JWeatherStarterContentInternal
{
	static FGameplayTag GetOrAddTag(const TCHAR* TagString)
	{
		const FName TagName(TagString);
		FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(TagName, false);
		if (!Tag.IsValid())
		{
			Tag = UGameplayTagsManager::Get().AddNativeGameplayTag(TagName, TEXT("JWeather starter content tag"));
		}
		return Tag;
	}

	static void AddScalarParam(UMaterialParameterCollection* MPC, const FName& Name, const float DefaultValue)
	{
		FCollectionScalarParameter Param;
		Param.ParameterName = Name;
		Param.DefaultValue = DefaultValue;
		Param.Id = FGuid::NewGuid();
		MPC->ScalarParameters.Add(Param);
	}

	static void AddVectorParam(UMaterialParameterCollection* MPC, const FName& Name, const FLinearColor& DefaultValue)
	{
		FCollectionVectorParameter Param;
		Param.ParameterName = Name;
		Param.DefaultValue = DefaultValue;
		Param.Id = FGuid::NewGuid();
		MPC->VectorParameters.Add(Param);
	}

	template <typename T>
	static T* AddFunctionExpression(UMaterialFunction* Func, const int32 PosX, const int32 PosY)
	{
		T* Expr = NewObject<T>(Func, T::StaticClass(), NAME_None, RF_Transactional);
		Expr->Function = Func;
		Expr->MaterialExpressionEditorX = PosX;
		Expr->MaterialExpressionEditorY = PosY;
#if WITH_EDITOR
		Expr->UpdateMaterialExpressionGuid(true, false);
#endif
		Func->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	}

	static FJWeatherTransitionEdge MakeEdge(
		UJWeatherPreset* Target,
		const float Weight,
		const float MinDuration,
		const float MaxDuration)
	{
		FJWeatherTransitionEdge Edge;
		Edge.TargetPreset = Target;
		Edge.Weight = Weight;
		Edge.MinTransitionDuration = MinDuration;
		Edge.MaxTransitionDuration = MaxDuration;
		return Edge;
	}

	static FString NormalizeMountPath(FString InMount)
	{
		InMount.TrimStartAndEndInline();
		if (InMount.IsEmpty())
		{
			return TEXT("/JWeather");
		}
		if (!InMount.StartsWith(TEXT("/")))
		{
			InMount = TEXT("/") + InMount;
		}
		while (InMount.Len() > 1 && InMount.EndsWith(TEXT("/")))
		{
			InMount.LeftChopInline(1);
		}
		return InMount;
	}
}

UJWeatherStarterContentCommandlet::UJWeatherStarterContentCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UJWeatherStarterContentCommandlet::Main(const FString& Params)
{
	FString OutputMount = TEXT("/JWeather");
	FParse::Value(*Params, TEXT("OutputMount="), OutputMount);
	OutputMount = JWeatherStarterContentInternal::NormalizeMountPath(OutputMount);

	UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: generating starter assets under '%s'..."), *OutputMount);

	UMaterialParameterCollection* MPC = CreateMaterialParameterCollection(OutputMount);
	if (!MPC)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MPC_JWeather."));
		return 1;
	}

	UNiagaraParameterCollection* NPC = CreateNiagaraParameterCollection(OutputMount, MPC);
	if (!NPC)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create NPC_JWeather."));
		return 1;
	}

	UMaterialFunction* SurfaceMF = CreateSurfaceMaterialFunction(OutputMount, MPC);
	if (!SurfaceMF)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MF_JWeatherSurface."));
		return 1;
	}

	const FString PresetsMount = OutputMount + TEXT("/Presets");

	// 1. Clear
	UJWeatherPreset* ClearPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Clear"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Clear"));
		Preset->DisplayName = FText::FromString(TEXT("Clear"));
		Preset->DefaultTransitionDuration = 12.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.0f;
		Atmos.MoonIntensityMultiplier = 1.0f;
		Atmos.SkyLightIntensityMultiplier = 1.0f;
		Atmos.RayleighScatteringMultiplier = 1.0f;
		Atmos.MieScatteringMultiplier = 0.8f;
		Atmos.AerialPerspectiveDistanceScale = 1.0f;
		Atmos.AtmosphereTint = FLinearColor::White;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.15f;
		Cloud.Density = 0.35f;
		Cloud.AltitudeKm = 2.5f;
		Cloud.LayerHeightKm = 3.5f;
		Cloud.WindDriftSpeed = 0.8f;
		Cloud.LightAttenuation = 0.05f;
		Cloud.CloudTint = FLinearColor::White;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.002f;
		Fog.FogHeightFalloff = 0.25f;
		Fog.StartDistance = 2000.0f;
		Fog.FogInscatteringColor = FLinearColor(0.45f, 0.65f, 1.0f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.2f;
		Fog.VolumetricFogExtinctionScale = 0.8f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 45.0f;
		Wind.WindSpeed = 2.5f;
		Wind.GustStrength = 0.1f;
		Wind.GustFrequency = 0.3f;
		Wind.Turbulence = 0.08f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessAccumulationRate = 0.25f;
		Surface.WetnessDryingRate = 0.12f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.1f;
		Surface.SnowMeltRate = 0.12f;
		Surface.TemperatureCelsius = 22.0f;
		Surface.Humidity = 0.35f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.6f;
		Audio.IndoorLowPassCutoffHz = 1400.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 2. Overcast
	UJWeatherPreset* OvercastPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Overcast"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Overcast"));
		Preset->DisplayName = FText::FromString(TEXT("Overcast"));
		Preset->DefaultTransitionDuration = 14.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.45f;
		Atmos.MoonIntensityMultiplier = 0.5f;
		Atmos.SkyLightIntensityMultiplier = 0.85f;
		Atmos.RayleighScatteringMultiplier = 0.9f;
		Atmos.MieScatteringMultiplier = 1.25f;
		Atmos.AerialPerspectiveDistanceScale = 0.9f;
		Atmos.AtmosphereTint = FLinearColor(0.84f, 0.87f, 0.92f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.82f;
		Cloud.Density = 0.7f;
		Cloud.AltitudeKm = 1.8f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 1.5f;
		Cloud.LightAttenuation = 0.45f;
		Cloud.CloudTint = FLinearColor(0.76f, 0.79f, 0.83f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.008f;
		Fog.FogHeightFalloff = 0.2f;
		Fog.StartDistance = 500.0f;
		Fog.FogInscatteringColor = FLinearColor(0.55f, 0.60f, 0.68f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.15f;
		Fog.VolumetricFogExtinctionScale = 1.1f;
		Fog.SkyLightInscatteringStrength = 0.9f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 70.0f;
		Wind.WindSpeed = 6.5f;
		Wind.GustStrength = 0.25f;
		Wind.GustFrequency = 0.45f;
		Wind.Turbulence = 0.2f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessAccumulationRate = 0.2f;
		Surface.WetnessDryingRate = 0.05f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.1f;
		Surface.SnowMeltRate = 0.06f;
		Surface.TemperatureCelsius = 16.0f;
		Surface.Humidity = 0.65f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.8f;
		Audio.IndoorLowPassCutoffHz = 1200.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 3. Rain
	UJWeatherPreset* RainPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Rain"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Rain"));
		Preset->DisplayName = FText::FromString(TEXT("Rain"));
		Preset->DefaultTransitionDuration = 10.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.25f;
		Atmos.MoonIntensityMultiplier = 0.3f;
		Atmos.SkyLightIntensityMultiplier = 0.65f;
		Atmos.RayleighScatteringMultiplier = 0.8f;
		Atmos.MieScatteringMultiplier = 1.6f;
		Atmos.AerialPerspectiveDistanceScale = 0.75f;
		Atmos.AtmosphereTint = FLinearColor(0.68f, 0.74f, 0.82f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.90f;
		Cloud.Density = 0.85f;
		Cloud.AltitudeKm = 1.5f;
		Cloud.LayerHeightKm = 5.5f;
		Cloud.WindDriftSpeed = 2.4f;
		Cloud.LightAttenuation = 0.65f;
		Cloud.CloudTint = FLinearColor(0.54f, 0.59f, 0.66f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.015f;
		Fog.FogHeightFalloff = 0.18f;
		Fog.StartDistance = 200.0f;
		Fog.FogInscatteringColor = FLinearColor(0.42f, 0.48f, 0.56f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.25f;
		Fog.VolumetricFogExtinctionScale = 1.4f;
		Fog.SkyLightInscatteringStrength = 0.8f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 0.75f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.0f;
		Precip.FallSpeedMultiplier = 1.1f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 110.0f;
		Wind.WindSpeed = 11.5f;
		Wind.GustStrength = 0.45f;
		Wind.GustFrequency = 0.65f;
		Wind.Turbulence = 0.35f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.95f;
		Surface.WetnessAccumulationRate = 0.35f;
		Surface.WetnessDryingRate = 0.04f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.05f;
		Surface.SnowMeltRate = 0.08f;
		Surface.TemperatureCelsius = 13.0f;
		Surface.Humidity = 0.88f;
		Surface.PuddleRippleMultiplier = 1.25f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 1.0f;
		Audio.IndoorLowPassCutoffHz = 950.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 4. Thunderstorm
	UJWeatherPreset* ThunderstormPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Thunderstorm"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Thunderstorm"));
		Preset->DisplayName = FText::FromString(TEXT("Thunderstorm"));
		Preset->DefaultTransitionDuration = 8.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.10f;
		Atmos.MoonIntensityMultiplier = 0.15f;
		Atmos.SkyLightIntensityMultiplier = 0.40f;
		Atmos.RayleighScatteringMultiplier = 0.6f;
		Atmos.MieScatteringMultiplier = 2.0f;
		Atmos.AerialPerspectiveDistanceScale = 0.55f;
		Atmos.AtmosphereTint = FLinearColor(0.42f, 0.47f, 0.56f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.98f;
		Cloud.Density = 1.0f;
		Cloud.AltitudeKm = 1.2f;
		Cloud.LayerHeightKm = 7.0f;
		Cloud.WindDriftSpeed = 4.0f;
		Cloud.LightAttenuation = 0.88f;
		Cloud.CloudTint = FLinearColor(0.24f, 0.27f, 0.34f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.025f;
		Fog.FogHeightFalloff = 0.15f;
		Fog.StartDistance = 100.0f;
		Fog.FogInscatteringColor = FLinearColor(0.25f, 0.30f, 0.38f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.3f;
		Fog.VolumetricFogExtinctionScale = 1.8f;
		Fog.SkyLightInscatteringStrength = 0.65f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 1.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.25f;
		Precip.FallSpeedMultiplier = 1.4f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 135.0f;
		Wind.WindSpeed = 22.0f;
		Wind.GustStrength = 0.8f;
		Wind.GustFrequency = 1.0f;
		Wind.Turbulence = 0.65f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 1.0f;
		Surface.WetnessAccumulationRate = 0.5f;
		Surface.WetnessDryingRate = 0.03f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.0f;
		Surface.SnowMeltRate = 0.08f;
		Surface.TemperatureCelsius = 11.0f;
		Surface.Humidity = 0.96f;
		Surface.PuddleRippleMultiplier = 2.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 1.25f;
		Audio.IndoorLowPassCutoffHz = 750.0f;
		Audio.MinThunderDelaySeconds = 0.3f;
		Audio.MaxThunderDelaySeconds = 4.5f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = true;
		Lightning.StrikesPerMinute = 4.0f;
		Lightning.FlashIntensity = 5.0f;
		Lightning.FlashColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);
		Lightning.MinStrikeRadiusCm = 15000.0f;
		Lightning.MaxStrikeRadiusCm = 80000.0f;
		Lightning.bTriggerGameplayEvents = true;
		Preset->SetFragment(Lightning);
	});

	// 5. HeavySnow
	UJWeatherPreset* HeavySnowPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_HeavySnow"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.HeavySnow"));
		Preset->DisplayName = FText::FromString(TEXT("Heavy Snow"));
		Preset->DefaultTransitionDuration = 16.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.30f;
		Atmos.MoonIntensityMultiplier = 0.45f;
		Atmos.SkyLightIntensityMultiplier = 0.90f;
		Atmos.RayleighScatteringMultiplier = 1.0f;
		Atmos.MieScatteringMultiplier = 1.8f;
		Atmos.AerialPerspectiveDistanceScale = 0.65f;
		Atmos.AtmosphereTint = FLinearColor(0.82f, 0.88f, 0.98f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.94f;
		Cloud.Density = 0.80f;
		Cloud.AltitudeKm = 1.4f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 2.0f;
		Cloud.LightAttenuation = 0.60f;
		Cloud.CloudTint = FLinearColor(0.84f, 0.88f, 0.95f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.028f;
		Fog.FogHeightFalloff = 0.14f;
		Fog.StartDistance = 150.0f;
		Fog.FogInscatteringColor = FLinearColor(0.76f, 0.82f, 0.92f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.35f;
		Fog.VolumetricFogExtinctionScale = 1.6f;
		Fog.SkyLightInscatteringStrength = 1.1f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Snow"));
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.90f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.2f;
		Precip.FallSpeedMultiplier = 0.7f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 20.0f;
		Wind.WindSpeed = 10.0f;
		Wind.GustStrength = 0.40f;
		Wind.GustFrequency = 0.55f;
		Wind.Turbulence = 0.35f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.1f;
		Surface.WetnessAccumulationRate = 0.05f;
		Surface.WetnessDryingRate = 0.03f;
		Surface.TargetSnowAccumulation = 1.0f;
		Surface.SnowAccumulationRate = 0.20f;
		Surface.SnowMeltRate = 0.04f;
		Surface.TemperatureCelsius = -4.0f;
		Surface.Humidity = 0.80f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.85f;
		Audio.IndoorLowPassCutoffHz = 900.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 6. Foggy
	UJWeatherPreset* FoggyPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Foggy"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Foggy"));
		Preset->DisplayName = FText::FromString(TEXT("Foggy"));
		Preset->DefaultTransitionDuration = 18.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.35f;
		Atmos.MoonIntensityMultiplier = 0.35f;
		Atmos.SkyLightIntensityMultiplier = 0.75f;
		Atmos.RayleighScatteringMultiplier = 0.85f;
		Atmos.MieScatteringMultiplier = 2.4f;
		Atmos.AerialPerspectiveDistanceScale = 0.45f;
		Atmos.AtmosphereTint = FLinearColor(0.86f, 0.88f, 0.90f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.55f;
		Cloud.Density = 0.50f;
		Cloud.AltitudeKm = 1.6f;
		Cloud.LayerHeightKm = 3.0f;
		Cloud.WindDriftSpeed = 0.5f;
		Cloud.LightAttenuation = 0.35f;
		Cloud.CloudTint = FLinearColor(0.85f, 0.86f, 0.88f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.045f;
		Fog.FogHeightFalloff = 0.12f;
		Fog.StartDistance = 0.0f;
		Fog.FogInscatteringColor = FLinearColor(0.70f, 0.74f, 0.78f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.4f;
		Fog.VolumetricFogExtinctionScale = 2.2f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 15.0f;
		Wind.WindSpeed = 1.2f;
		Wind.GustStrength = 0.05f;
		Wind.GustFrequency = 0.2f;
		Wind.Turbulence = 0.05f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.25f;
		Surface.WetnessAccumulationRate = 0.05f;
		Surface.WetnessDryingRate = 0.02f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.0f;
		Surface.SnowMeltRate = 0.04f;
		Surface.TemperatureCelsius = 10.0f;
		Surface.Humidity = 0.95f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.45f;
		Audio.IndoorLowPassCutoffHz = 1100.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	if (!ClearPreset || !OvercastPreset || !RainPreset || !ThunderstormPreset || !HeavySnowPreset || !FoggyPreset)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create one or more starter presets."));
		return 1;
	}

	UJWeatherTransitionGraph* Graph = CreateDefaultTransitionGraph(
		OutputMount, ClearPreset, OvercastPreset, RainPreset, ThunderstormPreset, HeavySnowPreset, FoggyPreset);
	if (!Graph)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create DA_JWeather_DefaultTransitionGraph."));
		return 1;
	}

	UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: successfully generated all starter assets under '%s'."), *OutputMount);
	return 0;
}

bool UJWeatherStarterContentCommandlet::SaveAssetPackage(UPackage* Package, UObject* Asset, const FString& PackageName)
{
	if (!Package || !Asset)
	{
		return false;
	}

	Package->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Asset);

	const FString PackageFilename = FPackageName::LongPackageNameToFilename(
		PackageName, FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PackageFilename), true);

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_None;
	SaveArgs.bSlowTask = false;
	SaveArgs.Error = GWarn;

	const bool bSaved = UPackage::SavePackage(Package, Asset, *PackageFilename, SaveArgs);
	if (bSaved)
	{
		UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: saved '%s' -> '%s'"), *PackageName, *PackageFilename);
	}
	else
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to save '%s' -> '%s'"), *PackageName, *PackageFilename);
	}
	return bSaved;
}

UMaterialParameterCollection* UJWeatherStarterContentCommandlet::CreateMaterialParameterCollection(const FString& MountPath)
{
	const FString PackageName = MountPath + TEXT("/Materials/MPC_JWeather");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialParameterCollection* MPC = NewObject<UMaterialParameterCollection>(
		Package, TEXT("MPC_JWeather"), RF_Public | RF_Standalone);
	if (!MPC)
	{
		return nullptr;
	}

	MPC->ScalarParameters.Reset();
	MPC->VectorParameters.Reset();

	// 20 scalar parameters matching FJWeatherMPCParams
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_Wetness, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_PuddleLevel, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SnowAccumulation, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_FrostLevel, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_PuddleRippleMultiplier, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_RainIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SnowIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_DustIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindSpeed, 2.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindGust, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindTurbulence, 0.1f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudCoverage, 0.25f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudDensity, 0.5f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudAltitudeKm, 2.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudLayerHeightKm, 4.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudWindDrift, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudLightAttenuation, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_TemperatureCelsius, 20.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_ShelterFactor, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_LightningFlash, 0.0f);

	// 4 vector parameters matching FJWeatherMPCParams
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_WindDirection, FLinearColor(1.0f, 0.0f, 0.0f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_AtmosphereTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_LightningColor, FLinearColor(0.85f, 0.92f, 1.0f, 1.0f));

	MPC->StateId = FGuid::NewGuid();
#if WITH_EDITOR
	MPC->PostEditChange();
#endif

	return SaveAssetPackage(Package, MPC, PackageName) ? MPC : nullptr;
}

UNiagaraParameterCollection* UJWeatherStarterContentCommandlet::CreateNiagaraParameterCollection(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/FX/NPC_JWeather");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UNiagaraParameterCollection* NPC = NewObject<UNiagaraParameterCollection>(
		Package, TEXT("NPC_JWeather"), RF_Public | RF_Standalone);
	if (!NPC)
	{
		return nullptr;
	}

	if (SourceMPC)
	{
		if (FObjectProperty* SourceProp = FindFProperty<FObjectProperty>(
			UNiagaraParameterCollection::StaticClass(), TEXT("SourceMaterialCollection")))
		{
#if WITH_EDITORONLY_DATA
			NPC->PreEditChange(SourceProp);
#endif
			SourceProp->SetObjectPropertyValue_InContainer(NPC, SourceMPC);
#if WITH_EDITORONLY_DATA
			FPropertyChangedEvent ChangedEvent(SourceProp, EPropertyChangeType::ValueSet);
			NPC->PostEditChangeProperty(ChangedEvent);
#endif
		}
		else
		{
			UE_LOG(LogJWeather, Warning, TEXT("JWeatherStarterContentCommandlet: could not reflect UNiagaraParameterCollection::SourceMaterialCollection."));
		}
	}

	NPC->RefreshCompileId();

	return SaveAssetPackage(Package, NPC, PackageName) ? NPC : nullptr;
}

UMaterialFunction* UJWeatherStarterContentCommandlet::CreateSurfaceMaterialFunction(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/MF_JWeatherSurface");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFunction* Func = NewObject<UMaterialFunction>(
		Package, TEXT("MF_JWeatherSurface"), RF_Public | RF_Standalone);
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	Func->Description = TEXT("Applies JWeather wetness darkening, roughness reduction, and snow accumulation blend from MPC_JWeather.");
	Func->bExposeToLibrary = true;

	// Function Inputs
	UMaterialExpressionFunctionInput* InBaseColor =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionFunctionInput>(Func, -800, -180);
	InBaseColor->InputName = TEXT("BaseColor");
	InBaseColor->InputType = FunctionInput_Vector3;
	InBaseColor->PreviewValue = FVector4f(0.5f, 0.5f, 0.5f, 1.0f);
	InBaseColor->bUsePreviewValueAsDefault = true;
	InBaseColor->SortPriority = 0;

	UMaterialExpressionFunctionInput* InRoughness =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionFunctionInput>(Func, -800, 180);
	InRoughness->InputName = TEXT("Roughness");
	InRoughness->InputType = FunctionInput_Scalar;
	InRoughness->PreviewValue = FVector4f(0.6f, 0.0f, 0.0f, 0.0f);
	InRoughness->bUsePreviewValueAsDefault = true;
	InRoughness->SortPriority = 1;

	// Global MPC parameter reads
	UMaterialExpressionCollectionParameter* WetnessParam =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionCollectionParameter>(Func, -800, 0);
	WetnessParam->Collection = SourceMPC;
	WetnessParam->ParameterName = FJWeatherMPCParams::JW_Wetness;
	WetnessParam->ParameterId = SourceMPC->GetParameterId(FJWeatherMPCParams::JW_Wetness);

	UMaterialExpressionCollectionParameter* SnowParam =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionCollectionParameter>(Func, -560, 320);
	SnowParam->Collection = SourceMPC;
	SnowParam->ParameterName = FJWeatherMPCParams::JW_SnowAccumulation;
	SnowParam->ParameterId = SourceMPC->GetParameterId(FJWeatherMPCParams::JW_SnowAccumulation);

	// BaseColor: darken with wetness, then blend crisp snow color
	UMaterialExpressionMultiply* WetDarkenColor =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionMultiply>(Func, -540, -140);
	WetDarkenColor->A.Connect(0, InBaseColor);
	WetDarkenColor->ConstB = 0.45f;

	UMaterialExpressionLinearInterpolate* WetBaseColorLerp =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -300, -180);
	WetBaseColorLerp->A.Connect(0, InBaseColor);
	WetBaseColorLerp->B.Connect(0, WetDarkenColor);
	WetBaseColorLerp->Alpha.Connect(0, WetnessParam);

	UMaterialExpressionConstant3Vector* SnowColor =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionConstant3Vector>(Func, -300, -20);
	SnowColor->Constant = FLinearColor(0.88f, 0.91f, 0.95f, 1.0f);

	UMaterialExpressionLinearInterpolate* SnowBaseColorLerp =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -40, -160);
	SnowBaseColorLerp->A.Connect(0, WetBaseColorLerp);
	SnowBaseColorLerp->B.Connect(0, SnowColor);
	SnowBaseColorLerp->Alpha.Connect(0, SnowParam);

	// Roughness: reduce when wet, then blend matte snow roughness and clamp
	UMaterialExpressionMultiply* WetRoughnessMul =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionMultiply>(Func, -540, 180);
	WetRoughnessMul->A.Connect(0, InRoughness);
	WetRoughnessMul->ConstB = 0.28f;

	UMaterialExpressionLinearInterpolate* WetRoughnessLerp =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -300, 160);
	WetRoughnessLerp->A.Connect(0, InRoughness);
	WetRoughnessLerp->B.Connect(0, WetRoughnessMul);
	WetRoughnessLerp->Alpha.Connect(0, WetnessParam);

	UMaterialExpressionConstant* SnowRoughness =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionConstant>(Func, -300, 320);
	SnowRoughness->R = 0.85f;

	UMaterialExpressionLinearInterpolate* SnowRoughnessLerp =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -40, 180);
	SnowRoughnessLerp->A.Connect(0, WetRoughnessLerp);
	SnowRoughnessLerp->B.Connect(0, SnowRoughness);
	SnowRoughnessLerp->Alpha.Connect(0, SnowParam);

	UMaterialExpressionClamp* RoughnessClamp =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionClamp>(Func, 180, 180);
	RoughnessClamp->Input.Connect(0, SnowRoughnessLerp);
	RoughnessClamp->MinDefault = 0.04f;
	RoughnessClamp->MaxDefault = 1.0f;

	// Function Outputs
	UMaterialExpressionFunctionOutput* OutBaseColor =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionFunctionOutput>(Func, 420, -160);
	OutBaseColor->OutputName = TEXT("BaseColor");
	OutBaseColor->SortPriority = 0;
	OutBaseColor->A.Connect(0, SnowBaseColorLerp);

	UMaterialExpressionFunctionOutput* OutRoughness =
		JWeatherStarterContentInternal::AddFunctionExpression<UMaterialExpressionFunctionOutput>(Func, 420, 180);
	OutRoughness->OutputName = TEXT("Roughness");
	OutRoughness->SortPriority = 1;
	OutRoughness->A.Connect(0, RoughnessClamp);

#if WITH_EDITOR
	InBaseColor->ValidateName();
	InRoughness->ValidateName();
	OutBaseColor->ValidateName();
	OutRoughness->ValidateName();
	Func->UpdateInputOutputTypes();
	Func->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Func, PackageName) ? Func : nullptr;
}

UJWeatherPreset* UJWeatherStarterContentCommandlet::CreatePresetAsset(
	const FString& PackagePath, const FString& AssetName, TFunctionRef<void(UJWeatherPreset*)> ConfigureFn)
{
	const FString PackageName = PackagePath + TEXT("/") + AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UJWeatherPreset* Preset = NewObject<UJWeatherPreset>(
		Package, FName(*AssetName), RF_Public | RF_Standalone);
	if (!Preset)
	{
		return nullptr;
	}

	ConfigureFn(Preset);

	return SaveAssetPackage(Package, Preset, PackageName) ? Preset : nullptr;
}

UJWeatherTransitionGraph* UJWeatherStarterContentCommandlet::CreateDefaultTransitionGraph(
	const FString& MountPath,
	UJWeatherPreset* ClearPreset,
	UJWeatherPreset* OvercastPreset,
	UJWeatherPreset* RainPreset,
	UJWeatherPreset* ThunderstormPreset,
	UJWeatherPreset* HeavySnowPreset,
	UJWeatherPreset* FoggyPreset)
{
	const FString PackageName = MountPath + TEXT("/Presets/DA_JWeather_DefaultTransitionGraph");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(
		Package, TEXT("DA_JWeather_DefaultTransitionGraph"), RF_Public | RF_Standalone);
	if (!Graph)
	{
		return nullptr;
	}

	Graph->InitialPreset = ClearPreset;
	Graph->Nodes.Reset();

	using JWeatherStarterContentInternal::MakeEdge;

	// Clear
	{
		FJWeatherTransitionNode Node;
		Node.Preset = ClearPreset;
		Node.MinHoldDuration = 120.0f;
		Node.MaxHoldDuration = 300.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 15.0f, 35.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.0f, 20.0f, 45.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 0.5f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	// Overcast
	{
		FJWeatherTransitionNode Node;
		Node.Preset = OvercastPreset;
		Node.MinHoldDuration = 90.0f;
		Node.MaxHoldDuration = 210.0f;
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 2.5f, 15.0f, 35.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 2.5f, 12.0f, 28.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.2f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(HeavySnowPreset, 0.8f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	// Rain
	{
		FJWeatherTransitionNode Node;
		Node.Preset = RainPreset;
		Node.MinHoldDuration = 75.0f;
		Node.MaxHoldDuration = 180.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 12.0f, 25.0f));
		Node.OutgoingEdges.Add(MakeEdge(ThunderstormPreset, 1.8f, 10.0f, 20.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.0f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 0.8f, 20.0f, 35.0f));
		Graph->Nodes.Add(Node);
	}

	// Thunderstorm
	{
		FJWeatherTransitionNode Node;
		Node.Preset = ThunderstormPreset;
		Node.MinHoldDuration = 45.0f;
		Node.MaxHoldDuration = 120.0f;
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 4.0f, 10.0f, 22.0f));
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 1.5f, 15.0f, 30.0f));
		Graph->Nodes.Add(Node);
	}

	// HeavySnow
	{
		FJWeatherTransitionNode Node;
		Node.Preset = HeavySnowPreset;
		Node.MinHoldDuration = 90.0f;
		Node.MaxHoldDuration = 210.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.5f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 0.8f, 25.0f, 45.0f));
		Graph->Nodes.Add(Node);
	}

	// Foggy
	{
		FJWeatherTransitionNode Node;
		Node.Preset = FoggyPreset;
		Node.MinHoldDuration = 60.0f;
		Node.MaxHoldDuration = 160.0f;
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 2.5f, 20.0f, 40.0f));
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 2.5f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 1.0f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(HeavySnowPreset, 0.6f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	return SaveAssetPackage(Package, Graph, PackageName) ? Graph : nullptr;
}
