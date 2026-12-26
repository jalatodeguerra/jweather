// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherStylizedSkyModule.h"

#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"

UJWeatherStylizedSkyModule::UJWeatherStylizedSkyModule()
{
	ExecutionPriority = 12;
	StylizedSkyMaterial = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/JWeather/Materials/M_JWeather_AnimeSky.M_JWeather_AnimeSky")));
	SkyDomeMesh = TSoftObjectPtr<UStaticMesh>(
		FSoftObjectPath(TEXT("/Engine/BasicShapes/Sphere.Sphere")));
}

void UJWeatherStylizedSkyModule::DeinitializeModule_Implementation()
{
	DestroySkyDomeActor();
	RestoreVolumetricCloudVisibility();
	StylizedSkyMID = nullptr;
	OriginalStylizedSkyMaterial.Reset();
	CachedSkyboxTexturePath.Reset();
	CachedSkyboxTexture = nullptr;
	ActiveSkyMaterialRef.Reset();
	ActiveSkyDomeMeshRef.Reset();

	Super::DeinitializeModule_Implementation();
}

void UJWeatherStylizedSkyModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	Super::ApplyWeatherState_Implementation(ResolvedState, DeltaTime);

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	UWorld* World = Subsystem ? Subsystem->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FJWeatherStylizedFragment* Stylized = ResolvedState.FindFragment<FJWeatherStylizedFragment>();
	const float StylizedBlend = Stylized ? FMath::Clamp(Stylized->StylizedBlend, 0.0f, 1.0f) : 0.0f;

	const FJWeatherCloudFragment* CloudFrag = ResolvedState.FindFragment<FJWeatherCloudFragment>();
	const float VolumetricCloudOpacity = CloudFrag ? FMath::Clamp(CloudFrag->VolumetricCloudOpacity, 0.0f, 1.0f) : 1.0f;

	const bool bHideForStylized = !bAllowHybridVolumetricClouds && bHidePhotorealVolumetricCloudsWhenStylized && (StylizedBlend >= 0.5f);
	const bool bHideForOpacity = (VolumetricCloudOpacity <= 0.02f);
	const bool bShouldHideClouds = bHideForStylized || bHideForOpacity;
	UpdateVolumetricCloudVisibility(bShouldHideClouds);

	if (StylizedBlend < ActivationThreshold)
	{
		SetSkyDomeVisible(false);
		return;
	}

	const FVector ViewLocation = ResolveViewLocation(World);
	EnsureSkyDomeActor(World, ViewLocation);

	if (IsValid(SkyDomeActor))
	{
		SkyDomeActor->SetActorLocation(ViewLocation);
		SkyDomeActor->SetActorScale3D(FVector(FMath::Max(1.0f, SkyDomeScale)));
		UpdateStylizedSkyTexture(Stylized);
		SetSkyDomeVisible(true);
	}
}

FVector UJWeatherStylizedSkyModule::ResolveViewLocation(const UWorld* World) const
{
	if (!World)
	{
		return FVector::ZeroVector;
	}

	if (World->IsGameWorld())
	{
		if (const APlayerController* PlayerController = World->GetFirstPlayerController())
		{
			FVector ViewLocation = FVector::ZeroVector;
			FRotator ViewRotation = FRotator::ZeroRotator;
			PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
			return ViewLocation;
		}
	}

#if WITH_EDITOR
	if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		return World->ViewLocationsRenderedLastFrame[0];
	}
#endif

	return FVector::ZeroVector;
}

void UJWeatherStylizedSkyModule::EnsureSkyDomeActor(UWorld* World, const FVector& ViewLocation)
{
	if (!World || SkyDomeMesh.IsNull())
	{
		return;
	}

	if (!IsValid(SkyDomeActor))
	{
		UStaticMesh* DomeMeshAsset = SkyDomeMesh.LoadSynchronous();
		if (!DomeMeshAsset)
		{
			return;
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.ObjectFlags |= RF_Transient;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AStaticMeshActor* NewDome = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(),
			ViewLocation,
			FRotator::ZeroRotator,
			SpawnParams);
		if (!IsValid(NewDome))
		{
			return;
		}

#if WITH_EDITOR
		NewDome->SetIsSpatiallyLoaded(false);
#endif
		NewDome->SetActorEnableCollision(false);

		if (UStaticMeshComponent* MeshComp = NewDome->GetStaticMeshComponent())
		{
			MeshComp->SetMobility(EComponentMobility::Movable);
			MeshComp->SetStaticMesh(DomeMeshAsset);
			MeshComp->SetCastShadow(false);
			MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			MeshComp->SetGenerateOverlapEvents(false);
			MeshComp->SetReceivesDecals(false);
			MeshComp->bAffectDynamicIndirectLighting = false;
			MeshComp->bAffectDistanceFieldLighting = false;
			MeshComp->SetTranslucentSortPriority(-90);

			if (!StylizedSkyMaterial.IsNull())
			{
				if (UMaterialInterface* SkyMatAsset = StylizedSkyMaterial.LoadSynchronous())
				{
					MeshComp->SetMaterial(0, SkyMatAsset);
				}
			}
			EnsureStylizedSkyMID(MeshComp);
		}

		NewDome->SetActorScale3D(FVector(FMath::Max(1.0f, SkyDomeScale)));
		SkyDomeActor = NewDome;
		ActiveSkyDomeMeshRef = SkyDomeMesh;
		ActiveSkyMaterialRef = StylizedSkyMaterial;
		return;
	}

	UStaticMeshComponent* MeshComp = SkyDomeActor->GetStaticMeshComponent();
	if (!MeshComp)
	{
		return;
	}

	MeshComp->SetTranslucentSortPriority(-90);

	if (ActiveSkyDomeMeshRef != SkyDomeMesh)
	{
		if (UStaticMesh* DomeMeshAsset = SkyDomeMesh.LoadSynchronous())
		{
			MeshComp->SetStaticMesh(DomeMeshAsset);
		}
		ActiveSkyDomeMeshRef = SkyDomeMesh;
	}

	if (ActiveSkyMaterialRef != StylizedSkyMaterial)
	{
		UMaterialInterface* SkyMatAsset = !StylizedSkyMaterial.IsNull()
			? StylizedSkyMaterial.LoadSynchronous()
			: nullptr;
		StylizedSkyMID = nullptr;
		OriginalStylizedSkyMaterial.Reset();
		CachedSkyboxTexturePath.Reset();
		CachedSkyboxTexture = nullptr;
		MeshComp->SetMaterial(0, SkyMatAsset);
		ActiveSkyMaterialRef = StylizedSkyMaterial;
	}

	EnsureStylizedSkyMID(MeshComp);
}

void UJWeatherStylizedSkyModule::EnsureStylizedSkyMID(UStaticMeshComponent* MeshComp)
{
	if (!MeshComp)
	{
		return;
	}

	UMaterialInterface* CurrentMat = MeshComp->GetMaterial(0);
	if (!CurrentMat)
	{
		StylizedSkyMID = nullptr;
		OriginalStylizedSkyMaterial.Reset();
		CachedSkyboxTexturePath.Reset();
		CachedSkyboxTexture = nullptr;
		return;
	}

	if (CurrentMat == StylizedSkyMID && IsValid(StylizedSkyMID))
	{
		return;
	}

	// Unwrap any existing MID so we never construct a MID whose parent is another MID.
	UMaterialInterface* SourceParent = CurrentMat;
	while (UMaterialInstanceDynamic* ExistingMID = Cast<UMaterialInstanceDynamic>(SourceParent))
	{
		SourceParent = ExistingMID->Parent;
	}

	if (!SourceParent)
	{
		StylizedSkyMID = nullptr;
		OriginalStylizedSkyMaterial.Reset();
		CachedSkyboxTexturePath.Reset();
		CachedSkyboxTexture = nullptr;
		return;
	}

	OriginalStylizedSkyMaterial = SourceParent;
	StylizedSkyMID = UMaterialInstanceDynamic::Create(SourceParent, this);
	if (StylizedSkyMID)
	{
		MeshComp->SetMaterial(0, StylizedSkyMID);
		CachedSkyboxTexturePath.Reset();
		CachedSkyboxTexture = nullptr;
	}
}

void UJWeatherStylizedSkyModule::UpdateStylizedSkyTexture(const FJWeatherStylizedFragment* Stylized)
{
	if (!IsValid(StylizedSkyMID))
	{
		return;
	}

	const FSoftObjectPath DesiredPath = Stylized
		? Stylized->OptionalSkyboxTexture.ToSoftObjectPath()
		: FSoftObjectPath();
	if (DesiredPath == CachedSkyboxTexturePath)
	{
		return;
	}

	const bool bHadTexture = !CachedSkyboxTexturePath.IsNull();
	CachedSkyboxTexturePath = DesiredPath;
	CachedSkyboxTexture = !DesiredPath.IsNull()
		? Stylized->OptionalSkyboxTexture.LoadSynchronous()
		: nullptr;

	if (CachedSkyboxTexture || bHadTexture)
	{
		StylizedSkyMID->SetTextureParameterValue(TEXT("OptionalSkyboxTexture"), CachedSkyboxTexture);
	}
}

void UJWeatherStylizedSkyModule::SetSkyDomeVisible(bool bVisible)
{
	if (!IsValid(SkyDomeActor))
	{
		return;
	}

	SkyDomeActor->SetActorHiddenInGame(!bVisible);
	if (UStaticMeshComponent* MeshComp = SkyDomeActor->GetStaticMeshComponent())
	{
		if (MeshComp->IsVisible() != bVisible)
		{
			MeshComp->SetVisibility(bVisible, true);
		}
	}
}

void UJWeatherStylizedSkyModule::DestroySkyDomeActor()
{
	if (IsValid(SkyDomeActor) && !SkyDomeActor->IsActorBeingDestroyed())
	{
		SkyDomeActor->Destroy();
	}
	SkyDomeActor = nullptr;
	StylizedSkyMID = nullptr;
	OriginalStylizedSkyMaterial.Reset();
	CachedSkyboxTexturePath.Reset();
	CachedSkyboxTexture = nullptr;
}

void UJWeatherStylizedSkyModule::UpdateVolumetricCloudVisibility(bool bShouldHideClouds)
{
	if (!bShouldHideClouds)
	{
		RestoreVolumetricCloudVisibility();
		return;
	}

	const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	AJWeatherDefaultSkyRig* SkyRig = Subsystem ? Cast<AJWeatherDefaultSkyRig>(Subsystem->GetTimeProvider()) : nullptr;
	UVolumetricCloudComponent* CloudComp = SkyRig ? SkyRig->VolumetricCloudComponent.Get() : nullptr;

	if (HiddenCloudComponent.Get() != CloudComp)
	{
		RestoreVolumetricCloudVisibility();
		if (IsValid(CloudComp))
		{
			HiddenCloudComponent = CloudComp;
			bSavedCloudVisibility = CloudComp->IsVisible();
			bDidHideCloudComponent = false;
		}
	}

	if (UVolumetricCloudComponent* ActiveHiddenComp = HiddenCloudComponent.Get())
	{
		if (ActiveHiddenComp->IsVisible())
		{
			ActiveHiddenComp->SetVisibility(false);
			bDidHideCloudComponent = true;
		}
	}
}

void UJWeatherStylizedSkyModule::RestoreVolumetricCloudVisibility()
{
	if (UVolumetricCloudComponent* CloudComp = HiddenCloudComponent.Get())
	{
		if (bDidHideCloudComponent && CloudComp->IsVisible() != bSavedCloudVisibility)
		{
			CloudComp->SetVisibility(bSavedCloudVisibility);
		}
	}

	HiddenCloudComponent.Reset();
	bSavedCloudVisibility = true;
	bDidHideCloudComponent = false;
}
