// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "JWeatherAudioModule.generated.h"

class UAudioComponent;
class USoundBase;
class UWorld;
struct FJWeatherAudioFragment;

/**
 * Pending thunder playback event delayed by acoustic travel time from a lightning strike.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherPendingThunder
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	FVector StrikeLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float DistanceCm = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float TimeRemainingSeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float Intensity = 1.0f;
};

/**
 * Audio output module managing ambient rain/wind loops, shelter low-pass muffling,
 * MetaSound-compatible parameters via UAudioComponent, and speed-of-sound delayed thunder.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherAudioModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherAudioModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> DefaultRainSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> DefaultWindSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	TSoftObjectPtr<USoundBase> DefaultThunderSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ActivationThreshold = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "20.0", ClampMax = "20000.0"))
	float OpenAirLowPassCutoffHz = 20000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float ShelterInterpSpeed = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "1.0"))
	float SpeedOfSoundCmPerSec = 34300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio")
	bool bPlayAudioInEditorWorlds = false;

	/** Minimum time (seconds) to keep unified ambience alive after triggering thunder so its decay tail is not cut off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Audio", meta = (ClampMin = "0.0"))
	float ThunderTailHoldSeconds = 3.5f;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Audio")
	float QueueThunderForStrike(const FVector& StrikeLocation, float DistanceCm, float Intensity = 1.0f);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Audio")
	int32 GetPendingThunderCount() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Audio")
	float GetSmoothedShelterFactor() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Audio")
	float GetCurrentLowPassCutoffHz() const;

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	void UpdateLoopAudioComponent(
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
		float AmbientVolumeMultiplier);

	void ApplySharedAudioParameters(
		UAudioComponent* Component,
		float RainIntensity,
		float SnowIntensity,
		float WindSpeed,
		float WindGust,
		float AmbientVolumeMultiplier) const;

	void PlayThunderEvent(
		UWorld* World,
		const FJWeatherPendingThunder& ThunderEvent,
		const FJWeatherAudioFragment* AudioFragment,
		float AmbientVolumeMultiplier);

	void StopAndDestroyComponent(TObjectPtr<UAudioComponent>& Component);
	void StopAllAudioComponents();

	float ResolveTargetShelterFactor(const FJWeatherState& ResolvedState) const;
	USoundBase* LoadSoundAsset(const TSoftObjectPtr<USoundBase>& SoundRef) const;

	UPROPERTY(Transient)
	TArray<FJWeatherPendingThunder> PendingThunderEvents;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RainAudioComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindAudioComponent;

	TWeakObjectPtr<UAudioComponent> ThunderAudioComponent;

	TSoftObjectPtr<USoundBase> ActiveRainSoundRef;
	TSoftObjectPtr<USoundBase> ActiveWindSoundRef;
	mutable TSet<FSoftObjectPath> FailedSoundPaths;

	float SmoothedShelterFactor = 0.0f;
	float CurrentLowPassCutoffHz = 20000.0f;
	float CachedMinThunderDelaySeconds = 0.5f;
	float CachedMaxThunderDelaySeconds = 5.0f;
	float ThunderTailRemainingSeconds = 0.0f;
};
