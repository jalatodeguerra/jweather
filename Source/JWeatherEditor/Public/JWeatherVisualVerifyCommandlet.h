// Copyright JWeather. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "JWeatherVisualVerifyCommandlet.generated.h"

/**
 * Headless GPU visual verification commandlet that spawns a clean world with AJWeatherDefaultSkyRig,
 * horizon reference geometry, and a fixed USceneCaptureComponent2D camera, and renders paired PNG
 * screenshots across Sky Styles, Mixed Cloud Layers, Shapes x Shaders, Generation Methods,
 * Rendering Modes, Presets, and Time-of-Day/Weather conditions on real Unreal RHI.
 *
 * Usage:
 *   UnrealEditor-Cmd.exe <Project> -run=JWeatherVisualVerify -OutputDir=<AbsoluteOutputDir>
 */
UCLASS()
class JWEATHEREDITOR_API UJWeatherVisualVerifyCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UJWeatherVisualVerifyCommandlet();
	virtual int32 Main(const FString& Params) override;
};
