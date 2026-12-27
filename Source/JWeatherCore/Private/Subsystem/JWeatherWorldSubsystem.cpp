// Copyright JWeather. All Rights Reserved.

#include "Subsystem/JWeatherWorldSubsystem.h"

#include "Algo/Sort.h"
#include "Algo/StableSort.h"
#include "Curves/CurveFloat.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Drivers/JWeatherDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "JWeatherLog.h"
#include "Modules/JWeatherModule.h"
#include "Occlusion/JWeatherOcclusionComponent.h"
#include "Replication/JWeatherReplicatedTypes.h"
#include "Replication/JWeatherReplicationActor.h"
#include "Spatial/JWeatherExclusionVolume.h"
#include "Spatial/JWeatherVolume.h"
#include "Subsystem/JWeatherSettings.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Script.h"

void UJWeatherWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentGlobalWeather.Reset();
	TransitionFromState.Reset();
	TransitionTargetState.Reset();
	SurfaceSimulator.Reset();
	ActiveStormCells.Reset();
	CurrentPreset = nullptr;
	ActiveTransitionCurve = nullptr;
	NextStormCellId = 1;
	CurrentSeed = 1337;
	WeatherTimeSeconds = 0.0f;
	AccumulatedCloudWindDrift = 0.0f;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	SurfaceSyncAccumulator = 0.0f;
	SurfaceSyncIntervalSeconds = 2.0f;
	bIsTransitioning = false;
	bSimulateSurfaceAccumulation = true;
	bAutoSpawnReplicationActor = true;
	LastReplicatedFromPresetPath.Reset();
	LastReplicatedTargetPresetPath.Reset();
	LastReplicatedTransitionStartTime = -1.0f;
	LastReplicatedTransitionDuration = -1.0f;
	LastReplicatedRandomSeed = 0;
	bHasAppliedReplicatedGlobalState = false;
	bPendingGameStateClockResync = false;
	bDriverNotifiedTransition = false;

	const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>();
	if (!Settings)
	{
		return;
	}

	bEditorPreviewEnabled = Settings->bEnableEditorPreview;
	bSimulateSurfaceAccumulation = Settings->bSimulateSurfaceAccumulation;
	bAutoSpawnReplicationActor = Settings->bAutoSpawnReplicationActor;
	SurfaceSyncIntervalSeconds = FMath::Max(0.1f, Settings->SurfaceSyncIntervalSeconds);

	for (const TSubclassOf<UJWeatherModule>& ModuleClass : Settings->DefaultModuleClasses)
	{
		if (ModuleClass && !ModuleClass->HasAnyClassFlags(CLASS_Abstract))
		{
			UJWeatherModule* ModuleInstance = NewObject<UJWeatherModule>(this, ModuleClass);
			RegisterModule(ModuleInstance);
		}
	}

	// Load DefaultWeatherPreset before instantiating DefaultDriverClass so drivers (e.g., ManualDriver)
	// initialize from the configured starting preset instead of overwriting it with an empty state.
	const UWorld* World = GetWorld();
	const bool bIsNetworkClient = (World != nullptr && World->GetNetMode() == NM_Client);

	if (!bIsNetworkClient && !Settings->DefaultWeatherPreset.IsNull())
	{
		if (UJWeatherPreset* LoadedPreset = Settings->DefaultWeatherPreset.LoadSynchronous())
		{
			SetWeatherPreset(LoadedPreset, 0.0f);
		}
		else
		{
			UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::Initialize failed to load DefaultWeatherPreset: %s"),
				*Settings->DefaultWeatherPreset.ToString());
		}
	}

	if (!bIsNetworkClient && Settings->DefaultDriverClass && !Settings->DefaultDriverClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UJWeatherDriver* DriverInstance = NewObject<UJWeatherDriver>(this, Settings->DefaultDriverClass);
		SetActiveDriver(DriverInstance);
	}
}

void UJWeatherWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const ENetMode NetMode = InWorld.GetNetMode();
	if (bAutoSpawnReplicationActor
		&& InWorld.IsGameWorld()
		&& (NetMode == NM_DedicatedServer || NetMode == NM_ListenServer))
	{
		EnsureReplicationActor();
	}
}

void UJWeatherWorldSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (GameStateSetHandle.IsValid())
		{
			World->GameStateSetEvent.Remove(GameStateSetHandle);
			GameStateSetHandle.Reset();
		}
	}
	else
	{
		GameStateSetHandle.Reset();
	}

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		UnregisterReplicationActor(RepActor);
	}
	else
	{
		ReplicationActor.Reset();
		ReplicatedGlobalStateHandle.Reset();
		ReplicatedSurfaceStateHandle.Reset();
		ReplicatedStormCellsHandle.Reset();
	}

	if (UJWeatherDriver* DriverToDeinit = ActiveDriver)
	{
		ActiveDriver = nullptr;
		DriverToDeinit->DeinitializeDriver();
	}

	TArray<TObjectPtr<UJWeatherModule>> ModulesToDeinit = MoveTemp(Modules);
	Modules.Empty();
	for (const TObjectPtr<UJWeatherModule>& Module : ModulesToDeinit)
	{
		if (IsValid(Module))
		{
			Module->DeinitializeModule();
		}
	}

	WeatherVolumes.Reset();
	ExclusionVolumes.Reset();
	ActiveStormCells.Reset();
	SurfaceSimulator.Reset();
	OcclusionComponent.Reset();
	TimeProvider.Reset();
	CurrentPreset = nullptr;
	ActiveTransitionCurve = nullptr;
	LastReplicatedFromPresetPath.Reset();
	LastReplicatedTargetPresetPath.Reset();
	LastReplicatedTransitionStartTime = -1.0f;
	LastReplicatedTransitionDuration = -1.0f;
	LastReplicatedRandomSeed = 0;
	bHasAppliedReplicatedGlobalState = false;
	bPendingGameStateClockResync = false;
	bDriverNotifiedTransition = false;
	NextStormCellId = 1;
	WeatherTimeSeconds = 0.0f;
	AccumulatedCloudWindDrift = 0.0f;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	SurfaceSyncAccumulator = 0.0f;
	bIsTransitioning = false;

	OnWeatherPresetChanged.Clear();
	OnWeatherStateUpdated.Clear();
	OnWeatherStateUpdatedNative.Clear();

	Super::Deinitialize();
}

bool UJWeatherWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game
		|| WorldType == EWorldType::PIE
		|| WorldType == EWorldType::Editor;
}

bool UJWeatherWorldSubsystem::IsTickable() const
{
	if (!IsInitialized())
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	if (World->IsEditorWorld())
	{
		return bEditorPreviewEnabled;
	}

	return true;
}

void UJWeatherWorldSubsystem::Tick(float DeltaTime)
{
	if (!IsInitialized())
	{
		return;
	}

	Super::Tick(DeltaTime);

	const float SafeDeltaTime = FMath::IsFinite(DeltaTime) ? FMath::Max(DeltaTime, 0.0f) : 0.0f;
	WeatherTimeSeconds += SafeDeltaTime;

	const AJWeatherReplicationActor* RepActorConst = ReplicationActor.Get();
	const bool bDrivenByReplicatedServer = (RepActorConst != nullptr && !RepActorConst->HasAuthority());

	if (ActiveDriver && !bDrivenByReplicatedServer)
	{
#if WITH_EDITOR
		FEditorScriptExecutionGuard ScriptGuard;
#endif
		ActiveDriver->TickDriver(SafeDeltaTime);
		ActiveDriver->EvaluateGlobalWeather(CurrentGlobalWeather);
	}
	else if (bIsTransitioning)
	{
		TransitionElapsed += SafeDeltaTime;
		const float NormalizedAlpha = (ActiveTransitionDuration > KINDA_SMALL_NUMBER)
			? FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f)
			: 1.0f;
		const float BlendAlpha = ActiveTransitionCurve
			? FMath::Clamp(ActiveTransitionCurve->GetFloatValue(NormalizedAlpha), 0.0f, 1.0f)
			: NormalizedAlpha;

		CurrentGlobalWeather = FJWeatherState::Blend(TransitionFromState, TransitionTargetState, BlendAlpha);

		if (NormalizedAlpha >= 1.0f)
		{
			bIsTransitioning = false;
			CurrentGlobalWeather = TransitionTargetState;
			ActiveTransitionCurve = nullptr;
			TransitionElapsed = 0.0f;
			ActiveTransitionDuration = 0.0f;
		}
	}

	if (const FJWeatherCloudFragment* CloudFrag = CurrentGlobalWeather.FindFragment<FJWeatherCloudFragment>())
	{
		AccumulatedCloudWindDrift += FMath::Max(0.0f, CloudFrag->WindDriftSpeed) * SafeDeltaTime;
	}

	float SunElevation = 45.0f;
	if (UObject* Provider = TimeProvider.Get())
	{
#if WITH_EDITOR
		FEditorScriptExecutionGuard ScriptGuard;
#endif
		SunElevation = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(Provider);
	}

	SurfaceSimulator.TickSimulation(CurrentGlobalWeather, SafeDeltaTime, SunElevation, bSimulateSurfaceAccumulation, 0.0f);
	CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();

	PruneExpiredStormCells(GetWeatherTimeSeconds());

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			SurfaceSyncAccumulator += SafeDeltaTime;
			if (SurfaceSyncAccumulator >= FMath::Max(0.1f, SurfaceSyncIntervalSeconds))
			{
				SurfaceSyncAccumulator = 0.0f;
				RepActor->ServerSyncSurfaceState(SurfaceSimulator.GetState());
			}
		}
	}

	TArray<TObjectPtr<UJWeatherModule>, TInlineAllocator<16>> ModulesSnapshot(Modules);
	for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
	{
		if (IsValid(Module) && Module->bEnabled)
		{
#if WITH_EDITOR
			FEditorScriptExecutionGuard ScriptGuard;
#endif
			Module->ApplyWeatherState(CurrentGlobalWeather, SafeDeltaTime);
		}
	}

	OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
	OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
}

TStatId UJWeatherWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UJWeatherWorldSubsystem, STATGROUP_Tickables);
}

void UJWeatherWorldSubsystem::NotifyDriverPresetTransition(
	UJWeatherPreset* FromPreset,
	UJWeatherPreset* TargetPreset,
	float TransitionDuration,
	const FJWeatherState& DriverState,
	bool bUpdateSeed,
	int32 NewSeed)
{
	if (!IsValid(TargetPreset))
	{
		return;
	}

	bDriverNotifiedTransition = true;
	CurrentPreset = TargetPreset;
	if (bUpdateSeed)
	{
		CurrentSeed = NewSeed;
	}

	const float SafeDuration = FMath::Max(0.0f, TransitionDuration);
	if (SafeDuration <= 0.0f)
	{
		bIsTransitioning = false;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		ActiveTransitionCurve = nullptr;
		CurrentGlobalWeather = DriverState;
		CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
		TransitionFromState = CurrentGlobalWeather;
		TransitionTargetState = CurrentGlobalWeather;
	}

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerSetWeatherTransition(FromPreset, TargetPreset, SafeDuration, CurrentSeed);
		}
	}

	OnWeatherPresetChanged.Broadcast(CurrentPreset);
	if (SafeDuration <= 0.0f)
	{
		OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
		OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
	}
}

void UJWeatherWorldSubsystem::SetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration)
{
	if (!IsValid(Preset))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::SetWeatherPreset called with null or invalid preset."));
		return;
	}

	const float EffectiveDuration = (TransitionDuration < 0.0f) ? Preset->DefaultTransitionDuration : TransitionDuration;

	// If an active driver handles preset changes, delegate to it so its internal state stays authoritative.
	if (ActiveDriver)
	{
		const bool bWasTransitioning = bIsTransitioning;
		UJWeatherPreset* PreviousPreset = bWasTransitioning ? nullptr : CurrentPreset.Get();
		bDriverNotifiedTransition = false;
		if (ActiveDriver->HandleSetWeatherPreset(Preset, EffectiveDuration))
		{
			if (!bDriverNotifiedTransition)
			{
				FJWeatherState EvaluatedState = CurrentGlobalWeather;
				ActiveDriver->EvaluateGlobalWeather(EvaluatedState);
				NotifyDriverPresetTransition(PreviousPreset, Preset, FMath::Max(0.0f, EffectiveDuration), EvaluatedState, false);
			}
			return;
		}
	}

	const FJWeatherState TargetState = Preset->BuildWeatherState();
	// If interrupting an in-progress transition, pass nullptr for FromPreset so clients blend from their
	// current intermediate weather state instead of popping to 100% of the previous target preset.
	UJWeatherPreset* PreviousPreset = bIsTransitioning ? nullptr : CurrentPreset.Get();
	CurrentPreset = Preset;

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerSetWeatherTransition(PreviousPreset, Preset, FMath::Max(0.0f, EffectiveDuration), CurrentSeed);
		}
	}

	if (EffectiveDuration <= 0.0f)
	{
		bIsTransitioning = false;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		ActiveTransitionCurve = nullptr;
		CurrentGlobalWeather = TargetState;
		CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
		TransitionFromState = TargetState;
		TransitionTargetState = TargetState;

		OnWeatherPresetChanged.Broadcast(CurrentPreset);
		OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
		OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
	}
	else
	{
		TransitionFromState = CurrentGlobalWeather;
		TransitionTargetState = TargetState;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = EffectiveDuration;
		ActiveTransitionCurve = Preset->TransitionCurve;
		bIsTransitioning = true;

		OnWeatherPresetChanged.Broadcast(CurrentPreset);
	}
}

void UJWeatherWorldSubsystem::SetWeatherStateImmediate(const FJWeatherState& NewState)
{
	bIsTransitioning = false;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	ActiveTransitionCurve = nullptr;
	SurfaceSimulator.SetStateImmediate(NewState.SurfaceSimState);
	CurrentGlobalWeather = NewState;
	CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
	TransitionFromState = CurrentGlobalWeather;
	TransitionTargetState = CurrentGlobalWeather;

	if (ActiveDriver)
	{
		ActiveDriver->HandleSetWeatherStateImmediate(CurrentGlobalWeather);
	}

	if (CurrentPreset && (!NewState.ActivePresetTag.IsValid() || NewState.ActivePresetTag != CurrentPreset->PresetTag))
	{
		CurrentPreset = nullptr;
		OnWeatherPresetChanged.Broadcast(nullptr);
	}

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerSyncSurfaceState(SurfaceSimulator.GetState());
		}
	}

	OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
	OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
}

UJWeatherPreset* UJWeatherWorldSubsystem::GetCurrentPreset() const
{
	return CurrentPreset;
}

const FJWeatherState& UJWeatherWorldSubsystem::GetCurrentGlobalWeather() const
{
	return CurrentGlobalWeather;
}

void UJWeatherWorldSubsystem::SetSkyStyle(EJWeatherSkyStyle NewSkyStyle)
{
	FJWeatherState Updated = CurrentGlobalWeather;
	Updated.FindOrAddFragment<FJWeatherStylizedFragment>().SetSkyStylePreservingClouds(NewSkyStyle);
	SetWeatherStateImmediate(Updated);
}

EJWeatherSkyStyle UJWeatherWorldSubsystem::GetSkyStyle() const
{
	if (const FJWeatherStylizedFragment* Stylized = CurrentGlobalWeather.FindFragment<FJWeatherStylizedFragment>())
	{
		return Stylized->ResolveEffectiveSkyStyle();
	}
	return EJWeatherSkyStyle::Physical;
}

void UJWeatherWorldSubsystem::SetCloudRenderMode(EJWeatherCloudRenderMode NewRenderMode)
{
	FJWeatherState Updated = CurrentGlobalWeather;
	FJWeatherStylizedFragment& Stylized = Updated.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.CloudRenderMode = NewRenderMode;
	Stylized.bUseProceduralCloudLayers = true;
	Stylized.EnsureDefaultCloudLayers(1);
	SetWeatherStateImmediate(Updated);
}

EJWeatherCloudRenderMode UJWeatherWorldSubsystem::GetCloudRenderMode() const
{
	if (const FJWeatherStylizedFragment* Stylized = CurrentGlobalWeather.FindFragment<FJWeatherStylizedFragment>())
	{
		return Stylized->CloudRenderMode;
	}
	return EJWeatherCloudRenderMode::Stylized3D;
}

void UJWeatherWorldSubsystem::SetCloudLayerShape(int32 LayerIndex, EJWeatherCloudShape NewShape)
{
	FJWeatherState Updated = CurrentGlobalWeather;
	FJWeatherStylizedFragment& Stylized = Updated.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 SafeIdx = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(SafeIdx + 1);
	Stylized.CloudLayers[SafeIdx].SetShapePreservingShading(NewShape);
	SetWeatherStateImmediate(Updated);
}

void UJWeatherWorldSubsystem::SetCloudLayerShader(int32 LayerIndex, EJWeatherCloudShader NewShader)
{
	FJWeatherState Updated = CurrentGlobalWeather;
	FJWeatherStylizedFragment& Stylized = Updated.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 SafeIdx = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(SafeIdx + 1);
	Stylized.CloudLayers[SafeIdx].SetShaderPreservingShape(NewShader);
	SetWeatherStateImmediate(Updated);
}

void UJWeatherWorldSubsystem::SetCloudLayerGenerationMethod(int32 LayerIndex, EJWeatherCloudGenerationMethod NewMethod)
{
	FJWeatherState Updated = CurrentGlobalWeather;
	FJWeatherStylizedFragment& Stylized = Updated.FindOrAddFragment<FJWeatherStylizedFragment>();
	Stylized.bUseProceduralCloudLayers = true;
	const int32 SafeIdx = FMath::Max(0, LayerIndex);
	Stylized.EnsureDefaultCloudLayers(SafeIdx + 1);
	Stylized.CloudLayers[SafeIdx].SetGenerationMethodPreservingAll(NewMethod);
	SetWeatherStateImmediate(Updated);
}

FJWeatherState UJWeatherWorldSubsystem::SampleWeatherAtLocation(const FVector& WorldLocation) const
{
	FJWeatherState Result = CurrentGlobalWeather;

	TArray<const AJWeatherVolume*, TInlineAllocator<8>> SortedVolumes;
	SortedVolumes.Reserve(WeatherVolumes.Num());
	for (const TWeakObjectPtr<AJWeatherVolume>& WeakVolume : WeatherVolumes)
	{
		const AJWeatherVolume* Volume = WeakVolume.Get();
		if (IsValid(Volume) && Volume->bEnabled)
		{
			SortedVolumes.Add(Volume);
		}
	}

	Algo::StableSort(SortedVolumes, [](const AJWeatherVolume* A, const AJWeatherVolume* B)
	{
		if (A->Priority != B->Priority)
		{
			return A->Priority < B->Priority;
		}
		return A->GetUniqueID() < B->GetUniqueID();
	});

	for (const AJWeatherVolume* Volume : SortedVolumes)
	{
		const float Weight = Volume->ComputeBlendWeightAtLocation(WorldLocation);
		if (Weight > KINDA_SMALL_NUMBER)
		{
			Result.ApplyOverlay(Volume->BuildOverrideState(), Weight);
		}
	}

	const float CurrentTime = GetWeatherTimeSeconds();
	TArray<const FJWeatherStormCell*, TInlineAllocator<8>> SortedCells;
	SortedCells.Reserve(ActiveStormCells.Num());
	for (const FJWeatherStormCell& Cell : ActiveStormCells)
	{
		SortedCells.Add(&Cell);
	}
	Algo::Sort(SortedCells, [](const FJWeatherStormCell* A, const FJWeatherStormCell* B)
	{
		return A->CellId < B->CellId;
	});

	for (const FJWeatherStormCell* Cell : SortedCells)
	{
		const float Weight = Cell->ComputeWeightAtLocation(WorldLocation, CurrentTime);
		if (Weight > KINDA_SMALL_NUMBER && IsValid(Cell->StormPreset))
		{
			Result.ApplyOverlay(Cell->StormPreset->BuildWeatherState(), Weight);
		}
	}

	Result.ShelterFactor = GetShelterFactorAtLocation(WorldLocation);
	return Result;
}

float UJWeatherWorldSubsystem::GetWeatherTimeSeconds() const
{
	if (const AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		return RepActor->GetServerTimeSeconds();
	}

	return WeatherTimeSeconds;
}

void UJWeatherWorldSubsystem::SetActiveDriver(UJWeatherDriver* NewDriver)
{
	if (NewDriver && !IsValid(NewDriver))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::SetActiveDriver called with invalid/pending-kill driver."));
		return;
	}

	if (ActiveDriver == NewDriver)
	{
		return;
	}

	if (UJWeatherDriver* PreviousDriver = ActiveDriver)
	{
		ActiveDriver = nullptr;
		PreviousDriver->DeinitializeDriver();
	}

	ActiveDriver = NewDriver;

	if (ActiveDriver)
	{
		ActiveDriver->InitializeDriver(this);
	}
}

UJWeatherDriver* UJWeatherWorldSubsystem::GetActiveDriver() const
{
	return ActiveDriver;
}

void UJWeatherWorldSubsystem::RegisterModule(UJWeatherModule* Module)
{
	if (!IsValid(Module))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::RegisterModule called with null or invalid module."));
		return;
	}

	if (Modules.Contains(Module))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::RegisterModule: module %s is already registered."), *Module->GetName());
		return;
	}

	Modules.Add(Module);
	Algo::StableSort(Modules, [](const TObjectPtr<UJWeatherModule>& A, const TObjectPtr<UJWeatherModule>& B)
	{
		const int32 PriorityA = A ? A->ExecutionPriority : MAX_int32;
		const int32 PriorityB = B ? B->ExecutionPriority : MAX_int32;
		return PriorityA < PriorityB;
	});

	Module->InitializeModule(this);
}

void UJWeatherWorldSubsystem::UnregisterModule(UJWeatherModule* Module)
{
	if (!Module)
	{
		return;
	}

	if (Modules.RemoveSingle(Module) > 0)
	{
		Module->DeinitializeModule();
	}
}

const TArray<TObjectPtr<UJWeatherModule>>& UJWeatherWorldSubsystem::GetModules() const
{
	return Modules;
}

void UJWeatherWorldSubsystem::RegisterTimeProvider(UObject* Provider)
{
	if (!Provider)
	{
		TimeProvider.Reset();
		return;
	}

	if (!IsValid(Provider))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::RegisterTimeProvider called with invalid/pending-kill object."));
		return;
	}

	if (!Provider->Implements<UJWeatherTimeProvider>())
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::RegisterTimeProvider: object %s does not implement UJWeatherTimeProvider."), *Provider->GetName());
		return;
	}

	TimeProvider = Provider;
}

UObject* UJWeatherWorldSubsystem::GetTimeProvider() const
{
	return TimeProvider.Get();
}

void UJWeatherWorldSubsystem::RegisterWeatherVolume(AJWeatherVolume* Volume)
{
	if (!IsValid(Volume))
	{
		return;
	}

	WeatherVolumes.RemoveAllSwap([](const TWeakObjectPtr<AJWeatherVolume>& Ptr)
	{
		return !Ptr.IsValid();
	});
	WeatherVolumes.AddUnique(Volume);
}

void UJWeatherWorldSubsystem::UnregisterWeatherVolume(AJWeatherVolume* Volume)
{
	if (!Volume)
	{
		return;
	}

	WeatherVolumes.RemoveAll([Volume](const TWeakObjectPtr<AJWeatherVolume>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == Volume;
	});
}

void UJWeatherWorldSubsystem::RegisterExclusionVolume(AJWeatherExclusionVolume* Volume)
{
	if (!IsValid(Volume))
	{
		return;
	}

	ExclusionVolumes.RemoveAllSwap([](const TWeakObjectPtr<AJWeatherExclusionVolume>& Ptr)
	{
		return !Ptr.IsValid();
	});
	ExclusionVolumes.AddUnique(Volume);
}

void UJWeatherWorldSubsystem::UnregisterExclusionVolume(AJWeatherExclusionVolume* Volume)
{
	if (!Volume)
	{
		return;
	}

	ExclusionVolumes.RemoveAll([Volume](const TWeakObjectPtr<AJWeatherExclusionVolume>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == Volume;
	});
}

int32 UJWeatherWorldSubsystem::AddStormCell(const FJWeatherStormCell& Cell)
{
	FJWeatherStormCell NewCell = Cell;
	if (NewCell.CellId == INDEX_NONE)
	{
		NewCell.CellId = NextStormCellId++;
	}
	else if (NewCell.CellId >= NextStormCellId)
	{
		NextStormCellId = NewCell.CellId + 1;
	}

	if (NewCell.SpawnTimeSeconds <= 0.0f)
	{
		NewCell.SpawnTimeSeconds = GetWeatherTimeSeconds();
	}

	bool bUpdated = false;
	for (FJWeatherStormCell& Existing : ActiveStormCells)
	{
		if (Existing.CellId == NewCell.CellId)
		{
			Existing = NewCell;
			bUpdated = true;
			break;
		}
	}

	if (!bUpdated)
	{
		ActiveStormCells.Add(NewCell);
	}

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerAddOrUpdateStormCell(NewCell);
		}
	}

	return NewCell.CellId;
}

bool UJWeatherWorldSubsystem::RemoveStormCell(int32 CellId)
{
	const int32 Removed = ActiveStormCells.RemoveAll([CellId](const FJWeatherStormCell& Cell)
	{
		return Cell.CellId == CellId;
	});

	if (Removed > 0)
	{
		if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
		{
			if (RepActor->HasAuthority())
			{
				RepActor->ServerRemoveStormCell(CellId);
			}
		}
		return true;
	}

	return false;
}

void UJWeatherWorldSubsystem::ClearStormCells()
{
	ActiveStormCells.Reset();

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerClearStormCells();
		}
	}
}

const TArray<FJWeatherStormCell>& UJWeatherWorldSubsystem::GetStormCells() const
{
	return ActiveStormCells;
}

void UJWeatherWorldSubsystem::SetSurfaceSimulationEnabled(bool bEnable)
{
	bSimulateSurfaceAccumulation = bEnable;
}

bool UJWeatherWorldSubsystem::IsSurfaceSimulationEnabled() const
{
	return bSimulateSurfaceAccumulation;
}

void UJWeatherWorldSubsystem::SetSurfaceSimStateImmediate(const FJWeatherSurfaceSimState& NewState)
{
	SurfaceSimulator.SetStateImmediate(NewState);
	CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (RepActor->HasAuthority())
		{
			RepActor->ServerSyncSurfaceState(SurfaceSimulator.GetState());
		}
	}
}

const FJWeatherSurfaceSimState& UJWeatherWorldSubsystem::GetSurfaceSimState() const
{
	return SurfaceSimulator.GetState();
}

void UJWeatherWorldSubsystem::RegisterOcclusionComponent(UJWeatherOcclusionComponent* Component)
{
	if (!IsValid(Component))
	{
		return;
	}

	OcclusionComponent = Component;
}

void UJWeatherWorldSubsystem::UnregisterOcclusionComponent(UJWeatherOcclusionComponent* Component)
{
	if (!Component)
	{
		return;
	}

	if (OcclusionComponent.Get() == Component)
	{
		OcclusionComponent.Reset();
	}
}

UJWeatherOcclusionComponent* UJWeatherWorldSubsystem::GetOcclusionComponent() const
{
	return OcclusionComponent.Get();
}

float UJWeatherWorldSubsystem::GetShelterFactorAtLocation(const FVector& WorldLocation) const
{
	return GetShelterFactorForChannel(WorldLocation, EJWeatherShelterChannel::Any);
}

float UJWeatherWorldSubsystem::GetShelterFactorForChannel(const FVector& WorldLocation, EJWeatherShelterChannel Channel) const
{
	if (const UJWeatherOcclusionComponent* Occlusion = OcclusionComponent.Get())
	{
		return Occlusion->ComputeCpuShelterFactor(WorldLocation, ExclusionVolumes, Channel);
	}

	float MaxShelter = 0.0f;
	for (const TWeakObjectPtr<AJWeatherExclusionVolume>& WeakVolume : ExclusionVolumes)
	{
		if (const AJWeatherExclusionVolume* Volume = WeakVolume.Get())
		{
			MaxShelter = FMath::Max(MaxShelter, Volume->ComputeShelterFactorForChannel(WorldLocation, Channel));
			if (MaxShelter >= 1.0f)
			{
				return 1.0f;
			}
		}
	}

	return FMath::Clamp(MaxShelter, 0.0f, 1.0f);
}

void UJWeatherWorldSubsystem::RegisterReplicationActor(AJWeatherReplicationActor* Actor)
{
	if (!IsValid(Actor))
	{
		return;
	}

	if (ReplicationActor.Get() == Actor)
	{
		return;
	}

	if (AJWeatherReplicationActor* PreviousActor = ReplicationActor.Get())
	{
		UnregisterReplicationActor(PreviousActor);
	}

	ReplicationActor = Actor;

	if (!Actor->HasAuthority())
	{
		// Non-authoritative clients must follow the server's replicated weather rather than a local driver.
		if (ActiveDriver)
		{
			SetActiveDriver(nullptr);
		}

		ReplicatedGlobalStateHandle = Actor->OnReplicatedGlobalStateChanged.AddUObject(
			this, &UJWeatherWorldSubsystem::HandleReplicatedGlobalStateChanged);
		ReplicatedSurfaceStateHandle = Actor->OnReplicatedSurfaceStateChanged.AddUObject(
			this, &UJWeatherWorldSubsystem::HandleReplicatedSurfaceStateChanged);
		ReplicatedStormCellsHandle = Actor->OnReplicatedStormCellsChanged.AddUObject(
			this, &UJWeatherWorldSubsystem::HandleReplicatedStormCellsChanged);

		if (UWorld* World = GetWorld())
		{
			if (!Actor->HasReplicatedGameStateClock() && !GameStateSetHandle.IsValid())
			{
				GameStateSetHandle = World->GameStateSetEvent.AddUObject(
					this, &UJWeatherWorldSubsystem::HandleGameStateSet);
			}
		}

		if (Actor->GetReplicatedSurfaceState().bHasValidState)
		{
			HandleReplicatedSurfaceStateChanged(Actor->GetReplicatedSurfaceState());
		}

		if (Actor->GetReplicatedGlobalState().bHasValidState)
		{
			HandleReplicatedGlobalStateChanged(Actor->GetReplicatedGlobalState());
		}

		TArray<FJWeatherStormCell> ExistingCells = Actor->BuildStormCellsSnapshot();
		if (!ExistingCells.IsEmpty())
		{
			HandleReplicatedStormCellsChanged(ExistingCells);
		}
	}
	else
	{
		if (IsValid(CurrentPreset) && !Actor->GetReplicatedGlobalState().bHasValidState)
		{
			Actor->ServerSetWeatherTransition(nullptr, CurrentPreset, 0.0f, CurrentSeed);
			Actor->ServerSyncSurfaceState(SurfaceSimulator.GetState());
		}

		if (!ActiveStormCells.IsEmpty() && Actor->BuildStormCellsSnapshot().IsEmpty())
		{
			for (const FJWeatherStormCell& Cell : ActiveStormCells)
			{
				Actor->ServerAddOrUpdateStormCell(Cell);
			}
		}
	}
}

void UJWeatherWorldSubsystem::UnregisterReplicationActor(AJWeatherReplicationActor* Actor)
{
	if (!Actor || ReplicationActor.Get() != Actor)
	{
		return;
	}

	if (ReplicatedGlobalStateHandle.IsValid())
	{
		Actor->OnReplicatedGlobalStateChanged.Remove(ReplicatedGlobalStateHandle);
		ReplicatedGlobalStateHandle.Reset();
	}

	if (ReplicatedSurfaceStateHandle.IsValid())
	{
		Actor->OnReplicatedSurfaceStateChanged.Remove(ReplicatedSurfaceStateHandle);
		ReplicatedSurfaceStateHandle.Reset();
	}

	if (ReplicatedStormCellsHandle.IsValid())
	{
		Actor->OnReplicatedStormCellsChanged.Remove(ReplicatedStormCellsHandle);
		ReplicatedStormCellsHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		if (GameStateSetHandle.IsValid())
		{
			World->GameStateSetEvent.Remove(GameStateSetHandle);
			GameStateSetHandle.Reset();
		}
	}
	else
	{
		GameStateSetHandle.Reset();
	}

	bPendingGameStateClockResync = false;
	ReplicationActor.Reset();
}

AJWeatherReplicationActor* UJWeatherWorldSubsystem::GetReplicationActor() const
{
	return ReplicationActor.Get();
}

AJWeatherReplicationActor* UJWeatherWorldSubsystem::EnsureReplicationActor()
{
	if (AJWeatherReplicationActor* Existing = ReplicationActor.Get())
	{
		return Existing;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return nullptr;
	}

	const ENetMode NetMode = World->GetNetMode();
	if (NetMode != NM_DedicatedServer && NetMode != NM_ListenServer)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AJWeatherReplicationActor* Spawned = World->SpawnActor<AJWeatherReplicationActor>(
		AJWeatherReplicationActor::StaticClass(),
		FTransform::Identity,
		SpawnParams);

	if (Spawned)
	{
		RegisterReplicationActor(Spawned);
	}

	return Spawned;
}

void UJWeatherWorldSubsystem::SetEditorPreviewEnabled(bool bEnable)
{
	bEditorPreviewEnabled = bEnable;
}

bool UJWeatherWorldSubsystem::IsEditorPreviewEnabled() const
{
	return bEditorPreviewEnabled;
}

void UJWeatherWorldSubsystem::HandleReplicatedGlobalStateChanged(const FJWeatherReplicatedGlobalState& State)
{
	if (!State.bHasValidState)
	{
		return;
	}

	const FSoftObjectPath FromPath = State.FromPreset.ToSoftObjectPath();
	const FSoftObjectPath TargetPath = State.TargetPreset.ToSoftObjectPath();
	const bool bIsSameTransition = bHasAppliedReplicatedGlobalState
		&& !bPendingGameStateClockResync
		&& FromPath == LastReplicatedFromPresetPath
		&& TargetPath == LastReplicatedTargetPresetPath
		&& FMath::IsNearlyEqual(State.TransitionStartServerTime, LastReplicatedTransitionStartTime, KINDA_SMALL_NUMBER)
		&& FMath::IsNearlyEqual(State.TransitionDuration, LastReplicatedTransitionDuration, KINDA_SMALL_NUMBER)
		&& State.RandomSeed == LastReplicatedRandomSeed;

	if (bIsSameTransition)
	{
		return;
	}

	const bool bClockWasMissing = bPendingGameStateClockResync;
	LastReplicatedFromPresetPath = FromPath;
	LastReplicatedTargetPresetPath = TargetPath;
	LastReplicatedTransitionStartTime = State.TransitionStartServerTime;
	LastReplicatedTransitionDuration = State.TransitionDuration;
	LastReplicatedRandomSeed = State.RandomSeed;
	bHasAppliedReplicatedGlobalState = true;

	UJWeatherPreset* FromPreset = State.FromPreset.IsNull() ? nullptr : State.FromPreset.LoadSynchronous();
	UJWeatherPreset* TargetPreset = State.TargetPreset.IsNull() ? nullptr : State.TargetPreset.LoadSynchronous();
	CurrentSeed = State.RandomSeed;

	if (IsValid(TargetPreset))
	{
		const AJWeatherReplicationActor* RepActor = ReplicationActor.Get();
		const bool bHasServerClock = !RepActor || RepActor->HasReplicatedGameStateClock();
		const float ServerTime = RepActor
			? RepActor->GetServerTimeSeconds()
			: GetWeatherTimeSeconds();
		const float Elapsed = FMath::Max(0.0f, ServerTime - State.TransitionStartServerTime);
		const float Duration = FMath::Max(0.0f, State.TransitionDuration);
		const FJWeatherState TargetState = TargetPreset->BuildWeatherState();

		bPendingGameStateClockResync = !bHasServerClock && (Duration > KINDA_SMALL_NUMBER);

		const bool bPresetChanged = (CurrentPreset.Get() != TargetPreset) || !bClockWasMissing;
		CurrentPreset = TargetPreset;

		if (Duration <= KINDA_SMALL_NUMBER || Elapsed >= Duration)
		{
			bIsTransitioning = false;
			TransitionElapsed = 0.0f;
			ActiveTransitionDuration = 0.0f;
			ActiveTransitionCurve = nullptr;
			CurrentGlobalWeather = TargetState;
			CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
			TransitionFromState = TargetState;
			TransitionTargetState = TargetState;
		}
		else
		{
			TransitionFromState = IsValid(FromPreset) ? FromPreset->BuildWeatherState() : CurrentGlobalWeather;
			TransitionTargetState = TargetState;
			ActiveTransitionDuration = Duration;
			TransitionElapsed = Elapsed;
			ActiveTransitionCurve = TargetPreset->TransitionCurve;
			bIsTransitioning = true;

			const float NormalizedAlpha = FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f);
			const float BlendAlpha = ActiveTransitionCurve
				? FMath::Clamp(ActiveTransitionCurve->GetFloatValue(NormalizedAlpha), 0.0f, 1.0f)
				: NormalizedAlpha;
			CurrentGlobalWeather = FJWeatherState::Blend(TransitionFromState, TransitionTargetState, BlendAlpha);
			CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
		}

		if (bPresetChanged)
		{
			OnWeatherPresetChanged.Broadcast(CurrentPreset);
		}
		OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
		OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
	}
}

void UJWeatherWorldSubsystem::HandleReplicatedSurfaceStateChanged(const FJWeatherReplicatedSurfaceState& State)
{
	if (!State.bHasValidState)
	{
		return;
	}

	SurfaceSimulator.SetStateImmediate(State.SurfaceState);
	CurrentGlobalWeather.SurfaceSimState = SurfaceSimulator.GetState();
	OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
	OnWeatherStateUpdatedNative.Broadcast(CurrentGlobalWeather);
}

void UJWeatherWorldSubsystem::HandleGameStateSet(AGameStateBase* InGameState)
{
	(void)InGameState;

	if (UWorld* World = GetWorld())
	{
		if (GameStateSetHandle.IsValid())
		{
			World->GameStateSetEvent.Remove(GameStateSetHandle);
			GameStateSetHandle.Reset();
		}
	}

	if (AJWeatherReplicationActor* RepActor = ReplicationActor.Get())
	{
		if (!RepActor->HasAuthority() && RepActor->GetReplicatedGlobalState().bHasValidState)
		{
			bPendingGameStateClockResync = true;
			HandleReplicatedGlobalStateChanged(RepActor->GetReplicatedGlobalState());
		}
	}
}

void UJWeatherWorldSubsystem::HandleReplicatedStormCellsChanged(const TArray<FJWeatherStormCell>& Cells)
{
	ActiveStormCells = Cells;
}

void UJWeatherWorldSubsystem::PruneExpiredStormCells(float CurrentWeatherTime)
{
	if (ActiveStormCells.IsEmpty())
	{
		return;
	}

	AJWeatherReplicationActor* RepActor = ReplicationActor.Get();
	const bool bNotifyServer = RepActor && RepActor->HasAuthority();

	for (int32 Index = ActiveStormCells.Num() - 1; Index >= 0; --Index)
	{
		if (ActiveStormCells[Index].IsExpired(CurrentWeatherTime))
		{
			const int32 ExpiredId = ActiveStormCells[Index].CellId;
			ActiveStormCells.RemoveAtSwap(Index);
			if (bNotifyServer)
			{
				RepActor->ServerRemoveStormCell(ExpiredId);
			}
		}
	}
}
