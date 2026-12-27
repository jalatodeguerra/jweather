// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherSkyAtmosphereModule.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "Subsystem/JWeatherSettings.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Script.h"

UJWeatherSkyAtmosphereModule::UJWeatherSkyAtmosphereModule()
{
	ExecutionPriority = 10;
}

void UJWeatherSkyAtmosphereModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	PendingLightningFlashBoost = 0.0f;
	RetryDiscoveryCooldown = 0.0f;
	bPrevDriveVolumetricCloudMID = bDriveVolumetricCloudMID;
	bCloudHiddenByOpacity = false;
	bCloudHiddenByStylized = false;
	CachedMPCAsset.Reset();
	FailedMPCPath.Reset();
	CachedMPCInstance.Reset();

	RefreshSceneBindings();
}

void UJWeatherSkyAtmosphereModule::DeinitializeModule_Implementation()
{
	bCloudHiddenByOpacity = false;
	bCloudHiddenByStylized = false;
	ApplyEffectiveCloudVisibility();
	if (UStaticMeshComponent* BackdropComp = CachedSkyBackdropComponent.Get())
	{
		if (bHasSavedOriginalBackdropVisibility && BackdropComp->GetVisibleFlag() != bSavedOriginalBackdropVisibility)
		{
			BackdropComp->SetVisibility(bSavedOriginalBackdropVisibility);
		}
	}
	bHasSavedOriginalCloudVisibility = false;
	bSavedOriginalCloudVisibility = true;
	bHasSavedOriginalBackdropVisibility = false;
	bSavedOriginalBackdropVisibility = true;

	RestoreBoundComponentBaselines();
	RestoreCloudMaterial();
	RestoreSkyBackdropMaterial();
	ResetBindings();
	CachedMPCAsset.Reset();
	FailedMPCPath.Reset();
	CachedMPCInstance.Reset();
	PendingLightningFlashBoost = 0.0f;
	RetryDiscoveryCooldown = 0.0f;
	bPendingRetryDiscovery = false;

	Super::DeinitializeModule_Implementation();
}

void UJWeatherSkyAtmosphereModule::RestoreBoundComponentBaselines()
{
	if (USkyAtmosphereComponent* SkyAtmo = BoundSkyAtmosphere.Get())
	{
		SkyAtmo->SetRayleighScattering(CachedBaseRayleighScattering);
		SkyAtmo->SetMieScatteringScale(CachedBaseMieScatteringScale);
	}
	if (USkyLightComponent* SkyLight = BoundSkyLight.Get())
	{
		SkyLight->SetIntensity(CachedBaseSkyLightIntensity);
		SkyLight->SetLightColor(CachedBaseSkyLightColor);
	}
	if (UDirectionalLightComponent* SunLight = BoundSunLight.Get())
	{
		SunLight->SetIntensity(CachedBaseSunIntensity);
	}
	if (UDirectionalLightComponent* MoonLight = BoundMoonLight.Get())
	{
		MoonLight->SetIntensity(CachedBaseMoonIntensity);
	}
}

void UJWeatherSkyAtmosphereModule::RestoreCloudMaterial()
{
	if (UVolumetricCloudComponent* CloudComp = CachedCloudComponent.Get())
	{
		if (CloudMID && CloudComp->GetMaterial() == CloudMID && OriginalCloudMaterial.IsValid())
		{
			CloudComp->SetMaterial(OriginalCloudMaterial.Get());
		}
	}

	CloudMID = nullptr;
	OriginalCloudMaterial.Reset();
	CachedCloudComponent.Reset();
}

void UJWeatherSkyAtmosphereModule::RestoreSkyBackdropMaterial()
{
	if (UStaticMeshComponent* BackdropComp = CachedSkyBackdropComponent.Get())
	{
		if (SkyBackdropMID && BackdropComp->GetMaterial(0) == SkyBackdropMID && OriginalSkyBackdropMaterial.IsValid())
		{
			BackdropComp->SetMaterial(0, OriginalSkyBackdropMaterial.Get());
		}
	}

	SkyBackdropMID = nullptr;
	OriginalSkyBackdropMaterial.Reset();
	CachedSkyBackdropComponent.Reset();
	CachedSkyBackdropTexturePath.Reset();
	CachedSkyBackdropTexture = nullptr;
}

void UJWeatherSkyAtmosphereModule::ApplyEffectiveCloudVisibility()
{
	UVolumetricCloudComponent* CloudComp = CachedCloudComponent.Get();
	if (!CloudComp)
	{
		return;
	}

	const bool bTargetVisible = bSavedOriginalCloudVisibility && !bCloudHiddenByOpacity && !bCloudHiddenByStylized;
	if (CloudComp->GetVisibleFlag() != bTargetVisible)
	{
		CloudComp->SetVisibility(bTargetVisible);
	}
}

void UJWeatherSkyAtmosphereModule::SetStylizedCloudHideRequested(bool bShouldHide)
{
	if (bCloudHiddenByStylized == bShouldHide)
	{
		return;
	}

	bCloudHiddenByStylized = bShouldHide;
	ApplyEffectiveCloudVisibility();
}

bool UJWeatherSkyAtmosphereModule::IsDrivingSkyRig(const AJWeatherDefaultSkyRig* SkyRig) const
{
	return bEnabled && SkyRig != nullptr && BoundSkyRig.Get() == SkyRig;
}

void UJWeatherSkyAtmosphereModule::UpdateSkyBackdropTexture(const FJWeatherStylizedFragment* StylizedFrag)
{
	if (!IsValid(SkyBackdropMID))
	{
		return;
	}

	const FSoftObjectPath DesiredPath = StylizedFrag
		? StylizedFrag->OptionalSkyboxTexture.ToSoftObjectPath()
		: FSoftObjectPath();
	if (DesiredPath == CachedSkyBackdropTexturePath)
	{
		return;
	}

	const bool bHadTexture = !CachedSkyBackdropTexturePath.IsNull();
	CachedSkyBackdropTexturePath = DesiredPath;
	CachedSkyBackdropTexture = !DesiredPath.IsNull()
		? StylizedFrag->OptionalSkyboxTexture.LoadSynchronous()
		: nullptr;

	if (CachedSkyBackdropTexture)
	{
		SkyBackdropMID->SetTextureParameterValue(TEXT("OptionalSkyboxTexture"), CachedSkyBackdropTexture);
	}
	else if (bHadTexture)
	{
		UTexture* DefaultTex = nullptr;
		if (UMaterialInterface* OrigMat = OriginalSkyBackdropMaterial.Get())
		{
			OrigMat->GetTextureParameterValue(FMaterialParameterInfo(TEXT("OptionalSkyboxTexture")), DefaultTex);
		}
		SkyBackdropMID->SetTextureParameterValue(TEXT("OptionalSkyboxTexture"), DefaultTex);
	}
}

void UJWeatherSkyAtmosphereModule::ResetBindings()
{
	BoundSkyRig.Reset();
	BoundSkyAtmosphere.Reset();
	BoundHeightFog.Reset();
	BoundSkyLight.Reset();
	BoundSunLight.Reset();
	BoundMoonLight.Reset();

	CachedBaseRayleighScattering = BaseRayleighScattering;
	CachedBaseMieScatteringScale = BaseMieScatteringScale;
	CachedBaseSunIntensity = BaseSunIntensityFallback;
	CachedBaseMoonIntensity = BaseMoonIntensityFallback;
	CachedBaseSkyLightIntensity = BaseSkyLightIntensityFallback;
	CachedBaseSkyLightColor = FLinearColor::White;
}

void UJWeatherSkyAtmosphereModule::RefreshSceneBindings()
{
	// Preserve previously bound component pointers & baselines so refreshing never re-samples weather-dimmed values.
	const TWeakObjectPtr<USkyAtmosphereComponent> PrevSkyAtmo = BoundSkyAtmosphere;
	const TWeakObjectPtr<USkyLightComponent> PrevSkyLight = BoundSkyLight;
	const TWeakObjectPtr<UDirectionalLightComponent> PrevSunLight = BoundSunLight;
	const TWeakObjectPtr<UDirectionalLightComponent> PrevMoonLight = BoundMoonLight;
	const FLinearColor PrevBaseRayleigh = CachedBaseRayleighScattering;
	const float PrevBaseMie = CachedBaseMieScatteringScale;
	const float PrevBaseSun = CachedBaseSunIntensity;
	const float PrevBaseMoon = CachedBaseMoonIntensity;
	const float PrevBaseSkyLight = CachedBaseSkyLightIntensity;
	const FLinearColor PrevBaseSkyLightColor = CachedBaseSkyLightColor;

	// Preserve existing cloud and sky backdrop MID state across rediscovery to avoid redundant SetMaterial() calls
	// or mistaking our own transient MID for the original material.
	TWeakObjectPtr<UVolumetricCloudComponent> PrevCloudComponent = CachedCloudComponent;
	UMaterialInstanceDynamic* PrevCloudMID = CloudMID;
	TWeakObjectPtr<UMaterialInterface> PrevOriginalCloudMaterial = OriginalCloudMaterial;

	TWeakObjectPtr<UStaticMeshComponent> PrevSkyBackdropComponent = CachedSkyBackdropComponent;
	UMaterialInstanceDynamic* PrevSkyBackdropMID = SkyBackdropMID;
	TWeakObjectPtr<UMaterialInterface> PrevOriginalSkyBackdropMaterial = OriginalSkyBackdropMaterial;

	ResetBindings();
	bPendingRetryDiscovery = false;
	RetryDiscoveryCooldown = 0.5f;
	bPrevDriveVolumetricCloudMID = bDriveVolumetricCloudMID;

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	if (!Subsystem)
	{
		CachedCloudComponent = PrevCloudComponent;
		CloudMID = PrevCloudMID;
		OriginalCloudMaterial = PrevOriginalCloudMaterial;
		RestoreCloudMaterial();

		CachedSkyBackdropComponent = PrevSkyBackdropComponent;
		SkyBackdropMID = PrevSkyBackdropMID;
		OriginalSkyBackdropMaterial = PrevOriginalSkyBackdropMaterial;
		RestoreSkyBackdropMaterial();
		return;
	}

	UVolumetricCloudComponent* DiscoveredCloudComponent = nullptr;
	UStaticMeshComponent* DiscoveredSkyBackdropComponent = nullptr;

	if (AJWeatherDefaultSkyRig* SkyRig = Cast<AJWeatherDefaultSkyRig>(Subsystem->GetTimeProvider()))
	{
		BoundSkyRig = SkyRig;
		BoundSkyAtmosphere = SkyRig->SkyAtmosphereComponent;
		BoundHeightFog = SkyRig->ExponentialHeightFogComponent;
		BoundSkyLight = SkyRig->SkyLightComponent;
		BoundSunLight = SkyRig->SunLightComponent;
		BoundMoonLight = SkyRig->MoonLightComponent;
		DiscoveredCloudComponent = SkyRig->VolumetricCloudComponent;
		DiscoveredSkyBackdropComponent = SkyRig->SkyBackdropComponent;

		CachedBaseSunIntensity = SkyRig->BaseSunIntensity;
		CachedBaseMoonIntensity = SkyRig->BaseMoonIntensity;

		if (const USkyLightComponent* SkyLight = BoundSkyLight.Get())
		{
			if (SkyLight == PrevSkyLight.Get())
			{
				CachedBaseSkyLightIntensity = PrevBaseSkyLight;
				CachedBaseSkyLightColor = PrevBaseSkyLightColor;
			}
			else
			{
				CachedBaseSkyLightIntensity = SkyLight->Intensity;
				CachedBaseSkyLightColor = FLinearColor(SkyLight->GetLightColor());
			}
		}
		if (const USkyAtmosphereComponent* SkyAtmo = BoundSkyAtmosphere.Get())
		{
			if (SkyAtmo == PrevSkyAtmo.Get())
			{
				CachedBaseRayleighScattering = PrevBaseRayleigh;
				CachedBaseMieScatteringScale = PrevBaseMie;
			}
			else
			{
				CachedBaseRayleighScattering = SkyAtmo->RayleighScattering;
				CachedBaseMieScatteringScale = SkyAtmo->MieScatteringScale;
			}
		}
	}
	else
	{
		UWorld* World = Subsystem->GetWorld();
		if (!bAutoDiscoverSceneComponents || !World)
		{
			CachedCloudComponent = PrevCloudComponent;
			CloudMID = PrevCloudMID;
			OriginalCloudMaterial = PrevOriginalCloudMaterial;
			RestoreCloudMaterial();

			CachedSkyBackdropComponent = PrevSkyBackdropComponent;
			SkyBackdropMID = PrevSkyBackdropMID;
			OriginalSkyBackdropMaterial = PrevOriginalSkyBackdropMaterial;
			RestoreSkyBackdropMaterial();
			return;
		}

		for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
		{
			if (USkyAtmosphereComponent* Comp = It->GetComponent())
			{
				BoundSkyAtmosphere = Comp;
				if (Comp == PrevSkyAtmo.Get())
				{
					CachedBaseRayleighScattering = PrevBaseRayleigh;
					CachedBaseMieScatteringScale = PrevBaseMie;
				}
				else
				{
					CachedBaseRayleighScattering = Comp->RayleighScattering;
					CachedBaseMieScatteringScale = Comp->MieScatteringScale;
				}
				break;
			}
		}

		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			if (UExponentialHeightFogComponent* Comp = It->GetComponent())
			{
				BoundHeightFog = Comp;
				break;
			}
		}

		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (USkyLightComponent* Comp = It->GetLightComponent())
			{
				BoundSkyLight = Comp;
				if (Comp == PrevSkyLight.Get())
				{
					CachedBaseSkyLightIntensity = PrevBaseSkyLight;
					CachedBaseSkyLightColor = PrevBaseSkyLightColor;
				}
				else
				{
					CachedBaseSkyLightIntensity = Comp->Intensity;
					CachedBaseSkyLightColor = FLinearColor(Comp->GetLightColor());
				}
				break;
			}
		}

		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			{
				if (Comp->IsUsedAsAtmosphereSunLight() && Comp->GetAtmosphereSunLightIndex() == 0 && !BoundSunLight.IsValid())
				{
					BoundSunLight = Comp;
					CachedBaseSunIntensity = (Comp == PrevSunLight.Get()) ? PrevBaseSun : Comp->Intensity;
				}
				else if (Comp->GetAtmosphereSunLightIndex() == 1 && !BoundMoonLight.IsValid())
				{
					BoundMoonLight = Comp;
					CachedBaseMoonIntensity = (Comp == PrevMoonLight.Get()) ? PrevBaseMoon : Comp->Intensity;
				}
			}
		}

		for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
		{
			if (UVolumetricCloudComponent* Comp = It->FindComponentByClass<UVolumetricCloudComponent>())
			{
				DiscoveredCloudComponent = Comp;
				break;
			}
		}

		const bool bFoundAnyComponent = BoundSkyAtmosphere.IsValid()
			|| BoundHeightFog.IsValid()
			|| BoundSkyLight.IsValid()
			|| BoundSunLight.IsValid()
			|| BoundMoonLight.IsValid()
			|| IsValid(DiscoveredCloudComponent);

		if (!bFoundAnyComponent && World->IsGameWorld() && !World->HasBegunPlay())
		{
			bPendingRetryDiscovery = true;
		}
	}

	if (PrevCloudComponent.Get() != DiscoveredCloudComponent || !bDriveVolumetricCloudMID)
	{
		if (UVolumetricCloudComponent* PrevComp = PrevCloudComponent.Get())
		{
			if (PrevCloudComponent.Get() != DiscoveredCloudComponent && bHasSavedOriginalCloudVisibility)
			{
				if (PrevComp->GetVisibleFlag() != bSavedOriginalCloudVisibility)
				{
					PrevComp->SetVisibility(bSavedOriginalCloudVisibility);
				}
			}
			if (PrevCloudMID && PrevComp->GetMaterial() == PrevCloudMID && PrevOriginalCloudMaterial.IsValid())
			{
				PrevComp->SetMaterial(PrevOriginalCloudMaterial.Get());
			}
		}
		PrevCloudMID = nullptr;
		PrevOriginalCloudMaterial.Reset();
		if (PrevCloudComponent.Get() != DiscoveredCloudComponent)
		{
			bHasSavedOriginalCloudVisibility = false;
			bSavedOriginalCloudVisibility = true;
		}
	}

	CachedCloudComponent = DiscoveredCloudComponent;
	if (DiscoveredCloudComponent && !bHasSavedOriginalCloudVisibility)
	{
		bSavedOriginalCloudVisibility = DiscoveredCloudComponent->GetVisibleFlag();
		bHasSavedOriginalCloudVisibility = true;
	}
	CloudMID = PrevCloudMID;
	OriginalCloudMaterial = PrevOriginalCloudMaterial;

	if (bDriveVolumetricCloudMID && DiscoveredCloudComponent)
	{
		UMaterialInterface* CurrentMat = DiscoveredCloudComponent->GetMaterial();
		if (!CurrentMat)
		{
			CloudMID = nullptr;
			OriginalCloudMaterial.Reset();
		}
		else if (CurrentMat != CloudMID)
		{
			// Unwrap any existing MID (for example, when PIE duplicates an Editor world that already had a preview MID).
			// Unreal rejects a UMaterialInstanceDynamic as the Parent of another UMaterialInstanceDynamic.
			UMaterialInterface* SourceParent = CurrentMat;
			while (UMaterialInstanceDynamic* ExistingMID = Cast<UMaterialInstanceDynamic>(SourceParent))
			{
				SourceParent = ExistingMID->Parent;
			}

			if (!SourceParent)
			{
				CloudMID = nullptr;
				OriginalCloudMaterial.Reset();
			}
			else
			{
				OriginalCloudMaterial = SourceParent;
				CloudMID = UMaterialInstanceDynamic::Create(SourceParent, this);
				if (CloudMID)
				{
					DiscoveredCloudComponent->SetMaterial(CloudMID);
				}
			}
		}
	}

	if (PrevSkyBackdropComponent.Get() != DiscoveredSkyBackdropComponent)
	{
		if (UStaticMeshComponent* PrevBackdrop = PrevSkyBackdropComponent.Get())
		{
			if (bHasSavedOriginalBackdropVisibility && PrevBackdrop->GetVisibleFlag() != bSavedOriginalBackdropVisibility)
			{
				PrevBackdrop->SetVisibility(bSavedOriginalBackdropVisibility);
			}
			if (PrevSkyBackdropMID && PrevBackdrop->GetMaterial(0) == PrevSkyBackdropMID && PrevOriginalSkyBackdropMaterial.IsValid())
			{
				PrevBackdrop->SetMaterial(0, PrevOriginalSkyBackdropMaterial.Get());
			}
		}
		PrevSkyBackdropMID = nullptr;
		PrevOriginalSkyBackdropMaterial.Reset();
		CachedSkyBackdropTexturePath.Reset();
		CachedSkyBackdropTexture = nullptr;
		bHasSavedOriginalBackdropVisibility = false;
		bSavedOriginalBackdropVisibility = true;
	}

	CachedSkyBackdropComponent = DiscoveredSkyBackdropComponent;
	if (DiscoveredSkyBackdropComponent && !bHasSavedOriginalBackdropVisibility)
	{
		bSavedOriginalBackdropVisibility = DiscoveredSkyBackdropComponent->GetVisibleFlag();
		bHasSavedOriginalBackdropVisibility = true;
	}
	SkyBackdropMID = PrevSkyBackdropMID;
	OriginalSkyBackdropMaterial = PrevOriginalSkyBackdropMaterial;

	if (DiscoveredSkyBackdropComponent)
	{
		UMaterialInterface* CurrentBackdropMat = DiscoveredSkyBackdropComponent->GetMaterial(0);
		if (!CurrentBackdropMat)
		{
			SkyBackdropMID = nullptr;
			OriginalSkyBackdropMaterial.Reset();
			CachedSkyBackdropTexturePath.Reset();
			CachedSkyBackdropTexture = nullptr;
		}
		else if (CurrentBackdropMat != SkyBackdropMID)
		{
			UMaterialInterface* SourceParent = CurrentBackdropMat;
			while (UMaterialInstanceDynamic* ExistingMID = Cast<UMaterialInstanceDynamic>(SourceParent))
			{
				SourceParent = ExistingMID->Parent;
			}

			if (!SourceParent)
			{
				SkyBackdropMID = nullptr;
				OriginalSkyBackdropMaterial.Reset();
				CachedSkyBackdropTexturePath.Reset();
				CachedSkyBackdropTexture = nullptr;
			}
			else
			{
				OriginalSkyBackdropMaterial = SourceParent;
				SkyBackdropMID = UMaterialInstanceDynamic::Create(SourceParent, this);
				if (SkyBackdropMID)
				{
					DiscoveredSkyBackdropComponent->SetMaterial(0, SkyBackdropMID);
					CachedSkyBackdropTexturePath.Reset();
					CachedSkyBackdropTexture = nullptr;
				}
			}
		}
	}

	ApplyEffectiveCloudVisibility();
}

void UJWeatherSkyAtmosphereModule::SetLightningFlashBoost(float FlashBoost)
{
	PendingLightningFlashBoost = FMath::Max(0.0f, FlashBoost);
}

UMaterialParameterCollectionInstance* UJWeatherSkyAtmosphereModule::ResolveMPCInstance(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	const TSoftObjectPtr<UMaterialParameterCollection>& DesiredSoftMPC = !CloudMPC.IsNull()
		? CloudMPC
		: GetDefault<UJWeatherSettings>()->WeatherMPC;

	if (DesiredSoftMPC.IsNull())
	{
		CachedMPCAsset.Reset();
		FailedMPCPath.Reset();
		CachedMPCInstance.Reset();
		return nullptr;
	}

	const FSoftObjectPath DesiredPath = DesiredSoftMPC.ToSoftObjectPath();
	UMaterialParameterCollection* ResolvedAsset = CachedMPCAsset.Get();
	if (!ResolvedAsset || DesiredPath != FSoftObjectPath(ResolvedAsset))
	{
		if (FailedMPCPath == DesiredPath)
		{
			return nullptr;
		}

		ResolvedAsset = DesiredSoftMPC.LoadSynchronous();
		CachedMPCAsset = ResolvedAsset;
		CachedMPCInstance.Reset();
		if (ResolvedAsset)
		{
			FailedMPCPath.Reset();
		}
		else
		{
			FailedMPCPath = DesiredPath;
		}
	}

	if (!ResolvedAsset)
	{
		return nullptr;
	}

	UMaterialParameterCollectionInstance* Instance = CachedMPCInstance.Get();
	if (!Instance || Instance->GetCollection() != ResolvedAsset)
	{
		Instance = World->GetParameterCollectionInstance(ResolvedAsset);
		CachedMPCInstance = Instance;
	}

	return Instance;
}

void UJWeatherSkyAtmosphereModule::ApplyWeatherState_Implementation(const FJWeatherState& ResolvedState, float DeltaTime)
{
	const float FlashBoost = PendingLightningFlashBoost;
	PendingLightningFlashBoost = 0.0f;

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	if (!Subsystem)
	{
		return;
	}

	UObject* TimeProvider = Subsystem->GetTimeProvider();
	AJWeatherDefaultSkyRig* CurrentSkyRig = Cast<AJWeatherDefaultSkyRig>(TimeProvider);
	bool bNeedsRefresh = (CurrentSkyRig != BoundSkyRig.Get()) || (bDriveVolumetricCloudMID != bPrevDriveVolumetricCloudMID);

	if (!bNeedsRefresh && bDriveVolumetricCloudMID && CachedCloudComponent.IsValid())
	{
		UMaterialInterface* CurrentCloudMat = CachedCloudComponent->GetMaterial();
		if (CurrentCloudMat != CloudMID)
		{
			bNeedsRefresh = true;
		}
	}

	if (!bNeedsRefresh && CachedSkyBackdropComponent.IsValid())
	{
		UMaterialInterface* CurrentBackdropMat = CachedSkyBackdropComponent->GetMaterial(0);
		if (CurrentBackdropMat != SkyBackdropMID)
		{
			bNeedsRefresh = true;
		}
	}

	if (!bNeedsRefresh && bAutoDiscoverSceneComponents)
	{
		if (bPendingRetryDiscovery)
		{
			bNeedsRefresh = true;
		}
		else if (!BoundSkyAtmosphere.IsValid() && !CachedCloudComponent.IsValid())
		{
			RetryDiscoveryCooldown -= FMath::Max(0.0f, DeltaTime);
			if (RetryDiscoveryCooldown <= 0.0f)
			{
				RetryDiscoveryCooldown = 0.5f;
				bNeedsRefresh = true;
			}
		}
	}

	if (bNeedsRefresh)
	{
		RefreshSceneBindings();
		CurrentSkyRig = BoundSkyRig.Get();
	}

	const FJWeatherAtmosphereFragment* AtmoFrag = ResolvedState.FindFragment<FJWeatherAtmosphereFragment>();
	const FJWeatherFogFragment* FogFrag = ResolvedState.FindFragment<FJWeatherFogFragment>();
	const FJWeatherCloudFragment* CloudFrag = ResolvedState.FindFragment<FJWeatherCloudFragment>();
	const FJWeatherWindFragment* WindFrag = ResolvedState.FindFragment<FJWeatherWindFragment>();
	const FJWeatherLightningFragment* LightningFrag = ResolvedState.FindFragment<FJWeatherLightningFragment>();
	const FJWeatherStylizedFragment* StylizedFrag = ResolvedState.FindFragment<FJWeatherStylizedFragment>();

	// Show photorealistic sky backdrop dome (behind volumetric clouds) unless stylized anime sky takes over.
	if (CurrentSkyRig && CurrentSkyRig->SkyBackdropComponent)
	{
		const float StylizedBlend = StylizedFrag ? StylizedFrag->StylizedBlend : 0.0f;
		const bool bShowBackdrop = (StylizedBlend < 0.5f);
		if (CurrentSkyRig->SkyBackdropComponent->GetVisibleFlag() != bShowBackdrop)
		{
			CurrentSkyRig->SkyBackdropComponent->SetVisibility(bShowBackdrop);
		}
	}

	UpdateSkyBackdropTexture(StylizedFrag);

	const FLinearColor AtmosphereTint = AtmoFrag ? AtmoFrag->AtmosphereTint : FLinearColor::White;

	// Query celestial state from TimeProvider and SkyRig first so fog, skylight, moonlight, MPC, and clouds stay in sync.
	float SunElevationDegrees = 45.0f;
	float SunHorizonFactor = 1.0f;
	float MoonHorizonFactor = 0.0f;
	FVector SunDirection(0.0, 0.5, 0.866);
	FVector MoonDirection(0.0f, 0.0f, -1.0f);
	if (TimeProvider)
	{
#if WITH_EDITOR
		FEditorScriptExecutionGuard ScriptGuard;
#endif
		SunElevationDegrees = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(TimeProvider);
		SunHorizonFactor = AJWeatherDefaultSkyRig::ComputeTwilightFade(SunElevationDegrees);
		SunDirection = IJWeatherTimeProvider::Execute_GetSunDirection(TimeProvider).GetSafeNormal();
		MoonDirection = IJWeatherTimeProvider::Execute_GetMoonDirection(TimeProvider).GetSafeNormal();
		const float MoonElevationDegrees = FMath::RadiansToDegrees(
			FMath::Asin(FMath::Clamp(static_cast<float>(MoonDirection.Z), -1.0f, 1.0f)));
		MoonHorizonFactor = AJWeatherDefaultSkyRig::ComputeTwilightFade(MoonElevationDegrees);
	}

	const float NightFactor = AJWeatherDefaultSkyRig::ComputeNightFactor(SunElevationDegrees);
	const float MoonPhase = CurrentSkyRig ? CurrentSkyRig->GetEffectiveMoonPhase() : 1.0f;
	const float PhaseLighting = FMath::Pow(FMath::Clamp(MoonPhase, 0.0f, 1.0f), 1.35f);
	const FLinearColor MoonLightColor = CurrentSkyRig ? CurrentSkyRig->MoonLightColor : FLinearColor(0.58f, 0.72f, 1.0f, 1.0f);
	const float NightSkyLightMin = CurrentSkyRig ? FMath::Max(0.0f, CurrentSkyRig->NightSkyLightMinimumIntensity) : NightSkyLightMinimumFallback;

	// SkyAtmosphereComponent — UE 5.9 StateStream fast-path setters only.
	if (AtmoFrag)
	{
		if (USkyAtmosphereComponent* SkyAtmo = BoundSkyAtmosphere.Get())
		{
			SkyAtmo->SetRayleighScattering(
				CachedBaseRayleighScattering * FMath::Max(0.0f, AtmoFrag->RayleighScatteringMultiplier) * AtmosphereTint);
			SkyAtmo->SetMieScatteringScale(
				CachedBaseMieScatteringScale * FMath::Max(0.0f, AtmoFrag->MieScatteringMultiplier));
			SkyAtmo->SetAerialPespectiveViewDistanceScale(
				FMath::Max(0.0f, AtmoFrag->AerialPerspectiveDistanceScale));
		}
	}

	// ExponentialHeightFogComponent — UE 5.9 StateStream fast-path setters only.
	if (FogFrag)
	{
		if (UExponentialHeightFogComponent* Fog = BoundHeightFog.Get())
		{
			Fog->SetFogDensity(FMath::Max(0.0f, FogFrag->FogDensity));
			Fog->SetFogHeightFalloff(FMath::Max(0.0f, FogFrag->FogHeightFalloff));
			Fog->SetStartDistance(FMath::Max(0.0f, FogFrag->StartDistance));
			Fog->SetEndDistance(FMath::Max(0.0f, FogFrag->EndDistance));
			const FLinearColor DayFogColor = FogFrag->FogInscatteringColor * AtmosphereTint;
			const FLinearColor NightFogColor = FMath::Lerp(
				FLinearColor(0.002f, 0.004f, 0.010f, 1.0f),
				FLinearColor(0.018f, 0.028f, 0.055f, 1.0f),
				PhaseLighting);
			Fog->SetFogInscatteringColor(FMath::Lerp(DayFogColor, NightFogColor, NightFactor));
			Fog->SetVolumetricFogScatteringDistribution(
				FMath::Clamp(FogFrag->VolumetricFogScatteringDistribution, -0.9f, 0.9f));
			Fog->SetVolumetricFogExtinctionScale(FMath::Max(0.0f, FogFrag->VolumetricFogExtinctionScale));
		}
	}

	// SkyLightComponent — fast-path SetIntensity / SetLightColor only (NEVER call RecaptureSky()).
	if (USkyLightComponent* SkyLight = BoundSkyLight.Get())
	{
		const float SkyLightMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->SkyLightIntensityMultiplier) : 1.0f;
		const float DayTargetSkyLight = FMath::Max(0.0f, CachedBaseSkyLightIntensity * SkyLightMult);
		const float NightTargetSkyLight = FMath::Lerp(0.015f, FMath::Max(0.26f, NightSkyLightMin * 4.0f), PhaseLighting);
		const float TargetSkyLightIntensity = FMath::Max(
			0.0f,
			FMath::Lerp(DayTargetSkyLight, NightTargetSkyLight, NightFactor) + FlashBoost);
		SkyLight->SetIntensity(TargetSkyLightIntensity);

		const FLinearColor NightSkyLightTint(0.28f, 0.38f, 0.68f, 1.0f);
		SkyLight->SetLightColor(FMath::Lerp(AtmosphereTint, NightSkyLightTint * AtmosphereTint, NightFactor));
	}

	// Directional lights (Sun/Moon) — fast-path SetIntensity / SetLightColor + guarded light shaft updates.
	const float BaseSun = CurrentSkyRig ? CurrentSkyRig->BaseSunIntensity : CachedBaseSunIntensity;
	const float BaseMoon = CurrentSkyRig ? CurrentSkyRig->BaseMoonIntensity : CachedBaseMoonIntensity;

	if (UDirectionalLightComponent* SunLight = BoundSunLight.Get())
	{
		const float SunMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->SunIntensityMultiplier) : 1.0f;
		const float TargetSunIntensity = (SunElevationDegrees <= -4.0f)
			? 0.0f
			: FMath::Max(0.0f, BaseSun * SunMult * SunHorizonFactor + FlashBoost);
		SunLight->SetIntensity(TargetSunIntensity);
		SunLight->SetLightColor(AtmosphereTint, true);

		const bool bEnableShafts = AtmoFrag ? AtmoFrag->bEnableLightShafts : true;
		const float TargetBloomScale = AtmoFrag ? FMath::Clamp(AtmoFrag->LightShaftBloomScale, 0.0f, 2.0f) : 0.35f;
		if (static_cast<bool>(SunLight->bEnableLightShaftBloom) != bEnableShafts)
		{
			SunLight->SetEnableLightShaftBloom(bEnableShafts);
		}
		if (static_cast<bool>(SunLight->bEnableLightShaftOcclusion) != bEnableShafts)
		{
			SunLight->SetEnableLightShaftOcclusion(bEnableShafts);
		}
		if (FMath::Abs(SunLight->BloomScale - TargetBloomScale) > 0.01f)
		{
			SunLight->SetBloomScale(TargetBloomScale);
		}

		const float SunSize = AtmoFrag ? FMath::Clamp(AtmoFrag->SunSize, 0.2f, 5.0f) : 1.0f;
		const float DesiredSunAngle = FMath::Clamp(0.5357f * FMath::Pow(SunSize, 1.45f), 0.15f, 10.0f);
		if (FMath::Abs(SunLight->LightSourceAngle - DesiredSunAngle) > 0.02f)
		{
			SunLight->SetLightSourceAngle(DesiredSunAngle);
		}
	}

	if (UDirectionalLightComponent* MoonLight = BoundMoonLight.Get())
	{
		const float MoonMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->MoonIntensityMultiplier) : 1.0f;
		const float TargetMoonIntensity = FMath::Max(0.0f, BaseMoon * MoonMult * MoonHorizonFactor * PhaseLighting);
		MoonLight->SetIntensity(TargetMoonIntensity);
		MoonLight->SetLightColor(MoonLightColor * AtmosphereTint, true);

		const float MoonSize = AtmoFrag ? FMath::Clamp(AtmoFrag->MoonSize, 0.2f, 5.0f) : 1.0f;
		const float DesiredMoonAngle = FMath::Clamp(0.518f * FMath::Pow(MoonSize, 1.5f), 0.15f, 8.0f);
		if (FMath::Abs(MoonLight->LightSourceAngle - DesiredMoonAngle) > 0.02f)
		{
			MoonLight->SetLightSourceAngle(DesiredMoonAngle);
		}
	}

	// Volumetric clouds & atmosphere tint — per-world MPC fast path (NEVER call UVolumetricCloudComponent setters per tick).
	if (UMaterialParameterCollectionInstance* MPCInstance = ResolveMPCInstance(Subsystem->GetWorld()))
	{
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_AtmosphereTint, AtmosphereTint);
		MPCInstance->SetVectorParameterValue(
			FJWeatherMPCParams::JW_SunDirection,
			FLinearColor(static_cast<float>(SunDirection.X), static_cast<float>(SunDirection.Y), static_cast<float>(SunDirection.Z), 0.0f));
		MPCInstance->SetScalarParameterValue(
			FJWeatherMPCParams::JW_SunSize,
			AtmoFrag ? FMath::Clamp(AtmoFrag->SunSize, 0.2f, 5.0f) : 1.0f);
		MPCInstance->SetScalarParameterValue(
			FJWeatherMPCParams::JW_MoonSize,
			AtmoFrag ? FMath::Clamp(AtmoFrag->MoonSize, 0.2f, 5.0f) : 1.0f);
		MPCInstance->SetVectorParameterValue(
			FJWeatherMPCParams::JW_MoonDirection,
			FLinearColor(static_cast<float>(MoonDirection.X), static_cast<float>(MoonDirection.Y), static_cast<float>(MoonDirection.Z), 0.0f));
		MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_MoonColor, MoonLightColor);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_MoonPhase, MoonPhase);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_NightFactor, NightFactor);
		MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudWindDrift, Subsystem->GetAccumulatedCloudWindDrift());

		if (FlashBoost > 0.0f)
		{
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_LightningFlash, FlashBoost);
			MPCInstance->SetVectorParameterValue(
				FJWeatherMPCParams::JW_LightningColor,
				LightningFrag ? LightningFrag->FlashColor : FLinearColor(0.85f, 0.92f, 1.0f, 1.0f));
		}

		if (CloudFrag)
		{
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudCoverage, FMath::Clamp(CloudFrag->Coverage, 0.0f, 1.0f));
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudDensity, FMath::Clamp(CloudFrag->Density, 0.0f, 1.0f));
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudAltitudeKm, FMath::Max(0.0f, CloudFrag->AltitudeKm));
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLayerHeightKm, FMath::Max(0.0f, CloudFrag->LayerHeightKm));
			MPCInstance->SetScalarParameterValue(FJWeatherMPCParams::JW_CloudLightAttenuation, FMath::Clamp(CloudFrag->LightAttenuation, 0.0f, 1.0f));
			MPCInstance->SetVectorParameterValue(FJWeatherMPCParams::JW_CloudTint, CloudFrag->CloudTint);
		}
	}

	// Volumetric clouds — single authoritative visibility control (combines opacity & stylized requests).
	const float VolumetricOpacity = CloudFrag ? FMath::Clamp(CloudFrag->VolumetricCloudOpacity, 0.0f, 1.0f) : 1.0f;
	const bool bHideCloudForOpacity = CloudFrag && (VolumetricOpacity <= 0.02f);
	bCloudHiddenByOpacity = bHideCloudForOpacity;
	ApplyEffectiveCloudVisibility();

	if (bDriveVolumetricCloudMID && IsValid(CloudMID))
	{
		if (CloudFrag)
		{
			const float StormFactor = FMath::Clamp(CloudFrag->LightAttenuation, 0.0f, 1.0f);
			const float VariationSeed = FMath::Clamp(CloudFrag->CloudVariationSeed, 0.0f, 100.0f);
			const float ShapeWarp = FMath::Clamp(CloudFrag->CloudShapeWarp, 0.0f, 1.0f);
			const float AnvilW = FMath::Clamp(CloudFrag->AnvilStormWeight, 0.0f, 1.0f);
			const float LenticularW = FMath::Clamp(CloudFrag->LenticularWeight, 0.0f, 1.0f);

			if (!CloudCoverageParamName.IsNone())
			{
				const float BaseMappedCoverage = FMath::Lerp(CoverageOutputMin, CoverageOutputMax, FMath::Clamp(CloudFrag->Coverage, 0.0f, 1.0f));
				const float MappedCoverage = FMath::Clamp(BaseMappedCoverage + StormFactor * 0.14f, CoverageOutputMin, 0.38f);
				CloudMID->SetScalarParameterValue(CloudCoverageParamName, MappedCoverage);
			}
			if (!CloudDensityParamName.IsNone())
			{
				const float BaseMappedDensity = FMath::Lerp(DensityOutputMin, DensityOutputMax, FMath::Clamp(CloudFrag->Density, 0.0f, 1.0f));
				const float MappedDensity = bHideCloudForOpacity
					? 0.0f
					: BaseMappedDensity * (1.0f + StormFactor * 0.65f) * VolumetricOpacity;
				CloudMID->SetScalarParameterValue(CloudDensityParamName, MappedDensity);
			}
			if (!StormCloudsParamName.IsNone())
			{
				CloudMID->SetScalarParameterValue(StormCloudsParamName, StormFactor * 0.60f);
			}
			const float NightCloudVis = FMath::Clamp(CloudFrag->NightCloudVisibility, 0.0f, 2.0f);
			if (!CloudAlbedoParamName.IsNone())
			{
				const FLinearColor DayStormSlate(0.32f, 0.36f, 0.44f, 1.0f);
				const FLinearColor DayCloudAlbedo = FMath::Lerp(CloudFrag->CloudTint, DayStormSlate, StormFactor * 0.72f);
				const float MoonCloudScale = FMath::Lerp(0.10f, 1.15f, PhaseLighting) * NightCloudVis;
				const FLinearColor NightTintMix = FMath::Lerp(FLinearColor::White, CloudFrag->CloudTint, 0.45f);
				const float NightStormDim = FMath::Lerp(1.0f, 0.55f, StormFactor);
				const FLinearColor NightCloudAlbedo(
					0.38f * MoonCloudScale * NightTintMix.R * NightStormDim,
					0.46f * MoonCloudScale * NightTintMix.G * NightStormDim,
					0.72f * MoonCloudScale * NightTintMix.B * NightStormDim,
					1.0f);
				FLinearColor CloudAlbedo = FMath::Lerp(DayCloudAlbedo, NightCloudAlbedo, NightFactor);
				CloudAlbedo.A = 0.5f;
				CloudMID->SetVectorParameterValue(CloudAlbedoParamName, CloudAlbedo);
			}
			if (!StormAlbedoParamName.IsNone())
			{
				const FLinearColor DayStormAlbedo(0.24f, 0.28f, 0.36f, 0.45f);
				const float NightStormBoost = FMath::Lerp(0.30f, 1.0f, PhaseLighting) * NightCloudVis;
				const FLinearColor NightStormAlbedo(0.24f * NightStormBoost, 0.28f * NightStormBoost, 0.42f * NightStormBoost, 0.45f);
				const FLinearColor StormAlbedo = FMath::Lerp(DayStormAlbedo, NightStormAlbedo, NightFactor);
				CloudMID->SetVectorParameterValue(StormAlbedoParamName, StormAlbedo);
			}
			if (!MultiscatterParamName.IsNone())
			{
				const FLinearColor DayMultiscatter(0.5f, 0.5f, 0.25f, 1.0f);
				const FLinearColor NightMultiscatter(0.75f, 0.45f, 0.25f, 1.0f);
				CloudMID->SetVectorParameterValue(
					MultiscatterParamName,
					FMath::Lerp(DayMultiscatter, NightMultiscatter, NightFactor));
			}

			// Simultaneous multi-cloud type blending on m_SimpleVolumetricCloud_Inst
			const float CumulusW = FMath::Clamp(CloudFrag->CumulusWeight, 0.0f, 1.0f);
			const float ToweringW = FMath::Clamp(CloudFrag->ToweringWeight, 0.0f, 1.0f);
			const float MackerelW = FMath::Clamp(CloudFrag->MackerelWeight, 0.0f, 1.0f);
			const float StratusW = FMath::Clamp(CloudFrag->StratusWeight, 0.0f, 1.0f);
			const float CirrusW = FMath::Clamp(CloudFrag->CirrusCoverage, 0.0f, 1.0f);

			const float EffectiveToweringW = FMath::Clamp(ToweringW + AnvilW * 0.65f, 0.0f, 1.5f);
			const FLinearColor CloudTypeVec(
				FMath::Max(0.05f, CumulusW * (1.0f - LenticularW * 0.30f)),
				FMath::Max(0.05f, EffectiveToweringW),
				FMath::Max(0.05f, MackerelW + CirrusW * 0.5f + LenticularW * 0.45f),
				FMath::Lerp(1.2f, 3.6f, FMath::Clamp(ToweringW * 0.7f + AnvilW * 0.8f, 0.0f, 1.0f)));

			const FLinearColor CloudTypeMaskVec(
				CumulusW,
				ToweringW,
				MackerelW,
				FMath::Max(0.35f, 1.0f - StratusW * 0.5f));

			const float WeightSum = CumulusW + ToweringW + MackerelW + StratusW + CirrusW * 0.5f;
			float BaseGlobalScale = 256.0f;
			if (WeightSum > KINDA_SMALL_NUMBER)
			{
				BaseGlobalScale = (CumulusW * 256.0f + ToweringW * 200.0f + MackerelW * 140.0f + StratusW * 300.0f + CirrusW * 0.5f * 340.0f) / WeightSum;
			}
			const float ScaleMult = FMath::Max(0.25f, CloudFrag->CloudScaleMultiplier);
			if (!CloudTypeParamName.IsNone())
			{
				CloudMID->SetVectorParameterValue(CloudTypeParamName, CloudTypeVec);
			}
			if (!CloudTypeMaskParamName.IsNone())
			{
				CloudMID->SetVectorParameterValue(CloudTypeMaskParamName, CloudTypeMaskVec);
			}
			if (!CloudGlobalScaleParamName.IsNone())
			{
				CloudMID->SetScalarParameterValue(CloudGlobalScaleParamName, BaseGlobalScale / ScaleMult);
			}
			if (!GlobalTexturePlacementParamName.IsNone())
			{
				CloudMID->SetVectorParameterValue(
					GlobalTexturePlacementParamName,
					FLinearColor(
						VariationSeed * 0.137f,
						VariationSeed * 0.293f,
						FMath::Fmod(VariationSeed * 37.0f, 360.0f),
						0.0f));
			}
			if (!NoiseStrengthParamName.IsNone())
			{
				const float WarpScale = FMath::Lerp(0.35f, 1.25f, ShapeWarp);
				const float LenticularSmooth = FMath::Lerp(1.0f, 0.45f, LenticularW);
				const float BillowStrength = WarpScale * LenticularSmooth;
				CloudMID->SetVectorParameterValue(
					NoiseStrengthParamName,
					FLinearColor(
						BillowStrength * (0.75f + AnvilW * 0.35f),
						BillowStrength * 0.60f,
						BillowStrength * (0.45f + ShapeWarp * 0.30f),
						0.0f));
			}
			if (!NoiseBiasParamName.IsNone())
			{
				const float BaseBias = FMath::Lerp(-0.08f, 0.08f, ShapeWarp);
				const float LenticularShift = LenticularW * 0.22f;
				const float AnvilContrast = AnvilW * 0.12f;
				CloudMID->SetVectorParameterValue(
					NoiseBiasParamName,
					FLinearColor(
						BaseBias + LenticularShift - AnvilContrast,
						LenticularShift * 0.85f,
						FMath::Clamp(0.10f + AnvilW * 0.25f - LenticularW * 0.18f, -0.25f, 0.5f),
						0.0f));
			}

			if (!WindControlsParamName.IsNone())
			{
				if (WindFrag)
				{
					const FVector WindDir = WindFrag->GetWindDirectionVector();
					const float Drift = FMath::Max(0.0f, CloudFrag->WindDriftSpeed);
					CloudMID->SetVectorParameterValue(
						WindControlsParamName,
						FLinearColor(static_cast<float>(WindDir.X) * Drift, static_cast<float>(WindDir.Y) * Drift, 0.5f, 0.333f));
				}
				else
				{
					CloudMID->SetVectorParameterValue(WindControlsParamName, FLinearColor(0.0f, 0.0f, 0.5f, 0.333f));
				}
			}
		}
		else
		{
			if (!CloudCoverageParamName.IsNone())
			{
				CloudMID->SetScalarParameterValue(CloudCoverageParamName, CoverageOutputMin);
			}
			if (!CloudDensityParamName.IsNone())
			{
				CloudMID->SetScalarParameterValue(CloudDensityParamName, 0.0f);
			}
			if (!StormCloudsParamName.IsNone())
			{
				CloudMID->SetScalarParameterValue(StormCloudsParamName, 0.0f);
			}
			if (!WindControlsParamName.IsNone())
			{
				CloudMID->SetVectorParameterValue(WindControlsParamName, FLinearColor(0.0f, 0.0f, 0.5f, 0.333f));
			}
		}

		if (!LightningColorParamName.IsNone())
		{
			const FLinearColor BaseLightningColor = LightningFrag
				? LightningFrag->FlashColor
				: FLinearColor(2.0f, 1.8f, 2.0f, 10.0f);
			const float LightningScale = 1.0f + FlashBoost * 2.0f;
			CloudMID->SetVectorParameterValue(LightningColorParamName, BaseLightningColor * LightningScale);
		}
		if (!LightningAnimParamName.IsNone())
		{
			CloudMID->SetVectorParameterValue(LightningAnimParamName, FLinearColor(0.0f, 0.1f, FMath::Clamp(FlashBoost, 0.0f, 1.0f), 1.0f));
		}
	}
}
