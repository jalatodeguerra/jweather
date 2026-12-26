// Copyright JWeather. All Rights Reserved.

#include "Subsystem/JWeatherWorldSubsystem.h"

#include "Algo/StableSort.h"
#include "Curves/CurveFloat.h"
#include "Data/JWeatherPreset.h"
#include "Drivers/JWeatherDriver.h"
#include "Engine/World.h"
#include "JWeatherLog.h"
#include "Modules/JWeatherModule.h"
#include "Subsystem/JWeatherSettings.h"
#include "Time/JWeatherTimeProvider.h"

void UJWeatherWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	CurrentGlobalWeather.Reset();
	TransitionFromState.Reset();
	TransitionTargetState.Reset();
	CurrentPreset = nullptr;
	ActiveTransitionCurve = nullptr;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	bIsTransitioning = false;

	const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>();
	if (!Settings)
	{
		return;
	}

	bEditorPreviewEnabled = Settings->bEnableEditorPreview;

	if (Settings->DefaultDriverClass && !Settings->DefaultDriverClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UJWeatherDriver* DriverInstance = NewObject<UJWeatherDriver>(this, Settings->DefaultDriverClass);
		SetActiveDriver(DriverInstance);
	}

	for (const TSubclassOf<UJWeatherModule>& ModuleClass : Settings->DefaultModuleClasses)
	{
		if (ModuleClass && !ModuleClass->HasAnyClassFlags(CLASS_Abstract))
		{
			UJWeatherModule* ModuleInstance = NewObject<UJWeatherModule>(this, ModuleClass);
			RegisterModule(ModuleInstance);
		}
	}

	if (!Settings->DefaultWeatherPreset.IsNull())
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
}

void UJWeatherWorldSubsystem::Deinitialize()
{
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

	TimeProvider.Reset();
	CurrentPreset = nullptr;
	ActiveTransitionCurve = nullptr;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	bIsTransitioning = false;

	OnWeatherPresetChanged.Clear();
	OnWeatherStateUpdated.Clear();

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

	if (ActiveDriver)
	{
		ActiveDriver->TickDriver(DeltaTime);
		ActiveDriver->EvaluateGlobalWeather(CurrentGlobalWeather);
	}
	else if (bIsTransitioning)
	{
		TransitionElapsed += FMath::Max(DeltaTime, 0.0f);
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

	TArray<TObjectPtr<UJWeatherModule>> ModulesSnapshot = Modules;
	for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
	{
		if (IsValid(Module) && Module->bEnabled)
		{
			Module->ApplyWeatherState(CurrentGlobalWeather, DeltaTime);
		}
	}

	OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
}

TStatId UJWeatherWorldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UJWeatherWorldSubsystem, STATGROUP_Tickables);
}

void UJWeatherWorldSubsystem::SetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration)
{
	if (!IsValid(Preset))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherWorldSubsystem::SetWeatherPreset called with null or invalid preset."));
		return;
	}

	const float EffectiveDuration = (TransitionDuration < 0.0f) ? Preset->DefaultTransitionDuration : TransitionDuration;
	const FJWeatherState TargetState = Preset->BuildWeatherState();

	CurrentPreset = Preset;

	if (EffectiveDuration <= 0.0f)
	{
		bIsTransitioning = false;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		ActiveTransitionCurve = nullptr;
		CurrentGlobalWeather = TargetState;
		TransitionFromState = TargetState;
		TransitionTargetState = TargetState;

		OnWeatherPresetChanged.Broadcast(CurrentPreset);
		OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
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
	CurrentGlobalWeather = NewState;
	TransitionFromState = NewState;
	TransitionTargetState = NewState;

	OnWeatherStateUpdated.Broadcast(CurrentGlobalWeather);
}

UJWeatherPreset* UJWeatherWorldSubsystem::GetCurrentPreset() const
{
	return CurrentPreset;
}

const FJWeatherState& UJWeatherWorldSubsystem::GetCurrentGlobalWeather() const
{
	return CurrentGlobalWeather;
}

FJWeatherState UJWeatherWorldSubsystem::SampleWeatherAtLocation(const FVector& WorldLocation) const
{
	(void)WorldLocation;
	return CurrentGlobalWeather;
}

void UJWeatherWorldSubsystem::SetActiveDriver(UJWeatherDriver* NewDriver)
{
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

void UJWeatherWorldSubsystem::SetEditorPreviewEnabled(bool bEnable)
{
	bEditorPreviewEnabled = bEnable;
}

bool UJWeatherWorldSubsystem::IsEditorPreviewEnabled() const
{
	return bEditorPreviewEnabled;
}
