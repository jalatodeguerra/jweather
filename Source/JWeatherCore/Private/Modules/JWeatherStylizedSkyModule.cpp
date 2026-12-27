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
#include "Modules/JWeatherSkyAtmosphereModule.h"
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
	if (const UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem())
	{
		for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
		{
			if (UJWeatherSkyAtmosphereModule* SkyModule = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
			{
				SkyModule->SetStylizedCloudHideRequested(false);
				break;
			}
		}
	}
	RestoreVolumetricCloudVisibility();
	StylizedSkyMID = nullptr;
	OriginalStylizedSkyMaterial.Reset();
	CachedSkyboxTexturePath.Reset();
	FailedSkyDomeMeshPath.Reset();
	FailedSkyMaterialPath.Reset();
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

	// Coordinate cloud visibility through UJWeatherSkyAtmosphereModule when present to avoid cross-module visibility corruption.
	UJWeatherSkyAtmosphereModule* SkyAtmoModule = nullptr;
	for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
	{
		if (UJWeatherSkyAtmosphereModule* Candidate = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
		{
			if (Candidate->bEnabled)
			{
				SkyAtmoModule = Candidate;
				break;
			}
		}
	}

	if (SkyAtmoModule)
	{
		RestoreVolumetricCloudVisibility();
		SkyAtmoModule->SetStylizedCloudHideRequested(bHideForStylized);
	}
	else
	{
		const bool bHideForOpacity = (VolumetricCloudOpacity <= 0.02f);
		UpdateVolumetricCloudVisibility(bHideForStylized || bHideForOpacity);
	}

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
		const FVector DesiredScale(FMath::Max(1.0f, SkyDomeScale));
		if (!SkyDomeActor->GetActorScale3D().Equals(DesiredScale, KINDA_SMALL_NUMBER))
		{
			SkyDomeActor->SetActorScale3D(DesiredScale);
		}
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
		const FSoftObjectPath MeshPath = SkyDomeMesh.ToSoftObjectPath();
		if (FailedSkyDomeMeshPath == MeshPath)
		{
			return;
		}

		UStaticMesh* DomeMeshAsset = SkyDomeMesh.LoadSynchronous();
		if (!DomeMeshAsset)
		{
			FailedSkyDomeMeshPath = MeshPath;
			return;
		}
		FailedSkyDomeMeshPath.Reset();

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
				const FSoftObjectPath MatPath = StylizedSkyMaterial.ToSoftObjectPath();
				if (FailedSkyMaterialPath != MatPath)
				{
					if (UMaterialInterface* SkyMatAsset = StylizedSkyMaterial.LoadSynchronous())
					{
						FailedSkyMaterialPath.Reset();
						MeshComp->SetMaterial(0, SkyMatAsset);
					}
					else
					{
						FailedSkyMaterialPath = MatPath;
					}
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

	if (MeshComp->TranslucencySortPriority != -90)
	{
		MeshComp->SetTranslucentSortPriority(-90);
	}

	if (ActiveSkyDomeMeshRef != SkyDomeMesh)
	{
		const FSoftObjectPath MeshPath = SkyDomeMesh.ToSoftObjectPath();
		if (FailedSkyDomeMeshPath != MeshPath)
		{
			if (UStaticMesh* DomeMeshAsset = SkyDomeMesh.LoadSynchronous())
			{
				FailedSkyDomeMeshPath.Reset();
				MeshComp->SetStaticMesh(DomeMeshAsset);
			}
			else
			{
				FailedSkyDomeMeshPath = MeshPath;
			}
		}
		ActiveSkyDomeMeshRef = SkyDomeMesh;
	}

	if (ActiveSkyMaterialRef != StylizedSkyMaterial)
	{
		UMaterialInterface* SkyMatAsset = nullptr;
		if (!StylizedSkyMaterial.IsNull())
		{
			const FSoftObjectPath MatPath = StylizedSkyMaterial.ToSoftObjectPath();
			if (FailedSkyMaterialPath != MatPath)
			{
				SkyMatAsset = StylizedSkyMaterial.LoadSynchronous();
				if (SkyMatAsset)
				{
					FailedSkyMaterialPath.Reset();
				}
				else
				{
					FailedSkyMaterialPath = MatPath;
				}
			}
		}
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

	if (CachedSkyboxTexture)
	{
		StylizedSkyMID->SetTextureParameterValue(TEXT("OptionalSkyboxTexture"), CachedSkyboxTexture);
	}
	else if (bHadTexture)
	{
		UTexture* DefaultTex = nullptr;
		if (UMaterialInterface* OrigMat = OriginalStylizedSkyMaterial.Get())
		{
			OrigMat->GetTextureParameterValue(FMaterialParameterInfo(TEXT("OptionalSkyboxTexture")), DefaultTex);
		}
		StylizedSkyMID->SetTextureParameterValue(TEXT("OptionalSkyboxTexture"), DefaultTex);
	}
}

void UJWeatherStylizedSkyModule::SetSkyDomeVisible(bool bVisible)
{
	if (!IsValid(SkyDomeActor))
	{
		return;
	}

	if (SkyDomeActor->IsHidden() != !bVisible)
	{
		SkyDomeActor->SetActorHiddenInGame(!bVisible);
	}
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
