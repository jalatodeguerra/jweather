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
	(void)DeltaTime;

	if (!BoundDaySequenceActor.IsValid())
	{
		RefreshDaySequenceBinding();
	}
	else if (!BoundSunLight.IsValid() || !BoundMoonLight.IsValid())
	{
		if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
		{
			ResolveDirectionalLights(Subsystem->GetWorld(), BoundDaySequenceActor.Get());
		}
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

	if (UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		ResolveDirectionalLights(Subsystem->GetWorld(), NewActor);
	}
}

void UJWeatherDaySequenceBridgeModule::ResolveDirectionalLights(UWorld* World, ADaySequenceActor* Actor)
{
	if (Actor)
	{
		TArray<UDirectionalLightComponent*> ActorLights;
		Actor->GetComponents<UDirectionalLightComponent>(ActorLights);
		for (UDirectionalLightComponent* LightComp : ActorLights)
		{
			if (!LightComp || !LightComp->IsUsedAsAtmosphereSunLight())
			{
				continue;
			}

			if (LightComp->GetAtmosphereSunLightIndex() == 0 && !BoundSunLight.IsValid())
			{
				BoundSunLight = LightComp;
			}
			else if (LightComp->GetAtmosphereSunLightIndex() == 1 && !BoundMoonLight.IsValid())
			{
				BoundMoonLight = LightComp;
			}
		}
	}

	if (!World || (BoundSunLight.IsValid() && BoundMoonLight.IsValid()))
	{
		return;
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		UDirectionalLightComponent* LightComp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!LightComp || !LightComp->IsUsedAsAtmosphereSunLight())
		{
			continue;
		}

		if (LightComp->GetAtmosphereSunLightIndex() == 0 && !BoundSunLight.IsValid())
		{
			BoundSunLight = LightComp;
		}
		else if (LightComp->GetAtmosphereSunLightIndex() == 1 && !BoundMoonLight.IsValid())
		{
			BoundMoonLight = LightComp;
		}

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
