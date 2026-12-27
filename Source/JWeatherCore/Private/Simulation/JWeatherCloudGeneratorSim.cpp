// Copyright JWeather. All Rights Reserved.

#include "Simulation/JWeatherCloudGeneratorSim.h"
#include "Containers/Map.h"

namespace JWeatherCloudSimMath
{
	static FORCEINLINE float Hash31(const FVector3f& P)
	{
		FVector3f H(
			FMath::Frac(P.X * 0.1031f),
			FMath::Frac(P.Y * 0.1030f),
			FMath::Frac(P.Z * 0.0973f));
		const float D = FVector3f::DotProduct(H, FVector3f(H.Y + 33.33f, H.X + 33.33f, H.Z + 33.33f));
		H.X += D;
		H.Y += D;
		H.Z += D;
		return FMath::Frac((H.X + H.Y) * H.Z);
	}

	static FORCEINLINE FVector3f Hash33(const FVector3f& P)
	{
		FVector3f P3(
			FMath::Frac(P.X * 0.1031f),
			FMath::Frac(P.Y * 0.1030f),
			FMath::Frac(P.Z * 0.0973f));
		const float D = FVector3f::DotProduct(P3, FVector3f(P3.Y + 33.33f, P3.Z + 33.33f, P3.X + 33.33f));
		P3 += FVector3f(D, D, D);
		return FVector3f(
			FMath::Frac((P3.X + P3.Y) * P3.Z),
			FMath::Frac((P3.X + P3.Z) * P3.Y),
			FMath::Frac((P3.Y + P3.Z) * P3.X));
	}

	static FORCEINLINE float FadeQuintic(float T)
	{
		return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f);
	}

	static float Perlin3D(const FVector3f& P)
	{
		const FVector3f I(FMath::FloorToFloat(P.X), FMath::FloorToFloat(P.Y), FMath::FloorToFloat(P.Z));
		const FVector3f F = P - I;
		const FVector3f U(FadeQuintic(F.X), FadeQuintic(F.Y), FadeQuintic(F.Z));

		auto GradDot = [&](float DX, float DY, float DZ) -> float
		{
			const FVector3f G = (Hash33(I + FVector3f(DX, DY, DZ)) * 2.0f - FVector3f(1.0f, 1.0f, 1.0f)).GetSafeNormal();
			return FVector3f::DotProduct(G, F - FVector3f(DX, DY, DZ));
		};

		const float N000 = GradDot(0, 0, 0);
		const float N100 = GradDot(1, 0, 0);
		const float N010 = GradDot(0, 1, 0);
		const float N110 = GradDot(1, 1, 0);
		const float N001 = GradDot(0, 0, 1);
		const float N101 = GradDot(1, 0, 1);
		const float N011 = GradDot(0, 1, 1);
		const float N111 = GradDot(1, 1, 1);

		const float NX00 = FMath::Lerp(N000, N100, U.X);
		const float NX10 = FMath::Lerp(N010, N110, U.X);
		const float NX01 = FMath::Lerp(N001, N101, U.X);
		const float NX11 = FMath::Lerp(N011, N111, U.X);
		const float NXY0 = FMath::Lerp(NX00, NX10, U.Y);
		const float NXY1 = FMath::Lerp(NX01, NX11, U.Y);
		return FMath::Clamp(FMath::Lerp(NXY0, NXY1, U.Z) * 0.72f + 0.5f, 0.0f, 1.0f);
	}

	static float Fbm3D(const FVector3f& P, int32 Octaves)
	{
		float Sum = 0.0f;
		float Amp = 0.52f;
		float Norm = 0.0f;
		FVector3f Q = P;
		for (int32 O = 0; O < Octaves; ++O)
		{
			Sum += Perlin3D(Q) * Amp;
			Norm += Amp;
			Q = FVector3f(
				Q.X * 1.62f - Q.Y * 1.24f + 1.73f,
				Q.X * 1.24f + Q.Y * 1.62f - 2.41f,
				Q.Z * 2.03f + 3.17f);
			Amp *= 0.50f;
		}
		return (Norm > KINDA_SMALL_NUMBER) ? (Sum / Norm) : 0.5f;
	}

	static float Worley3D(const FVector3f& P)
	{
		const FVector3f Cell(FMath::FloorToFloat(P.X), FMath::FloorToFloat(P.Y), FMath::FloorToFloat(P.Z));
		const FVector3f Local = P - Cell;
		float MinDistSq = 4.0f;
		for (int32 Z = -1; Z <= 1; ++Z)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const FVector3f Neighbor(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z));
					const FVector3f Jitter = Hash33(Cell + Neighbor);
					const FVector3f Diff = Neighbor + Jitter - Local;
					MinDistSq = FMath::Min(MinDistSq, Diff.SizeSquared());
				}
			}
		}
		return FMath::Clamp(1.0f - FMath::Sqrt(MinDistSq), 0.0f, 1.0f);
	}

	static float SmoothMin(float A, float B, float K)
	{
		const float SafeK = FMath::Max(K, 1e-4f);
		const float H = FMath::Clamp(0.5f + 0.5f * (B - A) / SafeK, 0.0f, 1.0f);
		return FMath::Lerp(B, A, H) - SafeK * H * (1.0f - H);
	}

	static float QuantizeBand(float X, float NumBands, float Softness)
	{
		const float B = FMath::Max(FMath::FloorToFloat(NumBands + 0.5f), 2.0f);
		const float Scaled = FMath::Clamp(X, 0.0f, 1.0f) * (B - 1.0f);
		const float BaseIdx = FMath::FloorToFloat(Scaled);
		const float Frac = Scaled - BaseIdx;
		const float EdgeW = FMath::Clamp(Softness * 0.48f, 0.004f, 0.49f);
		const float StepT = FMath::SmoothStep(0.5f - EdgeW, 0.5f + EdgeW, Frac);
		return FMath::Clamp((BaseIdx + StepT) / FMath::Max(B - 1.0f, 1.0f), 0.0f, 1.0f);
	}
}

// =============================================================================
// 1. Real 3D Cellular Automata Cloud Simulator (Dobashi-style hum/act/cld)
// =============================================================================

void FJWeatherCloudCellularAutomata::Initialize(int32 Seed, float InitialCoverage)
{
	Hum.SetNumZeroed(TotalCells);
	Act.SetNumZeroed(TotalCells);
	Cld.SetNumZeroed(TotalCells);
	Density.SetNumZeroed(TotalCells);

	CachedSeed = Seed;
	StepAccumulator = 0.0f;
	StepCount = 0;

	FRandomStream Rng(Seed * 7919 + 1337);
	const float ClampedCov = FMath::Clamp(InitialCoverage, 0.05f, 0.98f);

	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		const float H = (static_cast<float>(Z) + 0.5f) / static_cast<float>(DimZ);
		const float VerticalBias = FMath::SmoothStep(0.0f, 0.25f, H) * (1.0f - FMath::SmoothStep(0.65f, 1.0f, H));
		for (int32 Y = 0; Y < DimY; ++Y)
		{
			for (int32 X = 0; X < DimX; ++X)
			{
				const int32 Idx = CellIndex(X, Y, Z);
				const FVector3f P(
					static_cast<float>(X) * 0.22f + static_cast<float>(Seed) * 0.37f,
					static_cast<float>(Y) * 0.22f + static_cast<float>(Seed) * 0.71f,
					static_cast<float>(Z) * 0.35f);
				const float Macro = JWeatherCloudSimMath::Perlin3D(P);
				const float HumProb = FMath::Clamp((Macro * 0.7f + 0.3f) * (0.35f + ClampedCov * 0.65f) * VerticalBias, 0.0f, 1.0f);
				const float ActProb = FMath::Clamp(ClampedCov * 0.35f * VerticalBias * Macro, 0.0f, 1.0f);

				Hum[Idx] = (Rng.GetFraction() < HumProb) ? 1 : 0;
				Act[Idx] = (Hum[Idx] && Rng.GetFraction() < ActProb) ? 1 : 0;
				Cld[Idx] = Act[Idx];
				Density[Idx] = Cld[Idx] ? 0.65f : 0.0f;
			}
		}
	}

	bInitialized = true;
}

void FJWeatherCloudCellularAutomata::ForceSingleAutomataStep(const FJWeatherCloudLayerConfig& Layer)
{
	const int32 TargetSeed = FMath::RoundToInt(Layer.Shape.Seed);
	if (!bInitialized || CachedSeed != TargetSeed)
	{
		Initialize(TargetSeed, Layer.Shape.Coverage);
	}

	TArray<uint8> NextHum;
	TArray<uint8> NextAct;
	TArray<uint8> NextCld;
	NextHum.SetNumZeroed(TotalCells);
	NextAct.SetNumZeroed(TotalCells);
	NextCld.SetNumZeroed(TotalCells);

	const float Coverage = FMath::Clamp(Layer.Shape.Coverage, 0.0f, 1.0f);
	const float Growth = FMath::Clamp(Layer.Motion.Growth, 0.0f, 2.0f);
	const float Dissipation = FMath::Clamp(Layer.Motion.Dissipation, 0.0f, 2.0f);
	const float Evolution = FMath::Clamp(Layer.Motion.Evolution, 0.05f, 5.0f);

	FRandomStream Rng(TargetSeed * 3571 + StepCount * 977 + 19);

	// Dobashi-2000 transition rules with growth/dissipation control:
	//   NextAct = (!Act && Hum && ActiveNeighbors >= 1)
	//   NextCld = (Cld || Act) && !(evaporation)
	//   NextHum = (Hum && !Act) || (spontaneous vapor replenishment)
	const float BirthProb = FMath::Clamp(0.08f + Growth * 0.42f * Coverage, 0.0f, 0.98f);
	const float VaporReplenishProb = FMath::Clamp(0.04f + Growth * 0.32f * Coverage, 0.0f, 0.95f);
	const float BaseEvapProb = FMath::Clamp(Dissipation * 0.42f * (1.15f - Coverage * 0.75f), 0.0f, 0.98f);

	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		const float H = (static_cast<float>(Z) + 0.5f) / static_cast<float>(DimZ);
		const float HeightEnvelope = FMath::SmoothStep(0.0f, 0.22f, H) * (1.0f - FMath::SmoothStep(0.68f, 1.0f, H));

		for (int32 Y = 0; Y < DimY; ++Y)
		{
			for (int32 X = 0; X < DimX; ++X)
			{
				const int32 Idx = CellIndex(X, Y, Z);

				int32 ActiveNeighbors = 0;
				ActiveNeighbors += Act[CellIndex(X - 1, Y, Z)] + Act[CellIndex(X + 1, Y, Z)];
				ActiveNeighbors += Act[CellIndex(X, Y - 1, Z)] + Act[CellIndex(X, Y + 1, Z)];
				if (Z > 0)
				{
					ActiveNeighbors += Act[CellIndex(X, Y, Z - 1)];
				}
				if (Z < DimZ - 1)
				{
					ActiveNeighbors += Act[CellIndex(X, Y, Z + 1)];
				}

				int32 CloudNeighbors = 0;
				CloudNeighbors += Cld[CellIndex(X - 1, Y, Z)] + Cld[CellIndex(X + 1, Y, Z)];
				CloudNeighbors += Cld[CellIndex(X, Y - 1, Z)] + Cld[CellIndex(X, Y + 1, Z)];

				// Formation (birth & propagation)
				uint8 BAct = 0;
				if (!Act[Idx] && Hum[Idx])
				{
					if (ActiveNeighbors > 0 && Rng.GetFraction() < FMath::Clamp(BirthProb * 1.4f, 0.0f, 0.98f))
					{
						BAct = 1;
					}
					else if (Rng.GetFraction() < BirthProb * 0.18f * HeightEnvelope)
					{
						BAct = 1;
					}
				}
				else if (!Act[Idx] && Growth > 0.05f && Coverage > 0.05f && Rng.GetFraction() < BirthProb * 0.09f * HeightEnvelope)
				{
					BAct = 1;
				}

				// Condensation & Dissipation
				uint8 BCld = (Cld[Idx] || Act[Idx] || BAct) ? 1 : 0;
				if (BCld)
				{
					// Exposed edge cells erode faster during dissipation
					const float EdgeFactor = (CloudNeighbors <= 1) ? 1.45f : ((CloudNeighbors <= 2) ? 1.05f : 0.60f);
					const float EvapProb = FMath::Clamp(BaseEvapProb * EdgeFactor * (1.25f - HeightEnvelope * 0.45f), 0.0f, 0.99f);
					if (Rng.GetFraction() < EvapProb)
					{
						BCld = 0;
					}
				}

				// Humidity replenishment
				uint8 BHum = (Hum[Idx] && !BAct) ? 1 : 0;
				if (!BHum && Rng.GetFraction() < VaporReplenishProb * HeightEnvelope)
				{
					BHum = 1;
				}

				NextHum[Idx] = BHum;
				NextAct[Idx] = BAct;
				NextCld[Idx] = BCld;
			}
		}
	}

	Hum = MoveTemp(NextHum);
	Act = MoveTemp(NextAct);
	Cld = MoveTemp(NextCld);

	// Smoothly evolve continuous density field (with 3x3 horizontal blur + temporal smoothing)
	const float BlendRate = FMath::Clamp(0.28f + Evolution * 0.14f, 0.15f, 0.85f);
	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		for (int32 Y = 0; Y < DimY; ++Y)
		{
			for (int32 X = 0; X < DimX; ++X)
			{
				const int32 Idx = CellIndex(X, Y, Z);
				const float LocalCld =
					(Cld[Idx] * 4.0f
					+ Cld[CellIndex(X - 1, Y, Z)] + Cld[CellIndex(X + 1, Y, Z)]
					+ Cld[CellIndex(X, Y - 1, Z)] + Cld[CellIndex(X, Y + 1, Z)]) / 8.0f;
				Density[Idx] = FMath::Clamp(FMath::Lerp(Density[Idx], LocalCld, BlendRate), 0.0f, 1.0f);
			}
		}
	}

	++StepCount;
}

void FJWeatherCloudCellularAutomata::StepSimulation(float DeltaTime, const FJWeatherCloudLayerConfig& Layer)
{
	const int32 TargetSeed = FMath::RoundToInt(Layer.Shape.Seed);
	if (!bInitialized || CachedSeed != TargetSeed)
	{
		Initialize(TargetSeed, Layer.Shape.Coverage);
		// Warm up 2 steps so initial cloud blobs have coherent smoothed density immediately
		ForceSingleAutomataStep(Layer);
		ForceSingleAutomataStep(Layer);
	}

	const float SafeDt = FMath::IsFinite(DeltaTime) ? FMath::Clamp(DeltaTime, 0.0f, 2.0f) : 0.0f;
	const float StepRate = FMath::Clamp(0.4f + Layer.Motion.Evolution * 1.6f, 0.2f, 8.0f);
	StepAccumulator += SafeDt * StepRate;

	int32 StepsThisTick = 0;
	while (StepAccumulator >= 1.0f && StepsThisTick < 4)
	{
		StepAccumulator -= 1.0f;
		ForceSingleAutomataStep(Layer);
		++StepsThisTick;
	}
}

float FJWeatherCloudCellularAutomata::SampleDensity(float U, float V, float W) const
{
	if (!bInitialized || Density.Num() != TotalCells)
	{
		return 0.0f;
	}

	const float FX = FMath::Frac(U) * static_cast<float>(DimX);
	const float FY = FMath::Frac(V) * static_cast<float>(DimY);
	const float FZ = FMath::Clamp(W, 0.0f, 0.9999f) * static_cast<float>(DimZ - 1);

	const int32 X0 = FMath::FloorToInt(FX);
	const int32 Y0 = FMath::FloorToInt(FY);
	const int32 Z0 = FMath::FloorToInt(FZ);
	const int32 Z1 = FMath::Min(Z0 + 1, DimZ - 1);

	const float TX = FX - static_cast<float>(X0);
	const float TY = FY - static_cast<float>(Y0);
	const float TZ = FZ - static_cast<float>(Z0);

	auto S = [&](int32 X, int32 Y, int32 Z) -> float { return Density[CellIndex(X, Y, Z)]; };
	const float C00 = FMath::Lerp(S(X0, Y0, Z0), S(X0 + 1, Y0, Z0), TX);
	const float C10 = FMath::Lerp(S(X0, Y0 + 1, Z0), S(X0 + 1, Y0 + 1, Z0), TX);
	const float C01 = FMath::Lerp(S(X0, Y0, Z1), S(X0 + 1, Y0, Z1), TX);
	const float C11 = FMath::Lerp(S(X0, Y0 + 1, Z1), S(X0 + 1, Y0 + 1, Z1), TX);
	return FMath::Lerp(FMath::Lerp(C00, C10, TY), FMath::Lerp(C01, C11, TY), TZ);
}

int32 FJWeatherCloudCellularAutomata::GetActiveCloudCellCount() const
{
	int32 Count = 0;
	for (uint8 V : Cld)
	{
		Count += (V != 0) ? 1 : 0;
	}
	return Count;
}

float FJWeatherCloudCellularAutomata::GetMeanDensity() const
{
	if (Density.IsEmpty())
	{
		return 0.0f;
	}
	double Sum = 0.0;
	for (float D : Density)
	{
		Sum += static_cast<double>(D);
	}
	return static_cast<float>(Sum / static_cast<double>(Density.Num()));
}

void FJWeatherCloudCellularAutomata::FillTextureSliceAtlas(TArray<uint8>& OutBytes, int32& OutWidth, int32& OutHeight) const
{
	OutWidth = DimX * DimZ;
	OutHeight = DimY;
	OutBytes.SetNumZeroed(OutWidth * OutHeight);

	if (!bInitialized || Density.Num() != TotalCells)
	{
		return;
	}

	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		for (int32 Y = 0; Y < DimY; ++Y)
		{
			for (int32 X = 0; X < DimX; ++X)
			{
				const float D = FMath::Clamp(Density[CellIndex(X, Y, Z)], 0.0f, 1.0f);
				const int32 AtlasX = Z * DimX + X;
				OutBytes[Y * OutWidth + AtlasX] = static_cast<uint8>(FMath::RoundToInt(D * 255.0f));
			}
		}
	}
}

// =============================================================================
// 2. Real Discrete 3D Voxel Volume Grid
// =============================================================================

void FJWeatherCloudVoxelGrid::Rebuild(const FJWeatherCloudLayerConfig& Layer)
{
	uint32 Hash = GetTypeHash(static_cast<uint8>(Layer.Shape.Shape));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.Seed * 10.0f)));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.Coverage * 100.0f)));
	Hash = HashCombine(Hash, GetTypeHash(Layer.Shape.PuffCount));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.Roundness * 100.0f)));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.VerticalGrowth * 100.0f)));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.BaseFlatness * 100.0f)));
	Hash = HashCombine(Hash, GetTypeHash(FMath::RoundToInt(Layer.Shape.EdgeErosion * 100.0f)));

	if (bInitialized && CachedConfigHash == Hash)
	{
		return;
	}

	CachedConfigHash = Hash;
	Voxels.SetNumZeroed(TotalVoxels);

	const float Coverage = FMath::Clamp(Layer.Shape.Coverage, 0.0f, 1.0f);
	const float Roundness = FMath::Clamp(Layer.Shape.Roundness, 0.0f, 1.0f);
	const float BaseFlatness = FMath::Clamp(Layer.Shape.BaseFlatness, 0.0f, 1.0f);
	const float VertGrowth = FMath::Clamp(Layer.Shape.VerticalGrowth, 0.1f, 2.0f);
	const int32 PuffCount = FMath::Clamp(Layer.Shape.PuffCount, 1, 32);
	const float SeedOffset = Layer.Shape.Seed * 0.73f;

	// Generate deterministic discrete multi-cluster voxel cloud formations (well-proportioned clusters, never a giant sky-spanning slab)
	TArray<FVector4f> ClusterSpheres;
	ClusterSpheres.Reserve(FMath::Max(PuffCount, 8));
	FRandomStream Rng(FMath::RoundToInt(Layer.Shape.Seed) * 4099 + 73);
	const int32 ClusterCount = FMath::Clamp(FMath::RoundToInt(2.0f + Coverage * 4.0f), 2, 6);
	const int32 EffectivePuffs = FMath::Max(PuffCount, ClusterCount * 2);
	for (int32 i = 0; i < EffectivePuffs; ++i)
	{
		const int32 ClusterIdx = i % ClusterCount;
		const float CX = FMath::Frac(0.14f + ClusterIdx * 0.27f + Rng.FRandRange(-0.09f, 0.09f));
		const float CY = FMath::Frac(0.18f + ClusterIdx * 0.33f + Rng.FRandRange(-0.09f, 0.09f));
		const float CZ = FMath::Clamp(0.26f + Rng.FRandRange(0.0f, 0.42f * VertGrowth), 0.18f, 0.80f);
		const float Rad = FMath::Lerp(0.08f, 0.16f, Coverage * (0.5f + 0.5f * Roundness)) * Rng.FRandRange(0.78f, 1.18f);
		ClusterSpheres.Add(FVector4f(CX, CY, CZ, Rad));
	}

	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		const float W = (static_cast<float>(Z) + 0.5f) / static_cast<float>(DimZ);
		const float BaseCut = (W < 0.16f * BaseFlatness) ? 0.0f : 1.0f;
		for (int32 Y = 0; Y < DimY; ++Y)
		{
			const float V = (static_cast<float>(Y) + 0.5f) / static_cast<float>(DimY);
			for (int32 X = 0; X < DimX; ++X)
			{
				const float U = (static_cast<float>(X) + 0.5f) / static_cast<float>(DimX);
				float Field = 0.0f;
				for (const FVector4f& S : ClusterSpheres)
				{
					float DX = FMath::Abs(U - S.X);
					DX = FMath::Min(DX, 1.0f - DX);
					float DY = FMath::Abs(V - S.Y);
					DY = FMath::Min(DY, 1.0f - DY);
					const float DZ = (W - S.Z) / FMath::Max(VertGrowth * 0.75f, 0.35f);
					const float Dist = FMath::Sqrt(DX * DX + DY * DY + DZ * DZ);
					const float Local = FMath::Clamp(1.0f - Dist / FMath::Max(S.W, 0.05f), 0.0f, 1.0f);
					Field = FMath::Max(Field, Local);
				}

				const float Noise = JWeatherCloudSimMath::Perlin3D(FVector3f(U * 4.0f + SeedOffset, V * 4.0f, W * 4.0f));
				const float Eroded = (Field - Layer.Shape.EdgeErosion * 0.35f * (1.0f - Noise)) * BaseCut;
				// Discrete quantized voxel occupancy levels: 0, 128, 255
				uint8 Quantized = 0;
				if (Eroded > 0.42f)
				{
					Quantized = 255;
				}
				else if (Eroded > 0.16f)
				{
					Quantized = 160;
				}
				Voxels[VoxelIndex(X, Y, Z)] = Quantized;
			}
		}
	}

	bInitialized = true;
}

uint8 FJWeatherCloudVoxelGrid::SampleVoxel(int32 X, int32 Y, int32 Z) const
{
	if (!bInitialized || Voxels.Num() != TotalVoxels)
	{
		return 0;
	}
	return Voxels[VoxelIndex(X, Y, Z)];
}

float FJWeatherCloudVoxelGrid::SampleNormalized(float U, float V, float W) const
{
	if (!bInitialized || Voxels.Num() != TotalVoxels)
	{
		return 0.0f;
	}
	const int32 X = FMath::FloorToInt(FMath::Frac(U) * static_cast<float>(DimX));
	const int32 Y = FMath::FloorToInt(FMath::Frac(V) * static_cast<float>(DimY));
	const int32 Z = FMath::Clamp(FMath::FloorToInt(FMath::Clamp(W, 0.0f, 0.9999f) * static_cast<float>(DimZ)), 0, DimZ - 1);
	return static_cast<float>(Voxels[VoxelIndex(X, Y, Z)]) / 255.0f;
}

int32 FJWeatherCloudVoxelGrid::GetOccupiedVoxelCount() const
{
	int32 Count = 0;
	for (uint8 V : Voxels)
	{
		Count += (V > 0) ? 1 : 0;
	}
	return Count;
}

void FJWeatherCloudVoxelGrid::FillTextureSliceAtlas(TArray<uint8>& OutBytes, int32& OutWidth, int32& OutHeight) const
{
	OutWidth = DimX * DimZ;
	OutHeight = DimY;
	OutBytes.SetNumZeroed(OutWidth * OutHeight);

	if (!bInitialized || Voxels.Num() != TotalVoxels)
	{
		return;
	}

	for (int32 Z = 0; Z < DimZ; ++Z)
	{
		for (int32 Y = 0; Y < DimY; ++Y)
		{
			for (int32 X = 0; X < DimX; ++X)
			{
				const int32 AtlasX = Z * DimX + X;
				OutBytes[Y * OutWidth + AtlasX] = Voxels[VoxelIndex(X, Y, Z)];
			}
		}
	}
}

// =============================================================================
// 3. Real Mesh Displacement Procedural 3D Cloud Geometry Builder
// =============================================================================

FJWeatherProceduralCloudMeshData FJWeatherProceduralCloudEvaluator::BuildDisplacedCloudMesh(
	const FJWeatherCloudLayerConfig& Layer,
	int32 SubdivisionLevel)
{
	FJWeatherProceduralCloudMeshData Mesh;
	const int32 Subdiv = FMath::Clamp(SubdivisionLevel, 1, 3);

	// Start with regular icosahedron
	const float T = (1.0f + FMath::Sqrt(5.0f)) * 0.5f;
	TArray<FVector3f> BaseVerts = {
		FVector3f(-1,  T,  0).GetSafeNormal(), FVector3f( 1,  T,  0).GetSafeNormal(),
		FVector3f(-1, -T,  0).GetSafeNormal(), FVector3f( 1, -T,  0).GetSafeNormal(),
		FVector3f( 0, -1,  T).GetSafeNormal(), FVector3f( 0,  1,  T).GetSafeNormal(),
		FVector3f( 0, -1, -T).GetSafeNormal(), FVector3f( 0,  1, -T).GetSafeNormal(),
		FVector3f( T,  0, -1).GetSafeNormal(), FVector3f( T,  0,  1).GetSafeNormal(),
		FVector3f(-T,  0, -1).GetSafeNormal(), FVector3f(-T,  0,  1).GetSafeNormal()
	};
	TArray<int32> Indices = {
		0,11,5,  0,5,1,  0,1,7,  0,7,10, 0,10,11,
		1,5,9,   5,11,4, 11,10,2, 10,7,6, 7,1,8,
		3,9,4,   3,4,2,  3,2,6,  3,6,8,  3,8,9,
		4,9,5,   2,4,11, 6,2,10, 8,6,7,  9,8,1
	};

	for (int32 S = 0; S < Subdiv; ++S)
	{
		TMap<uint64, int32> MidCache;
		TArray<int32> NextIndices;
		NextIndices.Reserve(Indices.Num() * 4);

		auto GetMidpoint = [&](int32 A, int32 B) -> int32
		{
			const uint64 Key = (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint64>(FMath::Max(A, B));
			if (const int32* Found = MidCache.Find(Key))
			{
				return *Found;
			}
			const FVector3f Mid = ((BaseVerts[A] + BaseVerts[B]) * 0.5f).GetSafeNormal();
			const int32 NewIdx = BaseVerts.Add(Mid);
			MidCache.Add(Key, NewIdx);
			return NewIdx;
		};

		for (int32 i = 0; i < Indices.Num(); i += 3)
		{
			const int32 V0 = Indices[i];
			const int32 V1 = Indices[i + 1];
			const int32 V2 = Indices[i + 2];
			const int32 A = GetMidpoint(V0, V1);
			const int32 B = GetMidpoint(V1, V2);
			const int32 C = GetMidpoint(V2, V0);
			NextIndices.Append({ V0, A, C,  V1, B, A,  V2, C, B,  A, B, C });
		}
		Indices = MoveTemp(NextIndices);
	}

	const float RadiusScale = 100.0f * FMath::Clamp(Layer.Shape.Size, 0.15f, 5.0f);
	const float Stretch = FMath::Clamp(Layer.Shape.Stretch, 0.2f, 5.0f);
	const float VertScale = FMath::Lerp(0.45f, 1.55f, FMath::Clamp(Layer.Shape.VerticalGrowth * 0.5f, 0.0f, 1.0f));
	const float BaseFlat = FMath::Clamp(Layer.Shape.BaseFlatness, 0.0f, 1.0f);
	const float DispAmp = FMath::Lerp(0.18f, 0.65f, FMath::Clamp(Layer.Motion.Deformation * 0.6f + Layer.Shape.EdgeErosion * 0.4f, 0.0f, 1.0f));
	const float PuffFreq = FMath::Lerp(1.6f, 4.2f, FMath::Clamp(static_cast<float>(Layer.Shape.PuffCount) / 16.0f, 0.0f, 1.0f));
	const FVector3f SeedVec(Layer.Shape.Seed * 0.37f, Layer.Shape.Seed * 0.71f, Layer.Shape.Seed * 0.19f);

	Mesh.Vertices.SetNum(BaseVerts.Num());
	Mesh.Normals.SetNumZeroed(BaseVerts.Num());
	Mesh.Triangles = MoveTemp(Indices);

	double DispSum = 0.0;
	for (int32 i = 0; i < BaseVerts.Num(); ++i)
	{
		const FVector3f UnitDir = BaseVerts[i];
		const float Billow = 1.0f - FMath::Abs(JWeatherCloudSimMath::Fbm3D(UnitDir * PuffFreq + SeedVec, 3) * 2.0f - 1.0f);
		const float LocalDisp = DispAmp * (Billow * FMath::Lerp(0.6f, 1.25f, Layer.Shape.Roundness));
		DispSum += static_cast<double>(FMath::Abs(LocalDisp));

		FVector3f Pos = UnitDir * (1.0f + LocalDisp);
		Pos.X *= Stretch;
		Pos.Z *= VertScale;
		// Flatten cloud base according to BaseFlatness
		if (Pos.Z < -0.25f)
		{
			Pos.Z = FMath::Lerp(Pos.Z, -0.25f, BaseFlat);
		}
		Pos *= RadiusScale;
		Mesh.Vertices[i] = Pos;
		Mesh.Bounds += Pos;
	}
	Mesh.MeanDisplacement = BaseVerts.Num() > 0 ? static_cast<float>(DispSum / static_cast<double>(BaseVerts.Num())) : 0.0f;

	// Recompute smooth displaced vertex normals
	for (int32 i = 0; i < Mesh.Triangles.Num(); i += 3)
	{
		const int32 I0 = Mesh.Triangles[i];
		const int32 I1 = Mesh.Triangles[i + 1];
		const int32 I2 = Mesh.Triangles[i + 2];
		const FVector3f FaceN = FVector3f::CrossProduct(Mesh.Vertices[I1] - Mesh.Vertices[I0], Mesh.Vertices[I2] - Mesh.Vertices[I0]);
		Mesh.Normals[I0] += FaceN;
		Mesh.Normals[I1] += FaceN;
		Mesh.Normals[I2] += FaceN;
	}
	for (FVector3f& N : Mesh.Normals)
	{
		N = N.GetSafeNormal();
	}

	return Mesh;
}

// =============================================================================
// 4. Orthogonal CPU Reference Evaluator (9 Gen x 14 Shapes x 10 Shaders x 3 Modes x 7 Skies)
// =============================================================================

float FJWeatherProceduralCloudEvaluator::EvaluateGenerationField(
	EJWeatherCloudGenerationMethod Method,
	const FVector3f& P,
	const FJWeatherCloudLayerConfig& Layer,
	const FJWeatherCloudCellularAutomata* OptionalCA,
	const FJWeatherCloudVoxelGrid* OptionalVoxels)
{
	using namespace JWeatherCloudSimMath;

	const FVector3f SeedOff(Layer.Shape.Seed * 0.37f, Layer.Shape.Seed * 0.71f, Layer.Shape.Seed * 0.19f);
	const float PuffScale = FMath::Lerp(0.75f, 1.85f, FMath::Clamp(static_cast<float>(Layer.Shape.PuffCount) / 16.0f, 0.0f, 1.0f));
	const FVector3f SP = P * PuffScale + SeedOff;

	switch (Method)
	{
	case EJWeatherCloudGenerationMethod::Perlin:
		return Perlin3D(SP);

	case EJWeatherCloudGenerationMethod::FractalNoise:
		return Fbm3D(SP + FVector3f(Layer.Motion.Turbulence * 0.4f, -Layer.Motion.Turbulence * 0.3f, 0.0f), 4);

	case EJWeatherCloudGenerationMethod::WorleyVoronoi:
		return FMath::Pow(Worley3D(SP * 1.15f), FMath::Lerp(1.35f, 0.65f, Layer.Shape.Roundness));

	case EJWeatherCloudGenerationMethod::PerlinWorley:
	{
		const float Perlin = Fbm3D(SP, 3);
		const float Worley = Worley3D(SP * 1.65f);
		return FMath::Clamp((Perlin - (1.0f - Worley) * 0.42f) / 0.58f, 0.0f, 1.0f);
	}

	case EJWeatherCloudGenerationMethod::Metaballs:
	{
		const FVector3f LP = SP * 0.92f;
		const FVector3f Cell(FMath::FloorToFloat(LP.X), FMath::FloorToFloat(LP.Y), FMath::FloorToFloat(LP.Z));
		const FVector3f Local = LP - Cell;
		const float MetaR = FMath::Lerp(0.58f, 0.86f, FMath::Clamp(Layer.Shape.Roundness, 0.0f, 1.0f));
		const float MetaInvR2 = 1.0f / (MetaR * MetaR);
		float MetaPotential = 0.0f;
		for (int32 Z = -1; Z <= 1; ++Z)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const FVector3f Nb(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z));
					const FVector3f NbCell = Cell + Nb;
					const FVector3f H3 = Hash33(NbCell);
					const FVector3f HalfCell(FMath::FloorToFloat(NbCell.X * 0.5f), FMath::FloorToFloat(NbCell.Y * 0.5f), FMath::FloorToFloat(NbCell.Z * 0.5f));
					const float Cluster = Hash31(HalfCell + FVector3f(Layer.Shape.Seed * 0.13f)) * 0.65f + H3.X * 0.35f;
					const FVector3f Center = Nb + FVector3f(0.16f) + H3 * 0.68f;
					const float DistSq = (Local - Center).SizeSquared();
					const float Weight = FMath::SmoothStep(0.24f, 0.78f, Cluster) * FMath::Lerp(0.65f, 1.35f, H3.Z);
					const float Q = FMath::Clamp(1.0f - DistSq * MetaInvR2, 0.0f, 1.0f);
					MetaPotential += Weight * Q * Q * Q;
				}
			}
		}
		return FMath::Clamp(MetaPotential * 0.98f, 0.0f, 1.0f);
	}

	case EJWeatherCloudGenerationMethod::SignedDistanceField:
	{
		const FVector3f LP = SP * 0.96f;
		const FVector3f Cell(FMath::FloorToFloat(LP.X), FMath::FloorToFloat(LP.Y), FMath::FloorToFloat(LP.Z));
		const FVector3f Local = LP - Cell;
		const float Roundness = FMath::Clamp(Layer.Shape.Roundness, 0.0f, 1.0f);
		const float SdfK = FMath::Lerp(0.10f, 0.34f, Roundness);
		float SdfMinD = 2.0f;
		for (int32 Z = -1; Z <= 1; ++Z)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const FVector3f Nb(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z));
					const FVector3f NbCell = Cell + Nb;
					const FVector3f H3 = Hash33(NbCell);
					const FVector3f HalfCell(FMath::FloorToFloat(NbCell.X * 0.5f), FMath::FloorToFloat(NbCell.Y * 0.5f), FMath::FloorToFloat(NbCell.Z * 0.5f));
					const float Cluster = Hash31(HalfCell + FVector3f(Layer.Shape.Seed * 0.13f)) * 0.65f + H3.X * 0.35f;
					const FVector3f Center = Nb + FVector3f(0.16f) + H3 * 0.68f;
					const float Dist = FMath::Sqrt(FMath::Max((Local - Center).SizeSquared(), 1e-6f));
					const float Rad = FMath::Lerp(0.16f, 0.56f, FMath::SmoothStep(0.22f, 0.78f, Cluster)) * FMath::Lerp(0.75f, 1.15f, Roundness);
					SdfMinD = SmoothMin(SdfMinD, Dist - Rad, SdfK);
				}
			}
		}
		const float ErodedD = SdfMinD + (Perlin3D(LP * 3.0f) - 0.5f) * FMath::Clamp(Layer.Shape.EdgeErosion, 0.0f, 1.0f) * 0.18f;
		return FMath::Clamp(0.54f - ErodedD * 1.95f, 0.0f, 1.0f);
	}

	case EJWeatherCloudGenerationMethod::MeshDisplacement:
	{
		const FVector3f LP = SP * 0.88f;
		const FVector3f Cell(FMath::FloorToFloat(LP.X), FMath::FloorToFloat(LP.Y), FMath::FloorToFloat(LP.Z));
		const FVector3f Local = LP - Cell;
		const float Deform = FMath::Clamp(Layer.Motion.Deformation, 0.0f, 1.0f);
		float MeshBest = 0.0f;
		for (int32 Z = -1; Z <= 1; ++Z)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const FVector3f Nb(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z));
					const FVector3f NbCell = Cell + Nb;
					const FVector3f H3 = Hash33(NbCell);
					const FVector3f HalfCell(FMath::FloorToFloat(NbCell.X * 0.5f), FMath::FloorToFloat(NbCell.Y * 0.5f), FMath::FloorToFloat(NbCell.Z * 0.5f));
					const float Cluster = Hash31(HalfCell + FVector3f(Layer.Shape.Seed * 0.13f)) * 0.65f + H3.X * 0.35f;
					const FVector3f Center = Nb + FVector3f(0.16f) + H3 * 0.68f;
					const FVector3f Diff = Local - Center;
					const float Len = FMath::Sqrt(FMath::Max(Diff.SizeSquared(), 1e-6f));
					const FVector3f Dir = Diff / Len;
					const FVector3f QDir = FVector3f(
						FMath::FloorToFloat(Dir.X * 4.0f + 0.5f) / 4.0f + 1e-4f,
						FMath::FloorToFloat(Dir.Y * 4.0f + 0.5f) / 4.0f + 1e-4f,
						FMath::FloorToFloat(Dir.Z * 4.0f + 0.5f) / 4.0f + 1e-4f).GetSafeNormal();
					const float SmoothDisp = FMath::Sin(QDir.X * 3.1f + NbCell.X * 1.7f) * FMath::Cos(QDir.Y * 2.9f + NbCell.Y * 2.3f) * 0.5f
						+ FMath::Sin(QDir.Z * 3.5f + NbCell.Z * 1.3f) * 0.5f;
					const float FacetDisp = SmoothDisp * (0.14f + Deform * 0.16f);
					const float TargetR = FMath::Lerp(0.32f, 0.64f, FMath::SmoothStep(0.18f, 0.76f, Cluster)) + FacetDisp;
					const float Val = FMath::Clamp(1.0f - (Len / FMath::Max(TargetR, 0.14f)) * 0.82f, 0.0f, 1.0f);
					MeshBest = FMath::Max(MeshBest, Val);
				}
			}
		}
		return MeshBest;
	}

	case EJWeatherCloudGenerationMethod::CellularAutomata:
	{
		if (OptionalCA && OptionalCA->bInitialized)
		{
			return OptionalCA->SampleDensity(P.X * 0.22f, P.Y * 0.22f, FMath::Clamp(P.Z, 0.0f, 1.0f));
		}
		// Deterministic CA-lattice fallback
		const FVector3f GridP = SP * 4.0f;
		const FVector3f G(FMath::FloorToFloat(GridP.X), FMath::FloorToFloat(GridP.Y), FMath::FloorToFloat(GridP.Z));
		float Neighbors = 0.0f;
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const float CellVal = Hash31(G + FVector3f(static_cast<float>(DX), static_cast<float>(DY), 0.0f));
				Neighbors += (CellVal < 0.45f + Layer.Motion.Growth * 0.2f - Layer.Motion.Dissipation * 0.15f) ? 1.0f : 0.0f;
			}
		}
		return FMath::Clamp((Neighbors - 2.5f) / 5.5f, 0.0f, 1.0f);
	}

	case EJWeatherCloudGenerationMethod::VoxelVolumes:
	{
		if (OptionalVoxels && OptionalVoxels->bInitialized)
		{
			return OptionalVoxels->SampleNormalized(P.X * 0.22f, P.Y * 0.22f, FMath::Clamp(P.Z, 0.0f, 1.0f));
		}
		const float VoxelRes = 6.0f;
		const FVector3f QP(
			FMath::FloorToFloat(SP.X * VoxelRes) / VoxelRes,
			FMath::FloorToFloat(SP.Y * VoxelRes) / VoxelRes,
			FMath::FloorToFloat(SP.Z * VoxelRes) / VoxelRes);
		const float Raw = Perlin3D(QP);
		return (Raw > 0.60f) ? 1.0f : ((Raw > 0.42f) ? 0.55f : 0.0f);
	}

	default:
		return Perlin3D(SP);
	}
}

float FJWeatherProceduralCloudEvaluator::EvaluateShapeDensity(
	EJWeatherCloudShape Shape,
	const FVector3f& P,
	float NormalizedHeight,
	const FJWeatherCloudLayerConfig& Layer,
	const FJWeatherCloudCellularAutomata* OptionalCA,
	const FJWeatherCloudVoxelGrid* OptionalVoxels)
{
	using namespace JWeatherCloudSimMath;

	const float H = FMath::Clamp(NormalizedHeight, 0.0f, 1.0f);
	const float InvSize = 1.0f / FMath::Max(Layer.Shape.Size, 0.15f);
	const float Stretch = FMath::Clamp(Layer.Shape.Stretch, 0.2f, 5.0f);
	const float VertGrowth = FMath::Clamp(Layer.Shape.VerticalGrowth, 0.05f, 2.0f);
	const float BaseFlat = FMath::Clamp(Layer.Shape.BaseFlatness, 0.0f, 1.0f);
	const float Roundness = FMath::Clamp(Layer.Shape.Roundness, 0.0f, 1.0f);
	const float Coverage = FMath::Clamp(Layer.Shape.Coverage, 0.0f, 1.0f);

	FVector3f ShapedP(P.X * InvSize / Stretch, P.Y * InvSize, P.Z * InvSize);
	float HeightProfile = FMath::SmoothStep(0.0f, FMath::Lerp(0.28f, 0.06f, BaseFlat), H)
		* (1.0f - FMath::SmoothStep(FMath::Clamp(0.42f + VertGrowth * 0.28f, 0.45f, 0.96f), 1.0f, H));
	float ShapeMask = 1.0f;

	switch (Shape)
	{
	case EJWeatherCloudShape::Cotton:
	{
		const float SoftBase = FMath::SmoothStep(0.0f, 0.30f, H) * (1.0f - FMath::SmoothStep(0.62f, 1.0f, H));
		HeightProfile = FMath::Lerp(HeightProfile, SoftBase, 0.65f);
		ShapedP *= 1.15f;
		ShapeMask = 0.85f + 0.35f * Worley3D(ShapedP * 1.4f);
		break;
	}
	case EJWeatherCloudShape::Bubble:
	{
		const float Dome = FMath::Sqrt(FMath::Clamp(1.0f - FMath::Square(H * 2.0f - 1.0f), 0.0f, 1.0f));
		HeightProfile = FMath::Pow(Dome, FMath::Lerp(0.85f, 0.45f, Roundness));
		ShapedP *= 1.05f;
		ShapeMask = FMath::SmoothStep(0.22f, 0.72f, Worley3D(ShapedP * 1.25f) * 0.65f + 0.35f);
		break;
	}
	case EJWeatherCloudShape::ClassicCumulus:
	{
		// Flat condensation base + classic plump cauliflower crown
		HeightProfile = FMath::SmoothStep(0.0f, FMath::Lerp(0.18f, 0.04f, BaseFlat), H)
			* (1.0f - FMath::SmoothStep(0.55f, 0.95f, H));
		break;
	}
	case EJWeatherCloudShape::ToweringCumulus:
	{
		// Tall stacked turrets with steep vertical profile
		const float TurretPinch = FMath::Lerp(1.0f, 1.45f, H);
		ShapedP.X *= TurretPinch;
		ShapedP.Y *= TurretPinch;
		HeightProfile = FMath::SmoothStep(0.0f, 0.08f, H) * (1.0f - FMath::SmoothStep(0.82f, 1.0f, H));
		ShapeMask = 0.90f + 0.30f * H;
		break;
	}
	case EJWeatherCloudShape::Cumulonimbus:
	{
		// Massive column + dramatic flaring anvil top for H > 0.72
		const float AnvilFlare = FMath::SmoothStep(0.68f, 0.92f, H);
		const float RadialScale = FMath::Lerp(1.25f, 0.58f, AnvilFlare);
		ShapedP.X *= RadialScale;
		ShapedP.Y *= RadialScale;
		HeightProfile = FMath::SmoothStep(0.0f, 0.06f, H) * (1.0f - FMath::SmoothStep(0.90f, 1.0f, H));
		ShapeMask = FMath::Lerp(0.95f, 1.28f, AnvilFlare);
		break;
	}
	case EJWeatherCloudShape::Stratus:
	{
		// Wide flat uniform sheet
		ShapedP.X *= 0.42f;
		ShapedP.Y *= 0.42f;
		HeightProfile = FMath::SmoothStep(0.08f, 0.25f, H) * (1.0f - FMath::SmoothStep(0.45f, 0.68f, H));
		ShapeMask = 1.15f;
		break;
	}
	case EJWeatherCloudShape::Stratocumulus:
	{
		// Rolling cellular low deck with bright sky fissures
		ShapedP.X *= 0.78f;
		ShapedP.Y *= 0.78f;
		HeightProfile = FMath::SmoothStep(0.05f, 0.22f, H) * (1.0f - FMath::SmoothStep(0.48f, 0.72f, H));
		const float Rolls = FMath::Sin(ShapedP.X * 3.8f + Perlin3D(ShapedP) * 2.2f) * 0.5f + 0.5f;
		ShapeMask = FMath::Lerp(0.55f, 1.20f, Rolls);
		break;
	}
	case EJWeatherCloudShape::Altocumulus:
	{
		// Rhythmic mackerel-sky wavelets
		ShapedP *= 2.15f;
		HeightProfile = FMath::SmoothStep(0.15f, 0.35f, H) * (1.0f - FMath::SmoothStep(0.58f, 0.80f, H));
		const float Wave = FMath::Sin(ShapedP.X * 2.6f) * FMath::Cos(ShapedP.Y * 2.1f) * 0.5f + 0.5f;
		ShapeMask = FMath::Lerp(0.35f, 1.25f, Wave);
		break;
	}
	case EJWeatherCloudShape::Cirrus:
	{
		// Strongly stretched wispy feathery ice streaks
		ShapedP.X *= 0.28f;
		ShapedP.Y *= 2.45f;
		const float Hook = FMath::Sin(ShapedP.X * 3.2f) * 0.45f;
		ShapedP.Y += Hook;
		HeightProfile = FMath::SmoothStep(0.20f, 0.45f, H) * (1.0f - FMath::SmoothStep(0.55f, 0.85f, H));
		ShapeMask = 0.75f + 0.45f * FMath::Abs(FMath::Sin(ShapedP.Y * 2.5f));
		break;
	}
	case EJWeatherCloudShape::Lenticular:
	{
		// Aerodynamic smooth concentric saucer/lens layers
		const float R = FMath::Sqrt(ShapedP.X * ShapedP.X * 0.45f + ShapedP.Y * ShapedP.Y * 1.15f);
		const float Lens = FMath::Clamp(1.0f - FMath::Frac(R * 0.45f + 0.15f) * 1.45f, 0.0f, 1.0f);
		const float Stack = FMath::Abs(FMath::Sin(H * PI * 3.0f));
		HeightProfile = FMath::SmoothStep(0.10f, 0.35f, H) * (1.0f - FMath::SmoothStep(0.65f, 0.92f, H)) * (0.55f + 0.45f * Stack);
		ShapeMask = FMath::SmoothStep(0.15f, 0.85f, Lens);
		break;
	}
	case EJWeatherCloudShape::Ribbon:
	{
		// Long sweeping serpentine ribbon band across the sky
		const float RibbonCenter = FMath::Sin(ShapedP.X * 0.85f + Layer.Shape.Seed * 0.4f) * 1.35f;
		const float DistToBand = FMath::Abs(FMath::Fmod(ShapedP.Y - RibbonCenter + 12.0f, 3.2f) - 1.6f);
		ShapeMask = 1.0f - FMath::SmoothStep(0.28f, 0.95f, DistToBand);
		HeightProfile = FMath::SmoothStep(0.15f, 0.38f, H) * (1.0f - FMath::SmoothStep(0.62f, 0.88f, H));
		break;
	}
	case EJWeatherCloudShape::Spiral:
	{
		// Dramatic swirling logarithmic vortex arms
		const float R = FMath::Sqrt(ShapedP.X * ShapedP.X + ShapedP.Y * ShapedP.Y);
		const float Angle = FMath::Atan2(ShapedP.Y, ShapedP.X);
		const float SpiralArm = FMath::Sin(Angle * 3.0f + R * 2.8f + Layer.Shape.Seed) * 0.5f + 0.5f;
		const float Eye = FMath::SmoothStep(0.18f, 0.65f, R);
		ShapeMask = FMath::Lerp(0.15f, 1.30f, SpiralArm) * Eye;
		HeightProfile = FMath::SmoothStep(0.08f, 0.30f, H) * (1.0f - FMath::SmoothStep(0.72f, 0.96f, H));
		break;
	}
	case EJWeatherCloudShape::FloatingIslands:
	{
		// Flat-topped terraced plateau with tapered hanging inverted-cone underside
		const float TopFlat = 1.0f - FMath::SmoothStep(0.72f, 0.82f, H);
		const float TaperExpand = FMath::Lerp(2.1f, 0.72f, FMath::SmoothStep(0.0f, 0.72f, H));
		ShapedP.X *= TaperExpand;
		ShapedP.Y *= TaperExpand;
		HeightProfile = FMath::SmoothStep(0.05f, 0.55f, H) * TopFlat;
		ShapeMask = 1.05f;
		break;
	}
	case EJWeatherCloudShape::CloudSea:
	{
		// Sweeping ocean-like billowing sea of clouds with wave swells
		ShapedP.X *= 0.62f;
		ShapedP.Y *= 0.62f;
		const float Swell = FMath::Sin(ShapedP.X * 2.2f + FMath::Cos(ShapedP.Y * 1.8f)) * 0.5f + 0.5f;
		HeightProfile = (1.0f - FMath::SmoothStep(0.35f + Swell * 0.35f, 0.88f, H));
		ShapeMask = 1.25f;
		break;
	}
	default:
		break;
	}

	const float GenVal = EvaluateGenerationField(Layer.Shape.GenerationMethod, ShapedP, Layer, OptionalCA, OptionalVoxels);
	const float Threshold = FMath::Lerp(0.78f, 0.16f, Coverage);
	const float Raw = (GenVal * ShapeMask - Threshold) / FMath::Max(1.0f - Threshold, 0.15f);
	const float Eroded = Raw - Layer.Shape.EdgeErosion * 0.25f * (1.0f - Perlin3D(ShapedP * 3.8f));
	return FMath::Clamp(Eroded * HeightProfile * 1.45f, 0.0f, 1.0f);
}

FLinearColor FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(
	const FVector3f& RayDir,
	const FVector3f& SunDir,
	const FJWeatherCloudLayerConfig& Layer,
	EJWeatherCloudRenderMode RenderMode,
	float NightFactor,
	float Storminess,
	const FJWeatherCloudCellularAutomata* OptionalCA,
	const FJWeatherCloudVoxelGrid* OptionalVoxels)
{
	using namespace JWeatherCloudSimMath;

	const FVector3f D = RayDir.GetSafeNormal();
	const FVector3f S = SunDir.GetSafeNormal();
	if (!Layer.bEnabled || Layer.Shading.Opacity <= KINDA_SMALL_NUMBER || D.Z <= 0.01f)
	{
		return FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	}

	const float StormCurve = FMath::SmoothStep(0.05f, 1.0f, FMath::Clamp(Storminess, 0.0f, 1.0f));
	FJWeatherCloudLayerConfig EffectiveLayer = Layer;
	EffectiveLayer.Shape.Coverage = FMath::Lerp(Layer.Shape.Coverage, FMath::Max(Layer.Shape.Coverage, 0.90f), StormCurve * 0.80f);

	const float InvZ = 1.0f / FMath::Max(D.Z, 0.14f);
	const FVector3f BaseP(D.X * InvZ * 1.6f, D.Y * InvZ * 1.6f, 0.45f);

	float AccumAlpha = 0.0f;
	float SunLight = 0.5f;
	float HeightGrad = 0.5f;
	FVector3f Normal3D(0.0f, 0.0f, 1.0f);

	if (RenderMode == EJWeatherCloudRenderMode::Procedural2DLayers)
	{
		const float CenterD = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP, 0.48f, EffectiveLayer, OptionalCA, OptionalVoxels);
		const float SunOffsetD = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP + S * 0.22f, 0.58f, EffectiveLayer, OptionalCA, OptionalVoxels);
		const float Dx = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP + FVector3f(0.12f, 0.0f, 0.0f), 0.48f, EffectiveLayer, OptionalCA, OptionalVoxels) - CenterD;
		const float Dy = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP + FVector3f(0.0f, 0.12f, 0.0f), 0.48f, EffectiveLayer, OptionalCA, OptionalVoxels) - CenterD;
		AccumAlpha = CenterD;
		SunLight = FMath::Clamp(1.0f - SunOffsetD * EffectiveLayer.Shading.SelfShadowStrength * 0.85f + CenterD * 0.25f, 0.0f, 1.0f);
		HeightGrad = FMath::Clamp(CenterD * 0.85f + 0.15f, 0.0f, 1.0f);
		Normal3D = FVector3f(-Dx * 3.0f, -Dy * 3.0f, 0.8f).GetSafeNormal();
	}
	else if (RenderMode == EJWeatherCloudRenderMode::Stylized3D)
	{
		float Trans = 1.0f;
		float WeightedLight = 0.0f;
		float WeightedH = 0.0f;
		float WeightSum = 0.0f;
		constexpr int32 Steps = 6;
		for (int32 i = 0; i < Steps; ++i)
		{
			const float H = (static_cast<float>(i) + 0.5f) / static_cast<float>(Steps);
			const FVector3f SampleP(BaseP.X * (1.0f + H * 0.12f), BaseP.Y * (1.0f + H * 0.12f), H);
			const float Dens = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, SampleP, H, EffectiveLayer, OptionalCA, OptionalVoxels);
			if (Dens > 0.01f)
			{
				const float ShadowSample = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, SampleP + S * 0.25f, FMath::Clamp(H + 0.18f, 0.0f, 1.0f), EffectiveLayer, OptionalCA, OptionalVoxels);
				const float StepLight = FMath::Clamp(FMath::Exp(-ShadowSample * (1.2f + EffectiveLayer.Shading.SelfShadowStrength * 1.4f)) * 0.72f + H * 0.35f, 0.0f, 1.0f);
				const float StepA = 1.0f - FMath::Exp(-Dens * 1.35f);
				const float W = Trans * StepA;
				WeightedLight += StepLight * W;
				WeightedH += H * W;
				WeightSum += W;
				Trans *= (1.0f - StepA);
			}
		}
		AccumAlpha = 1.0f - Trans;
		SunLight = (WeightSum > 1e-4f) ? (WeightedLight / WeightSum) : 0.5f;
		HeightGrad = (WeightSum > 1e-4f) ? (WeightedH / WeightSum) : 0.5f;
		const float Gx = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP + FVector3f(0.14f, 0.0f, 0.0f), HeightGrad, EffectiveLayer, OptionalCA, OptionalVoxels)
			- EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP - FVector3f(0.14f, 0.0f, 0.0f), HeightGrad, EffectiveLayer, OptionalCA, OptionalVoxels);
		const float Gy = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP + FVector3f(0.0f, 0.14f, 0.0f), HeightGrad, EffectiveLayer, OptionalCA, OptionalVoxels)
			- EvaluateShapeDensity(EffectiveLayer.Shape.Shape, BaseP - FVector3f(0.0f, 0.14f, 0.0f), HeightGrad, EffectiveLayer, OptionalCA, OptionalVoxels);
		Normal3D = FVector3f(-Gx * 4.0f, -Gy * 4.0f, 0.65f + HeightGrad * 0.5f).GetSafeNormal();
	}
	else // Volumetric
	{
		float Trans = 1.0f;
		float Scatter = 0.0f;
		float WeightedH = 0.0f;
		float WeightSum = 0.0f;
		const float KeyDot = FMath::Clamp(FVector3f::DotProduct(D, S), -1.0f, 1.0f);
		const float HG = 0.5f + 0.5f * FMath::Pow(FMath::Clamp(KeyDot * 0.5f + 0.5f, 0.0f, 1.0f), 3.0f);
		constexpr int32 Steps = 10;
		for (int32 i = 0; i < Steps; ++i)
		{
			const float H = (static_cast<float>(i) + 0.5f) / static_cast<float>(Steps);
			const FVector3f SampleP(BaseP.X * (1.0f + H * 0.18f), BaseP.Y * (1.0f + H * 0.18f), H);
			const float Dens = EvaluateShapeDensity(EffectiveLayer.Shape.Shape, SampleP, H, EffectiveLayer, OptionalCA, OptionalVoxels);
			if (Dens > 0.005f)
			{
				float LightDepth = 0.0f;
				for (int32 li = 1; li <= 3; ++li)
				{
					const float Lt = static_cast<float>(li) * 0.18f;
					LightDepth += EvaluateShapeDensity(EffectiveLayer.Shape.Shape, SampleP + S * Lt, FMath::Clamp(H + Lt * 0.4f, 0.0f, 1.0f), EffectiveLayer, OptionalCA, OptionalVoxels);
				}
				const float Beer = FMath::Exp(-LightDepth * (0.9f + EffectiveLayer.Shading.SelfShadowStrength * 1.15f));
				const float Powder = 1.0f - FMath::Exp(-Dens * 2.5f);
				const float StepScatter = FMath::Clamp(Beer * (0.55f + 0.45f * Powder) * HG + H * 0.25f, 0.0f, 1.0f);
				const float StepA = 1.0f - FMath::Exp(-Dens * 0.95f);
				const float W = Trans * StepA;
				Scatter += StepScatter * W;
				WeightedH += H * W;
				WeightSum += W;
				Trans *= (1.0f - StepA);
			}
		}
		AccumAlpha = 1.0f - Trans;
		SunLight = (WeightSum > 1e-4f) ? FMath::Clamp(Scatter / WeightSum, 0.0f, 1.0f) : 0.5f;
		HeightGrad = (WeightSum > 1e-4f) ? (WeightedH / WeightSum) : 0.5f;
		Normal3D = FVector3f(S.X * 0.3f, S.Y * 0.3f, 0.9f).GetSafeNormal();
	}

	const float KeyDot = FMath::Clamp(FVector3f::DotProduct(D, S), 0.0f, 1.0f);
	const float Soft = FMath::Clamp(Layer.Shading.Softness, 0.0f, 1.0f);
	const float Bands = static_cast<float>(FMath::Clamp(Layer.Shading.Bands, 1, 12));
	const float NightScale = FMath::Lerp(1.0f, 0.38f, FMath::Clamp(NightFactor, 0.0f, 1.0f));

	const FLinearColor StormLit = FMath::Lerp(FLinearColor(0.46f, 0.50f, 0.58f, 1.0f), FLinearColor(0.14f, 0.18f, 0.30f, 1.0f), FMath::Clamp(NightFactor, 0.0f, 1.0f));
	const FLinearColor StormMid = FMath::Lerp(FLinearColor(0.22f, 0.26f, 0.34f, 1.0f), FLinearColor(0.06f, 0.08f, 0.16f, 1.0f), FMath::Clamp(NightFactor, 0.0f, 1.0f));
	const FLinearColor StormShad = FMath::Lerp(FLinearColor(0.07f, 0.09f, 0.15f, 1.0f), FLinearColor(0.02f, 0.03f, 0.07f, 1.0f), FMath::Clamp(NightFactor, 0.0f, 1.0f));

	const FLinearColor LitCol = FMath::Lerp(Layer.Shading.HighlightColor * NightScale, StormLit, StormCurve * 0.78f);
	const FLinearColor MidCol = FMath::Lerp(Layer.Shading.MidtoneColor * NightScale, StormMid, StormCurve * 0.84f);
	const FLinearColor ShadCol = FMath::Lerp(Layer.Shading.ShadowColor * NightScale, StormShad, StormCurve * 0.88f);

	auto EvalThreeTone = [&](float T) -> FLinearColor
	{
		const float C = FMath::Clamp(T, 0.0f, 1.0f);
		return (C < 0.5f)
			? FMath::Lerp(ShadCol, MidCol, C * 2.0f)
			: FMath::Lerp(MidCol, LitCol, (C - 0.5f) * 2.0f);
	};

	FLinearColor RGB = FLinearColor::White;
	float OutAlpha = AccumAlpha;

	switch (Layer.Shading.Shader)
	{
	case EJWeatherCloudShader::Realistic:
	{
		RGB = EvalThreeTone(FMath::Clamp(SunLight * 0.85f + HeightGrad * 0.15f, 0.0f, 1.0f));
		break;
	}
	case EJWeatherCloudShader::Anime:
	{
		const float T1 = FMath::SmoothStep(0.24f - Soft * 0.12f, 0.44f + Soft * 0.12f, SunLight);
		const float T2 = FMath::SmoothStep(0.58f - Soft * 0.12f, 0.78f + Soft * 0.12f, SunLight);
		RGB = FMath::Lerp(FMath::Lerp(ShadCol, MidCol, T1), LitCol * 1.08f, T2);
		OutAlpha = FMath::SmoothStep(0.18f - Soft * 0.12f, 0.28f + Soft * 0.22f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::CelShading:
	{
		const float Q = QuantizeBand(SunLight, FMath::Max(Bands, 2.0f), Soft * 0.35f);
		RGB = EvalThreeTone(Q);
		OutAlpha = FMath::SmoothStep(0.24f - Soft * 0.10f, 0.28f + Soft * 0.12f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::SoftToon:
	{
		const float Wrapped = FMath::Clamp(SunLight * 0.75f + 0.25f * FMath::Clamp(FVector3f::DotProduct(Normal3D, S) * 0.5f + 0.5f, 0.0f, 1.0f), 0.0f, 1.0f);
		const float Q = QuantizeBand(Wrapped, FMath::Max(Bands, 2.0f), FMath::Clamp(Soft * 0.75f + 0.25f, 0.25f, 0.95f));
		RGB = EvalThreeTone(Q) * 1.04f;
		OutAlpha = FMath::SmoothStep(0.14f, 0.42f + Soft * 0.20f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::FlatToon:
	{
		const float Step = FMath::SmoothStep(0.46f - Soft * 0.05f, 0.50f + Soft * 0.05f, SunLight);
		RGB = FMath::Lerp(ShadCol, LitCol, Step);
		OutAlpha = FMath::SmoothStep(0.28f, 0.31f + Soft * 0.04f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::Outlined:
	{
		const float Q = QuantizeBand(SunLight, FMath::Max(Bands, 2.0f), Soft * 0.30f);
		RGB = EvalThreeTone(Q);
		OutAlpha = FMath::SmoothStep(0.22f, 0.28f + Soft * 0.08f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::RimLight:
	{
		const float Core = FMath::Clamp(SunLight * 0.65f, 0.0f, 1.0f);
		RGB = FMath::Lerp(ShadCol * 0.78f, MidCol, Core);
		const float ExtraRim = FMath::Pow(FMath::Clamp(1.0f - AccumAlpha * 0.7f, 0.0f, 1.0f), 1.5f) * (0.45f + 0.55f * KeyDot);
		RGB += Layer.Shading.RimColor * (ExtraRim * FMath::Max(Layer.Shading.RimIntensity, 1.15f) * 1.35f);
		break;
	}
	case EJWeatherCloudShader::Gradient:
	{
		const float G = FMath::Clamp(HeightGrad * 0.72f + KeyDot * 0.28f, 0.0f, 1.0f);
		RGB = EvalThreeTone(G);
		break;
	}
	case EJWeatherCloudShader::LowPoly:
	{
		const FVector3f QuantN = FVector3f(
			FMath::FloorToFloat(Normal3D.X * 3.0f + 0.5f) / 3.0f,
			FMath::FloorToFloat(Normal3D.Y * 3.0f + 0.5f) / 3.0f,
			FMath::FloorToFloat(Normal3D.Z * 3.0f + 0.5f) / 3.0f).GetSafeNormal();
		const float FacetL = FMath::Clamp(FVector3f::DotProduct(QuantN, S) * 0.65f + 0.45f, 0.0f, 1.0f);
		RGB = EvalThreeTone(QuantizeBand(FacetL, FMath::Max(Bands, 3.0f), 0.02f));
		OutAlpha = FMath::SmoothStep(0.25f, 0.29f, AccumAlpha);
		break;
	}
	case EJWeatherCloudShader::Posterized:
	{
		const FLinearColor Base = EvalThreeTone(SunLight);
		const float Levels = FMath::Max(Bands, 2.0f);
		RGB = FLinearColor(
			QuantizeBand(Base.R, Levels, Soft * 0.15f),
			QuantizeBand(Base.G, Levels, Soft * 0.15f),
			QuantizeBand(Base.B, Levels, Soft * 0.15f),
			1.0f);
		OutAlpha = FMath::SmoothStep(0.24f, 0.29f, AccumAlpha);
		break;
	}
	default:
		break;
	}

	// Composable Rim Light pass (applies on top of ANY shader when RimIntensity > 0)
	if (Layer.Shading.RimIntensity > KINDA_SMALL_NUMBER)
	{
		const float RimWidth = FMath::Clamp(Layer.Shading.RimWidth, 0.05f, 1.0f);
		const float EdgeProx = FMath::Clamp(1.0f - FMath::Abs(AccumAlpha - 0.35f) / FMath::Max(RimWidth, 0.08f), 0.0f, 1.0f);
		const float RimBoost = EdgeProx * FMath::Pow(FMath::Clamp(KeyDot * 0.7f + 0.3f, 0.0f, 1.0f), 2.5f) * Layer.Shading.RimIntensity;
		RGB += Layer.Shading.RimColor * (RimBoost * 0.65f);
	}

	// Composable Outline pass (applies on top of ANY shader when OutlineWidth > 0, or automatically on Outlined shader)
	const float EffOutlineWidth = (Layer.Shading.Shader == EJWeatherCloudShader::Outlined)
		? FMath::Max(Layer.Shading.OutlineWidth, 0.38f)
		: Layer.Shading.OutlineWidth;
	if (EffOutlineWidth > KINDA_SMALL_NUMBER)
	{
		const float HalfBand = FMath::Lerp(0.02f, 0.18f, FMath::Clamp(EffOutlineWidth, 0.0f, 1.0f));
		const float OutlineMask = 1.0f - FMath::SmoothStep(0.0f, HalfBand, FMath::Abs(AccumAlpha - 0.28f));
		RGB = FMath::Lerp(RGB, Layer.Shading.OutlineColor, OutlineMask * 0.92f);
		OutAlpha = FMath::Max(OutAlpha, OutlineMask * 0.95f);
	}

	const float HorizonFade = FMath::SmoothStep(0.01f, 0.14f, D.Z);
	OutAlpha = FMath::Clamp(OutAlpha * Layer.Shading.Opacity * HorizonFade, 0.0f, 1.0f);
	return FLinearColor(RGB.R, RGB.G, RGB.B, OutAlpha);
}

FJWeatherSkyTimeOfDayPalette FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(
	const FJWeatherStylizedFragment& Stylized,
	float SunElevationDegrees,
	float TimeOfDayHours)
{
	FJWeatherSkyTimeOfDayPalette Base;
	Base.HorizonColor = Stylized.HorizonColor;
	Base.MiddleColor  = Stylized.MiddleColor;
	Base.ZenithColor  = Stylized.ZenithColor;
	Base.SunColor     = Stylized.SunDiscColor;
	Base.SunGlowColor = Stylized.SunGlowColor;

	if (!Stylized.bUseTimeOfDayPalettes)
	{
		return Base;
	}

	const float NightWeight = 1.0f - FMath::SmoothStep(-8.0f, 5.0f, SunElevationDegrees);
	const float TwilightWeight = FMath::Clamp(1.0f - FMath::Abs(SunElevationDegrees - 8.0f) / 16.0f, 0.0f, 1.0f) * (1.0f - NightWeight);
	const bool bIsMorning = (FMath::Fmod(FMath::Max(TimeOfDayHours, 0.0f), 24.0f) < 12.0f);

	// Daytime uses the user's explicit Horizon/Middle/Zenith/Sun colors blended with DayPalette
	FJWeatherSkyTimeOfDayPalette Result = Base;
	const FJWeatherSkyTimeOfDayPalette& TwilightTarget = bIsMorning ? Stylized.DawnPalette : Stylized.SunsetPalette;
	Result.BlendWith(TwilightTarget, TwilightWeight);
	Result.BlendWith(Stylized.NightPalette, NightWeight);
	return Result;
}

FLinearColor FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(
	const FVector3f& RayDir,
	const FVector3f& SunDir,
	const FJWeatherStylizedFragment& Stylized,
	float NightFactor,
	float Storminess)
{
	using namespace JWeatherCloudSimMath;

	const FVector3f D = RayDir.GetSafeNormal();
	const FVector3f S = SunDir.GetSafeNormal();
	const float Elev = FMath::Clamp(D.Z, 0.0f, 1.0f);
	const float SunDot = FMath::Clamp(FVector3f::DotProduct(D, S), -1.0f, 1.0f);
	const float SunAng = FMath::Acos(SunDot);
	const float Night = FMath::Clamp(NightFactor, 0.0f, 1.0f);
	const float DayAmt = 1.0f - Night;
	const float StormCurve = FMath::SmoothStep(0.05f, 1.0f, FMath::Clamp(Storminess, 0.0f, 1.0f));
	const float StormDim = FMath::Lerp(1.0f, 0.52f, StormCurve * DayAmt);
	const float StormSunDim = FMath::Pow(FMath::Max(1.0f - StormCurve, 0.0f), 2.2f);

	const float StopA = FMath::Clamp(static_cast<float>(Stylized.GradientPositions.X), 0.02f, 0.85f);
	const float StopB = FMath::Clamp(static_cast<float>(Stylized.GradientPositions.Y), StopA + 0.05f, 0.98f);
	const float Soft = FMath::Clamp(Stylized.GradientSoftness, 0.0f, 1.0f);

	auto Sample3Stop = [&](float T, const FLinearColor& H, const FLinearColor& M, const FLinearColor& Z) -> FLinearColor
	{
		const float MidBlend = FMath::SmoothStep(FMath::Max(0.0f, StopA - Soft * 0.15f), FMath::Min(1.0f, StopA + Soft * 0.25f + 0.05f), T);
		const float ZenBlend = FMath::SmoothStep(FMath::Max(0.0f, StopB - Soft * 0.18f), FMath::Min(1.0f, StopB + Soft * 0.28f + 0.05f), T);
		return FMath::Lerp(FMath::Lerp(H, M, MidBlend), Z, ZenBlend);
	};

	const FLinearColor HCol = Stylized.HorizonColor;
	const FLinearColor MCol = Stylized.MiddleColor;
	const FLinearColor ZCol = Stylized.ZenithColor;

	FLinearColor SkyRGB = FLinearColor::Black;
	const EJWeatherSkyStyle Style = Stylized.ResolveEffectiveSkyStyle();

	switch (Style)
	{
	case EJWeatherSkyStyle::Physical:
	{
		// Rayleigh-like physical sky approximation
		const float Rayleigh = FMath::Pow(FMath::Max(1.0f - Elev, 1e-4f), 2.4f);
		SkyRGB = FMath::Lerp(FLinearColor(0.06f, 0.19f, 0.58f, 1.0f), FLinearColor(0.55f, 0.72f, 0.94f, 1.0f), Rayleigh);
		break;
	}
	case EJWeatherSkyStyle::Anime:
	{
		const float T = 1.0f - FMath::Pow(FMath::Max(1.0f - Elev, 1e-4f), FMath::Max(Stylized.HorizonExponent * 0.55f, 0.25f));
		SkyRGB = Sample3Stop(T, HCol, MCol, ZCol);
		const float Airglow = FMath::Exp(-Elev * 6.0f) * (0.14f + 0.18f * FMath::Pow(FMath::Max(SunDot, 0.0f), 3.0f));
		SkyRGB += Stylized.SunGlowColor * (Airglow * Stylized.SunGlow * DayAmt);
		break;
	}
	case EJWeatherSkyStyle::Toon:
	{
		const float Raw = 1.0f - FMath::Pow(FMath::Max(1.0f - Elev, 1e-4f), FMath::Max(Stylized.HorizonExponent * 0.5f, 0.25f));
		const float Q = QuantizeBand(Raw, Stylized.SkyBandCount, Stylized.SkyBandSoftness);
		SkyRGB = Sample3Stop(Q, HCol, MCol, ZCol);
		break;
	}
	case EJWeatherSkyStyle::CelSky:
	{
		const float Q = QuantizeBand(Elev, FMath::Max(Stylized.SkyBandCount - 1.0f, 3.0f), FMath::Clamp(Stylized.SkyBandSoftness * 0.35f, 0.005f, 0.12f));
		SkyRGB = Sample3Stop(Q, HCol * 1.12f, MCol * 1.05f, ZCol * 0.88f);
		break;
	}
	case EJWeatherSkyStyle::Gradient:
	{
		SkyRGB = Sample3Stop(Elev, HCol, MCol, ZCol);
		break;
	}
	case EJWeatherSkyStyle::Fantasy:
	{
		const float T = Elev;
		const FLinearColor Iridescent(
			0.55f + 0.45f * FMath::Sin(D.X * 2.5f + Elev * 4.5f),
			0.35f + 0.40f * FMath::Cos(D.Y * 2.2f + Elev * 3.8f),
			0.82f + 0.18f * FMath::Sin((D.X + D.Y) * 2.0f),
			1.0f);
		SkyRGB = FMath::Lerp(Sample3Stop(T, HCol, MCol, ZCol), Iridescent * MCol * 1.35f, 0.28f);
		break;
	}
	case EJWeatherSkyStyle::Minimalist:
	{
		const float CleanT = FMath::SmoothStep(0.0f, 0.85f, Elev);
		const FLinearColor SoftH = FMath::Lerp(HCol, FLinearColor(0.92f, 0.94f, 0.96f, 1.0f), 0.38f);
		const FLinearColor SoftZ = FMath::Lerp(ZCol, FLinearColor(0.55f, 0.68f, 0.82f, 1.0f), 0.45f);
		SkyRGB = FMath::Lerp(SoftH, SoftZ, CleanT);
		break;
	}
	default:
		break;
	}

	// Storm atmospheric desaturation & overcast slate blend (zero effect when Storminess <= 0.05)
	if (StormCurve > KINDA_SMALL_NUMBER)
	{
		const float SkyLum = SkyRGB.GetLuminance();
		const FLinearColor Desat(SkyLum * 0.90f, SkyLum * 0.94f, SkyLum * 1.02f, 1.0f);
		const FLinearColor StormZen = FMath::Lerp(FLinearColor(0.08f, 0.10f, 0.15f, 1.0f), FLinearColor(0.015f, 0.020f, 0.038f, 1.0f), Night);
		const FLinearColor StormHor = FMath::Lerp(FLinearColor(0.22f, 0.25f, 0.31f, 1.0f), FLinearColor(0.032f, 0.042f, 0.068f, 1.0f), Night);
		const FLinearColor StormSlate = FMath::Lerp(StormHor, StormZen, FMath::Pow(Elev, 0.65f));
		SkyRGB = FMath::Lerp(FMath::Lerp(SkyRGB, Desat, StormCurve * 0.85f), StormSlate, StormCurve * 0.82f) * StormDim;
	}

	// Sun disc, halo & glow (suppressed smoothly behind overcast storm deck)
	const float DiscMask = 1.0f - FMath::SmoothStep(Stylized.SunDiscSize * 0.85f, Stylized.SunDiscSize * 1.15f, SunAng);
	const float HaloRing = FMath::Exp(-FMath::Square((SunAng - Stylized.SunDiscSize * 2.4f) / FMath::Max(Stylized.SunDiscSize * 0.9f, 0.01f)));
	const float WideGlow = FMath::Exp(-SunAng * 3.2f);
	SkyRGB = SkyRGB
		+ (Stylized.SunDiscColor * (DiscMask * Stylized.SunDisc * 2.0f)
		+ Stylized.SunGlowColor * (HaloRing * Stylized.SunHalo * 0.65f + WideGlow * Stylized.SunGlow * 0.45f)) * (DayAmt * StormSunDim);

	if (D.Z < 0.0f)
	{
		SkyRGB = FMath::Lerp(SkyRGB, Stylized.NadirColor, FMath::Clamp(-D.Z * 4.0f, 0.0f, 1.0f));
	}
	SkyRGB.A = 1.0f;
	return SkyRGB;
}
