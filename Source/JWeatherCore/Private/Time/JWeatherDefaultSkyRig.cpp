// Copyright JWeather. All Rights Reserved.

#include "Time/JWeatherDefaultSkyRig.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/World.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

namespace JWeatherSkyRigConstants
{
	static constexpr float HoursPerDay = 24.0f;
	static constexpr float SecondsPerMinute = 60.0f;
	static constexpr float DegreesPerHour = 15.0f;
	static constexpr float SolarNoonHours = 12.0f;
	static constexpr float TwilightStartDegrees = -5.0f;
	static constexpr float TwilightEndDegrees = 5.0f;
}

AJWeatherDefaultSkyRig::AJWeatherDefaultSkyRig()
{
	PrimaryActorTick.bCanEverTick = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SunLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SunLightComponent"));
	SunLightComponent->SetupAttachment(SceneRoot);
	SunLightComponent->SetMobility(EComponentMobility::Movable);
	SunLightComponent->bAtmosphereSunLight = true;
	SunLightComponent->AtmosphereSunLightIndex = 0;
	SunLightComponent->ForwardShadingPriority = 1;
	SunLightComponent->bCastCloudShadows = true;
	SunLightComponent->Intensity = BaseSunIntensity;

	MoonLightComponent = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("MoonLightComponent"));
	MoonLightComponent->SetupAttachment(SceneRoot);
	MoonLightComponent->SetMobility(EComponentMobility::Movable);
	MoonLightComponent->bAtmosphereSunLight = true;
	MoonLightComponent->AtmosphereSunLightIndex = 1;
	MoonLightComponent->ForwardShadingPriority = 0;
	MoonLightComponent->bCastShadowsOnClouds = false;
	MoonLightComponent->CloudScatteredLuminanceScale = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
	MoonLightComponent->Intensity = BaseMoonIntensity;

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

	// Initialize relative rotations so direction queries are accurate immediately after construction.
	const FVector InitialSunDir = ComputeSolarDirection(TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees);
	SunLightComponent->SetRelativeRotation((-InitialSunDir).Rotation());
	MoonLightComponent->SetRelativeRotation(InitialSunDir.Rotation());
}

float AJWeatherDefaultSkyRig::WrapTimeOfDayHours(float Hours)
{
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

FVector AJWeatherDefaultSkyRig::ComputeSolarDirection(float TimeHours, float LatitudeDeg, float AzimuthOffsetDeg)
{
	const float WrappedHours = WrapTimeOfDayHours(TimeHours);
	const float HourAngleRad = FMath::DegreesToRadians((WrappedHours - JWeatherSkyRigConstants::SolarNoonHours) * JWeatherSkyRigConstants::DegreesPerHour);
	const float LatitudeRad = FMath::DegreesToRadians(FMath::Clamp(LatitudeDeg, -90.0f, 90.0f));

	const float CosH = FMath::Cos(HourAngleRad);
	const float SinH = FMath::Sin(HourAngleRad);
	const float CosLat = FMath::Cos(LatitudeRad);
	const float SinLat = FMath::Sin(LatitudeRad);

	// Equinox solar arc: sunrise at 6:00 (0 deg), solar noon at 12:00 (90 - |Latitude|), sunset at 18:00 (0 deg).
	const FVector LocalSunDir(
		-SinH,
		SinLat * CosH,
		CosLat * CosH);

	return LocalSunDir.RotateAngleAxis(AzimuthOffsetDeg, FVector::UpVector).GetSafeNormal();
}

void AJWeatherDefaultSkyRig::SetTimeOfDayHours(float NewTimeHours)
{
	TimeOfDayHours = WrapTimeOfDayHours(NewTimeHours);
	UpdateCelestialTransforms();
}

void AJWeatherDefaultSkyRig::UpdateCelestialTransforms()
{
	const FVector SunDir = ComputeSolarDirection(TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees);
	const FVector MoonDir = -SunDir;
	const float SunElevationDegrees = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(SunDir.Z), -1.0f, 1.0f)));
	const float MoonElevationDegrees = -SunElevationDegrees;

	const float SunFade = ComputeTwilightFade(SunElevationDegrees);
	const float MoonFade = ComputeTwilightFade(MoonElevationDegrees);

	if (SunLightComponent)
	{
		SunLightComponent->SetWorldRotation((-SunDir).Rotation());
		SunLightComponent->SetIntensity(FMath::Max(0.0f, BaseSunIntensity) * SunFade);

		const bool bSunVisible = SunElevationDegrees > JWeatherSkyRigConstants::TwilightStartDegrees;
		if (SunLightComponent->GetVisibleFlag() != bSunVisible)
		{
			SunLightComponent->SetVisibility(bSunVisible);
		}
	}

	if (MoonLightComponent)
	{
		MoonLightComponent->SetWorldRotation((-MoonDir).Rotation());
		MoonLightComponent->SetIntensity(FMath::Max(0.0f, BaseMoonIntensity) * MoonFade);

		const bool bMoonVisible = MoonElevationDegrees > JWeatherSkyRigConstants::TwilightStartDegrees;
		if (MoonLightComponent->GetVisibleFlag() != bMoonVisible)
		{
			MoonLightComponent->SetVisibility(bMoonVisible);
		}
	}
}

float AJWeatherDefaultSkyRig::GetTimeOfDayHours_Implementation() const
{
	return WrapTimeOfDayHours(TimeOfDayHours);
}

FVector AJWeatherDefaultSkyRig::GetSunDirection_Implementation() const
{
	if (SunLightComponent)
	{
		const FVector Forward = SunLightComponent->GetForwardVector();
		if (!Forward.IsNearlyZero())
		{
			return (-Forward).GetSafeNormal();
		}
	}
	return ComputeSolarDirection(TimeOfDayHours, LatitudeDegrees, SolarAzimuthOffsetDegrees);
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

void AJWeatherDefaultSkyRig::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	TimeOfDayHours = WrapTimeOfDayHours(TimeOfDayHours);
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

	UpdateCelestialTransforms();
	RegisterWithWeatherSubsystem();
}

void AJWeatherDefaultSkyRig::BeginPlay()
{
	Super::BeginPlay();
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
	const float HoursDelta = (FMath::Max(DeltaTime, 0.0f) / DayLengthSeconds) * JWeatherSkyRigConstants::HoursPerDay;
	TimeOfDayHours = WrapTimeOfDayHours(TimeOfDayHours + HoursDelta);
	UpdateCelestialTransforms();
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
		Subsystem->RegisterTimeProvider(this);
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
