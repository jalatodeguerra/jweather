// Copyright JWeather. All Rights Reserved.

#include "Time/JWeatherDefaultSkyRig.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "Net/UnrealNetwork.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "UObject/ConstructorHelpers.h"

namespace JWeatherSkyRigConstants
{
	static constexpr float HoursPerDay = 24.0f;
	static constexpr int32 DaysPerYear = 365;
	static constexpr float SecondsPerMinute = 60.0f;
	static constexpr float DegreesPerHour = 15.0f;
	static constexpr float SolarNoonHours = 12.0f;
	static constexpr float TwilightStartDegrees = -3.0f;
	static constexpr float TwilightEndDegrees = 4.0f;
	static constexpr float SunVisibleMinElevationDegrees = -4.0f;
	static constexpr float NightStartElevationDegrees = 5.0f;
	static constexpr float NightFullElevationDegrees = -8.0f;
	static constexpr float SynodicMonthDays = 29.53f;
	static constexpr float MoonDiscMinElevationDegrees = -2.0f;
	static constexpr float MoonDiscMinPhase = 0.02f;
}

AJWeatherDefaultSkyRig::AJWeatherDefaultSkyRig()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(false);
	SetNetUpdateFrequency(1.0f);
	SetMinNetUpdateFrequency(0.25f);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SunLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SunLightComponent"));
	SunLightComponent->SetupAttachment(SceneRoot);
	SunLightComponent->SetMobility(EComponentMobility::Movable);
	SunLightComponent->bAtmosphereSunLight = true;
	SunLightComponent->AtmosphereSunLightIndex = 0;
	SunLightComponent->ForwardShadingPriority = 1;
	SunLightComponent->bCastCloudShadows = true;
	SunLightComponent->bEnableLightShaftOcclusion = true;
	SunLightComponent->bEnableLightShaftBloom = true;
	SunLightComponent->BloomScale = 0.35f;
	SunLightComponent->BloomThreshold = 0.5f;
	SunLightComponent->BloomMaxBrightness = 4.0f;
	SunLightComponent->OcclusionMaskDarkness = 0.25f;
	SunLightComponent->Intensity = BaseSunIntensity;

	MoonLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("MoonLightComponent"));
	MoonLightComponent->SetupAttachment(SceneRoot);
	MoonLightComponent->SetMobility(EComponentMobility::Movable);
	MoonLightComponent->bAtmosphereSunLight = false;
	MoonLightComponent->AtmosphereSunLightIndex = 1;
	MoonLightComponent->ForwardShadingPriority = 0;
	MoonLightComponent->bCastShadowsOnClouds = false;
	MoonLightComponent->CloudScatteredLuminanceScale = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	MoonLightComponent->Intensity = BaseMoonIntensity;
	MoonLightComponent->LightColor = MoonLightColor.ToFColor(true);

	SkyAtmosphereComponent = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphereComponent"));
	SkyAtmosphereComponent->SetupAttachment(SceneRoot);

	SkyLightComponent = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLightComponent"));
	SkyLightComponent->SetupAttachment(SceneRoot);
	SkyLightComponent->SetMobility(EComponentMobility::Movable);
	SkyLightComponent->bRealTimeCapture = true;

	ExponentialHeightFogComponent = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("ExponentialHeightFogComponent"));
	ExponentialHeightFogComponent->SetupAttachment(SceneRoot);

	VolumetricCloudComponent = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("VolumetricCloudComponent"));
	VolumetricCloudComponent->SetupAttachment(SceneRoot);
	VolumetricCloudComponent->LayerBottomAltitude = 1.8f;
	VolumetricCloudComponent->LayerHeight = 6.5f;
	VolumetricCloudComponent->TracingStartMaxDistance = 350.0f;
	VolumetricCloudComponent->TracingMaxDistance = 120.0f;
	VolumetricCloudComponent->bUsePerSampleAtmosphericLightTransmittance = true;

	MoonDiscComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MoonDiscComponent"));
	MoonDiscComponent->SetupAttachment(SceneRoot);
	MoonDiscComponent->SetMobility(EComponentMobility::Movable);
	MoonDiscComponent->SetCastShadow(false);
	MoonDiscComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MoonDiscComponent->bVisibleInRayTracing = false;

	SkyBackdropComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyBackdropComponent"));
	SkyBackdropComponent->SetupAttachment(SceneRoot);
	SkyBackdropComponent->SetMobility(EComponentMobility::Movable);
	SkyBackdropComponent->SetRelativeScale3D(FVector(12000.0f));
	SkyBackdropComponent->SetCastShadow(false);
	SkyBackdropComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyBackdropComponent->bVisibleInRayTracing = false;
	SkyBackdropComponent->bAffectDynamicIndirectLighting = false;
	SkyBackdropComponent->bAffectDistanceFieldLighting = false;
	SkyBackdropComponent->TranslucencySortPriority = -100;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMeshFinder.Succeeded())
	{
		MoonDiscComponent->SetStaticMesh(SphereMeshFinder.Object);
		SkyBackdropComponent->SetStaticMesh(SphereMeshFinder.Object);
	}

	MoonDiscMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/JWeather/Materials/M_JWeather_MoonDisc.M_JWeather_MoonDisc")));
	SkyBackdropMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/JWeather/Materials/M_JWeather_SkyBackdrop.M_JWeather_SkyBackdrop")));
	VolumetricCloudMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/JWeather/Materials/M_JWeather_VolumetricClouds.M_JWeather_VolumetricClouds")));

	SeasonalTemperatureOffsets.Add(EJWeatherSeason::Spring, 0.0f);
	SeasonalTemperatureOffsets.Add(EJWeatherSeason::Summer, 8.0f);
	SeasonalTemperatureOffsets.Add(EJWeatherSeason::Autumn, -2.0f);
	SeasonalTemperatureOffsets.Add(EJWeatherSeason::Winter, -12.0f);

	// Initialize relative rotations so direction queries are accurate immediately after construction.
	const FVector InitialSunDir = ComputeSolarDirection(
		TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees, GetSolarDeclinationDegrees());
	SunLightComponent->SetRelativeRotation((-InitialSunDir).Rotation());
	MoonLightComponent->SetRelativeRotation(InitialSunDir.Rotation());
}

float AJWeatherDefaultSkyRig::WrapTimeOfDayHours(float Hours)
{
	if (!FMath::IsFinite(Hours))
	{
		return 0.0f;
	}

	float Wrapped = FMath::Fmod(Hours, JWeatherSkyRigConstants::HoursPerDay);
	if (Wrapped < 0.0f)
	{
		Wrapped += JWeatherSkyRigConstants::HoursPerDay;
	}
	if (Wrapped >= JWeatherSkyRigConstants::HoursPerDay)
	{
		Wrapped = 0.0f;
	}
	return Wrapped;
}

float AJWeatherDefaultSkyRig::ComputeTwilightFade(float ElevationDegrees)
{
	return FMath::SmoothStep(
		JWeatherSkyRigConstants::TwilightStartDegrees,
		JWeatherSkyRigConstants::TwilightEndDegrees,
		ElevationDegrees);
}

float AJWeatherDefaultSkyRig::ComputeNightFactor(float SunElevationDegrees)
{
	// UE's FMath::SmoothStep requires A < B, so invert the ascending range [-8, +5].
	return 1.0f - FMath::SmoothStep(
		JWeatherSkyRigConstants::NightFullElevationDegrees,
		JWeatherSkyRigConstants::NightStartElevationDegrees,
		SunElevationDegrees);
}

FVector AJWeatherDefaultSkyRig::ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg)
{
	return ComputeSolarDirection(TimeHours, LatitudeDeg, AzimuthOffsetDeg, 0.0f);
}

FVector AJWeatherDefaultSkyRig::ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg, float DeclinationDeg)
{
	const float WrappedHours = WrapTimeOfDayHours(TimeHours);
	const float HourAngleRad = FMath::DegreesToRadians((WrappedHours - JWeatherSkyRigConstants::SolarNoonHours) * JWeatherSkyRigConstants::DegreesPerHour);
	const float LatitudeRad = FMath::DegreesToRadians(FMath::Clamp(LatitudeDeg, -90.0f, 90.0f));
	const float DeclinationRad = FMath::DegreesToRadians(FMath::Clamp(DeclinationDeg, -90.0f, 90.0f));

	const float CosH = FMath::Cos(HourAngleRad);
	const float SinH = FMath::Sin(HourAngleRad);
	const float CosLat = FMath::Cos(LatitudeRad);
	const float SinLat = FMath::Sin(LatitudeRad);
	const float CosDec = FMath::Cos(DeclinationRad);
	const float SinDec = FMath::Sin(DeclinationRad);

	// Spherical astronomy solar vector:
	//   sin(alt) = sin(lat)*sin(dec) + cos(lat)*cos(dec)*cos(H)
	// Reduces identically to the equinox formula when dec == 0.
	const FVector LocalSunDir(
		-CosDec * SinH,
		SinLat * CosDec * CosH - CosLat * SinDec,
		CosLat * CosDec * CosH + SinLat * SinDec);

	return LocalSunDir.RotateAngleAxis(AzimuthOffsetDeg, FVector::UpVector).GetSafeNormal();
}

void AJWeatherDefaultSkyRig::SetTimeOfDayHours(float NewTimeHours)
{
	TimeOfDayHours = WrapTimeOfDayHours(NewTimeHours);
	UpdateCelestialTransforms();
}

void AJWeatherDefaultSkyRig::SetDayOfYear(int32 NewDayOfYear)
{
	DayOfYear = ((NewDayOfYear - 1) % JWeatherSkyRigConstants::DaysPerYear + JWeatherSkyRigConstants::DaysPerYear)
		% JWeatherSkyRigConstants::DaysPerYear + 1;
	UpdateCelestialTransforms();
}

FJWeatherCalendarDate AJWeatherDefaultSkyRig::GetCalendarDate() const
{
	FJWeatherCalendarDate Date;
	Date.Year = FMath::Max(1, Year);
	Date.DayOfYear = FMath::Clamp(DayOfYear, 1, JWeatherSkyRigConstants::DaysPerYear);
	Date.TimeOfDayHours = WrapTimeOfDayHours(TimeOfDayHours);
	return Date;
}

EJWeatherSeason AJWeatherDefaultSkyRig::GetCurrentSeason() const
{
	return GetCalendarDate().GetSeason(LatitudeDegrees < 0.0f);
}

float AJWeatherDefaultSkyRig::GetSolarDeclinationDegrees() const
{
	if (!bEnableSeasonalDeclination)
	{
		return 0.0f;
	}
	return GetCalendarDate().GetSolarDeclinationDegrees();
}

float AJWeatherDefaultSkyRig::GetSeasonalTemperatureOffset() const
{
	if (const float* FoundOffset = SeasonalTemperatureOffsets.Find(GetCurrentSeason()))
	{
		return *FoundOffset;
	}
	return 0.0f;
}

void AJWeatherDefaultSkyRig::SetMoonPhase(float NewPhase)
{
	MoonPhase = FMath::Clamp(NewPhase, 0.0f, 1.0f);
	bAutoLunarPhaseFromCalendar = false;
	UpdateCelestialTransforms();
}

float AJWeatherDefaultSkyRig::GetEffectiveMoonPhase() const
{
	if (!bAutoLunarPhaseFromCalendar)
	{
		return FMath::Clamp(MoonPhase, 0.0f, 1.0f);
	}

	// Continuous lunar day across years and hours so phase progresses smoothly without snapping at year rollover.
	const double TotalDays =
		static_cast<double>(FMath::Max(1, Year) - 1) * static_cast<double>(JWeatherSkyRigConstants::DaysPerYear)
		+ static_cast<double>(FMath::Max(1, DayOfYear) - 1)
		+ static_cast<double>(WrapTimeOfDayHours(TimeOfDayHours)) / static_cast<double>(JWeatherSkyRigConstants::HoursPerDay);
	const double CycleDay = FMath::Fmod(FMath::Max(0.0, TotalDays), static_cast<double>(JWeatherSkyRigConstants::SynodicMonthDays));
	const float ComputedPhase = static_cast<float>(
		0.5 * (1.0 - FMath::Cos(2.0 * static_cast<double>(PI) * CycleDay / static_cast<double>(JWeatherSkyRigConstants::SynodicMonthDays))));
	return FMath::Clamp(ComputedPhase, 0.0f, 1.0f);
}

float AJWeatherDefaultSkyRig::GetNightFactor() const
{
	return ComputeNightFactor(GetSunElevationDegrees_Implementation());
}

bool AJWeatherDefaultSkyRig::IsDrivenBySkyAtmosphereModule() const
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return false;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>();
	if (!Subsystem)
	{
		return false;
	}

	for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
	{
		if (const UJWeatherSkyAtmosphereModule* SkyModule = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
		{
			if (SkyModule->IsDrivingSkyRig(this))
			{
				return true;
			}
		}
	}

	return false;
}

void AJWeatherDefaultSkyRig::UpdateCelestialTransforms()
{
	const FVector SunDir = ComputeSolarDirection(
		TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees, GetSolarDeclinationDegrees());
	const FVector MoonDir = -SunDir;
	const float SunElevationDegrees = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDir.Z), -1.0f, 1.0f)));
	const float MoonElevationDegrees = -SunElevationDegrees;

	const float SunFade = ComputeTwilightFade(SunElevationDegrees);
	const float MoonFade = ComputeTwilightFade(MoonElevationDegrees);
	const float EffectivePhase = GetEffectiveMoonPhase();
	const bool bDrivenByWeatherModule = IsDrivenBySkyAtmosphereModule();

	if (SunLightComponent)
	{
		SunLightComponent->SetWorldRotation((-SunDir).Rotation());
		if (!bDrivenByWeatherModule)
		{
			SunLightComponent->SetIntensity(FMath::Max(0.0f, BaseSunIntensity) * SunFade);
		}

		const bool bSunVisible = SunElevationDegrees > JWeatherSkyRigConstants::SunVisibleMinElevationDegrees;
		if (SunLightComponent->GetVisibleFlag() != bSunVisible)
		{
			SunLightComponent->SetVisibility(bSunVisible);
		}
	}

	if (MoonLightComponent)
	{
		if (MoonLightComponent->IsUsedAsAtmosphereSunLight())
		{
			MoonLightComponent->SetAtmosphereSunLight(false);
		}
		MoonLightComponent->SetWorldRotation((-MoonDir).Rotation());
		if (!bDrivenByWeatherModule)
		{
			const float PhaseLighting = FMath::Pow(FMath::Clamp(EffectivePhase, 0.0f, 1.0f), 1.35f);
			MoonLightComponent->SetIntensity(FMath::Max(0.0f, BaseMoonIntensity) * MoonFade * PhaseLighting);
			MoonLightComponent->SetLightColor(MoonLightColor, true);
		}

		const bool bMoonVisible = MoonElevationDegrees > JWeatherSkyRigConstants::TwilightStartDegrees;
		if (MoonLightComponent->GetVisibleFlag() != bMoonVisible)
		{
			MoonLightComponent->SetVisibility(bMoonVisible);
		}
	}

	if (SkyBackdropComponent)
	{
		ApplySkyBackdropMaterialIfNeeded();
	}

	if (MoonDiscComponent)
	{
		ApplyMoonDiscMaterialIfNeeded();

		const float SafeDistance = FMath::Max(0.0f, MoonDiscDistanceCm);
		const float SafeScale = FMath::Max(0.0f, MoonDiscScale);
		MoonDiscComponent->SetWorldLocation(GetActorLocation() + MoonDir * SafeDistance);
		MoonDiscComponent->SetWorldRotation((-MoonDir).Rotation());
		MoonDiscComponent->SetWorldScale3D(FVector(SafeScale));

		const bool bShowDisc = bShowMoonDiscMesh
			&& MoonElevationDegrees > JWeatherSkyRigConstants::MoonDiscMinElevationDegrees
			&& EffectivePhase > JWeatherSkyRigConstants::MoonDiscMinPhase;
		if (MoonDiscComponent->GetVisibleFlag() != bShowDisc)
		{
			MoonDiscComponent->SetVisibility(bShowDisc);
		}
	}
}

float AJWeatherDefaultSkyRig::GetTimeOfDayHours_Implementation() const
{
	return WrapTimeOfDayHours(TimeOfDayHours);
}

FVector AJWeatherDefaultSkyRig::GetSunDirection_Implementation() const
{
	if (SunLightComponent && SunLightComponent->IsRegistered())
	{
		const FVector Forward = SunLightComponent->GetForwardVector();
		if (!Forward.IsNearlyZero())
		{
			return (-Forward).GetSafeNormal();
		}
	}
	return ComputeSolarDirection(
		TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees, GetSolarDeclinationDegrees());
}

FVector AJWeatherDefaultSkyRig::GetMoonDirection_Implementation() const
{
	if (MoonLightComponent)
	{
		const FVector Forward = MoonLightComponent->GetForwardVector();
		if (!Forward.IsNearlyZero())
		{
			return (-Forward).GetSafeNormal();
		}
	}
	return -GetSunDirection_Implementation();
}

float AJWeatherDefaultSkyRig::GetSunElevationDegrees_Implementation() const
{
	const FVector SunDir = GetSunDirection_Implementation();
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDir.Z), -1.0f, 1.0f)));
}

bool AJWeatherDefaultSkyRig::IsNightTime_Implementation() const
{
	return GetSunElevationDegrees_Implementation() < 0.0f;
}

void AJWeatherDefaultSkyRig::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AJWeatherDefaultSkyRig, TimeOfDayHours);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, bAdvanceTime);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, DayLengthMinutes);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, MoonPhase);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, bAutoLunarPhaseFromCalendar);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, Year);
	DOREPLIFETIME(AJWeatherDefaultSkyRig, DayOfYear);
}

void AJWeatherDefaultSkyRig::OnRep_CelestialClock()
{
	TimeOfDayHours = WrapTimeOfDayHours(TimeOfDayHours);
	UpdateCelestialTransforms();
}

void AJWeatherDefaultSkyRig::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	TimeOfDayHours = WrapTimeOfDayHours(TimeOfDayHours);
	ApplyVolumetricCloudMaterialIfNeeded();
	UpdateCelestialTransforms();
	RegisterWithWeatherSubsystem();
}

void AJWeatherDefaultSkyRig::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	ApplyVolumetricCloudMaterialIfNeeded();
	UpdateCelestialTransforms();
	RegisterWithWeatherSubsystem();
}

void AJWeatherDefaultSkyRig::PostUnregisterAllComponents()
{
	UnregisterFromWeatherSubsystem();
	Super::PostUnregisterAllComponents();
}

void AJWeatherDefaultSkyRig::Destroyed()
{
	UnregisterFromWeatherSubsystem();
	Super::Destroyed();
}

void AJWeatherDefaultSkyRig::BeginPlay()
{
	Super::BeginPlay();
	ApplyVolumetricCloudMaterialIfNeeded();
	UpdateCelestialTransforms();
	RegisterWithWeatherSubsystem();
}

void AJWeatherDefaultSkyRig::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterFromWeatherSubsystem();
	Super::EndPlay(EndPlayReason);
}

void AJWeatherDefaultSkyRig::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bAdvanceTime || DayLengthMinutes <= 0.0f)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	const float DayLengthSeconds = DayLengthMinutes * JWeatherSkyRigConstants::SecondsPerMinute;
	const float SafeDelta = FMath::IsFinite(DeltaTime) ? FMath::Max(DeltaTime, 0.0f) : 0.0f;
	const float HoursDelta = (SafeDelta / DayLengthSeconds) * JWeatherSkyRigConstants::HoursPerDay;
	FJWeatherCalendarDate Date = GetCalendarDate();
	Date.AdvanceHours(HoursDelta);
	Year = Date.Year;
	DayOfYear = Date.DayOfYear;
	TimeOfDayHours = Date.TimeOfDayHours;
	UpdateCelestialTransforms();
}

void AJWeatherDefaultSkyRig::ApplyMoonDiscMaterialIfNeeded()
{
	if (!MoonDiscComponent || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	const FSoftObjectPath DesiredPath = MoonDiscMaterial.ToSoftObjectPath();
	if (DesiredPath == CachedMoonDiscMaterialPath)
	{
		return;
	}

	CachedMoonDiscMaterialPath = DesiredPath;
	if (DesiredPath.IsNull())
	{
		MoonDiscComponent->SetMaterial(0, nullptr);
		return;
	}

	UMaterialInterface* ResolvedMat = MoonDiscMaterial.Get();
	if (!ResolvedMat && FPackageName::DoesPackageExist(DesiredPath.GetLongPackageName()))
	{
		ResolvedMat = MoonDiscMaterial.LoadSynchronous();
	}

	if (ResolvedMat)
	{
		MoonDiscComponent->SetMaterial(0, ResolvedMat);
	}
}

void AJWeatherDefaultSkyRig::ApplySkyBackdropMaterialIfNeeded()
{
	if (!SkyBackdropComponent || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	const FSoftObjectPath DesiredPath = SkyBackdropMaterial.ToSoftObjectPath();
	if (DesiredPath == CachedSkyBackdropMaterialPath)
	{
		return;
	}

	CachedSkyBackdropMaterialPath = DesiredPath;
	if (DesiredPath.IsNull())
	{
		SkyBackdropComponent->SetMaterial(0, nullptr);
		return;
	}

	UMaterialInterface* ResolvedMat = SkyBackdropMaterial.Get();
	if (!ResolvedMat && FPackageName::DoesPackageExist(DesiredPath.GetLongPackageName()))
	{
		ResolvedMat = SkyBackdropMaterial.LoadSynchronous();
	}

	if (ResolvedMat)
	{
		SkyBackdropComponent->SetMaterial(0, ResolvedMat);
	}
}

void AJWeatherDefaultSkyRig::ApplyVolumetricCloudMaterialIfNeeded()
{
	if (!VolumetricCloudComponent || HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	const FSoftObjectPath DesiredPath = VolumetricCloudMaterial.ToSoftObjectPath();
	if (DesiredPath == CachedVolumetricCloudMaterialPath)
	{
		return;
	}

	const FSoftObjectPath PreviousCachedPath = CachedVolumetricCloudMaterialPath;
	CachedVolumetricCloudMaterialPath = DesiredPath;

	const FSoftObjectPath DefaultEngineCloudPath(TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	UMaterialInterface* CurrentMat = VolumetricCloudComponent->GetMaterial();
	const FSoftObjectPath CurrentMatPath = CurrentMat
		? FSoftObjectPath(CurrentMat)
		: VolumetricCloudComponent->Material.ToSoftObjectPath();

	const bool bCanOverwrite = CurrentMatPath.IsNull()
		|| (CurrentMatPath == DefaultEngineCloudPath)
		|| (!PreviousCachedPath.IsNull() && CurrentMatPath == PreviousCachedPath);

	if (!bCanOverwrite)
	{
		return;
	}

	if (DesiredPath.IsNull())
	{
		VolumetricCloudComponent->SetMaterial(nullptr);
		return;
	}

	UMaterialInterface* ResolvedMat = VolumetricCloudMaterial.Get();
	if (!ResolvedMat && FPackageName::DoesPackageExist(DesiredPath.GetLongPackageName()))
	{
		ResolvedMat = VolumetricCloudMaterial.LoadSynchronous();
	}

	if (ResolvedMat)
	{
		VolumetricCloudComponent->SetMaterial(ResolvedMat);
	}
}

void AJWeatherDefaultSkyRig::RegisterWithWeatherSubsystem()
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
	{
		if (Subsystem->GetTimeProvider() == nullptr || Subsystem->GetTimeProvider() == this)
		{
			Subsystem->RegisterTimeProvider(this);
		}
	}
}

void AJWeatherDefaultSkyRig::UnregisterFromWeatherSubsystem()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UJWeatherWorldSubsystem* Subsystem = World->GetSubsystem<UJWeatherWorldSubsystem>())
	{
		if (Subsystem->GetTimeProvider() == this)
		{
			Subsystem->RegisterTimeProvider(nullptr);
		}
	}
}
