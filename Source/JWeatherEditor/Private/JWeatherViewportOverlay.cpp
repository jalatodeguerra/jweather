// Copyright JWeather. All Rights Reserved.

#include "JWeatherViewportOverlay.h"

#include "CoreGlobals.h"
#include "DrawDebugHelpers.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Spatial/JWeatherExclusionVolume.h"
#include "Spatial/JWeatherStormCell.h"
#include "Spatial/JWeatherVolume.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

namespace JWeatherViewportOverlayInternal
{
	static constexpr float TickIntervalSeconds = 0.05f;
	static constexpr float GizmoLifeTimeSeconds = 0.055f;

	static UWorld* GetTargetWorld()
	{
		if (!GEditor)
		{
			return nullptr;
		}

		if (UWorld* PlayWorld = GEditor->PlayWorld)
		{
			return PlayWorld;
		}

		if (FWorldContext* PIEContext = GEditor->GetPIEWorldContext())
		{
			if (UWorld* PIEWorld = PIEContext->World())
			{
				return PIEWorld;
			}
		}

		return GEditor->GetEditorWorldContext().World();
	}
}

FJWeatherViewportOverlay::~FJWeatherViewportOverlay()
{
	Shutdown();
}

void FJWeatherViewportOverlay::SetEnabled(const bool bInEnabled)
{
	if (!bInEnabled || IsRunningCommandlet())
	{
		bEnabled = false;
		if (TickerHandle.IsValid())
		{
			FTSTicker::RemoveTicker(TickerHandle);
			TickerHandle.Reset();
		}
		return;
	}

	bEnabled = true;

	if (!TickerHandle.IsValid())
	{
		TickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			TEXT("JWeatherViewportOverlay"),
			JWeatherViewportOverlayInternal::TickIntervalSeconds,
			[this](float DeltaTime) -> bool
			{
				return Tick(DeltaTime);
			});
	}

	// Draw once immediately so gizmos appear on the next rendered frame.
	Tick(0.0f);
}

void FJWeatherViewportOverlay::Shutdown()
{
	SetEnabled(false);
}

bool FJWeatherViewportOverlay::Tick(float DeltaTime)
{
	if (!bEnabled || IsRunningCommandlet())
	{
		TickerHandle.Reset();
		return false;
	}

	if (!GEditor)
	{
		return true;
	}

	UWorld* TargetWorld = JWeatherViewportOverlayInternal::GetTargetWorld();
	if (!TargetWorld)
	{
		return true;
	}

	const float LifeTime = JWeatherViewportOverlayInternal::GizmoLifeTimeSeconds;
	DrawStormCells(TargetWorld, LifeTime);
	DrawWeatherVolumes(TargetWorld, LifeTime);
	DrawExclusionVolumes(TargetWorld, LifeTime);

	return true;
}

void FJWeatherViewportOverlay::DrawStormCells(UWorld* World, const float LifeTime) const
{
	if (!World)
	{
		return;
	}

	const UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>();
	if (!Subsystem)
	{
		return;
	}

	const float WeatherTime = Subsystem->GetWeatherTimeSeconds();
	const TArray<FJWeatherStormCell>& Cells = Subsystem->GetStormCells();

	const FVector XAxis(1.0, 0.0, 0.0);
	const FVector YAxis(0.0, 1.0, 0.0);

	for (const FJWeatherStormCell& Cell : Cells)
	{
		const FVector CellLocation = Cell.GetCurrentLocation(WeatherTime);

		// Outer radius ring (cyan) in the horizontal XY plane.
		if (Cell.Radius > 0.0f)
		{
			DrawDebugCircle(
				World,
				CellLocation,
				static_cast<double>(Cell.Radius),
				48,
				FColor::Cyan,
				/*bPersistentLines=*/false,
				LifeTime,
				/*DepthPriority=*/0,
				/*Thickness=*/20.0f,
				XAxis,
				YAxis,
				/*bDrawAxis=*/false);
		}

		// Inner core ring (orange) in the horizontal XY plane.
		if (Cell.InnerRadius > 0.0f)
		{
			DrawDebugCircle(
				World,
				CellLocation,
				static_cast<double>(Cell.InnerRadius),
				32,
				FColor::Orange,
				/*bPersistentLines=*/false,
				LifeTime,
				/*DepthPriority=*/0,
				/*Thickness=*/20.0f,
				XAxis,
				YAxis,
				/*bDrawAxis=*/false);
		}

		// Velocity vector arrow showing storm travel direction and speed.
		const double Speed = Cell.Velocity.Size();
		if (Speed > KINDA_SMALL_NUMBER)
		{
			const double MaxArrowLength = FMath::Max(2000.0, static_cast<double>(Cell.Radius));
			const double ArrowLength = FMath::Clamp(Speed * 10.0, 2000.0, MaxArrowLength);
			const FVector ArrowEnd = CellLocation + (Cell.Velocity / Speed) * ArrowLength;
			const float ArrowSize = FMath::Clamp(static_cast<float>(ArrowLength * 0.15), 400.0f, 3500.0f);

			DrawDebugDirectionalArrow(
				World,
				CellLocation,
				ArrowEnd,
				ArrowSize,
				FColor::Yellow,
				/*bPersistentLines=*/false,
				LifeTime,
				/*DepthPriority=*/0,
				/*Thickness=*/25.0f);
		}

		// Vertical center beacon line for visibility from anywhere in the level.
		DrawDebugLine(
			World,
			CellLocation,
			CellLocation + FVector(0.0, 0.0, 50000.0),
			FColor::Cyan,
			/*bPersistentLines=*/false,
			LifeTime,
			/*DepthPriority=*/0,
			/*Thickness=*/20.0f);

		const FString Label = FString::Printf(
			TEXT("Storm #%d (%.0f%% | %.0f m/s)"),
			Cell.CellId,
			Cell.Intensity * 100.0f,
			Speed * 0.01);
		DrawDebugString(
			World,
			CellLocation + FVector(0.0, 0.0, 2500.0),
			Label,
			/*TestBaseActor=*/nullptr,
			FColor::Cyan,
			LifeTime,
			/*bDrawShadow=*/true,
			/*FontScale=*/1.1f);
	}
}

void FJWeatherViewportOverlay::DrawWeatherVolumes(UWorld* World, const float LifeTime) const
{
	if (!World)
	{
		return;
	}

	for (TActorIterator<AJWeatherVolume> It(World); It; ++It)
	{
		const AJWeatherVolume* Volume = *It;
		if (!IsValid(Volume) || !Volume->bEnabled || Volume->bUnbound)
		{
			continue;
		}

		const FBox Bounds = Volume->GetComponentsBoundingBox(true);
		if (!Bounds.IsValid)
		{
			continue;
		}

		const FVector Center = Bounds.GetCenter();
		const FVector Extent = Bounds.GetExtent();

		DrawDebugBox(
			World,
			Center,
			Extent,
			FColor::Green,
			/*bPersistentLines=*/false,
			LifeTime,
			/*DepthPriority=*/0,
			/*Thickness=*/10.0f);

		if (Volume->BlendRadius > 0.0f)
		{
			DrawDebugBox(
				World,
				Center,
				Extent + FVector(static_cast<double>(Volume->BlendRadius)),
				FColor(64, 200, 96),
				/*bPersistentLines=*/false,
				LifeTime,
				/*DepthPriority=*/0,
				/*Thickness=*/4.0f);
		}

		const FString Label = FString::Printf(
			TEXT("WeatherVolume: %s (P=%d)"),
			*Volume->GetActorNameOrLabel(),
			Volume->Priority);
		DrawDebugString(
			World,
			Center + FVector(0.0, 0.0, Extent.Z + 50.0),
			Label,
			/*TestBaseActor=*/nullptr,
			FColor::Green,
			LifeTime,
			/*bDrawShadow=*/true,
			/*FontScale=*/1.0f);
	}
}

void FJWeatherViewportOverlay::DrawExclusionVolumes(UWorld* World, const float LifeTime) const
{
	if (!World)
	{
		return;
	}

	for (TActorIterator<AJWeatherExclusionVolume> It(World); It; ++It)
	{
		const AJWeatherExclusionVolume* Volume = *It;
		if (!IsValid(Volume) || !Volume->bEnabled)
		{
			continue;
		}

		const FBox Bounds = Volume->GetComponentsBoundingBox(true);
		if (!Bounds.IsValid)
		{
			continue;
		}

		const FVector Center = Bounds.GetCenter();
		const FVector Extent = Bounds.GetExtent();

		DrawDebugBox(
			World,
			Center,
			Extent,
			FColor::Magenta,
			/*bPersistentLines=*/false,
			LifeTime,
			/*DepthPriority=*/0,
			/*Thickness=*/10.0f);

		if (Volume->BlendRadius > 0.0f)
		{
			DrawDebugBox(
				World,
				Center,
				Extent + FVector(static_cast<double>(Volume->BlendRadius)),
				FColor(220, 64, 120),
				/*bPersistentLines=*/false,
				LifeTime,
				/*DepthPriority=*/0,
				/*Thickness=*/4.0f);
		}

		const FString Label = FString::Printf(
			TEXT("ExclusionVolume: %s (Shelter=%.2f)"),
			*Volume->GetActorNameOrLabel(),
			Volume->ShelterStrength);
		DrawDebugString(
			World,
			Center + FVector(0.0, 0.0, Extent.Z + 50.0),
			Label,
			/*TestBaseActor=*/nullptr,
			FColor::Magenta,
			LifeTime,
			/*bDrawShadow=*/true,
			/*FontScale=*/1.0f);
	}
}
