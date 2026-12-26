// Copyright JWeather. All Rights Reserved.

#include "Modules/JWeatherSkyAtmosphereModule.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Data/JWeatherFragment.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Subsystem/JWeatherSettings.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Script.h"

namespace JWeatherSkyMPCParams
{
	static const FName CloudCoverage(TEXT("JW_CloudCoverage"));
	static const FName CloudDensity(TEXT("JW_CloudDensity"));
	static const FName CloudAltitudeKm(TEXT("JW_CloudAltitudeKm"));
	static const FName CloudLayerHeightKm(TEXT("JW_CloudLayerHeightKm"));
	static const FName CloudWindDrift(TEXT("JW_CloudWindDrift"));
	static const FName CloudLightAttenuation(TEXT("JW_CloudLightAttenuation"));
	static const FName CloudTint(TEXT("JW_CloudTint"));
	static const FName AtmosphereTint(TEXT("JW_AtmosphereTint"));
}

UJWeatherSkyAtmosphereModule::UJWeatherSkyAtmosphereModule()
{
	ExecutionPriority = 10;
}

void UJWeatherSkyAtmosphereModule::InitializeModule_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeModule_Implementation(InSubsystem);

	PendingLightningFlashBoost = 0.0f;
	AccumulatedCloudWindDrift = 0.0f;
	CachedMPCAsset.Reset();
	CachedMPCInstance.Reset();

	RefreshSceneBindings();
}

void UJWeatherSkyAtmosphereModule::DeinitializeModule_Implementation()
{
	ResetBindings();
	CachedMPCAsset.Reset();
	CachedMPCInstance.Reset();
	PendingLightningFlashBoost = 0.0f;
	AccumulatedCloudWindDrift = 0.0f;
	bPendingRetryDiscovery = false;

	Super::DeinitializeModule_Implementation();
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
}

void UJWeatherSkyAtmosphereModule::RefreshSceneBindings()
{
	ResetBindings();
	bPendingRetryDiscovery = false;

	UJWeatherWorldSubsystem* Subsystem = GetWeatherSubsystem();
	if (!Subsystem)
	{
		return;
	}

	if (AJWeatherDefaultSkyRig* SkyRig = Cast<AJWeatherDefaultSkyRig>(Subsystem->GetTimeProvider()))
	{
		BoundSkyRig = SkyRig;
		BoundSkyAtmosphere = SkyRig->SkyAtmosphereComponent;
		BoundHeightFog = SkyRig->ExponentialHeightFogComponent;
		BoundSkyLight = SkyRig->SkyLightComponent;
		BoundSunLight = SkyRig->SunLightComponent;
		BoundMoonLight = SkyRig->MoonLightComponent;

		CachedBaseSunIntensity = SkyRig->BaseSunIntensity;
		CachedBaseMoonIntensity = SkyRig->BaseMoonIntensity;

		if (const USkyLightComponent* SkyLight = BoundSkyLight.Get())
		{
			CachedBaseSkyLightIntensity = SkyLight->Intensity;
		}
		if (const USkyAtmosphereComponent* SkyAtmo = BoundSkyAtmosphere.Get())
		{
			CachedBaseRayleighScattering = SkyAtmo->RayleighScattering;
			CachedBaseMieScatteringScale = SkyAtmo->MieScatteringScale;
		}
		return;
	}

	UWorld* World = Subsystem->GetWorld();
	if (!bAutoDiscoverSceneComponents || !World)
	{
		return;
	}

	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		if (USkyAtmosphereComponent* Comp = It->GetComponent())
		{
			BoundSkyAtmosphere = Comp;
			CachedBaseRayleighScattering = Comp->RayleighScattering;
			CachedBaseMieScatteringScale = Comp->MieScatteringScale;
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
			CachedBaseSkyLightIntensity = Comp->Intensity;
			break;
		}
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
		{
			if (!Comp->IsUsedAsAtmosphereSunLight())
			{
				continue;
			}

			if (Comp->GetAtmosphereSunLightIndex() == 0 && !BoundSunLight.IsValid())
			{
				BoundSunLight = Comp;
				CachedBaseSunIntensity = Comp->Intensity;
			}
			else if (Comp->GetAtmosphereSunLightIndex() == 1 && !BoundMoonLight.IsValid())
			{
				BoundMoonLight = Comp;
				CachedBaseMoonIntensity = Comp->Intensity;
			}
		}
	}

	const bool bFoundAnyComponent = BoundSkyAtmosphere.IsValid()
		|| BoundHeightFog.IsValid()
		|| BoundSkyLight.IsValid()
		|| BoundSunLight.IsValid()
		|| BoundMoonLight.IsValid();

	if (!bFoundAnyComponent && World->IsGameWorld() && !World->HasBegunPlay())
	{
		bPendingRetryDiscovery = true;
	}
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
		CachedMPCInstance.Reset();
		return nullptr;
	}

	UMaterialParameterCollection* ResolvedAsset = CachedMPCAsset.Get();
	if (!ResolvedAsset || DesiredSoftMPC.ToSoftObjectPath() != FSoftObjectPath(ResolvedAsset))
	{
		ResolvedAsset = DesiredSoftMPC.LoadSynchronous();
		CachedMPCAsset = ResolvedAsset;
		CachedMPCInstance.Reset();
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
	if (CurrentSkyRig != BoundSkyRig.Get() || (bPendingRetryDiscovery && bAutoDiscoverSceneComponents))
	{
		RefreshSceneBindings();
		CurrentSkyRig = BoundSkyRig.Get();
	}

	const FJWeatherAtmosphereFragment* AtmoFrag = ResolvedState.FindFragment<FJWeatherAtmosphereFragment>();
	const FJWeatherFogFragment* FogFrag = ResolvedState.FindFragment<FJWeatherFogFragment>();
	const FJWeatherCloudFragment* CloudFrag = ResolvedState.FindFragment<FJWeatherCloudFragment>();

	const FLinearColor AtmosphereTint = AtmoFrag ? AtmoFrag->AtmosphereTint : FLinearColor::White;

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
			Fog->SetFogInscatteringColor(FogFrag->FogInscatteringColor * AtmosphereTint);
			Fog->SetVolumetricFogScatteringDistribution(
				FMath::Clamp(FogFrag->VolumetricFogScatteringDistribution, -0.9f, 0.9f));
			Fog->SetVolumetricFogExtinctionScale(FMath::Max(0.0f, FogFrag->VolumetricFogExtinctionScale));
		}
	}

	// SkyLightComponent — fast-path SetIntensity / SetLightColor only (NEVER call RecaptureSky()).
	if (USkyLightComponent* SkyLight = BoundSkyLight.Get())
	{
		const float SkyLightMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->SkyLightIntensityMultiplier) : 1.0f;
		const float TargetSkyLightIntensity = FMath::Max(0.0f, CachedBaseSkyLightIntensity * SkyLightMult + FlashBoost);
		SkyLight->SetIntensity(TargetSkyLightIntensity);
		SkyLight->SetLightColor(AtmosphereTint);
	}

	// Directional lights (Sun/Moon) — fast-path SetIntensity / SetLightColor only (no shadow-dirtying setters).
	float SunHorizonFactor = 1.0f;
	float MoonHorizonFactor = 1.0f;
	if (TimeProvider)
	{
#if WITH_EDITOR
		FEditorScriptExecutionGuard ScriptGuard;
#endif
		const float SunElevationDegrees = IJWeatherTimeProvider::Execute_GetSunElevationDegrees(TimeProvider);
		SunHorizonFactor = AJWeatherDefaultSkyRig::ComputeTwilightFade(SunElevationDegrees);
		MoonHorizonFactor = AJWeatherDefaultSkyRig::ComputeTwilightFade(-SunElevationDegrees);
	}

	const float BaseSun = CurrentSkyRig ? CurrentSkyRig->BaseSunIntensity : CachedBaseSunIntensity;
	const float BaseMoon = CurrentSkyRig ? CurrentSkyRig->BaseMoonIntensity : CachedBaseMoonIntensity;

	if (UDirectionalLightComponent* SunLight = BoundSunLight.Get())
	{
		const float SunMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->SunIntensityMultiplier) : 1.0f;
		const float TargetSunIntensity = FMath::Max(0.0f, BaseSun * SunMult * SunHorizonFactor + FlashBoost);
		SunLight->SetIntensity(TargetSunIntensity);
		SunLight->SetLightColor(AtmosphereTint, true);
	}

	if (UDirectionalLightComponent* MoonLight = BoundMoonLight.Get())
	{
		const float MoonMult = AtmoFrag ? FMath::Max(0.0f, AtmoFrag->MoonIntensityMultiplier) : 1.0f;
		const float TargetMoonIntensity = FMath::Max(0.0f, BaseMoon * MoonMult * MoonHorizonFactor);
		MoonLight->SetIntensity(TargetMoonIntensity);
		MoonLight->SetLightColor(AtmosphereTint, true);
	}

	// Volumetric clouds & atmosphere tint — per-world MPC fast path (NEVER call UVolumetricCloudComponent setters per tick).
	if (UMaterialParameterCollectionInstance* MPCInstance = ResolveMPCInstance(Subsystem->GetWorld()))
	{
		MPCInstance->SetVectorParameterValue(JWeatherSkyMPCParams::AtmosphereTint, AtmosphereTint);

		if (CloudFrag)
		{
			AccumulatedCloudWindDrift += CloudFrag->WindDriftSpeed * FMath::Max(0.0f, DeltaTime);

			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudCoverage, FMath::Clamp(CloudFrag->Coverage, 0.0f, 1.0f));
			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudDensity, FMath::Clamp(CloudFrag->Density, 0.0f, 1.0f));
			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudAltitudeKm, FMath::Max(0.0f, CloudFrag->AltitudeKm));
			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudLayerHeightKm, FMath::Max(0.0f, CloudFrag->LayerHeightKm));
			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudWindDrift, AccumulatedCloudWindDrift);
			MPCInstance->SetScalarParameterValue(JWeatherSkyMPCParams::CloudLightAttenuation, FMath::Clamp(CloudFrag->LightAttenuation, 0.0f, 1.0f));
			MPCInstance->SetVectorParameterValue(JWeatherSkyMPCParams::CloudTint, CloudFrag->CloudTint);
		}
	}
}
