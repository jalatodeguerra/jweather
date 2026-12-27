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
	CachedNiagaraSystems.Reset();
	FailedNiagaraPaths.Reset();
	CachedMPCAsset = nullptr;
	CachedMPCInstance.Reset();
	CachedMPCPath.Reset();
	FailedMPCPath.Reset();
}

void UJWeatherPrecipitationFXModule::DeinitializeModule_Implementation()
{
	DestroyEmitterComponent(RainComponent);
	DestroyEmitterComponent(SnowComponent);
	DestroyEmitterComponent(DustComponent);

	CachedNiagaraSystems.Reset();
	FailedNiagaraPaths.Reset();
	CachedMPCAsset = nullptr;
	CachedMPCInstance.Reset();
	CachedMPCPath.Reset();
	FailedMPCPath.Reset();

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
	const bool bIsDedicatedServer = World && (World->GetNetMode() == NM_DedicatedServer);

	if (World && !bIsDedicatedServer && !LightningStrikeSystem.IsNull())
	{
		if (UNiagaraSystem* StrikeAsset = ResolveNiagaraSystem(LightningStrikeSystem))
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

	if (World && !bIsDedicatedServer)
	{
		PushLightningToMPC(World);
	}

	if (UJWeatherWorldSubsystem* ActiveSubsystem = GetWeatherSubsystem())
	{
		TArray<TObjectPtr<UJWeatherModule>, TInlineAllocator<16>> ModulesSnapshot;
		ModulesSnapshot.Append(ActiveSubsystem->GetModules());
		for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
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
	const bool bIsDedicatedServer = (World->GetNetMode() == NM_DedicatedServer);
	const FVector FocusLocation = ResolveFocusLocation();

	if (!bIsDedicatedServer)
	{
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
			const float GustScale = 1.0f + FMath::Max(Wind->GustStrength, 0.0f) * 0.5f;
			WindVelocity = Wind->GetWindDirectionVector() * (FMath::Max(Wind->WindSpeed, 0.0f) * GustScale);
		}

		float RainIntensity = 0.0f;
		float SnowIntensity = 0.0f;
		float DustIntensity = 0.0f;
		float SizeMultiplier = 1.0f;
		float FallSpeedMultiplier = 1.0f;
		TSoftObjectPtr<UNiagaraSystem> OverrideSoftSystem;

		if (const FJWeatherPrecipitationFragment* Precip = ResolvedState.FindFragment<FJWeatherPrecipitationFragment>())
		{
			RainIntensity = Precip->RainIntensity;
			SnowIntensity = Precip->SnowIntensity;
			DustIntensity = Precip->DustIntensity;
			SizeMultiplier = Precip->ParticleSizeMultiplier;
			FallSpeedMultiplier = Precip->FallSpeedMultiplier;
			OverrideSoftSystem = Precip->NiagaraSystemOverride;
		}

		const bool bRainActive = (RainIntensity > ActivationThreshold);
		const bool bSnowActive = (SnowIntensity > ActivationThreshold);
		const bool bDustActive = (DustIntensity > ActivationThreshold);

		UNiagaraSystem* OverrideSystem = (bRainActive || bSnowActive || bDustActive)
			? ResolveNiagaraSystem(OverrideSoftSystem)
			: nullptr;

		UNiagaraSystem* RainAsset = bRainActive ? ResolveNiagaraSystem(DefaultRainSystem) : nullptr;
		UNiagaraSystem* SnowAsset = bSnowActive ? ResolveNiagaraSystem(DefaultSnowSystem) : nullptr;
		UNiagaraSystem* DustAsset = bDustActive ? ResolveNiagaraSystem(DefaultDustSystem) : nullptr;

		if (OverrideSystem)
		{
			if (RainIntensity >= SnowIntensity && RainIntensity >= DustIntensity && bRainActive)
			{
				RainAsset = OverrideSystem;
			}
			else if (SnowIntensity >= DustIntensity && bSnowActive)
			{
				SnowAsset = OverrideSystem;
			}
			else if (bDustActive)
			{
				DustAsset = OverrideSystem;
			}
		}

		UpdateEmitterComponent(RainComponent, RainAsset, RainIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);
		UpdateEmitterComponent(SnowComponent, SnowAsset, SnowIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);
		UpdateEmitterComponent(DustComponent, DustAsset, DustIntensity, EmitterLocation, WindVelocity, SizeMultiplier, FallSpeedMultiplier, OcclusionRT, World);
	}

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
				NextStrikeTimer = FMath::Min(NextStrikeTimer, MeanInterval * 1.5f);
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

	if (!bIsDedicatedServer)
	{
		if (CurrentLightningFlash > 0.0f)
		{
			if (UJWeatherWorldSubsystem* ActiveSubsystem = GetWeatherSubsystem())
			{
				TArray<TObjectPtr<UJWeatherModule>, TInlineAllocator<16>> ModulesSnapshot;
				ModulesSnapshot.Append(ActiveSubsystem->GetModules());
				for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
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
}

UNiagaraSystem* UJWeatherPrecipitationFXModule::ResolveNiagaraSystem(const TSoftObjectPtr<UNiagaraSystem>& SoftSystem)
{
	if (SoftSystem.IsNull())
	{
		return nullptr;
	}

	if (UNiagaraSystem* AlreadyLoaded = SoftSystem.Get())
	{
		return AlreadyLoaded;
	}

	const FName PathKey(*SoftSystem.ToSoftObjectPath().ToString());
	if (PathKey.IsNone())
	{
		return nullptr;
	}

	if (const TObjectPtr<UNiagaraSystem>* Cached = CachedNiagaraSystems.Find(PathKey))
	{
		if (IsValid(*Cached))
		{
			return Cached->Get();
		}
		CachedNiagaraSystems.Remove(PathKey);
	}

	if (FailedNiagaraPaths.Contains(PathKey))
	{
		return nullptr;
	}

	if (UNiagaraSystem* Loaded = SoftSystem.LoadSynchronous())
	{
		CachedNiagaraSystems.Add(PathKey, Loaded);
		return Loaded;
	}

	FailedNiagaraPaths.Add(PathKey);
	return nullptr;
}

UMaterialParameterCollection* UJWeatherPrecipitationFXModule::ResolveTargetMPC()
{
	FSoftObjectPath DesiredPath;
	if (!OverrideMPC.IsNull())
	{
		DesiredPath = OverrideMPC.ToSoftObjectPath();
	}
	else if (const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>())
	{
		if (!Settings->WeatherMPC.IsNull())
		{
			DesiredPath = Settings->WeatherMPC.ToSoftObjectPath();
		}
	}

	if (!DesiredPath.IsValid())
	{
		CachedMPCAsset = nullptr;
		CachedMPCInstance.Reset();
		CachedMPCPath.Reset();
		return nullptr;
	}

	if (IsValid(CachedMPCAsset) && CachedMPCPath == DesiredPath)
	{
		return CachedMPCAsset;
	}

	if (FailedMPCPath == DesiredPath)
	{
		return nullptr;
	}

	UMaterialParameterCollection* Loaded = nullptr;
	if (!OverrideMPC.IsNull() && OverrideMPC.ToSoftObjectPath() == DesiredPath)
	{
		Loaded = OverrideMPC.LoadSynchronous();
	}
	else if (const UJWeatherSettings* Settings = GetDefault<UJWeatherSettings>())
	{
		Loaded = Settings->WeatherMPC.LoadSynchronous();
	}

	if (Loaded)
	{
		CachedMPCAsset = Loaded;
		CachedMPCPath = DesiredPath;
		FailedMPCPath.Reset();
		CachedMPCInstance.Reset();
		return Loaded;
	}

	FailedMPCPath = DesiredPath;
	CachedMPCAsset = nullptr;
	CachedMPCInstance.Reset();
	CachedMPCPath.Reset();
	return nullptr;
}

void UJWeatherPrecipitationFXModule::PushLightningToMPC(const UWorld* World)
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

	UMaterialParameterCollectionInstance* MPCInstance = CachedMPCInstance.Get();
	if (!IsValid(MPCInstance) || MPCInstance->GetWorld() != World)
	{
		MPCInstance = World->GetParameterCollectionInstance(MPC);
		CachedMPCInstance = MPCInstance;
	}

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
			/*bAutoActivate=*/false,
			ENCPoolMethod::None,
			/*bPreCullCheck=*/false);
	}

	if (!IsValid(ComponentPtr))
	{
		return;
	}

	ComponentPtr->SetWorldLocation(EmitterLocation);
	ComponentPtr->SetVariableFloat(TEXT("Intensity"), Intensity);
	ComponentPtr->SetVariableFloat(TEXT("ParticleSizeMultiplier"), SizeMultiplier);
	ComponentPtr->SetVariableFloat(TEXT("FallSpeedMultiplier"), FallSpeedMultiplier);
	ComponentPtr->SetVariableVec3(TEXT("WindVelocity"), WindVelocity);

	if (OcclusionRT)
	{
		ComponentPtr->SetVariableTextureRenderTarget(TEXT("OcclusionRT"), OcclusionRT);
	}

	ComponentPtr->SetVisibility(true, true);
	if (!ComponentPtr->IsActive())
	{
		ComponentPtr->Activate(true);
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
