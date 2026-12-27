// Copyright JWeather. All Rights Reserved.

#include "JWeatherCelestialVaultBridgeModule.h"

#include "CelestialDataTypes.h"
#include "CelestialVaultDaySequenceActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Data/JWeatherFragment.h"
#include "DaySequenceActor.h"
#include "DaySequenceSubsystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"

UJWeatherCelestialVaultBridgeModule::UJWeatherCelestialVaultBridgeModule()
{
	ExecutionPriority = 15;
}

void UJWeatherCelestialVaultBridgeModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	CachedSunIntensityMultiplier = 1.0f;
	CachedMoonIntensityMultiplier = 1.0f;
	CachedAtmosphereTint = FLinearColor::White;
	bHasCapturedBaseColors = false;
	bHasLastWrittenSunColor = false;
	bHasLastWrittenMoonColor = false;
	bHasAppliedAttenuation = false;
	LastWrittenSunIntensity = -1.0f;
	LastWrittenMoonIntensity = -1.0f;
	RetryDiscoveryCooldown = 0.0f;

	if (InSubsystem)
	{
		BindToDaySequenceSubsystem(InSubsystem->GetWorld());
	}

	RefreshCelestialVaultBinding();

	if (bRegisterAsTimeProvider && InSubsystem)
	{
		InSubsystem->RegisterTimeProvider(this);
	}
}

void UJWeatherCelestialVaultBridgeModule::DeinitializeModule_Implementation()
{
	UnbindFromCelestialVaultActor(bHasAppliedAttenuation);
	UnbindFromDaySequenceSubsystem();

	bHasCapturedBaseColors = false;
	bHasLastWrittenSunColor = false;
	bHasLastWrittenMoonColor = false;
	bHasAppliedAttenuation = false;
	LastWrittenSunIntensity = -1.0f;
	LastWrittenMoonIntensity = -1.0f;
	RetryDiscoveryCooldown = 0.0f;
	CachedSunIntensityMultiplier = 1.0f;
	CachedMoonIntensityMultiplier = 1.0f;
	CachedAtmosphereTint = FLinearColor::White;

	if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		if (Subsystem->GetTimeProvider() == this)
		{
			Subsystem->RegisterTimeProvider(nullptr);
		}
	}

	Super::DeinitializeModule_Implementation();
}

void UJWeatherCelestialVaultBridgeModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);

	if (!BoundCelestialVaultActor.IsValid())
	{
		RetryDiscoveryCooldown -= SafeDeltaTime;
		if (RetryDiscoveryCooldown <= 0.0f)
		{
			RefreshCelestialVaultBinding();
			RetryDiscoveryCooldown = BoundCelestialVaultActor.IsValid() ? 0.0f : 1.0f;
		}
	}
	else
	{
		RetryDiscoveryCooldown = 0.0f;
	}

	if (const FJWeatherAtmosphereFragment* AtmoFrag = ResolvedState.FindFragment<FJWeatherAtmosphereFragment>())
	{
		CachedSunIntensityMultiplier = FMath::Max(0.0f, AtmoFrag->SunIntensityMultiplier);
		CachedMoonIntensityMultiplier = FMath::Max(0.0f, AtmoFrag->MoonIntensityMultiplier);
		CachedAtmosphereTint = AtmoFrag->AtmosphereTint;
	}
	else
	{
		CachedSunIntensityMultiplier = 1.0f;
		CachedMoonIntensityMultiplier = 1.0f;
		CachedAtmosphereTint = FLinearColor::White;
	}

	if (bApplyPostUpdateAttenuation)
	{
		ApplyPostUpdateAttenuation(false);
	}
	else if (bHasAppliedAttenuation)
	{
		RestoreActorLightDefaults();
	}
}

void UJWeatherCelestialVaultBridgeModule::RefreshCelestialVaultBinding()
{
	UnbindFromCelestialVaultActor(bHasAppliedAttenuation);

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	if (!Subsystem)
	{
		return;
	}

	UWorld* World = Subsystem->GetWorld();
	if (!World)
	{
		return;
	}

	BindToDaySequenceSubsystem(World);

	ACelestialVaultDaySequenceActor* ResolvedActor = nullptr;
	if (UDaySequenceSubsystem* DaySeqSubsystem = BoundDaySequenceSubsystem.Get())
	{
		ResolvedActor = Cast<ACelestialVaultDaySequenceActor>(DaySeqSubsystem->GetDaySequenceActor(true));
	}

	if (!ResolvedActor)
	{
		for (TActorIterator<ACelestialVaultDaySequenceActor> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				ResolvedActor = *It;
				break;
			}
		}
	}

	BindToCelestialVaultActor(ResolvedActor);
}

ACelestialVaultDaySequenceActor* UJWeatherCelestialVaultBridgeModule::GetBoundCelestialVaultActor() const
{
	return BoundCelestialVaultActor.Get();
}

void UJWeatherCelestialVaultBridgeModule::BindToDaySequenceSubsystem(UWorld* World)
{
	if (!World)
	{
		return;
	}

	UDaySequenceSubsystem* DaySeqSubsystem = World->GetSubsystem<UDaySequenceSubsystem>();
	if (!DaySeqSubsystem)
	{
		return;
	}

	if (BoundDaySequenceSubsystem.Get() == DaySeqSubsystem && DaySequenceActorSetHandle.IsValid())
	{
		return;
	}

	UnbindFromDaySequenceSubsystem();

	BoundDaySequenceSubsystem = DaySeqSubsystem;
	DaySequenceActorSetHandle = DaySeqSubsystem->OnDaySequenceActorSetEvent.AddUObject(
		this,
		&UJWeatherCelestialVaultBridgeModule::HandleDaySequenceActorSet);
}

void UJWeatherCelestialVaultBridgeModule::UnbindFromDaySequenceSubsystem()
{
	if (UDaySequenceSubsystem* DaySeqSubsystem = BoundDaySequenceSubsystem.Get())
	{
		if (DaySequenceActorSetHandle.IsValid())
		{
			DaySeqSubsystem->OnDaySequenceActorSetEvent.Remove(DaySequenceActorSetHandle);
		}
	}
	DaySequenceActorSetHandle.Reset();
	BoundDaySequenceSubsystem.Reset();
}

void UJWeatherCelestialVaultBridgeModule::BindToCelestialVaultActor(ACelestialVaultDaySequenceActor* Actor)
{
	if (BoundCelestialVaultActor.Get() == Actor && (Actor == nullptr || DaySequenceUpdateHandle.IsValid()))
	{
		return;
	}

	UnbindFromCelestialVaultActor(bHasAppliedAttenuation);

	if (!Actor)
	{
		return;
	}

	BoundCelestialVaultActor = Actor;
	bHasAppliedAttenuation = false;
	bHasLastWrittenSunColor = false;
	bHasLastWrittenMoonColor = false;
	LastWrittenSunIntensity = -1.0f;
	LastWrittenMoonIntensity = -1.0f;
	RetryDiscoveryCooldown = 0.0f;

	if (const UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		CachedBaseSunColor = FLinearColor(SunLight->GetLightColor());
		CachedBaseSunIntensity = FMath::Max(0.0f, SunLight->Intensity);
	}
	else
	{
		CachedBaseSunColor = FLinearColor::White;
		CachedBaseSunIntensity = FMath::Max(0.0f, Actor->SunLightIntensity);
	}

	if (const UDirectionalLightComponent* MoonLight = Actor->MoonLightComponent)
	{
		CachedBaseMoonColor = FLinearColor(MoonLight->GetLightColor());
		CachedBaseMoonIntensity = FMath::Max(0.0f, MoonLight->Intensity);
	}
	else
	{
		CachedBaseMoonColor = FLinearColor::White;
		CachedBaseMoonIntensity = FMath::Max(0.0f, Actor->MoonLightIntensity);
	}
	bHasCapturedBaseColors = true;

	DaySequenceUpdateHandle = Actor->GetOnDaySequenceUpdate().AddUObject(
		this,
		&UJWeatherCelestialVaultBridgeModule::HandleDaySequenceUpdate);

	UE_LOG(LogJWeather, Verbose, TEXT("UJWeatherCelestialVaultBridgeModule bound to ACelestialVaultDaySequenceActor: %s"),
		*Actor->GetName());
}

void UJWeatherCelestialVaultBridgeModule::UnbindFromCelestialVaultActor(bool bRestoreLights)
{
	if (ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get())
	{
		if (DaySequenceUpdateHandle.IsValid())
		{
			Actor->GetOnDaySequenceUpdate().Remove(DaySequenceUpdateHandle);
		}

		if (bRestoreLights)
		{
			RestoreActorLightDefaults();
		}
	}

	DaySequenceUpdateHandle.Reset();
	BoundCelestialVaultActor.Reset();
	bHasAppliedAttenuation = false;
	bHasLastWrittenSunColor = false;
	bHasLastWrittenMoonColor = false;
	LastWrittenSunIntensity = -1.0f;
	LastWrittenMoonIntensity = -1.0f;
}

void UJWeatherCelestialVaultBridgeModule::HandleDaySequenceActorSet(ADaySequenceActor* NewActor)
{
	BindToCelestialVaultActor(Cast<ACelestialVaultDaySequenceActor>(NewActor));
}

void UJWeatherCelestialVaultBridgeModule::HandleDaySequenceUpdate()
{
	if (!bApplyPostUpdateAttenuation)
	{
		return;
	}

	const ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get();
	if (!Actor)
	{
		return;
	}

	// ADaySequenceActor invokes UpdateBodiesMotion() immediately before broadcasting
	// OnDaySequenceUpdate (both during playback and during paused/editor scrubbing), so
	// SunLightComponent and MoonLightComponent hold fresh unattenuated baselines.
	ApplyPostUpdateAttenuation(true);
}

void UJWeatherCelestialVaultBridgeModule::ApplyPostUpdateAttenuation(bool bForceCaptureBaselines)
{
	ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get();
	if (!Actor)
	{
		return;
	}

	if (!bHasCapturedBaseColors)
	{
		CachedBaseSunColor = Actor->SunLightComponent ? FLinearColor(Actor->SunLightComponent->GetLightColor()) : FLinearColor::White;
		CachedBaseSunIntensity = Actor->SunLightComponent
			? FMath::Max(0.0f, Actor->SunLightComponent->Intensity)
			: FMath::Max(0.0f, Actor->SunLightIntensity);
		CachedBaseMoonColor = Actor->MoonLightComponent ? FLinearColor(Actor->MoonLightComponent->GetLightColor()) : FLinearColor::White;
		CachedBaseMoonIntensity = Actor->MoonLightComponent
			? FMath::Max(0.0f, Actor->MoonLightComponent->Intensity)
			: FMath::Max(0.0f, Actor->MoonLightIntensity);
		bHasCapturedBaseColors = true;
	}

	if (UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		if (bForceCaptureBaselines
			|| !bHasAppliedAttenuation
			|| !FMath::IsNearlyEqual(SunLight->Intensity, LastWrittenSunIntensity, KINDA_SMALL_NUMBER))
		{
			CachedBaseSunIntensity = FMath::Max(0.0f, SunLight->Intensity);
		}

		const FLinearColor CurrentSunColor(SunLight->GetLightColor());
		if (bForceCaptureBaselines
			|| !bHasAppliedAttenuation
			|| !bHasLastWrittenSunColor
			|| !CurrentSunColor.Equals(LastWrittenSunColor, KINDA_SMALL_NUMBER))
		{
			CachedBaseSunColor = CurrentSunColor;
		}

		const float TargetSunIntensity = CachedBaseSunIntensity * FMath::Max(0.0f, CachedSunIntensityMultiplier);
		const FLinearColor TargetSunColor = CachedBaseSunColor * CachedAtmosphereTint;
		SunLight->SetIntensity(TargetSunIntensity);
		SunLight->SetLightColor(TargetSunColor, true);
		LastWrittenSunIntensity = TargetSunIntensity;
		LastWrittenSunColor = FLinearColor(SunLight->GetLightColor());
		bHasLastWrittenSunColor = true;
	}

	if (UDirectionalLightComponent* MoonLight = Actor->MoonLightComponent)
	{
		if (bForceCaptureBaselines
			|| !bHasAppliedAttenuation
			|| !FMath::IsNearlyEqual(MoonLight->Intensity, LastWrittenMoonIntensity, KINDA_SMALL_NUMBER))
		{
			CachedBaseMoonIntensity = FMath::Max(0.0f, MoonLight->Intensity);
		}

		const FLinearColor CurrentMoonColor(MoonLight->GetLightColor());
		if (bForceCaptureBaselines
			|| !bHasAppliedAttenuation
			|| !bHasLastWrittenMoonColor
			|| !CurrentMoonColor.Equals(LastWrittenMoonColor, KINDA_SMALL_NUMBER))
		{
			CachedBaseMoonColor = CurrentMoonColor;
		}

		const float TargetMoonIntensity = CachedBaseMoonIntensity * FMath::Max(0.0f, CachedMoonIntensityMultiplier);
		const FLinearColor TargetMoonColor = CachedBaseMoonColor * CachedAtmosphereTint;
		MoonLight->SetIntensity(TargetMoonIntensity);
		MoonLight->SetLightColor(TargetMoonColor, true);
		LastWrittenMoonIntensity = TargetMoonIntensity;
		LastWrittenMoonColor = FLinearColor(MoonLight->GetLightColor());
		bHasLastWrittenMoonColor = true;
	}

	bHasAppliedAttenuation = true;
}

void UJWeatherCelestialVaultBridgeModule::RestoreActorLightDefaults()
{
	ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get();
	if (!Actor)
	{
		bHasAppliedAttenuation = false;
		return;
	}

	if (UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		SunLight->SetIntensity(FMath::Max(0.0f, CachedBaseSunIntensity));
		if (bHasCapturedBaseColors)
		{
			SunLight->SetLightColor(CachedBaseSunColor, true);
		}
	}

	if (UDirectionalLightComponent* MoonLight = Actor->MoonLightComponent)
	{
		MoonLight->SetIntensity(FMath::Max(0.0f, CachedBaseMoonIntensity));
		if (bHasCapturedBaseColors)
		{
			MoonLight->SetLightColor(CachedBaseMoonColor, true);
		}
	}

	bHasAppliedAttenuation = false;
	bHasLastWrittenSunColor = false;
	bHasLastWrittenMoonColor = false;
	LastWrittenSunIntensity = -1.0f;
	LastWrittenMoonIntensity = -1.0f;
}

float UJWeatherCelestialVaultBridgeModule::GetTimeOfDayHours_Implementation() const
{
	if (const ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get())
	{
		return AJWeatherDefaultSkyRig::WrapTimeOfDayHours(Actor->GetTimeOfDay());
	}

	return 12.0f;
}

FVector UJWeatherCelestialVaultBridgeModule::GetSunDirection_Implementation() const
{
	if (const ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get())
	{
		if (const UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
		{
			const FVector Forward = SunLight->GetForwardVector();
			if (!Forward.IsNearlyZero())
			{
				return (-Forward).GetSafeNormal();
			}
		}

		const FStellarBody SunInfo = Actor->ComputeCurrentSunInfo();
		if (!SunInfo.DirectionTowardEarth.IsNearlyZero())
		{
			const FQuat VaultRot = Actor->CelestialVaultComponent
				? Actor->CelestialVaultComponent->GetComponentTransform().GetRotation()
				: FQuat::Identity;
			return VaultRot.RotateVector(-SunInfo.DirectionTowardEarth).GetSafeNormal();
		}
	}

	return FVector::UpVector;
}

FVector UJWeatherCelestialVaultBridgeModule::GetMoonDirection_Implementation() const
{
	if (const ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get())
	{
		if (const UDirectionalLightComponent* MoonLight = Actor->MoonLightComponent)
		{
			const FVector Forward = MoonLight->GetForwardVector();
			if (!Forward.IsNearlyZero())
			{
				return (-Forward).GetSafeNormal();
			}
		}

		const FPlanetaryBody MoonInfo = Actor->ComputeCurrentMoonInfo();
		if (!MoonInfo.DirectionTowardEarth.IsNearlyZero())
		{
			const FQuat VaultRot = Actor->CelestialVaultComponent
				? Actor->CelestialVaultComponent->GetComponentTransform().GetRotation()
				: FQuat::Identity;
			return VaultRot.RotateVector(-MoonInfo.DirectionTowardEarth).GetSafeNormal();
		}
	}

	return -GetSunDirection_Implementation();
}

float UJWeatherCelestialVaultBridgeModule::GetSunElevationDegrees_Implementation() const
{
	const FVector SunDir = GetSunDirection_Implementation();
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDir.Z), -1.0f, 1.0f)));
}

bool UJWeatherCelestialVaultBridgeModule::IsNightTime_Implementation() const
{
	return GetSunElevationDegrees_Implementation() < 0.0f;
}
