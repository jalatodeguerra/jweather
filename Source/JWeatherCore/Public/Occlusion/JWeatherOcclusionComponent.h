// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/JWeatherTypes.h"
#include "Engine/EngineTypes.h"
#include "JWeatherOcclusionComponent.generated.h"

class AActor;
class AJWeatherExclusionVolume;
class UMaterialParameterCollection;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/**
 * Provides GPU texel-snapped orthographic roof/shelter depth capture (with UE 5.9 LWC MPC transform export)
 * and CPU line-trace + exclusion-volume shelter evaluation.
 */
UCLASS(ClassGroup = (JWeather), meta = (BlueprintSpawnableComponent))
class JWEATHERCORE_API UJWeatherOcclusionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJWeatherOcclusionComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bEnableGpuDepthCapture = true;

	/** Automatically registers with UJWeatherWorldSubsystem and initializes GPU capture on BeginPlay for local non-dedicated-server owners. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	bool bAutoRegisterWithSubsystem = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "64", ClampMax = "2048"))
	int32 CaptureResolution = 512;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "100.0"))
	float CaptureOrthoWidth = 10000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	float CaptureHeightOffset = 5000.0f;

	/** Coarse vertical snap increment (cm) for the capture origin Z so stairs/slopes/head-bob do not trigger per-frame recaptures. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "1.0"))
	float CaptureZSnapStep = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion", meta = (ClampMin = "0.0"))
	float UpwardTraceDistance = 5000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	TEnumAsByte<ECollisionChannel> ShelterTraceChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	TSoftObjectPtr<UMaterialParameterCollection> TargetMPC;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	FName CollectionTransformWorldToLocalName = TEXT("JWeather_OcclusionWorldToLocal");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Occlusion")
	FName CollectionTransformProjectionName = TEXT("JWeather_OcclusionProjection");

	UPROPERTY(EditAnywhere, Category = "JWeather|Occlusion")
	TArray<TWeakObjectPtr<AActor>> IgnoredActors;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void AddIgnoredActor(AActor* Actor);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void RemoveIgnoredActor(AActor* Actor);

	/**
	 * Allocates the transient depth render target and orthographic scene capture component.
	 */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void InitializeOcclusionCapture();

	/**
	 * Snaps FocusLocation XY to the capture texel grid (and Z to CaptureZSnapStep) and schedules a deferred capture only when moved or dirty.
	 */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void UpdateFocusLocation(const FVector& FocusLocation);

	/**
	 * Marks the occlusion depth map dirty and schedules a deferred recapture if initialized.
	 */
	UFUNCTION(BlueprintCallable, Category = "JWeather|Occlusion")
	void ForceRecapture();

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	UTextureRenderTarget2D* GetOcclusionRenderTarget() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Occlusion")
	FVector GetLastSnappedCaptureOrigin() const;

	/**
	 * Evaluates CPU shelter factor as the max of exclusion volumes (filtered by Channel) and an upward line trace.
	 */
	float ComputeCpuShelterFactor(
		const FVector& Location,
		const TArray<TWeakObjectPtr<AJWeatherExclusionVolume>>& ExclusionVolumes,
		EJWeatherShelterChannel Channel = EJWeatherShelterChannel::Any) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;

private:
	bool ShouldAutoRegisterOwner() const;
	void RegisterWithWeatherSubsystem();
	void UnregisterFromWeatherSubsystem();
	void CleanupOcclusionCapture();
	void SyncHiddenActors();

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> OcclusionRenderTarget = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> CaptureComponent = nullptr;

	FVector LastSnappedCaptureOrigin = FVector::ZeroVector;
	bool bHasCapturedOnce = false;
	bool bDirtyCapture = true;
};
