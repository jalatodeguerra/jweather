// Copyright JWeather. All Rights Reserved.

#include "Occlusion/JWeatherOcclusionComponent.h"
#include "CollisionQueryParams.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/HitResult.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialParameterCollection.h"
#include "Spatial/JWeatherExclusionVolume.h"
#include "JWeatherLog.h"

UJWeatherOcclusionComponent::UJWeatherOcclusionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UJWeatherOcclusionComponent::InitializeOcclusionCapture()
{
	if (!bEnableGpuDepthCapture)
	{
		return;
	}

	const int32 ClampedResolution = FMath::Clamp(CaptureResolution, 64, 2048);

	if (OcclusionRenderTarget == nullptr)
	{
		OcclusionRenderTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("JWeatherOcclusionRT"), RF_Transient);
	}

	if (OcclusionRenderTarget != nullptr)
	{
		OcclusionRenderTarget->bForceLinearGamma = true;
		OcclusionRenderTarget->AddressX = TA_Clamp;
		OcclusionRenderTarget->AddressY = TA_Clamp;
		OcclusionRenderTarget->InitCustomFormat(
			static_cast<uint32>(ClampedResolution),
			static_cast<uint32>(ClampedResolution),
			PF_R32_FLOAT,
			true);
	}

	AActor* Owner = GetOwner();
	if (Owner == nullptr)
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherOcclusionComponent::InitializeOcclusionCapture called without a valid owner."));
		return;
	}

	if (CaptureComponent == nullptr)
	{
		CaptureComponent = NewObject<USceneCaptureComponent2D>(Owner, TEXT("JWeatherOcclusionCapture"), RF_Transient);
	}

	if (CaptureComponent == nullptr)
	{
		return;
	}

	if (USceneComponent* RootComp = Owner->GetRootComponent())
	{
		if (CaptureComponent->GetAttachParent() != RootComp)
		{
			CaptureComponent->SetupAttachment(RootComp);
		}
	}

	CaptureComponent->SetUsingAbsoluteLocation(true);
	CaptureComponent->SetUsingAbsoluteRotation(true);
	CaptureComponent->SetWorldRotation(FRotator(-90.0f, 0.0f, 0.0f));

	CaptureComponent->ProjectionType = ECameraProjectionMode::Orthographic;
	CaptureComponent->OrthoWidth = CaptureOrthoWidth;
	CaptureComponent->CaptureSource = ESceneCaptureSource::SCS_SceneDepth;
	CaptureComponent->bCaptureEveryFrame = false;
	CaptureComponent->bCaptureOnMovement = false;
	CaptureComponent->bExcludeFromSceneTextureExtents = true;
	CaptureComponent->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_RenderScenePrimitives;
	CaptureComponent->TextureTarget = OcclusionRenderTarget;

	// Use exact UE 5.9 show flag names verified in ShowFlagsValues.inl (note: "Cloud" is singular).
	static const TCHAR* const DisabledShowFlags[] = {
		TEXT("Atmosphere"),
		TEXT("Fog"),
		TEXT("Cloud"),
		TEXT("VolumetricFog"),
		TEXT("DynamicShadows"),
		TEXT("PostProcessing"),
		TEXT("Translucency"),
		TEXT("Particles"),
		TEXT("Bloom"),
		TEXT("EyeAdaptation"),
		TEXT("MotionBlur"),
		TEXT("AntiAliasing"),
		TEXT("SkyLighting")
	};

	TArray<FEngineShowFlagsSetting> ShowFlagSettings;
	ShowFlagSettings.Reserve(UE_ARRAY_COUNT(DisabledShowFlags));
	for (const TCHAR* FlagName : DisabledShowFlags)
	{
		FEngineShowFlagsSetting Setting;
		Setting.ShowFlagName = FlagName;
		Setting.Enabled = false;
		ShowFlagSettings.Add(MoveTemp(Setting));
	}
	CaptureComponent->SetShowFlagSettings(ShowFlagSettings);

	if (!TargetMPC.IsNull())
	{
		if (UMaterialParameterCollection* LoadedMPC = TargetMPC.LoadSynchronous())
		{
			CaptureComponent->CollectionTransform = LoadedMPC;
			CaptureComponent->CollectionTransformWorldToLocal = CollectionTransformWorldToLocalName;
			CaptureComponent->CollectionTransformProjection = CollectionTransformProjectionName;
		}
	}

	SyncHiddenActors();

	if (Owner->GetWorld() != nullptr && !CaptureComponent->IsRegistered())
	{
		CaptureComponent->RegisterComponent();
	}

	bHasCapturedOnce = false;
	bDirtyCapture = true;
}

void UJWeatherOcclusionComponent::UpdateFocusLocation(const FVector& FocusLocation)
{
	if (!bEnableGpuDepthCapture || CaptureComponent == nullptr)
	{
		return;
	}

	const int32 ClampedResolution = FMath::Max(1, CaptureResolution);
	const double TexelSize = static_cast<double>(CaptureOrthoWidth) / static_cast<double>(ClampedResolution);

	const double SnappedX = FMath::GridSnap(FocusLocation.X, TexelSize);
	const double SnappedY = FMath::GridSnap(FocusLocation.Y, TexelSize);
	const FVector SnappedOrigin(SnappedX, SnappedY, FocusLocation.Z + static_cast<double>(CaptureHeightOffset));

	const bool bLocationChanged = !bHasCapturedOnce || !SnappedOrigin.Equals(LastSnappedCaptureOrigin, KINDA_SMALL_NUMBER);
	if (!bLocationChanged && !bDirtyCapture)
	{
		return;
	}

	LastSnappedCaptureOrigin = SnappedOrigin;
	bHasCapturedOnce = true;
	bDirtyCapture = false;

	SyncHiddenActors();
	CaptureComponent->OrthoWidth = CaptureOrthoWidth;
	CaptureComponent->SetWorldLocationAndRotation(LastSnappedCaptureOrigin, FRotator(-90.0f, 0.0f, 0.0f));
	CaptureComponent->CaptureSceneDeferred();
}

void UJWeatherOcclusionComponent::AddIgnoredActor(AActor* Actor)
{
	if (!IsValid(Actor))
	{
		return;
	}

	IgnoredActors.AddUnique(Actor);
	SyncHiddenActors();
}

void UJWeatherOcclusionComponent::RemoveIgnoredActor(AActor* Actor)
{
	if (Actor == nullptr)
	{
		return;
	}

	IgnoredActors.RemoveAll([Actor](const TWeakObjectPtr<AActor>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == Actor;
	});
	SyncHiddenActors();
}

void UJWeatherOcclusionComponent::ForceRecapture()
{
	bDirtyCapture = true;

	if (bEnableGpuDepthCapture && CaptureComponent != nullptr && CaptureComponent->IsRegistered())
	{
		bDirtyCapture = false;
		SyncHiddenActors();
		CaptureComponent->CaptureSceneDeferred();
	}
}

UTextureRenderTarget2D* UJWeatherOcclusionComponent::GetOcclusionRenderTarget() const
{
	return OcclusionRenderTarget;
}

FVector UJWeatherOcclusionComponent::GetLastSnappedCaptureOrigin() const
{
	return LastSnappedCaptureOrigin;
}

float UJWeatherOcclusionComponent::ComputeCpuShelterFactor(
	const FVector& Location,
	const TArray<TWeakObjectPtr<AJWeatherExclusionVolume>>& ExclusionVolumes) const
{
	float Shelter = 0.0f;

	for (const TWeakObjectPtr<AJWeatherExclusionVolume>& ExclusionVolume : ExclusionVolumes)
	{
		if (const AJWeatherExclusionVolume* Volume = ExclusionVolume.Get())
		{
			Shelter = FMath::Max(Shelter, Volume->ComputeShelterFactorAtLocation(Location));
			if (Shelter >= 1.0f)
			{
				return 1.0f;
			}
		}
	}

	if (UpwardTraceDistance > 0.0f)
	{
		if (const UWorld* World = GetWorld())
		{
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(JWeatherShelterTrace), false);
			if (const AActor* Owner = GetOwner())
			{
				QueryParams.AddIgnoredActor(Owner);
			}

			for (const TWeakObjectPtr<AActor>& IgnoredActor : IgnoredActors)
			{
				if (const AActor* Actor = IgnoredActor.Get())
				{
					QueryParams.AddIgnoredActor(Actor);
				}
			}

			FHitResult HitResult;
			const FVector TraceEnd = Location + FVector(0.0, 0.0, static_cast<double>(UpwardTraceDistance));
			if (World->LineTraceSingleByChannel(HitResult, Location, TraceEnd, ShelterTraceChannel, QueryParams))
			{
				Shelter = 1.0f;
			}
		}
	}

	return FMath::Clamp(Shelter, 0.0f, 1.0f);
}

void UJWeatherOcclusionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupOcclusionCapture();
	Super::EndPlay(EndPlayReason);
}

void UJWeatherOcclusionComponent::OnUnregister()
{
	CleanupOcclusionCapture();
	Super::OnUnregister();
}

void UJWeatherOcclusionComponent::SyncHiddenActors()
{
	if (CaptureComponent == nullptr)
	{
		return;
	}

	CaptureComponent->HiddenActors.Reset();
	for (const TWeakObjectPtr<AActor>& IgnoredActor : IgnoredActors)
	{
		if (AActor* Actor = IgnoredActor.Get())
		{
			CaptureComponent->HiddenActors.AddUnique(Actor);
		}
	}
}

void UJWeatherOcclusionComponent::CleanupOcclusionCapture()
{
	if (IsValid(CaptureComponent))
	{
		if (CaptureComponent->IsRegistered())
		{
			CaptureComponent->UnregisterComponent();
		}
		CaptureComponent->DestroyComponent();
	}

	CaptureComponent = nullptr;
	OcclusionRenderTarget = nullptr;
	bHasCapturedOnce = false;
	bDirtyCapture = true;
}
