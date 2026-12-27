// Copyright JWeather. All Rights Reserved.

#include "JWeatherEditorModule.h"

#include "Camera/PlayerCameraManager.h"
#include "CoreGlobals.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UIAction.h"
#include "Framework/Docking/TabManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "JWeatherLog.h"
#include "LevelEditor.h"
#include "LevelEditorViewport.h"
#include "SJWeatherEditorPreviewPanel.h"
#include "Spatial/JWeatherStormCell.h"
#include "Styling/AppStyle.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Textures/SlateIcon.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "ToolMenu.h"
#include "ToolMenuDelegates.h"
#include "ToolMenuEntry.h"
#include "ToolMenuSection.h"
#include "ToolMenus.h"
#include "UObject/Script.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "FJWeatherEditorModule"

const FName FJWeatherEditorModule::PreviewTabName(TEXT("JWeatherPreviewTab"));

namespace JWeatherEditorConsole
{
	static constexpr uint64 DebugHUDMessageKey = 0x4A57454154484552ULL;

	static UWorld* GetTargetWorld(const bool bPreferPIE, const TCHAR*& OutWorldLabel)
	{
		OutWorldLabel = TEXT("None");
		if (!GEditor)
		{
			return nullptr;
		}

		if (bPreferPIE)
		{
			if (UWorld* PlayWorld = GEditor->PlayWorld)
			{
				OutWorldLabel = TEXT("PIE");
				return PlayWorld;
			}

			if (FWorldContext* PIEContext = GEditor->GetPIEWorldContext())
			{
				if (UWorld* PIEWorld = PIEContext->World())
				{
					OutWorldLabel = TEXT("PIE");
					return PIEWorld;
				}
			}
		}

		if (UWorld* EditorWorld = GEditor->GetEditorWorldContext().World())
		{
			OutWorldLabel = TEXT("Editor");
			return EditorWorld;
		}

		return nullptr;
	}

	static FVector GetCameraOrOriginLocation(UWorld* TargetWorld, const bool bIsPIE)
	{
		if (bIsPIE && TargetWorld)
		{
			if (const APlayerController* PC = TargetWorld->GetFirstPlayerController())
			{
				if (const APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
				{
					return CamMgr->GetCameraLocation();
				}
				if (const APawn* Pawn = PC->GetPawn())
				{
					return Pawn->GetActorLocation();
				}
			}
		}

		if (GCurrentLevelEditingViewportClient)
		{
			return GCurrentLevelEditingViewportClient->GetViewLocation();
		}

		return FVector::ZeroVector;
	}

	static void HandleEditorPreviewCommand(const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.EditorPreview <0|1>"));
			return;
		}

		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.EditorPreview: GEditor is unavailable."));
			return;
		}

		bool bEnable = false;
		if (Args[0] == TEXT("1") || Args[0].Equals(TEXT("true"), ESearchCase::IgnoreCase))
		{
			bEnable = true;
		}
		else if (Args[0] == TEXT("0") || Args[0].Equals(TEXT("false"), ESearchCase::IgnoreCase))
		{
			bEnable = false;
		}
		else
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.EditorPreview: invalid argument '%s'. Expected 0 or 1."), *Args[0]);
			return;
		}

		UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
		if (!EditorWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.EditorPreview: editor world is unavailable."));
			return;
		}

		UJWeatherWorldSubsystem* Subsystem = EditorWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		if (!Subsystem)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.EditorPreview: UJWeatherWorldSubsystem not found on editor world '%s'."), *EditorWorld->GetName());
			return;
		}

		Subsystem->SetEditorPreviewEnabled(bEnable);
		UE_LOG(LogJWeather, Log, TEXT("jweather.EditorPreview: set EditorPreviewEnabled = %s on world '%s'."),
			Subsystem->IsEditorPreviewEnabled() ? TEXT("true") : TEXT("false"),
			*EditorWorld->GetName());
	}

	static void HandleDebugStateCommand()
	{
		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.DebugState: GEditor is unavailable."));
			return;
		}

		const TCHAR* WorldLabel = TEXT("None");
		UWorld* TargetWorld = GetTargetWorld(true, WorldLabel);
		if (!TargetWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.DebugState: no active PIE or Editor world found."));
			return;
		}

		const UJWeatherWorldSubsystem* Subsystem = TargetWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		if (!Subsystem)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.DebugState: UJWeatherWorldSubsystem not found on %s world '%s'."),
				WorldLabel, *TargetWorld->GetName());
			return;
		}

		const FJWeatherState& State = Subsystem->GetCurrentGlobalWeather();
		const FJWeatherWindFragment* Wind = State.FindFragment<FJWeatherWindFragment>();
		const FJWeatherCloudFragment* Cloud = State.FindFragment<FJWeatherCloudFragment>();
		const FJWeatherPrecipitationFragment* Precip = State.FindFragment<FJWeatherPrecipitationFragment>();
		const FJWeatherFogFragment* Fog = State.FindFragment<FJWeatherFogFragment>();

		const FString WindStr = Wind
			? FString::Printf(TEXT("speed=%.2f dir=%.1f deg"), Wind->WindSpeed, Wind->WindDirectionDegrees)
			: TEXT("none");
		const FString CloudStr = Cloud
			? FString::Printf(TEXT("coverage=%.2f"), Cloud->Coverage)
			: TEXT("none");
		const FString PrecipStr = Precip
			? FString::Printf(TEXT("rain=%.2f snow=%.2f"), Precip->RainIntensity, Precip->SnowIntensity)
			: TEXT("none");
		const FString FogStr = Fog
			? FString::Printf(TEXT("density=%.4f"), Fog->FogDensity)
			: TEXT("none");

		UE_LOG(LogJWeather, Log,
			TEXT("JWeather State [%s:%s] Preset=%s Fragments=%d Wind=(%s) Cloud=(%s) Precip=(%s) Fog=(%s) SurfaceSim=(wet=%.2f puddle=%.2f snow=%.2f frost=%.2f) StormCells=%d CustomScalars=%d"),
			WorldLabel,
			*TargetWorld->GetName(),
			*State.ActivePresetTag.ToString(),
			State.Fragments.Num(),
			*WindStr,
			*CloudStr,
			*PrecipStr,
			*FogStr,
			State.SurfaceSimState.Wetness,
			State.SurfaceSimState.PuddleLevel,
			State.SurfaceSimState.SnowAccumulation,
			State.SurfaceSimState.FrostLevel,
			Subsystem->GetStormCells().Num(),
			State.CustomScalars.Num());
	}

	static void HandleSetPresetCommand(const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.SetPreset <AssetObjectPath> [TransitionSeconds]"));
			return;
		}

		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetPreset: GEditor is unavailable."));
			return;
		}

		float TransitionSeconds = -1.0f;
		if (Args.Num() >= 2)
		{
			if (!LexTryParseString(TransitionSeconds, *Args[1]))
			{
				UE_LOG(LogJWeather, Warning, TEXT("jweather.SetPreset: invalid TransitionSeconds '%s'."), *Args[1]);
				return;
			}
		}

		UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, *Args[0]);
		if (!Preset)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetPreset: failed to load UJWeatherPreset at '%s'."), *Args[0]);
			return;
		}

		const TCHAR* WorldLabel = TEXT("None");
		UWorld* TargetWorld = GetTargetWorld(true, WorldLabel);
		if (!TargetWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetPreset: no active PIE or Editor world found."));
			return;
		}

		UJWeatherWorldSubsystem* Subsystem = TargetWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		if (!Subsystem)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetPreset: UJWeatherWorldSubsystem not found on %s world '%s'."),
				WorldLabel, *TargetWorld->GetName());
			return;
		}

		Subsystem->SetWeatherPreset(Preset, TransitionSeconds);
		UE_LOG(LogJWeather, Log, TEXT("jweather.SetPreset: applied preset '%s' (transition=%.2fs) on %s world '%s'."),
			*Preset->GetPathName(),
			TransitionSeconds,
			WorldLabel,
			*TargetWorld->GetName());
	}

	static void HandleSetTimeOfDayCommand(const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.SetTimeOfDay <0..24>"));
			return;
		}

		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetTimeOfDay: GEditor is unavailable."));
			return;
		}

		float Hours = 0.0f;
		if (!LexTryParseString(Hours, *Args[0]))
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetTimeOfDay: invalid hours value '%s'."), *Args[0]);
			return;
		}

		const TCHAR* WorldLabel = TEXT("None");
		UWorld* TargetWorld = GetTargetWorld(true, WorldLabel);
		if (!TargetWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetTimeOfDay: no active PIE or Editor world found."));
			return;
		}

		AJWeatherDefaultSkyRig* SkyRig = nullptr;
		for (TActorIterator<AJWeatherDefaultSkyRig> It(TargetWorld); It; ++It)
		{
			if (IsValid(*It))
			{
				SkyRig = *It;
				break;
			}
		}

		if (!SkyRig)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SetTimeOfDay: no AJWeatherDefaultSkyRig found in %s world '%s'."),
				WorldLabel, *TargetWorld->GetName());
			return;
		}

		SkyRig->SetTimeOfDayHours(Hours);
		UE_LOG(LogJWeather, Log, TEXT("jweather.SetTimeOfDay: set TimeOfDayHours = %.2f on '%s' in %s world '%s'."),
			SkyRig->TimeOfDayHours,
			*SkyRig->GetName(),
			WorldLabel,
			*TargetWorld->GetName());
	}

	static void HandleSpawnStormCellCommand(const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.SpawnStormCell <PresetObjectPath> [RadiusCm] [Intensity]"));
			return;
		}

		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: GEditor is unavailable."));
			return;
		}

		float RadiusCm = 50000.0f;
		if (Args.Num() >= 2)
		{
			if (!LexTryParseString(RadiusCm, *Args[1]))
			{
				UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: invalid RadiusCm '%s'."), *Args[1]);
				return;
			}
			RadiusCm = FMath::Max(1.0f, RadiusCm);
		}

		float Intensity = 1.0f;
		if (Args.Num() >= 3)
		{
			if (!LexTryParseString(Intensity, *Args[2]))
			{
				UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: invalid Intensity '%s'."), *Args[2]);
				return;
			}
			Intensity = FMath::Clamp(Intensity, 0.0f, 1.0f);
		}

		UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, *Args[0]);
		if (!Preset)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: failed to load UJWeatherPreset at '%s'."), *Args[0]);
			return;
		}

		const TCHAR* WorldLabel = TEXT("None");
		UWorld* TargetWorld = GetTargetWorld(true, WorldLabel);
		if (!TargetWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: no active PIE or Editor world found."));
			return;
		}

		UJWeatherWorldSubsystem* Subsystem = TargetWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		if (!Subsystem)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.SpawnStormCell: UJWeatherWorldSubsystem not found on %s world '%s'."),
				WorldLabel, *TargetWorld->GetName());
			return;
		}

		const bool bIsPIE = (TargetWorld->WorldType == EWorldType::PIE);
		const FVector SpawnOrigin = GetCameraOrOriginLocation(TargetWorld, bIsPIE);

		FJWeatherStormCell Cell;
		Cell.Origin = SpawnOrigin;
		Cell.Velocity = FVector::ZeroVector;
		Cell.SpawnTimeSeconds = Subsystem->GetWeatherTimeSeconds();
		Cell.LifetimeSeconds = 0.0f;
		Cell.Radius = RadiusCm;
		Cell.InnerRadius = RadiusCm * 0.3f;
		Cell.Intensity = Intensity;
		Cell.StormPreset = Preset;

		const int32 CellId = Subsystem->AddStormCell(Cell);
		UE_LOG(LogJWeather, Log,
			TEXT("jweather.SpawnStormCell: spawned CellId=%d preset='%s' origin=(%.0f, %.0f, %.0f) radius=%.0fcm intensity=%.2f on %s world '%s'."),
			CellId,
			*Preset->GetPathName(),
			SpawnOrigin.X, SpawnOrigin.Y, SpawnOrigin.Z,
			RadiusCm,
			Intensity,
			WorldLabel,
			*TargetWorld->GetName());
	}

	static void HandleClearStormCellsCommand()
	{
		if (!GEditor)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.ClearStormCells: GEditor is unavailable."));
			return;
		}

		const TCHAR* WorldLabel = TEXT("None");
		UWorld* TargetWorld = GetTargetWorld(true, WorldLabel);
		if (!TargetWorld)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.ClearStormCells: no active PIE or Editor world found."));
			return;
		}

		UJWeatherWorldSubsystem* Subsystem = TargetWorld->GetSubsystem<UJWeatherWorldSubsystem>();
		if (!Subsystem)
		{
			UE_LOG(LogJWeather, Warning, TEXT("jweather.ClearStormCells: UJWeatherWorldSubsystem not found on %s world '%s'."),
				WorldLabel, *TargetWorld->GetName());
			return;
		}

		const int32 PreviousCount = Subsystem->GetStormCells().Num();
		Subsystem->ClearStormCells();
		UE_LOG(LogJWeather, Log, TEXT("jweather.ClearStormCells: cleared %d storm cell(s) on %s world '%s'."),
			PreviousCount,
			WorldLabel,
			*TargetWorld->GetName());
	}
}

void FJWeatherEditorModule::StartupModule()
{
	RegisterConsoleCommands();

	if (!IsRunningCommandlet())
	{
		RegisterTabSpawner();

		ToolMenusStartupHandle = UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FJWeatherEditorModule::RegisterMenus));
	}
}

void FJWeatherEditorModule::ShutdownModule()
{
	UnregisterMenus();
	UnregisterTabSpawner();
	ViewportOverlay.Shutdown();
	SetDebugHUDEnabled(false);
	UnregisterConsoleCommands();
}

void FJWeatherEditorModule::RegisterTabSpawner()
{
	if (bTabSpawnerRegistered || IsRunningCommandlet())
	{
		return;
	}

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		PreviewTabName,
		FOnSpawnTab::CreateRaw(this, &FJWeatherEditorModule::SpawnPreviewTab))
		.SetDisplayName(LOCTEXT("PreviewTabDisplayName", "JWeather Preview"))
		.SetTooltipText(LOCTEXT("PreviewTabTooltip", "Open the JWeather live authoring and preview dock."))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory())
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.VolumetricCloudComponent"));

	bTabSpawnerRegistered = true;
}

void FJWeatherEditorModule::UnregisterTabSpawner()
{
	if (TSharedPtr<SDockTab> OpenTab = PreviewTabWeak.Pin())
	{
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			OpenTab->RequestCloseTab();
		}
	}
	PreviewTabWeak.Reset();

	if (!bTabSpawnerRegistered)
	{
		return;
	}

	if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
	{
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PreviewTabName);
	}

	bTabSpawnerRegistered = false;
}

void FJWeatherEditorModule::RegisterMenus()
{
	if (IsRunningCommandlet() || !UToolMenus::IsToolMenuUIEnabled())
	{
		return;
	}

	UToolMenus* ToolMenus = UToolMenus::Get();
	if (!ToolMenus)
	{
		return;
	}

	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* PlayToolBar = ToolMenus->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
	if (!PlayToolBar)
	{
		return;
	}

	FToolMenuSection& Section = PlayToolBar->FindOrAddSection("JWeather");
	Section.AddEntry(FToolMenuEntry::InitToolBarButton(
		"JWeatherPreviewButton",
		FToolUIActionChoice(FExecuteAction::CreateLambda([]()
		{
			if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
			{
				FGlobalTabmanager::Get()->TryInvokeTab(FJWeatherEditorModule::PreviewTabName);
			}
		})),
		LOCTEXT("ToolbarLabel", "JWeather"),
		LOCTEXT("ToolbarTooltip", "Open the JWeather live authoring and preview panel."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.VolumetricCloudComponent")));
}

void FJWeatherEditorModule::UnregisterMenus()
{
	if (ToolMenusStartupHandle.IsValid())
	{
		UToolMenus::UnRegisterStartupCallback(ToolMenusStartupHandle);
		ToolMenusStartupHandle.Reset();
	}

	if (!IsRunningCommandlet())
	{
		UToolMenus::UnregisterOwner(this);
	}
}

TSharedRef<SDockTab> FJWeatherEditorModule::SpawnPreviewTab(const FSpawnTabArgs& Args)
{
	TSharedRef<SDockTab> Tab = SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SJWeatherEditorPreviewPanel)
			.OnGetGizmosEnabled(FJWeatherGetBoolDelegate::CreateLambda([]() -> bool
			{
				if (const FJWeatherEditorModule* Module = FModuleManager::GetModulePtr<FJWeatherEditorModule>(TEXT("JWeatherEditor")))
				{
					return Module->GetViewportOverlay().IsEnabled();
				}
				return false;
			}))
			.OnSetGizmosEnabled(FJWeatherSetBoolDelegate::CreateLambda([](const bool bEnable)
			{
				if (FJWeatherEditorModule* Module = FModuleManager::GetModulePtr<FJWeatherEditorModule>(TEXT("JWeatherEditor")))
				{
					Module->GetViewportOverlay().SetEnabled(bEnable);
				}
			}))
		];

	PreviewTabWeak = Tab;
	return Tab;
}

void FJWeatherEditorModule::RegisterConsoleCommands()
{
	IConsoleManager& ConsoleManager = IConsoleManager::Get();

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.EditorPreview"),
		TEXT("Toggles JWeather editor preview ticking on the Editor world. Usage: jweather.EditorPreview <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&JWeatherEditorConsole::HandleEditorPreviewCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.DebugState"),
		TEXT("Logs the active FJWeatherState from the PIE world if active, otherwise the Editor world."),
		FConsoleCommandDelegate::CreateStatic(&JWeatherEditorConsole::HandleDebugStateCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.SetPreset"),
		TEXT("Loads a UJWeatherPreset asset and applies it to the PIE world if active, otherwise the Editor world. Usage: jweather.SetPreset <AssetObjectPath> [TransitionSeconds]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&JWeatherEditorConsole::HandleSetPresetCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.SetTimeOfDay"),
		TEXT("Sets TimeOfDayHours on the active AJWeatherDefaultSkyRig in PIE or Editor. Usage: jweather.SetTimeOfDay <0..24>"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&JWeatherEditorConsole::HandleSetTimeOfDayCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.SpawnStormCell"),
		TEXT("Spawns a FJWeatherStormCell at the active camera/origin. Usage: jweather.SpawnStormCell <PresetObjectPath> [RadiusCm] [Intensity]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&JWeatherEditorConsole::HandleSpawnStormCellCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.ClearStormCells"),
		TEXT("Clears all active storm cells on the PIE or Editor world subsystem."),
		FConsoleCommandDelegate::CreateStatic(&JWeatherEditorConsole::HandleClearStormCellsCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.DebugHUD"),
		TEXT("Toggles the on-screen JWeather debug overlay. Usage: jweather.DebugHUD <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateRaw(this, &FJWeatherEditorModule::HandleDebugHUDCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.ShowGizmos"),
		TEXT("Toggles Editor viewport debug gizmos for storm cells, weather volumes, and exclusion volumes. Usage: jweather.ShowGizmos <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateRaw(this, &FJWeatherEditorModule::HandleShowGizmosCommand),
		ECVF_Default));

	RegisteredConsoleCommands.Add(ConsoleManager.RegisterConsoleCommand(
		TEXT("jweather.OpenPreviewPanel"),
		TEXT("Opens the JWeather Preview dockable Level Editor tab."),
		FConsoleCommandDelegate::CreateRaw(this, &FJWeatherEditorModule::HandleOpenPreviewPanelCommand),
		ECVF_Default));
}

void FJWeatherEditorModule::UnregisterConsoleCommands()
{
	IConsoleManager& ConsoleManager = IConsoleManager::Get();
	for (IConsoleObject* ConsoleObject : RegisteredConsoleCommands)
	{
		if (ConsoleObject)
		{
			ConsoleManager.UnregisterConsoleObject(ConsoleObject);
		}
	}
	RegisteredConsoleCommands.Empty();
}

void FJWeatherEditorModule::HandleDebugHUDCommand(const TArray<FString>& Args)
{
	if (Args.Num() < 1)
	{
		UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.DebugHUD <0|1>"));
		return;
	}

	bool bEnable = false;
	if (Args[0] == TEXT("1") || Args[0].Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		bEnable = true;
	}
	else if (Args[0] == TEXT("0") || Args[0].Equals(TEXT("false"), ESearchCase::IgnoreCase))
	{
		bEnable = false;
	}
	else
	{
		UE_LOG(LogJWeather, Warning, TEXT("jweather.DebugHUD: invalid argument '%s'. Expected 0 or 1."), *Args[0]);
		return;
	}

	SetDebugHUDEnabled(bEnable);
	UE_LOG(LogJWeather, Log, TEXT("jweather.DebugHUD: %s."), bEnable ? TEXT("enabled") : TEXT("disabled"));
}

void FJWeatherEditorModule::HandleShowGizmosCommand(const TArray<FString>& Args)
{
	if (Args.Num() < 1)
	{
		UE_LOG(LogJWeather, Warning, TEXT("Usage: jweather.ShowGizmos <0|1>"));
		return;
	}

	bool bEnable = false;
	if (Args[0] == TEXT("1") || Args[0].Equals(TEXT("true"), ESearchCase::IgnoreCase))
	{
		bEnable = true;
	}
	else if (Args[0] == TEXT("0") || Args[0].Equals(TEXT("false"), ESearchCase::IgnoreCase))
	{
		bEnable = false;
	}
	else
	{
		UE_LOG(LogJWeather, Warning, TEXT("jweather.ShowGizmos: invalid argument '%s'. Expected 0 or 1."), *Args[0]);
		return;
	}

	ViewportOverlay.SetEnabled(bEnable);
	UE_LOG(LogJWeather, Log, TEXT("jweather.ShowGizmos: %s."), ViewportOverlay.IsEnabled() ? TEXT("enabled") : TEXT("disabled"));
}

void FJWeatherEditorModule::HandleOpenPreviewPanelCommand()
{
	if (IsRunningCommandlet() || !FSlateApplication::IsInitialized())
	{
		UE_LOG(LogJWeather, Warning, TEXT("jweather.OpenPreviewPanel: unavailable in commandlet or headless mode."));
		return;
	}

	FGlobalTabmanager::Get()->TryInvokeTab(PreviewTabName);
}

void FJWeatherEditorModule::SetDebugHUDEnabled(const bool bEnable)
{
	bDebugHUDEnabled = bEnable;

	if (!bEnable)
	{
		if (DebugHUDTickerHandle.IsValid())
		{
			FTSTicker::RemoveTicker(DebugHUDTickerHandle);
			DebugHUDTickerHandle.Reset();
		}

		if (GEngine)
		{
			GEngine->RemoveOnScreenDebugMessage(JWeatherEditorConsole::DebugHUDMessageKey);
		}
		return;
	}

	if (!DebugHUDTickerHandle.IsValid())
	{
		DebugHUDTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			TEXT("JWeatherDebugHUD"),
			0.1f,
			[this](float DeltaTime) -> bool
			{
				return TickDebugHUD(DeltaTime);
			});
	}
}

bool FJWeatherEditorModule::TickDebugHUD(float DeltaTime)
{
	if (!bDebugHUDEnabled)
	{
		DebugHUDTickerHandle.Reset();
		return false;
	}

	if (!GEngine)
	{
		return true;
	}

	const TCHAR* WorldLabel = TEXT("None");
	UWorld* TargetWorld = JWeatherEditorConsole::GetTargetWorld(true, WorldLabel);
	if (!TargetWorld)
	{
		GEngine->AddOnScreenDebugMessage(
			JWeatherEditorConsole::DebugHUDMessageKey,
			0.25f,
			FColor::Yellow,
			TEXT("[JWeather] No active PIE or Editor world."));
		return true;
	}

	const UJWeatherWorldSubsystem* Subsystem = TargetWorld->GetSubsystem<UJWeatherWorldSubsystem>();
	if (!Subsystem)
	{
		GEngine->AddOnScreenDebugMessage(
			JWeatherEditorConsole::DebugHUDMessageKey,
			0.25f,
			FColor::Yellow,
			FString::Printf(TEXT("[JWeather] %s:%s - UJWeatherWorldSubsystem missing."), WorldLabel, *TargetWorld->GetName()));
		return true;
	}

	const FJWeatherState& State = Subsystem->GetCurrentGlobalWeather();
	const FJWeatherWindFragment* Wind = State.FindFragment<FJWeatherWindFragment>();
	const FJWeatherPrecipitationFragment* Precip = State.FindFragment<FJWeatherPrecipitationFragment>();
	const FJWeatherFogFragment* Fog = State.FindFragment<FJWeatherFogFragment>();

	FString TimeStr = TEXT("N/A");
	if (UObject* TimeProvider = Subsystem->GetTimeProvider())
	{
		if (TimeProvider->GetClass()->ImplementsInterface(UJWeatherTimeProvider::StaticClass()))
		{
#if WITH_EDITOR
			FEditorScriptExecutionGuard ScriptGuard;
#endif
			const float Hours = IJWeatherTimeProvider::Execute_GetTimeOfDayHours(TimeProvider);
			const int32 WholeHours = FMath::FloorToInt(Hours);
			const int32 Minutes = FMath::FloorToInt((Hours - WholeHours) * 60.0f);
			TimeStr = FString::Printf(TEXT("%02d:%02d (%.2fh)"), WholeHours, Minutes, Hours);
		}
	}

	const float WindSpeed = Wind ? Wind->WindSpeed : 0.0f;
	const float WindDir = Wind ? Wind->WindDirectionDegrees : 0.0f;
	const float Rain = Precip ? Precip->RainIntensity : 0.0f;
	const float Snow = Precip ? Precip->SnowIntensity : 0.0f;
	const float FogDensity = Fog ? Fog->FogDensity : 0.0f;

	const FString HudText = FString::Printf(
		TEXT("[JWeather %s] Preset: %s | Time: %s\n")
		TEXT("Wind: %.1f m/s @ %.0f deg | Rain: %.2f Snow: %.2f | Fog: %.4f\n")
		TEXT("Surface: Wet=%.2f Puddle=%.2f Snow=%.2f Frost=%.2f | Shelter=%.2f | StormCells: %d"),
		WorldLabel,
		State.ActivePresetTag.IsValid() ? *State.ActivePresetTag.ToString() : TEXT("None"),
		*TimeStr,
		WindSpeed,
		WindDir,
		Rain,
		Snow,
		FogDensity,
		State.SurfaceSimState.Wetness,
		State.SurfaceSimState.PuddleLevel,
		State.SurfaceSimState.SnowAccumulation,
		State.SurfaceSimState.FrostLevel,
		State.ShelterFactor,
		Subsystem->GetStormCells().Num());

	GEngine->AddOnScreenDebugMessage(
		JWeatherEditorConsole::DebugHUDMessageKey,
		0.25f,
		FColor::Cyan,
		HudText);

	return true;
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherEditorModule, JWeatherEditor)
