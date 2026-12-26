// Copyright JWeather. All Rights Reserved.

#include "JWeatherEditorModule.h"

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

#define LOCTEXT_NAMESPACE "FJWeatherEditorModule"

namespace JWeatherEditorConsole
{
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
			TEXT("JWeather State [%s:%s] Preset=%s Fragments=%d Wind=(%s) Cloud=(%s) Precip=(%s) Fog=(%s) SurfaceSim=(wet=%.2f puddle=%.2f snow=%.2f frost=%.2f) CustomScalars=%d"),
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
}

void FJWeatherEditorModule::StartupModule()
{
	RegisterConsoleCommands();
}

void FJWeatherEditorModule::ShutdownModule()
{
	UnregisterConsoleCommands();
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

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FJWeatherEditorModule, JWeatherEditor)
