// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "Drivers/JWeatherManualDriver.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "Misc/AutomationTest.h"
#include "Replication/JWeatherReplicatedTypes.h"
#include "Simulation/JWeatherSurfaceSimulator.h"
#include "Spatial/JWeatherStormCell.h"
#include "UObject/Package.h"

namespace JWeatherPhase2TestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static UJWeatherPreset* MakeTestPreset(
		const TCHAR* Name,
		float RainIntensity,
		float SnowIntensity,
		float WindSpeed,
		float CloudCoverage,
		float TemperatureCelsius)
	{
		(void)Name;
		UJWeatherPreset* Preset = NewObject<UJWeatherPreset>(GetTransientPackage());
		if (!Preset)
		{
			return nullptr;
		}

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = RainIntensity;
		Precip.SnowIntensity = SnowIntensity;

		FJWeatherWindFragment Wind;
		Wind.WindSpeed = WindSpeed;

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = CloudCoverage;

		FJWeatherSurfaceFragment Surface;
		Surface.TemperatureCelsius = TemperatureCelsius;
		Surface.TargetWetness = RainIntensity;
		Surface.TargetSnowAccumulation = SnowIntensity;

		Preset->SetFragment(Precip);
		Preset->SetFragment(Wind);
		Preset->SetFragment(Cloud);
		Preset->SetFragment(Surface);
		return Preset;
	}
}

// -----------------------------------------------------------------------------
// 1. Manual blend driver & deterministic seeded transition graph driver
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherDriversManualAndGraphTest,
	"JWeather.Drivers.ManualAndTransitionGraph",
	JWeatherPhase2TestHelpers::TestFlags)

bool FJWeatherDriversManualAndGraphTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherPhase2TestHelpers;
	constexpr float Tol = 1e-3f;

	UJWeatherPreset* ClearPreset = MakeTestPreset(TEXT("P2Test_Clear"), 0.0f, 0.0f, 2.0f, 0.1f, 22.0f);
	UJWeatherPreset* CloudyPreset = MakeTestPreset(TEXT("P2Test_Cloudy"), 0.1f, 0.0f, 6.0f, 0.6f, 16.0f);
	UJWeatherPreset* RainPreset = MakeTestPreset(TEXT("P2Test_Rain"), 1.0f, 0.0f, 14.0f, 0.9f, 12.0f);

	TestNotNull(TEXT("ClearPresetCreated"), ClearPreset);
	TestNotNull(TEXT("CloudyPresetCreated"), CloudyPreset);
	TestNotNull(TEXT("RainPresetCreated"), RainPreset);
	if (!ClearPreset || !CloudyPreset || !RainPreset)
	{
		return false;
	}

	// Manual blend test
	{
		UJWeatherManualDriver* ManualDriver = NewObject<UJWeatherManualDriver>(GetTransientPackage());
		TestNotNull(TEXT("ManualDriverCreated"), ManualDriver);
		if (!ManualDriver)
		{
			return false;
		}

		ManualDriver->SetManualBlend(ClearPreset, RainPreset, 0.0f);
		TestFalse(TEXT("ManualBlend0.NotTransitioning"), ManualDriver->IsTransitioning());
		TestEqual(TEXT("ManualBlend0.Alpha"), ManualDriver->GetTransitionAlpha(), 0.0f, Tol);
		TestTrue(TEXT("ManualBlend0.TargetPreset"), ManualDriver->GetTargetPreset() == ClearPreset);

		FJWeatherState State0;
		ManualDriver->EvaluateGlobalWeather(State0);
		const FJWeatherPrecipitationFragment* Precip0 = State0.FindFragment<FJWeatherPrecipitationFragment>();
		TestNotNull(TEXT("ManualBlend0.PrecipPresent"), Precip0);
		if (Precip0)
		{
			TestEqual(TEXT("ManualBlend0.Rain"), Precip0->RainIntensity, 0.0f, Tol);
		}

		ManualDriver->SetManualBlend(ClearPreset, RainPreset, 0.5f);
		TestEqual(TEXT("ManualBlendHalf.Alpha"), ManualDriver->GetTransitionAlpha(), 0.5f, Tol);
		TestTrue(TEXT("ManualBlendHalf.TargetPreset"), ManualDriver->GetTargetPreset() == RainPreset);

		FJWeatherState StateHalf;
		ManualDriver->EvaluateGlobalWeather(StateHalf);
		const FJWeatherPrecipitationFragment* PrecipHalf = StateHalf.FindFragment<FJWeatherPrecipitationFragment>();
		const FJWeatherWindFragment* WindHalf = StateHalf.FindFragment<FJWeatherWindFragment>();
		const FJWeatherCloudFragment* CloudHalf = StateHalf.FindFragment<FJWeatherCloudFragment>();
		TestNotNull(TEXT("ManualBlendHalf.PrecipPresent"), PrecipHalf);
		TestNotNull(TEXT("ManualBlendHalf.WindPresent"), WindHalf);
		TestNotNull(TEXT("ManualBlendHalf.CloudPresent"), CloudHalf);
		if (PrecipHalf)
		{
			TestEqual(TEXT("ManualBlendHalf.Rain"), PrecipHalf->RainIntensity, 0.5f, Tol);
		}
		if (WindHalf)
		{
			TestEqual(TEXT("ManualBlendHalf.WindSpeed"), WindHalf->WindSpeed, 8.0f, Tol);
		}
		if (CloudHalf)
		{
			TestEqual(TEXT("ManualBlendHalf.Coverage"), CloudHalf->Coverage, 0.5f, Tol);
		}

		ManualDriver->SetManualBlend(ClearPreset, RainPreset, 1.0f);
		FJWeatherState State1;
		ManualDriver->EvaluateGlobalWeather(State1);
		const FJWeatherPrecipitationFragment* Precip1 = State1.FindFragment<FJWeatherPrecipitationFragment>();
		TestNotNull(TEXT("ManualBlend1.PrecipPresent"), Precip1);
		if (Precip1)
		{
			TestEqual(TEXT("ManualBlend1.Rain"), Precip1->RainIntensity, 1.0f, Tol);
		}
	}

	// Deterministic transition graph test
	{
		UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(GetTransientPackage());
		TestNotNull(TEXT("TransitionGraphCreated"), Graph);
		if (!Graph)
		{
			return false;
		}

		Graph->InitialPreset = ClearPreset;

		// Clear -> Cloudy / Rain
		{
			FJWeatherTransitionNode Node;
			Node.Preset = ClearPreset;
			Node.MinHoldDuration = 1.0f;
			Node.MaxHoldDuration = 3.0f;

			FJWeatherTransitionEdge ToCloudy;
			ToCloudy.TargetPreset = CloudyPreset;
			ToCloudy.Weight = 1.0f;
			ToCloudy.MinTransitionDuration = 0.5f;
			ToCloudy.MaxTransitionDuration = 2.0f;

			FJWeatherTransitionEdge ToRain;
			ToRain.TargetPreset = RainPreset;
			ToRain.Weight = 1.0f;
			ToRain.MinTransitionDuration = 0.5f;
			ToRain.MaxTransitionDuration = 2.0f;

			Node.OutgoingEdges.Add(ToCloudy);
			Node.OutgoingEdges.Add(ToRain);
			Graph->Nodes.Add(Node);
		}

		// Cloudy -> Clear / Rain
		{
			FJWeatherTransitionNode Node;
			Node.Preset = CloudyPreset;
			Node.MinHoldDuration = 1.0f;
			Node.MaxHoldDuration = 3.0f;

			FJWeatherTransitionEdge ToClear;
			ToClear.TargetPreset = ClearPreset;
			ToClear.Weight = 1.0f;
			ToClear.MinTransitionDuration = 0.5f;
			ToClear.MaxTransitionDuration = 2.0f;

			FJWeatherTransitionEdge ToRain;
			ToRain.TargetPreset = RainPreset;
			ToRain.Weight = 2.0f;
			ToRain.MinTransitionDuration = 0.5f;
			ToRain.MaxTransitionDuration = 2.0f;

			Node.OutgoingEdges.Add(ToClear);
			Node.OutgoingEdges.Add(ToRain);
			Graph->Nodes.Add(Node);
		}

		// Rain -> Clear / Cloudy
		{
			FJWeatherTransitionNode Node;
			Node.Preset = RainPreset;
			Node.MinHoldDuration = 1.0f;
			Node.MaxHoldDuration = 3.0f;

			FJWeatherTransitionEdge ToClear;
			ToClear.TargetPreset = ClearPreset;
			ToClear.Weight = 1.0f;
			ToClear.MinTransitionDuration = 0.5f;
			ToClear.MaxTransitionDuration = 2.0f;

			FJWeatherTransitionEdge ToCloudy;
			ToCloudy.TargetPreset = CloudyPreset;
			ToCloudy.Weight = 1.5f;
			ToCloudy.MinTransitionDuration = 0.5f;
			ToCloudy.MaxTransitionDuration = 2.0f;

			Node.OutgoingEdges.Add(ToClear);
			Node.OutgoingEdges.Add(ToCloudy);
			Graph->Nodes.Add(Node);
		}

		UJWeatherTransitionGraphDriver* DriverA = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
		UJWeatherTransitionGraphDriver* DriverB = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
		TestNotNull(TEXT("DriverACreated"), DriverA);
		TestNotNull(TEXT("DriverBCreated"), DriverB);
		if (!DriverA || !DriverB)
		{
			return false;
		}

		constexpr int32 Seed = 424242;
		DriverA->SetRandomSeed(Seed);
		DriverA->SetTransitionGraph(Graph, true);

		DriverB->SetRandomSeed(Seed);
		DriverB->SetTransitionGraph(Graph, true);

		UJWeatherPreset* LastPresetA = DriverA->GetCurrentPreset();
		int32 PresetChanges = 0;

		for (int32 Step = 0; Step < 80; ++Step)
		{
			DriverA->TickDriver(0.5f);
			DriverB->TickDriver(0.5f);

			TestTrue(TEXT("Graph.CurrentPresetMatches"), DriverA->GetCurrentPreset() == DriverB->GetCurrentPreset());
			TestTrue(TEXT("Graph.TargetPresetMatches"), DriverA->GetTargetPreset() == DriverB->GetTargetPreset());
			TestEqual(TEXT("Graph.RemainingHoldMatches"), DriverA->GetRemainingHoldTime(), DriverB->GetRemainingHoldTime(), Tol);

			FJWeatherState StateA;
			FJWeatherState StateB;
			DriverA->EvaluateGlobalWeather(StateA);
			DriverB->EvaluateGlobalWeather(StateB);

			const FJWeatherPrecipitationFragment* PrecipA = StateA.FindFragment<FJWeatherPrecipitationFragment>();
			const FJWeatherPrecipitationFragment* PrecipB = StateB.FindFragment<FJWeatherPrecipitationFragment>();
			TestNotNull(TEXT("Graph.PrecipAPresent"), PrecipA);
			TestNotNull(TEXT("Graph.PrecipBPresent"), PrecipB);
			if (PrecipA && PrecipB)
			{
				TestEqual(TEXT("Graph.RainMatches"), PrecipA->RainIntensity, PrecipB->RainIntensity, Tol);
			}

			if (DriverA->GetCurrentPreset() != LastPresetA)
			{
				LastPresetA = DriverA->GetCurrentPreset();
				++PresetChanges;
			}
		}

		TestTrue(TEXT("Graph.AtLeastTwoTransitionsOccurred"), PresetChanges >= 2);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 2. Surface simulator wetness, puddles, drying, snow accumulation/melt & snap
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherSurfaceSimulationTest,
	"JWeather.Simulation.SurfaceWetnessAndSnow",
	JWeatherPhase2TestHelpers::TestFlags)

bool FJWeatherSurfaceSimulationTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	// Rain wetness accumulation and puddle fill past threshold
	{
		FJWeatherState RainState;
		FJWeatherPrecipitationFragment& Precip = RainState.FindOrAddFragment<FJWeatherPrecipitationFragment>();
		Precip.RainIntensity = 1.0f;
		FJWeatherSurfaceFragment& Surface = RainState.FindOrAddFragment<FJWeatherSurfaceFragment>();
		Surface.TargetWetness = 1.0f;
		Surface.WetnessAccumulationRate = 0.25f;
		Surface.TemperatureCelsius = 15.0f;

		FJWeatherSurfaceSimulator Sim;
		Sim.TickSimulation(RainState, 1.0f, 30.0f, true, 0.0f);
		const float WetAfter1s = Sim.GetState().Wetness;
		TestTrue(TEXT("WetnessIncreasesDuringRain"), WetAfter1s > 0.0f);
		TestEqual(TEXT("PuddleStillZeroBelowThreshold"), Sim.GetState().PuddleLevel, 0.0f, Tol);

		for (int32 i = 0; i < 6; ++i)
		{
			Sim.TickSimulation(RainState, 1.0f, 30.0f, true, 0.0f);
		}
		TestTrue(TEXT("WetnessExceedsPuddleThreshold"), Sim.GetState().Wetness > Sim.PuddleWetnessThreshold);
		TestTrue(TEXT("PuddleFillsPastThreshold"), Sim.GetState().PuddleLevel > 0.0f);

		// Drying when rain stops: windy & sunny dries strictly faster than calm & dark
		FJWeatherSurfaceSimulator CalmSim;
		FJWeatherSurfaceSimulator WindySunnySim;
		CalmSim.SetStateImmediate(Sim.GetState());
		WindySunnySim.SetStateImmediate(Sim.GetState());

		FJWeatherState CalmDryState;
		CalmDryState.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = 0.0f;
		CalmDryState.FindOrAddFragment<FJWeatherWindFragment>().WindSpeed = 0.0f;
		CalmDryState.FindOrAddFragment<FJWeatherSurfaceFragment>().TemperatureCelsius = 20.0f;

		FJWeatherState WindyDryState = CalmDryState;
		WindyDryState.FindOrAddFragment<FJWeatherWindFragment>().WindSpeed = 25.0f;

		const float StartWetness = Sim.GetState().Wetness;
		CalmSim.TickSimulation(CalmDryState, 2.0f, 0.0f, true, 0.0f);
		WindySunnySim.TickSimulation(WindyDryState, 2.0f, 90.0f, true, 0.0f);

		TestTrue(TEXT("CalmSimDriesWhenRainStops"), CalmSim.GetState().Wetness < StartWetness);
		TestTrue(TEXT("WindySunnyDriesFasterThanCalm"), WindySunnySim.GetState().Wetness < CalmSim.GetState().Wetness);
		TestTrue(TEXT("WindySunnyDrainsPuddlesFasterThanCalm"), WindySunnySim.GetState().PuddleLevel < CalmSim.GetState().PuddleLevel);
	}

	// Snow accumulation at -5 C and melt at +10 C
	{
		FJWeatherSurfaceSimulator SnowSim;

		FJWeatherState SnowState;
		SnowState.FindOrAddFragment<FJWeatherPrecipitationFragment>().SnowIntensity = 1.0f;
		FJWeatherSurfaceFragment& SnowSurface = SnowState.FindOrAddFragment<FJWeatherSurfaceFragment>();
		SnowSurface.TemperatureCelsius = -5.0f;
		SnowSurface.TargetSnowAccumulation = 1.0f;
		SnowSurface.SnowAccumulationRate = 0.2f;

		SnowSim.TickSimulation(SnowState, 3.0f, 20.0f, true, 0.0f);
		const float BuiltSnow = SnowSim.GetState().SnowAccumulation;
		TestTrue(TEXT("SnowAccumulatesAtMinus5C"), BuiltSnow > 0.5f);

		FJWeatherState WarmState;
		WarmState.FindOrAddFragment<FJWeatherPrecipitationFragment>().SnowIntensity = 0.0f;
		FJWeatherSurfaceFragment& WarmSurface = WarmState.FindOrAddFragment<FJWeatherSurfaceFragment>();
		WarmSurface.TemperatureCelsius = 10.0f;
		WarmSurface.SnowMeltRate = 0.1f;

		SnowSim.TickSimulation(WarmState, 2.0f, 45.0f, true, 0.0f);
		TestTrue(TEXT("SnowMeltsAtPlus10C"), SnowSim.GetState().SnowAccumulation < BuiltSnow);
	}

	// Instant snap when bSimulateAccumulation == false
	{
		FJWeatherSurfaceSimulator SnapSim;

		FJWeatherState SnapState;
		FJWeatherPrecipitationFragment& Precip = SnapState.FindOrAddFragment<FJWeatherPrecipitationFragment>();
		Precip.RainIntensity = 0.9f;
		Precip.SnowIntensity = 0.6f;

		FJWeatherSurfaceFragment& Surface = SnapState.FindOrAddFragment<FJWeatherSurfaceFragment>();
		Surface.TargetWetness = 0.85f;
		Surface.TargetSnowAccumulation = 0.6f;
		Surface.TemperatureCelsius = -5.0f;
		Surface.Humidity = 0.7f;

		SnapSim.TickSimulation(SnapState, 0.0f, 30.0f, false, 0.0f);
		TestEqual(TEXT("Snap.Wetness"), SnapSim.GetState().Wetness, 0.85f, Tol);
		TestEqual(TEXT("Snap.SnowAccumulation"), SnapSim.GetState().SnowAccumulation, 0.6f, Tol);
		TestTrue(TEXT("Snap.PuddleLevelPositive"), SnapSim.GetState().PuddleLevel > 0.0f);
		TestTrue(TEXT("Snap.FrostLevelPositive"), SnapSim.GetState().FrostLevel > 0.0f);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 3. Moving storm cell position drift, smoothstep falloff & expiration
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherStormCellMovementAndFalloffTest,
	"JWeather.Spatial.StormCellMovementAndFalloff",
	JWeatherPhase2TestHelpers::TestFlags)

bool FJWeatherStormCellMovementAndFalloffTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	FJWeatherStormCell Cell;
	Cell.CellId = 7;
	Cell.Origin = FVector(1000.0, 2000.0, 0.0);
	Cell.Velocity = FVector(500.0, -250.0, 0.0);
	Cell.SpawnTimeSeconds = 10.0f;
	Cell.LifetimeSeconds = 20.0f;
	Cell.InnerRadius = 1000.0f;
	Cell.Radius = 3000.0f;
	Cell.Intensity = 0.8f;

	// Drift checks
	const FVector LocAtSpawn = Cell.GetCurrentLocation(10.0f);
	TestTrue(TEXT("LocationAtSpawn"), LocAtSpawn.Equals(Cell.Origin, 0.1));

	const FVector LocAt14s = Cell.GetCurrentLocation(14.0f);
	TestTrue(TEXT("LocationAt14s"), LocAt14s.Equals(FVector(3000.0, 1000.0, 0.0), 0.1));

	// Weight inside InnerRadius (ignores Z offset)
	const FVector InsideInner = LocAt14s + FVector(500.0, 0.0, 10000.0);
	TestEqual(TEXT("WeightInsideInnerRadius"), Cell.ComputeWeightAtLocation(InsideInner, 14.0f), 0.8f, Tol);

	// Smoothstep midpoint between InnerRadius (1000) and Radius (3000) => dist 2000 => smoothstep 0.5
	const FVector MidFalloff = LocAt14s + FVector(2000.0, 0.0, 0.0);
	const float ExpectedMidWeight = (1.0f - FMath::SmoothStep(1000.0f, 3000.0f, 2000.0f)) * 0.8f;
	TestEqual(TEXT("WeightMidFalloff"), Cell.ComputeWeightAtLocation(MidFalloff, 14.0f), ExpectedMidWeight, Tol);
	TestTrue(TEXT("WeightMidStrictlyBetweenZeroAndIntensity"), ExpectedMidWeight > 0.0f && ExpectedMidWeight < 0.8f);

	// Weight outside Radius
	const FVector AtRadius = LocAt14s + FVector(3000.0, 0.0, 0.0);
	const FVector OutsideRadius = LocAt14s + FVector(3500.0, 0.0, 0.0);
	TestEqual(TEXT("WeightAtRadiusIsZero"), Cell.ComputeWeightAtLocation(AtRadius, 14.0f), 0.0f, Tol);
	TestEqual(TEXT("WeightOutsideRadiusIsZero"), Cell.ComputeWeightAtLocation(OutsideRadius, 14.0f), 0.0f, Tol);

	// Expiration checks
	TestFalse(TEXT("NotExpiredBeforeLifetime"), Cell.IsExpired(29.9f));
	TestTrue(TEXT("ExpiredAtLifetime"), Cell.IsExpired(30.0f));
	TestEqual(TEXT("WeightZeroWhenExpired"), Cell.ComputeWeightAtLocation(LocAt14s, 30.0f), 0.0f, Tol);

	return true;
}

// -----------------------------------------------------------------------------
// 4. Replicated storm cell quantization round-trip & FastArray operations
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherReplicationStormCellArrayTest,
	"JWeather.Replication.StormCellQuantizationAndArray",
	JWeatherPhase2TestHelpers::TestFlags)

bool FJWeatherReplicationStormCellArrayTest::RunTest(const FString& Parameters)
{
	UJWeatherPreset* StormPreset = JWeatherPhase2TestHelpers::MakeTestPreset(
		TEXT("P2Test_RepStorm"), 0.9f, 0.0f, 20.0f, 1.0f, 11.0f);
	TestNotNull(TEXT("StormPresetCreated"), StormPreset);
	if (!StormPreset)
	{
		return false;
	}

	FJWeatherStormCell SourceCell;
	SourceCell.CellId = 42;
	SourceCell.Origin = FVector(12345.0, -6789.0, 250.0);
	SourceCell.Velocity = FVector(125.5, -40.2, 0.0);
	SourceCell.SpawnTimeSeconds = 18.5f;
	SourceCell.LifetimeSeconds = 120.0f;
	SourceCell.Radius = 45000.0f;
	SourceCell.InnerRadius = 12000.0f;
	SourceCell.Intensity = 0.73f;
	SourceCell.StormPreset = StormPreset;

	// Quantization round-trip
	const FJWeatherReplicatedStormCellItem Item = FJWeatherReplicatedStormCellItem::FromStormCell(SourceCell);
	const FJWeatherStormCell Restored = Item.ToStormCell();

	TestEqual(TEXT("RoundTrip.CellId"), Restored.CellId, SourceCell.CellId);
	TestTrue(TEXT("RoundTrip.Origin"), Restored.Origin.Equals(SourceCell.Origin, 1.0));
	TestTrue(TEXT("RoundTrip.Velocity"), Restored.Velocity.Equals(SourceCell.Velocity, 0.2));
	TestEqual(TEXT("RoundTrip.SpawnTimeSeconds"), Restored.SpawnTimeSeconds, SourceCell.SpawnTimeSeconds, 1e-3f);
	TestEqual(TEXT("RoundTrip.LifetimeSeconds"), Restored.LifetimeSeconds, SourceCell.LifetimeSeconds, 1e-3f);
	TestEqual(TEXT("RoundTrip.Radius"), Restored.Radius, SourceCell.Radius, 1e-3f);
	TestEqual(TEXT("RoundTrip.InnerRadius"), Restored.InnerRadius, SourceCell.InnerRadius, 1e-3f);
	TestEqual(TEXT("RoundTrip.IntensityQuantized"), Restored.Intensity, SourceCell.Intensity, (1.0f / 255.0f) + 1e-4f);
	TestTrue(TEXT("RoundTrip.StormPreset"), Restored.StormPreset.Get() == StormPreset);

	// FastArray add / update / remove / clear
	FJWeatherStormCellArray Array;
	Array.AddOrUpdateCell(SourceCell);
	TestEqual(TEXT("Array.CountAfterAdd1"), Array.Items.Num(), 1);

	FJWeatherStormCell SecondCell = SourceCell;
	SecondCell.CellId = 99;
	SecondCell.Origin = FVector(-5000.0, 5000.0, 0.0);
	SecondCell.Intensity = 0.4f;
	Array.AddOrUpdateCell(SecondCell);
	TestEqual(TEXT("Array.CountAfterAdd2"), Array.Items.Num(), 2);

	// Update existing cell 42 in place
	FJWeatherStormCell UpdatedCell = SourceCell;
	UpdatedCell.Origin = FVector(9999.0, 8888.0, 0.0);
	UpdatedCell.Intensity = 1.0f;
	Array.AddOrUpdateCell(UpdatedCell);
	TestEqual(TEXT("Array.CountUnchangedAfterUpdate"), Array.Items.Num(), 2);
	TestTrue(TEXT("Array.UpdatedOrigin"), Array.Items[0].ToStormCell().Origin.Equals(UpdatedCell.Origin, 1.0));
	TestEqual(TEXT("Array.UpdatedIntensity"), Array.Items[0].ToStormCell().Intensity, 1.0f, 1e-3f);

	// Remove missing / existing
	TestFalse(TEXT("Array.RemoveMissingReturnsFalse"), Array.RemoveCellById(12345));
	TestTrue(TEXT("Array.RemoveExistingReturnsTrue"), Array.RemoveCellById(42));
	TestEqual(TEXT("Array.CountAfterRemove"), Array.Items.Num(), 1);
	TestEqual(TEXT("Array.RemainingCellId"), Array.Items[0].CellId, 99);

	// Clear
	Array.ClearCells();
	TestEqual(TEXT("Array.CountAfterClear"), Array.Items.Num(), 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
