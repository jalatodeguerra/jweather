// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherTypes.h"
#include "JWeatherState.generated.h"

/**
 * Complete evaluated weather state composed of polymorphic weather fragments and custom parameters.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather")
	FGameplayTag ActivePresetTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ExcludeBaseStruct))
	TArray<TInstancedStruct<FJWeatherFragment>> Fragments;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather")
	TMap<FGameplayTag, float> CustomScalars;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather")
	TMap<FGameplayTag, FLinearColor> CustomColors;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather")
	FJWeatherSurfaceSimState SurfaceSimState;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShelterFactor = 0.0f;

	template <typename T>
	const T* FindFragment() const
	{
		static_assert(TIsDerivedFrom<T, FJWeatherFragment>::Value, "T must derive from FJWeatherFragment.");
		return static_cast<const T*>(FindFragmentPtr(T::StaticStruct()));
	}

	template <typename T>
	T* FindFragmentMutable()
	{
		static_assert(TIsDerivedFrom<T, FJWeatherFragment>::Value, "T must derive from FJWeatherFragment.");
		return static_cast<T*>(FindFragmentMutablePtr(T::StaticStruct()));
	}

	template <typename T>
	T& FindOrAddFragment()
	{
		static_assert(TIsDerivedFrom<T, FJWeatherFragment>::Value, "T must derive from FJWeatherFragment.");
		if (T* Existing = FindFragmentMutable<T>())
		{
			return *Existing;
		}
		TInstancedStruct<FJWeatherFragment> NewFragment;
		NewFragment.InitializeAs<T>();
		Fragments.Add(MoveTemp(NewFragment));
		return *Fragments.Last().GetMutablePtr<T>();
	}

	const FJWeatherFragment* FindFragmentPtr(const UScriptStruct* StructType) const;
	FJWeatherFragment* FindFragmentMutablePtr(const UScriptStruct* StructType);
	void SetFragment(const TInstancedStruct<FJWeatherFragment>& InFragment);
	void Reset();

	/**
	 * Blends all fragments, custom parameters, surface simulation state, and shelter factor between From and To.
	 */
	static FJWeatherState Blend(const FJWeatherState& From, const FJWeatherState& To, float Alpha);

	/**
	 * Partially layers only the fragments and custom parameters present in Overlay onto this state by Weight.
	 */
	void ApplyOverlay(const FJWeatherState& Overlay, float Weight);

	float GetCustomScalar(FGameplayTag Tag, float DefaultValue = 0.0f) const;
	FLinearColor GetCustomColor(FGameplayTag Tag, FLinearColor DefaultValue = FLinearColor::Black) const;
};
