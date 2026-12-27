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

EJWeatherSkyStyle FJWeatherStylizedFragment::ResolveEffectiveSkyStyle() const
{
	if (SkyStyle != EJWeatherSkyStyle::Physical)
	{
		return SkyStyle;
	}
	if (!bUseProceduralCloudLayers && StylizedBlend >= 0.5f)
	{
		return (CelShadingBands >= 2.0f) ? EJWeatherSkyStyle::Toon : EJWeatherSkyStyle::Anime;
	}
	return EJWeatherSkyStyle::Physical;
}

bool FJWeatherStylizedFragment::HasActiveProceduralCloudLayers() const
{
	if (bUseProceduralCloudLayers)
	{
		for (const FJWeatherCloudLayerConfig& Layer : CloudLayers)
		{
			if (Layer.bEnabled && Layer.Shading.Opacity > KINDA_SMALL_NUMBER)
			{
				return true;
			}
		}
		return CloudLayers.Num() > 0;
	}
	return StylizedBlend >= 0.5f;
}

bool FJWeatherStylizedFragment::IsAnyStylizedSkyOrCloudActive() const
{
	return ResolveEffectiveSkyStyle() != EJWeatherSkyStyle::Physical
		|| HasActiveProceduralCloudLayers()
		|| StylizedBlend >= 0.5f;
}

void FJWeatherStylizedFragment::SetSkyStylePreservingClouds(EJWeatherSkyStyle NewStyle)
{
	SkyStyle = NewStyle;
	// Keep StylizedBlend coherent without overwriting any cloud layer settings.
	if (NewStyle != EJWeatherSkyStyle::Physical)
	{
		StylizedBlend = FMath::Max(StylizedBlend, 1.0f);
	}
	else if (!bUseProceduralCloudLayers)
	{
		StylizedBlend = 0.0f;
	}
}

void FJWeatherStylizedFragment::EnsureDefaultCloudLayers(int32 MinCount)
{
	const int32 TargetCount = FMath::Clamp(MinCount, 1, 8);
	while (CloudLayers.Num() < TargetCount)
	{
		FJWeatherCloudLayerConfig Layer;
		const int32 Idx = CloudLayers.Num();
		Layer.LayerName = FName(*FString::Printf(TEXT("Cloud Layer %d"), Idx + 1));
		Layer.bEnabled = true;
		Layer.Shape.Seed = 7.0f + Idx * 19.0f;
		Layer.Shape.AltitudeKm = 2.2f + Idx * 2.4f;
		Layer.Shape.SeparationKm = 1.4f;
		Layer.Shape.Shape = (Idx == 0) ? EJWeatherCloudShape::ClassicCumulus : EJWeatherCloudShape::Cirrus;
		Layer.Shape.GenerationMethod = (Idx == 0) ? EJWeatherCloudGenerationMethod::PerlinWorley : EJWeatherCloudGenerationMethod::FractalNoise;
		Layer.Shading.Shader = EJWeatherCloudShader::Anime;
		Layer.Shading.HighlightColor = CloudLitColor;
		Layer.Shading.ShadowColor = CloudShadowColor;
		Layer.Shading.MidtoneColor = FMath::Lerp(CloudShadowColor, CloudLitColor, 0.58f);
		Layer.Shading.RimIntensity = RimLightStrength;
		CloudLayers.Add(MoveTemp(Layer));
	}
}

void FJWeatherStylizedFragment::ResolveEffectiveCloudLayers(
	TArray<FJWeatherCloudLayerConfig>& OutLayers,
	const FJWeatherCloudFragment* OptionalCloudFrag) const
{
	OutLayers.Reset();

	if (bUseProceduralCloudLayers)
	{
		for (const FJWeatherCloudLayerConfig& Layer : CloudLayers)
		{
			if (Layer.bEnabled)
			{
				OutLayers.Add(Layer);
			}
		}
		return;
	}

	// Legacy StylizedBlend >= 0.5 fallback: synthesize a clean 100% procedural layer from legacy fields.
	if (StylizedBlend >= 0.5f)
	{
		FJWeatherCloudLayerConfig LegacyLayer;
		LegacyLayer.LayerName = TEXT("Legacy Stylized Layer");
		LegacyLayer.bEnabled = true;
		LegacyLayer.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
		LegacyLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
		if (OptionalCloudFrag)
		{
			LegacyLayer.Shape.Coverage = FMath::Clamp(OptionalCloudFrag->Coverage, 0.0f, 1.0f);
			LegacyLayer.Shape.Seed = OptionalCloudFrag->CloudVariationSeed;
			LegacyLayer.Shape.AltitudeKm = FMath::Max(0.5f, OptionalCloudFrag->AltitudeKm);
			LegacyLayer.Shape.SeparationKm = FMath::Clamp(OptionalCloudFrag->LayerHeightKm * 0.45f, 0.5f, 5.0f);
			LegacyLayer.Shape.Size = FMath::Clamp(OptionalCloudFrag->CloudScaleMultiplier, 0.25f, 4.0f);
			LegacyLayer.Motion.WindSpeed = FMath::Max(0.0f, OptionalCloudFrag->WindDriftSpeed);
			LegacyLayer.Motion.Deformation = FMath::Clamp(OptionalCloudFrag->CloudShapeWarp, 0.0f, 1.0f);
			if (OptionalCloudFrag->CloudType == EJWeatherCloudType::ToweringCumulonimbus || OptionalCloudFrag->AnvilStormWeight > 0.5f)
			{
				LegacyLayer.Shape.Shape = EJWeatherCloudShape::Cumulonimbus;
			}
			else if (OptionalCloudFrag->CloudType == EJWeatherCloudType::AltocumulusMackerel)
			{
				LegacyLayer.Shape.Shape = EJWeatherCloudShape::Altocumulus;
			}
			else if (OptionalCloudFrag->CloudType == EJWeatherCloudType::CirrusWisps)
			{
				LegacyLayer.Shape.Shape = EJWeatherCloudShape::Cirrus;
			}
			else if (OptionalCloudFrag->CloudType == EJWeatherCloudType::StratusOvercast)
			{
				LegacyLayer.Shape.Shape = EJWeatherCloudShape::Stratus;
			}
		}

		LegacyLayer.Shading.Shader = (CelShadingBands >= 2.0f) ? EJWeatherCloudShader::CelShading : EJWeatherCloudShader::Anime;
		LegacyLayer.Shading.HighlightColor = CloudLitColor;
		LegacyLayer.Shading.ShadowColor = CloudShadowColor;
		LegacyLayer.Shading.MidtoneColor = FMath::Lerp(CloudShadowColor, CloudLitColor, 0.55f);
		LegacyLayer.Shading.Bands = FMath::Clamp(FMath::RoundToInt(FMath::Max(CelShadingBands, 3.0f)), 2, 12);
		LegacyLayer.Shading.Softness = FMath::Clamp(1.0f - CloudEdgeCrispness, 0.05f, 0.9f);
		LegacyLayer.Shading.RimIntensity = FMath::Clamp(RimLightStrength, 0.0f, 3.0f);
		LegacyLayer.Shading.RimColor = SunDiscColor;
		LegacyLayer.Shading.Opacity = (OptionalCloudFrag && OptionalCloudFrag->PaintedCloudOpacity > 0.01f)
			? FMath::Clamp(OptionalCloudFrag->PaintedCloudOpacity, 0.0f, 1.0f)
			: 0.95f;
		OutLayers.Add(MoveTemp(LegacyLayer));
	}
}

namespace JWeatherFragmentInternal
{
	static void BlendCloudLayerArrays(
		TArray<FJWeatherCloudLayerConfig>& Dest,
		const TArray<FJWeatherCloudLayerConfig>& Target,
		float Alpha,
		bool bIsOverlay)
	{
		if (bIsOverlay && Target.IsEmpty())
		{
			return;
		}

		const int32 MaxCount = FMath::Max(Dest.Num(), Target.Num());
		if (MaxCount == 0)
		{
			return;
		}

		TArray<FJWeatherCloudLayerConfig> Result;
		Result.Reserve(MaxCount);

		for (int32 i = 0; i < MaxCount; ++i)
		{
			const bool bHasA = Dest.IsValidIndex(i);
			const bool bHasB = Target.IsValidIndex(i);
			if (bHasA && bHasB)
			{
				FJWeatherCloudLayerConfig Blended = Dest[i];
				Blended.BlendWith(Target[i], Alpha);
				Result.Add(MoveTemp(Blended));
			}
			else if (bHasA)
			{
				FJWeatherCloudLayerConfig Fading = Dest[i];
				if (!bIsOverlay)
				{
					Fading.Shading.Opacity = FMath::Lerp(Fading.Shading.Opacity, 0.0f, Alpha);
					if (Alpha >= 1.0f - KINDA_SMALL_NUMBER)
					{
						continue;
					}
				}
				Result.Add(MoveTemp(Fading));
			}
			else if (bHasB)
			{
				FJWeatherCloudLayerConfig Incoming = Target[i];
				Incoming.Shading.Opacity = FMath::Lerp(0.0f, Incoming.Shading.Opacity, Alpha);
				Result.Add(MoveTemp(Incoming));
			}
		}

		Dest = MoveTemp(Result);
	}
}

void FJWeatherStylizedFragment::BlendWith(const FJWeatherFragment& Other, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	const FJWeatherStylizedFragment& Target = static_cast<const FJWeatherStylizedFragment&>(Other);

	StylizedBlend = FMath::Lerp(StylizedBlend, Target.StylizedBlend, ClampedAlpha);
	ZenithColor = FMath::Lerp(ZenithColor, Target.ZenithColor, ClampedAlpha);
	MiddleColor = FMath::Lerp(MiddleColor, Target.MiddleColor, ClampedAlpha);
	HorizonColor = FMath::Lerp(HorizonColor, Target.HorizonColor, ClampedAlpha);
	NadirColor = FMath::Lerp(NadirColor, Target.NadirColor, ClampedAlpha);
	GradientPositions = FMath::Lerp(GradientPositions, Target.GradientPositions, ClampedAlpha);
	GradientSoftness = FMath::Lerp(GradientSoftness, Target.GradientSoftness, ClampedAlpha);
	HorizonExponent = FMath::Lerp(HorizonExponent, Target.HorizonExponent, ClampedAlpha);
	SkyBandCount = FMath::Lerp(SkyBandCount, Target.SkyBandCount, ClampedAlpha);
	SkyBandSoftness = FMath::Lerp(SkyBandSoftness, Target.SkyBandSoftness, ClampedAlpha);
	SunDisc = FMath::Lerp(SunDisc, Target.SunDisc, ClampedAlpha);
	SunDiscSize = FMath::Lerp(SunDiscSize, Target.SunDiscSize, ClampedAlpha);
	SunDiscSharpness = FMath::Lerp(SunDiscSharpness, Target.SunDiscSharpness, ClampedAlpha);
	SunDiscColor = FMath::Lerp(SunDiscColor, Target.SunDiscColor, ClampedAlpha);
	SunHalo = FMath::Lerp(SunHalo, Target.SunHalo, ClampedAlpha);
	SunGlow = FMath::Lerp(SunGlow, Target.SunGlow, ClampedAlpha);
	SunGlowColor = FMath::Lerp(SunGlowColor, Target.SunGlowColor, ClampedAlpha);
	DawnPalette.BlendWith(Target.DawnPalette, ClampedAlpha);
	DayPalette.BlendWith(Target.DayPalette, ClampedAlpha);
	SunsetPalette.BlendWith(Target.SunsetPalette, ClampedAlpha);
	NightPalette.BlendWith(Target.NightPalette, ClampedAlpha);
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

	JWeatherFragmentInternal::BlendCloudLayerArrays(CloudLayers, Target.CloudLayers, ClampedAlpha, false);

	if (ClampedAlpha >= 0.5f)
	{
		SkyStyle = Target.SkyStyle;
		bUseTimeOfDayPalettes = Target.bUseTimeOfDayPalettes;
		bUseProceduralCloudLayers = Target.bUseProceduralCloudLayers;
		CloudRenderMode = Target.CloudRenderMode;
		OptionalSkyboxTexture = Target.OptionalSkyboxTexture;
	}
}

void FJWeatherStylizedFragment::OverlayWith(const FJWeatherFragment& Other, float Weight)
{
	const float ClampedWeight = FMath::Clamp(Weight, 0.0f, 1.0f);
	const FJWeatherStylizedFragment& Target = static_cast<const FJWeatherStylizedFragment&>(Other);

	StylizedBlend = FMath::Lerp(StylizedBlend, Target.StylizedBlend, ClampedWeight);
	ZenithColor = FMath::Lerp(ZenithColor, Target.ZenithColor, ClampedWeight);
	MiddleColor = FMath::Lerp(MiddleColor, Target.MiddleColor, ClampedWeight);
	HorizonColor = FMath::Lerp(HorizonColor, Target.HorizonColor, ClampedWeight);
	NadirColor = FMath::Lerp(NadirColor, Target.NadirColor, ClampedWeight);
	GradientPositions = FMath::Lerp(GradientPositions, Target.GradientPositions, ClampedWeight);
	GradientSoftness = FMath::Lerp(GradientSoftness, Target.GradientSoftness, ClampedWeight);
	HorizonExponent = FMath::Lerp(HorizonExponent, Target.HorizonExponent, ClampedWeight);
	SkyBandCount = FMath::Lerp(SkyBandCount, Target.SkyBandCount, ClampedWeight);
	SkyBandSoftness = FMath::Lerp(SkyBandSoftness, Target.SkyBandSoftness, ClampedWeight);
	SunDisc = FMath::Lerp(SunDisc, Target.SunDisc, ClampedWeight);
	SunDiscSize = FMath::Lerp(SunDiscSize, Target.SunDiscSize, ClampedWeight);
	SunDiscSharpness = FMath::Lerp(SunDiscSharpness, Target.SunDiscSharpness, ClampedWeight);
	SunDiscColor = FMath::Lerp(SunDiscColor, Target.SunDiscColor, ClampedWeight);
	SunHalo = FMath::Lerp(SunHalo, Target.SunHalo, ClampedWeight);
	SunGlow = FMath::Lerp(SunGlow, Target.SunGlow, ClampedWeight);
	SunGlowColor = FMath::Lerp(SunGlowColor, Target.SunGlowColor, ClampedWeight);
	DawnPalette.BlendWith(Target.DawnPalette, ClampedWeight);
	DayPalette.BlendWith(Target.DayPalette, ClampedWeight);
	SunsetPalette.BlendWith(Target.SunsetPalette, ClampedWeight);
	NightPalette.BlendWith(Target.NightPalette, ClampedWeight);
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

	JWeatherFragmentInternal::BlendCloudLayerArrays(CloudLayers, Target.CloudLayers, ClampedWeight, true);

	if (ClampedWeight >= 0.5f)
	{
		if (Target.SkyStyle != EJWeatherSkyStyle::Physical)
		{
			SkyStyle = Target.SkyStyle;
		}
		if (Target.bUseProceduralCloudLayers)
		{
			bUseProceduralCloudLayers = true;
			CloudRenderMode = Target.CloudRenderMode;
		}
		if (!Target.OptionalSkyboxTexture.IsNull())
		{
			OptionalSkyboxTexture = Target.OptionalSkyboxTexture;
		}
	}
}
