// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/JWeatherModule.h"
#include "Simulation/JWeatherCloudGeneratorSim.h"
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
 * Output module managing the transient camera-centered procedural sky & multi-layer cloud dome,
 * runtime Cellular Automata and Voxel Volume simulation buffers, Mesh Displacement cloud geometry,
 * and coordinated volumetric cloud visibility.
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

	const FJWeatherCloudCellularAutomata& GetCellularAutomataSim() const { return CellularAutomataSim; }
	const FJWeatherCloudVoxelGrid& GetVoxelVolumeGrid() const { return VoxelVolumeGrid; }
	const FJWeatherProceduralCloudMeshData& GetCachedDisplacedCloudMesh() const { return CachedDisplacedCloudMesh; }

	virtual void DeinitializeModule_Implementation() override;
	virtual void ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime) override;

private:
	FVector ResolveViewLocation(const UWorld* World) const;
	void EnsureSkyDomeActor(UWorld* World, const FVector& ViewLocation);
	void EnsureStylizedSkyMID(UStaticMeshComponent* MeshComp);
	void UpdateStylizedSkyTexture(const FJWeatherStylizedFragment* Stylized);
	void UpdateProceduralSimulationBuffers(const FJWeatherState& ResolvedState, const FJWeatherStylizedFragment* Stylized, float DeltaTime);
	UTexture2D* EnsureRuntimeGridTexture(TObjectPtr<UTexture2D>& TargetTex, int32 Width, int32 Height, bool bNearestFilter);
	void UploadRuntimeGridBytes(UTexture2D* Tex, const TArray<uint8>& Bytes, int32 Width, int32 Height);
	void SetSkyDomeVisible(bool bVisible);
	void DestroySkyDomeActor();
	void UpdateVolumetricCloudVisibility(bool bShouldHideClouds);
	void RestoreVolumetricCloudVisibility();

	UPROPERTY(Transient)
	TObjectPtr<AStaticMeshActor> SkyDomeActor;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> StylizedSkyMID;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CellularAutomataBufferTex;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> VoxelVolumeBufferTex;

	FJWeatherCloudCellularAutomata CellularAutomataSim;
	FJWeatherCloudVoxelGrid VoxelVolumeGrid;
	FJWeatherProceduralCloudMeshData CachedDisplacedCloudMesh;
	uint32 CachedMeshConfigHash = 0;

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
