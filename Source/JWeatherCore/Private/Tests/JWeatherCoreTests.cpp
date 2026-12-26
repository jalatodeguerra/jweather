// Copyright JWeather. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

namespace JWeatherCoreTestHelpers
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	static FGameplayTag GetOrAddTestTag(const TCHAR* TagString)
	{
		const FName TagName(TagString);
		FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(TagName, false);
		if (!Tag.IsValid())
		{
			Tag = UGameplayTagsManager::Get().AddNativeGameplayTag(TagName, TEXT("JWeather automation test tag"));
		}
		return Tag;
	}

	static void TestLinearColorNearlyEqual(
		FAutomationTestBase& Test,
		const TCHAR* What,
		const FLinearColor& Actual,
		const FLinearColor& Expected,
		const float Tolerance = 1e-3f)
	{
		Test.TestEqual(FString::Printf(TEXT("%s.R"), What), Actual.R, Expected.R, Tolerance);
		Test.TestEqual(FString::Printf(TEXT("%s.G"), What), Actual.G, Expected.G, Tolerance);
		Test.TestEqual(FString::Printf(TEXT("%s.B"), What), Actual.B, Expected.B, Tolerance);
		Test.TestEqual(FString::Printf(TEXT("%s.A"), What), Actual.A, Expected.A, Tolerance);
	}

	static void TestAngleNearlyEqual(
		FAutomationTestBase& Test,
		const TCHAR* What,
		const float ActualDegrees,
		const float ExpectedDegrees,
		const float Tolerance = 0.1f)
	{
		const float Delta = FMath::Abs(FMath::FindDeltaAngleDegrees(ActualDegrees, ExpectedDegrees));
		Test.TestTrue(
			FString::Printf(TEXT("%s: actual %.3f deg expected %.3f deg (delta %.3f deg <= %.3f deg)"),
				What, ActualDegrees, ExpectedDegrees, Delta, Tolerance),
			Delta <= Tolerance);
	}
}

// -----------------------------------------------------------------------------
// 1. Fragment blending (including shortest-arc circular wind direction)
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherFragmentBlendingTest,
	"JWeather.Core.FragmentBlending",
	JWeatherCoreTestHelpers::TestFlags)

bool FJWeatherFragmentBlendingTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherCoreTestHelpers;
	constexpr float Tol = 1e-3f;

	// Atmosphere fragment
	{
		FJWeatherAtmosphereFragment A;
		A.SunIntensityMultiplier = 1.0f;
		A.MoonIntensityMultiplier = 0.2f;
		A.SkyLightIntensityMultiplier = 0.8f;
		A.RayleighScatteringMultiplier = 1.0f;
		A.MieScatteringMultiplier = 0.5f;
		A.AerialPerspectiveDistanceScale = 1.0f;
		A.AtmosphereTint = FLinearColor(1.0f, 0.8f, 0.6f, 1.0f);

		FJWeatherAtmosphereFragment B;
		B.SunIntensityMultiplier = 3.0f;
		B.MoonIntensityMultiplier = 1.0f;
		B.SkyLightIntensityMultiplier = 1.6f;
		B.RayleighScatteringMultiplier = 2.0f;
		B.MieScatteringMultiplier = 1.5f;
		B.AerialPerspectiveDistanceScale = 3.0f;
		B.AtmosphereTint = FLinearColor(0.2f, 0.4f, 1.0f, 1.0f);

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Atmosphere.SunIntensityMultiplier"), A.SunIntensityMultiplier, 2.0f, Tol);
		TestEqual(TEXT("Atmosphere.MoonIntensityMultiplier"), A.MoonIntensityMultiplier, 0.6f, Tol);
		TestEqual(TEXT("Atmosphere.SkyLightIntensityMultiplier"), A.SkyLightIntensityMultiplier, 1.2f, Tol);
		TestEqual(TEXT("Atmosphere.RayleighScatteringMultiplier"), A.RayleighScatteringMultiplier, 1.5f, Tol);
		TestEqual(TEXT("Atmosphere.MieScatteringMultiplier"), A.MieScatteringMultiplier, 1.0f, Tol);
		TestEqual(TEXT("Atmosphere.AerialPerspectiveDistanceScale"), A.AerialPerspectiveDistanceScale, 2.0f, Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Atmosphere.AtmosphereTint"), A.AtmosphereTint, FLinearColor(0.6f, 0.6f, 0.8f, 1.0f), Tol);
	}

	// Cloud fragment
	{
		FJWeatherCloudFragment A;
		A.Coverage = 0.1f;
		A.Density = 0.2f;
		A.AltitudeKm = 2.0f;
		A.LayerHeightKm = 1.0f;
		A.WindDriftSpeed = 10.0f;
		A.LightAttenuation = 0.4f;
		A.CloudTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

		FJWeatherCloudFragment B;
		B.Coverage = 0.9f;
		B.Density = 1.0f;
		B.AltitudeKm = 6.0f;
		B.LayerHeightKm = 5.0f;
		B.WindDriftSpeed = 30.0f;
		B.LightAttenuation = 0.8f;
		B.CloudTint = FLinearColor(0.2f, 0.4f, 0.6f, 1.0f);

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Cloud.Coverage"), A.Coverage, 0.5f, Tol);
		TestEqual(TEXT("Cloud.Density"), A.Density, 0.6f, Tol);
		TestEqual(TEXT("Cloud.AltitudeKm"), A.AltitudeKm, 4.0f, Tol);
		TestEqual(TEXT("Cloud.LayerHeightKm"), A.LayerHeightKm, 3.0f, Tol);
		TestEqual(TEXT("Cloud.WindDriftSpeed"), A.WindDriftSpeed, 20.0f, Tol);
		TestEqual(TEXT("Cloud.LightAttenuation"), A.LightAttenuation, 0.6f, Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Cloud.CloudTint"), A.CloudTint, FLinearColor(0.6f, 0.7f, 0.8f, 1.0f), Tol);
	}

	// Fog fragment
	{
		FJWeatherFogFragment A;
		A.FogDensity = 0.02f;
		A.FogHeightFalloff = 0.2f;
		A.StartDistance = 100.0f;
		A.EndDistance = 1000.0f;
		A.FogInscatteringColor = FLinearColor(0.5f, 0.6f, 0.7f, 1.0f);
		A.VolumetricFogScatteringDistribution = 0.2f;
		A.VolumetricFogExtinctionScale = 1.0f;
		A.SkyLightInscatteringStrength = 0.5f;

		FJWeatherFogFragment B;
		B.FogDensity = 0.10f;
		B.FogHeightFalloff = 0.6f;
		B.StartDistance = 500.0f;
		B.EndDistance = 3000.0f;
		B.FogInscatteringColor = FLinearColor(0.1f, 0.2f, 0.3f, 1.0f);
		B.VolumetricFogScatteringDistribution = 0.8f;
		B.VolumetricFogExtinctionScale = 3.0f;
		B.SkyLightInscatteringStrength = 1.5f;

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Fog.FogDensity"), A.FogDensity, 0.06f, Tol);
		TestEqual(TEXT("Fog.FogHeightFalloff"), A.FogHeightFalloff, 0.4f, Tol);
		TestEqual(TEXT("Fog.StartDistance"), A.StartDistance, 300.0f, Tol);
		TestEqual(TEXT("Fog.EndDistance"), A.EndDistance, 2000.0f, Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Fog.FogInscatteringColor"), A.FogInscatteringColor, FLinearColor(0.3f, 0.4f, 0.5f, 1.0f), Tol);
		TestEqual(TEXT("Fog.VolumetricFogScatteringDistribution"), A.VolumetricFogScatteringDistribution, 0.5f, Tol);
		TestEqual(TEXT("Fog.VolumetricFogExtinctionScale"), A.VolumetricFogExtinctionScale, 2.0f, Tol);
		TestEqual(TEXT("Fog.SkyLightInscatteringStrength"), A.SkyLightInscatteringStrength, 1.0f, Tol);
	}

	// Precipitation fragment
	{
		FJWeatherPrecipitationFragment A;
		A.RainIntensity = 0.0f;
		A.SnowIntensity = 0.2f;
		A.DustIntensity = 0.1f;
		A.ParticleSizeMultiplier = 1.0f;
		A.FallSpeedMultiplier = 0.8f;

		FJWeatherPrecipitationFragment B;
		B.RainIntensity = 1.0f;
		B.SnowIntensity = 0.8f;
		B.DustIntensity = 0.5f;
		B.ParticleSizeMultiplier = 2.0f;
		B.FallSpeedMultiplier = 1.6f;

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Precipitation.RainIntensity"), A.RainIntensity, 0.5f, Tol);
		TestEqual(TEXT("Precipitation.SnowIntensity"), A.SnowIntensity, 0.5f, Tol);
		TestEqual(TEXT("Precipitation.DustIntensity"), A.DustIntensity, 0.3f, Tol);
		TestEqual(TEXT("Precipitation.ParticleSizeMultiplier"), A.ParticleSizeMultiplier, 1.5f, Tol);
		TestEqual(TEXT("Precipitation.FallSpeedMultiplier"), A.FallSpeedMultiplier, 1.2f, Tol);
	}

	// Wind fragment: linear scalars + shortest-arc circular direction blending
	{
		FJWeatherWindFragment A;
		A.WindDirectionDegrees = 350.0f;
		A.WindSpeed = 2.0f;
		A.GustStrength = 0.2f;
		A.GustFrequency = 0.5f;
		A.Turbulence = 0.1f;

		FJWeatherWindFragment B;
		B.WindDirectionDegrees = 10.0f;
		B.WindSpeed = 10.0f;
		B.GustStrength = 0.8f;
		B.GustFrequency = 1.5f;
		B.Turbulence = 0.5f;

		FJWeatherWindFragment Mid = A;
		Mid.BlendWith(B, 0.5f);

		TestAngleNearlyEqual(*this, TEXT("Wind.Wrap350To10AtHalf"), Mid.WindDirectionDegrees, 0.0f);
		TestTrue(
			TEXT("Wind.Wrap350To10AtHalfNotOpposite"),
			FMath::Abs(FMath::FindDeltaAngleDegrees(Mid.WindDirectionDegrees, 180.0f)) > 90.0f);

		TestEqual(TEXT("Wind.WindSpeed"), Mid.WindSpeed, 6.0f, Tol);
		TestEqual(TEXT("Wind.GustStrength"), Mid.GustStrength, 0.5f, Tol);
		TestEqual(TEXT("Wind.GustFrequency"), Mid.GustFrequency, 1.0f, Tol);
		TestEqual(TEXT("Wind.Turbulence"), Mid.Turbulence, 0.3f, Tol);

		FJWeatherWindFragment ZeroWind;
		ZeroWind.WindDirectionDegrees = 0.0f;
		const auto BlendedDir = Mid.GetWindDirectionVector();
		const auto ExpectedDir = ZeroWind.GetWindDirectionVector();
		TestTrue(TEXT("Wind.DirectionVectorUnitLength"), FMath::IsNearlyEqual(BlendedDir.Size(), 1.0, 1e-3));
		TestTrue(TEXT("Wind.DirectionVectorMatchesZeroDeg"), BlendedDir.Equals(ExpectedDir, 0.01));

		// Reverse wrap: 10 -> 350 at 0.5 => ~0 / 360
		FJWeatherWindFragment ReverseMid = B;
		ReverseMid.BlendWith(A, 0.5f);
		TestAngleNearlyEqual(*this, TEXT("Wind.Wrap10To350AtHalf"), ReverseMid.WindDirectionDegrees, 0.0f);

		// Quarter wrap: 350 -> 10 at 0.25 => ~355
		FJWeatherWindFragment Quarter = A;
		Quarter.BlendWith(B, 0.25f);
		TestAngleNearlyEqual(*this, TEXT("Wind.Wrap350To10AtQuarter"), Quarter.WindDirectionDegrees, 355.0f);

		// Non-wrapping case: 20 -> 80 at 0.5 => ~50
		FJWeatherWindFragment NonWrapA;
		NonWrapA.WindDirectionDegrees = 20.0f;
		FJWeatherWindFragment NonWrapB;
		NonWrapB.WindDirectionDegrees = 80.0f;
		NonWrapA.BlendWith(NonWrapB, 0.5f);
		TestAngleNearlyEqual(*this, TEXT("Wind.Linear20To80AtHalf"), NonWrapA.WindDirectionDegrees, 50.0f);
	}

	// Surface fragment
	{
		FJWeatherSurfaceFragment A;
		A.TargetWetness = 0.0f;
		A.WetnessAccumulationRate = 0.1f;
		A.WetnessDryingRate = 0.2f;
		A.TargetSnowAccumulation = 0.0f;
		A.SnowAccumulationRate = 0.05f;
		A.SnowMeltRate = 0.1f;
		A.TemperatureCelsius = 20.0f;
		A.Humidity = 0.3f;
		A.PuddleRippleMultiplier = 0.5f;

		FJWeatherSurfaceFragment B;
		B.TargetWetness = 1.0f;
		B.WetnessAccumulationRate = 0.5f;
		B.WetnessDryingRate = 0.6f;
		B.TargetSnowAccumulation = 0.8f;
		B.SnowAccumulationRate = 0.25f;
		B.SnowMeltRate = 0.3f;
		B.TemperatureCelsius = -10.0f;
		B.Humidity = 0.9f;
		B.PuddleRippleMultiplier = 1.5f;

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Surface.TargetWetness"), A.TargetWetness, 0.5f, Tol);
		TestEqual(TEXT("Surface.WetnessAccumulationRate"), A.WetnessAccumulationRate, 0.3f, Tol);
		TestEqual(TEXT("Surface.WetnessDryingRate"), A.WetnessDryingRate, 0.4f, Tol);
		TestEqual(TEXT("Surface.TargetSnowAccumulation"), A.TargetSnowAccumulation, 0.4f, Tol);
		TestEqual(TEXT("Surface.SnowAccumulationRate"), A.SnowAccumulationRate, 0.15f, Tol);
		TestEqual(TEXT("Surface.SnowMeltRate"), A.SnowMeltRate, 0.2f, Tol);
		TestEqual(TEXT("Surface.TemperatureCelsius"), A.TemperatureCelsius, 5.0f, Tol);
		TestEqual(TEXT("Surface.Humidity"), A.Humidity, 0.6f, Tol);
		TestEqual(TEXT("Surface.PuddleRippleMultiplier"), A.PuddleRippleMultiplier, 1.0f, Tol);
	}

	// Audio fragment
	{
		FJWeatherAudioFragment A;
		A.AmbientVolumeMultiplier = 0.4f;
		A.IndoorLowPassCutoffHz = 600.0f;
		A.MinThunderDelaySeconds = 4.0f;
		A.MaxThunderDelaySeconds = 12.0f;

		FJWeatherAudioFragment B;
		B.AmbientVolumeMultiplier = 1.2f;
		B.IndoorLowPassCutoffHz = 1400.0f;
		B.MinThunderDelaySeconds = 8.0f;
		B.MaxThunderDelaySeconds = 20.0f;

		A.BlendWith(B, 0.5f);
		TestEqual(TEXT("Audio.AmbientVolumeMultiplier"), A.AmbientVolumeMultiplier, 0.8f, Tol);
		TestEqual(TEXT("Audio.IndoorLowPassCutoffHz"), A.IndoorLowPassCutoffHz, 1000.0f, Tol);
		TestEqual(TEXT("Audio.MinThunderDelaySeconds"), A.MinThunderDelaySeconds, 6.0f, Tol);
		TestEqual(TEXT("Audio.MaxThunderDelaySeconds"), A.MaxThunderDelaySeconds, 16.0f, Tol);
	}

	// Lightning fragment
	{
		FJWeatherLightningFragment A;
		A.bEnabled = false;
		A.StrikesPerMinute = 2.0f;
		A.FlashIntensity = 100.0f;
		A.FlashColor = FLinearColor(1.0f, 1.0f, 0.8f, 1.0f);
		A.MinStrikeRadiusCm = 1000.0f;
		A.MaxStrikeRadiusCm = 5000.0f;
		A.bTriggerGameplayEvents = false;

		FJWeatherLightningFragment B;
		B.bEnabled = true;
		B.StrikesPerMinute = 10.0f;
		B.FlashIntensity = 500.0f;
		B.FlashColor = FLinearColor(0.6f, 0.8f, 1.0f, 1.0f);
		B.MinStrikeRadiusCm = 3000.0f;
		B.MaxStrikeRadiusCm = 9000.0f;
		B.bTriggerGameplayEvents = true;

		FJWeatherLightningFragment Quarter = A;
		Quarter.BlendWith(B, 0.25f);
		TestFalse(TEXT("Lightning.bEnabledAtQuarter"), Quarter.bEnabled);
		TestFalse(TEXT("Lightning.bTriggerGameplayEventsAtQuarter"), Quarter.bTriggerGameplayEvents);

		FJWeatherLightningFragment Mid = A;
		Mid.BlendWith(B, 0.5f);
		TestEqual(TEXT("Lightning.StrikesPerMinute"), Mid.StrikesPerMinute, 6.0f, Tol);
		TestEqual(TEXT("Lightning.FlashIntensity"), Mid.FlashIntensity, 300.0f, Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Lightning.FlashColor"), Mid.FlashColor, FLinearColor(0.8f, 0.9f, 0.9f, 1.0f), Tol);
		TestEqual(TEXT("Lightning.MinStrikeRadiusCm"), Mid.MinStrikeRadiusCm, 2000.0f, Tol);
		TestEqual(TEXT("Lightning.MaxStrikeRadiusCm"), Mid.MaxStrikeRadiusCm, 7000.0f, Tol);

		FJWeatherLightningFragment ThreeQuarter = A;
		ThreeQuarter.BlendWith(B, 0.75f);
		TestTrue(TEXT("Lightning.bEnabledAtThreeQuarter"), ThreeQuarter.bEnabled);
		TestTrue(TEXT("Lightning.bTriggerGameplayEventsAtThreeQuarter"), ThreeQuarter.bTriggerGameplayEvents);
	}

	// Surface simulation state Lerp
	{
		FJWeatherSurfaceSimState A;
		A.Wetness = 0.2f;
		A.PuddleLevel = 0.0f;
		A.SnowAccumulation = 0.4f;
		A.FrostLevel = 0.1f;

		FJWeatherSurfaceSimState B;
		B.Wetness = 0.8f;
		B.PuddleLevel = 1.0f;
		B.SnowAccumulation = 0.6f;
		B.FrostLevel = 0.9f;

		const FJWeatherSurfaceSimState Blended = FJWeatherSurfaceSimState::Lerp(A, B, 0.5f);
		TestEqual(TEXT("SurfaceSim.Wetness"), Blended.Wetness, 0.5f, Tol);
		TestEqual(TEXT("SurfaceSim.PuddleLevel"), Blended.PuddleLevel, 0.5f, Tol);
		TestEqual(TEXT("SurfaceSim.SnowAccumulation"), Blended.SnowAccumulation, 0.5f, Tol);
		TestEqual(TEXT("SurfaceSim.FrostLevel"), Blended.FrostLevel, 0.5f, Tol);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 2. Partial state overlay
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherStatePartialOverlayTest,
	"JWeather.Core.StatePartialOverlay",
	JWeatherCoreTestHelpers::TestFlags)

bool FJWeatherStatePartialOverlayTest::RunTest(const FString& Parameters)
{
	constexpr float Tol = 1e-3f;

	FJWeatherState BaseState;
	FJWeatherAtmosphereFragment& BaseAtmo = BaseState.FindOrAddFragment<FJWeatherAtmosphereFragment>();
	BaseAtmo.SunIntensityMultiplier = 1.25f;
	BaseAtmo.SkyLightIntensityMultiplier = 0.95f;

	FJWeatherCloudFragment& BaseCloud = BaseState.FindOrAddFragment<FJWeatherCloudFragment>();
	BaseCloud.Coverage = 0.2f;
	BaseCloud.Density = 0.3f;

	FJWeatherState OverlayState;
	FJWeatherCloudFragment& OverlayCloud = OverlayState.FindOrAddFragment<FJWeatherCloudFragment>();
	OverlayCloud.Coverage = 0.8f;
	OverlayCloud.Density = 0.9f;

	FJWeatherFogFragment& OverlayFog = OverlayState.FindOrAddFragment<FJWeatherFogFragment>();
	OverlayFog.FogDensity = 0.12f;
	OverlayFog.StartDistance = 400.0f;

	// Weight = 0.0 should leave base state untouched
	{
		FJWeatherState ZeroState = BaseState;
		ZeroState.ApplyOverlay(OverlayState, 0.0f);

		const FJWeatherAtmosphereFragment* Atmo = ZeroState.FindFragment<FJWeatherAtmosphereFragment>();
		const FJWeatherCloudFragment* Cloud = ZeroState.FindFragment<FJWeatherCloudFragment>();
		TestNotNull(TEXT("Overlay0.AtmospherePresent"), Atmo);
		TestNotNull(TEXT("Overlay0.CloudPresent"), Cloud);
		if (Atmo)
		{
			TestEqual(TEXT("Overlay0.Atmosphere.Sun"), Atmo->SunIntensityMultiplier, 1.25f, Tol);
			TestEqual(TEXT("Overlay0.Atmosphere.SkyLight"), Atmo->SkyLightIntensityMultiplier, 0.95f, Tol);
		}
		if (Cloud)
		{
			TestEqual(TEXT("Overlay0.Cloud.Coverage"), Cloud->Coverage, 0.2f, Tol);
			TestEqual(TEXT("Overlay0.Cloud.Density"), Cloud->Density, 0.3f, Tol);
		}
		TestNull(TEXT("Overlay0.FogNotAdded"), ZeroState.FindFragment<FJWeatherFogFragment>());
	}

	// Weight = 0.5 should blend overridden fragment, add new fragment from defaults, and leave unrelated fragment intact
	{
		FJWeatherState HalfState = BaseState;
		HalfState.ApplyOverlay(OverlayState, 0.5f);

		const FJWeatherAtmosphereFragment* Atmo = HalfState.FindFragment<FJWeatherAtmosphereFragment>();
		const FJWeatherCloudFragment* Cloud = HalfState.FindFragment<FJWeatherCloudFragment>();
		const FJWeatherFogFragment* Fog = HalfState.FindFragment<FJWeatherFogFragment>();

		TestNotNull(TEXT("OverlayHalf.AtmospherePresent"), Atmo);
		TestNotNull(TEXT("OverlayHalf.CloudPresent"), Cloud);
		TestNotNull(TEXT("OverlayHalf.FogAdded"), Fog);

		if (Atmo)
		{
			TestEqual(TEXT("OverlayHalf.AtmosphereUntouched.Sun"), Atmo->SunIntensityMultiplier, 1.25f, Tol);
			TestEqual(TEXT("OverlayHalf.AtmosphereUntouched.SkyLight"), Atmo->SkyLightIntensityMultiplier, 0.95f, Tol);
		}
		if (Cloud)
		{
			TestEqual(TEXT("OverlayHalf.Cloud.Coverage"), Cloud->Coverage, 0.5f, Tol);
			TestEqual(TEXT("OverlayHalf.Cloud.Density"), Cloud->Density, 0.6f, Tol);
		}
		if (Fog)
		{
			FJWeatherFogFragment ExpectedFog;
			ExpectedFog.BlendWith(OverlayFog, 0.5f);
			TestEqual(TEXT("OverlayHalf.Fog.Density"), Fog->FogDensity, ExpectedFog.FogDensity, Tol);
			TestEqual(TEXT("OverlayHalf.Fog.StartDistance"), Fog->StartDistance, ExpectedFog.StartDistance, Tol);
		}
	}

	// Weight = 1.0 should match overlay values while leaving unrelated fragment intact
	{
		FJWeatherState FullState = BaseState;
		FullState.ApplyOverlay(OverlayState, 1.0f);

		const FJWeatherAtmosphereFragment* Atmo = FullState.FindFragment<FJWeatherAtmosphereFragment>();
		const FJWeatherCloudFragment* Cloud = FullState.FindFragment<FJWeatherCloudFragment>();
		const FJWeatherFogFragment* Fog = FullState.FindFragment<FJWeatherFogFragment>();

		TestNotNull(TEXT("OverlayFull.AtmospherePresent"), Atmo);
		TestNotNull(TEXT("OverlayFull.CloudPresent"), Cloud);
		TestNotNull(TEXT("OverlayFull.FogPresent"), Fog);

		if (Atmo)
		{
			TestEqual(TEXT("OverlayFull.AtmosphereUntouched.Sun"), Atmo->SunIntensityMultiplier, 1.25f, Tol);
			TestEqual(TEXT("OverlayFull.AtmosphereUntouched.SkyLight"), Atmo->SkyLightIntensityMultiplier, 0.95f, Tol);
		}
		if (Cloud)
		{
			TestEqual(TEXT("OverlayFull.Cloud.Coverage"), Cloud->Coverage, 0.8f, Tol);
			TestEqual(TEXT("OverlayFull.Cloud.Density"), Cloud->Density, 0.9f, Tol);
		}
		if (Fog)
		{
			TestEqual(TEXT("OverlayFull.Fog.Density"), Fog->FogDensity, 0.12f, Tol);
			TestEqual(TEXT("OverlayFull.Fog.StartDistance"), Fog->StartDistance, 400.0f, Tol);
		}
	}

	return true;
}

// -----------------------------------------------------------------------------
// 3. Custom gameplay-tag scalar & color channels
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherCustomTagChannelsTest,
	"JWeather.Core.CustomTagChannels",
	JWeatherCoreTestHelpers::TestFlags)

bool FJWeatherCustomTagChannelsTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherCoreTestHelpers;
	constexpr float Tol = 1e-3f;

	const FGameplayTag ScalarShared = GetOrAddTestTag(TEXT("JWeather.Test.Scalar.Shared"));
	const FGameplayTag ScalarOnlyFrom = GetOrAddTestTag(TEXT("JWeather.Test.Scalar.OnlyFrom"));
	const FGameplayTag ScalarOnlyTo = GetOrAddTestTag(TEXT("JWeather.Test.Scalar.OnlyTo"));
	const FGameplayTag ScalarMissing = GetOrAddTestTag(TEXT("JWeather.Test.Scalar.Missing"));

	const FGameplayTag ColorShared = GetOrAddTestTag(TEXT("JWeather.Test.Color.Shared"));
	const FGameplayTag ColorOnlyFrom = GetOrAddTestTag(TEXT("JWeather.Test.Color.OnlyFrom"));
	const FGameplayTag ColorOnlyTo = GetOrAddTestTag(TEXT("JWeather.Test.Color.OnlyTo"));
	const FGameplayTag ColorMissing = GetOrAddTestTag(TEXT("JWeather.Test.Color.Missing"));

	TestTrue(TEXT("Tag.ScalarShared.Valid"), ScalarShared.IsValid());
	TestTrue(TEXT("Tag.ColorShared.Valid"), ColorShared.IsValid());

	FJWeatherState From;
	From.CustomScalars.Add(ScalarShared, 0.2f);
	From.CustomScalars.Add(ScalarOnlyFrom, 1.0f);
	From.CustomColors.Add(ColorShared, FLinearColor(1.0f, 0.0f, 0.2f, 1.0f));
	From.CustomColors.Add(ColorOnlyFrom, FLinearColor(0.8f, 0.4f, 0.0f, 1.0f));

	FJWeatherState To;
	To.CustomScalars.Add(ScalarShared, 0.8f);
	To.CustomScalars.Add(ScalarOnlyTo, 0.6f);
	To.CustomColors.Add(ColorShared, FLinearColor(0.0f, 1.0f, 0.6f, 0.0f));
	To.CustomColors.Add(ColorOnlyTo, FLinearColor(0.2f, 0.6f, 1.0f, 1.0f));

	// Default fallbacks
	const FLinearColor FallbackColor(0.25f, 0.5f, 0.75f, 1.0f);
	TestEqual(TEXT("MissingScalarReturnsDefault"), From.GetCustomScalar(ScalarMissing, 42.5f), 42.5f, Tol);
	TestLinearColorNearlyEqual(*this, TEXT("MissingColorReturnsDefault"), From.GetCustomColor(ColorMissing, FallbackColor), FallbackColor, Tol);

	// Blend
	{
		const FJWeatherState Blended = FJWeatherState::Blend(From, To, 0.5f);
		TestEqual(TEXT("Blend.ScalarShared"), Blended.GetCustomScalar(ScalarShared, -1.0f), 0.5f, Tol);
		TestEqual(TEXT("Blend.ScalarOnlyFrom"), Blended.GetCustomScalar(ScalarOnlyFrom, -1.0f), 0.5f, Tol);
		TestEqual(TEXT("Blend.ScalarOnlyTo"), Blended.GetCustomScalar(ScalarOnlyTo, -1.0f), 0.3f, Tol);

		TestLinearColorNearlyEqual(*this, TEXT("Blend.ColorShared"), Blended.GetCustomColor(ColorShared, FLinearColor::Black), FLinearColor(0.5f, 0.5f, 0.4f, 0.5f), Tol);
		TestTrue(TEXT("Blend.ColorOnlyFrom.Present"), Blended.CustomColors.Contains(ColorOnlyFrom));
		TestTrue(TEXT("Blend.ColorOnlyTo.Present"), Blended.CustomColors.Contains(ColorOnlyTo));

		const FLinearColor OnlyFromColor = Blended.GetCustomColor(ColorOnlyFrom, FLinearColor(-1.0f, -1.0f, -1.0f, -1.0f));
		const FLinearColor OnlyToColor = Blended.GetCustomColor(ColorOnlyTo, FLinearColor(-1.0f, -1.0f, -1.0f, -1.0f));
		TestEqual(TEXT("Blend.ColorOnlyFrom.R"), OnlyFromColor.R, 0.4f, Tol);
		TestEqual(TEXT("Blend.ColorOnlyFrom.G"), OnlyFromColor.G, 0.2f, Tol);
		TestEqual(TEXT("Blend.ColorOnlyFrom.B"), OnlyFromColor.B, 0.0f, Tol);
		TestEqual(TEXT("Blend.ColorOnlyTo.R"), OnlyToColor.R, 0.1f, Tol);
		TestEqual(TEXT("Blend.ColorOnlyTo.G"), OnlyToColor.G, 0.3f, Tol);
		TestEqual(TEXT("Blend.ColorOnlyTo.B"), OnlyToColor.B, 0.5f, Tol);
	}

	// Overlay
	{
		FJWeatherState Overlaid = From;
		Overlaid.ApplyOverlay(To, 0.5f);

		TestEqual(TEXT("Overlay.ScalarShared"), Overlaid.GetCustomScalar(ScalarShared, -1.0f), 0.5f, Tol);
		TestEqual(TEXT("Overlay.ScalarOnlyFromUntouched"), Overlaid.GetCustomScalar(ScalarOnlyFrom, -1.0f), 1.0f, Tol);
		TestEqual(TEXT("Overlay.ScalarOnlyToAdded"), Overlaid.GetCustomScalar(ScalarOnlyTo, -1.0f), 0.3f, Tol);

		TestLinearColorNearlyEqual(*this, TEXT("Overlay.ColorShared"), Overlaid.GetCustomColor(ColorShared, FLinearColor::Black), FLinearColor(0.5f, 0.5f, 0.4f, 0.5f), Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Overlay.ColorOnlyFromUntouched"), Overlaid.GetCustomColor(ColorOnlyFrom, FLinearColor::Black), FLinearColor(0.8f, 0.4f, 0.0f, 1.0f), Tol);
		TestTrue(TEXT("Overlay.ColorOnlyTo.Present"), Overlaid.CustomColors.Contains(ColorOnlyTo));

		const FLinearColor OverlayOnlyToColor = Overlaid.GetCustomColor(ColorOnlyTo, FLinearColor(-1.0f, -1.0f, -1.0f, -1.0f));
		TestEqual(TEXT("Overlay.ColorOnlyTo.R"), OverlayOnlyToColor.R, 0.1f, Tol);
		TestEqual(TEXT("Overlay.ColorOnlyTo.G"), OverlayOnlyToColor.G, 0.3f, Tol);
		TestEqual(TEXT("Overlay.ColorOnlyTo.B"), OverlayOnlyToColor.B, 0.5f, Tol);
	}

	return true;
}

// -----------------------------------------------------------------------------
// 4. Preset BuildWeatherState round-trip & PrimaryAssetId
// -----------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FJWeatherPresetBuildStateTest,
	"JWeather.Core.PresetBuildState",
	JWeatherCoreTestHelpers::TestFlags)

bool FJWeatherPresetBuildStateTest::RunTest(const FString& Parameters)
{
	using namespace JWeatherCoreTestHelpers;
	constexpr float Tol = 1e-3f;

	const FGameplayTag PresetTag = GetOrAddTestTag(TEXT("JWeather.Test.Preset.Storm"));
	const FGameplayTag CustomScalarTag = GetOrAddTestTag(TEXT("JWeather.Test.Scalar.WetnessBoost"));
	const FGameplayTag CustomColorTag = GetOrAddTestTag(TEXT("JWeather.Test.Color.SkyOverride"));

	UJWeatherPreset* Preset = NewObject<UJWeatherPreset>(GetTransientPackage());
	TestNotNull(TEXT("PresetCreated"), Preset);
	if (!Preset)
	{
		return false;
	}

	TestEqual(
		TEXT("PrimaryAssetType"),
		Preset->GetPrimaryAssetId().PrimaryAssetType,
		FPrimaryAssetType(TEXT("JWeatherPreset")));

	Preset->PresetTag = PresetTag;
	Preset->DisplayName = FText::FromString(TEXT("Test Storm"));
	Preset->DefaultTransitionDuration = 7.5f;

	FJWeatherAtmosphereFragment Atmo;
	Atmo.SunIntensityMultiplier = 0.35f;
	Atmo.SkyLightIntensityMultiplier = 0.65f;
	Atmo.AtmosphereTint = FLinearColor(0.4f, 0.5f, 0.7f, 1.0f);

	FJWeatherWindFragment Wind;
	Wind.WindDirectionDegrees = 225.0f;
	Wind.WindSpeed = 18.5f;
	Wind.GustStrength = 0.75f;

	FJWeatherPrecipitationFragment Precip;
	Precip.RainIntensity = 0.9f;
	Precip.SnowIntensity = 0.0f;
	Precip.FallSpeedMultiplier = 1.4f;

	using FFragmentElement = decltype(Preset->Fragments)::ElementType;
	Preset->Fragments.Add(FFragmentElement::Make(Atmo));
	Preset->Fragments.Add(FFragmentElement::Make(Wind));
	Preset->Fragments.Add(FFragmentElement::Make(Precip));

	Preset->CustomScalars.Add(CustomScalarTag, 1.75f);
	const FLinearColor ExpectedSkyOverride(0.15f, 0.25f, 0.45f, 1.0f);
	Preset->CustomColors.Add(CustomColorTag, ExpectedSkyOverride);

	const FJWeatherState Built = Preset->BuildWeatherState();

	TestEqual(TEXT("Built.ActivePresetTag"), Built.ActivePresetTag.GetTagName(), PresetTag.GetTagName());
	TestEqual(TEXT("Built.FragmentsNum"), Built.Fragments.Num(), 3);

	const FJWeatherAtmosphereFragment* BuiltAtmo = Built.FindFragment<FJWeatherAtmosphereFragment>();
	const FJWeatherWindFragment* BuiltWind = Built.FindFragment<FJWeatherWindFragment>();
	const FJWeatherPrecipitationFragment* BuiltPrecip = Built.FindFragment<FJWeatherPrecipitationFragment>();

	TestNotNull(TEXT("Built.AtmospherePresent"), BuiltAtmo);
	TestNotNull(TEXT("Built.WindPresent"), BuiltWind);
	TestNotNull(TEXT("Built.PrecipitationPresent"), BuiltPrecip);

	if (BuiltAtmo)
	{
		TestEqual(TEXT("Built.Atmo.SunIntensityMultiplier"), BuiltAtmo->SunIntensityMultiplier, 0.35f, Tol);
		TestEqual(TEXT("Built.Atmo.SkyLightIntensityMultiplier"), BuiltAtmo->SkyLightIntensityMultiplier, 0.65f, Tol);
		TestLinearColorNearlyEqual(*this, TEXT("Built.Atmo.AtmosphereTint"), BuiltAtmo->AtmosphereTint, FLinearColor(0.4f, 0.5f, 0.7f, 1.0f), Tol);
	}
	if (BuiltWind)
	{
		TestEqual(TEXT("Built.Wind.WindDirectionDegrees"), BuiltWind->WindDirectionDegrees, 225.0f, Tol);
		TestEqual(TEXT("Built.Wind.WindSpeed"), BuiltWind->WindSpeed, 18.5f, Tol);
		TestEqual(TEXT("Built.Wind.GustStrength"), BuiltWind->GustStrength, 0.75f, Tol);
	}
	if (BuiltPrecip)
	{
		TestEqual(TEXT("Built.Precip.RainIntensity"), BuiltPrecip->RainIntensity, 0.9f, Tol);
		TestEqual(TEXT("Built.Precip.SnowIntensity"), BuiltPrecip->SnowIntensity, 0.0f, Tol);
		TestEqual(TEXT("Built.Precip.FallSpeedMultiplier"), BuiltPrecip->FallSpeedMultiplier, 1.4f, Tol);
	}

	TestEqual(TEXT("Built.CustomScalar"), Built.GetCustomScalar(CustomScalarTag, -1.0f), 1.75f, Tol);
	TestLinearColorNearlyEqual(*this, TEXT("Built.CustomColor"), Built.GetCustomColor(CustomColorTag, FLinearColor::Black), ExpectedSkyOverride, Tol);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
