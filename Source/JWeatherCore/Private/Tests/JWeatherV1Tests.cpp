// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/JWeatherBlueprintLibrary.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherGameplayTags.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherCalendarTypes.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Package.h"

namespace JWeatherV1TestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static UJWeatherPreset* MakePreset(
		const TCHAR* Name,
		float RainIntensity,
		float SnowIntensity,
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

		FJWeatherSurfaceFragment Surface;
		Surface.TemperatureCelsius = TemperatureCelsius;

		Preset->SetFragment(Precip);
		Preset->SetFragment(Surface);
		return Preset;
	}
}

// -----------------------------------------------------------------------------
// 1. Calendar rollover, hemisphere seasons & seasonal solar declination
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherCalendarSeasonsAndDeclinationTest,
	"JWeather.Calendar.SeasonsAndSolarDeclination",
	JWeatherV1TestHelpers::TestFlags)

bool FJWeatherCalendarSeasonsAndDeclinationTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 0.05f;

	// Forward rollover across year boundary
	{
		FJWeatherCalendarDate Date;
		Date.Year = 1;
		Date.DayOfYear = 365;
		Date.TimeOfDayHours = 23.0f;
		Date.AdvanceHours(2.5f);

		TestEqual(TEXT("ForwardYearRollover.Year"), Date.Year, 2);
		TestEqual(TEXT("ForwardYearRollover.DayOfYear"), Date.DayOfYear, 1);
		TestEqual(TEXT("ForwardYearRollover.TimeOfDayHours"), Date.TimeOfDayHours, 1.5f, 1e-3f);

		// Multi-day rollover (+2 full years)
		Date.AdvanceHours(24.0f * 365.0f * 2.0f);
		TestEqual(TEXT("MultiYearRollover.Year"), Date.Year, 4);
		TestEqual(TEXT("MultiYearRollover.DayOfYear"), Date.DayOfYear, 1);
		TestEqual(TEXT("MultiYearRollover.TimeOfDayHours"), Date.TimeOfDayHours, 1.5f, 1e-3f);
	}

	// Negative rollover across year boundary
	{
		FJWeatherCalendarDate Date;
		Date.Year = 2;
		Date.DayOfYear = 1;
		Date.TimeOfDayHours = 1.0f;
		Date.AdvanceHours(-2.0f);

		TestEqual(TEXT("BackwardYearRollover.Year"), Date.Year, 1);
		TestEqual(TEXT("BackwardYearRollover.DayOfYear"), Date.DayOfYear, 365);
		TestEqual(TEXT("BackwardYearRollover.TimeOfDayHours"), Date.TimeOfDayHours, 23.0f, 1e-3f);

		// Year clamps at 1 when rolling back before Year 1 Day 1
		Date.DayOfYear = 1;
		Date.TimeOfDayHours = 0.5f;
		Date.AdvanceHours(-2.0f);
		TestEqual(TEXT("BackwardClamp.Year"), Date.Year, 1);
		TestEqual(TEXT("BackwardClamp.DayOfYear"), Date.DayOfYear, 365);
		TestEqual(TEXT("BackwardClamp.TimeOfDayHours"), Date.TimeOfDayHours, 22.5f, 1e-3f);
	}

	// Northern vs Southern hemisphere seasons
	{
		FJWeatherCalendarDate Date;

		auto CheckSeason = [&](int32 Day, EJWeatherSeason ExpectedNorth, EJWeatherSeason ExpectedSouth, const TCHAR* Label)
		{
			Date.DayOfYear = Day;
			TestEqual(FString::Printf(TEXT("%s.North"), Label), static_cast<uint8>(Date.GetSeason(false)), static_cast<uint8>(ExpectedNorth));
			TestEqual(FString::Printf(TEXT("%s.South"), Label), static_cast<uint8>(Date.GetSeason(true)), static_cast<uint8>(ExpectedSouth));
		};

		CheckSeason(1, EJWeatherSeason::Winter, EJWeatherSeason::Summer, TEXT("Day1"));
		CheckSeason(79, EJWeatherSeason::Winter, EJWeatherSeason::Summer, TEXT("Day79"));
		CheckSeason(80, EJWeatherSeason::Spring, EJWeatherSeason::Autumn, TEXT("Day80"));
		CheckSeason(171, EJWeatherSeason::Spring, EJWeatherSeason::Autumn, TEXT("Day171"));
		CheckSeason(172, EJWeatherSeason::Summer, EJWeatherSeason::Winter, TEXT("Day172"));
		CheckSeason(264, EJWeatherSeason::Summer, EJWeatherSeason::Winter, TEXT("Day264"));
		CheckSeason(265, EJWeatherSeason::Autumn, EJWeatherSeason::Spring, TEXT("Day265"));
		CheckSeason(354, EJWeatherSeason::Autumn, EJWeatherSeason::Spring, TEXT("Day354"));
		CheckSeason(355, EJWeatherSeason::Winter, EJWeatherSeason::Summer, TEXT("Day355"));
		CheckSeason(365, EJWeatherSeason::Winter, EJWeatherSeason::Summer, TEXT("Day365"));
	}

	// Solar declination equation checks
	{
		FJWeatherCalendarDate Date;
		Date.DayOfYear = 80;
		TestEqual(TEXT("Declination.SpringEquinox"), Date.GetSolarDeclinationDegrees(), 0.0f, Tol);

		Date.DayOfYear = 172;
		TestEqual(TEXT("Declination.SummerSolstice"), Date.GetSolarDeclinationDegrees(), 23.44f, Tol);

		Date.DayOfYear = 355;
		TestEqual(TEXT("Declination.WinterSolstice"), Date.GetSolarDeclinationDegrees(), -23.44f, Tol);
	}

	// Sky rig noon sun elevation delta between Summer Solstice and Winter Solstice at Latitude 40
	{
		UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV1_CalendarSkyRigTest"));
		TestNotNull(TEXT("TransientWorldCreated"), TestWorld);
		if (!TestWorld)
		{
			return false;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		AJWeatherDefaultSkyRig* SkyRig = TestWorld->SpawnActor<AJWeatherDefaultSkyRig>(
			AJWeatherDefaultSkyRig::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);

		TestNotNull(TEXT("SkyRigSpawned"), SkyRig);
		if (!SkyRig)
		{
			TestWorld->DestroyWorld(false);
			TestWorld->RemoveFromRoot();
			return false;
		}

		SkyRig->LatitudeDegrees = 40.0f;
		SkyRig->bEnableSeasonalDeclination = true;
		SkyRig->bAdvanceTime = false;

		TestWorld->InitializeActorsForPlay(FURL());
		TestWorld->BeginPlay();

		// Equinox matches legacy 3-arg ComputeSolarDirection identically
		const FVector Equinox3 = AJWeatherDefaultSkyRig::ComputeSolarDirection(12.0f, 40.0f, 15.0f);
		const FVector Equinox4 = AJWeatherDefaultSkyRig::ComputeSolarDirection(12.0f, 40.0f, 15.0f, 0.0f);
		TestTrue(TEXT("Equinox3Equals4Arg"), Equinox3.Equals(Equinox4, 1e-5));

		SkyRig->SetTimeOfDayHours(12.0f);

		SkyRig->SetDayOfYear(172);
		const float SummerElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(SkyRig);
		TestEqual(TEXT("Summer.Season"), static_cast<uint8>(SkyRig->GetCurrentSeason()), static_cast<uint8>(EJWeatherSeason::Summer));
		TestEqual(TEXT("Summer.TempOffset"), SkyRig->GetSeasonalTemperatureOffset(), 8.0f, 1e-3f);

		SkyRig->SetDayOfYear(355);
		const float WinterElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(SkyRig);
		TestEqual(TEXT("Winter.Season"), static_cast<uint8>(SkyRig->GetCurrentSeason()), static_cast<uint8>(EJWeatherSeason::Winter));
		TestEqual(TEXT("Winter.TempOffset"), SkyRig->GetSeasonalTemperatureOffset(), -12.0f, 1e-3f);

		const float ElevationDelta = SummerElevation - WinterElevation;
		TestTrue(
			FString::Printf(TEXT("SolsticeElevationDelta > 35 deg (Summer %.2f, Winter %.2f, Delta %.2f)"),
				SummerElevation, WinterElevation, ElevationDelta),
			ElevationDelta > 35.0f);

		// Disabling seasonal declination collapses declination to 0
		SkyRig->bEnableSeasonalDeclination = false;
		TestEqual(TEXT("DisabledDeclinationIsZero"), SkyRig->GetSolarDeclinationDegrees(), 0.0f, 1e-5f);
		SkyRig->UpdateCelestialTransforms();
		const float EquinoxElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(SkyRig);
		TestEqual(TEXT("DisabledDeclinationGivesEquinoxNoon"), EquinoxElevation, 50.0f, 0.1f);

		// Tick advances DayOfYear and Year past midnight on Day 365
		SkyRig->bAdvanceTime = true;
		SkyRig->DayLengthMinutes = 1.0f; // 60 s = 24 h
		SkyRig->Year = 1;
		SkyRig->SetDayOfYear(365);
		SkyRig->SetTimeOfDayHours(23.0f);
		SkyRig->Tick(5.0f); // +2.0 hours -> Year 2, Day 1, 1:00
		TestEqual(TEXT("TickRollover.Year"), SkyRig->Year, 2);
		TestEqual(TEXT("TickRollover.DayOfYear"), SkyRig->DayOfYear, 1);
		TestEqual(TEXT("TickRollover.TimeOfDayHours"), SkyRig->TimeOfDayHours, 1.0f, 0.05f);

		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
	}

	return true;
}

// -----------------------------------------------------------------------------
// 2. Transition graph seasonal weight bias & sky rig temperature offset
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherSeasonalWeightBiasTest,
	"JWeather.Drivers.SeasonalWeightBias",
	JWeatherV1TestHelpers::TestFlags)

bool FJWeatherSeasonalWeightBiasTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherV1TestHelpers;

	UJWeatherPreset* ClearPreset = MakePreset(TEXT("V1Bias_Clear"), 0.0f, 0.0f, 20.0f);
	UJWeatherPreset* RainPreset = MakePreset(TEXT("V1Bias_Rain"), 0.8f, 0.0f, 14.0f);
	UJWeatherPreset* SnowPreset = MakePreset(TEXT("V1Bias_Snow"), 0.0f, 0.9f, -2.0f);
	TestNotNull(TEXT("ClearPresetCreated"), ClearPreset);
	TestNotNull(TEXT("RainPresetCreated"), RainPreset);
	TestNotNull(TEXT("SnowPresetCreated"), SnowPreset);
	if (!ClearPreset || !RainPreset || !SnowPreset)
	{
		return false;
	}

	UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(GetTransientPackage());
	TestNotNull(TEXT("GraphCreated"), Graph);
	if (!Graph)
	{
		return false;
	}

	Graph->InitialPreset = ClearPreset;

	// Clear -> Rain (1.0) or Snow (1.0 base; Summer = 0.0, Winter = 10.0)
	{
		FJWeatherTransitionNode ClearNode;
		ClearNode.Preset = ClearPreset;
		ClearNode.MinHoldDuration = 1.0f;
		ClearNode.MaxHoldDuration = 1.0f;

		FJWeatherTransitionEdge ToRain;
		ToRain.TargetPreset = RainPreset;
		ToRain.Weight = 1.0f;
		ToRain.MinTransitionDuration = 0.0f;
		ToRain.MaxTransitionDuration = 0.0f;

		FJWeatherTransitionEdge ToSnow;
		ToSnow.TargetPreset = SnowPreset;
		ToSnow.Weight = 1.0f;
		ToSnow.MinTransitionDuration = 0.0f;
		ToSnow.MaxTransitionDuration = 0.0f;
		ToSnow.SeasonalWeightMultipliers.Add(EJWeatherSeason::Summer, 0.0f);
		ToSnow.SeasonalWeightMultipliers.Add(EJWeatherSeason::Winter, 10.0f);

		ClearNode.OutgoingEdges.Add(ToRain);
		ClearNode.OutgoingEdges.Add(ToSnow);
		Graph->Nodes.Add(ClearNode);
	}

	// Rain -> Clear, Snow -> Clear
	{
		FJWeatherTransitionNode RainNode;
		RainNode.Preset = RainPreset;
		RainNode.MinHoldDuration = 1.0f;
		RainNode.MaxHoldDuration = 1.0f;
		FJWeatherTransitionEdge BackEdge;
		BackEdge.TargetPreset = ClearPreset;
		BackEdge.Weight = 1.0f;
		BackEdge.MinTransitionDuration = 0.0f;
		BackEdge.MaxTransitionDuration = 0.0f;
		RainNode.OutgoingEdges.Add(BackEdge);
		Graph->Nodes.Add(RainNode);

		FJWeatherTransitionNode SnowNode;
		SnowNode.Preset = SnowPreset;
		SnowNode.MinHoldDuration = 1.0f;
		SnowNode.MaxHoldDuration = 1.0f;
		SnowNode.OutgoingEdges.Add(BackEdge);
		Graph->Nodes.Add(SnowNode);
	}

	// Summer: Snow multiplier 0.0 => NEVER picked
	{
		UJWeatherTransitionGraphDriver* Driver = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
		TestNotNull(TEXT("SummerDriverCreated"), Driver);
		if (!Driver)
		{
			return false;
		}

		Driver->bApplySeasonalBias = true;
		Driver->FallbackSeason = EJWeatherSeason::Summer;

		int32 SummerRainCount = 0;
		int32 SummerSnowCount = 0;
		for (int32 Seed = 1; Seed <= 100; ++Seed)
		{
			Driver->SetRandomSeed(Seed * 7919);
			Driver->SetTransitionGraph(Graph, true);
			Driver->TickDriver(1.0f);

			if (Driver->GetCurrentPreset() == RainPreset)
			{
				++SummerRainCount;
			}
			else if (Driver->GetCurrentPreset() == SnowPreset)
			{
				++SummerSnowCount;
			}
		}

		TestEqual(TEXT("Summer.NeverPicksSnow"), SummerSnowCount, 0);
		TestEqual(TEXT("Summer.AlwaysPicksRain"), SummerRainCount, 100);
	}

	// Winter: Snow multiplier 10.0 vs Rain 1.0 => Snow heavily favored
	{
		UJWeatherTransitionGraphDriver* Driver = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
		TestNotNull(TEXT("WinterDriverCreated"), Driver);
		if (!Driver)
		{
			return false;
		}

		Driver->bApplySeasonalBias = true;
		Driver->FallbackSeason = EJWeatherSeason::Winter;

		Driver->SetRandomSeed(1337);
		Driver->SetTransitionGraph(Graph, true);

		int32 WinterRainCount = 0;
		int32 WinterSnowCount = 0;
		for (int32 Trial = 0; Trial < 200; ++Trial)
		{
			// Clear -> Rain or Snow
			Driver->TickDriver(1.0f);

			if (Driver->GetCurrentPreset() == RainPreset)
			{
				++WinterRainCount;
			}
			else if (Driver->GetCurrentPreset() == SnowPreset)
			{
				++WinterSnowCount;
			}

			// Return to Clear for next draw
			Driver->TickDriver(1.0f);
		}

		TestTrue(
			FString::Printf(TEXT("Winter.SnowHeavilyFavored (Snow %d vs Rain %d)"), WinterSnowCount, WinterRainCount),
			WinterSnowCount > WinterRainCount * 4);
	}

	// Sky rig temperature offset integration (non-compounding)
	{
		UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV1_SeasonalTempTest"));
		TestNotNull(TEXT("TempWorldCreated"), TestWorld);
		if (!TestWorld)
		{
			return false;
		}

		UJWeatherWorldSubsystem* Subsystem = TestWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		AJWeatherDefaultSkyRig* SkyRig = TestWorld->SpawnActor<AJWeatherDefaultSkyRig>(
			AJWeatherDefaultSkyRig::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		UJWeatherTransitionGraphDriver* Driver = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());

		TestNotNull(TEXT("SubsystemValid"), Subsystem);
		TestNotNull(TEXT("SkyRigValid"), SkyRig);
		TestNotNull(TEXT("DriverValid"), Driver);
		if (!Subsystem || !SkyRig || !Driver)
		{
			TestWorld->DestroyWorld(false);
			TestWorld->RemoveFromRoot();
			return false;
		}

		SkyRig->LatitudeDegrees = 40.0f;
		SkyRig->bAdvanceTime = false;
		TestWorld->InitializeActorsForPlay(FURL());
		TestWorld->BeginPlay();

		Subsystem->RegisterTimeProvider(SkyRig);
		Driver->TransitionGraph = Graph;
		Driver->bApplySeasonalBias = true;
		Driver->InitializeDriver(Subsystem);

		SkyRig->SetDayOfYear(172); // Summer (+8 C)
		TestEqual(TEXT("ResolveActiveSeason.Summer"), static_cast<uint8>(Driver->ResolveActiveSeason()), static_cast<uint8>(EJWeatherSeason::Summer));

		FJWeatherState SummerEval1;
		FJWeatherState SummerEval2;
		Driver->EvaluateGlobalWeather(SummerEval1);
		Driver->EvaluateGlobalWeather(SummerEval2);
		const FJWeatherSurfaceFragment* Surf1 = SummerEval1.FindFragment<FJWeatherSurfaceFragment>();
		const FJWeatherSurfaceFragment* Surf2 = SummerEval2.FindFragment<FJWeatherSurfaceFragment>();
		TestNotNull(TEXT("SummerEval1.Surface"), Surf1);
		TestNotNull(TEXT("SummerEval2.Surface"), Surf2);
		if (Surf1 && Surf2)
		{
			TestEqual(TEXT("SummerEval1.Temperature"), Surf1->TemperatureCelsius, 28.0f, 1e-3f);
			TestEqual(TEXT("SummerEval2.NoCompounding"), Surf2->TemperatureCelsius, 28.0f, 1e-3f);
		}

		SkyRig->SetDayOfYear(355); // Winter (-12 C)
		TestEqual(TEXT("ResolveActiveSeason.Winter"), static_cast<uint8>(Driver->ResolveActiveSeason()), static_cast<uint8>(EJWeatherSeason::Winter));
		FJWeatherState WinterEval;
		Driver->EvaluateGlobalWeather(WinterEval);
		const FJWeatherSurfaceFragment* WinterSurf = WinterEval.FindFragment<FJWeatherSurfaceFragment>();
		TestNotNull(TEXT("WinterEval.Surface"), WinterSurf);
		if (WinterSurf)
		{
			TestEqual(TEXT("WinterEval.Temperature"), WinterSurf->TemperatureCelsius, 8.0f, 1e-3f);
		}

		Driver->DeinitializeDriver();
		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
	}

	return true;
}

// -----------------------------------------------------------------------------
// 3. Deterministic forecast lookahead accuracy & non-mutating reads
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherForecastLookaheadAccuracyTest,
	"JWeather.Drivers.ForecastLookaheadAccuracy",
	JWeatherV1TestHelpers::TestFlags)

bool FJWeatherForecastLookaheadAccuracyTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherV1TestHelpers;
	constexpr float Tol = 1e-3f;

	UJWeatherPreset* ClearPreset = MakePreset(TEXT("V1Forecast_Clear"), 0.0f, 0.0f, 20.0f);
	UJWeatherPreset* CloudyPreset = MakePreset(TEXT("V1Forecast_Cloudy"), 0.1f, 0.0f, 16.0f);
	UJWeatherPreset* RainPreset = MakePreset(TEXT("V1Forecast_Rain"), 0.9f, 0.0f, 12.0f);
	UJWeatherPreset* StormPreset = MakePreset(TEXT("V1Forecast_Storm"), 1.0f, 0.0f, 10.0f);
	TestNotNull(TEXT("ClearPresetCreated"), ClearPreset);
	TestNotNull(TEXT("CloudyPresetCreated"), CloudyPreset);
	TestNotNull(TEXT("RainPresetCreated"), RainPreset);
	TestNotNull(TEXT("StormPresetCreated"), StormPreset);
	if (!ClearPreset || !CloudyPreset || !RainPreset || !StormPreset)
	{
		return false;
	}

	UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(GetTransientPackage());
	TestNotNull(TEXT("GraphCreated"), Graph);
	if (!Graph)
	{
		return false;
	}

	Graph->InitialPreset = ClearPreset;

	auto AddEdge = [](FJWeatherTransitionNode& Node, UJWeatherPreset* Target, float Weight)
	{
		FJWeatherTransitionEdge Edge;
		Edge.TargetPreset = Target;
		Edge.Weight = Weight;
		Edge.MinTransitionDuration = 0.75f;
		Edge.MaxTransitionDuration = 2.25f;
		Node.OutgoingEdges.Add(Edge);
	};

	auto MakeNode = [](UJWeatherPreset* From)
	{
		FJWeatherTransitionNode Node;
		Node.Preset = From;
		Node.MinHoldDuration = 1.5f;
		Node.MaxHoldDuration = 3.5f;
		return Node;
	};

	FJWeatherTransitionNode ClearNode = MakeNode(ClearPreset);
	AddEdge(ClearNode, CloudyPreset, 2.0f);
	AddEdge(ClearNode, RainPreset, 1.0f);
	AddEdge(ClearNode, StormPreset, 0.5f);
	Graph->Nodes.Add(ClearNode);

	FJWeatherTransitionNode CloudyNode = MakeNode(CloudyPreset);
	AddEdge(CloudyNode, ClearPreset, 1.0f);
	AddEdge(CloudyNode, RainPreset, 2.0f);
	AddEdge(CloudyNode, StormPreset, 1.0f);
	Graph->Nodes.Add(CloudyNode);

	FJWeatherTransitionNode RainNode = MakeNode(RainPreset);
	AddEdge(RainNode, ClearPreset, 1.0f);
	AddEdge(RainNode, CloudyPreset, 1.5f);
	AddEdge(RainNode, StormPreset, 1.5f);
	Graph->Nodes.Add(RainNode);

	FJWeatherTransitionNode StormNode = MakeNode(StormPreset);
	AddEdge(StormNode, ClearPreset, 0.5f);
	AddEdge(StormNode, CloudyPreset, 1.5f);
	AddEdge(StormNode, RainPreset, 2.0f);
	Graph->Nodes.Add(StormNode);

	UJWeatherTransitionGraphDriver* Driver = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
	TestNotNull(TEXT("DriverCreated"), Driver);
	if (!Driver)
	{
		return false;
	}

	Driver->SetRandomSeed(98765);
	Driver->SetTransitionGraph(Graph, true);

	// Repeated forecast calls must be identical and non-mutating
	const TArray<FJWeatherForecastEntry> Forecast1 = Driver->GetWeatherForecast(3);
	const TArray<FJWeatherForecastEntry> Forecast2 = Driver->GetWeatherForecast(3);

	TestEqual(TEXT("Forecast1.Count"), Forecast1.Num(), 3);
	TestEqual(TEXT("Forecast2.Count"), Forecast2.Num(), 3);
	if (Forecast1.Num() != 3 || Forecast2.Num() != 3)
	{
		return false;
	}

	for (int32 i = 0; i < 3; ++i)
	{
		TestNotNull(FString::Printf(TEXT("Forecast1[%d].PresetValid"), i), Forecast1[i].Preset.Get());
		TestTrue(FString::Printf(TEXT("Forecast.Idempotent[%d].Preset"), i), Forecast1[i].Preset == Forecast2[i].Preset);
		TestEqual(
			FString::Printf(TEXT("Forecast.Idempotent[%d].StartOffset"), i),
			Forecast1[i].EstimatedStartOffsetSeconds, Forecast2[i].EstimatedStartOffsetSeconds, Tol);
		TestEqual(
			FString::Printf(TEXT("Forecast.Idempotent[%d].HoldDuration"), i),
			Forecast1[i].EstimatedHoldDurationSeconds, Forecast2[i].EstimatedHoldDurationSeconds, Tol);
		TestEqual(
			FString::Printf(TEXT("Forecast.Idempotent[%d].TransitionDuration"), i),
			Forecast1[i].EstimatedTransitionDurationSeconds, Forecast2[i].EstimatedTransitionDurationSeconds, Tol);
	}

	// Tick driver forward and verify actual visited preset sequence and timestamps match Forecast1
	TArray<UJWeatherPreset*> ActualVisited;
	TArray<float> ActualStartTimes;
	TArray<float> ActualCompletionTimes;
	UJWeatherPreset* LastObserved = Driver->GetCurrentPreset();
	UJWeatherPreset* LastTargetObserved = Driver->GetTargetPreset();
	bool bVerifiedMidTransitionForecast = false;
	constexpr float TickStep = 0.25f;
	float SimulatedTimeSeconds = 0.0f;

	for (int32 Step = 0; Step < 200 && ActualVisited.Num() < 3; ++Step)
	{
		Driver->TickDriver(TickStep);
		SimulatedTimeSeconds += TickStep;

		UJWeatherPreset* CurrentTarget = Driver->GetTargetPreset();
		if (CurrentTarget != LastTargetObserved && IsValid(CurrentTarget))
		{
			ActualStartTimes.Add(SimulatedTimeSeconds);
		}
		LastTargetObserved = CurrentTarget;

		// Once inside the first transition, verify mid-transition forecast accuracy too
		if (!bVerifiedMidTransitionForecast && IsValid(CurrentTarget))
		{
			bVerifiedMidTransitionForecast = true;
			const TArray<FJWeatherForecastEntry> MidForecastA = Driver->GetWeatherForecast(3);
			const TArray<FJWeatherForecastEntry> MidForecastB = Driver->GetWeatherForecast(3);
			TestEqual(TEXT("MidForecastA.Count"), MidForecastA.Num(), 3);
			TestEqual(TEXT("MidForecastB.Count"), MidForecastB.Num(), 3);
			if (MidForecastA.Num() == 3 && MidForecastB.Num() == 3)
			{
				for (int32 i = 0; i < 3; ++i)
				{
					TestTrue(FString::Printf(TEXT("MidForecast.Idempotent[%d]"), i), MidForecastA[i].Preset == MidForecastB[i].Preset);
					TestTrue(FString::Printf(TEXT("MidForecast.MatchesInitial[%d]"), i), MidForecastA[i].Preset == Forecast1[i].Preset);
				}
			}
		}

		UJWeatherPreset* Current = Driver->GetCurrentPreset();
		if (Current != LastObserved && IsValid(Current))
		{
			ActualVisited.Add(Current);
			ActualCompletionTimes.Add(SimulatedTimeSeconds);
			LastObserved = Current;
		}
	}

	TestTrue(TEXT("MidTransitionForecastChecked"), bVerifiedMidTransitionForecast);
	TestEqual(TEXT("ActualVisited.Count"), ActualVisited.Num(), 3);
	TestEqual(TEXT("ActualStartTimes.Count"), ActualStartTimes.Num(), 3);
	if (ActualVisited.Num() == 3)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			TestTrue(
				FString::Printf(TEXT("ForecastMatchesActual[%d]"), i),
				ActualVisited[i] == Forecast1[i].Preset.Get());
			if (ActualStartTimes.IsValidIndex(i))
			{
				TestEqual(
					FString::Printf(TEXT("ForecastStartOffsetMatchesActual[%d]"), i),
					ActualStartTimes[i],
					Forecast1[i].EstimatedStartOffsetSeconds,
					TickStep + Tol);
			}
			if (ActualCompletionTimes.IsValidIndex(i))
			{
				const float ExpectedCompletion =
					Forecast1[i].EstimatedStartOffsetSeconds + Forecast1[i].EstimatedTransitionDurationSeconds;
				TestEqual(
					FString::Printf(TEXT("ForecastCompletionTimeMatchesActual[%d]"), i),
					ActualCompletionTimes[i],
					ExpectedCompletion,
					TickStep + Tol);
			}
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 4. Stylized fragment blending, Blueprint getter & native preset tags
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherStylizedFragmentBlendAndParamsTest,
	"JWeather.Stylized.FragmentBlendAndParams",
	JWeatherV1TestHelpers::TestFlags)

bool FJWeatherStylizedFragmentBlendAndParamsTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	// Native stylized preset tags should be registered and valid
	TestTrue(TEXT("Tag.AnimeClear"), JWeatherGameplayTags::Preset_AnimeClear.GetTag().IsValid());
	TestTrue(TEXT("Tag.AnimeSunset"), JWeatherGameplayTags::Preset_AnimeSunset.GetTag().IsValid());
	TestTrue(TEXT("Tag.ToonStorm"), JWeatherGameplayTags::Preset_ToonStorm.GetTag().IsValid());

	// Missing fragment returns false and initializes defaults with StylizedBlend == 0
	{
		FJWeatherState EmptyState;
		FJWeatherStylizedFragment OutMissing;
		TestFalse(TEXT("GetStylizedFragment.MissingReturnsFalse"), UJWeatherBlueprintLibrary::GetStylizedFragment(EmptyState, OutMissing));
		TestEqual(TEXT("GetStylizedFragment.MissingDefaultBlend"), OutMissing.StylizedBlend, 0.0f, Tol);
	}

	// Present fragment retrieval and BlendWith interpolation across fields
	FJWeatherStylizedFragment From;
	From.StylizedBlend = 0.0f;
	From.ZenithColor = FLinearColor(0.0f, 0.2f, 0.8f, 1.0f);
	From.HorizonColor = FLinearColor(0.4f, 0.8f, 1.0f, 1.0f);
	From.NadirColor = FLinearColor(0.1f, 0.2f, 0.4f, 1.0f);
	From.HorizonExponent = 2.0f;
	From.SunDiscSize = 0.02f;
	From.SunDiscSharpness = 40.0f;
	From.SunDiscColor = FLinearColor(1.0f, 1.0f, 0.8f, 1.0f);
	From.CelShadingBands = 2.0f;
	From.CloudLitColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
	From.CloudShadowColor = FLinearColor(0.2f, 0.4f, 0.8f, 1.0f);
	From.CloudEdgeCrispness = 0.5f;
	From.RimLightStrength = 0.4f;
	From.StarfieldIntensity = 0.0f;

	FJWeatherStylizedFragment To;
	To.StylizedBlend = 1.0f;
	To.ZenithColor = FLinearColor(0.2f, 0.0f, 0.4f, 1.0f);
	To.HorizonColor = FLinearColor(1.0f, 0.4f, 0.2f, 1.0f);
	To.NadirColor = FLinearColor(0.3f, 0.1f, 0.2f, 1.0f);
	To.HorizonExponent = 6.0f;
	To.SunDiscSize = 0.10f;
	To.SunDiscSharpness = 120.0f;
	To.SunDiscColor = FLinearColor(1.0f, 0.5f, 0.2f, 1.0f);
	To.CelShadingBands = 6.0f;
	To.CloudLitColor = FLinearColor(1.0f, 0.6f, 0.4f, 1.0f);
	To.CloudShadowColor = FLinearColor(0.6f, 0.2f, 0.4f, 1.0f);
	To.CloudEdgeCrispness = 0.9f;
	To.RimLightStrength = 1.6f;
	To.StarfieldIntensity = 0.8f;

	// Direct BlendWith check at Alpha = 0.25
	{
		FJWeatherStylizedFragment DirectBlended = From;
		DirectBlended.BlendWith(To, 0.25f);
		TestEqual(TEXT("Direct.StylizedBlend"), DirectBlended.StylizedBlend, 0.25f, Tol);
		TestTrue(TEXT("Direct.ZenithColor"), DirectBlended.ZenithColor.Equals(FLinearColor(0.05f, 0.15f, 0.7f, 1.0f), Tol));
		TestTrue(TEXT("Direct.HorizonColor"), DirectBlended.HorizonColor.Equals(FLinearColor(0.55f, 0.7f, 0.8f, 1.0f), Tol));
		TestEqual(TEXT("Direct.CelShadingBands"), DirectBlended.CelShadingBands, 3.0f, Tol);
		TestTrue(TEXT("Direct.CloudShadowColor"), DirectBlended.CloudShadowColor.Equals(FLinearColor(0.3f, 0.35f, 0.7f, 1.0f), Tol));
	}

	// FJWeatherState::Blend + UJWeatherBlueprintLibrary::GetStylizedFragment at Alpha = 0.5
	{
		FJWeatherState StateFrom;
		StateFrom.FindOrAddFragment<FJWeatherStylizedFragment>() = From;
		FJWeatherState StateTo;
		StateTo.FindOrAddFragment<FJWeatherStylizedFragment>() = To;

		const FJWeatherState BlendedState = UJWeatherBlueprintLibrary::BlendWeatherStates(StateFrom, StateTo, 0.5f);
		FJWeatherStylizedFragment OutFragment;
		TestTrue(TEXT("GetStylizedFragment.Found"), UJWeatherBlueprintLibrary::GetStylizedFragment(BlendedState, OutFragment));

		TestEqual(TEXT("State.StylizedBlend"), OutFragment.StylizedBlend, 0.5f, Tol);
		TestTrue(TEXT("State.ZenithColor"), OutFragment.ZenithColor.Equals(FLinearColor(0.1f, 0.1f, 0.6f, 1.0f), Tol));
		TestTrue(TEXT("State.HorizonColor"), OutFragment.HorizonColor.Equals(FLinearColor(0.7f, 0.6f, 0.6f, 1.0f), Tol));
		TestTrue(TEXT("State.NadirColor"), OutFragment.NadirColor.Equals(FLinearColor(0.2f, 0.15f, 0.3f, 1.0f), Tol));
		TestEqual(TEXT("State.HorizonExponent"), OutFragment.HorizonExponent, 4.0f, Tol);
		TestEqual(TEXT("State.SunDiscSize"), OutFragment.SunDiscSize, 0.06f, Tol);
		TestEqual(TEXT("State.SunDiscSharpness"), OutFragment.SunDiscSharpness, 80.0f, Tol);
		TestTrue(TEXT("State.SunDiscColor"), OutFragment.SunDiscColor.Equals(FLinearColor(1.0f, 0.75f, 0.5f, 1.0f), Tol));
		TestEqual(TEXT("State.CelShadingBands"), OutFragment.CelShadingBands, 4.0f, Tol);
		TestTrue(TEXT("State.CloudLitColor"), OutFragment.CloudLitColor.Equals(FLinearColor(1.0f, 0.8f, 0.7f, 1.0f), Tol));
		TestTrue(TEXT("State.CloudShadowColor"), OutFragment.CloudShadowColor.Equals(FLinearColor(0.4f, 0.3f, 0.6f, 1.0f), Tol));
		TestEqual(TEXT("State.CloudEdgeCrispness"), OutFragment.CloudEdgeCrispness, 0.7f, Tol);
		TestEqual(TEXT("State.RimLightStrength"), OutFragment.RimLightStrength, 1.0f, Tol);
		TestEqual(TEXT("State.StarfieldIntensity"), OutFragment.StarfieldIntensity, 0.4f, Tol);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 5. Multi-cloud types, atmosphere god rays/rainbow & Milky Way blending
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherCloudsTypesAndAtmosphereBlendTest,
	"JWeather.Clouds.TypesAndAtmosphereBlend",
	JWeatherV1TestHelpers::TestFlags)

bool FJWeatherCloudsTypesAndAtmosphereBlendTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	// Verify new native preset gameplay tags are registered and valid
	TestTrue(TEXT("Tag.StarryNight"), JWeatherGameplayTags::Preset_StarryNight.GetTag().IsValid());
	TestTrue(TEXT("Tag.AfterRainRainbow"), JWeatherGameplayTags::Preset_AfterRainRainbow.GetTag().IsValid());

	// Verify enum ordinal stability (pushed to JW_CloudType MPC scalar as 0..4)
	TestEqual(TEXT("CloudType.Cumulus"), static_cast<uint8>(EJWeatherCloudType::Cumulus), static_cast<uint8>(0));
	TestEqual(TEXT("CloudType.ToweringCumulonimbus"), static_cast<uint8>(EJWeatherCloudType::ToweringCumulonimbus), static_cast<uint8>(1));
	TestEqual(TEXT("CloudType.AltocumulusMackerel"), static_cast<uint8>(EJWeatherCloudType::AltocumulusMackerel), static_cast<uint8>(2));
	TestEqual(TEXT("CloudType.CirrusWisps"), static_cast<uint8>(EJWeatherCloudType::CirrusWisps), static_cast<uint8>(3));
	TestEqual(TEXT("CloudType.StratusOvercast"), static_cast<uint8>(EJWeatherCloudType::StratusOvercast), static_cast<uint8>(4));

	FJWeatherCloudFragment CloudFrom;
	CloudFrom.CloudType = EJWeatherCloudType::Cumulus;
	CloudFrom.CirrusCoverage = 0.1f;
	CloudFrom.CloudScaleMultiplier = 1.0f;
	CloudFrom.NightCloudVisibility = 0.4f;
	CloudFrom.CumulusWeight = 0.2f;
	CloudFrom.ToweringWeight = 0.1f;
	CloudFrom.MackerelWeight = 0.0f;
	CloudFrom.StratusWeight = 0.8f;
	CloudFrom.PaintedCloudOpacity = 0.2f;
	CloudFrom.VolumetricCloudOpacity = 1.0f;
	CloudFrom.CloudVariationSeed = 10.0f;
	CloudFrom.CloudShapeWarp = 0.2f;
	CloudFrom.AnvilStormWeight = 0.1f;
	CloudFrom.LenticularWeight = 0.8f;

	FJWeatherCloudFragment CloudTo;
	CloudTo.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
	CloudTo.CirrusCoverage = 0.9f;
	CloudTo.CloudScaleMultiplier = 2.0f;
	CloudTo.NightCloudVisibility = 1.6f;
	CloudTo.CumulusWeight = 1.0f;
	CloudTo.ToweringWeight = 0.9f;
	CloudTo.MackerelWeight = 0.8f;
	CloudTo.StratusWeight = 0.0f;
	CloudTo.PaintedCloudOpacity = 1.0f;
	CloudTo.VolumetricCloudOpacity = 0.2f;
	CloudTo.CloudVariationSeed = 50.0f;
	CloudTo.CloudShapeWarp = 0.8f;
	CloudTo.AnvilStormWeight = 0.9f;
	CloudTo.LenticularWeight = 0.0f;

	// Below 0.5 alpha retains source CloudType while linearly blending floats
	{
		FJWeatherCloudFragment Blended = CloudFrom;
		Blended.BlendWith(CloudTo, 0.25f);
		TestEqual(TEXT("Cloud.Alpha025.CloudType"), static_cast<uint8>(Blended.CloudType), static_cast<uint8>(EJWeatherCloudType::Cumulus));
		TestEqual(TEXT("Cloud.Alpha025.CirrusCoverage"), Blended.CirrusCoverage, 0.3f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.ScaleMult"), Blended.CloudScaleMultiplier, 1.25f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.NightVis"), Blended.NightCloudVisibility, 0.7f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.CumulusWeight"), Blended.CumulusWeight, 0.4f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.ToweringWeight"), Blended.ToweringWeight, 0.3f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.MackerelWeight"), Blended.MackerelWeight, 0.2f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.StratusWeight"), Blended.StratusWeight, 0.6f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.PaintedCloudOpacity"), Blended.PaintedCloudOpacity, 0.4f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.VolumetricCloudOpacity"), Blended.VolumetricCloudOpacity, 0.8f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.CloudVariationSeed"), Blended.CloudVariationSeed, 20.0f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.CloudShapeWarp"), Blended.CloudShapeWarp, 0.35f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.AnvilStormWeight"), Blended.AnvilStormWeight, 0.3f, Tol);
		TestEqual(TEXT("Cloud.Alpha025.LenticularWeight"), Blended.LenticularWeight, 0.6f, Tol);
	}

	FJWeatherAtmosphereFragment AtmoFrom;
	AtmoFrom.bEnableLightShafts = true;
	AtmoFrom.LightShaftBloomScale = 0.2f;
	AtmoFrom.RainbowIntensity = 0.0f;
	AtmoFrom.SunSize = 0.6f;
	AtmoFrom.MoonSize = 1.0f;

	FJWeatherAtmosphereFragment AtmoTo;
	AtmoTo.bEnableLightShafts = false;
	AtmoTo.LightShaftBloomScale = 1.0f;
	AtmoTo.RainbowIntensity = 0.8f;
	AtmoTo.SunSize = 2.2f;
	AtmoTo.MoonSize = 3.0f;

	FJWeatherStylizedFragment StylizedFrom;
	StylizedFrom.MilkyWayIntensity = 0.2f;
	StylizedFrom.SkyboxBlend = 0.0f;
	StylizedFrom.SkyboxExposure = 1.0f;
	StylizedFrom.SkyboxRotationDegrees = 0.0f;

	FJWeatherStylizedFragment StylizedTo;
	StylizedTo.MilkyWayIntensity = 1.0f;
	StylizedTo.SkyboxBlend = 0.8f;
	StylizedTo.SkyboxExposure = 2.0f;
	StylizedTo.SkyboxRotationDegrees = 180.0f;

	// Full FJWeatherState blend at Alpha = 0.5 switches discrete flags/enums and interpolates scalars
	{
		FJWeatherState StateFrom;
		StateFrom.FindOrAddFragment<FJWeatherCloudFragment>() = CloudFrom;
		StateFrom.FindOrAddFragment<FJWeatherAtmosphereFragment>() = AtmoFrom;
		StateFrom.FindOrAddFragment<FJWeatherStylizedFragment>() = StylizedFrom;

		FJWeatherState StateTo;
		StateTo.FindOrAddFragment<FJWeatherCloudFragment>() = CloudTo;
		StateTo.FindOrAddFragment<FJWeatherAtmosphereFragment>() = AtmoTo;
		StateTo.FindOrAddFragment<FJWeatherStylizedFragment>() = StylizedTo;

		const FJWeatherState BlendedState = UJWeatherBlueprintLibrary::BlendWeatherStates(StateFrom, StateTo, 0.5f);

		const FJWeatherCloudFragment* OutCloud = BlendedState.FindFragment<FJWeatherCloudFragment>();
		TestNotNull(TEXT("State.OutCloud"), OutCloud);
		if (OutCloud)
		{
			TestEqual(TEXT("State.CloudType"), static_cast<uint8>(OutCloud->CloudType), static_cast<uint8>(EJWeatherCloudType::ToweringCumulonimbus));
			TestEqual(TEXT("State.CirrusCoverage"), OutCloud->CirrusCoverage, 0.5f, Tol);
			TestEqual(TEXT("State.CloudScaleMultiplier"), OutCloud->CloudScaleMultiplier, 1.5f, Tol);
			TestEqual(TEXT("State.NightCloudVisibility"), OutCloud->NightCloudVisibility, 1.0f, Tol);
			TestEqual(TEXT("State.CumulusWeight"), OutCloud->CumulusWeight, 0.6f, Tol);
			TestEqual(TEXT("State.ToweringWeight"), OutCloud->ToweringWeight, 0.5f, Tol);
			TestEqual(TEXT("State.MackerelWeight"), OutCloud->MackerelWeight, 0.4f, Tol);
			TestEqual(TEXT("State.StratusWeight"), OutCloud->StratusWeight, 0.4f, Tol);
			TestEqual(TEXT("State.PaintedCloudOpacity"), OutCloud->PaintedCloudOpacity, 0.6f, Tol);
			TestEqual(TEXT("State.VolumetricCloudOpacity"), OutCloud->VolumetricCloudOpacity, 0.6f, Tol);
			TestEqual(TEXT("State.CloudVariationSeed"), OutCloud->CloudVariationSeed, 30.0f, Tol);
			TestEqual(TEXT("State.CloudShapeWarp"), OutCloud->CloudShapeWarp, 0.5f, Tol);
			TestEqual(TEXT("State.AnvilStormWeight"), OutCloud->AnvilStormWeight, 0.5f, Tol);
			TestEqual(TEXT("State.LenticularWeight"), OutCloud->LenticularWeight, 0.4f, Tol);
		}

		const FJWeatherAtmosphereFragment* OutAtmo = BlendedState.FindFragment<FJWeatherAtmosphereFragment>();
		TestNotNull(TEXT("State.OutAtmo"), OutAtmo);
		if (OutAtmo)
		{
			TestFalse(TEXT("State.bEnableLightShafts"), OutAtmo->bEnableLightShafts);
			TestEqual(TEXT("State.LightShaftBloomScale"), OutAtmo->LightShaftBloomScale, 0.6f, Tol);
			TestEqual(TEXT("State.RainbowIntensity"), OutAtmo->RainbowIntensity, 0.4f, Tol);
			TestEqual(TEXT("State.SunSize"), OutAtmo->SunSize, 1.4f, Tol);
			TestEqual(TEXT("State.MoonSize"), OutAtmo->MoonSize, 2.0f, Tol);
		}

		const FJWeatherStylizedFragment* OutStylized = BlendedState.FindFragment<FJWeatherStylizedFragment>();
		TestNotNull(TEXT("State.OutStylized"), OutStylized);
		if (OutStylized)
		{
			TestEqual(TEXT("State.MilkyWayIntensity"), OutStylized->MilkyWayIntensity, 0.6f, Tol);
			TestEqual(TEXT("State.SkyboxBlend"), OutStylized->SkyboxBlend, 0.4f, Tol);
			TestEqual(TEXT("State.SkyboxExposure"), OutStylized->SkyboxExposure, 1.5f, Tol);
			TestEqual(TEXT("State.SkyboxRotationDegrees"), OutStylized->SkyboxRotationDegrees, 90.0f, Tol);
		}
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
