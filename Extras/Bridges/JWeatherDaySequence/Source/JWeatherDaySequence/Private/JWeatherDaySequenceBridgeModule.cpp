// Copyright JWeather. All Rights Reserved.

#include "JWeatherDaySequenceBridgeModule.h"

#include "Components/DirectionalLightComponent.h"
#include "DaySequenceActor.h"
#include "DaySequenceSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"

UJWeatherDaySequenceBridgeModule::UJWeatherDaySequenceBridgeModule()
{
	ExecutionPriority = 5;
}

void UJWeatherDaySequenceBridgeModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	RetryDiscoveryCooldown = 0.0f;

	if (InSubsystem)
	{
		BindToDaySequenceSubsystem(InSubsystem->GetWorld());
	}

	RefreshDaySequenceBinding();

	if (bRegisterAsTimeProvider && InSubsystem)
	{
		InSubsystem->RegisterTimeProvider(this);
	}
}

void UJWeatherDaySequenceBridgeModule::DeinitializeModule_Implementation()
{
	UnbindFromDaySequenceSubsystem();
	BoundDaySequenceActor.Reset();
	BoundSunLight.Reset();
	BoundMoonLight.Reset();
	RetryDiscoveryCooldown = 0.0f;

	if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		if (Subsystem->GetTimeProvider() == this)
		{
			Subsystem->RegisterTimeProvider(nullptr);
		}
	}

	Super::DeinitializeModule_Implementation();
}

void UJWeatherDaySequenceBridgeModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	(void)ResolvedState;

	const float SafeDeltaTime = FMath::Max(DeltaTime, 0.0f);
	if (!BoundDaySequenceActor.IsValid())
	{
		RetryDiscoveryCooldown -= SafeDeltaTime;
		if (RetryDiscoveryCooldown <= 0.0f)
		{
			RefreshDaySequenceBinding();
			RetryDiscoveryCooldown = (BoundDaySequenceActor.IsValid() && BoundSunLight.IsValid() && BoundMoonLight.IsValid()) ? 0.0f : 1.0f;
		}
	}
	else if (!BoundSunLight.IsValid() || !BoundMoonLight.IsValid())
	{
		RetryDiscoveryCooldown -= SafeDeltaTime;
		if (RetryDiscoveryCooldown <= 0.0f)
		{
			if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
			{
				ResolveDirectionalLights(Subsystem->GetWorld(), BoundDaySequenceActor.Get());
			}
			RetryDiscoveryCooldown = (BoundSunLight.IsValid() && BoundMoonLight.IsValid()) ? 0.0f : 1.0f;
		}
	}
	else
	{
		RetryDiscoveryCooldown = 0.0f;
	}
}

void UJWeatherDaySequenceBridgeModule::RefreshDaySequenceBinding()
{
	BoundDaySequenceActor.Reset();
	BoundSunLight.Reset();
	BoundMoonLight.Reset();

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

	ADaySequenceActor* ResolvedActor = nullptr;
	if (UDaySequenceSubsystem* DaySeqSubsystem = BoundDaySequenceSubsystem.Get())
	{
		ResolvedActor = DaySeqSubsystem->GetDaySequenceActor(true);
	}

	BoundDaySequenceActor = ResolvedActor;
	ResolveDirectionalLights(World, ResolvedActor);

	if (ResolvedActor)
	{
		UE_LOG(LogJWeather, Verbose, TEXT("UJWeatherDaySequenceBridgeModule bound to ADaySequenceActor: %s"),
			*ResolvedActor->GetName());
	}
}

ADaySequenceActor* UJWeatherDaySequenceBridgeModule::GetBoundDaySequenceActor() const
{
	return BoundDaySequenceActor.Get();
}

void UJWeatherDaySequenceBridgeModule::BindToDaySequenceSubsystem(UWorld* World)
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
		&UJWeatherDaySequenceBridgeModule::HandleDaySequenceActorSet);
}

void UJWeatherDaySequenceBridgeModule::UnbindFromDaySequenceSubsystem()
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

void UJWeatherDaySequenceBridgeModule::HandleDaySequenceActorSet(ADaySequenceActor* NewActor)
{
	BoundDaySequenceActor = NewActor;
	BoundSunLight.Reset();
	BoundMoonLight.Reset();
	RetryDiscoveryCooldown = 0.0f;

	if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		ResolveDirectionalLights(Subsystem->GetWorld(), NewActor);
	}
}

void UJWeatherDaySequenceBridgeModule::ResolveDirectionalLights(UWorld* World, ADaySequenceActor* Actor)
{
	auto TryBindLight = [this](UDirectionalLightComponent* LightComp)
	{
		if (!IsValid(LightComp))
		{
			return;
		}

		const int32 AtmosIndex = LightComp->GetAtmosphereSunLightIndex();
		if (AtmosIndex == 0 && LightComp->IsUsedAsAtmosphereSunLight() && !BoundSunLight.IsValid())
		{
			BoundSunLight = LightComp;
		}
		else if (AtmosIndex == 1 && !BoundMoonLight.IsValid())
		{
			// Bind moon lights with index 1 even when IsUsedAsAtmosphereSunLight() is currently disabled
			// (common during daytime or in non-atmospheric moon setups).
			BoundMoonLight = LightComp;
		}
	};

	if (Actor)
	{
		TArray<UDirectionalLightComponent*> ActorLights;
		Actor->GetComponents<UDirectionalLightComponent>(ActorLights);
		for (UDirectionalLightComponent* LightComp : ActorLights)
		{
			TryBindLight(LightComp);
		}
	}

	if (!World || (BoundSunLight.IsValid() && BoundMoonLight.IsValid()))
	{
		return;
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (!IsValid(*It))
		{
			continue;
		}

		UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		TryBindLight(LightComp);

		if (BoundSunLight.IsValid() && BoundMoonLight.IsValid())
		{
			break;
		}
	}
}

float UJWeatherDaySequenceBridgeModule::GetTimeOfDayHours_Implementation() const
{
	if (const ADaySequenceActor* Actor = BoundDaySequenceActor.Get())
	{
		return AJWeatherDefaultSkyRig::WrapTimeOfDayHours(Actor->GetTimeOfDay());
	}

	return 12.0f;
}

FVector UJWeatherDaySequenceBridgeModule::GetSunDirection_Implementation() const
{
	if (const UDirectionalLightComponent* SunLight = BoundSunLight.Get())
	{
		const FVector Forward = SunLight->GetForwardVector();
		if (!Forward.IsNearlyZero())
		{
			return (-Forward).GetSafeNormal();
		}
	}

	return AJWeatherDefaultSkyRig::ComputeSolarDirection(
		GetTimeOfDayHours_Implementation(),
		FallbackLatitudeDegrees,
		0.0f);
}

FVector UJWeatherDaySequenceBridgeModule::GetMoonDirection_Implementation() const
{
	if (const UDirectionalLightComponent* MoonLight = BoundMoonLight.Get())
	{
		const FVector Forward = MoonLight->GetForwardVector();
		if (!Forward.IsNearlyZero())
		{
			return (-Forward).GetSafeNormal();
		}
	}

	return -GetSunDirection_Implementation();
}

float UJWeatherDaySequenceBridgeModule::GetSunElevationDegrees_Implementation() const
{
	const FVector SunDir = GetSunDirection_Implementation();
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDir.Z), -1.0f, 1.0f)));
}

bool UJWeatherDaySequenceBridgeModule::IsNightTime_Implementation() const
{
	return GetSunElevationDegrees_Implementation() < 0.0f;
}
