// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherPrecipitationFXModule.h"

#include "Data/JWeatherFragment.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Modules/JWeatherGameplayModule.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Occlusion/JWeatherOcclusionComponent.h"
#include "Subsystem/JWeatherSettings.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

UJWeatherPrecipitationFXModule::UJWeatherPrecipitationFXModule()
{
	ExecutionPriority = 40;
	EmitterHeightOffsetCm = 350.0f;
	DefaultRainSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/JWeather/FX/NS_JWeather_Rain.NS_JWeather_Rain")));
	DefaultSnowSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/JWeather/FX/NS_JWeather_Snow.NS_JWeather_Snow")));
	DefaultDustSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/JWeather/FX/NS_JWeather_Dust.NS_JWeather_Dust")));
	LightningStrikeSystem = TSoftObjectPtr<UNiagaraSystem>(
		FSoftObjectPath(TEXT("/JWeather/FX/NS_JWeather_Lightning.NS_JWeather_Lightning")));
	LightningRng.Initialize(LightningRandomSeed);
}

void UJWeatherPrecipitationFXModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	LightningRng.Initialize(LightningRandomSeed);
	CurrentLightningFlash = 0.0f;
	CurrentLightningColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);
	NextStrikeTimer = -1.0f;
}

void UJWeatherPrecipitationFXModule::DeinitializeModule_Implementation()
{
	DestroyEmitterComponent(RainComponent);
	DestroyEmitterComponent(SnowComponent);
	DestroyEmitterComponent(DustComponent);

	CurrentLightningFlash = 0.0f;
	NextStrikeTimer = -1.0f;
	OnLightningStrike.Clear();

	Super::DeinitializeModule_Implementation();
}

void UJWeatherPrecipitationFXModule::TriggerLightningStrike(const FVector& StrikeLocation, float FlashIntensity)
{
	const float ClampedFlash = FMath::Max(FlashIntensity, 0.0f);
	CurrentLightningFlash = FMath::Max(CurrentLightningFlash, ClampedFlash);

	const FVector FocusLocation = ResolveFocusLocation();
	const float DistanceCm = static_cast<float>(FVector::Dist(StrikeLocation, FocusLocation));

	UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;

	if (World && !LightningStrikeSystem.IsNull())
	{
		if (UNiagaraSystem* StrikeAsset = LightningStrikeSystem.LoadSynchronous())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				World,
				StrikeAsset,
				StrikeLocation,
				FRotator::ZeroRotator,
				FVector::OneVector,
				/*bAutoDestroy=*/true,
				/*bAutoActivate=*/true,
				ENCPoolMethod::None,
				/*bPreCullCheck=*/false);
		}
	}

	if (World)
	{
		PushLightningToMPC(World);
	}

	if (UJWeatherWorldSubsystem* ActiveSubsystem = GetWeatherSubsystem())
	{
		for (const TObjectPtr<UJWeatherModule>& Module : ActiveSubsystem->GetModules())
		{
			if (!IsValid(Module) || !Module->bEnabled)
			{
				continue;
			}

			if (UJWeatherGameplayModule* GameplayModule = Cast<UJWeatherGameplayModule>(Module.Get()))
			{
				GameplayModule->NotifyLightningStrike(StrikeLocation, DistanceCm, ClampedFlash);
			}
			else if (UJWeatherSkyAtmosphereModule* SkyModule = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
			{
				SkyModule->SetLightningFlashBoost(CurrentLightningFlash);
			}
		}
	}

	OnLightningStrike.Broadcast(StrikeLocation, DistanceCm, ClampedFlash);
}

float UJWeatherPrecipitationFXModule::GetCurrentLightningFlash() const
{
	return CurrentLightningFlash;
}

FVector UJWeatherPrecipitationFXModule::ResolveFocusLocation() const
{
	const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	const UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World)
	{
		return FVector::ZeroVector;
	}

	if (World->IsGameWorld())
	{
		if (const APlayerController* PlayerController = World->GetFirstPlayerController())
		{
			FVector ViewLocation = FVector::ZeroVector;
			FRotator ViewRotation = FRotator::ZeroRotator;
			PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
			return ViewLocation;
		}
	}

#if WITH_EDITOR
	// JWeatherCore is a runtime module without an UnrealEd dependency, so read the
	// renderer-provided editor viewport camera location from UWorld directly.
	if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		return World->ViewLocationsRenderedLastFrame[0];
	}
#endif

	return FVector::ZeroVector;
}

void UJWeatherPrecipitationFXModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	Super::ApplyWeatherState_Implementation(ResolvedState, DeltaTime);

	UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get();
	UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);
	const FVector FocusLocation = ResolveFocusLocation();
	const FVector EmitterLocation = FocusLocation + FVector(0.0, 0.0, static_cast<double>(EmitterHeightOffsetCm));

	UTextureRenderTarget2D* OcclusionRT = nullptr;
	if (UJWeatherOcclusionComponent* OcclusionComp = Subsystem->GetOcclusionComponent())
	{
		OcclusionComp->UpdateFocusLocation(FocusLocation);
		OcclusionRT = OcclusionComp->GetOcclusionRenderTarget();
	}

	FVector WindVelocity = FVector::ZeroVector;
	if (const FJWeatherWindFragment* Wind = ResolvedState.FindFragment<FJWeatherWindFragment>())
	{
		WindVelocity = Wind->GetWindDirectionVector() * FMath::Max(Wind->WindSpeed, 0.0f);
	}

	float RainIntensity = 0.0f;
	float SnowIntensity = 0.0f;
	float DustIntensity = 0.0f;
	float SizeMultiplier = 1.0f;
	float FallSpeedMultiplier = 1.0f;
	UNiagaraSystem* OverrideSystem = nullptr;

	if (const FJWeatherPrecipitationFragment* Precip = ResolvedState.FindFragment<FJWeatherPrecipitationFragment>())
	{
		RainIntensity = Precip->RainIntensity;
		SnowIntensity = Precip->SnowIntensity;
		DustIntensity = Precip->DustIntensity;
		SizeMultiplier = Precip->ParticleSizeMultiplier;
		FallSpeedMultiplier = Precip->FallSpeedMultiplier;
		if (!Precip->NiagaraSystemOverride.IsNull())
		{
			OverrideSystem = Precip->NiagaraSystemOverride.LoadSynchronous();
		}
	}

	UNiagaraSystem* RainAsset = (!DefaultRainSystem.IsNull()) ? DefaultRainSystem.LoadSynchronous() : nullptr;
	UNiagaraSystem* SnowAsset = (!DefaultSnowSystem.IsNull()) ? DefaultSnowSystem.LoadSynchronous() : nullptr;
	UNiagaraSystem* DustAsset = (!DefaultDustSystem.IsNull()) ? DefaultDustSystem.LoadSynchronous() : nullptr;

	if (OverrideSystem)
	{
		if (RainIntensity >= SnowIntensity && RainIntensity >= DustIntensity && RainIntensity > ActivationThreshold)
		{
			RainAsset = OverrideSystem;
		}
		else if (SnowIntensity >= DustIntensity && SnowIntensity > ActivationThreshold)
		{
			SnowAsset = OverrideSystem;
		}
		else if (DustIntensity > ActivationThreshold)
		{
			DustAsset = OverrideSystem;
		}
	}

	UpdateEmitterComponent(RainComponent, RainAsset, RainIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);
	UpdateEmitterComponent(SnowComponent, SnowAsset, SnowIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);
	UpdateEmitterComponent(DustComponent, DustAsset, DustIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);

	// Decay lightning flash smoothly
	if (CurrentLightningFlash > 0.0f)
	{
		CurrentLightningFlash *= FMath::Exp(-FMath::Max(LightningFlashDecayRate, 0.0f) * SafeDeltaTime);
		if (CurrentLightningFlash < KINDA_SMALL_NUMBER)
		{
			CurrentLightningFlash = 0.0f;
		}
	}

	if (const FJWeatherLightningFragment* Lightning = ResolvedState.FindFragment<FJWeatherLightningFragment>())
	{
		CurrentLightningColor = Lightning->FlashColor;

		if (Lightning->bEnabled && Lightning->StrikesPerMinute > 0.0f)
		{
			const float MeanInterval = 60.0f / Lightning->StrikesPerMinute;
			if (NextStrikeTimer < 0.0f)
			{
				NextStrikeTimer = static_cast<float>(LightningRng.FRandRange(MeanInterval * 0.5f, MeanInterval * 1.5f));
			}
			else
			{
				NextStrikeTimer -= SafeDeltaTime;
				if (NextStrikeTimer <= 0.0f)
				{
					const double MinRadius = static_cast<double>(FMath::Max(Lightning->MinStrikeRadiusCm, 0.0f));
					const double MaxRadius = FMath::Max(MinRadius, static_cast<double>(Lightning->MaxStrikeRadiusCm));
					const double Angle = LightningRng.FRandRange(0.0, UE_DOUBLE_TWO_PI);
					const double Radius = LightningRng.FRandRange(MinRadius, MaxRadius);
					const FVector StrikeLocation = FocusLocation + FVector(
						FMath::Cos(Angle) * Radius,
						FMath::Sin(Angle) * Radius,
						0.0);

					TriggerLightningStrike(StrikeLocation, Lightning->FlashIntensity);
					NextStrikeTimer = static_cast<float>(LightningRng.FRandRange(MeanInterval * 0.5f, MeanInterval * 1.5f));
				}
			}
		}
		else
		{
			NextStrikeTimer = -1.0f;
		}
	}
	else
	{
		CurrentLightningColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);
		NextStrikeTimer = -1.0f;
	}

	if (CurrentLightningFlash > 0.0f)
	{
		if (UJWeatherWorldSubsystem* ActiveSubsystem = GetWeatherSubsystem())
		{
			for (const TObjectPtr<UJWeatherModule>& Module : ActiveSubsystem->GetModules())
			{
				if (IsValid(Module) && Module->bEnabled)
				{
					if (UJWeatherSkyAtmosphereModule* SkyModule = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
					{
						SkyModule->SetLightningFlashBoost(CurrentLightningFlash);
					}
				}
			}
		}
	}

	PushLightningToMPC(World);
}

UMaterialParameterCollection* UJWeatherPrecipitationFXModule::ResolveTargetMPC() const
{
	if (!OverrideMPC.IsNull())
	{
		if (UMaterialParameterCollection* LoadedOverride = OverrideMPC.LoadSynchronous())
		{
			return LoadedOverride;
		}
	}

	const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>();
	if (Settings && !Settings->WeatherMPC.IsNull())
	{
		return Settings->WeatherMPC.LoadSynchronous();
	}

	return nullptr;
}

void UJWeatherPrecipitationFXModule::PushLightningToMPC(const UWorld* World) const
{
	if (!World)
	{
		return;
	}

	UMaterialParameterCollection* MPC = ResolveTargetMPC();
	if (!MPC)
	{
		return;
	}

	UMaterialParameterCollectionInstance* MPCInstance = World->GetParameterCollectionInstance(MPC);
	if (!MPCInstance)
	{
		return;
	}

	MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_LightningFlash, CurrentLightningFlash);
	MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_LightningColor, CurrentLightningColor);
}

void UJWeatherPrecipitationFXModule::UpdateEmitterComponent(
	TObjectPtr<UNiagaraComponent>& ComponentPtr,
	UNiagaraSystem* SystemAsset,
	float Intensity,
	const FVector& EmitterLocation,
	const FVector& WindVelocity,
	float SizeMultiplier,
	float FallSpeedMultiplier,
	UTextureRenderTarget2D* OcclusionRT,
	UWorld* World)
{
	const bool bShouldBeActive = (Intensity > ActivationThreshold) && (SystemAsset != nullptr);
	if (!bShouldBeActive)
	{
		if (IsValid(ComponentPtr))
		{
			ComponentPtr->SetVariableFloat(TEXT("Intensity"), 0.0f);
			ComponentPtr->DeactivateImmediate();
			ComponentPtr->SetVisibility(false, true);
		}
		return;
	}

	if (!IsValid(ComponentPtr) || ComponentPtr->GetAsset() != SystemAsset)
	{
		DestroyEmitterComponent(ComponentPtr);

		ComponentPtr = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			SystemAsset,
			EmitterLocation,
			FRotator::ZeroRotator,
			FVector::OneVector,
			/*bAutoDestroy=*/false,
			/*bAutoActivate=*/true,
			ENCPoolMethod::None,
			/*bPreCullCheck=*/false);
	}

	if (!IsValid(ComponentPtr))
	{
		return;
	}

	ComponentPtr->SetWorldLocation(EmitterLocation);
	ComponentPtr->SetVisibility(true, true);
	if (!ComponentPtr->IsActive())
	{
		ComponentPtr->Activate(true);
	}

	ComponentPtr->SetVariableFloat(TEXT("Intensity"), Intensity);
	ComponentPtr->SetVariableFloat(TEXT("ParticleSizeMultiplier"), SizeMultiplier);
	ComponentPtr->SetVariableFloat(TEXT("FallSpeedMultiplier"), FallSpeedMultiplier);
	ComponentPtr->SetVariableVec3(TEXT("WindVelocity"), WindVelocity);

	if (OcclusionRT)
	{
		ComponentPtr->SetVariableTextureRenderTarget(TEXT("OcclusionRT"), OcclusionRT);
	}
}

void UJWeatherPrecipitationFXModule::DestroyEmitterComponent(TObjectPtr<UNiagaraComponent>& ComponentPtr)
{
	if (IsValid(ComponentPtr))
	{
		ComponentPtr->DeactivateImmediate();
		ComponentPtr->DestroyComponent();
	}
	ComponentPtr = nullptr;
}
