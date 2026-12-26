// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherState.h"
#include "JWeatherPreset.generated.h"

class UCurveFloat;

/**
 * Data asset defining a reusable weather preset and its fragment overrides.
 */
UCLASS(BlueprintType)
class JWEATHERCORE_API UJWeatherPreset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather")
	FGameplayTag PresetTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather", meta = (ClampMin = "0.0"))
	float DefaultTransitionDuration = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather")
	TObjectPtr<UCurveFloat> TransitionCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather", meta = (ExcludeBaseStruct))
	TArray<TInstancedStruct<FJWeatherFragment>> Fragments;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather")
	TMap<FGameplayTag, float> CustomScalars;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "JWeather")
	TMap<FGameplayTag, FLinearColor> CustomColors;

	template <typename T>
	void SetFragment(const T& InFragment)
	{
		static_assert(TIsDerivedFrom<T, FJWeatherFragment>::Value, "T must derive from FJWeatherFragment.");
		const UScriptStruct* StructType = T::StaticStruct();
		if (!StructType || StructType == FJWeatherFragment::StaticStruct())
		{
			return;
		}

		TInstancedStruct<FJWeatherFragment> NewFragment = TInstancedStruct<FJWeatherFragment>::Make<T>(InFragment);

		for (TInstancedStruct<FJWeatherFragment>& Existing : Fragments)
		{
			if (Existing.IsValid() && Existing.GetScriptStruct() == StructType)
			{
				Existing = MoveTemp(NewFragment);
				return;
			}
		}

		Fragments.Add(MoveTemp(NewFragment));
	}

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather")
	FJWeatherState BuildWeatherState() const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};
