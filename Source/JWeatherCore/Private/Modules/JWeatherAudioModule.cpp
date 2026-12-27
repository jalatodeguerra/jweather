// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherAudioModule.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "JWeatherLog.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

namespace JWeatherAudioParams
{
	static const FName RainIntensity(TEXT("RainIntensity"));
	static const FName SnowIntensity(TEXT("SnowIntensity"));
	static const FName WindSpeed(TEXT("WindSpeed"));
	static const FName WindGust(TEXT("WindGust"));
	static const FName ShelterFactor(TEXT("ShelterFactor"));
	static const FName IndoorLowPassCutoffHz(TEXT("IndoorLowPassCutoffHz"));
	static const FName AmbientVolumeMultiplier(TEXT("AmbientVolumeMultiplier"));
	static const FName ThunderDistance(TEXT("ThunderDistance"));
	static const FName ThunderIntensity(TEXT("ThunderIntensity"));
	static const FName ThunderTrigger(TEXT("ThunderTrigger"));

	static const FSoftObjectPath DefaultUnifiedAmbiencePath(TEXT("/JWeather/Audio/MS_JWeather_Ambience.MS_JWeather_Ambience"));
}

UJWeatherAudioModule::UJWeatherAudioModule()
{
	ExecutionPriority = 50;
	CurrentLowPassCutoffHz = OpenAirLowPassCutoffHz;
	DefaultRainSound = TSoftObjectPtr<USoundBase>(JWeatherAudioParams::DefaultUnifiedAmbiencePath);
}

float UJWeatherAudioModule::QueueThunderForStrike(const FVector& StrikeLocation, float DistanceCm, float Intensity)
{
	float MinDelay = FMath::Max(0.0f, CachedMinThunderDelaySeconds);
	float MaxDelay = FMath::Max(MinDelay, CachedMaxThunderDelaySeconds);

	if (const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		if (const FJWeatherAudioFragment* AudioFrag = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherAudioFragment>())
		{
			MinDelay = FMath::Max(0.0f, AudioFrag->MinThunderDelaySeconds);
			MaxDelay = FMath::Max(MinDelay, AudioFrag->MaxThunderDelaySeconds);
		}
	}

	const float SafeDistanceCm = FMath::Max(0.0f, DistanceCm);
	const float SafeSpeedOfSound = FMath::Max(1.0f, SpeedOfSoundCmPerSec);
	const float ComputedDelay = FMath::Clamp(SafeDistanceCm / SafeSpeedOfSound, MinDelay, MaxDelay);

	FJWeatherPendingThunder Pending;
	Pending.StrikeLocation = StrikeLocation;
	Pending.DistanceCm = SafeDistanceCm;
	Pending.TimeRemainingSeconds = ComputedDelay;
	Pending.Intensity = FMath::Max(0.0f, Intensity);
	PendingThunderEvents.Add(Pending);

	return ComputedDelay;
}

int32 UJWeatherAudioModule::GetPendingThunderCount() const
{
	return PendingThunderEvents.Num();
}

float UJWeatherAudioModule::GetSmoothedShelterFactor() const
{
	return SmoothedShelterFactor;
}

float UJWeatherAudioModule::GetCurrentLowPassCutoffHz() const
{
	return CurrentLowPassCutoffHz;
}

void UJWeatherAudioModule::DeinitializeModule_Implementation()
{
	StopAllAudioComponents();
	PendingThunderEvents.Reset();
	ActiveRainSoundRef.Reset();
	ActiveWindSoundRef.Reset();
	FailedSoundPaths.Reset();
	SmoothedShelterFactor = 0.0f;
	CurrentLowPassCutoffHz = OpenAirLowPassCutoffHz;
	CachedMinThunderDelaySeconds = 0.5f;
	CachedMaxThunderDelaySeconds = 5.0f;
	ThunderTailRemainingSeconds = 0.0f;

	Super::DeinitializeModule_Implementation();
}

void UJWeatherAudioModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	const float SafeDeltaTime = FMath::IsFinite(DeltaTime) ? FMath::Max(0.0f, DeltaTime) : 0.0f;

	const FJWeatherAudioFragment* AudioFrag = ResolvedState.FindFragment<FJWeatherAudioFragment>();
	const FJWeatherPrecipitationFragment* PrecipFrag = ResolvedState.FindFragment<FJWeatherPrecipitationFragment>();
	const FJWeatherWindFragment* WindFrag = ResolvedState.FindFragment<FJWeatherWindFragment>();

	const float AmbientVolumeMultiplier = AudioFrag ? FMath::Max(0.0f, AudioFrag->AmbientVolumeMultiplier) : 1.0f;
	const float IndoorLowPassCutoffHz = AudioFrag ? FMath::Clamp(AudioFrag->IndoorLowPassCutoffHz, 20.0f, 20000.0f) : 1200.0f;
	CachedMinThunderDelaySeconds = AudioFrag ? FMath::Max(0.0f, AudioFrag->MinThunderDelaySeconds) : 0.5f;
	CachedMaxThunderDelaySeconds = AudioFrag ? FMath::Max(CachedMinThunderDelaySeconds, AudioFrag->MaxThunderDelaySeconds) : 5.0f;

	const float RainIntensity = PrecipFrag ? FMath::Clamp(PrecipFrag->RainIntensity, 0.0f, 1.0f) : 0.0f;
	const float SnowIntensity = PrecipFrag ? FMath::Clamp(PrecipFrag->SnowIntensity, 0.0f, 1.0f) : 0.0f;
	const float WindSpeed = WindFrag ? FMath::Max(0.0f, WindFrag->WindSpeed) : 0.0f;
	const float WindGust = WindFrag ? FMath::Clamp(WindFrag->GustStrength, 0.0f, 1.0f) : 0.0f;

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	const bool bIsDedicatedServer = (World != nullptr && World->GetNetMode() == NM_DedicatedServer);
	const bool bShouldPlayAudio = World
		&& (World->IsGameWorld() || bPlayAudioInEditorWorlds)
		&& !bIsDedicatedServer;

	// Always advance pending thunder countdowns so headless and unit-test worlds can verify dispatch timing.
	if (ThunderTailRemainingSeconds > 0.0f)
	{
		ThunderTailRemainingSeconds = FMath::Max(0.0f, ThunderTailRemainingSeconds - SafeDeltaTime);
	}

	TArray<FJWeatherPendingThunder> ReadyThunderEvents;
	for (int32 Index = PendingThunderEvents.Num() - 1; Index >= 0; --Index)
	{
		FJWeatherPendingThunder& Event = PendingThunderEvents[Index];
		Event.TimeRemainingSeconds -= SafeDeltaTime;
		if (Event.TimeRemainingSeconds <= 0.0f)
		{
			ReadyThunderEvents.Add(Event);
			PendingThunderEvents.RemoveAt(Index);
		}
	}

	if (bIsDedicatedServer)
	{
		StopAllAudioComponents();
		return;
	}

	const float TargetShelterFactor = ResolveTargetShelterFactor(ResolvedState);
	if (ShelterInterpSpeed <= 0.0f)
	{
		SmoothedShelterFactor = TargetShelterFactor;
	}
	else
	{
		SmoothedShelterFactor = FMath::FInterpTo(SmoothedShelterFactor, TargetShelterFactor, SafeDeltaTime, ShelterInterpSpeed);
	}
	SmoothedShelterFactor = FMath::Clamp(SmoothedShelterFactor, 0.0f, 1.0f);
	CurrentLowPassCutoffHz = FMath::Lerp(OpenAirLowPassCutoffHz, IndoorLowPassCutoffHz, SmoothedShelterFactor);

	if (!bShouldPlayAudio)
	{
		StopAllAudioComponents();
		return;
	}

	const TSoftObjectPtr<USoundBase> RainSoundRef = (AudioFrag && !AudioFrag->RainLoopSound.IsNull())
		? AudioFrag->RainLoopSound
		: DefaultRainSound;
	const TSoftObjectPtr<USoundBase> WindSoundRef = (AudioFrag && !AudioFrag->WindLoopSound.IsNull())
		? AudioFrag->WindLoopSound
		: DefaultWindSound;
	const TSoftObjectPtr<USoundBase> ThunderSoundRef = (AudioFrag && !AudioFrag->ThunderSound.IsNull())
		? AudioFrag->ThunderSound
		: DefaultThunderSound;

	const bool bIsUnifiedAmbience = !RainSoundRef.IsNull()
		&& RainSoundRef.ToSoftObjectPath() == JWeatherAudioParams::DefaultUnifiedAmbiencePath;

	if (!ReadyThunderEvents.IsEmpty() && ThunderSoundRef.IsNull() && bIsUnifiedAmbience)
	{
		ThunderTailRemainingSeconds = FMath::Max(ThunderTailRemainingSeconds, FMath::Max(0.0f, ThunderTailHoldSeconds));
	}

	// Unified MS_JWeather_Ambience applies AmbientVolumeMultiplier and ShelterFilter internally,
	// so keep UAudioComponent volume at 1.0 and skip duplicate engine LPF to avoid quadratic gain / double filtering.
	const float RainVolume = bIsUnifiedAmbience
		? 1.0f
		: FMath::Clamp(RainIntensity * AmbientVolumeMultiplier, 0.0f, 4.0f);
	const bool bHasActiveWeatherForAmbience = (RainIntensity > ActivationThreshold)
		|| (WindSpeed > ActivationThreshold)
		|| (PendingThunderEvents.Num() > 0)
		|| (ReadyThunderEvents.Num() > 0)
		|| (ThunderTailRemainingSeconds > 0.0f);
	const bool bShouldPlayRain = AmbientVolumeMultiplier > KINDA_SMALL_NUMBER
		&& (bIsUnifiedAmbience ? bHasActiveWeatherForAmbience : (RainIntensity > ActivationThreshold));

	const float NormalizedWind = FMath::Clamp(WindSpeed / 20.0f, 0.0f, 1.0f);
	const float WindVolume = FMath::Clamp(NormalizedWind * (1.0f + WindGust * 0.25f) * AmbientVolumeMultiplier, 0.0f, 4.0f);
	const bool bHasExplicitWindOverride = (AudioFrag && !AudioFrag->WindLoopSound.IsNull());
	// Avoid double wind synthesis when unified ambience already synthesizes wind unless a custom wind override is supplied.
	const bool bShouldPlayWind = (!bIsUnifiedAmbience || bHasExplicitWindOverride)
		&& WindSpeed > ActivationThreshold
		&& AmbientVolumeMultiplier > KINDA_SMALL_NUMBER;

	UpdateLoopAudioComponent(
		World,
		RainAudioComponent,
		ActiveRainSoundRef,
		RainSoundRef,
		bShouldPlayRain,
		bIsUnifiedAmbience,
		RainVolume,
		RainIntensity,
		SnowIntensity,
		WindSpeed,
		WindGust,
		AmbientVolumeMultiplier);

	UpdateLoopAudioComponent(
		World,
		WindAudioComponent,
		ActiveWindSoundRef,
		WindSoundRef,
		bShouldPlayWind,
		false,
		WindVolume,
		RainIntensity,
		SnowIntensity,
		WindSpeed,
		WindGust,
		AmbientVolumeMultiplier);

	for (const FJWeatherPendingThunder& ReadyEvent : ReadyThunderEvents)
	{
		if (!ThunderSoundRef.IsNull())
		{
			PlayThunderEvent(World, ReadyEvent, AudioFrag, AmbientVolumeMultiplier);
		}
		else if (bIsUnifiedAmbience && IsValid(RainAudioComponent) && RainAudioComponent->IsPlaying())
		{
			RainAudioComponent->SetFloatParameter(JWeatherAudioParams::ThunderDistance, ReadyEvent.DistanceCm);
			RainAudioComponent->SetFloatParameter(JWeatherAudioParams::ThunderIntensity, ReadyEvent.Intensity);
			RainAudioComponent->SetTriggerParameter(JWeatherAudioParams::ThunderTrigger);
		}
	}
}

void UJWeatherAudioModule::UpdateLoopAudioComponent(
	UWorld* World,
	TObjectPtr<UAudioComponent>& Component,
	TSoftObjectPtr<USoundBase>& ActiveSoundRef,
	const TSoftObjectPtr<USoundBase>& DesiredSoundRef,
	bool bShouldPlay,
	bool bUseInternalMetaSoundGainAndLPF,
	float VolumeMultiplier,
	float RainIntensity,
	float SnowIntensity,
	float WindSpeed,
	float WindGust,
	float AmbientVolumeMultiplier)
{
	if (!World || !bShouldPlay || DesiredSoundRef.IsNull())
	{
		StopAndDestroyComponent(Component);
		ActiveSoundRef.Reset();
		return;
	}

	USoundBase* DesiredSound = nullptr;
	if (IsValid(Component) && ActiveSoundRef == DesiredSoundRef && Component->GetSound())
	{
		DesiredSound = Component->GetSound();
	}
	else
	{
		DesiredSound = LoadSoundAsset(DesiredSoundRef);
		ActiveSoundRef = DesiredSoundRef;
	}

	if (!DesiredSound)
	{
		StopAndDestroyComponent(Component);
		return;
	}

	if (IsValid(Component) && Component->GetSound() != DesiredSound)
	{
		StopAndDestroyComponent(Component);
	}

	if (!IsValid(Component))
	{
		Component = UGameplayStatics::CreateSound2D(
			World,
			DesiredSound,
			VolumeMultiplier,
			1.0f,
			0.0f,
			nullptr,
			false,
			false);

		if (!IsValid(Component))
		{
			return;
		}

		Component->bAllowSpatialization = false;
	}

	Component->SetVolumeMultiplier(VolumeMultiplier);
	ApplySharedAudioParameters(Component, RainIntensity, SnowIntensity, WindSpeed, WindGust, AmbientVolumeMultiplier);

	const bool bEnableLowPass = !bUseInternalMetaSoundGainAndLPF && (SmoothedShelterFactor > 0.01f);
	Component->SetLowPassFilterEnabled(bEnableLowPass);
	if (bEnableLowPass)
	{
		Component->SetLowPassFilterFrequency(CurrentLowPassCutoffHz);
	}

	if (!Component->IsPlaying())
	{
		Component->Play();
	}
}

void UJWeatherAudioModule::ApplySharedAudioParameters(
	UAudioComponent* Component,
	float RainIntensity,
	float SnowIntensity,
	float WindSpeed,
	float WindGust,
	float AmbientVolumeMultiplier) const
{
	if (!IsValid(Component))
	{
		return;
	}

	Component->SetFloatParameter(JWeatherAudioParams::RainIntensity, RainIntensity);
	Component->SetFloatParameter(JWeatherAudioParams::SnowIntensity, SnowIntensity);
	Component->SetFloatParameter(JWeatherAudioParams::WindSpeed, WindSpeed);
	Component->SetFloatParameter(JWeatherAudioParams::WindGust, WindGust);
	Component->SetFloatParameter(JWeatherAudioParams::ShelterFactor, SmoothedShelterFactor);
	Component->SetFloatParameter(JWeatherAudioParams::IndoorLowPassCutoffHz, CurrentLowPassCutoffHz);
	Component->SetFloatParameter(JWeatherAudioParams::AmbientVolumeMultiplier, AmbientVolumeMultiplier);
}

void UJWeatherAudioModule::PlayThunderEvent(
	UWorld* World,
	const FJWeatherPendingThunder& ThunderEvent,
	const FJWeatherAudioFragment* AudioFragment,
	float AmbientVolumeMultiplier)
{
	if (!World)
	{
		return;
	}

	const TSoftObjectPtr<USoundBase> ThunderSoundRef = (AudioFragment && !AudioFragment->ThunderSound.IsNull())
		? AudioFragment->ThunderSound
		: DefaultThunderSound;

	if (ThunderSoundRef.IsNull())
	{
		return;
	}

	USoundBase* ThunderSound = LoadSoundAsset(ThunderSoundRef);
	if (!ThunderSound)
	{
		return;
	}

	const float DistanceAttenuation = FMath::Clamp(1.0f - (ThunderEvent.DistanceCm / 150000.0f), 0.15f, 1.0f);
	const float Volume = FMath::Clamp(ThunderEvent.Intensity * AmbientVolumeMultiplier * DistanceAttenuation, 0.0f, 4.0f);
	const bool bEnableLowPass = SmoothedShelterFactor > 0.01f;

	if (UAudioComponent* ExistingThunder = ThunderAudioComponent.Get())
	{
		if (IsValid(ExistingThunder) && ExistingThunder->GetSound() == ThunderSound && ExistingThunder->IsPlaying())
		{
			ExistingThunder->SetVolumeMultiplier(Volume);
			ExistingThunder->SetFloatParameter(JWeatherAudioParams::ThunderDistance, ThunderEvent.DistanceCm);
			ExistingThunder->SetFloatParameter(JWeatherAudioParams::ThunderIntensity, ThunderEvent.Intensity);
			ExistingThunder->SetFloatParameter(JWeatherAudioParams::ShelterFactor, SmoothedShelterFactor);
			ExistingThunder->SetFloatParameter(JWeatherAudioParams::IndoorLowPassCutoffHz, CurrentLowPassCutoffHz);
			ExistingThunder->SetLowPassFilterEnabled(bEnableLowPass);
			ExistingThunder->SetLowPassFilterFrequency(CurrentLowPassCutoffHz);
			ExistingThunder->SetTriggerParameter(JWeatherAudioParams::ThunderTrigger);
			return;
		}
	}

	UAudioComponent* NewThunderComponent = UGameplayStatics::CreateSound2D(
		World,
		ThunderSound,
		Volume,
		1.0f,
		0.0f,
		nullptr,
		false,
		true);

	if (!IsValid(NewThunderComponent))
	{
		return;
	}

	NewThunderComponent->bAllowSpatialization = false;
	NewThunderComponent->SetFloatParameter(JWeatherAudioParams::ThunderDistance, ThunderEvent.DistanceCm);
	NewThunderComponent->SetFloatParameter(JWeatherAudioParams::ThunderIntensity, ThunderEvent.Intensity);
	NewThunderComponent->SetFloatParameter(JWeatherAudioParams::ShelterFactor, SmoothedShelterFactor);
	NewThunderComponent->SetFloatParameter(JWeatherAudioParams::IndoorLowPassCutoffHz, CurrentLowPassCutoffHz);
	NewThunderComponent->SetLowPassFilterEnabled(bEnableLowPass);
	NewThunderComponent->SetLowPassFilterFrequency(CurrentLowPassCutoffHz);
	NewThunderComponent->Play();

	// UE 5.9 ISoundParameterControllerInterface::SetTriggerParameter only fires while IsPlaying().
	if (NewThunderComponent->IsPlaying())
	{
		NewThunderComponent->SetTriggerParameter(JWeatherAudioParams::ThunderTrigger);
	}

	ThunderAudioComponent = NewThunderComponent;
}

void UJWeatherAudioModule::StopAndDestroyComponent(TObjectPtr<UAudioComponent>& Component)
{
	if (IsValid(Component))
	{
		Component->Stop();
		Component->DestroyComponent();
	}
	Component = nullptr;
}

void UJWeatherAudioModule::StopAllAudioComponents()
{
	StopAndDestroyComponent(RainAudioComponent);
	StopAndDestroyComponent(WindAudioComponent);

	if (UAudioComponent* ExistingThunder = ThunderAudioComponent.Get())
	{
		if (IsValid(ExistingThunder))
		{
			ExistingThunder->Stop();
			ExistingThunder->DestroyComponent();
		}
	}
	ThunderAudioComponent.Reset();
}

float UJWeatherAudioModule::ResolveTargetShelterFactor(const FJWeatherState& ResolvedState) const
{
	const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	const UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;

	if (Subsystem && World && World->IsGameWorld())
	{
		if (const APlayerController* PlayerController = World->GetFirstPlayerController())
		{
			FVector ListenerLocation = FVector::ZeroVector;
			bool bHasListenerLocation = false;

			if (const APlayerCameraManager* CameraManager = PlayerController->PlayerCameraManager)
			{
				ListenerLocation = CameraManager->GetCameraLocation();
				bHasListenerLocation = true;
			}
			else if (const APawn* Pawn = PlayerController->GetPawn())
			{
				ListenerLocation = Pawn->GetActorLocation();
				bHasListenerLocation = true;
			}

			if (bHasListenerLocation)
			{
				return FMath::Clamp(Subsystem->GetShelterFactorForChannel(ListenerLocation, EJWeatherShelterChannel::Audio), 0.0f, 1.0f);
			}
		}
	}

	return FMath::Clamp(ResolvedState.ShelterFactor, 0.0f, 1.0f);
}

USoundBase* UJWeatherAudioModule::LoadSoundAsset(const TSoftObjectPtr<USoundBase>& SoundRef) const
{
	if (SoundRef.IsNull())
	{
		return nullptr;
	}

	if (USoundBase* Loaded = SoundRef.Get())
	{
		return Loaded;
	}

	const FSoftObjectPath SoundPath = SoundRef.ToSoftObjectPath();
	if (FailedSoundPaths.Contains(SoundPath))
	{
		return nullptr;
	}

	USoundBase* LoadedSync = SoundRef.LoadSynchronous();
	if (!LoadedSync)
	{
		FailedSoundPaths.Add(SoundPath);
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherAudioModule failed to load sound asset: %s"), *SoundRef.ToString());
	}
	return LoadedSync;
}
