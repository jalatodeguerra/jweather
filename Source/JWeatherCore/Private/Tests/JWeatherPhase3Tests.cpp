// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "Misc/AutomationTest.h"
#include "Modules/JWeatherAudioModule.h"
#include "Modules/JWeatherGameplayModule.h"
#include "Modules/JWeatherWindModule.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Package.h"

namespace JWeatherPhase3TestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FGameplayTag GetOrAddTestTag(const TCHAR* TagString)
	{
		const FName TagName(TagString);
		FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(TagName, false);
		if (!Tag.IsValid())
		{
			Tag = UGameplayTagsManager::Get().AddNativeGameplayTag(TagName, TEXT("JWeather Phase 3 automation test tag"));
		}
		return Tag;
	}
}

// -----------------------------------------------------------------------------
// 1. Default Sky Rig astronomical clock, day/night & wrap-around
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherDefaultSkyRigClockTest,
	"JWeather.Time.DefaultSkyRigClock",
	JWeatherPhase3TestHelpers::TestFlags)

bool FJWeatherDefaultSkyRigClockTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherPhase3_SkyRigTest"));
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

	SkyRig->bAdvanceTime = false;
	SkyRig->LatitudeDegrees = 35.0f;

	TestWorld->InitializeActorsForPlay(FURL());
	TestWorld->BeginPlay();

	// Solar noon
	SkyRig->SetTimeOfDayHours(12.0f);
	const float NoonElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(SkyRig);
	const bool bNoonIsNight = IJWeatherTimeProvider::Execute_IsNightTime(SkyRig);
	const FVector NoonSunDir = IJWeatherTimeProvider::Execute_GetSunDirection(SkyRig);
	TestTrue(TEXT("Noon.SunElevationAbove30"), NoonElevation > 30.0f);
	TestFalse(TEXT("Noon.NotNightTime"), bNoonIsNight);
	TestTrue(TEXT("Noon.SunDirectionZPositive"), NoonSunDir.Z > 0.0f);

	// Solar midnight
	SkyRig->SetTimeOfDayHours(0.0f);
	const float MidnightElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(SkyRig);
	const bool bMidnightIsNight = IJWeatherTimeProvider::Execute_IsNightTime(SkyRig);
	const FVector MidnightMoonDir = IJWeatherTimeProvider::Execute_GetMoonDirection(SkyRig);
	TestTrue(TEXT("Midnight.SunElevationBelowMinus20"), MidnightElevation < -20.0f);
	TestTrue(TEXT("Midnight.IsNightTime"), bMidnightIsNight);
	TestTrue(TEXT("Midnight.MoonDirectionZPositive"), MidnightMoonDir.Z > 0.0f);

	// Wrap-around past 24h
	SkyRig->SetTimeOfDayHours(25.5f);
	const float WrappedHours = IJWeatherTimeProvider::Execute_GetTimeOfDayHours(SkyRig);
	TestEqual(TEXT("Wrap.TimeOfDayHours"), WrappedHours, 1.5f, Tol);
	TestEqual(TEXT("Wrap.PropertyMatches"), SkyRig->TimeOfDayHours, 1.5f, Tol);

	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

// -----------------------------------------------------------------------------
// 2. Audio module thunder delay queue & shelter low-pass smoothing
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherAudioThunderAndShelterTest,
	"JWeather.Modules.AudioThunderAndShelter",
	JWeatherPhase3TestHelpers::TestFlags)

bool FJWeatherAudioThunderAndShelterTest::RunTest(const FString& Parameters)
{
	UJWeatherAudioModule* AudioModule = NewObject<UJWeatherAudioModule>(GetTransientPackage());
	TestNotNull(TEXT("AudioModuleCreated"), AudioModule);
	if (!AudioModule)
	{
		return false;
	}

	// Establish open-air baseline
	FJWeatherState OpenAirState;
	FJWeatherAudioFragment& OpenAudioFrag = OpenAirState.FindOrAddFragment<FJWeatherAudioFragment>();
	OpenAudioFrag.IndoorLowPassCutoffHz = 900.0f;
	OpenAudioFrag.MinThunderDelaySeconds = 0.2f;
	OpenAudioFrag.MaxThunderDelaySeconds = 5.0f;
	OpenAirState.ShelterFactor = 0.0f;
	AudioModule->ApplyWeatherState(OpenAirState, 0.0f);

	const float BaselineShelter = AudioModule->GetSmoothedShelterFactor();
	const float BaselineCutoffHz = AudioModule->GetCurrentLowPassCutoffHz();

	// Queue thunder at 343 m (34300 cm) -> ~1.0 s acoustic delay
	const float ComputedDelay = AudioModule->QueueThunderForStrike(FVector(34300.0, 0.0, 0.0), 34300.0f, 1.0f);
	TestEqual(TEXT("ThunderDelayNear1s"), ComputedDelay, 1.0f, 0.05f);
	TestEqual(TEXT("PendingThunderCountIs1"), AudioModule->GetPendingThunderCount(), 1);

	// Tick 1.2 s under full shelter
	FJWeatherState ShelteredState = OpenAirState;
	ShelteredState.ShelterFactor = 1.0f;
	for (int32 Step = 0; Step < 12; ++Step)
	{
		AudioModule->ApplyWeatherState(ShelteredState, 0.1f);
	}

	TestEqual(TEXT("PendingThunderDispatched"), AudioModule->GetPendingThunderCount(), 0);
	TestTrue(TEXT("SmoothedShelterIncreased"), AudioModule->GetSmoothedShelterFactor() > BaselineShelter + 0.5f);
	TestTrue(TEXT("LowPassCutoffLowered"), AudioModule->GetCurrentLowPassCutoffHz() < BaselineCutoffHz);

	return true;
}

// -----------------------------------------------------------------------------
// 3. Gameplay queries, threshold crossings & lightning strike dispatch
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherGameplayQueriesAndThresholdsTest,
	"JWeather.Modules.GameplayQueriesAndThresholds",
	JWeatherPhase3TestHelpers::TestFlags)

bool FJWeatherGameplayQueriesAndThresholdsTest::RunTest(const FString& Parameters)
{
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherPhase3_GameplayTest"));
	TestNotNull(TEXT("TransientWorldCreated"), TestWorld);
	if (!TestWorld)
	{
		return false;
	}

	UJWeatherWorldSubsystem* Subsystem = TestWorld->GetSubsystem<UJWeatherWorldSubsystem>();
	TestNotNull(TEXT("WeatherSubsystemPresent"), Subsystem);

	UJWeatherGameplayModule* GameplayModule = NewObject<UJWeatherGameplayModule>(GetTransientPackage());
	UJWeatherWindModule* WindModule = NewObject<UJWeatherWindModule>(GetTransientPackage());
	UJWeatherAudioModule* AudioModule = NewObject<UJWeatherAudioModule>(GetTransientPackage());
	TestNotNull(TEXT("GameplayModuleCreated"), GameplayModule);
	TestNotNull(TEXT("WindModuleCreated"), WindModule);
	TestNotNull(TEXT("AudioModuleCreated"), AudioModule);
	if (!Subsystem || !GameplayModule || !WindModule || !AudioModule)
	{
		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
		return false;
	}

	Subsystem->RegisterModule(GameplayModule);
	Subsystem->RegisterModule(WindModule);
	Subsystem->RegisterModule(AudioModule);

	int32 ThresholdCrossedCount = 0;
	int32 ThresholdActivatedCount = 0;
	int32 ThresholdClearedCount = 0;
	int32 LightningCallbackCount = 0;
	float LastStrikeIntensity = 0.0f;

	GameplayModule->OnWeatherThresholdCrossedNative.AddLambda(
		[&ThresholdCrossedCount, &ThresholdActivatedCount, &ThresholdClearedCount](FName /*ConditionName*/, bool bIsActive)
		{
			++ThresholdCrossedCount;
			if (bIsActive)
			{
				++ThresholdActivatedCount;
			}
			else
			{
				++ThresholdClearedCount;
			}
		});
	GameplayModule->OnLightningStrikeNative.AddLambda(
		[&LightningCallbackCount, &LastStrikeIntensity](const FVector& /*Location*/, float /*DistanceCm*/, float FlashIntensity)
		{
			++LightningCallbackCount;
			LastStrikeIntensity = FlashIntensity;
		});

	// Apply clear state first
	FJWeatherState ClearState;
	ClearState.ActivePresetTag = JWeatherPhase3TestHelpers::GetOrAddTestTag(TEXT("JWeather.Test.Clear"));
	FJWeatherPrecipitationFragment& ClearPrecip = ClearState.FindOrAddFragment<FJWeatherPrecipitationFragment>();
	ClearPrecip.RainIntensity = 0.0f;
	ClearPrecip.SnowIntensity = 0.0f;
	FJWeatherWindFragment& ClearWind = ClearState.FindOrAddFragment<FJWeatherWindFragment>();
	ClearWind.WindSpeed = 2.0f;
	ClearWind.WindDirectionDegrees = 0.0f;
	ClearWind.GustStrength = 0.0f;
	FJWeatherSurfaceFragment& ClearSurface = ClearState.FindOrAddFragment<FJWeatherSurfaceFragment>();
	ClearSurface.TemperatureCelsius = 20.0f;
	FJWeatherFogFragment& ClearFog = ClearState.FindOrAddFragment<FJWeatherFogFragment>();
	ClearFog.FogDensity = 0.002f;
	ClearState.SurfaceSimState.Wetness = 0.0f;

	Subsystem->SetWeatherStateImmediate(ClearState);
	GameplayModule->ApplyWeatherState(ClearState, 0.1f);
	WindModule->ApplyWeatherState(ClearState, 0.1f);

	const float ClearVisibility = GameplayModule->GetVisibilityMetersAtLocation(FVector::ZeroVector);
	TestFalse(TEXT("Clear.NotHeavyRain"), GameplayModule->IsRainingHeavily());
	TestFalse(TEXT("Clear.NotHeavySnow"), GameplayModule->IsSnowingHeavily());
	TestFalse(TEXT("Clear.NotHighWind"), GameplayModule->IsHighWind());
	TestFalse(TEXT("Clear.NotFreezing"), GameplayModule->IsFreezing());
	TestEqual(TEXT("Clear.NoThresholdsCrossed"), ThresholdCrossedCount, 0);
	TestEqual(TEXT("Clear.Temperature"), GameplayModule->GetTemperatureAtLocation(FVector::ZeroVector), 20.0f, 1e-2f);
	TestEqual(TEXT("Clear.Wetness"), GameplayModule->GetWetnessAtLocation(FVector::ZeroVector), 0.0f, 1e-2f);

	// Apply harsh freezing thunderstorm state
	FJWeatherState StormState;
	StormState.ActivePresetTag = JWeatherPhase3TestHelpers::GetOrAddTestTag(TEXT("JWeather.Test.Storm"));
	FJWeatherPrecipitationFragment& StormPrecip = StormState.FindOrAddFragment<FJWeatherPrecipitationFragment>();
	StormPrecip.RainIntensity = 0.95f;
	StormPrecip.SnowIntensity = 0.0f;
	StormPrecip.PrecipitationTypeTag = JWeatherPhase3TestHelpers::GetOrAddTestTag(TEXT("JWeather.Test.Rain"));
	FJWeatherWindFragment& StormWind = StormState.FindOrAddFragment<FJWeatherWindFragment>();
	StormWind.WindSpeed = 24.0f;
	StormWind.WindDirectionDegrees = 90.0f;
	StormWind.GustStrength = 0.6f;
	StormWind.Turbulence = 0.3f;
	FJWeatherSurfaceFragment& StormSurface = StormState.FindOrAddFragment<FJWeatherSurfaceFragment>();
	StormSurface.TemperatureCelsius = -3.0f;
	FJWeatherFogFragment& StormFog = StormState.FindOrAddFragment<FJWeatherFogFragment>();
	StormFog.FogDensity = 0.05f;
	StormState.SurfaceSimState.Wetness = 0.85f;
	StormState.ShelterFactor = 0.0f;

	Subsystem->SetWeatherStateImmediate(StormState);
	GameplayModule->ApplyWeatherState(StormState, 0.1f);
	WindModule->ApplyWeatherState(StormState, 0.1f);

	TestTrue(TEXT("Storm.IsRainingHeavily"), GameplayModule->IsRainingHeavily());
	TestTrue(TEXT("Storm.IsFreezing"), GameplayModule->IsFreezing());
	TestTrue(TEXT("Storm.IsHighWind"), GameplayModule->IsHighWind());
	TestFalse(TEXT("Storm.NotHeavySnow"), GameplayModule->IsSnowingHeavily());
	TestEqual(TEXT("Storm.ThreeThresholdsActivated"), ThresholdActivatedCount, 3);
	TestEqual(TEXT("Storm.NoThresholdsClearedYet"), ThresholdClearedCount, 0);

	const float StormVisibility = GameplayModule->GetVisibilityMetersAtLocation(FVector::ZeroVector);
	TestTrue(TEXT("Storm.VisibilityReduced"), StormVisibility < ClearVisibility);
	TestEqual(TEXT("Storm.Temperature"), GameplayModule->GetTemperatureAtLocation(FVector::ZeroVector), -3.0f, 1e-2f);
	TestEqual(TEXT("Storm.Wetness"), GameplayModule->GetWetnessAtLocation(FVector::ZeroVector), 0.85f, 1e-2f);

	const FGameplayTagContainer ActiveTags = GameplayModule->GetActiveWeatherTagsAtLocation(FVector::ZeroVector);
	TestTrue(TEXT("Storm.HasPresetTag"), ActiveTags.HasTag(StormState.ActivePresetTag));
	TestTrue(TEXT("Storm.HasPrecipTag"), ActiveTags.HasTag(StormPrecip.PrecipitationTypeTag));

	// Wind module reports strong velocity
	const FVector WindVel = WindModule->GetCurrentWindVelocity();
	const FVector SampledWind = WindModule->SampleWindVelocityAtLocation(FVector(500.0, 250.0, 100.0));
	TestTrue(TEXT("Wind.CurrentVelocityMagnitudeStrong"), WindVel.Size() >= 20.0f);
	TestTrue(TEXT("Wind.SampledVelocityNonZero"), SampledWind.Size() > 0.0f);

	// Lightning strike dispatches through subsystem to audio module and fires callback
	TestEqual(TEXT("Audio.InitialPendingThunderZero"), AudioModule->GetPendingThunderCount(), 0);
	GameplayModule->NotifyLightningStrike(FVector(34300.0, 0.0, 0.0), 34300.0f, 2.5f);
	TestEqual(TEXT("Audio.PendingThunderQueuedByStrike"), AudioModule->GetPendingThunderCount(), 1);
	TestEqual(TEXT("Gameplay.LightningCallbackFired"), LightningCallbackCount, 1);
	TestEqual(TEXT("Gameplay.LightningCallbackIntensity"), LastStrikeIntensity, 2.5f, 1e-3f);

	// Returning to clear state fires threshold clear callbacks
	GameplayModule->ApplyWeatherState(ClearState, 0.1f);
	TestEqual(TEXT("Clear.ThreeThresholdsCleared"), ThresholdClearedCount, 3);
	TestEqual(TEXT("Clear.TotalThresholdEvents"), ThresholdCrossedCount, 6);

	Subsystem->UnregisterModule(AudioModule);
	Subsystem->UnregisterModule(WindModule);
	Subsystem->UnregisterModule(GameplayModule);

	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
