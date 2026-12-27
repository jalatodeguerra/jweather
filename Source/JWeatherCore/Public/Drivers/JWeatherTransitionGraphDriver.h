// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/JWeatherState.h"
#include "Drivers/JWeatherDriver.h"
#include "Engine/DataAsset.h"
#include "Math/RandomStream.h"
#include "Time/JWeatherCalendarTypes.h"
#include "UObject/ObjectPtr.h"
#include "JWeatherTransitionGraphDriver.generated.h"

class UCurveFloat;
class UJWeatherPreset;
class UJWeatherWorldSubsystem;

/**
 * Weighted outgoing edge from a transition graph node to a target weather preset.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherTransitionEdge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TObjectPtr<UJWeatherPreset> TargetPreset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph", meta = (ClampMin = "0.0"))
	float MinTransitionDuration = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph", meta = (ClampMin = "0.0"))
	float MaxTransitionDuration = 25.0f;

	/** Optional per-season multipliers applied to Weight when seasonal bias is enabled (defaults to 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TMap<EJWeatherSeason, float> SeasonalWeightMultipliers;
};

/**
 * Node in a weather transition graph defining hold duration range and weighted outgoing edges.
 */
USTRUCT(BlueprintType)
struct JWEATHERCORE_API FJWeatherTransitionNode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TObjectPtr<UJWeatherPreset> Preset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph", meta = (ClampMin = "0.0"))
	float MinHoldDuration = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph", meta = (ClampMin = "0.0"))
	float MaxHoldDuration = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TArray<FJWeatherTransitionEdge> OutgoingEdges;
};

/**
 * Data asset defining a deterministic Markov-style graph of weather preset transitions.
 */
UCLASS(BlueprintType)
class JWEATHERCORE_API UJWeatherTransitionGraph : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TObjectPtr<UJWeatherPreset> InitialPreset = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TArray<FJWeatherTransitionNode> Nodes;

	const FJWeatherTransitionNode* FindNodeForPreset(const UJWeatherPreset* Preset) const;
};

/**
 * Weather driver that walks a UJWeatherTransitionGraph deterministically using a seeded FRandomStream.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class JWEATHERCORE_API UJWeatherTransitionGraphDriver : public UJWeatherDriver
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	TObjectPtr<UJWeatherTransitionGraph> TransitionGraph;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	int32 RandomSeed = 1337;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	bool bApplySeasonalBias = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "JWeather|Driver|Graph")
	EJWeatherSeason FallbackSeason = EJWeatherSeason::Spring;

	virtual void InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem) override;
	virtual void TickDriver_Implementation(float DeltaTime) override;
	virtual void EvaluateGlobalWeather_Implementation(FJWeatherState& OutState) override;
	virtual bool HandleSetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration) override;
	virtual bool HandleSetWeatherStateImmediate(const FJWeatherState& NewState) override;

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Graph")
	void SetTransitionGraph(UJWeatherTransitionGraph* InGraph, bool bResetState = true);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Graph")
	void SetRandomSeed(int32 NewSeed);

	UFUNCTION(BlueprintCallable, Category = "JWeather|Driver|Graph")
	void ForceTransitionToPreset(UJWeatherPreset* TargetPreset, float TransitionDuration = -1.0f);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Graph")
	UJWeatherPreset* GetCurrentPreset() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Graph")
	UJWeatherPreset* GetTargetPreset() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Graph")
	float GetRemainingHoldTime() const;

	/** Resolves the active season from the subsystem's AJWeatherDefaultSkyRig time provider, or FallbackSeason. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Graph")
	EJWeatherSeason ResolveActiveSeason() const;

	/** Deterministically simulates upcoming transitions without mutating RandomStream or live driver state. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "JWeather|Driver|Graph")
	TArray<FJWeatherForecastEntry> GetWeatherForecast(int32 MaxEntries = 3) const;

private:
	void ResetFromGraph();
	void ScheduleNextHold();
	bool TryPickAndStartNextTransition();
	void StartTransition(UJWeatherPreset* InTargetPreset, float Duration);
	float GetEffectiveEdgeWeight(const FJWeatherTransitionEdge& Edge, EJWeatherSeason ActiveSeason) const;
	const FJWeatherTransitionEdge* PickNextEdge(
		const FJWeatherTransitionNode* Node,
		EJWeatherSeason ActiveSeason,
		FRandomStream& InOutStream,
		float& OutDuration) const;

	UPROPERTY(Transient)
	TObjectPtr<UJWeatherPreset> CurrentPreset;

	UPROPERTY(Transient)
	TObjectPtr<UJWeatherPreset> TargetPreset;

	UPROPERTY(Transient)
	TObjectPtr<UCurveFloat> ActiveTransitionCurve;

	UPROPERTY(Transient)
	FJWeatherState CurrentState;

	UPROPERTY(Transient)
	FJWeatherState TransitionFromState;

	UPROPERTY(Transient)
	FJWeatherState TransitionTargetState;

	FRandomStream RandomStream;
	float RemainingHoldTime = 0.0f;
	float TransitionElapsed = 0.0f;
	float ActiveTransitionDuration = 0.0f;
	bool bIsTransitioning = false;
};
