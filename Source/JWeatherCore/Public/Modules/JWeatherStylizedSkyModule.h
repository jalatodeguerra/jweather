// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "JWeatherStylizedSkyModule.generated.h"

class AStaticMeshActor;
class UMaterialInterface;
class UStaticMesh;
class UVolumetricCloudComponent;
class UWorld;

/**
 * Output module managing a transient camera-centered anime/toon sky dome mesh
 * and cleanly hiding photorealistic volumetric clouds when stylized blending is active.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherStylizedSkyModule : public UJWeatherModule
{
	GENERATED_BODY()

public:
	UJWeatherStylizedSkyModule();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized")
	TSoftObjectPtr<UMaterialInterface> StylizedSkyMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized")
	TSoftObjectPtr<UStaticMesh> SkyDomeMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized", meta = (ClampMin = "1.0"))
	float SkyDomeScale = 4500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ActivationThreshold = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized")
	bool bHidePhotorealVolumetricCloudsWhenStylized = true;

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	FVector ResolveViewLocation(const UWorld* World) const;
	void EnsureSkyDomeActor(UWorld* World, const FVector& ViewLocation);
	void SetSkyDomeVisible(bool bVisible);
	void DestroySkyDomeActor();
	void UpdateVolumetricCloudVisibility(bool bShouldHideClouds);
	void RestoreVolumetricCloudVisibility();

	UPROPERTY(Transient)
	TObjectPtr<AStaticMeshActor> SkyDomeActor;

	TWeakObjectPtr<UVolumetricCloudComponent> HiddenCloudComponent;
	TSoftObjectPtr<UMaterialInterface> ActiveSkyMaterialRef;
	TSoftObjectPtr<UStaticMesh> ActiveSkyDomeMeshRef;
	bool bSavedCloudVisibility = true;
};
