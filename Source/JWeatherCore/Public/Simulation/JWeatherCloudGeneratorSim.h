// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherTypes.h"

/**
 * Real 3D Cellular Automata cloud formation and dissipation simulator (Dobashi-style hum/act/cld lattice).
 * Produces live density slices packed into a runtime GPU simulation buffer (zero painted textures).
 */
struct JWEATHERCORE_API FJWeatherCloudCellularAutomata
{
	static constexpr int32 DimX = 24;
	static constexpr int32 DimY = 24;
	static constexpr int32 DimZ = 8;
	static constexpr int32 TotalCells = DimX * DimY * DimZ;

	TArray<uint8> Hum;
	TArray<uint8> Act;
	TArray<uint8> Cld;
	TArray<float> Density;

	float StepAccumulator = 0.0f;
	int32 StepCount = 0;
	int32 CachedSeed = -1;
	bool bInitialized = false;

	void Initialize(int32 Seed, float InitialCoverage);
	void StepSimulation(float DeltaTime, const FJWeatherCloudLayerConfig& Layer);
	void ForceSingleAutomataStep(const FJWeatherCloudLayerConfig& Layer);

	float SampleDensity(float U, float V, float W) const;
	int32 GetActiveCloudCellCount() const;
	float GetMeanDensity() const;

	/** Packs the 3D Z-slices horizontally into a (DimX * DimZ) x DimY 8-bit runtime simulation buffer. */
	void FillTextureSliceAtlas(TArray<uint8>& OutBytes, int32& OutWidth, int32& OutHeight) const;

	static FORCEINLINE int32 CellIndex(int32 X, int32 Y, int32 Z)
	{
		const int32 WX = ((X % DimX) + DimX) % DimX;
		const int32 WY = ((Y % DimY) + DimY) % DimY;
		const int32 CZ = FMath::Clamp(Z, 0, DimZ - 1);
		return (CZ * DimY + WY) * DimX + WX;
	}
};

/**
 * Real discrete 3D Voxel Volume grid for quantized blocky/stylized volumetric cloud representation.
 */
struct JWEATHERCORE_API FJWeatherCloudVoxelGrid
{
	static constexpr int32 DimX = 24;
	static constexpr int32 DimY = 24;
	static constexpr int32 DimZ = 12;
	static constexpr int32 TotalVoxels = DimX * DimY * DimZ;

	TArray<uint8> Voxels;
	uint32 CachedConfigHash = 0;
	bool bInitialized = false;

	void Rebuild(const FJWeatherCloudLayerConfig& Layer);
	uint8 SampleVoxel(int32 X, int32 Y, int32 Z) const;
	float SampleNormalized(float U, float V, float W) const;
	int32 GetOccupiedVoxelCount() const;

	/** Packs the 3D Z-slices horizontally into a (DimX * DimZ) x DimY 8-bit discrete voxel buffer. */
	void FillTextureSliceAtlas(TArray<uint8>& OutBytes, int32& OutWidth, int32& OutHeight) const;

	static FORCEINLINE int32 VoxelIndex(int32 X, int32 Y, int32 Z)
	{
		const int32 WX = ((X % DimX) + DimX) % DimX;
		const int32 WY = ((Y % DimY) + DimY) % DimY;
		const int32 CZ = FMath::Clamp(Z, 0, DimZ - 1);
		return (CZ * DimY + WY) * DimX + WX;
	}
};

/**
 * Real procedurally displaced 3D cloud mesh geometry produced by the Mesh Displacement generation method.
 */
struct JWEATHERCORE_API FJWeatherProceduralCloudMeshData
{
	TArray<FVector3f> Vertices;
	TArray<FVector3f> Normals;
	TArray<int32> Triangles;
	FBox3f Bounds = FBox3f(ForceInit);
	float MeanDisplacement = 0.0f;

	bool IsValid() const { return Vertices.Num() >= 12 && Normals.Num() == Vertices.Num() && Triangles.Num() >= 12; }
};

/**
 * Orthogonal CPU procedural evaluator mirroring the HLSL sky/cloud math for runtime queries and automated tests.
 */
struct JWEATHERCORE_API FJWeatherProceduralCloudEvaluator
{
	/** Builds a real procedurally displaced 3D cloud puff mesh from layer shape/motion parameters. */
	static FJWeatherProceduralCloudMeshData BuildDisplacedCloudMesh(
		const FJWeatherCloudLayerConfig& Layer,
		int32 SubdivisionLevel = 2);

	/** Evaluates a single 3D procedural generation method [0..8] at position P. */
	static float EvaluateGenerationField(
		EJWeatherCloudGenerationMethod Method,
		const FVector3f& P,
		const FJWeatherCloudLayerConfig& Layer,
		const FJWeatherCloudCellularAutomata* OptionalCA = nullptr,
		const FJWeatherCloudVoxelGrid* OptionalVoxels = nullptr);

	/** Evaluates a single cloud shape envelope [0..13] at 3D shell position P and normalized height H [0..1]. */
	static float EvaluateShapeDensity(
		EJWeatherCloudShape Shape,
		const FVector3f& P,
		float NormalizedHeight,
		const FJWeatherCloudLayerConfig& Layer,
		const FJWeatherCloudCellularAutomata* OptionalCA = nullptr,
		const FJWeatherCloudVoxelGrid* OptionalVoxels = nullptr);

	/** Evaluates a single cloud layer (Shape + Generation + RenderMode + Shader + Composable Rim & Outline) -> RGBA. */
	static FLinearColor EvaluateCloudLayerRay(
		const FVector3f& RayDir,
		const FVector3f& SunDir,
		const FJWeatherCloudLayerConfig& Layer,
		EJWeatherCloudRenderMode RenderMode,
		float NightFactor = 0.0f,
		float Storminess = 0.0f,
		const FJWeatherCloudCellularAutomata* OptionalCA = nullptr,
		const FJWeatherCloudVoxelGrid* OptionalVoxels = nullptr);

	/** Evaluates any of the 7 Sky Styles along RayDir -> RGB. */
	static FLinearColor EvaluateSkyStyleRay(
		const FVector3f& RayDir,
		const FVector3f& SunDir,
		const FJWeatherStylizedFragment& Stylized,
		float NightFactor = 0.0f,
		float Storminess = 0.0f);

	/** Resolves time-of-day blended sky palette from Dawn/Day/Sunset/Night palettes. */
	static FJWeatherSkyTimeOfDayPalette ResolveSkyPaletteForTimeOfDay(
		const FJWeatherStylizedFragment& Stylized,
		float SunElevationDegrees,
		float TimeOfDayHours);
};
