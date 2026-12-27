// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class AJWeatherDefaultSkyRig;
class UJWeatherWorldSubsystem;
class UWorld;
struct FJWeatherState;

DECLARE_DELEGATE_RetVal(bool, FJWeatherGetBoolDelegate);
DECLARE_DELEGATE_OneParam(FJWeatherSetBoolDelegate, bool);

/**
 * Pure Slate Level Editor dock panel for authoring and previewing JWeather live
 * in the Editor viewport (automatically targets PIE when active).
 */
class SJWeatherEditorPreviewPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SJWeatherEditorPreviewPanel) {}
		SLATE_EVENT(FJWeatherGetBoolDelegate, OnGetGizmosEnabled)
		SLATE_EVENT(FJWeatherSetBoolDelegate, OnSetGizmosEnabled)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	UWorld* ResolveTargetWorld(bool& OutIsPIE) const;
	UJWeatherWorldSubsystem* ResolveSubsystem() const;
	AJWeatherDefaultSkyRig* ResolveSkyRig(UWorld* World) const;
	FVector GetCameraOrOriginLocation(UWorld* World, bool bIsPIE) const;
	void RequestViewportRedraw() const;
	void FlushModulesImmediate(UJWeatherWorldSubsystem* Subsystem) const;
	bool ApplySkyRigChange(const FText& TransactionLabel, const TFunctionRef<void(AJWeatherDefaultSkyRig&)>& Mutator);

	void ApplyPresetByPath(const FString& AssetObjectPath, const FString& DisplayLabel, float SuggestedTimeOfDayHours = -1.0f);
	void ApplyModifiedState(const TFunctionRef<void(FJWeatherState&)>& Mutator);
	void ApplySurfaceSlider(bool bIsWetness, float NewValue);

	void HandleSpawnStormCell();
	void HandleClearStormCells();
	void HandleTriggerLightning();
	void HandleRandomizeClouds();

	TSharedRef<SWidget> BuildSectionHeader(const FText& Title) const;
	TSharedRef<SWidget> BuildSliderRow(
		const FText& Label,
		float MinValue,
		float MaxValue,
		float Delta,
		int32 MaxFractionalDigits,
		TAttribute<float> ValueAttribute,
		TFunction<void(float)> OnChanged,
		const FText& ToolTipText,
		float MaxSliderValue = -1.0f) const;

	float TransitionDurationSeconds = 2.0f;
	int32 SelectedCloudLayerIndex = 0;
	FText LastActionMessage;

	FJWeatherGetBoolDelegate OnGetGizmosEnabled;
	FJWeatherSetBoolDelegate OnSetGizmosEnabled;
};
