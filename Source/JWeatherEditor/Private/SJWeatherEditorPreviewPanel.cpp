// Copyright JWeather. All Rights Reserved.

#include "SJWeatherEditorPreviewPanel.h"

#include "Camera/PlayerCameraManager.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherState.h"
#include "Data/JWeatherTypes.h"
#include "Drivers/JWeatherManualDriver.h"
#include "Editor.h"
#include "Editor/EditorEngine.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LevelEditorViewport.h"
#include "Modules/JWeatherModule.h"
#include "Modules/JWeatherPrecipitationFXModule.h"
#include "Modules/JWeatherSkyAtmosphereModule.h"
#include "ScopedTransaction.h"
#include "Spatial/JWeatherStormCell.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Subsystem/JWeatherWorldSubsystem.h"
#include "Time/JWeatherCalendarTypes.h"
#include "Time/JWeatherDefaultSkyRig.h"
#include "Time/JWeatherTimeProvider.h"
#include "UObject/Script.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/SoftObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SJWeatherEditorPreviewPanel"

namespace JWeatherPreviewPanelInternal
{
	struct FPresetButtonDef
	{
		const TCHAR* Label;
		const TCHAR* AssetPath;
		float SuggestedTimeOfDayHours = -1.0f;
	};

	static const FPresetButtonDef StarterPresets[] =
	{
		{ TEXT("Clear"),        TEXT("/JWeather/Presets/DA_JWeather_Clear.DA_JWeather_Clear"),               -1.0f },
		{ TEXT("Overcast"),     TEXT("/JWeather/Presets/DA_JWeather_Overcast.DA_JWeather_Overcast"),         -1.0f },
		{ TEXT("Rain"),         TEXT("/JWeather/Presets/DA_JWeather_Rain.DA_JWeather_Rain"),                 -1.0f },
		{ TEXT("Thunderstorm"), TEXT("/JWeather/Presets/DA_JWeather_Thunderstorm.DA_JWeather_Thunderstorm"), -1.0f },
		{ TEXT("Heavy Snow"),   TEXT("/JWeather/Presets/DA_JWeather_HeavySnow.DA_JWeather_HeavySnow"),       -1.0f },
		{ TEXT("Foggy"),        TEXT("/JWeather/Presets/DA_JWeather_Foggy.DA_JWeather_Foggy"),               -1.0f },
	};

	static const FPresetButtonDef StylizedPresets[] =
	{
		{ TEXT("Anime Summer"),      TEXT("/JWeather/Presets/DA_JWeather_AnimeSummer.DA_JWeather_AnimeSummer"),           11.0f },
		{ TEXT("Cartoon Adventure"), TEXT("/JWeather/Presets/DA_JWeather_CartoonAdventure.DA_JWeather_CartoonAdventure"), 10.5f },
		{ TEXT("Fantasy Sunset"),    TEXT("/JWeather/Presets/DA_JWeather_FantasySunset.DA_JWeather_FantasySunset"),       17.6f },
		{ TEXT("Anime Storm"),       TEXT("/JWeather/Presets/DA_JWeather_AnimeStorm.DA_JWeather_AnimeStorm"),             14.0f },
		{ TEXT("Minimalist"),        TEXT("/JWeather/Presets/DA_JWeather_Minimalist.DA_JWeather_Minimalist"),             11.5f },
		{ TEXT("Anime Clear"),       TEXT("/JWeather/Presets/DA_JWeather_AnimeClear.DA_JWeather_AnimeClear"),             -1.0f },
		{ TEXT("Anime Sunset"),      TEXT("/JWeather/Presets/DA_JWeather_AnimeSunset.DA_JWeather_AnimeSunset"),           17.4f },
		{ TEXT("Toon Storm"),        TEXT("/JWeather/Presets/DA_JWeather_ToonStorm.DA_JWeather_ToonStorm"),               -1.0f },
		{ TEXT("Starry Night"),      TEXT("/JWeather/Presets/DA_JWeather_StarryNight.DA_JWeather_StarryNight"),            0.0f },
		{ TEXT("Rainbow"),           TEXT("/JWeather/Presets/DA_JWeather_AfterRainRainbow.DA_JWeather_AfterRainRainbow"), 16.0f },
	};

	struct FSkyStyleButtonDef { const TCHAR* Label; EJWeatherSkyStyle Style; };
	static const FSkyStyleButtonDef SkyStyleButtons[] =
	{
		{ TEXT("Physical"),   EJWeatherSkyStyle::Physical },
		{ TEXT("Anime"),      EJWeatherSkyStyle::Anime },
		{ TEXT("Toon"),       EJWeatherSkyStyle::Toon },
		{ TEXT("Cel Sky"),    EJWeatherSkyStyle::CelSky },
		{ TEXT("Gradient"),   EJWeatherSkyStyle::Gradient },
		{ TEXT("Fantasy"),    EJWeatherSkyStyle::Fantasy },
		{ TEXT("Minimalist"), EJWeatherSkyStyle::Minimalist },
	};

	struct FRenderModeButtonDef { const TCHAR* Label; EJWeatherCloudRenderMode Mode; };
	static const FRenderModeButtonDef RenderModeButtons[] =
	{
		{ TEXT("2D Layers"),   EJWeatherCloudRenderMode::Procedural2DLayers },
		{ TEXT("Stylized 3D"), EJWeatherCloudRenderMode::Stylized3D },
		{ TEXT("Volumetric"),  EJWeatherCloudRenderMode::Volumetric },
	};

	struct FCloudShapeButtonDef { const TCHAR* Label; EJWeatherCloudShape Shape; };
	static const FCloudShapeButtonDef CloudShapeButtons[] =
	{
		{ TEXT("Cotton"),       EJWeatherCloudShape::Cotton },
		{ TEXT("Bubble"),       EJWeatherCloudShape::Bubble },
		{ TEXT("Cumulus"),      EJWeatherCloudShape::ClassicCumulus },
		{ TEXT("Towering"),     EJWeatherCloudShape::ToweringCumulus },
		{ TEXT("Cumulonimbus"), EJWeatherCloudShape::Cumulonimbus },
		{ TEXT("Stratus"),      EJWeatherCloudShape::Stratus },
		{ TEXT("Stratocum."),   EJWeatherCloudShape::Stratocumulus },
		{ TEXT("Altocumulus"),  EJWeatherCloudShape::Altocumulus },
		{ TEXT("Cirrus"),       EJWeatherCloudShape::Cirrus },
		{ TEXT("Lenticular"),   EJWeatherCloudShape::Lenticular },
		{ TEXT("Ribbon"),       EJWeatherCloudShape::Ribbon },
		{ TEXT("Spiral"),       EJWeatherCloudShape::Spiral },
		{ TEXT("Float Island"), EJWeatherCloudShape::FloatingIslands },
		{ TEXT("Cloud Sea"),    EJWeatherCloudShape::CloudSea },
	};

	struct FCloudShaderButtonDef { const TCHAR* Label; EJWeatherCloudShader Shader; };
	static const FCloudShaderButtonDef CloudShaderButtons[] =
	{
		{ TEXT("Realistic"),   EJWeatherCloudShader::Realistic },
		{ TEXT("Anime"),       EJWeatherCloudShader::Anime },
		{ TEXT("Cel Shading"), EJWeatherCloudShader::CelShading },
		{ TEXT("Soft Toon"),   EJWeatherCloudShader::SoftToon },
		{ TEXT("Flat Toon"),   EJWeatherCloudShader::FlatToon },
		{ TEXT("Outlined"),    EJWeatherCloudShader::Outlined },
		{ TEXT("Rim Light"),   EJWeatherCloudShader::RimLight },
		{ TEXT("Gradient"),    EJWeatherCloudShader::Gradient },
		{ TEXT("Low Poly"),    EJWeatherCloudShader::LowPoly },
		{ TEXT("Posterized"),  EJWeatherCloudShader::Posterized },
	};

	struct FGenMethodButtonDef { const TCHAR* Label; EJWeatherCloudGenerationMethod Method; };
	static const FGenMethodButtonDef GenMethodButtons[] =
	{
		{ TEXT("Perlin"),        EJWeatherCloudGenerationMethod::Perlin },
		{ TEXT("fBm"),           EJWeatherCloudGenerationMethod::FractalNoise },
		{ TEXT("Worley"),        EJWeatherCloudGenerationMethod::WorleyVoronoi },
		{ TEXT("Perlin-Worley"), EJWeatherCloudGenerationMethod::PerlinWorley },
		{ TEXT("Metaballs"),     EJWeatherCloudGenerationMethod::Metaballs },
		{ TEXT("SDF"),           EJWeatherCloudGenerationMethod::SignedDistanceField },
		{ TEXT("Mesh Disp"),     EJWeatherCloudGenerationMethod::MeshDisplacement },
		{ TEXT("Cell Auto"),     EJWeatherCloudGenerationMethod::CellularAutomata },
		{ TEXT("Voxels"),        EJWeatherCloudGenerationMethod::VoxelVolumes },
	};

	struct FCloudTypeButtonDef
	{
		const TCHAR* Label;
		EJWeatherCloudType CloudType;
		float CumulusWeight;
		float ToweringWeight;
		float MackerelWeight;
		float CirrusCoverage;
		float StratusWeight;
		float AnvilStormWeight;
		float LenticularWeight;
	};

	static const FCloudTypeButtonDef CloudTypeButtons[] =
	{
		//                                                           Cumulus Towering Mackerel Cirrus Stratus Anvil  Lenticular
		{ TEXT("Cumulus"),  EJWeatherCloudType::Cumulus,              1.00f,  0.00f,   0.10f,  0.20f,  0.00f, 0.00f, 0.00f },
		{ TEXT("Tower"),    EJWeatherCloudType::ToweringCumulonimbus, 0.35f,  1.00f,   0.10f,  0.30f,  0.15f, 0.75f, 0.00f },
		{ TEXT("Mackerel"), EJWeatherCloudType::AltocumulusMackerel,  0.15f,  0.00f,   1.00f,  0.35f,  0.00f, 0.00f, 0.00f },
		{ TEXT("Cirrus"),   EJWeatherCloudType::CirrusWisps,          0.10f,  0.00f,   0.20f,  1.00f,  0.00f, 0.00f, 0.35f },
		{ TEXT("Stratus"),  EJWeatherCloudType::StratusOvercast,      0.10f,  0.00f,   0.15f,  0.00f,  1.00f, 0.00f, 0.00f },
	};

	struct FSkyboxButtonDef
	{
		const TCHAR* Label;
		const TCHAR* TexturePath; // nullptr = Off (Procedural)
	};

	static const FSkyboxButtonDef SkyboxButtons[] =
	{
		{ TEXT("Off (Procedural)"), nullptr },
		{ TEXT("Anime Day"),        TEXT("/JWeather/Skyboxes/T_JWeather_Skybox_AnimeDay.T_JWeather_Skybox_AnimeDay") },
		{ TEXT("Anime Sunset"),     TEXT("/JWeather/Skyboxes/T_JWeather_Skybox_AnimeSunset.T_JWeather_Skybox_AnimeSunset") },
		{ TEXT("Starry Cosmos"),    TEXT("/JWeather/Skyboxes/T_JWeather_Skybox_StarryCosmos.T_JWeather_Skybox_StarryCosmos") },
	};

	static FText SeasonToText(const EJWeatherSeason Season)
	{
		switch (Season)
		{
		case EJWeatherSeason::Spring: return LOCTEXT("SeasonSpring", "Spring");
		case EJWeatherSeason::Summer: return LOCTEXT("SeasonSummer", "Summer");
		case EJWeatherSeason::Autumn: return LOCTEXT("SeasonAutumn", "Autumn");
		case EJWeatherSeason::Winter: return LOCTEXT("SeasonWinter", "Winter");
		default:                      return LOCTEXT("SeasonUnknown", "Unknown");
		}
	}

	struct FQuickTimeButtonDef
	{
		const TCHAR* Label;
		float Hours;
	};

	static const FQuickTimeButtonDef QuickTimeButtons[] =
	{
		{ TEXT("Dawn 6:00"),    6.0f },
		{ TEXT("Noon 12:00"),   12.0f },
		{ TEXT("Sunset 18:15"), 18.25f },
		{ TEXT("Night 0:00"),   0.0f },
	};

	static FText MoonPhaseToText(const float RawPhase)
	{
		const float Phase = FMath::Clamp(RawPhase, 0.0f, 1.0f);
		if (Phase >= 0.90f)
		{
			return LOCTEXT("MoonPhaseFull", "Full");
		}
		if (Phase >= 0.62f)
		{
			return LOCTEXT("MoonPhaseGibbous", "Gibbous");
		}
		if (Phase >= 0.38f)
		{
			return LOCTEXT("MoonPhaseHalf", "Half");
		}
		if (Phase >= 0.08f)
		{
			return LOCTEXT("MoonPhaseCrescent", "Crescent");
		}
		return LOCTEXT("MoonPhaseNew", "New");
	}

	static constexpr const TCHAR* ThunderstormPresetPath = TEXT("/JWeather/Presets/DA_JWeather_Thunderstorm.DA_JWeather_Thunderstorm");
}

void SJWeatherEditorPreviewPanel::Construct(const FArguments& InArgs)
{
	OnGetGizmosEnabled = InArgs._OnGetGizmosEnabled;
	OnSetGizmosEnabled = InArgs._OnSetGizmosEnabled;
	LastActionMessage = LOCTEXT("ReadyStatus", "Ready.");

	auto BuildPresetGrid = [this](const JWeatherPreviewPanelInternal::FPresetButtonDef* Presets, const int32 NumPresets) -> TSharedRef<SUniformGridPanel>
	{
		TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel)
			.SlotPadding(FMargin(2.0f));

		for (int32 Index = 0; Index < NumPresets; ++Index)
		{
			const JWeatherPreviewPanelInternal::FPresetButtonDef& Def = Presets[Index];
			const FString LabelStr(Def.Label);
			const FString PathStr(Def.AssetPath);
			const float SuggestedHours = Def.SuggestedTimeOfDayHours;

			Grid->AddSlot(Index % 3, Index / 3)
			[
				SNew(SButton)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.ToolTipText(FText::Format(LOCTEXT("PresetButtonTip", "Load and apply {0}"), FText::FromString(PathStr)))
				.OnClicked_Lambda([this, PathStr, LabelStr, SuggestedHours]() -> FReply
				{
					ApplyPresetByPath(PathStr, LabelStr, SuggestedHours);
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(LabelStr))
				]
			];
		}

		return Grid;
	};

	TSharedRef<SUniformGridPanel> PresetGrid = BuildPresetGrid(
		JWeatherPreviewPanelInternal::StarterPresets,
		UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::StarterPresets));

	TSharedRef<SUniformGridPanel> StylizedPresetGrid = BuildPresetGrid(
		JWeatherPreviewPanelInternal::StylizedPresets,
		UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::StylizedPresets));

	TSharedRef<SUniformGridPanel> CloudTypeGrid = SNew(SUniformGridPanel)
		.SlotPadding(FMargin(2.0f, 1.0f));
	const int32 NumCloudTypes = UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::CloudTypeButtons);
	for (int32 Index = 0; Index < NumCloudTypes; ++Index)
	{
		const JWeatherPreviewPanelInternal::FCloudTypeButtonDef& Def = JWeatherPreviewPanelInternal::CloudTypeButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherCloudType TargetCloudType = Def.CloudType;

		CloudTypeGrid->AddSlot(Index, 0)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(2.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetCloudType]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>();
					const EJWeatherCloudType CurrentType = Cloud ? Cloud->CloudType : EJWeatherCloudType::Cumulus;
					if (CurrentType == TargetCloudType)
					{
						return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.ToolTipText(FText::Format(LOCTEXT("CloudTypeButtonTip", "Set cloud type to {0} and apply matching multi-cloud layer weights (FJWeatherCloudFragment)."), FText::FromString(LabelStr)))
			.OnClicked_Lambda([this, Def, LabelStr]() -> FReply
			{
				ApplyModifiedState([Def](FJWeatherState& State)
				{
					FJWeatherCloudFragment& Cloud = State.FindOrAddFragment<FJWeatherCloudFragment>();
					Cloud.CloudType = Def.CloudType;
					Cloud.CumulusWeight = Def.CumulusWeight;
					Cloud.ToweringWeight = Def.ToweringWeight;
					Cloud.MackerelWeight = Def.MackerelWeight;
					Cloud.CirrusCoverage = Def.CirrusCoverage;
					Cloud.StratusWeight = Def.StratusWeight;
					Cloud.AnvilStormWeight = Def.AnvilStormWeight;
					Cloud.LenticularWeight = Def.LenticularWeight;
				});
				LastActionMessage = FText::Format(LOCTEXT("CloudTypeApplied", "Set cloud type to '{0}' with layer weights."), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	TSharedRef<SUniformGridPanel> SkyboxGrid = SNew(SUniformGridPanel)
		.SlotPadding(FMargin(2.0f, 1.0f));
	const int32 NumSkyboxButtons = UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::SkyboxButtons);
	for (int32 Index = 0; Index < NumSkyboxButtons; ++Index)
	{
		const JWeatherPreviewPanelInternal::FSkyboxButtonDef& Def = JWeatherPreviewPanelInternal::SkyboxButtons[Index];
		const FString LabelStr(Def.Label);
		const bool bIsOffButton = (Def.TexturePath == nullptr);
		const FString TexturePathStr = bIsOffButton ? FString() : FString(Def.TexturePath);
		const FSoftObjectPath TargetObjectPath = bIsOffButton ? FSoftObjectPath() : FSoftObjectPath(TexturePathStr);

		SkyboxGrid->AddSlot(Index % 2, Index / 2)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(4.0f, 2.0f))
			.ButtonColorAndOpacity_Lambda([this, bIsOffButton, TargetObjectPath]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>();
					const float Blend = Stylized ? Stylized->SkyboxBlend : 0.0f;
					if (bIsOffButton)
					{
						if (Blend <= KINDA_SMALL_NUMBER)
						{
							return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
						}
					}
					else if (Stylized && Blend > KINDA_SMALL_NUMBER && Stylized->OptionalSkyboxTexture.ToSoftObjectPath() == TargetObjectPath)
					{
						return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.ToolTipText(bIsOffButton
				? LOCTEXT("SkyboxPresetOffTip", "Use procedural sky rendering (sets FJWeatherStylizedFragment::SkyboxBlend to 0.0).")
				: FText::Format(LOCTEXT("SkyboxPresetTextureTip", "Assign skybox texture {0} and set SkyboxBlend to 1.0."), FText::FromString(TexturePathStr)))
			.OnClicked_Lambda([this, bIsOffButton, TargetObjectPath, LabelStr]() -> FReply
			{
				if (bIsOffButton)
				{
					ApplyModifiedState([](FJWeatherState& State)
					{
						State.FindOrAddFragment<FJWeatherStylizedFragment>().SkyboxBlend = 0.0f;
					});
					LastActionMessage = LOCTEXT("SkyboxOffApplied", "Switched Optional Skybox to 'Off (Procedural)'.");
				}
				else
				{
					ApplyModifiedState([TargetObjectPath](FJWeatherState& State)
					{
						FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
						Stylized.OptionalSkyboxTexture = TSoftObjectPtr<UTexture2D>(TargetObjectPath);
						Stylized.SkyboxBlend = 1.0f;
					});
					LastActionMessage = FText::Format(LOCTEXT("SkyboxPresetApplied", "Applied Optional Skybox '{0}'."), FText::FromString(LabelStr));
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	TSharedRef<SUniformGridPanel> QuickTimeGrid = SNew(SUniformGridPanel)
		.SlotPadding(FMargin(2.0f, 1.0f));
	const int32 NumQuickTimes = UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::QuickTimeButtons);
	for (int32 Index = 0; Index < NumQuickTimes; ++Index)
	{
		const JWeatherPreviewPanelInternal::FQuickTimeButtonDef& Def = JWeatherPreviewPanelInternal::QuickTimeButtons[Index];
		const FString LabelStr(Def.Label);
		const float TargetHours = Def.Hours;

		QuickTimeGrid->AddSlot(Index, 0)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(2.0f, 1.0f))
			.ToolTipText(FText::Format(LOCTEXT("QuickTimeTip", "Jump Time of Day to {0}"), FText::FromString(LabelStr)))
			.OnClicked_Lambda([this, TargetHours]() -> FReply
			{
				if (!ApplySkyRigChange(
					LOCTEXT("QuickTimeTx", "JWeather Quick Time of Day"),
					[TargetHours](AJWeatherDefaultSkyRig& SkyRig)
					{
						SkyRig.SetTimeOfDayHours(TargetHours);
					}))
				{
					LastActionMessage = LOCTEXT("NoSkyRigQuickTime", "No AJWeatherDefaultSkyRig found in target world.");
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	// ---- Procedural Sky Style Grid (7 styles, independent of cloud layers) ----
	TSharedRef<SUniformGridPanel> SkyStyleGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::SkyStyleButtons); ++Index)
	{
		const auto& Def = JWeatherPreviewPanelInternal::SkyStyleButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherSkyStyle TargetStyle = Def.Style;
		SkyStyleGrid->AddSlot(Index % 4, Index / 4)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(3.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetStyle]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>();
					const EJWeatherSkyStyle Active = Stylized ? Stylized->ResolveEffectiveSkyStyle() : EJWeatherSkyStyle::Physical;
					if (Active == TargetStyle)
					{
						return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, TargetStyle, LabelStr]() -> FReply
			{
				ApplyModifiedState([TargetStyle](FJWeatherState& State)
				{
					State.FindOrAddFragment<FJWeatherStylizedFragment>().SetSkyStylePreservingClouds(TargetStyle);
				});
				LastActionMessage = FText::Format(LOCTEXT("SkyStyleApplied", "Sky Style -> '{0}' (cloud layers preserved)."), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	// ---- Cloud Rendering Mode Grid (3 modes) ----
	TSharedRef<SUniformGridPanel> RenderModeGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::RenderModeButtons); ++Index)
	{
		const auto& Def = JWeatherPreviewPanelInternal::RenderModeButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherCloudRenderMode TargetMode = Def.Mode;
		RenderModeGrid->AddSlot(Index, 0)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(3.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetMode]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>();
					const EJWeatherCloudRenderMode Active = Stylized ? Stylized->CloudRenderMode : EJWeatherCloudRenderMode::Stylized3D;
					if (Active == TargetMode)
					{
						return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, TargetMode, LabelStr]() -> FReply
			{
				ApplyModifiedState([TargetMode](FJWeatherState& State)
				{
					FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
					Stylized.bUseProceduralCloudLayers = true;
					Stylized.EnsureDefaultCloudLayers(1);
					Stylized.CloudRenderMode = TargetMode;
				});
				LastActionMessage = FText::Format(LOCTEXT("RenderModeApplied", "Cloud Render Mode -> '{0}'."), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	// ---- Active Layer Selector Grid (Layers 1..4) ----
	TSharedRef<SUniformGridPanel> LayerSlotGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 SlotIdx = 0; SlotIdx < 4; ++SlotIdx)
	{
		LayerSlotGrid->AddSlot(SlotIdx, 0)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(3.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, SlotIdx]() -> FSlateColor
			{
				if (SelectedCloudLayerIndex == SlotIdx)
				{
					return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, SlotIdx]() -> FReply
			{
				SelectedCloudLayerIndex = SlotIdx;
				ApplyModifiedState([SlotIdx](FJWeatherState& State)
				{
					FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
					Stylized.bUseProceduralCloudLayers = true;
					Stylized.EnsureDefaultCloudLayers(SlotIdx + 1);
				});
				LastActionMessage = FText::Format(LOCTEXT("LayerSelected", "Editing Cloud Layer {0}."), FText::AsNumber(SlotIdx + 1));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::Format(LOCTEXT("LayerSlotLabel", "Layer {0}"), FText::AsNumber(SlotIdx + 1)))
			]
		];
	}

	// ---- Per-Layer Cloud Shape Grid (14 shapes, preserves Shading & Motion!) ----
	TSharedRef<SUniformGridPanel> CloudShapeGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::CloudShapeButtons); ++Index)
	{
		const auto& Def = JWeatherPreviewPanelInternal::CloudShapeButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherCloudShape TargetShape = Def.Shape;
		CloudShapeGrid->AddSlot(Index % 3, Index / 3)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(2.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetShape]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
					{
						if (Stylized->CloudLayers.IsValidIndex(SelectedCloudLayerIndex) && Stylized->CloudLayers[SelectedCloudLayerIndex].Shape.Shape == TargetShape)
						{
							return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
						}
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, TargetShape, LabelStr]() -> FReply
			{
				const int32 LayerIdx = SelectedCloudLayerIndex;
				ApplyModifiedState([LayerIdx, TargetShape](FJWeatherState& State)
				{
					FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
					Stylized.bUseProceduralCloudLayers = true;
					Stylized.EnsureDefaultCloudLayers(LayerIdx + 1);
					Stylized.CloudLayers[LayerIdx].SetShapePreservingShading(TargetShape);
				});
				LastActionMessage = FText::Format(LOCTEXT("LayerShapeApplied", "Layer {0} Shape -> '{1}' (shader preserved)."), FText::AsNumber(LayerIdx + 1), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	// ---- Per-Layer Cloud Shader Grid (10 shaders, preserves Shape & Motion!) ----
	TSharedRef<SUniformGridPanel> CloudShaderGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::CloudShaderButtons); ++Index)
	{
		const auto& Def = JWeatherPreviewPanelInternal::CloudShaderButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherCloudShader TargetShader = Def.Shader;
		CloudShaderGrid->AddSlot(Index % 3, Index / 3)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(2.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetShader]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
					{
						if (Stylized->CloudLayers.IsValidIndex(SelectedCloudLayerIndex) && Stylized->CloudLayers[SelectedCloudLayerIndex].Shading.Shader == TargetShader)
						{
							return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
						}
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, TargetShader, LabelStr]() -> FReply
			{
				const int32 LayerIdx = SelectedCloudLayerIndex;
				ApplyModifiedState([LayerIdx, TargetShader](FJWeatherState& State)
				{
					FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
					Stylized.bUseProceduralCloudLayers = true;
					Stylized.EnsureDefaultCloudLayers(LayerIdx + 1);
					Stylized.CloudLayers[LayerIdx].SetShaderPreservingShape(TargetShader);
				});
				LastActionMessage = FText::Format(LOCTEXT("LayerShaderApplied", "Layer {0} Shader -> '{1}' (shape preserved)."), FText::AsNumber(LayerIdx + 1), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	// ---- Per-Layer Generation Method Grid (9 methods, preserves Shape & Shading!) ----
	TSharedRef<SUniformGridPanel> GenMethodGrid = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f, 1.0f));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(JWeatherPreviewPanelInternal::GenMethodButtons); ++Index)
	{
		const auto& Def = JWeatherPreviewPanelInternal::GenMethodButtons[Index];
		const FString LabelStr(Def.Label);
		const EJWeatherCloudGenerationMethod TargetMethod = Def.Method;
		GenMethodGrid->AddSlot(Index % 3, Index / 3)
		[
			SNew(SButton)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.ContentPadding(FMargin(2.0f, 1.0f))
			.ButtonColorAndOpacity_Lambda([this, TargetMethod]() -> FSlateColor
			{
				if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
				{
					if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
					{
						if (Stylized->CloudLayers.IsValidIndex(SelectedCloudLayerIndex) && Stylized->CloudLayers[SelectedCloudLayerIndex].Shape.GenerationMethod == TargetMethod)
						{
							return FSlateColor(FLinearColor(0.28f, 0.56f, 0.95f, 1.0f));
						}
					}
				}
				return FSlateColor(FLinearColor::White);
			})
			.OnClicked_Lambda([this, TargetMethod, LabelStr]() -> FReply
			{
				const int32 LayerIdx = SelectedCloudLayerIndex;
				ApplyModifiedState([LayerIdx, TargetMethod](FJWeatherState& State)
				{
					FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
					Stylized.bUseProceduralCloudLayers = true;
					Stylized.EnsureDefaultCloudLayers(LayerIdx + 1);
					Stylized.CloudLayers[LayerIdx].SetGenerationMethodPreservingAll(TargetMethod);
				});
				LastActionMessage = FText::Format(LOCTEXT("LayerGenApplied", "Layer {0} Generation -> '{1}'."), FText::AsNumber(LayerIdx + 1), FText::FromString(LabelStr));
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
				.Text(FText::FromString(LabelStr))
			]
		];
	}

	auto GetSelectedLayerFloat = [this](TFunction<float(const FJWeatherCloudLayerConfig&)> Getter, float Fallback) -> TAttribute<float>
	{
		return TAttribute<float>::CreateLambda([this, Getter = MoveTemp(Getter), Fallback]() -> float
		{
			if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
			{
				if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
				{
					if (Stylized->CloudLayers.IsValidIndex(SelectedCloudLayerIndex))
					{
						return Getter(Stylized->CloudLayers[SelectedCloudLayerIndex]);
					}
				}
			}
			return Fallback;
		});
	};

	auto EditSelectedLayer = [this](TFunction<void(FJWeatherCloudLayerConfig&)> Mutator)
	{
		const int32 LayerIdx = SelectedCloudLayerIndex;
		ApplyModifiedState([LayerIdx, Mutator = MoveTemp(Mutator)](FJWeatherState& State)
		{
			FJWeatherStylizedFragment& Stylized = State.FindOrAddFragment<FJWeatherStylizedFragment>();
			Stylized.bUseProceduralCloudLayers = true;
			Stylized.EnsureDefaultCloudLayers(LayerIdx + 1);
			Mutator(Stylized.CloudLayers[LayerIdx]);
		});
	};

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(6.0f)
		[
			SNew(SScrollBox)

			// ---- World & Preview Controls ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 0.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionWorld", "World & Preview"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 4.0f, 4.0f, 2.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.BoldFont"))
					.Text_Lambda([this]() -> FText
					{
						bool bIsPIE = false;
						UWorld* World = ResolveTargetWorld(bIsPIE);
						if (!World)
						{
							return LOCTEXT("TargetWorldNone", "Target World: None");
						}
						return FText::Format(
							LOCTEXT("TargetWorldFmt", "Target World: {0} ({1})"),
							bIsPIE ? LOCTEXT("WorldPIE", "PIE") : LOCTEXT("WorldEditor", "Editor"),
							FText::FromString(World->GetName()));
					})
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 2.0f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([]() -> ECheckBoxState
					{
						const UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
						const UJWeatherWorldSubsystem* Subsystem = EditorWorld ? EditorWorld->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr;
						return (Subsystem && Subsystem->IsEditorPreviewEnabled()) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([this](const ECheckBoxState NewState)
					{
						UWorld* EditorWorld = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
						if (UJWeatherWorldSubsystem* Subsystem = EditorWorld ? EditorWorld->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr)
						{
							Subsystem->SetEditorPreviewEnabled(NewState == ECheckBoxState::Checked);
							RequestViewportRedraw();
						}
					})
					[
						SNew(STextBlock)
						.Text(LOCTEXT("LiveEditorPreview", "Live Editor Preview"))
						.ToolTipText(LOCTEXT("LiveEditorPreviewTip", "Toggle ticking of UJWeatherWorldSubsystem inside the Editor world."))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 2.0f)
				[
					SNew(SCheckBox)
					.IsEnabled_Lambda([this]() -> bool
					{
						return OnSetGizmosEnabled.IsBound();
					})
					.IsChecked_Lambda([this]() -> ECheckBoxState
					{
						const bool bGizmos = OnGetGizmosEnabled.IsBound() ? OnGetGizmosEnabled.Execute() : false;
						return bGizmos ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([this](const ECheckBoxState NewState)
					{
						if (OnSetGizmosEnabled.IsBound())
						{
							OnSetGizmosEnabled.Execute(NewState == ECheckBoxState::Checked);
						}
					})
					[
						SNew(STextBlock)
						.Text(LOCTEXT("ViewportGizmos", "Viewport Gizmos"))
						.ToolTipText(LOCTEXT("ViewportGizmosTip", "Draw debug rings/boxes for storm cells, weather volumes, and exclusion volumes."))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 2.0f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() -> ECheckBoxState
					{
						const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
						return (Subsystem && Subsystem->IsSurfaceSimulationEnabled()) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([this](const ECheckBoxState NewState)
					{
						if (UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
						{
							Subsystem->SetSurfaceSimulationEnabled(NewState == ECheckBoxState::Checked);
						}
					})
					[
						SNew(STextBlock)
						.Text(LOCTEXT("AutoSurfaceSim", "Auto Surface Sim"))
						.ToolTipText(LOCTEXT("AutoSurfaceSimTip", "Automatically accumulate/dry wetness, puddles, snow, and frost over time."))
					]
				]
			]

			// ---- Starter Presets ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionPresets", "Starter Presets"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 4.0f, 2.0f, 1.0f)
				[
					PresetGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("SubSectionStylizedPresets", "Stylized & Sky Presets"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f, 2.0f, 4.0f)
				[
					StylizedPresetGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 2.0f)
				[
					BuildSliderRow(
						LOCTEXT("TransitionDuration", "Transition (s)"),
						0.0f,
						10.0f,
						0.1f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float { return TransitionDurationSeconds; }),
						[this](const float NewVal) { TransitionDurationSeconds = FMath::Clamp(NewVal, 0.0f, 10.0f); },
						LOCTEXT("TransitionDurationTip", "Preset blend duration in seconds (0 = instant scrub)."))
				]
			]

			// ---- Live Scrubbing Sliders ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionScrubbing", "Live Weather Controls"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("TimeOfDay", "Time of Day (h)"),
						0.0f,
						23.99f,
						0.05f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							bool bIsPIE = false;
							UWorld* World = ResolveTargetWorld(bIsPIE);
							if (const AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World))
							{
								return SkyRig->TimeOfDayHours;
							}
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (UObject* TimeProvider = Subsystem->GetTimeProvider())
								{
									if (TimeProvider->GetClass()->ImplementsInterface(UJWeatherTimeProvider::StaticClass()))
									{
#if WITH_EDITOR
										FEditorScriptExecutionGuard ScriptGuard;
#endif
										return IJWeatherTimeProvider::Execute_GetTimeOfDayHours(TimeProvider);
									}
								}
							}
							return 10.0f;
						}),
						[this](const float NewHours)
						{
							if (!ApplySkyRigChange(
								LOCTEXT("SetTimeOfDayTx", "JWeather Set Time of Day"),
								[NewHours](AJWeatherDefaultSkyRig& SkyRig)
								{
									SkyRig.SetTimeOfDayHours(NewHours);
								}))
							{
								LastActionMessage = LOCTEXT("NoSkyRig", "No AJWeatherDefaultSkyRig found in target world.");
							}
						},
						LOCTEXT("TimeOfDayTip", "Scrub solar/lunar time of day on the active AJWeatherDefaultSkyRig (0..23.99h)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f, 2.0f, 3.0f)
				[
					QuickTimeGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("DayOfYear", "Day of Year (Season)"),
						1.0f,
						365.0f,
						1.0f,
						0,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							bool bIsPIE = false;
							UWorld* World = ResolveTargetWorld(bIsPIE);
							if (const AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World))
							{
								return static_cast<float>(SkyRig->DayOfYear);
							}
							return 80.0f;
						}),
						[this](const float NewDay)
						{
							if (!ApplySkyRigChange(
								LOCTEXT("SetDayOfYearTx", "JWeather Set Day of Year"),
								[NewDay](AJWeatherDefaultSkyRig& SkyRig)
								{
									SkyRig.SetDayOfYear(FMath::RoundToInt(NewDay));
								}))
							{
								LastActionMessage = LOCTEXT("NoSkyRigSeason", "No AJWeatherDefaultSkyRig found in target world.");
							}
						},
						LOCTEXT("DayOfYearTip", "Scrub calendar day of year (1..365) on the active AJWeatherDefaultSkyRig to update seasonal declination and season."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				.Padding(4.0f, 0.0f, 6.0f, 2.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([this]() -> FText
					{
						bool bIsPIE = false;
						UWorld* World = ResolveTargetWorld(bIsPIE);
						if (const AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World))
						{
							return FText::Format(
								LOCTEXT("DaySeasonReadout", "Day {0} ({1})"),
								FText::AsNumber(SkyRig->DayOfYear),
								JWeatherPreviewPanelInternal::SeasonToText(SkyRig->GetCurrentSeason()));
						}
						return LOCTEXT("DaySeasonNoRig", "No AJWeatherDefaultSkyRig in target world");
					})
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("MoonPhase", "Moon Phase"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							bool bIsPIE = false;
							UWorld* World = ResolveTargetWorld(bIsPIE);
							if (const AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World))
							{
								return SkyRig->GetEffectiveMoonPhase();
							}
							return 1.0f;
						}),
						[this](const float NewPhase)
						{
							if (!ApplySkyRigChange(
								LOCTEXT("SetMoonPhaseTx", "JWeather Set Moon Phase"),
								[NewPhase](AJWeatherDefaultSkyRig& SkyRig)
								{
									SkyRig.SetMoonPhase(FMath::Clamp(NewPhase, 0.0f, 1.0f));
								}))
							{
								LastActionMessage = LOCTEXT("NoSkyRigMoonPhase", "No AJWeatherDefaultSkyRig found in target world.");
							}
						},
						LOCTEXT("MoonPhaseTip", "Scrub lunar phase (0.0 = New, 0.5 = Half, 1.0 = Full) on the active AJWeatherDefaultSkyRig."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Right)
				.Padding(4.0f, 0.0f, 6.0f, 2.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([this]() -> FText
					{
						bool bIsPIE = false;
						UWorld* World = ResolveTargetWorld(bIsPIE);
						if (const AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World))
						{
							const float Phase = SkyRig->GetEffectiveMoonPhase();
							return FText::Format(
								LOCTEXT("MoonPhaseReadout", "Phase {0} ({1})"),
								FText::FromString(FString::Printf(TEXT("%.2f"), Phase)),
								JWeatherPreviewPanelInternal::MoonPhaseToText(Phase));
						}
						return LOCTEXT("MoonPhaseNoRig", "No AJWeatherDefaultSkyRig in target world");
					})
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SunSize", "Sun Size"),
						0.2f,
						5.0f,
						0.05f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherAtmosphereFragment* Atmosphere = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherAtmosphereFragment>())
								{
									return Atmosphere->SunSize;
								}
							}
							return 1.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherAtmosphereFragment>().SunSize = FMath::Clamp(NewVal, 0.2f, 5.0f);
							});
						},
						LOCTEXT("SunSizeTip", "Sun disc angular size multiplier (0.2..5.0) (FJWeatherAtmosphereFragment::SunSize)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("MoonSize", "Moon Size"),
						0.2f,
						5.0f,
						0.05f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherAtmosphereFragment* Atmosphere = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherAtmosphereFragment>())
								{
									return Atmosphere->MoonSize;
								}
							}
							return 1.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherAtmosphereFragment>().MoonSize = FMath::Clamp(NewVal, 0.2f, 5.0f);
							});
						},
						LOCTEXT("MoonSizeTip", "Moon disc angular size multiplier (0.2..5.0) (FJWeatherAtmosphereFragment::MoonSize)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("CloudTypeLabel", "Cloud Type"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f, 2.0f, 3.0f)
				[
					CloudTypeGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("SubSectionMultiCloudLayers", "Multi-Cloud Layers"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CumulusWeight", "Cumulus Layer"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->CumulusWeight;
								}
							}
							return 0.7f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().CumulusWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CumulusWeightTip", "Simultaneous cumulus cloud layer weight (FJWeatherCloudFragment::CumulusWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("ToweringWeight", "Towering Cumulonimbus"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->ToweringWeight;
								}
							}
							return 0.35f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().ToweringWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("ToweringWeightTip", "Simultaneous towering cumulonimbus cloud layer weight (FJWeatherCloudFragment::ToweringWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("MackerelWeight", "Mackerel / Altocumulus"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->MackerelWeight;
								}
							}
							return 0.25f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().MackerelWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("MackerelWeightTip", "Simultaneous mackerel / altocumulus cloud layer weight (FJWeatherCloudFragment::MackerelWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CirrusWisps", "Cirrus Wisps"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->CirrusCoverage;
								}
							}
							return 0.2f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().CirrusCoverage = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CirrusWispsTip", "High-altitude cirrus wisps coverage (FJWeatherCloudFragment::CirrusCoverage)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("StratusWeight", "Stratus Blanket"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->StratusWeight;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().StratusWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("StratusWeightTip", "Simultaneous stratus overcast blanket layer weight (FJWeatherCloudFragment::StratusWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("SubSectionCloudVariation", "Cloud Variation"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("AnvilStormWeight", "Anvil Storm"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->AnvilStormWeight;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().AnvilStormWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("AnvilStormWeightTip", "Weight for anvil-topped storm thunderhead formations (FJWeatherCloudFragment::AnvilStormWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("LenticularWeight", "Lenticular Waves"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->LenticularWeight;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().LenticularWeight = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("LenticularWeightTip", "Weight for lenticular wave cloud formations (FJWeatherCloudFragment::LenticularWeight)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CloudShapeWarp", "Cloud Warp"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->CloudShapeWarp;
								}
							}
							return 0.35f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().CloudShapeWarp = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CloudShapeWarpTip", "Domain warp intensity shaping organic cloud silhouettes (FJWeatherCloudFragment::CloudShapeWarp)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CloudVariationSeed", "Cloud Seed"),
						0.0f,
						100.0f,
						0.5f,
						1,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->CloudVariationSeed;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().CloudVariationSeed = FMath::Clamp(NewVal, 0.0f, 100.0f);
							});
						},
						LOCTEXT("CloudVariationSeedTip", "Seed offset for cloud pattern variation (0..100) (FJWeatherCloudFragment::CloudVariationSeed)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 2.0f, 2.0f, 3.0f)
				[
					SNew(SButton)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ContentPadding(FMargin(4.0f, 2.0f))
					.ToolTipText(LOCTEXT("RandomizeCloudsTip", "Pick a fresh random CloudVariationSeed (0..100), lightly randomize CloudShapeWarp (0.2..0.75), and gently vary active cloud layer weights."))
					.OnClicked_Lambda([this]() -> FReply
					{
						HandleRandomizeClouds();
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
						.Text(LOCTEXT("RandomizeClouds", "Randomize Clouds"))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("SubSectionHybridCloudMix", "Hybrid Cloud Mix"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("VolumetricCloudOpacity", "Real 3D Volumetric Clouds"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->VolumetricCloudOpacity;
								}
							}
							return 1.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().VolumetricCloudOpacity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("VolumetricCloudOpacityTip", "Opacity of real 3D volumetric clouds (FJWeatherCloudFragment::VolumetricCloudOpacity)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("PaintedCloudOpacity", "Painted Image Clouds"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->PaintedCloudOpacity;
								}
							}
							return 0.45f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().PaintedCloudOpacity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("PaintedCloudOpacityTip", "Opacity of painted 2D/image clouds on the sky dome (FJWeatherCloudFragment::PaintedCloudOpacity)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CloudCoverage", "Cloud Coverage"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->Coverage;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().Coverage = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CloudCoverageTip", "Global cloud coverage (FJWeatherCloudFragment::Coverage)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CloudDensity", "Cloud Density"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->Density;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().Density = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CloudDensityTip", "Global cloud density (FJWeatherCloudFragment::Density)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("Storminess", "Storminess"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherCloudFragment* Cloud = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherCloudFragment>())
								{
									return Cloud->LightAttenuation;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherCloudFragment>().LightAttenuation = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("StorminessTip", "Cloud darkening/storm factor (FJWeatherCloudFragment::LightAttenuation -> StormClouds)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("DoubleRainbow", "Double Rainbow"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherAtmosphereFragment* Atmosphere = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherAtmosphereFragment>())
								{
									return Atmosphere->RainbowIntensity;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherAtmosphereFragment>().RainbowIntensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("DoubleRainbowTip", "Double rainbow arc intensity (FJWeatherAtmosphereFragment::RainbowIntensity)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("GodRays", "God Rays"),
						0.0f,
						2.0f,
						0.02f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherAtmosphereFragment* Atmosphere = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherAtmosphereFragment>())
								{
									return Atmosphere->LightShaftBloomScale;
								}
							}
							return 0.35f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherAtmosphereFragment>().LightShaftBloomScale = FMath::Clamp(NewVal, 0.0f, 2.0f);
							});
						},
						LOCTEXT("GodRaysTip", "Light shaft bloom scale / god rays intensity (FJWeatherAtmosphereFragment::LightShaftBloomScale)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("FogDensity", "Fog Density"),
						0.0f,
						1.0f,
						0.001f,
						4,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherFogFragment* Fog = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherFogFragment>())
								{
									return Fog->FogDensity;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherFogFragment>().FogDensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("FogDensityTip", "Exponential height fog density (0..1.0; slider range 0..0.08)."),
						0.08f)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("RainIntensity", "Rain Intensity"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherPrecipitationFragment* Precip = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherPrecipitationFragment>())
								{
									return Precip->RainIntensity;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherPrecipitationFragment>().RainIntensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("RainIntensityTip", "Rain precipitation intensity (0..1)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SnowIntensity", "Snow Intensity"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherPrecipitationFragment* Precip = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherPrecipitationFragment>())
								{
									return Precip->SnowIntensity;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherPrecipitationFragment>().SnowIntensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("SnowIntensityTip", "Snow precipitation intensity (0..1)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("WindSpeed", "Wind Speed (m/s)"),
						0.0f,
						30.0f,
						0.1f,
						1,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherWindFragment* Wind = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherWindFragment>())
								{
									return Wind->WindSpeed;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherWindFragment>().WindSpeed = FMath::Clamp(NewVal, 0.0f, 30.0f);
							});
						},
						LOCTEXT("WindSpeedTip", "Global wind speed in m/s (0..30)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("WindDirection", "Wind Dir (deg)"),
						0.0f,
						360.0f,
						1.0f,
						0,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherWindFragment* Wind = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherWindFragment>())
								{
									return Wind->WindDirectionDegrees;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherWindFragment>().WindDirectionDegrees = FMath::Clamp(NewVal, 0.0f, 360.0f);
							});
						},
						LOCTEXT("WindDirectionTip", "Global wind direction in degrees (0..360)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("Wetness", "Wetness"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								return Subsystem->GetSurfaceSimState().Wetness;
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplySurfaceSlider(/*bIsWetness=*/true, NewVal);
						},
						LOCTEXT("WetnessTip", "Immediate surface wetness and target wetness (0..1)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SnowBuildup", "Snow Buildup"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								return Subsystem->GetSurfaceSimState().SnowAccumulation;
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplySurfaceSlider(/*bIsWetness=*/false, NewVal);
						},
						LOCTEXT("SnowBuildupTip", "Immediate snow accumulation and target snow buildup (0..1)."))
				]
			]

			// ---- Stylized / Procedural Sky & Multi-Layer Clouds ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionStylizedSky", "Procedural Sky Styles (7)"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 3.0f)
				[
					SkyStyleGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SkyBandCount", "Sky Bands"),
						2.0f, 12.0f, 1.0f, 0,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->SkyBandCount; }
							}
							return 5.0f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().SkyBandCount = FMath::RoundToFloat(FMath::Clamp(V, 2.0f, 12.0f)); }); },
						LOCTEXT("SkyBandCountTip", "Number of color bands for Toon / Cel Sky styles."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SkyBandSoftness", "Sky Band Softness"),
						0.0f, 1.0f, 0.01f, 2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->SkyBandSoftness; }
							}
							return 0.12f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().SkyBandSoftness = FMath::Clamp(V, 0.0f, 1.0f); }); },
						LOCTEXT("SkyBandSoftnessTip", "Edge softness between sky color bands (0 = crisp cel, 1 = soft)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SkyGradSoft", "Gradient Softness"),
						0.0f, 1.0f, 0.01f, 2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->GradientSoftness; }
							}
							return 0.35f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().GradientSoftness = FMath::Clamp(V, 0.0f, 1.0f); }); },
						LOCTEXT("SkyGradSoftTip", "Horizon-Mid-Zenith gradient transition softness."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SunDiscInt", "Sun Disc"),
						0.0f, 3.0f, 0.05f, 2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->SunDisc; }
							}
							return 1.0f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().SunDisc = FMath::Clamp(V, 0.0f, 3.0f); }); },
						LOCTEXT("SunDiscIntTip", "Procedural sun disc brightness."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SunHaloInt", "Sun Halo"),
						0.0f, 3.0f, 0.05f, 2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->SunHalo; }
							}
							return 0.65f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().SunHalo = FMath::Clamp(V, 0.0f, 3.0f); }); },
						LOCTEXT("SunHaloIntTip", "Procedural sun halo ring intensity."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SunGlowInt", "Sun Glow"),
						0.0f, 3.0f, 0.05f, 2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>()) { return F->SunGlow; }
							}
							return 0.70f;
						}),
						[this](float V) { ApplyModifiedState([V](FJWeatherState& St) { St.FindOrAddFragment<FJWeatherStylizedFragment>().SunGlow = FMath::Clamp(V, 0.0f, 3.0f); }); },
						LOCTEXT("SunGlowIntTip", "Wide atmospheric sun glow intensity."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 6.0f, 0.0f, 2.0f)
				[
					BuildSectionHeader(LOCTEXT("SectionCloudStack", "Per-Layer Procedural Clouds (14 Shapes x 10 Shaders x 9 Gen)"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 2.0f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() -> ECheckBoxState
					{
						if (const UJWeatherWorldSubsystem* S = ResolveSubsystem())
						{
							if (const FJWeatherStylizedFragment* F = S->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
							{
								return F->bUseProceduralCloudLayers ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
							}
						}
						return ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([this](ECheckBoxState NewState)
					{
						const bool bEnable = (NewState == ECheckBoxState::Checked);
						ApplyModifiedState([bEnable](FJWeatherState& St)
						{
							FJWeatherStylizedFragment& F = St.FindOrAddFragment<FJWeatherStylizedFragment>();
							F.bUseProceduralCloudLayers = bEnable;
							if (bEnable) { F.EnsureDefaultCloudLayers(1); }
						});
					})
					[
						SNew(STextBlock).Text(LOCTEXT("EnableProceduralLayers", "Use Procedural Multi-Layer Clouds"))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 2.0f)
				[
					RenderModeGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 2.0f)
				[
					LayerSlotGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("LayerShapeHeader", "Layer Cloud Shape (14)"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f)
				[
					CloudShapeGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("LayerShaderHeader", "Layer Cloud Shader (10)"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f)
				[
					CloudShaderGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(4.0f, 3.0f, 4.0f, 1.0f)
				[
					SNew(STextBlock)
					.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text(LOCTEXT("LayerGenHeader", "Layer Generation Method (9)"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 1.0f)
				[
					GenMethodGrid
				]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LCov", "Layer Coverage"), 0.0f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shape.Coverage; }, 0.48f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shape.Coverage = FMath::Clamp(V, 0.0f, 1.0f); }); }, LOCTEXT("LCovTip", "Per-layer cloud coverage.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LPuff", "Layer Puff Count"), 1.0f, 32.0f, 1.0f, 0, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return static_cast<float>(L.Shape.PuffCount); }, 8.0f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shape.PuffCount = FMath::Clamp(FMath::RoundToInt(V), 1, 32); }); }, LOCTEXT("LPuffTip", "Per-layer puff count.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LSize", "Layer Size"), 0.15f, 5.0f, 0.05f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shape.Size; }, 1.0f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shape.Size = FMath::Clamp(V, 0.15f, 5.0f); }); }, LOCTEXT("LSizeTip", "Per-layer cloud size.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LRound", "Layer Roundness"), 0.0f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shape.Roundness; }, 0.65f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shape.Roundness = FMath::Clamp(V, 0.0f, 1.0f); }); }, LOCTEXT("LRoundTip", "Per-layer puff roundness.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LAlt", "Layer Altitude (km)"), 0.2f, 20.0f, 0.1f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shape.AltitudeKm; }, 2.4f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shape.AltitudeKm = FMath::Clamp(V, 0.2f, 20.0f); }); }, LOCTEXT("LAltTip", "Per-layer altitude in km.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LBands", "Layer Bands"), 1.0f, 12.0f, 1.0f, 0, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return static_cast<float>(L.Shading.Bands); }, 3.0f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.Bands = FMath::Clamp(FMath::RoundToInt(V), 1, 12); }); }, LOCTEXT("LBandsTip", "Per-layer shading band steps.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LSoft", "Layer Softness"), 0.0f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.Softness; }, 0.22f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.Softness = FMath::Clamp(V, 0.0f, 1.0f); }); }, LOCTEXT("LSoftTip", "Per-layer band & edge softness.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LOutW", "Layer Outline Width"), 0.0f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.OutlineWidth; }, 0.0f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.OutlineWidth = FMath::Clamp(V, 0.0f, 1.0f); }); }, LOCTEXT("LOutWTip", "Composable outline width on top of any cloud shader.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LRimI", "Layer Rim Intensity"), 0.0f, 3.0f, 0.05f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.RimIntensity; }, 0.75f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.RimIntensity = FMath::Clamp(V, 0.0f, 3.0f); }); }, LOCTEXT("LRimITip", "Composable rim light intensity on top of any cloud shader.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LRimW", "Layer Rim Width"), 0.05f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.RimWidth; }, 0.35f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.RimWidth = FMath::Clamp(V, 0.05f, 1.0f); }); }, LOCTEXT("LRimWTip", "Composable rim light width.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LOpa", "Layer Opacity"), 0.0f, 1.0f, 0.01f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.Opacity; }, 0.96f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.Opacity = FMath::Clamp(V, 0.0f, 1.0f); }); }, LOCTEXT("LOpaTip", "Per-layer opacity.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LSelfShad", "Layer Self-Shadow"), 0.0f, 2.0f, 0.05f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Shading.SelfShadowStrength; }, 0.78f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Shading.SelfShadowStrength = FMath::Clamp(V, 0.0f, 2.0f); }); }, LOCTEXT("LSelfShadTip", "Per-layer self-shadowing strength.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LWind", "Layer Wind Speed"), 0.0f, 50.0f, 0.2f, 1, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Motion.WindSpeed; }, 1.2f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Motion.WindSpeed = FMath::Clamp(V, 0.0f, 50.0f); }); }, LOCTEXT("LWindTip", "Per-layer wind speed.")) ]
				+ SVerticalBox::Slot().AutoHeight()[ BuildSliderRow(LOCTEXT("LEvo", "Layer Evolution"), 0.0f, 5.0f, 0.05f, 2, GetSelectedLayerFloat([](const FJWeatherCloudLayerConfig& L){ return L.Motion.Evolution; }, 0.25f), [EditSelectedLayer](float V){ EditSelectedLayer([V](FJWeatherCloudLayerConfig& L){ L.Motion.Evolution = FMath::Clamp(V, 0.0f, 5.0f); }); }, LOCTEXT("LEvoTip", "Per-layer evolution rate.")) ]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("StylizedBlend", "Legacy Stylized Blend"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->StylizedBlend;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().StylizedBlend = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("StylizedBlendTip", "Blend between photorealistic (0.0) and stylized/anime sky rendering (1.0)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CelBands", "Cel Bands"),
						0.0f,
						12.0f,
						1.0f,
						0,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->CelShadingBands;
								}
							}
							return 3.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().CelShadingBands = FMath::RoundToFloat(FMath::Clamp(NewVal, 0.0f, 12.0f));
							});
						},
						LOCTEXT("CelBandsTip", "Cel shading band count (0 = smooth painterly, 2..12 = stepped toon)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("CloudEdgeCrispness", "Cloud Edge Crispness"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->CloudEdgeCrispness;
								}
							}
							return 0.75f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().CloudEdgeCrispness = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("CloudEdgeCrispnessTip", "Crispness of stylized cloud silhouettes (0.0 = soft, 1.0 = sharp)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("StarfieldIntensity", "Starfield"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->StarfieldIntensity;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().StarfieldIntensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("StarfieldIntensityTip", "Stylized night starfield intensity (0.0..1.0)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("MilkyWayIntensity", "Milky Way"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->MilkyWayIntensity;
								}
							}
							return 0.85f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().MilkyWayIntensity = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("MilkyWayIntensityTip", "Stylized night Milky Way intensity (FJWeatherStylizedFragment::MilkyWayIntensity)."))
				]
			]

			// ---- Optional Skybox ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionOptionalSkybox", "Optional Skybox"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 4.0f, 2.0f, 3.0f)
				[
					SkyboxGrid
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SkyboxBlend", "Skybox Blend"),
						0.0f,
						1.0f,
						0.01f,
						2,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->SkyboxBlend;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().SkyboxBlend = FMath::Clamp(NewVal, 0.0f, 1.0f);
							});
						},
						LOCTEXT("SkyboxBlendTip", "Blend between procedural sky (0.0) and optional skybox texture (1.0) (FJWeatherStylizedFragment::SkyboxBlend)."))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSliderRow(
						LOCTEXT("SkyboxRotation", "Skybox Rotation (deg)"),
						0.0f,
						360.0f,
						1.0f,
						0,
						TAttribute<float>::CreateLambda([this]() -> float
						{
							if (const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem())
							{
								if (const FJWeatherStylizedFragment* Stylized = Subsystem->GetCurrentGlobalWeather().FindFragment<FJWeatherStylizedFragment>())
								{
									return Stylized->SkyboxRotationDegrees;
								}
							}
							return 0.0f;
						}),
						[this](const float NewVal)
						{
							ApplyModifiedState([NewVal](FJWeatherState& State)
							{
								State.FindOrAddFragment<FJWeatherStylizedFragment>().SkyboxRotationDegrees = FMath::Clamp(NewVal, 0.0f, 360.0f);
							});
						},
						LOCTEXT("SkyboxRotationTip", "Yaw rotation of the optional skybox texture in degrees (0..360) (FJWeatherStylizedFragment::SkyboxRotationDegrees)."))
				]
			]

			// ---- Storm Cells & Actions ----
			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f, 0.0f, 6.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					BuildSectionHeader(LOCTEXT("SectionStorms", "Storm Cells & Actions"))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.ToolTipText(LOCTEXT("SpawnStormTip", "Spawn a localized thunderstorm cell at the active camera location."))
						.OnClicked_Lambda([this]() -> FReply
						{
							HandleSpawnStormCell();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(LOCTEXT("SpawnStorm", "Spawn Storm Cell at Camera"))
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(2.0f, 2.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(0.0f, 0.0f, 2.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.ToolTipText(LOCTEXT("ClearStormsTip", "Remove all active storm cells from the target world."))
						.OnClicked_Lambda([this]() -> FReply
						{
							HandleClearStormCells();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(LOCTEXT("ClearStorms", "Clear Storm Cells"))
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(2.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.ToolTipText(LOCTEXT("TriggerLightningTip", "Trigger an immediate lightning flash/strike near the active camera."))
						.OnClicked_Lambda([this]() -> FReply
						{
							HandleTriggerLightning();
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(LOCTEXT("TriggerLightning", "Trigger Lightning"))
						]
					]
				]
			]

			+ SScrollBox::Slot()
			.Padding(0.0f, 4.0f)
			[
				SNew(SSeparator)
			]

			// ---- Live Status Footer ----
			+ SScrollBox::Slot()
			.Padding(2.0f, 4.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("Brushes.Recessed"))
				.Padding(6.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
						.AutoWrapText(true)
						.Text_Lambda([this]() -> FText
						{
							const UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
							if (!Subsystem)
							{
								return LOCTEXT("FooterNoSubsystem", "Subsystem: Unavailable");
							}

							const FJWeatherState& State = Subsystem->GetCurrentGlobalWeather();
							const FString PresetName = State.ActivePresetTag.IsValid()
								? State.ActivePresetTag.ToString()
								: (Subsystem->GetCurrentPreset() ? Subsystem->GetCurrentPreset()->GetName() : TEXT("None"));

							return FText::FromString(FString::Printf(
								TEXT("Preset: %s | Storm Cells: %d\nWet: %.2f | Puddles: %.2f | Snow: %.2f | Frost: %.2f"),
								*PresetName,
								Subsystem->GetStormCells().Num(),
								State.SurfaceSimState.Wetness,
								State.SurfaceSimState.PuddleLevel,
								State.SurfaceSimState.SnowAccumulation,
								State.SurfaceSimState.FrostLevel));
						})
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(0.0f, 4.0f, 0.0f, 0.0f)
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.AutoWrapText(true)
						.Text_Lambda([this]() -> FText
						{
							return LastActionMessage;
						})
					]
				]
			]
		]
	];
}

UWorld* SJWeatherEditorPreviewPanel::ResolveTargetWorld(bool& OutIsPIE) const
{
	OutIsPIE = false;
	if (!GEditor)
	{
		return nullptr;
	}

	if (UWorld* PlayWorld = GEditor->PlayWorld)
	{
		OutIsPIE = true;
		return PlayWorld;
	}

	if (FWorldContext* PIEContext = GEditor->GetPIEWorldContext())
	{
		if (UWorld* PIEWorld = PIEContext->World())
		{
			OutIsPIE = true;
			return PIEWorld;
		}
	}

	return GEditor->GetEditorWorldContext().World();
}

UJWeatherWorldSubsystem* SJWeatherEditorPreviewPanel::ResolveSubsystem() const
{
	bool bIsPIE = false;
	UWorld* World = ResolveTargetWorld(bIsPIE);
	return World ? World->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr;
}

AJWeatherDefaultSkyRig* SJWeatherEditorPreviewPanel::ResolveSkyRig(UWorld* World) const
{
	if (!World)
	{
		return nullptr;
	}

	for (TActorIterator<AJWeatherDefaultSkyRig> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			return *It;
		}
	}

	return nullptr;
}

FVector SJWeatherEditorPreviewPanel::GetCameraOrOriginLocation(UWorld* World, const bool bIsPIE) const
{
	if (bIsPIE && World)
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APlayerCameraManager* CamMgr = PC->PlayerCameraManager)
			{
				return CamMgr->GetCameraLocation();
			}
			if (const APawn* Pawn = PC->GetPawn())
			{
				return Pawn->GetActorLocation();
			}
		}
	}

	if (GCurrentLevelEditingViewportClient)
	{
		return GCurrentLevelEditingViewportClient->GetViewLocation();
	}

	return FVector::ZeroVector;
}

void SJWeatherEditorPreviewPanel::RequestViewportRedraw() const
{
	if (GEditor)
	{
		GEditor->RedrawLevelEditingViewports();
	}
}

void SJWeatherEditorPreviewPanel::FlushModulesImmediate(UJWeatherWorldSubsystem* Subsystem) const
{
	if (!Subsystem)
	{
		return;
	}

	const FJWeatherState& CurrentState = Subsystem->GetCurrentGlobalWeather();
	TArray<TObjectPtr<UJWeatherModule>, TInlineAllocator<16>> ModulesSnapshot;
	ModulesSnapshot.Append(Subsystem->GetModules());
	FEditorScriptExecutionGuard ScriptGuard;
	for (const TObjectPtr<UJWeatherModule>& Module : ModulesSnapshot)
	{
		if (IsValid(Module) && Module->bEnabled)
		{
			Module->ApplyWeatherState(CurrentState, 0.0f);
		}
	}
}

bool SJWeatherEditorPreviewPanel::ApplySkyRigChange(
	const FText& TransactionLabel,
	const TFunctionRef<void(AJWeatherDefaultSkyRig&)>& Mutator)
{
	bool bIsPIE = false;
	UWorld* World = ResolveTargetWorld(bIsPIE);
	AJWeatherDefaultSkyRig* SkyRig = ResolveSkyRig(World);
	if (!SkyRig)
	{
		return false;
	}

	TOptional<FScopedTransaction> Transaction;
	if (!bIsPIE)
	{
		Transaction.Emplace(TransactionLabel);
		SkyRig->Modify();
	}

	Mutator(*SkyRig);

	if (UJWeatherWorldSubsystem* Subsystem = World ? World->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr)
	{
		FlushModulesImmediate(Subsystem);
	}

	RequestViewportRedraw();
	return true;
}

void SJWeatherEditorPreviewPanel::ApplyPresetByPath(const FString& AssetObjectPath, const FString& DisplayLabel, const float SuggestedTimeOfDayHours)
{
	UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
	if (!Subsystem)
	{
		LastActionMessage = LOCTEXT("NoSubsystemPreset", "No active UJWeatherWorldSubsystem.");
		return;
	}

	UJWeatherPreset* Preset = LoadObject<UJWeatherPreset>(nullptr, *AssetObjectPath);
	if (!Preset)
	{
		LastActionMessage = FText::Format(
			LOCTEXT("PresetLoadFailed", "Failed to load preset: {0}"),
			FText::FromString(AssetObjectPath));
		return;
	}

	// Delegate cleanly to Subsystem::SetWeatherPreset so both ManualDriver and TransitionGraphDriver
	// handle the preset transition without being destroyed.
	Subsystem->SetWeatherPreset(Preset, TransitionDurationSeconds);

	bool bUpdatedTimeOfDay = false;
	if (SuggestedTimeOfDayHours >= 0.0f)
	{
		bUpdatedTimeOfDay = ApplySkyRigChange(
			LOCTEXT("ApplyPresetTimeOfDayTx", "JWeather Set Preset Time of Day"),
			[SuggestedTimeOfDayHours](AJWeatherDefaultSkyRig& SkyRig)
			{
				SkyRig.SetTimeOfDayHours(SuggestedTimeOfDayHours);
			});
	}

	// Push immediately when instant scrubbing so the viewport reflects the change without waiting for a tick.
	if (TransitionDurationSeconds <= 0.0f && !bUpdatedTimeOfDay)
	{
		FlushModulesImmediate(Subsystem);
	}

	RequestViewportRedraw();
	if (bUpdatedTimeOfDay)
	{
		LastActionMessage = FText::Format(
			LOCTEXT("PresetAppliedWithTime", "Applied '{0}' ({1}s transition, Time: {2}h)."),
			FText::FromString(DisplayLabel),
			FText::AsNumber(TransitionDurationSeconds),
			FText::FromString(FString::Printf(TEXT("%.1f"), SuggestedTimeOfDayHours)));
	}
	else
	{
		LastActionMessage = FText::Format(
			LOCTEXT("PresetApplied", "Applied '{0}' ({1}s transition)."),
			FText::FromString(DisplayLabel),
			FText::AsNumber(TransitionDurationSeconds));
	}
}

void SJWeatherEditorPreviewPanel::ApplyModifiedState(const TFunctionRef<void(FJWeatherState&)>& Mutator)
{
	UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
	if (!Subsystem)
	{
		return;
	}

	FJWeatherState UpdatedState = Subsystem->GetCurrentGlobalWeather();
	Mutator(UpdatedState);

	// Delegate cleanly to Subsystem::SetWeatherStateImmediate so active drivers stay intact
	// and sync their state instead of being torn down.
	Subsystem->SetWeatherStateImmediate(UpdatedState);
	FlushModulesImmediate(Subsystem);
	RequestViewportRedraw();
}

void SJWeatherEditorPreviewPanel::ApplySurfaceSlider(const bool bIsWetness, const float NewValue)
{
	UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
	if (!Subsystem)
	{
		return;
	}

	const float ClampedValue = FMath::Clamp(NewValue, 0.0f, 1.0f);

	FJWeatherSurfaceSimState SimState = Subsystem->GetSurfaceSimState();
	if (bIsWetness)
	{
		SimState.Wetness = ClampedValue;
	}
	else
	{
		SimState.SnowAccumulation = ClampedValue;
	}
	Subsystem->SetSurfaceSimStateImmediate(SimState);

	ApplyModifiedState([bIsWetness, ClampedValue, SimState](FJWeatherState& State)
	{
		State.SurfaceSimState = SimState;
		FJWeatherSurfaceFragment& Surface = State.FindOrAddFragment<FJWeatherSurfaceFragment>();
		if (bIsWetness)
		{
			Surface.TargetWetness = ClampedValue;
		}
		else
		{
			Surface.TargetSnowAccumulation = ClampedValue;
		}
	});
}

void SJWeatherEditorPreviewPanel::HandleSpawnStormCell()
{
	bool bIsPIE = false;
	UWorld* World = ResolveTargetWorld(bIsPIE);
	UJWeatherWorldSubsystem* Subsystem = World ? World->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr;
	if (!Subsystem)
	{
		LastActionMessage = LOCTEXT("NoSubsystemStorm", "No active UJWeatherWorldSubsystem.");
		return;
	}

	UJWeatherPreset* StormPreset = LoadObject<UJWeatherPreset>(nullptr, JWeatherPreviewPanelInternal::ThunderstormPresetPath);

	FJWeatherStormCell Cell;
	Cell.Origin = GetCameraOrOriginLocation(World, bIsPIE);
	Cell.Velocity = FVector(500.0, 200.0, 0.0);
	Cell.SpawnTimeSeconds = Subsystem->GetWeatherTimeSeconds();
	Cell.LifetimeSeconds = 0.0f;
	Cell.Radius = 50000.0f;
	Cell.InnerRadius = 15000.0f;
	Cell.Intensity = 1.0f;
	Cell.StormPreset = StormPreset;

	const int32 CellId = Subsystem->AddStormCell(Cell);
	RequestViewportRedraw();

	LastActionMessage = FText::Format(
		LOCTEXT("StormSpawned", "Spawned Storm Cell #{0} ({1})."),
		FText::AsNumber(CellId),
		StormPreset ? LOCTEXT("StormWithPreset", "Thunderstorm") : LOCTEXT("StormNoPreset", "no preset loaded"));
}

void SJWeatherEditorPreviewPanel::HandleClearStormCells()
{
	UJWeatherWorldSubsystem* Subsystem = ResolveSubsystem();
	if (!Subsystem)
	{
		return;
	}

	const int32 Count = Subsystem->GetStormCells().Num();
	Subsystem->ClearStormCells();
	RequestViewportRedraw();

	LastActionMessage = FText::Format(
		LOCTEXT("StormsCleared", "Cleared {0} storm cell(s)."),
		FText::AsNumber(Count));
}

void SJWeatherEditorPreviewPanel::HandleTriggerLightning()
{
	bool bIsPIE = false;
	UWorld* World = ResolveTargetWorld(bIsPIE);
	UJWeatherWorldSubsystem* Subsystem = World ? World->GetSubsystem<UJWeatherWorldSubsystem>() : nullptr;
	if (!Subsystem)
	{
		LastActionMessage = LOCTEXT("NoSubsystemLightning", "No active UJWeatherWorldSubsystem.");
		return;
	}

	const FVector StrikeLocation = GetCameraOrOriginLocation(World, bIsPIE) + FVector(15000.0, 0.0, 0.0);
	bool bTriggered = false;

	for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
	{
		if (!IsValid(Module) || !Module->bEnabled)
		{
			continue;
		}

		if (UJWeatherPrecipitationFXModule* FXModule = Cast<UJWeatherPrecipitationFXModule>(Module.Get()))
		{
			FXModule->TriggerLightningStrike(StrikeLocation, 3.0f);
			bTriggered = true;
		}
	}

	if (!bTriggered)
	{
		for (const TObjectPtr<UJWeatherModule>& Module : Subsystem->GetModules())
		{
			if (!IsValid(Module) || !Module->bEnabled)
			{
				continue;
			}

			if (UJWeatherSkyAtmosphereModule* SkyModule = Cast<UJWeatherSkyAtmosphereModule>(Module.Get()))
			{
				SkyModule->SetLightningFlashBoost(3.0f);
				bTriggered = true;
			}
		}
	}

	RequestViewportRedraw();
	LastActionMessage = bTriggered
		? LOCTEXT("LightningTriggered", "Triggered lightning strike.")
		: LOCTEXT("LightningNoModule", "No active PrecipitationFX or SkyAtmosphere module found.");
}

void SJWeatherEditorPreviewPanel::HandleRandomizeClouds()
{
	if (!ResolveSubsystem())
	{
		LastActionMessage = LOCTEXT("NoSubsystemRandomizeClouds", "No active UJWeatherWorldSubsystem.");
		return;
	}

	const float NewSeed = FMath::FRandRange(0.0f, 100.0f);
	const float NewWarp = FMath::FRandRange(0.2f, 0.75f);

	auto GentlyVaryWeight = [](const float Weight) -> float
	{
		if (Weight <= 0.05f)
		{
			return Weight;
		}
		return FMath::Clamp(Weight + FMath::FRandRange(-0.12f, 0.12f), 0.05f, 1.0f);
	};

	ApplyModifiedState([NewSeed, NewWarp, GentlyVaryWeight](FJWeatherState& State)
	{
		FJWeatherCloudFragment& Cloud = State.FindOrAddFragment<FJWeatherCloudFragment>();
		Cloud.CloudVariationSeed = NewSeed;
		Cloud.CloudShapeWarp = NewWarp;
		Cloud.CumulusWeight = GentlyVaryWeight(Cloud.CumulusWeight);
		Cloud.ToweringWeight = GentlyVaryWeight(Cloud.ToweringWeight);
		Cloud.MackerelWeight = GentlyVaryWeight(Cloud.MackerelWeight);
		Cloud.CirrusCoverage = GentlyVaryWeight(Cloud.CirrusCoverage);
		Cloud.StratusWeight = GentlyVaryWeight(Cloud.StratusWeight);
		Cloud.AnvilStormWeight = GentlyVaryWeight(Cloud.AnvilStormWeight);
		Cloud.LenticularWeight = GentlyVaryWeight(Cloud.LenticularWeight);
	});

	LastActionMessage = FText::Format(
		LOCTEXT("CloudsRandomized", "Randomized clouds (Seed: {0}, Warp: {1})."),
		FText::FromString(FString::Printf(TEXT("%.1f"), NewSeed)),
		FText::FromString(FString::Printf(TEXT("%.2f"), NewWarp)));
}

TSharedRef<SWidget> SJWeatherEditorPreviewPanel::BuildSectionHeader(const FText& Title) const
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("DetailsView.CategoryTop"))
		.Padding(FMargin(6.0f, 3.0f))
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
			.Text(Title)
		];
}

TSharedRef<SWidget> SJWeatherEditorPreviewPanel::BuildSliderRow(
	const FText& Label,
	const float MinValue,
	const float MaxValue,
	const float Delta,
	const int32 MaxFractionalDigits,
	TAttribute<float> ValueAttribute,
	TFunction<void(float)> OnChanged,
	const FText& ToolTipText,
	const float MaxSliderValue) const
{
	const float ResolvedMaxSlider = (MaxSliderValue >= MinValue) ? MaxSliderValue : MaxValue;
	return SNew(SHorizontalBox)
		.ToolTipText(ToolTipText)
		+ SHorizontalBox::Slot()
		.FillWidth(0.45f)
		.VAlign(VAlign_Center)
		.Padding(4.0f, 2.0f)
		[
			SNew(STextBlock)
			.Font(FAppStyle::GetFontStyle("PropertyWindow.NormalFont"))
			.Text(Label)
		]
		+ SHorizontalBox::Slot()
		.FillWidth(0.55f)
		.VAlign(VAlign_Center)
		.Padding(2.0f, 2.0f)
		[
			SNew(SSpinBox<float>)
			.MinValue(MinValue)
			.MaxValue(MaxValue)
			.MinSliderValue(MinValue)
			.MaxSliderValue(ResolvedMaxSlider)
			.Delta(Delta)
			.MinFractionalDigits(FMath::Min(MaxFractionalDigits, 2))
			.MaxFractionalDigits(MaxFractionalDigits)
			.Value(MoveTemp(ValueAttribute))
			.OnValueChanged_Lambda([Fn = MoveTemp(OnChanged)](const float NewValue)
			{
				if (Fn)
				{
					Fn(NewValue);
				}
			})
		];
}

#undef LOCTEXT_NAMESPACE
