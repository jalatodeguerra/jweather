// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "Components/DirectionalLightComponent.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "Drivers/JWeatherManualDriver.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "Misc/AutomationTest.h"
#include "Modules/JWeatherAudioModule.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Modules/JWeatherStylizedSkyModule.h"
#include "NiagaraSystem.h"
#include "Replication/JWeatherReplicatedTypes.h"
#include "Replication/JWeatherReplicationActor.h"
#include "Simulation/JWeatherSurfaceSimulator.h"
#include "Sound/SoundBase.h"
#include "Spatial/JWeatherExclusionVolume.h"
#include "Spatial/JWeatherStormCell.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "UObject/Package.h"

namespace JWeatherV2TestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FGameplayTag GetOrAddTag(const TCHAR* TagString)
	{
		const FName TagName(TagString);
		FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(TagName, false);
		if (!Tag.IsValid())
		{
			Tag = UGameplayTagsManager::Get().AddNativeGameplayTag(TagName, TEXT("JWeather V2 regression test tag"));
		}
		return Tag;
	}

	static UJWeatherPreset* MakePreset(float Rain, float CloudDrift, const TCHAR* TagString = nullptr)
	{
		UJWeatherPreset* Preset = NewObject<UJWeatherPreset>(GetTransientPackage());
		if (!Preset)
		{
			return nullptr;
		}

		if (TagString)
		{
			Preset->PresetTag = GetOrAddTag(TagString);
		}

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = Rain;
		Preset->SetFragment(Precip);

		FJWeatherCloudFragment Cloud;
		Cloud.WindDriftSpeed = CloudDrift;
		Preset->SetFragment(Cloud);

		return Preset;
	}
}

// -----------------------------------------------------------------------------
// 1. ActiveDriver <-> Subsystem coordination & TransitionGraph overshoot loop
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2DriverSubsystemCoordinationTest,
	"JWeather.V2.DriverSubsystemCoordination",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2DriverSubsystemCoordinationTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherV2TestHelpers;
	constexpr float Tol = 1e-3f;

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV2_DriverSubsystemTest"));
	TestNotNull(TEXT("WorldCreated"), TestWorld);
	if (!TestWorld)
	{
		return false;
	}

	UJWeatherWorldSubsystem* Subsystem = TestWorld->GetSubsystem<UJWeatherWorldSubsystem>();
	TestNotNull(TEXT("SubsystemValid"), Subsystem);
	if (!Subsystem)
	{
		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
		return false;
	}

	UJWeatherPreset* ClearPreset = MakePreset(0.0f, 1.0f, TEXT("JWeather.V2Test.Clear"));
	UJWeatherPreset* RainPreset = MakePreset(0.85f, 3.0f, TEXT("JWeather.V2Test.Rain"));
	UJWeatherManualDriver* ManualDriver = NewObject<UJWeatherManualDriver>(GetTransientPackage());
	TestNotNull(TEXT("ClearPreset"), ClearPreset);
	TestNotNull(TEXT("RainPreset"), RainPreset);
	TestNotNull(TEXT("ManualDriver"), ManualDriver);
	if (!ClearPreset || !RainPreset || !ManualDriver)
	{
		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
		return false;
	}

	Subsystem->SetWeatherPreset(ClearPreset, 0.0f);
	Subsystem->SetActiveDriver(ManualDriver);
	TestTrue(TEXT("DriverInitializedFromCurrentPreset"), ManualDriver->GetTargetPreset() == ClearPreset);

	// Subsystem::SetWeatherPreset must coordinate with ActiveDriver instead of getting overwritten on next tick
	Subsystem->SetWeatherPreset(RainPreset, 0.0f);
	TestTrue(TEXT("ActiveDriverPreserved"), Subsystem->GetActiveDriver() == ManualDriver);
	TestTrue(TEXT("ManualDriverTargetUpdated"), ManualDriver->GetTargetPreset() == RainPreset);
	TestTrue(TEXT("SubsystemPresetUpdated"), Subsystem->GetCurrentPreset() == RainPreset);

	Subsystem->Tick(0.1f);
	const FJWeatherPrecipitationFragment* PrecipAfterTick =
		Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherPrecipitationFragment>();
	TestNotNull(TEXT("PrecipPresentAfterTick"), PrecipAfterTick);
	if (PrecipAfterTick)
	{
		TestEqual(TEXT("RainPreservedAfterTick"), PrecipAfterTick->RainIntensity, 0.85f, Tol);
	}

	// SetWeatherStateImmediate syncs SurfaceSimulator and clears stale CurrentPreset on mismatched tag
	FJWeatherState CustomState;
	CustomState.ActivePresetTag = GetOrAddTag(TEXT("JWeather.V2Test.Custom"));
	CustomState.SurfaceSimState.Wetness = 0.6f;
	CustomState.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = 0.4f;
	Subsystem->SetWeatherStateImmediate(CustomState);
	TestTrue(TEXT("ActiveDriverStillPreserved"), Subsystem->GetActiveDriver() == ManualDriver);
	TestNull(TEXT("StaleCurrentPresetCleared"), Subsystem->GetCurrentPreset());
	TestEqual(TEXT("SurfaceSimSynced"), Subsystem->GetSurfaceSimState().Wetness, 0.6f, Tol);

	Subsystem->Tick(0.1f);
	const FJWeatherPrecipitationFragment* CustomPrecipAfterTick =
		Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherPrecipitationFragment>();
	TestNotNull(TEXT("CustomPrecipAfterTick"), CustomPrecipAfterTick);
	if (CustomPrecipAfterTick)
	{
		TestEqual(TEXT("CustomStatePreservedAfterTick"), CustomPrecipAfterTick->RainIntensity, 0.4f, Tol);
	}

	// TransitionGraphDriver huge DeltaTime advances across multiple phases without losing overshoot
	UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(GetTransientPackage());
	UJWeatherTransitionGraphDriver* GraphDriver = NewObject<UJWeatherTransitionGraphDriver>(GetTransientPackage());
	if (Graph && GraphDriver)
	{
		Graph->InitialPreset = ClearPreset;
		FJWeatherTransitionNode ClearNode;
		ClearNode.Preset = ClearPreset;
		ClearNode.MinHoldDuration = 1.0f;
		ClearNode.MaxHoldDuration = 1.0f;
		FJWeatherTransitionEdge ClearToRain;
		ClearToRain.TargetPreset = RainPreset;
		ClearToRain.Weight = 1.0f;
		ClearToRain.MinTransitionDuration = 1.0f;
		ClearToRain.MaxTransitionDuration = 1.0f;
		ClearNode.OutgoingEdges.Add(ClearToRain);
		Graph->Nodes.Add(ClearNode);

		FJWeatherTransitionNode RainNode;
		RainNode.Preset = RainPreset;
		RainNode.MinHoldDuration = 1.0f;
		RainNode.MaxHoldDuration = 1.0f;
		FJWeatherTransitionEdge RainToClear;
		RainToClear.TargetPreset = ClearPreset;
		RainToClear.Weight = 1.0f;
		RainToClear.MinTransitionDuration = 1.0f;
		RainToClear.MaxTransitionDuration = 1.0f;
		RainNode.OutgoingEdges.Add(RainToClear);
		Graph->Nodes.Add(RainNode);

		GraphDriver->SetRandomSeed(1234);
		GraphDriver->SetTransitionGraph(Graph, true);
		// 2.0s = 1.0s hold + 1.0s transition => arrives at RainPreset in one tick
		GraphDriver->TickDriver(2.0f);
		TestTrue(TEXT("GraphOvershootReachedRainPreset"), GraphDriver->GetCurrentPreset() == RainPreset);
		TestFalse(TEXT("GraphOvershootCompletedTransition"), GraphDriver->IsTransitioning());
	}

	Subsystem->SetActiveDriver(nullptr);
	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

// -----------------------------------------------------------------------------
// 2. FastArray PostReplicatedReceive removal & dry surface state sync flag
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2ReplicationStormCellAndDrySurfaceTest,
	"JWeather.V2.ReplicationStormCellAndDrySurface",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2ReplicationStormCellAndDrySurfaceTest::RunTest(const FString& Parameters)
{
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV2_ReplicationTest"));
	TestNotNull(TEXT("WorldCreated"), TestWorld);
	if (!TestWorld)
	{
		return false;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	AJWeatherReplicationActor* RepActor = TestWorld->SpawnActor<AJWeatherReplicationActor>(
		AJWeatherReplicationActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	TestNotNull(TEXT("RepActorSpawned"), RepActor);
	if (!RepActor)
	{
		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
		return false;
	}

	// Verify PostReplicatedReceive notifies OwnerActor with the post-removal snapshot
	FJWeatherStormCell CellA;
	CellA.CellId = 10;
	CellA.Radius = 5000.0f;
	CellA.Intensity = 0.8f;

	FJWeatherStormCell CellB;
	CellB.CellId = 20;
	CellB.Radius = 6000.0f;
	CellB.Intensity = 0.5f;

	RepActor->ServerAddOrUpdateStormCell(CellA);
	RepActor->ServerAddOrUpdateStormCell(CellB);
	TestEqual(TEXT("InitialSnapshotCount"), RepActor->BuildStormCellsSnapshot().Num(), 2);

	TArray<int32> ObservedIds;
	RepActor->OnReplicatedStormCellsChanged.AddLambda([&ObservedIds](const TArray<FJWeatherStormCell>& Cells)
	{
		ObservedIds.Reset();
		for (const FJWeatherStormCell& Cell : Cells)
		{
			ObservedIds.Add(Cell.CellId);
		}
	});

	RepActor->ServerRemoveStormCell(10);

	FJWeatherStormCellArray ProxyArray;
	ProxyArray.OwnerActor = RepActor;
	FFastArraySerializer::FPostReplicatedReceiveParameters ReceiveParams;
	ReceiveParams.bHasMoreUnmappedReferences = false;
	ProxyArray.PostReplicatedReceive(ReceiveParams);

	TestEqual(TEXT("PostRemoveObservedCount"), ObservedIds.Num(), 1);
	if (ObservedIds.Num() == 1)
	{
		TestEqual(TEXT("PostRemoveRemainingCellId"), ObservedIds[0], 20);
	}

	// Verify ServerSyncSurfaceState marks bHasValidState = true even for all-zero (0,0,0,0) dry state
	TestFalse(TEXT("DefaultSurfaceStateNotValid"), RepActor->GetReplicatedSurfaceState().bHasValidState);
	RepActor->ServerSyncSurfaceState(FJWeatherSurfaceSimState());
	TestTrue(TEXT("DrySurfaceStateMarkedValid"), RepActor->GetReplicatedSurfaceState().bHasValidState);
	TestEqual(TEXT("DrySurfaceWetnessZero"), RepActor->GetReplicatedSurfaceState().SurfaceState.Wetness, 0.0f, 1e-5f);

	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

// -----------------------------------------------------------------------------
// 3. Fragment BlendWith vs OverlayWith discrete fields & wind angle [0, 360)
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2FragmentBlendVsOverlayTest,
	"JWeather.V2.FragmentBlendVsOverlayAndWindWrap",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2FragmentBlendVsOverlayTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherV2TestHelpers;

	const FGameplayTag RainTag = GetOrAddTag(TEXT("JWeather.V2Test.Precip.Rain"));
	const FGameplayTag StormPresetTag = GetOrAddTag(TEXT("JWeather.V2Test.Preset.Storm"));

	FJWeatherState BaseState;
	BaseState.ActivePresetTag = StormPresetTag;

	FJWeatherPrecipitationFragment& BasePrecip = BaseState.FindOrAddFragment<FJWeatherPrecipitationFragment>();
	BasePrecip.RainIntensity = 0.8f;
	BasePrecip.PrecipitationTypeTag = RainTag;
	BasePrecip.NiagaraSystemOverride = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/JWeather/FX/NS_JWeather_Rain.NS_JWeather_Rain")));

	FJWeatherAudioFragment& BaseAudio = BaseState.FindOrAddFragment<FJWeatherAudioFragment>();
	BaseAudio.RainLoopSound = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/JWeather/Audio/MS_JWeather_Ambience.MS_JWeather_Ambience")));

	FJWeatherStylizedFragment& BaseStylized = BaseState.FindOrAddFragment<FJWeatherStylizedFragment>();
	BaseStylized.OptionalSkyboxTexture = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/JWeather/Textures/T_JWeather_Skybox.T_JWeather_Skybox")));

	// Target state leaves discrete tag & soft asset pointers unset
	FJWeatherState ClearTarget;
	ClearTarget.ActivePresetTag = FGameplayTag();
	ClearTarget.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = 0.0f;
	ClearTarget.FindOrAddFragment<FJWeatherAudioFragment>().AmbientVolumeMultiplier = 0.5f;
	ClearTarget.FindOrAddFragment<FJWeatherStylizedFragment>().StylizedBlend = 0.0f;

	// Full-state Blend at Alpha = 1.0 must clear preset tag, precip tag, and soft asset overrides
	const FJWeatherState Blended = FJWeatherState::Blend(BaseState, ClearTarget, 1.0f);
	TestFalse(TEXT("BlendClearsActivePresetTag"), Blended.ActivePresetTag.IsValid());
	if (const FJWeatherPrecipitationFragment* Precip = Blended.FindFragment<FJWeatherPrecipitationFragment>())
	{
		TestFalse(TEXT("BlendClearsPrecipTag"), Precip->PrecipitationTypeTag.IsValid());
		TestTrue(TEXT("BlendClearsNiagaraOverride"), Precip->NiagaraSystemOverride.IsNull());
	}
	if (const FJWeatherAudioFragment* Audio = Blended.FindFragment<FJWeatherAudioFragment>())
	{
		TestTrue(TEXT("BlendClearsRainLoopSound"), Audio->RainLoopSound.IsNull());
	}
	if (const FJWeatherStylizedFragment* Stylized = Blended.FindFragment<FJWeatherStylizedFragment>())
	{
		TestTrue(TEXT("BlendClearsOptionalSkyboxTexture"), Stylized->OptionalSkyboxTexture.IsNull());
	}

	// Partial ApplyOverlay at Weight = 1.0 must preserve unset discrete fields from BaseState
	FJWeatherState Overlaid = BaseState;
	Overlaid.ApplyOverlay(ClearTarget, 1.0f);
	TestTrue(TEXT("OverlayPreservesActivePresetTag"), Overlaid.ActivePresetTag == StormPresetTag);
	if (const FJWeatherPrecipitationFragment* Precip = Overlaid.FindFragment<FJWeatherPrecipitationFragment>())
	{
		TestTrue(TEXT("OverlayPreservesPrecipTag"), Precip->PrecipitationTypeTag == RainTag);
		TestFalse(TEXT("OverlayPreservesNiagaraOverride"), Precip->NiagaraSystemOverride.IsNull());
	}
	if (const FJWeatherAudioFragment* Audio = Overlaid.FindFragment<FJWeatherAudioFragment>())
	{
		TestFalse(TEXT("OverlayPreservesRainLoopSound"), Audio->RainLoopSound.IsNull());
	}
	if (const FJWeatherStylizedFragment* Stylized = Overlaid.FindFragment<FJWeatherStylizedFragment>())
	{
		TestFalse(TEXT("OverlayPreservesOptionalSkyboxTexture"), Stylized->OptionalSkyboxTexture.IsNull());
	}

	// Wind direction blend must normalize strictly into [0, 360) even near 360 boundary
	FJWeatherWindFragment WindFrom;
	WindFrom.WindDirectionDegrees = 359.99999f;
	FJWeatherWindFragment WindTo;
	WindTo.WindDirectionDegrees = 0.0f;
	WindFrom.BlendWith(WindTo, 0.0f);
	TestTrue(TEXT("WindAngleStrictlyLessThan360"), WindFrom.WindDirectionDegrees >= 0.0f && WindFrom.WindDirectionDegrees < 360.0f);

	return true;
}

// -----------------------------------------------------------------------------
// 4. DefaultSkyRig continuous lunar phase, NaN guard & sky-module coordination
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2DefaultSkyRigLunarAndGuardsTest,
	"JWeather.V2.DefaultSkyRigLunarAndGuards",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2DefaultSkyRigLunarAndGuardsTest::RunTest(const FString& Parameters)
{
	// WrapTimeOfDayHours guards NaN and Inf
	const float NanWrapped = AJWeatherDefaultSkyRig::WrapTimeOfDayHours(std::numeric_limits<float>::quiet_NaN());
	const float InfWrapped = AJWeatherDefaultSkyRig::WrapTimeOfDayHours(std::numeric_limits<float>::infinity());
	TestTrue(TEXT("WrapNaNIsFinite"), FMath::IsFinite(NanWrapped));
	TestEqual(TEXT("WrapNaNReturnsZero"), NanWrapped, 0.0f, 1e-5f);
	TestTrue(TEXT("WrapInfIsFinite"), FMath::IsFinite(InfWrapped));
	TestEqual(TEXT("WrapInfReturnsZero"), InfWrapped, 0.0f, 1e-5f);

	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV2_SkyRigLunarTest"));
	TestNotNull(TEXT("WorldCreated"), TestWorld);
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
	SkyRig->bAutoLunarPhaseFromCalendar = true;
	SkyRig->Year = 1;
	SkyRig->DayOfYear = 365;
	SkyRig->TimeOfDayHours = 23.5f;
	const float PhaseEndOfYear1 = SkyRig->GetEffectiveMoonPhase();

	SkyRig->Year = 2;
	SkyRig->DayOfYear = 1;
	SkyRig->TimeOfDayHours = 0.5f;
	const float PhaseStartOfYear2 = SkyRig->GetEffectiveMoonPhase();

	// 1 hour across year boundary must produce a tiny smooth phase delta (< 0.02), not a discontinuity jump
	const float PhaseDelta = FMath::Abs(PhaseStartOfYear2 - PhaseEndOfYear1);
	TestTrue(
		FString::Printf(TEXT("LunarPhaseContinuousAcrossYearBoundary (delta=%.5f)"), PhaseDelta),
		PhaseDelta < 0.02f);

	// When an enabled UJWeatherSkyAtmosphereModule is registered on the subsystem,
	// UpdateCelestialTransforms must not clobber SunLightComponent intensity.
	if (UJWeatherWorldSubsystem* Subsystem = TestWorld->GetSubsystem<UJWeatherWorldSubsystem>())
	{
		UJWeatherSkyAtmosphereModule* SkyModule = NewObject<UJWeatherSkyAtmosphereModule>(GetTransientPackage());
		if (SkyModule && SkyRig->SunLightComponent)
		{
			SkyModule->bEnabled = true;
			Subsystem->RegisterModule(SkyModule);
			SkyRig->SunLightComponent->SetIntensity(42.5f);
			SkyRig->UpdateCelestialTransforms();
			TestEqual(TEXT("SunIntensityPreservedWhenModuleDriven"), SkyRig->SunLightComponent->Intensity, 42.5f, 1e-3f);
			Subsystem->UnregisterModule(SkyModule);
		}
	}

	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

// -----------------------------------------------------------------------------
// 5. Monotonic CloudWindDrift, Stylized activation threshold & cloud handoff
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2SkyCloudDriftAndThresholdTest,
	"JWeather.V2.SkyCloudDriftAndThreshold",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2SkyCloudDriftAndThresholdTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherV2TestHelpers;

	// StylizedSkyModule ActivationThreshold must match SkyBackdrop swap threshold (0.5)
	UJWeatherStylizedSkyModule* StylizedModule = NewObject<UJWeatherStylizedSkyModule>(GetTransientPackage());
	TestNotNull(TEXT("StylizedModuleCreated"), StylizedModule);
	if (StylizedModule)
	{
		TestEqual(TEXT("StylizedActivationThreshold"), StylizedModule->ActivationThreshold, 0.5f, 1e-4f);
	}

	// AudioModule ThunderTailHoldSeconds default > 0 so thunder isn't cut off immediately
	UJWeatherAudioModule* AudioModule = NewObject<UJWeatherAudioModule>(GetTransientPackage());
	TestNotNull(TEXT("AudioModuleCreated"), AudioModule);
	if (AudioModule)
	{
		TestTrue(TEXT("AudioThunderTailHoldPositive"), AudioModule->ThunderTailHoldSeconds >= 2.0f);
	}

	// AccumulatedCloudWindDrift must increase monotonically even when WindDriftSpeed changes downward
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV2_CloudDriftTest"));
	TestNotNull(TEXT("WorldCreated"), TestWorld);
	if (!TestWorld)
	{
		return false;
	}

	UJWeatherWorldSubsystem* Subsystem = TestWorld->GetSubsystem<UJWeatherWorldSubsystem>();
	TestNotNull(TEXT("SubsystemValid"), Subsystem);
	if (Subsystem)
	{
		FJWeatherState FastCloudState;
		FastCloudState.FindOrAddFragment<FJWeatherCloudFragment>().WindDriftSpeed = 4.0f;
		Subsystem->SetWeatherStateImmediate(FastCloudState);
		Subsystem->Tick(1.0f);
		const float DriftAfterFast = Subsystem->GetAccumulatedCloudWindDrift();
		TestTrue(TEXT("DriftAccumulatedFast"), DriftAfterFast > 3.5f);

		FJWeatherState SlowCloudState;
		SlowCloudState.FindOrAddFragment<FJWeatherCloudFragment>().WindDriftSpeed = 0.5f;
		Subsystem->SetWeatherStateImmediate(SlowCloudState);
		Subsystem->Tick(1.0f);
		const float DriftAfterSlow = Subsystem->GetAccumulatedCloudWindDrift();
		TestTrue(TEXT("DriftNeverJumpsBackwards"), DriftAfterSlow > DriftAfterFast);
	}

	TestWorld->DestroyWorld(false);
	TestWorld->RemoveFromRoot();
	return true;
}

// -----------------------------------------------------------------------------
// 6. ExclusionVolume shelter channel filtering & SurfaceSimulator edge cases
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherV2ShelterChannelsAndSurfaceEdgeCasesTest,
	"JWeather.V2.ShelterChannelsAndSurfaceEdgeCases",
	JWeatherV2TestHelpers::TestFlags)

bool FJWeatherV2ShelterChannelsAndSurfaceEdgeCasesTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	// ExclusionVolume channel filtering
	{
		UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Game, false, TEXT("JWeatherV2_ExclusionChannelTest"));
		TestNotNull(TEXT("WorldCreated"), TestWorld);
		if (!TestWorld)
		{
			return false;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		AJWeatherExclusionVolume* Volume = TestWorld->SpawnActor<AJWeatherExclusionVolume>(
			AJWeatherExclusionVolume::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		TestNotNull(TEXT("ExclusionVolumeSpawned"), Volume);
		if (Volume)
		{
			Volume->bEnabled = true;
			Volume->ShelterStrength = 0.9f;
			Volume->bBlockPrecipitation = true;
			Volume->bBlockWetness = false;
			Volume->bBlockAudio = false;

			TestTrue(TEXT("AppliesToAny"), Volume->AppliesToShelterChannel(EJWeatherShelterChannel::Any));
			TestTrue(TEXT("AppliesToPrecipitation"), Volume->AppliesToShelterChannel(EJWeatherShelterChannel::Precipitation));
			TestFalse(TEXT("DoesNotApplyToWetness"), Volume->AppliesToShelterChannel(EJWeatherShelterChannel::Wetness));
			TestFalse(TEXT("DoesNotApplyToAudio"), Volume->AppliesToShelterChannel(EJWeatherShelterChannel::Audio));
		}

		TestWorld->DestroyWorld(false);
		TestWorld->RemoveFromRoot();
	}

	// SurfaceSimulator NaN dt, huge dt substepping, instant snap shelter & threshold == 1.0, and net drizzle drying
	{
		FJWeatherSurfaceSimulator Sim;
		FJWeatherState RainState;
		RainState.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = 1.0f;
		RainState.FindOrAddFragment<FJWeatherSurfaceFragment>().TargetWetness = 1.0f;
		RainState.FindOrAddFragment<FJWeatherSurfaceFragment>().WetnessAccumulationRate = 0.25f;

		// NaN dt must not corrupt state
		Sim.TickSimulation(RainState, std::numeric_limits<float>::quiet_NaN(), 30.0f, true, 0.0f);
		TestTrue(TEXT("NaNDeltaKeepsWetnessFinite"), FMath::IsFinite(Sim.GetState().Wetness));
		TestEqual(TEXT("NaNDeltaLeavesWetnessZero"), Sim.GetState().Wetness, 0.0f, Tol);

		// Huge dt stays bounded in [0, 1]
		Sim.TickSimulation(RainState, 500.0f, 30.0f, true, 0.0f);
		TestTrue(TEXT("HugeDtWetnessClamped"), Sim.GetState().Wetness >= 0.0f && Sim.GetState().Wetness <= 1.0f);
		TestTrue(TEXT("HugeDtPuddleClamped"), Sim.GetState().PuddleLevel >= 0.0f && Sim.GetState().PuddleLevel <= 1.0f);

		// Instant snap respects ShelterFactor and guards PuddleWetnessThreshold == 1.0f
		FJWeatherSurfaceSimulator SnapSim;
		SnapSim.PuddleWetnessThreshold = 1.0f;
		SnapSim.TickSimulation(RainState, 0.0f, 30.0f, false, 0.5f);
		TestEqual(TEXT("SnapHalfShelterWetness"), SnapSim.GetState().Wetness, 0.5f, Tol);
		TestEqual(TEXT("SnapThresholdOneNoPuddleJump"), SnapSim.GetState().PuddleLevel, 0.0f, Tol);

		SnapSim.TickSimulation(RainState, 0.0f, 30.0f, false, 0.0f);
		TestEqual(TEXT("SnapFullWetnessThresholdOneNoPuddleJump"), SnapSim.GetState().PuddleLevel, 0.0f, Tol);

		// Tiny drizzle under strong sun & wind should dry rather than stay wet forever
		FJWeatherSurfaceSimulator DrizzleSim;
		FJWeatherSurfaceSimState InitialWet;
		InitialWet.Wetness = 0.5f;
		DrizzleSim.SetStateImmediate(InitialWet);

		FJWeatherState HotWindyDrizzle;
		HotWindyDrizzle.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = 0.05f;
		HotWindyDrizzle.FindOrAddFragment<FJWeatherWindFragment>().WindSpeed = 20.0f;
		FJWeatherSurfaceFragment& DrizzleSurface = HotWindyDrizzle.FindOrAddFragment<FJWeatherSurfaceFragment>();
		DrizzleSurface.TargetWetness = 0.5f;
		DrizzleSurface.WetnessAccumulationRate = 0.25f;
		DrizzleSurface.WetnessDryingRate = 0.15f;
		DrizzleSurface.Humidity = 0.1f;

		DrizzleSim.TickSimulation(HotWindyDrizzle, 2.0f, 90.0f, true, 0.0f);
		TestTrue(TEXT("DrizzleUnderStrongWindSunDries"), DrizzleSim.GetState().Wetness < 0.5f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
