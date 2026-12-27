// Copyright JWeather. All Rights Reserved.

#include "Data/JWeatherFragment.h"
#include "Engine/Texture2D.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

void FJWeatherAtmosphereFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherAtmosphereFragment& Target = static_cast<const FJWeatherAtmosphereFragment&>(Other);

	SunIntensityMultiplier = FMath::Lerp(SunIntensityMultiplier, Target.SunIntensityMultiplier, ClampedAlpha);
	MoonIntensityMultiplier = FMath::Lerp(MoonIntensityMultiplier, Target.MoonIntensityMultiplier, ClampedAlpha);
	SkyLightIntensityMultiplier = FMath::Lerp(SkyLightIntensityMultiplier, Target.SkyLightIntensityMultiplier, ClampedAlpha);
	RayleighScatteringMultiplier = FMath::Lerp(RayleighScatteringMultiplier, Target.RayleighScatteringMultiplier, ClampedAlpha);
	MieScatteringMultiplier = FMath::Lerp(MieScatteringMultiplier, Target.MieScatteringMultiplier, ClampedAlpha);
	AerialPerspectiveDistanceScale = FMath::Lerp(AerialPerspectiveDistanceScale, Target.AerialPerspectiveDistanceScale, ClampedAlpha);
	AtmosphereTint = FMath::Lerp(AtmosphereTint, Target.AtmosphereTint, ClampedAlpha);
	LightShaftBloomScale = FMath::Lerp(LightShaftBloomScale, Target.LightShaftBloomScale, ClampedAlpha);
	RainbowIntensity = FMath::Lerp(RainbowIntensity, Target.RainbowIntensity, ClampedAlpha);
	SunSize = FMath::Lerp(SunSize, Target.SunSize, ClampedAlpha);
	MoonSize = FMath::Lerp(MoonSize, Target.MoonSize, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		bEnableLightShafts = Target.bEnableLightShafts;
	}
}

void FJWeatherCloudFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherCloudFragment& Target = static_cast<const FJWeatherCloudFragment&>(Other);

	Coverage = FMath::Lerp(Coverage, Target.Coverage, ClampedAlpha);
	Density = FMath::Lerp(Density, Target.Density, ClampedAlpha);
	AltitudeKm = FMath::Lerp(AltitudeKm, Target.AltitudeKm, ClampedAlpha);
	LayerHeightKm = FMath::Lerp(LayerHeightKm, Target.LayerHeightKm, ClampedAlpha);
	WindDriftSpeed = FMath::Lerp(WindDriftSpeed, Target.WindDriftSpeed, ClampedAlpha);
	LightAttenuation = FMath::Lerp(LightAttenuation, Target.LightAttenuation, ClampedAlpha);
	CloudTint = FMath::Lerp(CloudTint, Target.CloudTint, ClampedAlpha);
	CirrusCoverage = FMath::Lerp(CirrusCoverage, Target.CirrusCoverage, ClampedAlpha);
	CloudScaleMultiplier = FMath::Lerp(CloudScaleMultiplier, Target.CloudScaleMultiplier, ClampedAlpha);
	NightCloudVisibility = FMath::Lerp(NightCloudVisibility, Target.NightCloudVisibility, ClampedAlpha);
	CumulusWeight = FMath::Lerp(CumulusWeight, Target.CumulusWeight, ClampedAlpha);
	ToweringWeight = FMath::Lerp(ToweringWeight, Target.ToweringWeight, ClampedAlpha);
	MackerelWeight = FMath::Lerp(MackerelWeight, Target.MackerelWeight, ClampedAlpha);
	StratusWeight = FMath::Lerp(StratusWeight, Target.StratusWeight, ClampedAlpha);
	PaintedCloudOpacity = FMath::Lerp(PaintedCloudOpacity, Target.PaintedCloudOpacity, ClampedAlpha);
	VolumetricCloudOpacity = FMath::Lerp(VolumetricCloudOpacity, Target.VolumetricCloudOpacity, ClampedAlpha);
	CloudVariationSeed = FMath::Lerp(CloudVariationSeed, Target.CloudVariationSeed, ClampedAlpha);
	CloudShapeWarp = FMath::Lerp(CloudShapeWarp, Target.CloudShapeWarp, ClampedAlpha);
	AnvilStormWeight = FMath::Lerp(AnvilStormWeight, Target.AnvilStormWeight, ClampedAlpha);
	LenticularWeight = FMath::Lerp(LenticularWeight, Target.LenticularWeight, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		CloudType = Target.CloudType;
	}
}

void FJWeatherFogFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherFogFragment& Target = static_cast<const FJWeatherFogFragment&>(Other);

	FogDensity = FMath::Lerp(FogDensity, Target.FogDensity, ClampedAlpha);
	FogHeightFalloff = FMath::Lerp(FogHeightFalloff, Target.FogHeightFalloff, ClampedAlpha);
	StartDistance = FMath::Lerp(StartDistance, Target.StartDistance, ClampedAlpha);
	EndDistance = FMath::Lerp(EndDistance, Target.EndDistance, ClampedAlpha);
	FogInscatteringColor = FMath::Lerp(FogInscatteringColor, Target.FogInscatteringColor, ClampedAlpha);
	VolumetricFogScatteringDistribution = FMath::Lerp(VolumetricFogScatteringDistribution, Target.VolumetricFogScatteringDistribution, ClampedAlpha);
	VolumetricFogExtinctionScale = FMath::Lerp(VolumetricFogExtinctionScale, Target.VolumetricFogExtinctionScale, ClampedAlpha);
	SkyLightInscatteringStrength = FMath::Lerp(SkyLightInscatteringStrength, Target.SkyLightInscatteringStrength, ClampedAlpha);
}

void FJWeatherPrecipitationFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherPrecipitationFragment& Target = static_cast<const FJWeatherPrecipitationFragment&>(Other);

	RainIntensity = FMath::Lerp(RainIntensity, Target.RainIntensity, ClampedAlpha);
	SnowIntensity = FMath::Lerp(SnowIntensity, Target.SnowIntensity, ClampedAlpha);
	DustIntensity = FMath::Lerp(DustIntensity, Target.DustIntensity, ClampedAlpha);
	ParticleSizeMultiplier = FMath::Lerp(ParticleSizeMultiplier, Target.ParticleSizeMultiplier, ClampedAlpha);
	FallSpeedMultiplier = FMath::Lerp(FallSpeedMultiplier, Target.FallSpeedMultiplier, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		PrecipitationTypeTag = Target.PrecipitationTypeTag;
		NiagaraSystemOverride = Target.NiagaraSystemOverride;
	}
}

void FJWeatherPrecipitationFragment::OverlayWith(const FJWeatherFragment& Other, float Weight)
{
	const float ClampedWeight = FMath::Clamp(Weight, 0.0f, 1.0f);
	const FJWeatherPrecipitationFragment& Target = static_cast<const FJWeatherPrecipitationFragment&>(Other);

	RainIntensity = FMath::Lerp(RainIntensity, Target.RainIntensity, ClampedWeight);
	SnowIntensity = FMath::Lerp(SnowIntensity, Target.SnowIntensity, ClampedWeight);
	DustIntensity = FMath::Lerp(DustIntensity, Target.DustIntensity, ClampedWeight);
	ParticleSizeMultiplier = FMath::Lerp(ParticleSizeMultiplier, Target.ParticleSizeMultiplier, ClampedWeight);
	FallSpeedMultiplier = FMath::Lerp(FallSpeedMultiplier, Target.FallSpeedMultiplier, ClampedWeight);

	if (ClampedWeight >= 0.5f)
	{
		if (Target.PrecipitationTypeTag.IsValid())
		{
			PrecipitationTypeTag = Target.PrecipitationTypeTag;
		}
		if (!Target.NiagaraSystemOverride.IsNull())
		{
			NiagaraSystemOverride = Target.NiagaraSystemOverride;
		}
	}
}

FVector FJWeatherWindFragment::GetWindDirectionVector() const
{
	const float Radians = FMath::DegreesToRadians(WindDirectionDegrees);
	return FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0.0f).GetSafeNormal();
}

void FJWeatherWindFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherWindFragment& Target = static_cast<const FJWeatherWindFragment&>(Other);

	// Shortest-arc circular interpolation normalized to [0, 360)
	const float DeltaAngle = FMath::FindDeltaAngleDegrees(WindDirectionDegrees, Target.WindDirectionDegrees);
	float BlendedAngle = FMath::Fmod(WindDirectionDegrees + DeltaAngle * ClampedAlpha, 360.0f);
	if (BlendedAngle < 0.0f)
	{
		BlendedAngle += 360.0f;
	}
	if (BlendedAngle >= 360.0f)
	{
		BlendedAngle = 0.0f;
	}
	WindDirectionDegrees = BlendedAngle;

	WindSpeed = FMath::Lerp(WindSpeed, Target.WindSpeed, ClampedAlpha);
	GustStrength = FMath::Lerp(GustStrength, Target.GustStrength, ClampedAlpha);
	GustFrequency = FMath::Lerp(GustFrequency, Target.GustFrequency, ClampedAlpha);
	Turbulence = FMath::Lerp(Turbulence, Target.Turbulence, ClampedAlpha);
}

void FJWeatherSurfaceFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherSurfaceFragment& Target = static_cast<const FJWeatherSurfaceFragment&>(Other);

	TargetWetness = FMath::Lerp(TargetWetness, Target.TargetWetness, ClampedAlpha);
	WetnessAccumulationRate = FMath::Lerp(WetnessAccumulationRate, Target.WetnessAccumulationRate, ClampedAlpha);
	WetnessDryingRate = FMath::Lerp(WetnessDryingRate, Target.WetnessDryingRate, ClampedAlpha);
	TargetSnowAccumulation = FMath::Lerp(TargetSnowAccumulation, Target.TargetSnowAccumulation, ClampedAlpha);
	SnowAccumulationRate = FMath::Lerp(SnowAccumulationRate, Target.SnowAccumulationRate, ClampedAlpha);
	SnowMeltRate = FMath::Lerp(SnowMeltRate, Target.SnowMeltRate, ClampedAlpha);
	TemperatureCelsius = FMath::Lerp(TemperatureCelsius, Target.TemperatureCelsius, ClampedAlpha);
	Humidity = FMath::Lerp(Humidity, Target.Humidity, ClampedAlpha);
	PuddleRippleMultiplier = FMath::Lerp(PuddleRippleMultiplier, Target.PuddleRippleMultiplier, ClampedAlpha);
}

void FJWeatherAudioFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherAudioFragment& Target = static_cast<const FJWeatherAudioFragment&>(Other);

	AmbientVolumeMultiplier = FMath::Lerp(AmbientVolumeMultiplier, Target.AmbientVolumeMultiplier, ClampedAlpha);
	IndoorLowPassCutoffHz = FMath::Lerp(IndoorLowPassCutoffHz, Target.IndoorLowPassCutoffHz, ClampedAlpha);
	MinThunderDelaySeconds = FMath::Lerp(MinThunderDelaySeconds, Target.MinThunderDelaySeconds, ClampedAlpha);
	MaxThunderDelaySeconds = FMath::Lerp(MaxThunderDelaySeconds, Target.MaxThunderDelaySeconds, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		RainLoopSound = Target.RainLoopSound;
		WindLoopSound = Target.WindLoopSound;
		ThunderSound = Target.ThunderSound;
	}
}

void FJWeatherAudioFragment::OverlayWith(const FJWeatherFragment& Other, float Weight)
{
	const float ClampedWeight = FMath::Clamp(Weight, 0.0f, 1.0f);
	const FJWeatherAudioFragment& Target = static_cast<const FJWeatherAudioFragment&>(Other);

	AmbientVolumeMultiplier = FMath::Lerp(AmbientVolumeMultiplier, Target.AmbientVolumeMultiplier, ClampedWeight);
	IndoorLowPassCutoffHz = FMath::Lerp(IndoorLowPassCutoffHz, Target.IndoorLowPassCutoffHz, ClampedWeight);
	MinThunderDelaySeconds = FMath::Lerp(MinThunderDelaySeconds, Target.MinThunderDelaySeconds, ClampedWeight);
	MaxThunderDelaySeconds = FMath::Lerp(MaxThunderDelaySeconds, Target.MaxThunderDelaySeconds, ClampedWeight);

	if (ClampedWeight >= 0.5f)
	{
		if (!Target.RainLoopSound.IsNull())
		{
			RainLoopSound = Target.RainLoopSound;
		}
		if (!Target.WindLoopSound.IsNull())
		{
			WindLoopSound = Target.WindLoopSound;
		}
		if (!Target.ThunderSound.IsNull())
		{
			ThunderSound = Target.ThunderSound;
		}
	}
}

void FJWeatherLightningFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherLightningFragment& Target = static_cast<const FJWeatherLightningFragment&>(Other);

	StrikesPerMinute = FMath::Lerp(StrikesPerMinute, Target.StrikesPerMinute, ClampedAlpha);
	FlashIntensity = FMath::Lerp(FlashIntensity, Target.FlashIntensity, ClampedAlpha);
	FlashColor = FMath::Lerp(FlashColor, Target.FlashColor, ClampedAlpha);
	MinStrikeRadiusCm = FMath::Lerp(MinStrikeRadiusCm, Target.MinStrikeRadiusCm, ClampedAlpha);
	MaxStrikeRadiusCm = FMath::Lerp(MaxStrikeRadiusCm, Target.MaxStrikeRadiusCm, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		bEnabled = Target.bEnabled;
		bTriggerGameplayEvents = Target.bTriggerGameplayEvents;
	}
}

void FJWeatherStylizedFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherStylizedFragment& Target = static_cast<const FJWeatherStylizedFragment&>(Other);

	StylizedBlend = FMath::Lerp(StylizedBlend, Target.StylizedBlend, ClampedAlpha);
	ZenithColor = FMath::Lerp(ZenithColor, Target.ZenithColor, ClampedAlpha);
	HorizonColor = FMath::Lerp(HorizonColor, Target.HorizonColor, ClampedAlpha);
	NadirColor = FMath::Lerp(NadirColor, Target.NadirColor, ClampedAlpha);
	HorizonExponent = FMath::Lerp(HorizonExponent, Target.HorizonExponent, ClampedAlpha);
	SunDiscSize = FMath::Lerp(SunDiscSize, Target.SunDiscSize, ClampedAlpha);
	SunDiscSharpness = FMath::Lerp(SunDiscSharpness, Target.SunDiscSharpness, ClampedAlpha);
	SunDiscColor = FMath::Lerp(SunDiscColor, Target.SunDiscColor, ClampedAlpha);
	CelShadingBands = FMath::Lerp(CelShadingBands, Target.CelShadingBands, ClampedAlpha);
	CloudLitColor = FMath::Lerp(CloudLitColor, Target.CloudLitColor, ClampedAlpha);
	CloudShadowColor = FMath::Lerp(CloudShadowColor, Target.CloudShadowColor, ClampedAlpha);
	CloudEdgeCrispness = FMath::Lerp(CloudEdgeCrispness, Target.CloudEdgeCrispness, ClampedAlpha);
	RimLightStrength = FMath::Lerp(RimLightStrength, Target.RimLightStrength, ClampedAlpha);
	StarfieldIntensity = FMath::Lerp(StarfieldIntensity, Target.StarfieldIntensity, ClampedAlpha);
	MilkyWayIntensity = FMath::Lerp(MilkyWayIntensity, Target.MilkyWayIntensity, ClampedAlpha);
	SkyboxBlend = FMath::Lerp(SkyboxBlend, Target.SkyboxBlend, ClampedAlpha);
	SkyboxExposure = FMath::Lerp(SkyboxExposure, Target.SkyboxExposure, ClampedAlpha);
	SkyboxRotationDegrees = FMath::Lerp(SkyboxRotationDegrees, Target.SkyboxRotationDegrees, ClampedAlpha);

	if (ClampedAlpha >= 0.5f)
	{
		OptionalSkyboxTexture = Target.OptionalSkyboxTexture;
	}
}

void FJWeatherStylizedFragment::OverlayWith(const FJWeatherFragment& Other, float Weight)
{
	const float ClampedWeight = FMath::Clamp(Weight, 0.0f, 1.0f);
	const FJWeatherStylizedFragment& Target = static_cast<const FJWeatherStylizedFragment&>(Other);

	StylizedBlend = FMath::Lerp(StylizedBlend, Target.StylizedBlend, ClampedWeight);
	ZenithColor = FMath::Lerp(ZenithColor, Target.ZenithColor, ClampedWeight);
	HorizonColor = FMath::Lerp(HorizonColor, Target.HorizonColor, ClampedWeight);
	NadirColor = FMath::Lerp(NadirColor, Target.NadirColor, ClampedWeight);
	HorizonExponent = FMath::Lerp(HorizonExponent, Target.HorizonExponent, ClampedWeight);
	SunDiscSize = FMath::Lerp(SunDiscSize, Target.SunDiscSize, ClampedWeight);
	SunDiscSharpness = FMath::Lerp(SunDiscSharpness, Target.SunDiscSharpness, ClampedWeight);
	SunDiscColor = FMath::Lerp(SunDiscColor, Target.SunDiscColor, ClampedWeight);
	CelShadingBands = FMath::Lerp(CelShadingBands, Target.CelShadingBands, ClampedWeight);
	CloudLitColor = FMath::Lerp(CloudLitColor, Target.CloudLitColor, ClampedWeight);
	CloudShadowColor = FMath::Lerp(CloudShadowColor, Target.CloudShadowColor, ClampedWeight);
	CloudEdgeCrispness = FMath::Lerp(CloudEdgeCrispness, Target.CloudEdgeCrispness, ClampedWeight);
	RimLightStrength = FMath::Lerp(RimLightStrength, Target.RimLightStrength, ClampedWeight);
	StarfieldIntensity = FMath::Lerp(StarfieldIntensity, Target.StarfieldIntensity, ClampedWeight);
	MilkyWayIntensity = FMath::Lerp(MilkyWayIntensity, Target.MilkyWayIntensity, ClampedWeight);
	SkyboxBlend = FMath::Lerp(SkyboxBlend, Target.SkyboxBlend, ClampedWeight);
	SkyboxExposure = FMath::Lerp(SkyboxExposure, Target.SkyboxExposure, ClampedWeight);
	SkyboxRotationDegrees = FMath::Lerp(SkyboxRotationDegrees, Target.SkyboxRotationDegrees, ClampedWeight);

	if (ClampedWeight >= 0.5f && !Target.OptionalSkyboxTexture.IsNull())
	{
		OptionalSkyboxTexture = Target.OptionalSkyboxTexture;
	}
}
