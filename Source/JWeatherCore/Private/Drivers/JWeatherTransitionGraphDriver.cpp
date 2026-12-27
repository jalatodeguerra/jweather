// Copyright JWeather. All Rights Reserved.

#include "Drivers/JWeatherTransitionGraphDriver.h"

#include "Curves/CurveFloat.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherDefaultSkyRig.h"

namespace JWeatherGraphDriverHelpers
{
	static float SampleNodeHoldDuration(const FJWeatherTransitionNode* Node, FRandomStream& InOutStream)
	{
		if (!Node)
		{
			return 0.0f;
		}

		const float MinHold = FMath::Max(0.0f, Node->MinHoldDuration);
		const float MaxHold = FMath::Max(MinHold, Node->MaxHoldDuration);
		return InOutStream.FRandRange(MinHold, MaxHold);
	}
}

const FJWeatherTransitionNode* UJWeatherTransitionGraph::FindNodeForPreset(const UJWeatherPreset* Preset) const
{
	if (!Preset)
	{
		return nullptr;
	}

	for (const FJWeatherTransitionNode& Node : Nodes)
	{
		if (Node.Preset == Preset)
		{
			return &Node;
		}
	}

	return nullptr;
}

void UJWeatherTransitionGraphDriver::InitializeDriver_Implementation(UJWeatherWorldSubsystem* InSubsystem)
{
	Super::InitializeDriver_Implementation(InSubsystem);

	ResetFromGraph();
}

void UJWeatherTransitionGraphDriver::TickDriver_Implementation(float DeltaTime)
{
	float RemainingDelta = FMath::IsFinite(DeltaTime) ? FMath::Max(DeltaTime, 0.0f) : 0.0f;
	constexpr int32 MaxPhaseIterations = 16;

	for (int32 Iteration = 0; Iteration < MaxPhaseIterations; ++Iteration)
	{
		if (bIsTransitioning)
		{
			const float RemainingToComplete = FMath::Max(0.0f, ActiveTransitionDuration - TransitionElapsed);
			const bool bCompletesThisStep = (ActiveTransitionDuration <= KINDA_SMALL_NUMBER) || (RemainingDelta >= RemainingToComplete);

			if (bCompletesThisStep)
			{
				RemainingDelta = FMath::Max(0.0f, RemainingDelta - RemainingToComplete);
				bIsTransitioning = false;
				CurrentState = TransitionTargetState;
				CurrentPreset = TargetPreset;
				TargetPreset = nullptr;
				ActiveTransitionCurve = nullptr;
				TransitionElapsed = 0.0f;
				ActiveTransitionDuration = 0.0f;
				ScheduleNextHold();

				if (RemainingDelta <= KINDA_SMALL_NUMBER)
				{
					return;
				}
				continue;
			}

			TransitionElapsed += RemainingDelta;
			const float NormalizedAlpha = FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f);
			const float BlendAlpha = IsValid(ActiveTransitionCurve)
				? FMath::Clamp(ActiveTransitionCurve->GetFloatValue(NormalizedAlpha), 0.0f, 1.0f)
				: NormalizedAlpha;

			CurrentState = FJWeatherState::Blend(TransitionFromState, TransitionTargetState, BlendAlpha);
			return;
		}

		if (!IsValid(TransitionGraph) || !IsValid(CurrentPreset))
		{
			return;
		}

		if (RemainingHoldTime > 0.0f)
		{
			if (RemainingDelta < RemainingHoldTime)
			{
				RemainingHoldTime -= RemainingDelta;
				return;
			}

			RemainingDelta -= RemainingHoldTime;
			RemainingHoldTime = 0.0f;
		}

		if (!TryPickAndStartNextTransition())
		{
			return;
		}

		// Avoid looping forever if graph edges and holds are all zero-duration.
		if (!bIsTransitioning && RemainingHoldTime <= KINDA_SMALL_NUMBER)
		{
			return;
		}
		if (RemainingDelta <= KINDA_SMALL_NUMBER)
		{
			return;
		}
	}
}

void UJWeatherTransitionGraphDriver::EvaluateGlobalWeather_Implementation(FJWeatherState& OutState)
{
	OutState = CurrentState;

	if (bApplySeasonalBias)
	{
		if (const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
		{
			if (const AJWeatherDefaultSkyRig* SkyRig = Cast<AJWeatherDefaultSkyRig>(Subsystem->GetTimeProvider()))
			{
				if (FJWeatherSurfaceFragment* Surface = OutState.FindFragmentMutable<FJWeatherSurfaceFragment>())
				{
					Surface->TemperatureCelsius += SkyRig->GetSeasonalTemperatureOffset();
				}
			}
		}
	}
}

bool UJWeatherTransitionGraphDriver::HandleSetWeatherPreset(UJWeatherPreset* Preset, float TransitionDuration)
{
	ForceTransitionToPreset(Preset, TransitionDuration);
	return true;
}

bool UJWeatherTransitionGraphDriver::HandleSetWeatherStateImmediate(const FJWeatherState& NewState)
{
	bIsTransitioning = false;
	TargetPreset = nullptr;
	ActiveTransitionCurve = nullptr;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	CurrentState = NewState;
	TransitionFromState = NewState;
	TransitionTargetState = NewState;
	return true;
}

void UJWeatherTransitionGraphDriver::SetTransitionGraph(UJWeatherTransitionGraph* InGraph, bool bResetState)
{
	TransitionGraph = InGraph;

	if (bResetState)
	{
		ResetFromGraph();
	}
}

void UJWeatherTransitionGraphDriver::SetRandomSeed(int32 NewSeed)
{
	RandomSeed = NewSeed;
	RandomStream.Initialize(RandomSeed);

	if (!bIsTransitioning && IsValid(TransitionGraph) && IsValid(CurrentPreset))
	{
		ScheduleNextHold();
	}
}

void UJWeatherTransitionGraphDriver::ForceTransitionToPreset(UJWeatherPreset* InTargetPreset, float TransitionDuration)
{
	if (!IsValid(InTargetPreset))
	{
		UE_LOG(LogJWeather, Warning, TEXT("UJWeatherTransitionGraphDriver::ForceTransitionToPreset called with null or invalid preset."));
		return;
	}

	const float EffectiveDuration = (TransitionDuration < 0.0f) ? InTargetPreset->DefaultTransitionDuration : TransitionDuration;
	StartTransition(InTargetPreset, EffectiveDuration);
}

UJWeatherPreset* UJWeatherTransitionGraphDriver::GetCurrentPreset() const
{
	return CurrentPreset;
}

UJWeatherPreset* UJWeatherTransitionGraphDriver::GetTargetPreset() const
{
	return TargetPreset;
}

float UJWeatherTransitionGraphDriver::GetRemainingHoldTime() const
{
	return RemainingHoldTime;
}

EJWeatherSeason UJWeatherTransitionGraphDriver::ResolveActiveSeason() const
{
	if (const UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
	{
		if (const AJWeatherDefaultSkyRig* SkyRig = Cast<AJWeatherDefaultSkyRig>(Subsystem->GetTimeProvider()))
		{
			return SkyRig->GetCurrentSeason();
		}
	}
	return FallbackSeason;
}

TArray<FJWeatherForecastEntry> UJWeatherTransitionGraphDriver::GetWeatherForecast(int32 MaxEntries) const
{
	TArray<FJWeatherForecastEntry> Forecast;
	if (MaxEntries <= 0 || !IsValid(TransitionGraph))
	{
		return Forecast;
	}

	Forecast.Reserve(MaxEntries);

	FRandomStream SimStream = RandomStream;
	const EJWeatherSeason ActiveSeason = ResolveActiveSeason();

	UJWeatherPreset* SimPreset = CurrentPreset;
	float SimOffset = 0.0f;

	if (bIsTransitioning && IsValid(TargetPreset))
	{
		const float RemainingTrans = FMath::Max(0.0f, ActiveTransitionDuration - TransitionElapsed);
		const FJWeatherTransitionNode* TargetNode = TransitionGraph->FindNodeForPreset(TargetPreset);
		const float FirstHold = JWeatherGraphDriverHelpers::SampleNodeHoldDuration(TargetNode, SimStream);

		FJWeatherForecastEntry Entry;
		Entry.Preset = TargetPreset;
		Entry.EstimatedStartOffsetSeconds = 0.0f;
		Entry.EstimatedTransitionDurationSeconds = RemainingTrans;
		Entry.EstimatedHoldDurationSeconds = FirstHold;
		Forecast.Add(Entry);

		SimPreset = TargetPreset;
		SimOffset = RemainingTrans + FirstHold;
	}
	else if (IsValid(SimPreset))
	{
		SimOffset = FMath::Max(0.0f, RemainingHoldTime);
	}
	else
	{
		return Forecast;
	}

	while (Forecast.Num() < MaxEntries && IsValid(SimPreset))
	{
		const FJWeatherTransitionNode* Node = TransitionGraph->FindNodeForPreset(SimPreset);
		float TransDuration = 0.0f;
		const FJWeatherTransitionEdge* SelectedEdge = PickNextEdge(Node, ActiveSeason, SimStream, TransDuration);
		if (!SelectedEdge || !IsValid(SelectedEdge->TargetPreset))
		{
			break;
		}

		const FJWeatherTransitionNode* TargetNode = TransitionGraph->FindNodeForPreset(SelectedEdge->TargetPreset);
		const float HoldDuration = JWeatherGraphDriverHelpers::SampleNodeHoldDuration(TargetNode, SimStream);

		FJWeatherForecastEntry Entry;
		Entry.Preset = SelectedEdge->TargetPreset;
		Entry.EstimatedStartOffsetSeconds = SimOffset;
		Entry.EstimatedTransitionDurationSeconds = TransDuration;
		Entry.EstimatedHoldDurationSeconds = HoldDuration;
		Forecast.Add(Entry);

		SimOffset += TransDuration + HoldDuration;
		SimPreset = SelectedEdge->TargetPreset;
	}

	return Forecast;
}

void UJWeatherTransitionGraphDriver::ResetFromGraph()
{
	RandomStream.Initialize(RandomSeed);

	bIsTransitioning = false;
	TransitionElapsed = 0.0f;
	ActiveTransitionDuration = 0.0f;
	ActiveTransitionCurve = nullptr;
	TargetPreset = nullptr;
	RemainingHoldTime = 0.0f;

	UJWeatherPreset* StartPreset = nullptr;
	if (IsValid(TransitionGraph))
	{
		if (IsValid(TransitionGraph->InitialPreset))
		{
			StartPreset = TransitionGraph->InitialPreset;
		}
		else
		{
			for (const FJWeatherTransitionNode& Node : TransitionGraph->Nodes)
			{
				if (IsValid(Node.Preset))
				{
					StartPreset = Node.Preset;
					break;
				}
			}
		}
	}

	if (IsValid(StartPreset))
	{
		CurrentPreset = StartPreset;
		CurrentState = StartPreset->BuildWeatherState();
		TransitionFromState = CurrentState;
		TransitionTargetState = CurrentState;
		ScheduleNextHold();

		if (UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
		{
			Subsystem->NotifyDriverPresetTransition(nullptr, StartPreset, 0.0f, CurrentState, true, RandomSeed);
		}
	}
	else
	{
		CurrentPreset = nullptr;
		if (UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
		{
			CurrentPreset = Subsystem->GetCurrentPreset();
			CurrentState = Subsystem->GetCurrentGlobalWeather();
		}
		else
		{
			CurrentState.Reset();
		}
		TransitionFromState = CurrentState;
		TransitionTargetState = CurrentState;
	}
}

void UJWeatherTransitionGraphDriver::ScheduleNextHold()
{
	const FJWeatherTransitionNode* Node = IsValid(TransitionGraph)
		? TransitionGraph->FindNodeForPreset(CurrentPreset)
		: nullptr;

	RemainingHoldTime = JWeatherGraphDriverHelpers::SampleNodeHoldDuration(Node, RandomStream);
}

float UJWeatherTransitionGraphDriver::GetEffectiveEdgeWeight(const FJWeatherTransitionEdge& Edge, EJWeatherSeason ActiveSeason) const
{
	if (!IsValid(Edge.TargetPreset) || Edge.Weight <= 0.0f)
	{
		return 0.0f;
	}

	float Multiplier = 1.0f;
	if (bApplySeasonalBias)
	{
		if (const float* FoundMultiplier = Edge.SeasonalWeightMultipliers.Find(ActiveSeason))
		{
			Multiplier = FMath::Max(0.0f, *FoundMultiplier);
		}
	}

	return Edge.Weight * Multiplier;
}

const FJWeatherTransitionEdge* UJWeatherTransitionGraphDriver::PickNextEdge(
	const FJWeatherTransitionNode* Node,
	EJWeatherSeason ActiveSeason,
	FRandomStream& InOutStream,
	float& OutDuration) const
{
	OutDuration = 0.0f;
	if (!Node || Node->OutgoingEdges.IsEmpty())
	{
		return nullptr;
	}

	float TotalWeight = 0.0f;
	for (const FJWeatherTransitionEdge& Edge : Node->OutgoingEdges)
	{
		TotalWeight += GetEffectiveEdgeWeight(Edge, ActiveSeason);
	}

	if (TotalWeight <= 0.0f)
	{
		return nullptr;
	}

	const float Roll = InOutStream.FRandRange(0.0f, TotalWeight);
	float AccumulatedWeight = 0.0f;
	const FJWeatherTransitionEdge* SelectedEdge = nullptr;

	for (const FJWeatherTransitionEdge& Edge : Node->OutgoingEdges)
	{
		const float EffectiveWeight = GetEffectiveEdgeWeight(Edge, ActiveSeason);
		if (EffectiveWeight <= 0.0f)
		{
			continue;
		}

		SelectedEdge = &Edge;
		AccumulatedWeight += EffectiveWeight;
		if (AccumulatedWeight >= Roll)
		{
			break;
		}
	}

	if (!SelectedEdge || !IsValid(SelectedEdge->TargetPreset))
	{
		return nullptr;
	}

	const float MinDuration = FMath::Max(0.0f, SelectedEdge->MinTransitionDuration);
	const float MaxDuration = FMath::Max(MinDuration, SelectedEdge->MaxTransitionDuration);
	OutDuration = InOutStream.FRandRange(MinDuration, MaxDuration);
	return SelectedEdge;
}

bool UJWeatherTransitionGraphDriver::TryPickAndStartNextTransition()
{
	const FJWeatherTransitionNode* Node = IsValid(TransitionGraph)
		? TransitionGraph->FindNodeForPreset(CurrentPreset)
		: nullptr;

	float Duration = 0.0f;
	const FJWeatherTransitionEdge* SelectedEdge = PickNextEdge(Node, ResolveActiveSeason(), RandomStream, Duration);
	if (!SelectedEdge || !IsValid(SelectedEdge->TargetPreset))
	{
		return false;
	}

	StartTransition(SelectedEdge->TargetPreset, Duration);
	return true;
}

void UJWeatherTransitionGraphDriver::StartTransition(UJWeatherPreset* InTargetPreset, float Duration)
{
	if (!IsValid(InTargetPreset))
	{
		return;
	}

	UJWeatherPreset* PreviousPreset = CurrentPreset;
	const FJWeatherState TargetState = InTargetPreset->BuildWeatherState();
	RemainingHoldTime = 0.0f;

	if (Duration <= 0.0f)
	{
		bIsTransitioning = false;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = 0.0f;
		ActiveTransitionCurve = nullptr;
		CurrentPreset = InTargetPreset;
		TargetPreset = nullptr;
		CurrentState = TargetState;
		TransitionFromState = TargetState;
		TransitionTargetState = TargetState;
		ScheduleNextHold();
	}
	else
	{
		TargetPreset = InTargetPreset;
		TransitionFromState = CurrentState;
		TransitionTargetState = TargetState;
		TransitionElapsed = 0.0f;
		ActiveTransitionDuration = Duration;
		ActiveTransitionCurve = InTargetPreset->TransitionCurve;
		bIsTransitioning = true;
	}

	if (UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
	{
		Subsystem->NotifyDriverPresetTransition(PreviousPreset, InTargetPreset, FMath::Max(0.0f, Duration), CurrentState, true, RandomSeed);
	}
}
