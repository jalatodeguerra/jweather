// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "UObject/SoftObjectPtr.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "JWeatherStylizedSkyModule.generated.h"

class AStaticMeshActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UVolumetricCloudComponent;
class UWorld;
struct FJWeatherStylizedFragment;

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
	float SkyDomeScale = 9500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ActivationThreshold = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized")
	bool bAllowHybridVolumetricClouds = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Stylized")
	bool bHidePhotorealVolumetricCloudsWhenStylized = true;

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	FVector ResolveViewLocation(const UWorld* World) const;
	void EnsureSkyDomeActor(UWorld* World, const FVector& ViewLocation);
	void EnsureStylizedSkyMID(UStaticMeshComponent* MeshComp);
	void UpdateStylizedSkyTexture(const FJWeatherStylizedFragment* Stylized);
	void SetSkyDomeVisible(bool bVisible);
	void DestroySkyDomeActor();
	void UpdateVolumetricCloudVisibility(bool bShouldHideClouds);
	void RestoreVolumetricCloudVisibility();

	UPROPERTY(Transient)
	TObjectPtr<AStaticMeshActor> SkyDomeActor;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StylizedSkyMID;

	TWeakObjectPtr<UMaterialInterface> OriginalStylizedSkyMaterial;

	FSoftObjectPath CachedSkyboxTexturePath;
	FSoftObjectPath FailedSkyDomeMeshPath;
	FSoftObjectPath FailedSkyMaterialPath;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CachedSkyboxTexture;

	TWeakObjectPtr<UVolumetricCloudComponent> HiddenCloudComponent;
	TSoftObjectPtr<UMaterialInterface> ActiveSkyMaterialRef;
	TSoftObjectPtr<UStaticMesh> ActiveSkyDomeMeshRef;
	bool bSavedCloudVisibility = true;
	bool bDidHideCloudComponent = false;
};
