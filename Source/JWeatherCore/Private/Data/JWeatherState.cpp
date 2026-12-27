// Copyright JWeather. All Rights Reserved.

#include "Data/JWeatherState.h"

const FJWeatherFragment* FJWeatherState::FindFragmentPtr(const UScriptStruct* StructType) const
{
	if (!StructType)
	{
		return nullptr;
	}

	for (const TInstancedStruct<FJWeatherFragment>& Fragment : Fragments)
	{
		if (Fragment.IsValid() && Fragment.GetScriptStruct() == StructType)
		{
			return Fragment.GetPtr<FJWeatherFragment>();
		}
	}

	return nullptr;
}

FJWeatherFragment* FJWeatherState::FindFragmentMutablePtr(const UScriptStruct* StructType)
{
	if (!StructType)
	{
		return nullptr;
	}

	for (TInstancedStruct<FJWeatherFragment>& Fragment : Fragments)
	{
		if (Fragment.IsValid() && Fragment.GetScriptStruct() == StructType)
		{
			return Fragment.GetMutablePtr<FJWeatherFragment>();
		}
	}

	return nullptr;
}

void FJWeatherState::SetFragment(const TInstancedStruct<FJWeatherFragment>& InFragment)
{
	if (!InFragment.IsValid())
	{
		return;
	}

	const UScriptStruct* StructType = InFragment.GetScriptStruct();
	if (!StructType || StructType == FJWeatherFragment::StaticStruct())
	{
		return;
	}

	for (TInstancedStruct<FJWeatherFragment>& Existing : Fragments)
	{
		if (Existing.IsValid() && Existing.GetScriptStruct() == StructType)
		{
			Existing = InFragment;
			return;
		}
	}

	Fragments.Add(InFragment);
}

void FJWeatherState::Reset()
{
	ActivePresetTag = FGameplayTag();
	Fragments.Reset();
	CustomScalars.Reset();
	CustomColors.Reset();
	SurfaceSimState = FJWeatherSurfaceSimState();
	ShelterFactor = 0.0f;
}

FJWeatherState FJWeatherState::Blend(const FJWeatherState& From, const FJWeatherState& To, float Alpha)
{
	const float ClampedAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);

	FJWeatherState Result;
	Result.ActivePresetTag = (ClampedAlpha >= 0.5f) ? To.ActivePresetTag : From.ActivePresetTag;
	Result.SurfaceSimState = FJWeatherSurfaceSimState::Lerp(From.SurfaceSimState, To.SurfaceSimState, ClampedAlpha);
	Result.ShelterFactor = FMath::Lerp(From.ShelterFactor, To.ShelterFactor, ClampedAlpha);
	Result.Fragments.Reserve(FMath::Max(From.Fragments.Num(), To.Fragments.Num()));

	for (const TInstancedStruct<FJWeatherFragment>& FromFragment : From.Fragments)
	{
		if (!FromFragment.IsValid())
		{
			continue;
		}

		const UScriptStruct* StructType = FromFragment.GetScriptStruct();
		if (!StructType || StructType == FJWeatherFragment::StaticStruct())
		{
			continue;
		}

		TInstancedStruct<FJWeatherFragment> BlendedFragment = FromFragment;
		FJWeatherFragment* BlendedPtr = BlendedFragment.GetMutablePtr<FJWeatherFragment>();
		if (!BlendedPtr)
		{
			continue;
		}

		if (const FJWeatherFragment* ToPtr = To.FindFragmentPtr(StructType))
		{
			BlendedPtr->BlendWith(*ToPtr, ClampedAlpha);
		}
		else
		{
			TInstancedStruct<FJWeatherFragment> DefaultTarget;
			DefaultTarget.InitializeAsScriptStruct(StructType);
			if (const FJWeatherFragment* DefaultPtr = DefaultTarget.GetPtr<FJWeatherFragment>())
			{
				BlendedPtr->BlendWith(*DefaultPtr, ClampedAlpha);
			}
		}

		if (Result.FindFragmentPtr(StructType) == nullptr)
		{
			Result.Fragments.Add(MoveTemp(BlendedFragment));
		}
		else
		{
			Result.SetFragment(BlendedFragment);
		}
	}

	for (const TInstancedStruct<FJWeatherFragment>& ToFragment : To.Fragments)
	{
		if (!ToFragment.IsValid())
		{
			continue;
		}

		const UScriptStruct* StructType = ToFragment.GetScriptStruct();
		if (!StructType || StructType == FJWeatherFragment::StaticStruct())
		{
			continue;
		}

		if (From.FindFragmentPtr(StructType) != nullptr)
		{
			continue;
		}

		const FJWeatherFragment* ToPtr = ToFragment.GetPtr<FJWeatherFragment>();
		if (!ToPtr)
		{
			continue;
		}

		TInstancedStruct<FJWeatherFragment> BlendedFragment;
		BlendedFragment.InitializeAsScriptStruct(StructType);
		if (FJWeatherFragment* BlendedPtr = BlendedFragment.GetMutablePtr<FJWeatherFragment>())
		{
			BlendedPtr->BlendWith(*ToPtr, ClampedAlpha);
			if (Result.FindFragmentPtr(StructType) == nullptr)
			{
				Result.Fragments.Add(MoveTemp(BlendedFragment));
			}
			else
			{
				Result.SetFragment(BlendedFragment);
			}
		}
	}

	for (const TPair<FGameplayTag, float>& Pair : From.CustomScalars)
	{
		const float ToValue = To.GetCustomScalar(Pair.Key, 0.0f);
		Result.CustomScalars.Add(Pair.Key, FMath::Lerp(Pair.Value, ToValue, ClampedAlpha));
	}
	for (const TPair<FGameplayTag, float>& Pair : To.CustomScalars)
	{
		if (!Result.CustomScalars.Contains(Pair.Key))
		{
			Result.CustomScalars.Add(Pair.Key, FMath::Lerp(0.0f, Pair.Value, ClampedAlpha));
		}
	}

	for (const TPair<FGameplayTag, FLinearColor>& Pair : From.CustomColors)
	{
		const FLinearColor ToColor = To.GetCustomColor(Pair.Key, FLinearColor::Transparent);
		Result.CustomColors.Add(Pair.Key, FMath::Lerp(Pair.Value, ToColor, ClampedAlpha));
	}
	for (const TPair<FGameplayTag, FLinearColor>& Pair : To.CustomColors)
	{
		if (!Result.CustomColors.Contains(Pair.Key))
		{
			Result.CustomColors.Add(Pair.Key, FMath::Lerp(FLinearColor::Transparent, Pair.Value, ClampedAlpha));
		}
	}

	return Result;
}

void FJWeatherState::ApplyOverlay(const FJWeatherState& Overlay, float Weight)
{
	const float ClampedWeight = FMath::Clamp(Weight, 0.0f, 1.0f);
	if (ClampedWeight <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	for (const TInstancedStruct<FJWeatherFragment>& OverlayFragment : Overlay.Fragments)
	{
		if (!OverlayFragment.IsValid())
		{
			continue;
		}

		const UScriptStruct* StructType = OverlayFragment.GetScriptStruct();
		if (!StructType || StructType == FJWeatherFragment::StaticStruct())
		{
			continue;
		}

		const FJWeatherFragment* OverlayPtr = OverlayFragment.GetPtr<FJWeatherFragment>();
		if (!OverlayPtr)
		{
			continue;
		}

		if (FJWeatherFragment* ExistingPtr = FindFragmentMutablePtr(StructType))
		{
			ExistingPtr->OverlayWith(*OverlayPtr, ClampedWeight);
		}
		else
		{
			TInstancedStruct<FJWeatherFragment> NewFragment;
			NewFragment.InitializeAsScriptStruct(StructType);
			if (FJWeatherFragment* NewPtr = NewFragment.GetMutablePtr<FJWeatherFragment>())
			{
				NewPtr->OverlayWith(*OverlayPtr, ClampedWeight);
				Fragments.Add(MoveTemp(NewFragment));
			}
		}
	}

	for (const TPair<FGameplayTag, float>& Pair : Overlay.CustomScalars)
	{
		const float CurrentValue = GetCustomScalar(Pair.Key, 0.0f);
		CustomScalars.FindOrAdd(Pair.Key) = FMath::Lerp(CurrentValue, Pair.Value, ClampedWeight);
	}

	for (const TPair<FGameplayTag, FLinearColor>& Pair : Overlay.CustomColors)
	{
		const FLinearColor CurrentColor = GetCustomColor(Pair.Key, FLinearColor::Transparent);
		CustomColors.FindOrAdd(Pair.Key) = FMath::Lerp(CurrentColor, Pair.Value, ClampedWeight);
	}
}

float FJWeatherState::GetCustomScalar(FGameplayTag Tag, float DefaultValue) const
{
	if (const float* Found = CustomScalars.Find(Tag))
	{
		return *Found;
	}
	return DefaultValue;
}

FLinearColor FJWeatherState::GetCustomColor(FGameplayTag Tag, FLinearColor DefaultValue) const
{
	if (const FLinearColor* Found = CustomColors.Find(Tag))
	{
		return *Found;
	}
	return DefaultValue;
}
