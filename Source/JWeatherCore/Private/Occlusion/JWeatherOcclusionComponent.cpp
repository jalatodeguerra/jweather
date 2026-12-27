// Copyright JWeather. All Rights Reserved.

#include "Occlusion/JWeatherOcclusionComponent.h"
#include "CollisionQueryParams.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/HitResult.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialParameterCollection.h"
#include "Spatial/JWeatherExclusionVolume.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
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

	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const int32 ClampedResolution = FMath::Clamp(CaptureResolution, 64, 2048);

	if (!IsValid(OcclusionRenderTarget))
	{
		OcclusionRenderTarget = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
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

	if (!IsValid(CaptureComponent))
	{
		CaptureComponent = NewObject<USceneCaptureComponent2D>(Owner, NAME_None, RF_Transient);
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
	if (!bEnableGpuDepthCapture || !IsValid(CaptureComponent))
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (World && World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const int32 ClampedResolution = FMath::Max(1, CaptureResolution);
	const double TexelSize = static_cast<double>(FMath::Max(1.0f, CaptureOrthoWidth)) / static_cast<double>(ClampedResolution);
	const double ZSnapStep = static_cast<double>(FMath::Max(1.0f, CaptureZSnapStep));

	const double SnappedX = FMath::GridSnap(FocusLocation.X, TexelSize);
	const double SnappedY = FMath::GridSnap(FocusLocation.Y, TexelSize);
	const double SnappedZ = FMath::GridSnap(FocusLocation.Z, ZSnapStep) + static_cast<double>(CaptureHeightOffset);
	const FVector SnappedOrigin(SnappedX, SnappedY, SnappedZ);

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

	IgnoredActors.RemoveAll([](const TWeakObjectPtr<AActor>& Entry)
	{
		return !Entry.IsValid();
	});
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

	if (bEnableGpuDepthCapture && IsValid(CaptureComponent) && CaptureComponent->IsRegistered())
	{
		bDirtyCapture = false;
		SyncHiddenActors();
		CaptureComponent->OrthoWidth = CaptureOrthoWidth;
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
	const TArray<TWeakObjectPtr<AJWeatherExclusionVolume>>& ExclusionVolumes,
	EJWeatherShelterChannel Channel) const
{
	float Shelter = 0.0f;

	for (const TWeakObjectPtr<AJWeatherExclusionVolume>& ExclusionVolume : ExclusionVolumes)
	{
		if (const AJWeatherExclusionVolume* Volume = ExclusionVolume.Get())
		{
			Shelter = FMath::Max(Shelter, Volume->ComputeShelterFactorForChannel(Location, Channel));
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
				TArray<AActor*> AttachedActors;
				Owner->GetAttachedActors(AttachedActors, true, true);
				for (const AActor* Attached : AttachedActors)
				{
					if (IsValid(Attached))
					{
						QueryParams.AddIgnoredActor(Attached);
					}
				}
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

void UJWeatherOcclusionComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bAutoRegisterWithSubsystem && ShouldAutoRegisterOwner())
	{
		if (bEnableGpuDepthCapture)
		{
			InitializeOcclusionCapture();
		}
		RegisterWithWeatherSubsystem();
	}
}

void UJWeatherOcclusionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromWeatherSubsystem();
	CleanupOcclusionCapture();
	Super::EndPlay(EndPlayReason);
}

void UJWeatherOcclusionComponent::OnUnregister()
{
	UnregisterFromWeatherSubsystem();
	CleanupOcclusionCapture();
	Super::OnUnregister();
}

bool UJWeatherOcclusionComponent::ShouldAutoRegisterOwner() const
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}

	if (const APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		return OwnerPawn->IsLocallyControlled();
	}

	return true;
}

void UJWeatherOcclusionComponent::RegisterWithWeatherSubsystem()
{
	if (UWorld* World = GetWorld())
	{
		if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
		{
			Subsystem->RegisterOcclusionComponent(this);
		}
	}
}

void UJWeatherOcclusionComponent::UnregisterFromWeatherSubsystem()
{
	if (UWorld* World = GetWorld())
	{
		if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
		{
			Subsystem->UnregisterOcclusionComponent(this);
		}
	}
}

void UJWeatherOcclusionComponent::SyncHiddenActors()
{
	if (!IsValid(CaptureComponent))
	{
		return;
	}

	CaptureComponent->HiddenActors.Reset();
	if (AActor* Owner = GetOwner())
	{
		CaptureComponent->HiddenActors.AddUnique(Owner);
		TArray<AActor*> AttachedActors;
		Owner->GetAttachedActors(AttachedActors, true, true);
		for (AActor* Attached : AttachedActors)
		{
			if (IsValid(Attached))
			{
				CaptureComponent->HiddenActors.AddUnique(Attached);
			}
		}
	}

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
