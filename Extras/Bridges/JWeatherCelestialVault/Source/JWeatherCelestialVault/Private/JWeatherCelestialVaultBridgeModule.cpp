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
	bHasAppliedAttenuation = false;
	LastWrittenMoonIntensity = -1.0f;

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
	UnbindFromCelestialVaultActor(bApplyPostUpdateAttenuation && bHasAppliedAttenuation);
	UnbindFromDaySequenceSubsystem();

	bHasCapturedBaseColors = false;
	bHasAppliedAttenuation = false;
	LastWrittenMoonIntensity = -1.0f;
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
	(void)DeltaTime;

	if (!BoundCelestialVaultActor.IsValid())
	{
		RefreshCelestialVaultBinding();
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
}

void UJWeatherCelestialVaultBridgeModule::RefreshCelestialVaultBinding()
{
	UnbindFromCelestialVaultActor(false);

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
			ResolvedActor = *It;
			break;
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

	UnbindFromCelestialVaultActor(false);

	if (!Actor)
	{
		return;
	}

	BoundCelestialVaultActor = Actor;
	bHasAppliedAttenuation = false;
	LastWrittenMoonIntensity = -1.0f;

	if (const UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		CachedBaseSunColor = FLinearColor(SunLight->GetLightColor());
	}
	else
	{
		CachedBaseSunColor = FLinearColor::White;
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

	// When playing, ADaySequenceActor invokes SequencePlayerUpdated() (and therefore
	// ACelestialVaultDaySequenceActor::UpdateBodiesMotion()) immediately before broadcasting
	// OnDaySequenceUpdate, so MoonLightComponent->Intensity holds the fresh unattenuated value.
	ApplyPostUpdateAttenuation(Actor->IsPlaying());
}

void UJWeatherCelestialVaultBridgeModule::ApplyPostUpdateAttenuation(bool bForceCaptureBaseMoonIntensity)
{
	ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get();
	if (!Actor)
	{
		return;
	}

	if (!bHasCapturedBaseColors)
	{
		CachedBaseSunColor = Actor->SunLightComponent ? FLinearColor(Actor->SunLightComponent->GetLightColor()) : FLinearColor::White;
		CachedBaseMoonColor = Actor->MoonLightComponent ? FLinearColor(Actor->MoonLightComponent->GetLightColor()) : FLinearColor::White;
		bHasCapturedBaseColors = true;
	}

	if (UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		const float TargetSunIntensity = FMath::Max(0.0f, Actor->SunLightIntensity) * FMath::Max(0.0f, CachedSunIntensityMultiplier);
		SunLight->SetIntensity(TargetSunIntensity);
		SunLight->SetLightColor(CachedBaseSunColor * CachedAtmosphereTint, true);
	}

	if (UDirectionalLightComponent* MoonLight = Actor->MoonLightComponent)
	{
		if (bForceCaptureBaseMoonIntensity
			|| !bHasAppliedAttenuation
			|| !FMath::IsNearlyEqual(MoonLight->Intensity, LastWrittenMoonIntensity, KINDA_SMALL_NUMBER))
		{
			CachedBaseMoonIntensity = FMath::Max(0.0f, MoonLight->Intensity);
		}

		const float TargetMoonIntensity = CachedBaseMoonIntensity * FMath::Max(0.0f, CachedMoonIntensityMultiplier);
		MoonLight->SetIntensity(TargetMoonIntensity);
		MoonLight->SetLightColor(CachedBaseMoonColor * CachedAtmosphereTint, true);
		LastWrittenMoonIntensity = TargetMoonIntensity;
	}

	bHasAppliedAttenuation = true;
}

void UJWeatherCelestialVaultBridgeModule::RestoreActorLightDefaults()
{
	ACelestialVaultDaySequenceActor* Actor = BoundCelestialVaultActor.Get();
	if (!Actor)
	{
		return;
	}

	if (UDirectionalLightComponent* SunLight = Actor->SunLightComponent)
	{
		SunLight->SetIntensity(FMath::Max(0.0f, Actor->SunLightIntensity));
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
