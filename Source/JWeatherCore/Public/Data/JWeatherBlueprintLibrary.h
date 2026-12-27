// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"
#include "JWeatherBlueprintLibrary.generated.h"

/**
 * Blueprint helper library for blending, layering, and inspecting FJWeatherState values.
 */
UCLASS()
class JWEATHERCORE_API UJWeatherBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "JWeather|State")
	static FJWeatherState BlendWeatherStates(const FJWeatherState& From, const FJWeatherState& To, float Alpha);

	UFUNCTION(BlueprintCallable, Category = "JWeather|State")
	static void ApplyWeatherOverlay(UPARAM(ref) FJWeatherState& Target, const FJWeatherState& Overlay, float Weight);

	UFUNCTION(BlueprintPure, Category = "JWeather|State")
	static float GetWeatherCustomScalar(const FJWeatherState& State, FGameplayTag Tag, float DefaultValue = 0.0f);

	UFUNCTION(BlueprintPure, Category = "JWeather|State")
	static FLinearColor GetWeatherCustomColor(const FJWeatherState& State, FGameplayTag Tag, FLinearColor DefaultValue = FLinearColor::Black);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetAtmosphereFragment(const FJWeatherState& State, FJWeatherAtmosphereFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetCloudFragment(const FJWeatherState& State, FJWeatherCloudFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetFogFragment(const FJWeatherState& State, FJWeatherFogFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetPrecipitationFragment(const FJWeatherState& State, FJWeatherPrecipitationFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetWindFragment(const FJWeatherState& State, FJWeatherWindFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetSurfaceFragment(const FJWeatherState& State, FJWeatherSurfaceFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetAudioFragment(const FJWeatherState& State, FJWeatherAudioFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetLightningFragment(const FJWeatherState& State, FJWeatherLightningFragment& OutFragment);

	UFUNCTION(BlueprintPure, Category = "JWeather|Fragments")
	static bool GetStylizedFragment(const FJWeatherState& State, FJWeatherStylizedFragment& OutFragment);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static void SetSkyStylePreservingClouds(UPARAM(ref) FJWeatherState& State, EJWeatherSkyStyle NewSkyStyle);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static void SetCloudRenderMode(UPARAM(ref) FJWeatherState& State, EJWeatherCloudRenderMode NewRenderMode);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static void SetCloudLayerShape(UPARAM(ref) FJWeatherState& State, int32 LayerIndex, EJWeatherCloudShape NewShape);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static void SetCloudLayerShader(UPARAM(ref) FJWeatherState& State, int32 LayerIndex, EJWeatherCloudShader NewShader);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static void SetCloudLayerGenerationMethod(UPARAM(ref) FJWeatherState& State, int32 LayerIndex, EJWeatherCloudGenerationMethod NewMethod);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Stylized")
	static int32 AddOrUpdateCloudLayer(UPARAM(ref) FJWeatherState& State, int32 LayerIndex, const FJWeatherCloudLayerConfig& LayerConfig);

	UFUNCTION(BlueprintPure, Category = "JWeather|Stylized")
	static EJWeatherSkyStyle GetEffectiveSkyStyle(const FJWeatherState& State);
};
