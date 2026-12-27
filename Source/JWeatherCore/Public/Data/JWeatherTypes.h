// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "JWeatherTypes.generated.h"

UENUM(BlueprintType)
enum class EJWeatherBlendMode : uint8
{
	Override,
	Additive,
	Multiply
};

UENUM(BlueprintType)
enum class EJWeatherCloudType : uint8
{
	Cumulus,
	ToweringCumulonimbus,
	AltocumulusMackerel,
	CirrusWisps,
	StratusOvercast
};

UENUM(BlueprintType)
enum class EJWeatherShelterChannel : uint8
{
	Any,
	Precipitation,
	Wetness,
	Audio
};

/**
 * 7 independent procedural sky rendering styles.
 */
UENUM(BlueprintType)
enum class EJWeatherSkyStyle : uint8
{
	Physical   = 0 UMETA(DisplayName = "Physical"),
	Anime      = 1 UMETA(DisplayName = "Anime"),
	Toon       = 2 UMETA(DisplayName = "Toon"),
	CelSky     = 3 UMETA(DisplayName = "Cel Sky"),
	Gradient   = 4 UMETA(DisplayName = "Gradient"),
	Fantasy    = 5 UMETA(DisplayName = "Fantasy"),
	Minimalist = 6 UMETA(DisplayName = "Minimalist")
};

/**
 * 14 distinct procedural cloud shape profiles, independently selectable per cloud layer.
 */
UENUM(BlueprintType)
enum class EJWeatherCloudShape : uint8
{
	Cotton          = 0  UMETA(DisplayName = "Cotton"),
	Bubble          = 1  UMETA(DisplayName = "Bubble"),
	ClassicCumulus  = 2  UMETA(DisplayName = "Classic Cumulus"),
	ToweringCumulus = 3  UMETA(DisplayName = "Towering Cumulus"),
	Cumulonimbus    = 4  UMETA(DisplayName = "Cumulonimbus"),
	Stratus         = 5  UMETA(DisplayName = "Stratus"),
	Stratocumulus   = 6  UMETA(DisplayName = "Stratocumulus"),
	Altocumulus     = 7  UMETA(DisplayName = "Altocumulus"),
	Cirrus          = 8  UMETA(DisplayName = "Cirrus"),
	Lenticular      = 9  UMETA(DisplayName = "Lenticular"),
	Ribbon          = 10 UMETA(DisplayName = "Ribbon"),
	Spiral          = 11 UMETA(DisplayName = "Spiral"),
	FloatingIslands = 12 UMETA(DisplayName = "Floating Islands"),
	CloudSea        = 13 UMETA(DisplayName = "Cloud Sea")
};

/**
 * 10 distinct procedural cloud shading styles, independently selectable per cloud layer
 * and freely composable with Outline and Rim Light parameters.
 */
UENUM(BlueprintType)
enum class EJWeatherCloudShader : uint8
{
	Realistic  = 0 UMETA(DisplayName = "Realistic"),
	Anime      = 1 UMETA(DisplayName = "Anime"),
	CelShading = 2 UMETA(DisplayName = "Cel Shading"),
	SoftToon   = 3 UMETA(DisplayName = "Soft Toon"),
	FlatToon   = 4 UMETA(DisplayName = "Flat Toon"),
	Outlined   = 5 UMETA(DisplayName = "Outlined"),
	RimLight   = 6 UMETA(DisplayName = "Rim Light"),
	Gradient   = 7 UMETA(DisplayName = "Gradient"),
	LowPoly    = 8 UMETA(DisplayName = "Low Poly"),
	Posterized = 9 UMETA(DisplayName = "Posterized")
};

/**
 * 9 distinct procedural cloud density/geometry generation methods, independently selectable per layer.
 */
UENUM(BlueprintType)
enum class EJWeatherCloudGenerationMethod : uint8
{
	Perlin              = 0 UMETA(DisplayName = "Perlin"),
	FractalNoise        = 1 UMETA(DisplayName = "Fractal Noise (fBm)"),
	WorleyVoronoi       = 2 UMETA(DisplayName = "Worley / Voronoi"),
	PerlinWorley        = 3 UMETA(DisplayName = "Perlin-Worley"),
	Metaballs           = 4 UMETA(DisplayName = "Metaballs"),
	SignedDistanceField = 5 UMETA(DisplayName = "Signed Distance Fields (SDF)"),
	MeshDisplacement    = 6 UMETA(DisplayName = "Mesh Displacement"),
	CellularAutomata    = 7 UMETA(DisplayName = "Cellular Automata"),
	VoxelVolumes        = 8 UMETA(DisplayName = "Voxel Volumes")
};

/**
 * 3 distinct procedural cloud rendering pipelines.
 */
UENUM(BlueprintType)
enum class EJWeatherCloudRenderMode : uint8
{
	Procedural2DLayers = 0 UMETA(DisplayName = "Procedural 2D Layers"),
	Stylized3D         = 1 UMETA(DisplayName = "Stylized 3D"),
	Volumetric         = 2 UMETA(DisplayName = "Volumetric")
};

USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherSurfaceSimState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Wetness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PuddleLevel = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SnowAccumulation = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FrostLevel = 0.0f;

	static FJWeatherSurfaceSimState Lerp(const FJWeatherSurfaceSimState& A, const FJWeatherSurfaceSimState& B, float Alpha)
	{
		const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
		FJWeatherSurfaceSimState Result;
		Result.Wetness = FMath::Lerp(A.Wetness, B.Wetness, ClampedAlpha);
		Result.PuddleLevel = FMath::Lerp(A.PuddleLevel, B.PuddleLevel, ClampedAlpha);
		Result.SnowAccumulation = FMath::Lerp(A.SnowAccumulation, B.SnowAccumulation, ClampedAlpha);
		Result.FrostLevel = FMath::Lerp(A.FrostLevel, B.FrostLevel, ClampedAlpha);
		return Result;
	}
};

/**
 * Time-of-day sky palette stop used for dawn, day, sunset, and night procedural sky progression.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherSkyTimeOfDayPalette
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor HorizonColor = FLinearColor(0.48f, 0.84f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor MiddleColor = FLinearColor(0.18f, 0.52f, 0.94f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor ZenithColor = FLinearColor(0.05f, 0.22f, 0.72f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor SunColor = FLinearColor(1.0f, 0.96f, 0.82f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Sky")
	FLinearColor SunGlowColor = FLinearColor(1.0f, 0.86f, 0.58f, 1.0f);

	static FJWeatherSkyTimeOfDayPalette MakeDawnDefault()
	{
		FJWeatherSkyTimeOfDayPalette P;
		P.HorizonColor = FLinearColor(1.0f, 0.62f, 0.42f, 1.0f);
		P.MiddleColor  = FLinearColor(0.62f, 0.46f, 0.72f, 1.0f);
		P.ZenithColor  = FLinearColor(0.10f, 0.16f, 0.44f, 1.0f);
		P.SunColor     = FLinearColor(1.0f, 0.88f, 0.68f, 1.0f);
		P.SunGlowColor = FLinearColor(1.0f, 0.64f, 0.40f, 1.0f);
		return P;
	}

	static FJWeatherSkyTimeOfDayPalette MakeDayDefault()
	{
		FJWeatherSkyTimeOfDayPalette P;
		P.HorizonColor = FLinearColor(0.48f, 0.84f, 1.0f, 1.0f);
		P.MiddleColor  = FLinearColor(0.18f, 0.52f, 0.94f, 1.0f);
		P.ZenithColor  = FLinearColor(0.05f, 0.22f, 0.72f, 1.0f);
		P.SunColor     = FLinearColor(1.0f, 0.96f, 0.82f, 1.0f);
		P.SunGlowColor = FLinearColor(1.0f, 0.86f, 0.58f, 1.0f);
		return P;
	}

	static FJWeatherSkyTimeOfDayPalette MakeSunsetDefault()
	{
		FJWeatherSkyTimeOfDayPalette P;
		P.HorizonColor = FLinearColor(1.0f, 0.44f, 0.18f, 1.0f);
		P.MiddleColor  = FLinearColor(0.76f, 0.32f, 0.46f, 1.0f);
		P.ZenithColor  = FLinearColor(0.11f, 0.12f, 0.38f, 1.0f);
		P.SunColor     = FLinearColor(1.0f, 0.78f, 0.42f, 1.0f);
		P.SunGlowColor = FLinearColor(1.0f, 0.50f, 0.22f, 1.0f);
		return P;
	}

	static FJWeatherSkyTimeOfDayPalette MakeNightDefault()
	{
		FJWeatherSkyTimeOfDayPalette P;
		P.HorizonColor = FLinearColor(0.055f, 0.105f, 0.26f, 1.0f);
		P.MiddleColor  = FLinearColor(0.022f, 0.045f, 0.15f, 1.0f);
		P.ZenithColor  = FLinearColor(0.008f, 0.016f, 0.075f, 1.0f);
		P.SunColor     = FLinearColor(0.76f, 0.84f, 1.0f, 1.0f);
		P.SunGlowColor = FLinearColor(0.35f, 0.50f, 0.82f, 1.0f);
		return P;
	}

	void BlendWith(const FJWeatherSkyTimeOfDayPalette& Other, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.0f, 1.0f);
		HorizonColor = FMath::Lerp(HorizonColor, Other.HorizonColor, A);
		MiddleColor  = FMath::Lerp(MiddleColor, Other.MiddleColor, A);
		ZenithColor  = FMath::Lerp(ZenithColor, Other.ZenithColor, A);
		SunColor     = FMath::Lerp(SunColor, Other.SunColor, A);
		SunGlowColor = FMath::Lerp(SunGlowColor, Other.SunGlowColor, A);
	}
};

/**
 * Orthogonal per-layer cloud shape & generation parameters.
 * Mutating shading parameters never modifies this struct.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCloudLayerShapeSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape")
	EJWeatherCloudShape Shape = EJWeatherCloudShape::ClassicCumulus;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape")
	EJWeatherCloudGenerationMethod GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "1000.0"))
	float Seed = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Coverage = 0.48f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "1", ClampMax = "32"))
	int32 PuffCount = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.15", ClampMax = "5.0"))
	float Size = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Roundness = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.2", ClampMax = "5.0"))
	float Stretch = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float VerticalGrowth = 0.60f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BaseFlatness = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EdgeErosion = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.2", ClampMax = "20.0"))
	float AltitudeKm = 2.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shape", meta = (ClampMin = "0.1", ClampMax = "8.0"))
	float SeparationKm = 1.4f;

	void BlendWith(const FJWeatherCloudLayerShapeSettings& Other, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.0f, 1.0f);
		Seed           = FMath::Lerp(Seed, Other.Seed, A);
		Coverage       = FMath::Lerp(Coverage, Other.Coverage, A);
		PuffCount      = FMath::Clamp(FMath::RoundToInt(FMath::Lerp(static_cast<float>(PuffCount), static_cast<float>(Other.PuffCount), A)), 1, 32);
		Size           = FMath::Lerp(Size, Other.Size, A);
		Roundness      = FMath::Lerp(Roundness, Other.Roundness, A);
		Stretch        = FMath::Lerp(Stretch, Other.Stretch, A);
		VerticalGrowth = FMath::Lerp(VerticalGrowth, Other.VerticalGrowth, A);
		BaseFlatness   = FMath::Lerp(BaseFlatness, Other.BaseFlatness, A);
		EdgeErosion    = FMath::Lerp(EdgeErosion, Other.EdgeErosion, A);
		AltitudeKm     = FMath::Lerp(AltitudeKm, Other.AltitudeKm, A);
		SeparationKm   = FMath::Lerp(SeparationKm, Other.SeparationKm, A);
		if (A >= 0.5f)
		{
			Shape = Other.Shape;
			GenerationMethod = Other.GenerationMethod;
		}
	}
};

/**
 * Orthogonal per-layer cloud shading & composable Rim/Outline parameters.
 * Mutating shape parameters never modifies this struct.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCloudLayerShadingSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	EJWeatherCloudShader Shader = EJWeatherCloudShader::Anime;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	FLinearColor HighlightColor = FLinearColor(1.0f, 0.99f, 0.95f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	FLinearColor MidtoneColor = FLinearColor(0.76f, 0.85f, 0.96f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	FLinearColor ShadowColor = FLinearColor(0.32f, 0.44f, 0.72f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "1", ClampMax = "12"))
	int32 Bands = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Softness = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OutlineWidth = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	FLinearColor OutlineColor = FLinearColor(0.14f, 0.20f, 0.36f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float RimIntensity = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float RimWidth = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading")
	FLinearColor RimColor = FLinearColor(1.0f, 0.95f, 0.82f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Opacity = 0.96f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Shading", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SelfShadowStrength = 0.78f;

	void BlendWith(const FJWeatherCloudLayerShadingSettings& Other, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.0f, 1.0f);
		HighlightColor     = FMath::Lerp(HighlightColor, Other.HighlightColor, A);
		MidtoneColor       = FMath::Lerp(MidtoneColor, Other.MidtoneColor, A);
		ShadowColor        = FMath::Lerp(ShadowColor, Other.ShadowColor, A);
		Bands              = FMath::Clamp(FMath::RoundToInt(FMath::Lerp(static_cast<float>(Bands), static_cast<float>(Other.Bands), A)), 1, 12);
		Softness           = FMath::Lerp(Softness, Other.Softness, A);
		OutlineWidth       = FMath::Lerp(OutlineWidth, Other.OutlineWidth, A);
		OutlineColor       = FMath::Lerp(OutlineColor, Other.OutlineColor, A);
		RimIntensity       = FMath::Lerp(RimIntensity, Other.RimIntensity, A);
		RimWidth           = FMath::Lerp(RimWidth, Other.RimWidth, A);
		RimColor           = FMath::Lerp(RimColor, Other.RimColor, A);
		Opacity            = FMath::Lerp(Opacity, Other.Opacity, A);
		SelfShadowStrength = FMath::Lerp(SelfShadowStrength, Other.SelfShadowStrength, A);
		if (A >= 0.5f)
		{
			Shader = Other.Shader;
		}
	}
};

/**
 * Orthogonal per-layer cloud motion, wind, evolution, growth, dissipation, turbulence, and deformation controls.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCloudLayerMotionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "50.0"))
	float WindSpeed = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float WindDirectionDegrees = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float Evolution = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float Growth = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float Dissipation = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Turbulence = 0.30f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer|Motion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Deformation = 0.35f;

	void BlendWith(const FJWeatherCloudLayerMotionSettings& Other, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.0f, 1.0f);
		WindSpeed = FMath::Lerp(WindSpeed, Other.WindSpeed, A);

		const float DeltaAngle = FMath::FindDeltaAngleDegrees(WindDirectionDegrees, Other.WindDirectionDegrees);
		float BlendedAngle = FMath::Fmod(WindDirectionDegrees + DeltaAngle * A, 360.0f);
		if (BlendedAngle < 0.0f)
		{
			BlendedAngle += 360.0f;
		}
		if (BlendedAngle >= 360.0f)
		{
			BlendedAngle = 0.0f;
		}
		WindDirectionDegrees = BlendedAngle;

		Evolution   = FMath::Lerp(Evolution, Other.Evolution, A);
		Growth      = FMath::Lerp(Growth, Other.Growth, A);
		Dissipation = FMath::Lerp(Dissipation, Other.Dissipation, A);
		Turbulence  = FMath::Lerp(Turbulence, Other.Turbulence, A);
		Deformation = FMath::Lerp(Deformation, Other.Deformation, A);
	}
};

/**
 * Complete independent cloud layer configuration supporting free mixing of Shape, Shader, Generation, and Motion.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherCloudLayerConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer")
	FName LayerName = TEXT("Cloud Layer");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer")
	FJWeatherCloudLayerShapeSettings Shape;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer")
	FJWeatherCloudLayerShadingSettings Shading;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Cloud Layer")
	FJWeatherCloudLayerMotionSettings Motion;

	/** Switches only Shape.Shape while preserving all Shading, Generation, and Motion settings. */
	void SetShapePreservingShading(EJWeatherCloudShape NewShape)
	{
		Shape.Shape = NewShape;
	}

	/** Switches only Shading.Shader while preserving all Shape, Generation, and Motion settings. */
	void SetShaderPreservingShape(EJWeatherCloudShader NewShader)
	{
		Shading.Shader = NewShader;
	}

	/** Switches only Shape.GenerationMethod while preserving Shape, Shading, and Motion settings. */
	void SetGenerationMethodPreservingAll(EJWeatherCloudGenerationMethod NewMethod)
	{
		Shape.GenerationMethod = NewMethod;
	}

	void BlendWith(const FJWeatherCloudLayerConfig& Other, float Alpha)
	{
		const float A = FMath::Clamp(Alpha, 0.0f, 1.0f);
		Shape.BlendWith(Other.Shape, A);
		Shading.BlendWith(Other.Shading, A);
		Motion.BlendWith(Other.Motion, A);
		if (A >= 0.5f)
		{
			LayerName = Other.LayerName;
			bEnabled = Other.bEnabled;
		}
	}
};
