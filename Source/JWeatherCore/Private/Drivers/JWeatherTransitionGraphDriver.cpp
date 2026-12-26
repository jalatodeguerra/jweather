// Copyright JWeather. All Rights Reserved.

#include "Drivers/JWeatherTransitionGraphDriver.h"

#include "Curves/CurveFloat.h"
#include "Data/JWeatherPreset.h"
#include "JWeatherLog.h"
#include "Subsystem/JWeatherWorldSubsystem.h"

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
	const float SafeDelta = FMath::Max(DeltaTime, 0.0f);

	if (bIsTransitioning)
	{
		TransitionElapsed += SafeDelta;
		const float NormalizedAlpha = (ActiveTransitionDuration > KINDA_SMALL_NUMBER)
			? FMath::Clamp(TransitionElapsed / ActiveTransitionDuration, 0.0f, 1.0f)
			: 1.0f;
		const float BlendAlpha = IsValid(ActiveTransitionCurve)
			? FMath::Clamp(ActiveTransitionCurve->GetFloatValue(NormalizedAlpha), 0.0f, 1.0f)
			: NormalizedAlpha;

		CurrentState = FJWeatherState::Blend(TransitionFromState, TransitionTargetState, BlendAlpha);

		if (NormalizedAlpha >= 1.0f)
		{
			bIsTransitioning = false;
			CurrentState = TransitionTargetState;
			CurrentPreset = TargetPreset;
			TargetPreset = nullptr;
			ActiveTransitionCurve = nullptr;
			TransitionElapsed = 0.0f;
			ActiveTransitionDuration = 0.0f;
			ScheduleNextHold();
		}

		return;
	}

	if (!IsValid(TransitionGraph) || !IsValid(CurrentPreset))
	{
		return;
	}

	if (RemainingHoldTime > 0.0f)
	{
		RemainingHoldTime = FMath::Max(0.0f, RemainingHoldTime - SafeDelta);
	}

	if (RemainingHoldTime <= 0.0f)
	{
		TryPickAndStartNextTransition();
	}
}

void UJWeatherTransitionGraphDriver::EvaluateGlobalWeather_Implementation(FJWeatherState& OutState)
{
	OutState = CurrentState;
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
	}
	else
	{
		CurrentPreset = nullptr;
		if (UJWeatherWorldSubsystem* Subsystem = WeatherSubsystem.Get())
		{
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

	if (!Node)
	{
		RemainingHoldTime = 0.0f;
		return;
	}

	const float MinHold = FMath::Max(0.0f, Node->MinHoldDuration);
	const float MaxHold = FMath::Max(MinHold, Node->MaxHoldDuration);
	RemainingHoldTime = RandomStream.FRandRange(MinHold, MaxHold);
}

bool UJWeatherTransitionGraphDriver::TryPickAndStartNextTransition()
{
	const FJWeatherTransitionNode* Node = IsValid(TransitionGraph)
		? TransitionGraph->FindNodeForPreset(CurrentPreset)
		: nullptr;

	if (!Node || Node->OutgoingEdges.IsEmpty())
	{
		return false;
	}

	float TotalWeight = 0.0f;
	for (const FJWeatherTransitionEdge& Edge : Node->OutgoingEdges)
	{
		if (IsValid(Edge.TargetPreset) && Edge.Weight > 0.0f)
		{
			TotalWeight += Edge.Weight;
		}
	}

	if (TotalWeight <= 0.0f)
	{
		return false;
	}

	const float Roll = RandomStream.FRandRange(0.0f, TotalWeight);
	float AccumulatedWeight = 0.0f;
	const FJWeatherTransitionEdge* SelectedEdge = nullptr;

	for (const FJWeatherTransitionEdge& Edge : Node->OutgoingEdges)
	{
		if (!IsValid(Edge.TargetPreset) || Edge.Weight <= 0.0f)
		{
			continue;
		}

		SelectedEdge = &Edge;
		AccumulatedWeight += Edge.Weight;
		if (AccumulatedWeight >= Roll)
		{
			break;
		}
	}

	if (!SelectedEdge || !IsValid(SelectedEdge->TargetPreset))
	{
		return false;
	}

	const float MinDuration = FMath::Max(0.0f, SelectedEdge->MinTransitionDuration);
	const float MaxDuration = FMath::Max(MinDuration, SelectedEdge->MaxTransitionDuration);
	const float Duration = RandomStream.FRandRange(MinDuration, MaxDuration);

	StartTransition(SelectedEdge->TargetPreset, Duration);
	return true;
}

void UJWeatherTransitionGraphDriver::StartTransition(UJWeatherPreset* InTargetPreset, float Duration)
{
	if (!IsValid(InTargetPreset))
	{
		return;
	}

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
}
