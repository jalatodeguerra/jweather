// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DaySequenceConditionTag.h"
#include "GameplayTagContainer.h"
#include "UObject/WeakObjectPtr.h"
#include "JWeatherDaySequenceConditionTag.generated.h"

class UJWeatherWorldSubsystem;
class UWorld;
struct FJWeatherState;

/**
 * DaySequence condition tag that evaluates true when JWeather's active preset tag matches RequiredWeatherTag.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew)
class JWEATHERDAYSEQUENCE_API UJWeatherDaySequenceConditionTag : public UDaySequenceConditionTag
{
	GENERATED_BODY()

public:
	UJWeatherDaySequenceConditionTag();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DaySequence")
	FGameplayTag RequiredWeatherTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|DaySequence")
	bool bRequireExactMatch = false;

	// UDaySequenceConditionTag interface
	virtual bool Evaluate_Implementation() const override;

	// UObject interface
	virtual void BeginDestroy() override;

protected:
	// UDaySequenceConditionTag interface
	virtual void SetupOnConditionValueChanged_Implementation() const override;

private:
	void HandleWeatherStateUpdated(const FJWeatherState& ResolvedState) const;
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources) const;
	void CleanupBindings() const;

	mutable TWeakObjectPtr<UJWeatherWorldSubsystem> CachedWeatherSubsystem;
	mutable FDelegateHandle WeatherStateUpdatedHandle;
	mutable FDelegateHandle WorldCleanupHandle;
	mutable TOptional<bool> LastEvaluatedResult;
};
