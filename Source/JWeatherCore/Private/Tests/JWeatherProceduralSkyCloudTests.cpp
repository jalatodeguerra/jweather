// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Data/JWeatherBlueprintLibrary.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherGameplayTags.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MaterialShared.h"
#include "Misc/AutomationTest.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Modules/JWeatherStylizedSkyModule.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "RHI.h"
#include "Simulation/JWeatherCloudGeneratorSim.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"

namespace JWeatherProceduralTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static TArray<FVector3f> BuildSampleRays()
	{
		TArray<FVector3f> Rays;
		for (int32 iy = 0; iy < 4; ++iy)
		{
			const float Elev = FMath::Lerp(0.14f, 0.82f, static_cast<float>(iy) / 3.0f);
			for (int32 ix = 0; ix < 6; ++ix)
			{
				const float Az = FMath::Lerp(-1.2f, 1.2f, static_cast<float>(ix) / 5.0f);
				const float CosE = FMath::Sqrt(FMath::Max(1.0f - Elev * Elev, 0.01f));
				Rays.Add(FVector3f(FMath::Cos(Az) * CosE, FMath::Sin(Az) * CosE, Elev).GetSafeNormal());
			}
		}
		return Rays;
	}

	static float ComputeSignatureDiff(const TArray<FLinearColor>& A, const TArray<FLinearColor>& B)
	{
		const int32 N = FMath::Min(A.Num(), B.Num());
		if (N == 0)
		{
			return 0.0f;
		}
		double Acc = 0.0;
		for (int32 i = 0; i < N; ++i)
		{
			Acc += FMath::Abs(A[i].R - B[i].R)
				+ FMath::Abs(A[i].G - B[i].G)
				+ FMath::Abs(A[i].B - B[i].B)
				+ FMath::Abs(A[i].A - B[i].A);
		}
		return static_cast<float>(Acc / static_cast<double>(N));
	}
}

// -----------------------------------------------------------------------------
// 1. All 140 (14 Shapes x 10 Cloud Shaders) Orthogonal Pairings — No Silent Aliases
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralAll140PairingsTest,
	"JWeather.Procedural.All140ShapeShaderPairings",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralAll140PairingsTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherProceduralTestHelpers;

	const TArray<FVector3f> Rays = BuildSampleRays();
	const FVector3f SunDir = FVector3f(0.55f, 0.35f, 0.75f).GetSafeNormal();

	constexpr int32 NumShapes = 14;
	constexpr int32 NumShaders = 10;

	TArray<TArray<FLinearColor>> ShapeSignatures;
	ShapeSignatures.SetNum(NumShapes);
	TArray<TArray<FLinearColor>> ShaderSignatures;
	ShaderSignatures.SetNum(NumShaders);

	int32 ValidPairings = 0;
	for (int32 ShapeIdx = 0; ShapeIdx < NumShapes; ++ShapeIdx)
	{
		for (int32 ShaderIdx = 0; ShaderIdx < NumShaders; ++ShaderIdx)
		{
			FJWeatherCloudLayerConfig Layer;
			Layer.bEnabled = true;
			Layer.Shape.Shape = static_cast<EJWeatherCloudShape>(ShapeIdx);
			Layer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			Layer.Shape.Coverage = 0.62f;
			Layer.Shape.Seed = 11.0f;
			Layer.Shape.PuffCount = 10;
			Layer.Shading.Shader = static_cast<EJWeatherCloudShader>(ShaderIdx);
			Layer.Shading.Bands = 3;
			Layer.Shading.Softness = 0.18f;
			Layer.Shading.Opacity = 1.0f;

			TArray<FLinearColor> Samples;
			Samples.Reserve(Rays.Num());
			bool bAllFinite = true;
			float MaxAlpha = 0.0f;

			for (const FVector3f& Ray : Rays)
			{
				const FLinearColor C = FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(
					Ray, SunDir, Layer, EJWeatherCloudRenderMode::Stylized3D, 0.0f, 0.0f);
				if (!FMath::IsFinite(C.R) || !FMath::IsFinite(C.G) || !FMath::IsFinite(C.B) || !FMath::IsFinite(C.A))
				{
					bAllFinite = false;
				}
				MaxAlpha = FMath::Max(MaxAlpha, C.A);
				Samples.Add(C);
			}

			TestTrue(FString::Printf(TEXT("Pairing[%d,%d].Finite"), ShapeIdx, ShaderIdx), bAllFinite);
			TestTrue(FString::Printf(TEXT("Pairing[%d,%d].HasVisibleCloud (MaxA=%.4f)"), ShapeIdx, ShaderIdx, MaxAlpha), MaxAlpha > 0.01f);

			if (bAllFinite && MaxAlpha > 0.01f)
			{
				++ValidPairings;
			}

			// Collect canonical signatures: all 14 shapes under Anime shader, all 10 shaders under ClassicCumulus shape
			if (ShaderIdx == static_cast<int32>(EJWeatherCloudShader::Anime))
			{
				ShapeSignatures[ShapeIdx] = Samples;
			}
			if (ShapeIdx == static_cast<int32>(EJWeatherCloudShape::ClassicCumulus))
			{
				ShaderSignatures[ShaderIdx] = Samples;
			}
		}
	}

	TestEqual(TEXT("All140PairingsValid"), ValidPairings, 140);

	// Verify all 14 shapes are pairwise distinct (zero silent aliases)
	for (int32 A = 0; A < NumShapes; ++A)
	{
		for (int32 B = A + 1; B < NumShapes; ++B)
		{
			const float Diff = ComputeSignatureDiff(ShapeSignatures[A], ShapeSignatures[B]);
			TestTrue(FString::Printf(TEXT("ShapeDistinct[%d vs %d] diff=%.5f"), A, B, Diff), Diff > 1e-3f);
		}
	}

	// Verify all 10 cloud shaders are pairwise distinct (zero silent aliases)
	for (int32 A = 0; A < NumShaders; ++A)
	{
		for (int32 B = A + 1; B < NumShaders; ++B)
		{
			const float Diff = ComputeSignatureDiff(ShaderSignatures[A], ShaderSignatures[B]);
			TestTrue(FString::Printf(TEXT("ShaderDistinct[%d vs %d] diff=%.5f"), A, B, Diff), Diff > 1e-3f);
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 2. Persistence on Switch & Free Multi-Layer Mixing (Bubble+FlatToon + Cirrus+Anime)
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralPersistenceAndMixingTest,
	"JWeather.Procedural.PersistenceAndFreeMixing",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralPersistenceAndMixingTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-4f;

	FJWeatherState State;
	FJWeatherCloudLayerConfig LayerA;
	LayerA.LayerName = TEXT("BubbleFlatToon");
	LayerA.Shape.Shape = EJWeatherCloudShape::Bubble;
	LayerA.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::Metaballs;
	LayerA.Shape.Seed = 77.0f;
	LayerA.Shape.Coverage = 0.64f;
	LayerA.Shape.PuffCount = 14;
	LayerA.Shape.Size = 1.35f;
	LayerA.Shape.Roundness = 0.91f;
	LayerA.Shape.AltitudeKm = 2.0f;
	LayerA.Shading.Shader = EJWeatherCloudShader::FlatToon;
	LayerA.Shading.HighlightColor = FLinearColor(0.95f, 0.92f, 0.81f, 1.0f);
	LayerA.Shading.MidtoneColor = FLinearColor(0.71f, 0.68f, 0.85f, 1.0f);
	LayerA.Shading.ShadowColor = FLinearColor(0.22f, 0.31f, 0.58f, 1.0f);
	LayerA.Shading.Bands = 5;
	LayerA.Shading.Softness = 0.14f;
	LayerA.Shading.OutlineWidth = 0.37f;
	LayerA.Shading.RimIntensity = 1.42f;
	LayerA.Shading.RimWidth = 0.44f;
	LayerA.Shading.Opacity = 0.88f;
	LayerA.Shading.SelfShadowStrength = 1.15f;

	FJWeatherCloudLayerConfig LayerB;
	LayerB.LayerName = TEXT("CirrusAnime");
	LayerB.Shape.Shape = EJWeatherCloudShape::Cirrus;
	LayerB.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::FractalNoise;
	LayerB.Shape.AltitudeKm = 7.8f;
	LayerB.Shading.Shader = EJWeatherCloudShader::Anime;

	UJWeatherBlueprintLibrary::AddOrUpdateCloudLayer(State, -1, LayerA);
	UJWeatherBlueprintLibrary::AddOrUpdateCloudLayer(State, -1, LayerB);

	// 1) Switching Layer 0 Shape across all 14 shapes MUST preserve all Shading settings
	for (int32 ShapeIdx = 0; ShapeIdx < 14; ++ShapeIdx)
	{
		UJWeatherBlueprintLibrary::SetCloudLayerShape(State, 0, static_cast<EJWeatherCloudShape>(ShapeIdx));
		const FJWeatherStylizedFragment* F = State.FindFragment<FJWeatherStylizedFragment>();
		TestNotNull(TEXT("FragmentValidAfterShapeSwitch"), F);
		if (F && F->CloudLayers.IsValidIndex(0))
		{
			const FJWeatherCloudLayerShadingSettings& S = F->CloudLayers[0].Shading;
			TestEqual(TEXT("ShapeSwitch.ShaderPreserved"), static_cast<uint8>(S.Shader), static_cast<uint8>(EJWeatherCloudShader::FlatToon));
			TestTrue(TEXT("ShapeSwitch.HighlightPreserved"), S.HighlightColor.Equals(LayerA.Shading.HighlightColor, Tol));
			TestTrue(TEXT("ShapeSwitch.MidtonePreserved"), S.MidtoneColor.Equals(LayerA.Shading.MidtoneColor, Tol));
			TestTrue(TEXT("ShapeSwitch.ShadowPreserved"), S.ShadowColor.Equals(LayerA.Shading.ShadowColor, Tol));
			TestEqual(TEXT("ShapeSwitch.BandsPreserved"), S.Bands, 5);
			TestEqual(TEXT("ShapeSwitch.SoftnessPreserved"), S.Softness, 0.14f, Tol);
			TestEqual(TEXT("ShapeSwitch.OutlineWidthPreserved"), S.OutlineWidth, 0.37f, Tol);
			TestEqual(TEXT("ShapeSwitch.RimIntensityPreserved"), S.RimIntensity, 1.42f, Tol);
			TestEqual(TEXT("ShapeSwitch.OpacityPreserved"), S.Opacity, 0.88f, Tol);
		}
	}

	// Restore Bubble shape on Layer 0
	UJWeatherBlueprintLibrary::SetCloudLayerShape(State, 0, EJWeatherCloudShape::Bubble);

	// 2) Switching Layer 0 Shader across all 10 shaders MUST preserve all Shape settings
	for (int32 ShaderIdx = 0; ShaderIdx < 10; ++ShaderIdx)
	{
		UJWeatherBlueprintLibrary::SetCloudLayerShader(State, 0, static_cast<EJWeatherCloudShader>(ShaderIdx));
		const FJWeatherStylizedFragment* F = State.FindFragment<FJWeatherStylizedFragment>();
		if (F && F->CloudLayers.IsValidIndex(0))
		{
			const FJWeatherCloudLayerShapeSettings& Sh = F->CloudLayers[0].Shape;
			TestEqual(TEXT("ShaderSwitch.ShapePreserved"), static_cast<uint8>(Sh.Shape), static_cast<uint8>(EJWeatherCloudShape::Bubble));
			TestEqual(TEXT("ShaderSwitch.GenMethodPreserved"), static_cast<uint8>(Sh.GenerationMethod), static_cast<uint8>(EJWeatherCloudGenerationMethod::Metaballs));
			TestEqual(TEXT("ShaderSwitch.SeedPreserved"), Sh.Seed, 77.0f, Tol);
			TestEqual(TEXT("ShaderSwitch.CoveragePreserved"), Sh.Coverage, 0.64f, Tol);
			TestEqual(TEXT("ShaderSwitch.PuffCountPreserved"), Sh.PuffCount, 14);
			TestEqual(TEXT("ShaderSwitch.SizePreserved"), Sh.Size, 1.35f, Tol);
			TestEqual(TEXT("ShaderSwitch.RoundnessPreserved"), Sh.Roundness, 0.91f, Tol);
			TestEqual(TEXT("ShaderSwitch.AltitudePreserved"), Sh.AltitudeKm, 2.0f, Tol);
		}
	}
	UJWeatherBlueprintLibrary::SetCloudLayerShader(State, 0, EJWeatherCloudShader::FlatToon);

	// 3) Switching Sky Style across all 7 styles MUST preserve both cloud layers intact
	for (int32 SkyIdx = 0; SkyIdx < 7; ++SkyIdx)
	{
		UJWeatherBlueprintLibrary::SetSkyStylePreservingClouds(State, static_cast<EJWeatherSkyStyle>(SkyIdx));
		const FJWeatherStylizedFragment* F = State.FindFragment<FJWeatherStylizedFragment>();
		TestNotNull(TEXT("FragmentValidAfterSkySwitch"), F);
		if (F)
		{
			TestEqual(TEXT("SkySwitch.EffectiveSkyStyle"), static_cast<uint8>(F->ResolveEffectiveSkyStyle()), static_cast<uint8>(SkyIdx));
			TestEqual(TEXT("SkySwitch.LayerCountPreserved"), F->CloudLayers.Num(), 2);
			if (F->CloudLayers.Num() == 2)
			{
				TestEqual(TEXT("SkySwitch.Layer0Shape"), static_cast<uint8>(F->CloudLayers[0].Shape.Shape), static_cast<uint8>(EJWeatherCloudShape::Bubble));
				TestEqual(TEXT("SkySwitch.Layer0Shader"), static_cast<uint8>(F->CloudLayers[0].Shading.Shader), static_cast<uint8>(EJWeatherCloudShader::FlatToon));
				TestEqual(TEXT("SkySwitch.Layer1Shape"), static_cast<uint8>(F->CloudLayers[1].Shape.Shape), static_cast<uint8>(EJWeatherCloudShape::Cirrus));
				TestEqual(TEXT("SkySwitch.Layer1Shader"), static_cast<uint8>(F->CloudLayers[1].Shading.Shader), static_cast<uint8>(EJWeatherCloudShader::Anime));
			}
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 3. All 7 Sky Styles Distinctness, Time-of-Day Palettes & Weather Adaptation
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralSkyStylesAndToDTest,
	"JWeather.Procedural.All7SkyStylesAndTimeOfDay",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralSkyStylesAndToDTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherProceduralTestHelpers;

	const TArray<FVector3f> Rays = BuildSampleRays();
	const FVector3f SunDir = FVector3f(0.55f, 0.35f, 0.75f).GetSafeNormal();

	TArray<TArray<FLinearColor>> SkySignatures;
	SkySignatures.SetNum(7);

	for (int32 SkyIdx = 0; SkyIdx < 7; ++SkyIdx)
	{
		FJWeatherStylizedFragment Frag;
		Frag.SkyStyle = static_cast<EJWeatherSkyStyle>(SkyIdx);
		Frag.bUseTimeOfDayPalettes = false;
		Frag.SkyBandCount = 5.0f;
		Frag.SkyBandSoftness = 0.08f;

		for (const FVector3f& Ray : Rays)
		{
			const FLinearColor C = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(Ray, SunDir, Frag, 0.0f, 0.0f);
			TestTrue(FString::Printf(TEXT("Sky[%d].Finite"), SkyIdx), FMath::IsFinite(C.R) && FMath::IsFinite(C.G) && FMath::IsFinite(C.B));
			SkySignatures[SkyIdx].Add(C);
		}
	}

	for (int32 A = 0; A < 7; ++A)
	{
		for (int32 B = A + 1; B < 7; ++B)
		{
			const float Diff = ComputeSignatureDiff(SkySignatures[A], SkySignatures[B]);
			TestTrue(FString::Printf(TEXT("SkyStyleDistinct[%d vs %d] diff=%.5f"), A, B, Diff), Diff > 5e-3f);
		}
	}

	// Verify Dawn / Day / Sunset / Night Time-of-Day palette progression
	FJWeatherStylizedFragment ToDFrag;
	ToDFrag.SkyStyle = EJWeatherSkyStyle::Anime;
	ToDFrag.bUseTimeOfDayPalettes = true;
	const FJWeatherSkyTimeOfDayPalette DawnP = FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(ToDFrag, 6.0f, 6.0f);
	const FJWeatherSkyTimeOfDayPalette DayP = FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(ToDFrag, 55.0f, 12.0f);
	const FJWeatherSkyTimeOfDayPalette SunsetP = FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(ToDFrag, 6.0f, 18.0f);
	const FJWeatherSkyTimeOfDayPalette NightP = FJWeatherProceduralCloudEvaluator::ResolveSkyPaletteForTimeOfDay(ToDFrag, -18.0f, 0.0f);

	TestTrue(TEXT("ToD.SunsetWarmerThanDay"), SunsetP.HorizonColor.R > DayP.HorizonColor.R + 0.25f);
	TestTrue(TEXT("ToD.DawnDistinctFromSunset"), !DawnP.HorizonColor.Equals(SunsetP.HorizonColor, 0.05f));
	TestTrue(TEXT("ToD.NightDarkerThanDay"), NightP.ZenithColor.GetLuminance() < DayP.ZenithColor.GetLuminance() * 0.25f);

	// Storm darkening coherence
	const FLinearColor ClearNoon = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(FVector3f(0.0f, 0.0f, 0.8f), SunDir, ToDFrag, 0.0f, 0.0f);
	const FLinearColor StormNoon = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(FVector3f(0.0f, 0.0f, 0.8f), SunDir, ToDFrag, 0.0f, 0.9f);
	TestTrue(TEXT("Weather.StormDarkensSky"), StormNoon.GetLuminance() < ClearNoon.GetLuminance() * 0.75f);

	return true;
}

// -----------------------------------------------------------------------------
// 4. Composable Rim Light & Outline on Top of Other Cloud Shaders
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralComposableRimOutlineTest,
	"JWeather.Procedural.ComposableRimAndOutline",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralComposableRimOutlineTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherProceduralTestHelpers;

	const TArray<FVector3f> Rays = BuildSampleRays();
	const FVector3f SunDir = FVector3f(0.55f, 0.35f, 0.75f).GetSafeNormal();

	const EJWeatherCloudShader HostShaders[] = {
		EJWeatherCloudShader::Anime,
		EJWeatherCloudShader::FlatToon,
		EJWeatherCloudShader::Gradient,
		EJWeatherCloudShader::LowPoly
	};

	for (EJWeatherCloudShader HostShader : HostShaders)
	{
		FJWeatherCloudLayerConfig BaseLayer;
		BaseLayer.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
		BaseLayer.Shape.Coverage = 0.60f;
		BaseLayer.Shading.Shader = HostShader;
		BaseLayer.Shading.RimIntensity = 0.0f;
		BaseLayer.Shading.OutlineWidth = 0.0f;

		FJWeatherCloudLayerConfig WithOutline = BaseLayer;
		WithOutline.Shading.OutlineWidth = 0.55f;
		WithOutline.Shading.OutlineColor = FLinearColor(0.05f, 0.05f, 0.12f, 1.0f);

		FJWeatherCloudLayerConfig WithRim = BaseLayer;
		WithRim.Shading.RimIntensity = 2.0f;
		WithRim.Shading.RimWidth = 0.55f;
		WithRim.Shading.RimColor = FLinearColor(1.0f, 0.90f, 0.45f, 1.0f);

		FJWeatherCloudLayerConfig WithBoth = WithOutline;
		WithBoth.Shading.RimIntensity = 2.0f;
		WithBoth.Shading.RimWidth = 0.55f;
		WithBoth.Shading.RimColor = FLinearColor(1.0f, 0.90f, 0.45f, 1.0f);

		TArray<FLinearColor> BaseS, OutS, RimS, BothS;
		for (const FVector3f& Ray : Rays)
		{
			BaseS.Add(FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(Ray, SunDir, BaseLayer, EJWeatherCloudRenderMode::Stylized3D));
			OutS.Add(FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(Ray, SunDir, WithOutline, EJWeatherCloudRenderMode::Stylized3D));
			RimS.Add(FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(Ray, SunDir, WithRim, EJWeatherCloudRenderMode::Stylized3D));
			BothS.Add(FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(Ray, SunDir, WithBoth, EJWeatherCloudRenderMode::Stylized3D));
		}

		TestTrue(FString::Printf(TEXT("ComposableOutlineOnShader[%d]"), static_cast<int32>(HostShader)), ComputeSignatureDiff(BaseS, OutS) > 1e-3f);
		TestTrue(FString::Printf(TEXT("ComposableRimOnShader[%d]"), static_cast<int32>(HostShader)), ComputeSignatureDiff(BaseS, RimS) > 1e-3f);
		TestTrue(FString::Printf(TEXT("ComposableBothDistinctFromSingle[%d]"), static_cast<int32>(HostShader)), ComputeSignatureDiff(OutS, BothS) > 1e-3f);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 5. All 9 Generation Methods (incl. CA Formation/Dissipation, Voxel Grid, Mesh Displacement)
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralAll9GenMethodsTest,
	"JWeather.Procedural.All9GenerationMethods",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralAll9GenMethodsTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherProceduralTestHelpers;

	// A. Cellular Automata real formation & dissipation verification
	{
		FJWeatherCloudCellularAutomata GrowCA;
		GrowCA.Initialize(42, 0.25f);
		FJWeatherCloudLayerConfig GrowLayer;
		GrowLayer.Shape.Seed = 42.0f;
		GrowLayer.Shape.Coverage = 0.85f;
		GrowLayer.Motion.Growth = 1.85f;
		GrowLayer.Motion.Dissipation = 0.05f;
		GrowLayer.Motion.Evolution = 1.5f;

		const int32 InitialCells = GrowCA.GetActiveCloudCellCount();
		for (int32 s = 0; s < 8; ++s) { GrowCA.ForceSingleAutomataStep(GrowLayer); }
		const int32 AfterGrowthCells = GrowCA.GetActiveCloudCellCount();
		TestTrue(FString::Printf(TEXT("CA.FormationGrowsClouds (%d -> %d)"), InitialCells, AfterGrowthCells), AfterGrowthCells > InitialCells);

		FJWeatherCloudLayerConfig DissLayer = GrowLayer;
		DissLayer.Shape.Coverage = 0.05f;
		DissLayer.Motion.Growth = 0.0f;
		DissLayer.Motion.Dissipation = 1.95f;
		for (int32 s = 0; s < 10; ++s) { GrowCA.ForceSingleAutomataStep(DissLayer); }
		const int32 AfterDissCells = GrowCA.GetActiveCloudCellCount();
		TestTrue(FString::Printf(TEXT("CA.DissipationReducesClouds (%d -> %d)"), AfterGrowthCells, AfterDissCells), AfterDissCells < AfterGrowthCells);

		TArray<uint8> AtlasBytes;
		int32 W = 0, H = 0;
		GrowCA.FillTextureSliceAtlas(AtlasBytes, W, H);
		TestEqual(TEXT("CA.AtlasWidth"), W, FJWeatherCloudCellularAutomata::DimX * FJWeatherCloudCellularAutomata::DimZ);
		TestEqual(TEXT("CA.AtlasHeight"), H, FJWeatherCloudCellularAutomata::DimY);
	}

	// B. Discrete 3D Voxel Volume verification
	FJWeatherCloudLayerConfig VoxelLayer;
	VoxelLayer.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
	VoxelLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::VoxelVolumes;
	VoxelLayer.Shape.Coverage = 0.65f;
	VoxelLayer.Shape.Seed = 17.0f;
	FJWeatherCloudVoxelGrid VoxelGrid;
	VoxelGrid.Rebuild(VoxelLayer);
	TestTrue(FString::Printf(TEXT("Voxel.HasOccupiedVoxels (%d)"), VoxelGrid.GetOccupiedVoxelCount()), VoxelGrid.GetOccupiedVoxelCount() > 50);
	bool bDiscreteValuesOnly = true;
	for (uint8 V : VoxelGrid.Voxels)
	{
		if (V != 0 && V != 160 && V != 255) { bDiscreteValuesOnly = false; break; }
	}
	TestTrue(TEXT("Voxel.DiscreteQuantizedLevels"), bDiscreteValuesOnly);

	// C. Mesh Displacement real displaced 3D mesh verification
	{
		FJWeatherCloudLayerConfig MeshLayer;
		MeshLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::MeshDisplacement;
		MeshLayer.Shape.Seed = 9.0f;
		MeshLayer.Shape.PuffCount = 10;
		MeshLayer.Motion.Deformation = 0.6f;
		const FJWeatherProceduralCloudMeshData Mesh = FJWeatherProceduralCloudEvaluator::BuildDisplacedCloudMesh(MeshLayer, 2);
		TestTrue(TEXT("MeshDisp.ValidMesh"), Mesh.IsValid());
		TestTrue(FString::Printf(TEXT("MeshDisp.VertexCount (%d)"), Mesh.Vertices.Num()), Mesh.Vertices.Num() >= 162);
		TestTrue(FString::Printf(TEXT("MeshDisp.TriangleCount (%d)"), Mesh.Triangles.Num() / 3), Mesh.Triangles.Num() >= 960);
		TestTrue(FString::Printf(TEXT("MeshDisp.NonZeroDisplacement (%.4f)"), Mesh.MeanDisplacement), Mesh.MeanDisplacement > 0.05f);
	}

	// D. Pairwise distinctness across all 9 generation methods
	FJWeatherCloudCellularAutomata TestCA;
	TestCA.Initialize(17, 0.58f);
	TestCA.ForceSingleAutomataStep(VoxelLayer);
	TestCA.ForceSingleAutomataStep(VoxelLayer);

	TArray<TArray<FLinearColor>> GenSignatures;
	GenSignatures.SetNum(9);
	for (int32 GenIdx = 0; GenIdx < 9; ++GenIdx)
	{
		FJWeatherCloudLayerConfig Layer;
		Layer.Shape.GenerationMethod = static_cast<EJWeatherCloudGenerationMethod>(GenIdx);
		Layer.Shape.Coverage = 0.62f;
		Layer.Shape.Seed = 17.0f;
		for (int32 z = 0; z < 2; ++z)
		{
			for (int32 y = 0; y < 4; ++y)
			{
				for (int32 x = 0; x < 4; ++x)
				{
					const FVector3f P(x * 0.42f + 0.15f, y * 0.42f + 0.15f, z * 0.35f + 0.25f);
					const float Val = FJWeatherProceduralCloudEvaluator::EvaluateGenerationField(
						Layer.Shape.GenerationMethod, P, Layer, &TestCA, &VoxelGrid);
					TestTrue(FString::Printf(TEXT("Gen[%d].Finite"), GenIdx), FMath::IsFinite(Val) && Val >= 0.0f && Val <= 1.0f);
					GenSignatures[GenIdx].Add(FLinearColor(Val, Val, Val, 1.0f));
				}
			}
		}
	}

	for (int32 A = 0; A < 9; ++A)
	{
		for (int32 B = A + 1; B < 9; ++B)
		{
			const float Diff = ComputeSignatureDiff(GenSignatures[A], GenSignatures[B]);
			TestTrue(FString::Printf(TEXT("GenMethodDistinct[%d vs %d] diff=%.5f"), A, B, Diff), Diff > 1e-3f);
		}
	}

	// E. Cell-boundary continuity across half-integer (0.5) and integer (0.0/1.0) lattice planes for Worley, Metaballs, SDF, MeshDisplacement
	{
		const EJWeatherCloudGenerationMethod LatticeMethods[] = {
			EJWeatherCloudGenerationMethod::WorleyVoronoi,
			EJWeatherCloudGenerationMethod::Metaballs,
			EJWeatherCloudGenerationMethod::SignedDistanceField,
			EJWeatherCloudGenerationMethod::MeshDisplacement
		};
		const float Eps = 1e-3f;
		for (EJWeatherCloudGenerationMethod Method : LatticeMethods)
		{
			FJWeatherCloudLayerConfig Layer;
			Layer.Shape.Shape = EJWeatherCloudShape::Bubble;
			Layer.Shape.GenerationMethod = Method;
			Layer.Shape.Seed = 21.0f;
			Layer.Shape.Coverage = 0.68f;
			Layer.Shape.PuffCount = 10;
			Layer.Shape.Roundness = 0.94f;
			Layer.Shape.EdgeErosion = 0.02f;

			const float PuffScale = FMath::Lerp(0.75f, 1.85f, FMath::Clamp(static_cast<float>(Layer.Shape.PuffCount) / 16.0f, 0.0f, 1.0f));
			const float LatticeScale = (Method == EJWeatherCloudGenerationMethod::WorleyVoronoi) ? 1.15f
				: ((Method == EJWeatherCloudGenerationMethod::Metaballs) ? 0.92f
				: ((Method == EJWeatherCloudGenerationMethod::SignedDistanceField) ? 0.96f : 0.88f));
			const float InvTotalScale = 1.0f / (PuffScale * LatticeScale);
			const FVector3f SeedOff(Layer.Shape.Seed * 0.37f, Layer.Shape.Seed * 0.71f, Layer.Shape.Seed * 0.19f);

			float MaxJump = 0.0f;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				for (int32 b = 0; b < 4; ++b)
				{
					const float Boundary = static_cast<float>(b) * 0.5f + 1.0f; // 1.0, 1.5, 2.0, 2.5
					for (int32 s = 0; s < 5; ++s)
					{
						FVector3f LP(0.27f + s * 0.31f, 0.41f + s * 0.23f, 0.33f + s * 0.19f);
						LP[Axis] = Boundary;
						FVector3f LPM = LP; LPM[Axis] -= Eps;
						FVector3f LPP = LP; LPP[Axis] += Eps;

						const FVector3f PM = (LPM / LatticeScale - SeedOff) / PuffScale;
						const FVector3f PP = (LPP / LatticeScale - SeedOff) / PuffScale;
						const float VM = FJWeatherProceduralCloudEvaluator::EvaluateGenerationField(Method, PM, Layer);
						const float VP = FJWeatherProceduralCloudEvaluator::EvaluateGenerationField(Method, PP, Layer);
						MaxJump = FMath::Max(MaxJump, FMath::Abs(VP - VM));
					}
				}
			}
			// Continuity threshold across 2*Eps = 0.002 lattice step (continuous fields vary smoothly < 0.06; seams jump > 0.10-0.50)
			TestTrue(FString::Printf(TEXT("LatticeContinuity[Method=%d] MaxJump=%.5f (InvScale=%.3f)"), static_cast<int32>(Method), MaxJump, InvTotalScale), MaxJump < 0.06f);
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 6. All 3 Rendering Modes Distinctness (2D Layers vs Stylized 3D vs Volumetric)
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralAll3RenderModesTest,
	"JWeather.Procedural.All3RenderModes",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralAll3RenderModesTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherProceduralTestHelpers;

	const TArray<FVector3f> Rays = BuildSampleRays();
	const FVector3f SunDir = FVector3f(0.55f, 0.35f, 0.75f).GetSafeNormal();

	FJWeatherCloudLayerConfig Layer;
	Layer.Shape.Shape = EJWeatherCloudShape::ToweringCumulus;
	Layer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
	Layer.Shape.Coverage = 0.62f;
	Layer.Shading.Shader = EJWeatherCloudShader::Anime;

	TArray<TArray<FLinearColor>> ModeSigs;
	ModeSigs.SetNum(3);

	for (int32 ModeIdx = 0; ModeIdx < 3; ++ModeIdx)
	{
		for (const FVector3f& Ray : Rays)
		{
			const FLinearColor C = FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(
				Ray, SunDir, Layer, static_cast<EJWeatherCloudRenderMode>(ModeIdx));
			TestTrue(FString::Printf(TEXT("RenderMode[%d].Finite"), ModeIdx), FMath::IsFinite(C.R) && FMath::IsFinite(C.A));
			ModeSigs[ModeIdx].Add(C);
		}
	}

	TestTrue(TEXT("RenderMode.2D_vs_Stylized3D"), ComputeSignatureDiff(ModeSigs[0], ModeSigs[1]) > 1e-3f);
	TestTrue(TEXT("RenderMode.Stylized3D_vs_Volumetric"), ComputeSignatureDiff(ModeSigs[1], ModeSigs[2]) > 1e-3f);
	TestTrue(TEXT("RenderMode.2D_vs_Volumetric"), ComputeSignatureDiff(ModeSigs[0], ModeSigs[2]) > 1e-3f);

	return true;
}

// -----------------------------------------------------------------------------
// 7. 5 Editable Presets, Legacy Compatibility, Shader Compilation & Zero Painted Textures
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralPresetsAndShadersTest,
	"JWeather.Procedural.PresetsAndShaderCompilation",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralPresetsAndShadersTest::RunTest(const FString& Parameters)
{
	// Verify all 5 new native preset gameplay tags are registered
	TestTrue(TEXT("Tag.AnimeSummer"), JWeatherGameplayTags::Preset_AnimeSummer.GetTag().IsValid());
	TestTrue(TEXT("Tag.CartoonAdventure"), JWeatherGameplayTags::Preset_CartoonAdventure.GetTag().IsValid());
	TestTrue(TEXT("Tag.FantasySunset"), JWeatherGameplayTags::Preset_FantasySunset.GetTag().IsValid());
	TestTrue(TEXT("Tag.AnimeStorm"), JWeatherGameplayTags::Preset_AnimeStorm.GetTag().IsValid());
	TestTrue(TEXT("Tag.Minimalist"), JWeatherGameplayTags::Preset_Minimalist.GetTag().IsValid());

	// Verify all 5 new editable presets load, populate multi-layer configs, and remain freely editable
	const TCHAR* NewPresetPaths[] = {
		TEXT("/JWeather/Presets/DA_JWeather_AnimeSummer.DA_JWeather_AnimeSummer"),
		TEXT("/JWeather/Presets/DA_JWeather_CartoonAdventure.DA_JWeather_CartoonAdventure"),
		TEXT("/JWeather/Presets/DA_JWeather_FantasySunset.DA_JWeather_FantasySunset"),
		TEXT("/JWeather/Presets/DA_JWeather_AnimeStorm.DA_JWeather_AnimeStorm"),
		TEXT("/JWeather/Presets/DA_JWeather_Minimalist.DA_JWeather_Minimalist")
	};
	for (const TCHAR* Path : NewPresetPaths)
	{
		UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("PresetLoaded:%s"), Path), Preset);
		if (Preset)
		{
			FJWeatherState Built = Preset->BuildWeatherState();
			const FJWeatherStylizedFragment* Frag = Built.FindFragment<FJWeatherStylizedFragment>();
			TestNotNull(FString::Printf(TEXT("PresetHasStylizedFrag:%s"), Path), Frag);
			if (Frag)
			{
				TestTrue(FString::Printf(TEXT("PresetUsesProceduralLayers:%s"), Path), Frag->bUseProceduralCloudLayers);
				TestTrue(FString::Printf(TEXT("PresetHasMultiLayers:%s"), Path), Frag->CloudLayers.Num() >= 2);
			}
			// Confirm editable: mutating SkyStyle & Layer 0 Shape/Shader succeeds cleanly
			UJWeatherBlueprintLibrary::SetSkyStylePreservingClouds(Built, EJWeatherSkyStyle::Fantasy);
			UJWeatherBlueprintLibrary::SetCloudLayerShape(Built, 0, EJWeatherCloudShape::Spiral);
			UJWeatherBlueprintLibrary::SetCloudLayerShader(Built, 0, EJWeatherCloudShader::Posterized);
			const FJWeatherStylizedFragment* Edited = Built.FindFragment<FJWeatherStylizedFragment>();
			TestTrue(FString::Printf(TEXT("PresetEditable:%s"), Path),
				Edited && Edited->SkyStyle == EJWeatherSkyStyle::Fantasy
				&& Edited->CloudLayers[0].Shape.Shape == EJWeatherCloudShape::Spiral
				&& Edited->CloudLayers[0].Shading.Shader == EJWeatherCloudShader::Posterized);
		}
	}

	// Verify legacy presets load cleanly and preserve backwards compatibility
	const TCHAR* LegacyPresetPaths[] = {
		TEXT("/JWeather/Presets/DA_JWeather_Clear.DA_JWeather_Clear"),
		TEXT("/JWeather/Presets/DA_JWeather_Thunderstorm.DA_JWeather_Thunderstorm"),
		TEXT("/JWeather/Presets/DA_JWeather_AnimeClear.DA_JWeather_AnimeClear"),
		TEXT("/JWeather/Presets/DA_JWeather_AnimeSunset.DA_JWeather_AnimeSunset"),
		TEXT("/JWeather/Presets/DA_JWeather_ToonStorm.DA_JWeather_ToonStorm")
	};
	for (const TCHAR* Path : LegacyPresetPaths)
	{
		UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("LegacyPresetLoaded:%s"), Path), Preset);
	}

	// Verify MPC_JWeather has all new procedural parameters
	UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/JWeather/Materials/MPC_JWeather.MPC_JWeather"));
	TestNotNull(TEXT("MPC_JWeather.Loaded"), MPC);
	if (MPC)
	{
		TestTrue(TEXT("MPC.HasSkyStyle"), MPC->GetScalarParameterByName(FJWeatherMPCParams::JW_SkyStyle) != nullptr);
		TestTrue(TEXT("MPC.HasRenderMode"), MPC->GetScalarParameterByName(FJWeatherMPCParams::JW_CloudRenderMode) != nullptr);
		TestTrue(TEXT("MPC.HasLayer0Meta"), MPC->GetVectorParameterByName(FJWeatherMPCParams::GetCloudLayerParamName(0, TEXT("Meta"))) != nullptr);
		TestTrue(TEXT("MPC.HasLayer3ColRim"), MPC->GetVectorParameterByName(FJWeatherMPCParams::GetCloudLayerParamName(3, TEXT("ColRim"))) != nullptr);
	}

	// Verify M_JWeather_AnimeSky compiles cleanly on real Unreal RHI with ZERO HLSL errors and ZERO painted cloud textures!
	UMaterial* AnimeSkyMat = LoadObject<UMaterial>(nullptr, TEXT("/JWeather/Materials/M_JWeather_AnimeSky.M_JWeather_AnimeSky"));
	TestNotNull(TEXT("M_JWeather_AnimeSky.Loaded"), AnimeSkyMat);
	if (AnimeSkyMat)
	{
		TArray<UTexture*> UsedTextures;
		AnimeSkyMat->GetUsedTextures(UsedTextures, EMaterialQualityLevel::High, GMaxRHIShaderPlatform);
		for (UTexture* Tex : UsedTextures)
		{
			if (Tex)
			{
				const FString TexName = Tex->GetName();
				TestFalse(
					FString::Printf(TEXT("AnimeSkyZeroPaintedCloudTextures (%s)"), *TexName),
					TexName.Contains(TEXT("T_JWeather_Clouds_")) || TexName.Contains(TEXT("T_JWeather_MoonSurface")));
			}
		}

#if WITH_EDITOR
		FMaterialResource* MatRes = AnimeSkyMat->GetMaterialResource(GMaxRHIShaderPlatform);
		TestNotNull(TEXT("AnimeSky.MaterialResourceValid"), MatRes);
		if (MatRes)
		{
			AnimeSkyMat->ForceRecompileForRendering();
			MatRes->FinishCompilation();
			const TArray<FString>& CompileErrors = MatRes->GetCompileErrors();
			for (const FString& Err : CompileErrors)
			{
				AddError(FString::Printf(TEXT("M_JWeather_AnimeSky Shader Compile Error: %s"), *Err));
			}
			TestEqual(TEXT("AnimeSky.ZeroShaderCompileErrors"), CompileErrors.Num(), 0);
		}
#endif
	}

	// Also verify M_JWeather_SkyBackdrop compiles with zero errors
	UMaterial* BackdropMat = LoadObject<UMaterial>(nullptr, TEXT("/JWeather/Materials/M_JWeather_SkyBackdrop.M_JWeather_SkyBackdrop"));
	TestNotNull(TEXT("M_JWeather_SkyBackdrop.Loaded"), BackdropMat);
	if (BackdropMat)
	{
#if WITH_EDITOR
		FMaterialResource* MatRes = BackdropMat->GetMaterialResource(GMaxRHIShaderPlatform);
		TestNotNull(TEXT("SkyBackdrop.MaterialResourceValid"), MatRes);
		if (MatRes)
		{
			BackdropMat->ForceRecompileForRendering();
			MatRes->FinishCompilation();
			const TArray<FString>& CompileErrors = MatRes->GetCompileErrors();
			for (const FString& Err : CompileErrors)
			{
				AddError(FString::Printf(TEXT("M_JWeather_SkyBackdrop Shader Compile Error: %s"), *Err));
			}
			TestEqual(TEXT("SkyBackdrop.ZeroShaderCompileErrors"), CompileErrors.Num(), 0);
		}
#endif
	}

	// Also verify V2.3 M_JWeather_VolumetricClouds (MD_Volume) loads & compiles with zero errors
	UMaterial* VolCloudMat = LoadObject<UMaterial>(nullptr, TEXT("/JWeather/Materials/M_JWeather_VolumetricClouds.M_JWeather_VolumetricClouds"));
	TestNotNull(TEXT("M_JWeather_VolumetricClouds.Loaded"), VolCloudMat);
	if (VolCloudMat)
	{
		TestEqual(TEXT("VolumetricClouds.IsVolumeDomain"), static_cast<int32>(VolCloudMat->MaterialDomain.GetValue()), static_cast<int32>(MD_Volume));
#if WITH_EDITOR
		FMaterialResource* MatRes = VolCloudMat->GetMaterialResource(GMaxRHIShaderPlatform);
		TestNotNull(TEXT("VolumetricClouds.MaterialResourceValid"), MatRes);
		if (MatRes)
		{
			VolCloudMat->ForceRecompileForRendering();
			MatRes->FinishCompilation();
			const TArray<FString>& CompileErrors = MatRes->GetCompileErrors();
			for (const FString& Err : CompileErrors)
			{
				AddError(FString::Printf(TEXT("M_JWeather_VolumetricClouds Shader Compile Error: %s"), *Err));
			}
			TestEqual(TEXT("VolumetricClouds.ZeroShaderCompileErrors"), CompileErrors.Num(), 0);
		}
#endif
	}

	return true;
}

// -----------------------------------------------------------------------------
// 8. Single Aligned Sun (No Duplicate Suns), Unrelated Lights Untouched & Night Moon Preserved
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralSingleAlignedSunTest,
	"JWeather.Procedural.SingleAlignedSunAndNightMoon",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralSingleAlignedSunTest::RunTest(const FString& Parameters)
{
	// Case A: Standard level with ADirectionalLight and NO AJWeatherDefaultSkyRig (TimeProvider == nullptr).
	// JW_SunDirection MUST align with the level's directional light instead of falling back to hardcoded (0, 0.5, 0.866).
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherSingleSunNoRigTest"));
		TestNotNull(TEXT("NoRigWorld.Valid"), World);
		if (World)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			ADirectionalLight* LevelSun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-24.0, -142.0, 0.0), SP);
			UDirectionalLightComponent* SunComp = LevelSun ? Cast<UDirectionalLightComponent>(LevelSun->GetLightComponent()) : nullptr;
			TestNotNull(TEXT("NoRig.LevelSunComp"), SunComp);
			if (SunComp)
			{
				SunComp->bAtmosphereSunLight = true;
				SunComp->AtmosphereSunLightIndex = 0;
				SunComp->SetIntensity(10.0f);
				SunComp->SetEnableLightShaftBloom(true);
			}

			// Unrelated fill directional light (bAtmosphereSunLight = false) — must NEVER be disabled or modified.
			ADirectionalLight* FillLight = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-45.0, 30.0, 0.0), SP);
			UDirectionalLightComponent* FillComp = FillLight ? Cast<UDirectionalLightComponent>(FillLight->GetLightComponent()) : nullptr;
			if (FillComp)
			{
				FillComp->bAtmosphereSunLight = false;
				FillComp->SetIntensity(2.5f);
				FillComp->SetVisibility(true);
			}

			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();

			UJWeatherWorldSubsystem* Sub = World->GetSubsystem<UJWeatherWorldSubsystem>();
			TestNotNull(TEXT("NoRig.Subsystem"), Sub);
			if (Sub && SunComp)
			{
				auto EnsureMod = [Sub](UClass* C)
				{
					for (const TObjectPtr<UJWeatherModule>& M : Sub->GetModules())
					{
						if (IsValid(M) && M->IsA(C)) { return M.Get(); }
					}
					UJWeatherModule* NewM = NewObject<UJWeatherModule>(Sub, C);
					Sub->RegisterModule(NewM);
					return NewM;
				};
				EnsureMod(UJWeatherSkyAtmosphereModule::StaticClass());
				EnsureMod(UJWeatherSurfaceModule::StaticClass());

				FJWeatherState St;
				St.FindOrAddFragment<FJWeatherStylizedFragment>().SkyStyle = EJWeatherSkyStyle::Anime;
				Sub->SetWeatherStateImmediate(St);
				Sub->Tick(0.05f);

				UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/JWeather/Materials/MPC_JWeather.MPC_JWeather"));
				UMaterialParameterCollectionInstance* MPCInst = MPC ? World->GetParameterCollectionInstance(MPC) : nullptr;
				TestNotNull(TEXT("NoRig.MPCInstance"), MPCInst);
				if (MPCInst)
				{
					FLinearColor RecordedSunDir = FLinearColor::Black;
					MPCInst->GetVectorParameterValue(FJWeatherMPCParams::JW_SunDirection, RecordedSunDir);
					const FVector ExpectedSunDir = (-SunComp->GetForwardVector()).GetSafeNormal();
					const FVector ActualSunDir(RecordedSunDir.R, RecordedSunDir.G, RecordedSunDir.B);
					const float AlignDot = FVector::DotProduct(ExpectedSunDir, ActualSunDir.GetSafeNormal());
					TestTrue(FString::Printf(TEXT("NoRig.SunDirectionAligned (dot=%.4f)"), AlignDot), AlignDot > 0.999f);
				}

				// Stylized sky suppresses directional sun light-shaft bloom so no duplicate glow appears
				TestFalse(TEXT("NoRig.StylizedSuppressesLightShaftBloom"), static_cast<bool>(SunComp->bEnableLightShaftBloom));

				// Switching back to Physical sky restores directional sun light-shaft bloom
				St.FindOrAddFragment<FJWeatherStylizedFragment>().SkyStyle = EJWeatherSkyStyle::Physical;
				Sub->SetWeatherStateImmediate(St);
				Sub->Tick(0.05f);
				TestTrue(TEXT("NoRig.PhysicalRestoresLightShaftBloom"), static_cast<bool>(SunComp->bEnableLightShaftBloom));

				// Unrelated fill directional light was NEVER disabled or altered
				if (FillComp)
				{
					TestTrue(TEXT("NoRig.UnrelatedFillStillVisible"), FillComp->IsVisible());
					TestEqual(TEXT("NoRig.UnrelatedFillIntensityUntouched"), FillComp->Intensity, 2.5f, 1e-3f);
				}
			}

			World->DestroyWorld(false);
		}
	}

	// Case B: AJWeatherDefaultSkyRig enforces MoonLightComponent bAtmosphereSunLight == false and preserves night moon lighting.
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherSingleSunRigTest"));
		TestNotNull(TEXT("RigWorld.Valid"), World);
		if (World)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AJWeatherDefaultSkyRig* Rig = World->SpawnActor<AJWeatherDefaultSkyRig>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();

			TestNotNull(TEXT("Rig.Valid"), Rig);
			if (Rig && Rig->MoonLightComponent && Rig->SunLightComponent)
			{
				// Even if someone accidentally toggled bAtmosphereSunLight on MoonLightComponent, UpdateCelestialTransforms clears it.
				Rig->MoonLightComponent->SetAtmosphereSunLight(true);
				Rig->SetTimeOfDayHours(12.0f);
				TestFalse(TEXT("Rig.MoonNeverEmitsAtmosphereSunDisc"), Rig->MoonLightComponent->IsUsedAsAtmosphereSunLight());
				TestTrue(TEXT("Rig.SunIsAtmosphereSunLight"), Rig->SunLightComponent->IsUsedAsAtmosphereSunLight());

				// Midnight preserves moon visibility and positive moonlight intensity
				Rig->SetMoonPhase(1.0f);
				Rig->SetTimeOfDayHours(0.0f);
				TestTrue(TEXT("Rig.NightMoonLightVisible"), Rig->MoonLightComponent->GetVisibleFlag());
				TestTrue(FString::Printf(TEXT("Rig.NightMoonLightIntensityPositive (%.3f)"), Rig->MoonLightComponent->Intensity),
					Rig->MoonLightComponent->Intensity > 0.5f);
			}

			World->DestroyWorld(false);
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 9. Storminess End-to-End Propagation (0.0 -> 0.5 -> 1.0) in Physical & Stylized Skies
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherProceduralStorminessOvercastTest,
	"JWeather.Procedural.StorminessEndToEndOvercast",
	JWeatherProceduralTestHelpers::TestFlags)

bool FJWeatherProceduralStorminessOvercastTest::RunTest(const FString& Parameters)
{
	// Part A: CPU Sky & Cloud evaluator verifies monotonic darkening, desaturation, overcast cloud growth & sun suppression
	{
		const FVector3f SunDir = FVector3f(0.25f, 0.35f, 0.90f).GetSafeNormal(); // midday high sun
		const FVector3f SkyRay = FVector3f(-0.35f, 0.40f, 0.55f).GetSafeNormal(); // open sky away from sun
		const FVector3f SunRay = SunDir;

		const EJWeatherSkyStyle StylesToCheck[] = {
			EJWeatherSkyStyle::Physical,
			EJWeatherSkyStyle::Anime,
			EJWeatherSkyStyle::Toon
		};

		auto ColorSaturation = [](const FLinearColor& C) -> float
		{
			const float MaxC = FMath::Max3(C.R, C.G, C.B);
			const float MinC = FMath::Min3(C.R, C.G, C.B);
			return (MaxC > 1e-4f) ? ((MaxC - MinC) / MaxC) : 0.0f;
		};

		for (EJWeatherSkyStyle Style : StylesToCheck)
		{
			FJWeatherStylizedFragment Frag;
			Frag.SkyStyle = Style;
			Frag.StylizedBlend = (Style == EJWeatherSkyStyle::Physical) ? 0.0f : 1.0f;
			Frag.bUseTimeOfDayPalettes = false;

			const FLinearColor S0 = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(SkyRay, SunDir, Frag, 0.0f, 0.0f);
			const FLinearColor S5 = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(SkyRay, SunDir, Frag, 0.0f, 0.5f);
			const FLinearColor S1 = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(SkyRay, SunDir, Frag, 0.0f, 1.0f);

			TestTrue(FString::Printf(TEXT("Sky[%d].Storm05DarkerThan00 (%.3f < %.3f)"), static_cast<int32>(Style), S5.GetLuminance(), S0.GetLuminance()),
				S5.GetLuminance() < S0.GetLuminance() * 0.90f);
			TestTrue(FString::Printf(TEXT("Sky[%d].Storm10DarkerThan05 (%.3f < %.3f)"), static_cast<int32>(Style), S1.GetLuminance(), S5.GetLuminance()),
				S1.GetLuminance() < S5.GetLuminance() * 0.92f);
			TestTrue(FString::Printf(TEXT("Sky[%d].Storm10Desaturated (sat %.3f < clear %.3f)"), static_cast<int32>(Style), ColorSaturation(S1), ColorSaturation(S0)),
				ColorSaturation(S1) < ColorSaturation(S0) * 0.70f);

			const FLinearColor Sun0 = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(SunRay, SunDir, Frag, 0.0f, 0.0f);
			const FLinearColor Sun1 = FJWeatherProceduralCloudEvaluator::EvaluateSkyStyleRay(SunRay, SunDir, Frag, 0.0f, 1.0f);
			TestTrue(FString::Printf(TEXT("Sky[%d].Storm10SuppressesSunDisc (%.3f < %.3f)"), static_cast<int32>(Style), Sun1.GetLuminance(), Sun0.GetLuminance()),
				Sun1.GetLuminance() < Sun0.GetLuminance() * 0.35f);
		}

		// Sparse clear cloud layer expands into heavy overcast as Storminess rises 0.0 -> 1.0
		FJWeatherCloudLayerConfig SparseLayer;
		SparseLayer.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
		SparseLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
		SparseLayer.Shape.Coverage = 0.16f;
		SparseLayer.Shape.Seed = 10.0f;
		SparseLayer.Shading.Shader = EJWeatherCloudShader::Anime;

		const TArray<FVector3f> Rays = JWeatherProceduralTestHelpers::BuildSampleRays();
		double AlphaSum0 = 0.0, AlphaSum1 = 0.0;
		for (const FVector3f& R : Rays)
		{
			AlphaSum0 += FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(R, SunDir, SparseLayer, EJWeatherCloudRenderMode::Stylized3D, 0.0f, 0.0f).A;
			AlphaSum1 += FJWeatherProceduralCloudEvaluator::EvaluateCloudLayerRay(R, SunDir, SparseLayer, EJWeatherCloudRenderMode::Stylized3D, 0.0f, 1.0f).A;
		}
		TestTrue(FString::Printf(TEXT("Clouds.Storm10ExpandsOvercastCoverage (%.3f > %.3f)"), AlphaSum1, AlphaSum0),
			AlphaSum1 > AlphaSum0 + 1.5);
	}

	// Part B: Full world subsystem + SkyAtmosphereModule + SurfaceModule end-to-end test (Immediate / Editor Preview + Runtime Tick + Blending + Return to 0.0)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherStormEndToEndWorld"));
		TestNotNull(TEXT("StormWorld.Valid"), World);
		if (World)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AJWeatherDefaultSkyRig* Rig = World->SpawnActor<AJWeatherDefaultSkyRig>(FVector::ZeroVector, FRotator::ZeroRotator, SP);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();

			UJWeatherWorldSubsystem* Sub = World->GetSubsystem<UJWeatherWorldSubsystem>();
			TestNotNull(TEXT("StormWorld.Subsystem"), Sub);
			if (Sub && Rig && Rig->SunLightComponent && Rig->SkyLightComponent && Rig->SkyAtmosphereComponent)
			{
				auto EnsureMod = [Sub](UClass* C)
				{
					for (const TObjectPtr<UJWeatherModule>& M : Sub->GetModules())
					{
						if (IsValid(M) && M->IsA(C)) { return M.Get(); }
					}
					UJWeatherModule* NewM = NewObject<UJWeatherModule>(Sub, C);
					Sub->RegisterModule(NewM);
					return NewM;
				};
				EnsureMod(UJWeatherSkyAtmosphereModule::StaticClass());
				EnsureMod(UJWeatherSurfaceModule::StaticClass());

				Rig->bAdvanceTime = false;
				Rig->SetTimeOfDayHours(12.0f);
				Sub->RegisterTimeProvider(Rig);

				auto MakeMiddayState = [](float StormVal) -> FJWeatherState
				{
					FJWeatherState St;
					St.FindOrAddFragment<FJWeatherAtmosphereFragment>().SunIntensityMultiplier = 1.0f;
					FJWeatherCloudFragment& C = St.FindOrAddFragment<FJWeatherCloudFragment>();
					C.Coverage = 0.10f;
					C.Density = 0.20f;
					C.LightAttenuation = StormVal;
					FJWeatherFogFragment& F = St.FindOrAddFragment<FJWeatherFogFragment>();
					F.FogDensity = 0.002f;
					F.FogInscatteringColor = FLinearColor(0.45f, 0.65f, 1.0f, 1.0f);
					return St;
				};

				// 1) Storminess = 0.0 (baseline clear midday)
				Sub->SetWeatherStateImmediate(MakeMiddayState(0.0f));
				Sub->Tick(0.05f);
				const float Sun0 = Rig->SunLightComponent->Intensity;
				const float SkyL0 = Rig->SkyLightComponent->Intensity;
				const FLinearColor Ray0 = Rig->SkyAtmosphereComponent->RayleighScattering;
				const float Mie0 = Rig->SkyAtmosphereComponent->MieScatteringScale;

				// 2) Storminess = 0.5 (via weather state blending!)
				const FJWeatherState Blended05 = FJWeatherState::Blend(MakeMiddayState(0.0f), MakeMiddayState(1.0f), 0.5f);
				Sub->SetWeatherStateImmediate(Blended05);
				Sub->Tick(0.05f);
				const float Sun05 = Rig->SunLightComponent->Intensity;
				const float SkyL05 = Rig->SkyLightComponent->Intensity;

				// 3) Storminess = 1.0 (heavy storm)
				Sub->SetWeatherStateImmediate(MakeMiddayState(1.0f));
				Sub->Tick(0.05f);
				const float Sun1 = Rig->SunLightComponent->Intensity;
				const float SkyL1 = Rig->SkyLightComponent->Intensity;
				const FLinearColor Ray1 = Rig->SkyAtmosphereComponent->RayleighScattering;
				const float Mie1 = Rig->SkyAtmosphereComponent->MieScatteringScale;

				TestTrue(FString::Printf(TEXT("World.SunAttenuates00to05 (%.2f < %.2f)"), Sun05, Sun0), Sun05 < Sun0 * 0.80f);
				TestTrue(FString::Printf(TEXT("World.SunAttenuates05to10 (%.2f < %.2f)"), Sun1, Sun05), Sun1 < Sun05 * 0.50f);
				TestTrue(FString::Printf(TEXT("World.SkyLightDims00to10 (%.2f < %.2f)"), SkyL1, SkyL0), SkyL1 < SkyL0 * 0.60f);
				TestTrue(FString::Printf(TEXT("World.RayleighDampened (%.4f < %.4f)"), Ray1.GetLuminance(), Ray0.GetLuminance()),
					Ray1.GetLuminance() < Ray0.GetLuminance() * 0.50f);
				TestTrue(FString::Printf(TEXT("World.MieHazeBoosted (%.5f > %.5f)"), Mie1, Mie0), Mie1 > Mie0 * 2.0f);

				// 4) Smooth return to Storminess = 0.0 restores clear sky values cleanly
				Sub->SetWeatherStateImmediate(MakeMiddayState(0.0f));
				Sub->Tick(0.05f);
				TestEqual(TEXT("World.SunRestoredAt00"), Rig->SunLightComponent->Intensity, Sun0, 1e-2f);
				TestEqual(TEXT("World.SkyLightRestoredAt00"), Rig->SkyLightComponent->Intensity, SkyL0, 1e-2f);
				TestEqual(TEXT("World.MieRestoredAt00"), Rig->SkyAtmosphereComponent->MieScatteringScale, Mie0, 1e-4f);
			}

			World->DestroyWorld(false);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
