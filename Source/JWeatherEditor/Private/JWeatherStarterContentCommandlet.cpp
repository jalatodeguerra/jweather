// Copyright JWeather. All Rights Reserved.

#include "JWeatherStarterContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "Editor.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "JWeatherLog.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionDotProduct.h"
#include "Materials/MaterialExpressionFloor.h"
#include "Materials/MaterialExpressionFrac.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionIf.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionNormalize.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "MetasoundBuilderBase.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundEditorSubsystem.h"
#include "MetasoundFrontendDocument.h"
#include "MetasoundFrontendLiteral.h"
#include "MetasoundSource.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraParameterCollection.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraTypes.h"
#include "NiagaraUserRedirectionParameterStore.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace JWeatherStarterContentInternal
{
	static const FName JW_MoonPhaseParam(TEXT("JW_MoonPhase"));
	static const FName JW_NightFactorParam(TEXT("JW_NightFactor"));
	static const FName JW_MoonDirectionParam(TEXT("JW_MoonDirection"));
	static const FName JW_MoonColorParam(TEXT("JW_MoonColor"));

	static FGameplayTag GetOrAddTag(const TCHAR* TagString)
	{
		const FName TagName(TagString);
		FGameplayTag Tag = UGameplayTagsManager::Get().RequestGameplayTag(TagName, false);
		if (!Tag.IsValid())
		{
			Tag = UGameplayTagsManager::Get().AddNativeGameplayTag(TagName, TEXT("JWeather starter content tag"));
		}
		return Tag;
	}

	static void AddScalarParam(UMaterialParameterCollection* MPC, const FName& Name, const float DefaultValue)
	{
		FCollectionScalarParameter Param;
		Param.ParameterName = Name;
		Param.DefaultValue = DefaultValue;
		Param.Id = FGuid::NewGuid();
		MPC->ScalarParameters.Add(Param);
	}

	static void AddVectorParam(UMaterialParameterCollection* MPC, const FName& Name, const FLinearColor& DefaultValue)
	{
		FCollectionVectorParameter Param;
		Param.ParameterName = Name;
		Param.DefaultValue = DefaultValue;
		Param.Id = FGuid::NewGuid();
		MPC->VectorParameters.Add(Param);
	}

	template <typename T>
	static T* AddFunctionExpression(UMaterialFunction* Func, const int32 PosX, const int32 PosY)
	{
		T* Expr = NewObject<T>(Func, T::StaticClass(), NAME_None, RF_Transactional);
		Expr->Function = Func;
		Expr->MaterialExpressionEditorX = PosX;
		Expr->MaterialExpressionEditorY = PosY;
#if WITH_EDITOR
		Expr->UpdateMaterialExpressionGuid(true, false);
#endif
		Func->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	}

#if WITH_EDITORONLY_DATA
	static UMaterialExpressionCollectionParameter* AddMPCParam(
		UMaterialFunction* Func,
		UMaterialParameterCollection* SourceMPC,
		const FName& ParameterName,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionCollectionParameter* Expr =
			AddFunctionExpression<UMaterialExpressionCollectionParameter>(Func, PosX, PosY);
		Expr->Collection = SourceMPC;
		Expr->ParameterName = ParameterName;
		Expr->ParameterId = SourceMPC->GetParameterId(ParameterName);
		return Expr;
	}

	static UMaterialExpressionFunctionInput* AddFunctionInput(
		UMaterialFunction* Func,
		const TCHAR* Name,
		const EFunctionInputType InputType,
		const FVector4f& DefaultValue,
		const int32 SortPriority,
		const int32 PosX,
		const int32 PosY,
		const TCHAR* Description = nullptr)
	{
		UMaterialExpressionFunctionInput* Expr =
			AddFunctionExpression<UMaterialExpressionFunctionInput>(Func, PosX, PosY);
		Expr->InputName = Name;
		Expr->InputType = InputType;
		Expr->PreviewValue = DefaultValue;
		Expr->bUsePreviewValueAsDefault = true;
		Expr->SortPriority = SortPriority;
		if (Description)
		{
			Expr->Description = Description;
		}
		return Expr;
	}

	static UMaterialExpressionFunctionOutput* AddFunctionOutput(
		UMaterialFunction* Func,
		const TCHAR* Name,
		const int32 SortPriority,
		const int32 PosX,
		const int32 PosY,
		UMaterialExpression* SourceExpr,
		const int32 SourceOutputIndex = 0,
		const TCHAR* Description = nullptr)
	{
		UMaterialExpressionFunctionOutput* Expr =
			AddFunctionExpression<UMaterialExpressionFunctionOutput>(Func, PosX, PosY);
		Expr->OutputName = Name;
		Expr->SortPriority = SortPriority;
		if (Description)
		{
			Expr->Description = Description;
		}
		if (SourceExpr)
		{
			Expr->A.Connect(SourceOutputIndex, SourceExpr);
		}
		return Expr;
	}

	static UMaterialExpressionComponentMask* AddComponentMask(
		UMaterialFunction* Func,
		UMaterialExpression* SourceExpr,
		const bool bR,
		const bool bG,
		const bool bB,
		const bool bA,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionComponentMask* Expr =
			AddFunctionExpression<UMaterialExpressionComponentMask>(Func, PosX, PosY);
		Expr->R = bR ? 1 : 0;
		Expr->G = bG ? 1 : 0;
		Expr->B = bB ? 1 : 0;
		Expr->A = bA ? 1 : 0;
		if (SourceExpr)
		{
			Expr->Input.Connect(0, SourceExpr);
		}
		return Expr;
	}

	template <typename T>
	static T* AddMaterialExpression(UMaterial* Material, const int32 PosX, const int32 PosY)
	{
		T* Expr = NewObject<T>(Material, T::StaticClass(), NAME_None, RF_Transactional);
		Expr->Material = Material;
		Expr->MaterialExpressionEditorX = PosX;
		Expr->MaterialExpressionEditorY = PosY;
#if WITH_EDITOR
		Expr->UpdateMaterialExpressionGuid(true, false);
#endif
		Material->GetExpressionCollection().AddExpression(Expr);
		return Expr;
	}

	static UMaterialExpressionCollectionParameter* AddMaterialMPCParam(
		UMaterial* Material,
		UMaterialParameterCollection* SourceMPC,
		const FName& ParameterName,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionCollectionParameter* Expr =
			AddMaterialExpression<UMaterialExpressionCollectionParameter>(Material, PosX, PosY);
		Expr->Collection = SourceMPC;
		Expr->ParameterName = ParameterName;
		Expr->ParameterId = SourceMPC->GetParameterId(ParameterName);
		return Expr;
	}

	static UMaterialExpressionComponentMask* AddMaterialComponentMask(
		UMaterial* Material,
		UMaterialExpression* SourceExpr,
		const bool bR,
		const bool bG,
		const bool bB,
		const bool bA,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionComponentMask* Expr =
			AddMaterialExpression<UMaterialExpressionComponentMask>(Material, PosX, PosY);
		Expr->R = bR ? 1 : 0;
		Expr->G = bG ? 1 : 0;
		Expr->B = bB ? 1 : 0;
		Expr->A = bA ? 1 : 0;
		if (SourceExpr)
		{
			Expr->Input.Connect(0, SourceExpr);
		}
		return Expr;
	}
#endif // WITH_EDITORONLY_DATA

	static UNiagaraEmitter* LoadFirstAvailableEmitterTemplate(TConstArrayView<const TCHAR*> CandidatePaths)
	{
		for (const TCHAR* Path : CandidatePaths)
		{
			if (!Path)
			{
				continue;
			}
			if (UNiagaraEmitter* Emitter = LoadObject<UNiagaraEmitter>(nullptr, Path))
			{
				return Emitter;
			}
		}
		return nullptr;
	}

	static void AddFloatUserParam(UNiagaraSystem& System, const TCHAR* Name, const float DefaultValue)
	{
		const FNiagaraVariable Var(FNiagaraTypeDefinition::GetFloatDef(), FName(Name));
		System.GetExposedParameters().AddParameter(Var, true);
		System.GetExposedParameters().SetParameterValue<float>(DefaultValue, Var, false);
	}

	static void AddVec3UserParam(UNiagaraSystem& System, const TCHAR* Name, const FVector3f& DefaultValue)
	{
		const FNiagaraVariable Var(FNiagaraTypeDefinition::GetVec3Def(), FName(Name));
		System.GetExposedParameters().AddParameter(Var, true);
		System.GetExposedParameters().SetParameterValue<FVector3f>(DefaultValue, Var, false);
	}

	static void AddRenderTargetUserParam(UNiagaraSystem& System, const TCHAR* Name)
	{
		const FNiagaraVariable Var(FNiagaraTypeDefinition::GetUTextureRenderTargetDef(), FName(Name));
		System.GetExposedParameters().AddParameter(Var, true);
	}

	static bool SetMetaSoundFloatDefault(
		UMetaSoundSourceBuilder* Builder,
		const FMetaSoundNodeHandle& NodeHandle,
		const FName& InputName,
		const float Value)
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		const FMetaSoundBuilderNodeInputHandle InputHandle = Builder->FindNodeInputByName(NodeHandle, InputName, Result);
		if (Result != EMetaSoundBuilderResult::Succeeded)
		{
			return false;
		}
		FMetasoundFrontendLiteral Literal;
		Literal.Set(Value);
		Builder->SetNodeInputDefault(InputHandle, Literal, Result);
		return Result == EMetaSoundBuilderResult::Succeeded;
	}

	static bool SetMetaSoundIntDefault(
		UMetaSoundSourceBuilder* Builder,
		const FMetaSoundNodeHandle& NodeHandle,
		const FName& InputName,
		const int32 Value)
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		const FMetaSoundBuilderNodeInputHandle InputHandle = Builder->FindNodeInputByName(NodeHandle, InputName, Result);
		if (Result != EMetaSoundBuilderResult::Succeeded)
		{
			return false;
		}
		FMetasoundFrontendLiteral Literal;
		Literal.Set(Value);
		Builder->SetNodeInputDefault(InputHandle, Literal, Result);
		return Result == EMetaSoundBuilderResult::Succeeded;
	}

	static bool SetMetaSoundBoolDefault(
		UMetaSoundSourceBuilder* Builder,
		const FMetaSoundNodeHandle& NodeHandle,
		const FName& InputName,
		const bool Value)
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		const FMetaSoundBuilderNodeInputHandle InputHandle = Builder->FindNodeInputByName(NodeHandle, InputName, Result);
		if (Result != EMetaSoundBuilderResult::Succeeded)
		{
			return false;
		}
		FMetasoundFrontendLiteral Literal;
		Literal.Set(Value);
		Builder->SetNodeInputDefault(InputHandle, Literal, Result);
		return Result == EMetaSoundBuilderResult::Succeeded;
	}

	static FMetaSoundBuilderNodeOutputHandle AddMetaSoundFloatInput(
		UMetaSoundSourceBuilder* Builder,
		const FName& InputName,
		const float DefaultValue)
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		FMetasoundFrontendLiteral Literal;
		Literal.Set(DefaultValue);
		return Builder->AddGraphInputNode(InputName, TEXT("Float"), Literal, Result);
	}

	static FMetaSoundBuilderNodeOutputHandle AddMetaSoundTriggerInput(
		UMetaSoundSourceBuilder* Builder,
		const FName& InputName)
	{
		EMetaSoundBuilderResult Result = EMetaSoundBuilderResult::Failed;
		const FMetasoundFrontendLiteral EmptyLiteral;
		return Builder->AddGraphInputNode(InputName, TEXT("Trigger"), EmptyLiteral, Result);
	}

	static bool ConnectMetaSoundHandles(
		UMetaSoundSourceBuilder* Builder,
		const FMetaSoundBuilderNodeOutputHandle& Output,
		const FMetaSoundNodeHandle& DestNode,
		const FName& DestInputName)
	{
		EMetaSoundBuilderResult FindResult = EMetaSoundBuilderResult::Failed;
		const FMetaSoundBuilderNodeInputHandle DestInput = Builder->FindNodeInputByName(DestNode, DestInputName, FindResult);
		if (FindResult != EMetaSoundBuilderResult::Succeeded)
		{
			return false;
		}
		EMetaSoundBuilderResult ConnResult = EMetaSoundBuilderResult::Failed;
		Builder->ConnectNodes(Output, DestInput, ConnResult);
		return ConnResult == EMetaSoundBuilderResult::Succeeded;
	}

	static bool ConnectMetaSoundNodes(
		UMetaSoundSourceBuilder* Builder,
		const FMetaSoundNodeHandle& SourceNode,
		const FName& SourceOutputName,
		const FMetaSoundNodeHandle& DestNode,
		const FName& DestInputName)
	{
		EMetaSoundBuilderResult OutResult = EMetaSoundBuilderResult::Failed;
		const FMetaSoundBuilderNodeOutputHandle SrcOut = Builder->FindNodeOutputByName(SourceNode, SourceOutputName, OutResult);
		if (OutResult != EMetaSoundBuilderResult::Succeeded)
		{
			return false;
		}
		return ConnectMetaSoundHandles(Builder, SrcOut, DestNode, DestInputName);
	}

	static FJWeatherTransitionEdge MakeEdge(
		UJWeatherPreset* Target,
		const float Weight,
		const float MinDuration,
		const float MaxDuration)
	{
		FJWeatherTransitionEdge Edge;
		Edge.TargetPreset = Target;
		Edge.Weight = Weight;
		Edge.MinTransitionDuration = MinDuration;
		Edge.MaxTransitionDuration = MaxDuration;
		return Edge;
	}

	static FString NormalizeMountPath(FString InMount)
	{
		InMount.TrimStartAndEndInline();
		if (InMount.IsEmpty())
		{
			return TEXT("/JWeather");
		}
		if (!InMount.StartsWith(TEXT("/")))
		{
			InMount = TEXT("/") + InMount;
		}
		while (InMount.Len() > 1 && InMount.EndsWith(TEXT("/")))
		{
			InMount.LeftChopInline(1);
		}
		return InMount;
	}
}

UJWeatherStarterContentCommandlet::UJWeatherStarterContentCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UJWeatherStarterContentCommandlet::Main(const FString& Params)
{
	FString OutputMount = TEXT("/JWeather");
	FParse::Value(*Params, TEXT("OutputMount="), OutputMount);
	OutputMount = JWeatherStarterContentInternal::NormalizeMountPath(OutputMount);

	UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: generating starter assets under '%s'..."), *OutputMount);

	UMaterialParameterCollection* MPC = CreateMaterialParameterCollection(OutputMount);
	if (!MPC)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MPC_JWeather."));
		return 1;
	}

	UNiagaraParameterCollection* NPC = CreateNiagaraParameterCollection(OutputMount, MPC);
	if (!NPC)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create NPC_JWeather."));
		return 1;
	}

	UMaterialFunction* SurfaceMF = CreateSurfaceMaterialFunction(OutputMount, MPC);
	if (!SurfaceMF)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MF_JWeatherSurface."));
		return 1;
	}

	UMaterialFunction* FoliageWindMF = CreateFoliageWindMaterialFunction(OutputMount, MPC);
	if (!FoliageWindMF)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MF_JWeatherFoliageWind."));
		return 1;
	}

	UMaterial* AnimeSkyMat = CreateAnimeSkyMaterial(OutputMount, MPC);
	if (!AnimeSkyMat)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create M_JWeather_AnimeSky."));
		return 1;
	}

	UMaterial* MoonDiscMat = CreateMoonDiscMaterial(OutputMount, MPC);
	if (!MoonDiscMat)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create M_JWeather_MoonDisc."));
		return 1;
	}

	UMaterialFunction* StylizedSurfaceMF = CreateStylizedSurfaceMaterialFunction(OutputMount, MPC);
	if (!StylizedSurfaceMF)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MF_JWeatherStylizedSurface."));
		return 1;
	}

	const FString PresetsMount = OutputMount + TEXT("/Presets");

	// 1. Clear
	UJWeatherPreset* ClearPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Clear"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Clear"));
		Preset->DisplayName = FText::FromString(TEXT("Clear"));
		Preset->DefaultTransitionDuration = 12.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.0f;
		Atmos.MoonIntensityMultiplier = 1.0f;
		Atmos.SkyLightIntensityMultiplier = 1.0f;
		Atmos.RayleighScatteringMultiplier = 1.0f;
		Atmos.MieScatteringMultiplier = 0.8f;
		Atmos.AerialPerspectiveDistanceScale = 1.0f;
		Atmos.AtmosphereTint = FLinearColor::White;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.15f;
		Cloud.Density = 0.35f;
		Cloud.AltitudeKm = 2.5f;
		Cloud.LayerHeightKm = 3.5f;
		Cloud.WindDriftSpeed = 0.8f;
		Cloud.LightAttenuation = 0.05f;
		Cloud.CloudTint = FLinearColor::White;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.002f;
		Fog.FogHeightFalloff = 0.25f;
		Fog.StartDistance = 2000.0f;
		Fog.FogInscatteringColor = FLinearColor(0.45f, 0.65f, 1.0f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.2f;
		Fog.VolumetricFogExtinctionScale = 0.8f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 45.0f;
		Wind.WindSpeed = 2.5f;
		Wind.GustStrength = 0.1f;
		Wind.GustFrequency = 0.3f;
		Wind.Turbulence = 0.08f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessAccumulationRate = 0.25f;
		Surface.WetnessDryingRate = 0.12f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.1f;
		Surface.SnowMeltRate = 0.12f;
		Surface.TemperatureCelsius = 22.0f;
		Surface.Humidity = 0.35f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.6f;
		Audio.IndoorLowPassCutoffHz = 1400.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 2. Overcast
	UJWeatherPreset* OvercastPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Overcast"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Overcast"));
		Preset->DisplayName = FText::FromString(TEXT("Overcast"));
		Preset->DefaultTransitionDuration = 14.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.45f;
		Atmos.MoonIntensityMultiplier = 0.5f;
		Atmos.SkyLightIntensityMultiplier = 0.85f;
		Atmos.RayleighScatteringMultiplier = 0.9f;
		Atmos.MieScatteringMultiplier = 1.25f;
		Atmos.AerialPerspectiveDistanceScale = 0.9f;
		Atmos.AtmosphereTint = FLinearColor(0.84f, 0.87f, 0.92f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.82f;
		Cloud.Density = 0.7f;
		Cloud.AltitudeKm = 1.8f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 1.5f;
		Cloud.LightAttenuation = 0.45f;
		Cloud.CloudTint = FLinearColor(0.76f, 0.79f, 0.83f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.008f;
		Fog.FogHeightFalloff = 0.2f;
		Fog.StartDistance = 500.0f;
		Fog.FogInscatteringColor = FLinearColor(0.55f, 0.60f, 0.68f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.15f;
		Fog.VolumetricFogExtinctionScale = 1.1f;
		Fog.SkyLightInscatteringStrength = 0.9f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 70.0f;
		Wind.WindSpeed = 6.5f;
		Wind.GustStrength = 0.25f;
		Wind.GustFrequency = 0.45f;
		Wind.Turbulence = 0.2f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessAccumulationRate = 0.2f;
		Surface.WetnessDryingRate = 0.05f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.1f;
		Surface.SnowMeltRate = 0.06f;
		Surface.TemperatureCelsius = 16.0f;
		Surface.Humidity = 0.65f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.8f;
		Audio.IndoorLowPassCutoffHz = 1200.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 3. Rain
	UJWeatherPreset* RainPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Rain"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Rain"));
		Preset->DisplayName = FText::FromString(TEXT("Rain"));
		Preset->DefaultTransitionDuration = 10.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.25f;
		Atmos.MoonIntensityMultiplier = 0.3f;
		Atmos.SkyLightIntensityMultiplier = 0.65f;
		Atmos.RayleighScatteringMultiplier = 0.8f;
		Atmos.MieScatteringMultiplier = 1.6f;
		Atmos.AerialPerspectiveDistanceScale = 0.75f;
		Atmos.AtmosphereTint = FLinearColor(0.68f, 0.74f, 0.82f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.90f;
		Cloud.Density = 0.85f;
		Cloud.AltitudeKm = 1.5f;
		Cloud.LayerHeightKm = 5.5f;
		Cloud.WindDriftSpeed = 2.4f;
		Cloud.LightAttenuation = 0.65f;
		Cloud.CloudTint = FLinearColor(0.54f, 0.59f, 0.66f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.019f;
		Fog.FogHeightFalloff = 0.17f;
		Fog.StartDistance = 150.0f;
		Fog.FogInscatteringColor = FLinearColor(0.40f, 0.46f, 0.55f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.25f;
		Fog.VolumetricFogExtinctionScale = 1.6f;
		Fog.SkyLightInscatteringStrength = 0.78f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 0.92f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.1f;
		Precip.FallSpeedMultiplier = 1.25f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 110.0f;
		Wind.WindSpeed = 14.5f;
		Wind.GustStrength = 0.55f;
		Wind.GustFrequency = 0.75f;
		Wind.Turbulence = 0.45f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.95f;
		Surface.WetnessAccumulationRate = 0.35f;
		Surface.WetnessDryingRate = 0.04f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.05f;
		Surface.SnowMeltRate = 0.08f;
		Surface.TemperatureCelsius = 13.0f;
		Surface.Humidity = 0.88f;
		Surface.PuddleRippleMultiplier = 1.25f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 1.0f;
		Audio.IndoorLowPassCutoffHz = 950.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 4. Thunderstorm
	UJWeatherPreset* ThunderstormPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Thunderstorm"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Thunderstorm"));
		Preset->DisplayName = FText::FromString(TEXT("Thunderstorm"));
		Preset->DefaultTransitionDuration = 8.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.10f;
		Atmos.MoonIntensityMultiplier = 0.15f;
		Atmos.SkyLightIntensityMultiplier = 0.40f;
		Atmos.RayleighScatteringMultiplier = 0.6f;
		Atmos.MieScatteringMultiplier = 2.0f;
		Atmos.AerialPerspectiveDistanceScale = 0.55f;
		Atmos.AtmosphereTint = FLinearColor(0.42f, 0.47f, 0.56f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 1.0f;
		Cloud.Density = 1.0f;
		Cloud.AltitudeKm = 1.1f;
		Cloud.LayerHeightKm = 7.5f;
		Cloud.WindDriftSpeed = 4.6f;
		Cloud.LightAttenuation = 0.92f;
		Cloud.CloudTint = FLinearColor(0.18f, 0.21f, 0.28f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.032f;
		Fog.FogHeightFalloff = 0.14f;
		Fog.StartDistance = 80.0f;
		Fog.FogInscatteringColor = FLinearColor(0.20f, 0.25f, 0.34f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.32f;
		Fog.VolumetricFogExtinctionScale = 2.1f;
		Fog.SkyLightInscatteringStrength = 0.60f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 1.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.35f;
		Precip.FallSpeedMultiplier = 1.55f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 135.0f;
		Wind.WindSpeed = 24.0f;
		Wind.GustStrength = 0.85f;
		Wind.GustFrequency = 1.1f;
		Wind.Turbulence = 0.72f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 1.0f;
		Surface.WetnessAccumulationRate = 0.5f;
		Surface.WetnessDryingRate = 0.03f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.0f;
		Surface.SnowMeltRate = 0.08f;
		Surface.TemperatureCelsius = 11.0f;
		Surface.Humidity = 0.96f;
		Surface.PuddleRippleMultiplier = 2.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 1.25f;
		Audio.IndoorLowPassCutoffHz = 750.0f;
		Audio.MinThunderDelaySeconds = 0.3f;
		Audio.MaxThunderDelaySeconds = 4.5f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = true;
		Lightning.StrikesPerMinute = 8.0f;
		Lightning.FlashIntensity = 6.5f;
		Lightning.FlashColor = FLinearColor(0.85f, 0.92f, 1.0f, 1.0f);
		Lightning.MinStrikeRadiusCm = 15000.0f;
		Lightning.MaxStrikeRadiusCm = 80000.0f;
		Lightning.bTriggerGameplayEvents = true;
		Preset->SetFragment(Lightning);
	});

	// 5. HeavySnow
	UJWeatherPreset* HeavySnowPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_HeavySnow"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.HeavySnow"));
		Preset->DisplayName = FText::FromString(TEXT("Heavy Snow"));
		Preset->DefaultTransitionDuration = 16.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.30f;
		Atmos.MoonIntensityMultiplier = 0.45f;
		Atmos.SkyLightIntensityMultiplier = 0.90f;
		Atmos.RayleighScatteringMultiplier = 1.0f;
		Atmos.MieScatteringMultiplier = 1.8f;
		Atmos.AerialPerspectiveDistanceScale = 0.65f;
		Atmos.AtmosphereTint = FLinearColor(0.82f, 0.88f, 0.98f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.94f;
		Cloud.Density = 0.80f;
		Cloud.AltitudeKm = 1.4f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 2.0f;
		Cloud.LightAttenuation = 0.60f;
		Cloud.CloudTint = FLinearColor(0.84f, 0.88f, 0.95f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.034f;
		Fog.FogHeightFalloff = 0.13f;
		Fog.StartDistance = 120.0f;
		Fog.FogInscatteringColor = FLinearColor(0.76f, 0.82f, 0.92f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.35f;
		Fog.VolumetricFogExtinctionScale = 1.9f;
		Fog.SkyLightInscatteringStrength = 1.1f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Snow"));
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 1.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.35f;
		Precip.FallSpeedMultiplier = 0.75f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 20.0f;
		Wind.WindSpeed = 14.0f;
		Wind.GustStrength = 0.55f;
		Wind.GustFrequency = 0.65f;
		Wind.Turbulence = 0.45f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.1f;
		Surface.WetnessAccumulationRate = 0.05f;
		Surface.WetnessDryingRate = 0.03f;
		Surface.TargetSnowAccumulation = 1.0f;
		Surface.SnowAccumulationRate = 0.35f;
		Surface.SnowMeltRate = 0.04f;
		Surface.TemperatureCelsius = -6.0f;
		Surface.Humidity = 0.84f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.85f;
		Audio.IndoorLowPassCutoffHz = 900.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 6. Foggy
	UJWeatherPreset* FoggyPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Foggy"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Foggy"));
		Preset->DisplayName = FText::FromString(TEXT("Foggy"));
		Preset->DefaultTransitionDuration = 18.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.35f;
		Atmos.MoonIntensityMultiplier = 0.35f;
		Atmos.SkyLightIntensityMultiplier = 0.75f;
		Atmos.RayleighScatteringMultiplier = 0.85f;
		Atmos.MieScatteringMultiplier = 2.4f;
		Atmos.AerialPerspectiveDistanceScale = 0.45f;
		Atmos.AtmosphereTint = FLinearColor(0.86f, 0.88f, 0.90f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.55f;
		Cloud.Density = 0.50f;
		Cloud.AltitudeKm = 1.6f;
		Cloud.LayerHeightKm = 3.0f;
		Cloud.WindDriftSpeed = 0.5f;
		Cloud.LightAttenuation = 0.35f;
		Cloud.CloudTint = FLinearColor(0.85f, 0.86f, 0.88f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.045f;
		Fog.FogHeightFalloff = 0.12f;
		Fog.StartDistance = 0.0f;
		Fog.FogInscatteringColor = FLinearColor(0.70f, 0.74f, 0.78f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.4f;
		Fog.VolumetricFogExtinctionScale = 2.2f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 15.0f;
		Wind.WindSpeed = 1.2f;
		Wind.GustStrength = 0.05f;
		Wind.GustFrequency = 0.2f;
		Wind.Turbulence = 0.05f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.25f;
		Surface.WetnessAccumulationRate = 0.05f;
		Surface.WetnessDryingRate = 0.02f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.SnowAccumulationRate = 0.0f;
		Surface.SnowMeltRate = 0.04f;
		Surface.TemperatureCelsius = 10.0f;
		Surface.Humidity = 0.95f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.45f;
		Audio.IndoorLowPassCutoffHz = 1100.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);
	});

	// 7. AnimeClear (Makoto Shinkai cobalt-to-cyan painterly sky)
	UJWeatherPreset* AnimeClearPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_AnimeClear"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.AnimeClear"));
		Preset->DisplayName = FText::FromString(TEXT("Anime Clear"));
		Preset->DefaultTransitionDuration = 12.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.15f;
		Atmos.MoonIntensityMultiplier = 0.9f;
		Atmos.SkyLightIntensityMultiplier = 1.1f;
		Atmos.RayleighScatteringMultiplier = 1.2f;
		Atmos.MieScatteringMultiplier = 0.65f;
		Atmos.AerialPerspectiveDistanceScale = 1.1f;
		Atmos.AtmosphereTint = FLinearColor(0.92f, 0.96f, 1.0f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.45f;
		Cloud.Density = 0.72f;
		Cloud.AltitudeKm = 2.6f;
		Cloud.LayerHeightKm = 4.0f;
		Cloud.WindDriftSpeed = 0.9f;
		Cloud.LightAttenuation = 0.12f;
		Cloud.CloudTint = FLinearColor(1.0f, 0.98f, 0.94f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.0015f;
		Fog.FogHeightFalloff = 0.28f;
		Fog.StartDistance = 2500.0f;
		Fog.FogInscatteringColor = FLinearColor(0.42f, 0.80f, 1.0f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.25f;
		Fog.VolumetricFogExtinctionScale = 0.6f;
		Fog.SkyLightInscatteringStrength = 1.1f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 45.0f;
		Wind.WindSpeed = 3.2f;
		Wind.GustStrength = 0.15f;
		Wind.GustFrequency = 0.35f;
		Wind.Turbulence = 0.1f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessDryingRate = 0.15f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.TemperatureCelsius = 24.0f;
		Surface.Humidity = 0.40f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.5f;
		Audio.IndoorLowPassCutoffHz = 1400.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.06f, 0.26f, 0.88f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.42f, 0.84f, 1.0f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.05f, 0.14f, 0.36f, 1.0f);
		Stylized.HorizonExponent = 2.0f;
		Stylized.SunDiscSize = 0.04f;
		Stylized.SunDiscSharpness = 65.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.97f, 0.86f, 1.0f);
		Stylized.CelShadingBands = 0.0f;
		Stylized.CloudLitColor = FLinearColor(1.0f, 0.98f, 0.93f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.40f, 0.46f, 0.78f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.78f;
		Stylized.RimLightStrength = 1.4f;
		Stylized.StarfieldIntensity = 0.0f;
		Preset->SetFragment(Stylized);
	});

	// 8. AnimeSunset (dramatic anime golden-hour / dusk sky)
	UJWeatherPreset* AnimeSunsetPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_AnimeSunset"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.AnimeSunset"));
		Preset->DisplayName = FText::FromString(TEXT("Anime Sunset"));
		Preset->DefaultTransitionDuration = 14.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.85f;
		Atmos.MoonIntensityMultiplier = 0.6f;
		Atmos.SkyLightIntensityMultiplier = 0.80f;
		Atmos.RayleighScatteringMultiplier = 1.35f;
		Atmos.MieScatteringMultiplier = 1.6f;
		Atmos.AerialPerspectiveDistanceScale = 0.95f;
		Atmos.AtmosphereTint = FLinearColor(1.0f, 0.68f, 0.48f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.52f;
		Cloud.Density = 0.75f;
		Cloud.AltitudeKm = 2.2f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 1.2f;
		Cloud.LightAttenuation = 0.25f;
		Cloud.CloudTint = FLinearColor(1.0f, 0.76f, 0.50f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.005f;
		Fog.FogHeightFalloff = 0.22f;
		Fog.StartDistance = 1200.0f;
		Fog.FogInscatteringColor = FLinearColor(1.0f, 0.52f, 0.30f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.45f;
		Fog.VolumetricFogExtinctionScale = 0.9f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 250.0f;
		Wind.WindSpeed = 4.0f;
		Wind.GustStrength = 0.2f;
		Wind.GustFrequency = 0.4f;
		Wind.Turbulence = 0.12f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessDryingRate = 0.12f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.TemperatureCelsius = 18.0f;
		Surface.Humidity = 0.48f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.6f;
		Audio.IndoorLowPassCutoffHz = 1350.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.16f, 0.12f, 0.42f, 1.0f);
		Stylized.HorizonColor = FLinearColor(1.0f, 0.44f, 0.24f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.10f, 0.06f, 0.20f, 1.0f);
		Stylized.HorizonExponent = 2.4f;
		Stylized.SunDiscSize = 0.065f;
		Stylized.SunDiscSharpness = 55.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.76f, 0.42f, 1.0f);
		Stylized.CelShadingBands = 0.0f;
		Stylized.CloudLitColor = FLinearColor(1.0f, 0.78f, 0.48f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.34f, 0.18f, 0.45f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.72f;
		Stylized.RimLightStrength = 1.8f;
		Stylized.StarfieldIntensity = 0.25f;
		Preset->SetFragment(Stylized);
	});

	// 9. ToonStorm (stepped cel-shaded dramatic indigo storm)
	UJWeatherPreset* ToonStormPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_ToonStorm"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.ToonStorm"));
		Preset->DisplayName = FText::FromString(TEXT("Toon Storm"));
		Preset->DefaultTransitionDuration = 8.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.18f;
		Atmos.MoonIntensityMultiplier = 0.35f;
		Atmos.SkyLightIntensityMultiplier = 0.55f;
		Atmos.RayleighScatteringMultiplier = 0.85f;
		Atmos.MieScatteringMultiplier = 1.8f;
		Atmos.AerialPerspectiveDistanceScale = 0.6f;
		Atmos.AtmosphereTint = FLinearColor(0.36f, 0.42f, 0.68f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.96f;
		Cloud.Density = 1.0f;
		Cloud.AltitudeKm = 1.3f;
		Cloud.LayerHeightKm = 6.5f;
		Cloud.WindDriftSpeed = 4.2f;
		Cloud.LightAttenuation = 0.85f;
		Cloud.CloudTint = FLinearColor(0.22f, 0.26f, 0.46f, 1.0f);
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.022f;
		Fog.FogHeightFalloff = 0.16f;
		Fog.StartDistance = 120.0f;
		Fog.FogInscatteringColor = FLinearColor(0.18f, 0.24f, 0.44f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.3f;
		Fog.VolumetricFogExtinctionScale = 1.7f;
		Fog.SkyLightInscatteringStrength = 0.7f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 1.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 1.3f;
		Precip.FallSpeedMultiplier = 1.5f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 140.0f;
		Wind.WindSpeed = 20.0f;
		Wind.GustStrength = 0.8f;
		Wind.GustFrequency = 1.0f;
		Wind.Turbulence = 0.65f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 1.0f;
		Surface.WetnessAccumulationRate = 0.5f;
		Surface.WetnessDryingRate = 0.04f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.TemperatureCelsius = 12.0f;
		Surface.Humidity = 0.95f;
		Surface.PuddleRippleMultiplier = 1.8f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 1.2f;
		Audio.IndoorLowPassCutoffHz = 800.0f;
		Audio.MinThunderDelaySeconds = 0.3f;
		Audio.MaxThunderDelaySeconds = 4.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = true;
		Lightning.StrikesPerMinute = 6.0f;
		Lightning.FlashIntensity = 6.0f;
		Lightning.FlashColor = FLinearColor(0.76f, 0.88f, 1.0f, 1.0f);
		Lightning.MinStrikeRadiusCm = 15000.0f;
		Lightning.MaxStrikeRadiusCm = 80000.0f;
		Lightning.bTriggerGameplayEvents = true;
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.06f, 0.08f, 0.24f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.20f, 0.28f, 0.52f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.03f, 0.04f, 0.12f, 1.0f);
		Stylized.HorizonExponent = 1.8f;
		Stylized.SunDiscSize = 0.02f;
		Stylized.SunDiscSharpness = 80.0f;
		Stylized.SunDiscColor = FLinearColor(0.75f, 0.86f, 1.0f, 1.0f);
		Stylized.CelShadingBands = 4.0f;
		Stylized.CloudLitColor = FLinearColor(0.46f, 0.54f, 0.74f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.11f, 0.13f, 0.28f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.96f;
		Stylized.RimLightStrength = 1.2f;
		Stylized.StarfieldIntensity = 0.0f;
		Preset->SetFragment(Stylized);
	});

	if (!ClearPreset || !OvercastPreset || !RainPreset || !ThunderstormPreset || !HeavySnowPreset || !FoggyPreset
		|| !AnimeClearPreset || !AnimeSunsetPreset || !ToonStormPreset)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create one or more starter presets."));
		return 1;
	}

	UJWeatherTransitionGraph* Graph = CreateDefaultTransitionGraph(
		OutputMount, ClearPreset, OvercastPreset, RainPreset, ThunderstormPreset, HeavySnowPreset, FoggyPreset);
	if (!Graph)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create DA_JWeather_DefaultTransitionGraph."));
		return 1;
	}

	if (!GenerateStarterNiagaraSystems(OutputMount, NPC))
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to generate starter Niagara systems."));
		return 1;
	}

	if (!GenerateStarterMetaSounds(OutputMount))
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to generate starter MetaSound assets."));
		return 1;
	}

	UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: successfully generated all starter assets under '%s'."), *OutputMount);
	return 0;
}

bool UJWeatherStarterContentCommandlet::SaveAssetPackage(UPackage* Package, UObject* Asset, const FString& PackageName)
{
	if (!Package || !Asset)
	{
		return false;
	}

	Package->MarkPackageDirty();
	FAssetRegistryModule::AssetCreated(Asset);

	const FString PackageFilename = FPackageName::LongPackageNameToFilename(
		PackageName, FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(PackageFilename), true);

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_None;
	SaveArgs.bSlowTask = false;
	SaveArgs.Error = GWarn;

	const bool bSaved = UPackage::SavePackage(Package, Asset, *PackageFilename, SaveArgs);
	if (bSaved)
	{
		UE_LOG(LogJWeather, Display, TEXT("JWeatherStarterContentCommandlet: saved '%s' -> '%s'"), *PackageName, *PackageFilename);
	}
	else
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to save '%s' -> '%s'"), *PackageName, *PackageFilename);
	}
	return bSaved;
}

UMaterialParameterCollection* UJWeatherStarterContentCommandlet::CreateMaterialParameterCollection(const FString& MountPath)
{
	const FString PackageName = MountPath + TEXT("/Materials/MPC_JWeather");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialParameterCollection* MPC = NewObject<UMaterialParameterCollection>(
		Package, TEXT("MPC_JWeather"), RF_Public | RF_Standalone);
	if (!MPC)
	{
		return nullptr;
	}

	MPC->ScalarParameters.Reset();
	MPC->VectorParameters.Reset();

	// 28 scalar parameters matching FJWeatherMPCParams
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_Wetness, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_PuddleLevel, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SnowAccumulation, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_FrostLevel, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_PuddleRippleMultiplier, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_RainIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SnowIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_DustIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindSpeed, 2.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindGust, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WindTurbulence, 0.1f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudCoverage, 0.25f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudDensity, 0.5f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudAltitudeKm, 2.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudLayerHeightKm, 4.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudWindDrift, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudLightAttenuation, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_TemperatureCelsius, 20.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_ShelterFactor, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_LightningFlash, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_StylizedBlend, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_HorizonExponent, 2.2f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunDiscSize, 0.035f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunDiscSharpness, 60.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CelShadingBands, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudEdgeCrispness, 0.75f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_RimLightStrength, 0.85f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_StarfieldIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, JWeatherStarterContentInternal::JW_MoonPhaseParam, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, JWeatherStarterContentInternal::JW_NightFactorParam, 0.0f);

	// 13 vector parameters matching FJWeatherMPCParams + moon parameters
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_WindDirection, FLinearColor(1.0f, 0.0f, 0.0f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_AtmosphereTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_LightningColor, FLinearColor(0.85f, 0.92f, 1.0f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_ZenithColor, FLinearColor(0.08f, 0.24f, 0.72f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_HorizonColor, FLinearColor(0.45f, 0.76f, 0.98f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_NadirColor, FLinearColor(0.04f, 0.08f, 0.18f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_SunDiscColor, FLinearColor(1.0f, 0.95f, 0.80f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudLitColor, FLinearColor(1.0f, 0.97f, 0.92f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudShadowColor, FLinearColor(0.42f, 0.48f, 0.72f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_SunDirection, FLinearColor(0.55f, 0.35f, 0.75f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, JWeatherStarterContentInternal::JW_MoonDirectionParam, FLinearColor(0.0f, -0.5f, 0.866f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, JWeatherStarterContentInternal::JW_MoonColorParam, FLinearColor(0.78f, 0.86f, 1.0f, 1.0f));

	MPC->StateId = FGuid::NewGuid();
#if WITH_EDITOR
	MPC->PostEditChange();
#endif

	return SaveAssetPackage(Package, MPC, PackageName) ? MPC : nullptr;
}

UNiagaraParameterCollection* UJWeatherStarterContentCommandlet::CreateNiagaraParameterCollection(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/FX/NPC_JWeather");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UNiagaraParameterCollection* NPC = NewObject<UNiagaraParameterCollection>(
		Package, TEXT("NPC_JWeather"), RF_Public | RF_Standalone);
	if (!NPC)
	{
		return nullptr;
	}

	if (SourceMPC)
	{
		if (FObjectProperty* SourceProp = FindFProperty<FObjectProperty>(
			UNiagaraParameterCollection::StaticClass(), TEXT("SourceMaterialCollection")))
		{
#if WITH_EDITORONLY_DATA
			NPC->PreEditChange(SourceProp);
#endif
			SourceProp->SetObjectPropertyValue_InContainer(NPC, SourceMPC);
#if WITH_EDITORONLY_DATA
			FPropertyChangedEvent ChangedEvent(SourceProp, EPropertyChangeType::ValueSet);
			NPC->PostEditChangeProperty(ChangedEvent);
#endif
		}
		else
		{
			UE_LOG(LogJWeather, Warning, TEXT("JWeatherStarterContentCommandlet: could not reflect UNiagaraParameterCollection::SourceMaterialCollection."));
		}
	}

	NPC->RefreshCompileId();

	return SaveAssetPackage(Package, NPC, PackageName) ? NPC : nullptr;
}

UMaterialFunction* UJWeatherStarterContentCommandlet::CreateSurfaceMaterialFunction(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/MF_JWeatherSurface");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFunction* Func = NewObject<UMaterialFunction>(
		Package, TEXT("MF_JWeatherSurface"), RF_Public | RF_Standalone);
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->Description = TEXT("Applies JWeather wetness darkening, puddles with animated concentric raindrop ripples, top-facing snow accumulation, and frost sheen driven by MPC_JWeather. Compatible with DefaultLit and Substrate materials.");
	Func->bExposeToLibrary = true;
	Func->LibraryCategoriesText.Reset();
	Func->LibraryCategoriesText.Add(FText::FromString(TEXT("JWeather")));

	// -------------------------------------------------------------------------
	// Function Inputs (all optional via bUsePreviewValueAsDefault = true)
	// -------------------------------------------------------------------------
	UMaterialExpressionFunctionInput* InBaseColor = AddFunctionInput(
		Func, TEXT("BaseColor"), FunctionInput_Vector3, FVector4f(0.5f, 0.5f, 0.5f, 1.0f), 0, -1400, -480,
		TEXT("Surface albedo/base color before weather effects."));
	UMaterialExpressionFunctionInput* InRoughness = AddFunctionInput(
		Func, TEXT("Roughness"), FunctionInput_Scalar, FVector4f(0.7f, 0.0f, 0.0f, 0.0f), 1, -1400, -120,
		TEXT("Surface roughness before weather effects."));
	UMaterialExpressionFunctionInput* InNormal = AddFunctionInput(
		Func, TEXT("Normal"), FunctionInput_Vector3, FVector4f(0.0f, 0.0f, 1.0f, 0.0f), 2, -1400, 380,
		TEXT("Surface normal (tangent space by default) perturbed by puddle rain ripples."));
	UMaterialExpressionFunctionInput* InSpecular = AddFunctionInput(
		Func, TEXT("Specular"), FunctionInput_Scalar, FVector4f(0.5f, 0.0f, 0.0f, 0.0f), 3, -1400, 120,
		TEXT("Surface specular before weather effects."));

	// -------------------------------------------------------------------------
	// Global MPC parameter reads
	// -------------------------------------------------------------------------
	UMaterialExpressionCollectionParameter* WetnessParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_Wetness, -1400, -300);
	UMaterialExpressionCollectionParameter* PuddleLevelParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_PuddleLevel, -1400, 620);
	UMaterialExpressionCollectionParameter* RippleMultParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_PuddleRippleMultiplier, -1400, 820);
	UMaterialExpressionCollectionParameter* RainIntensityParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_RainIntensity, -1400, 1000);
	UMaterialExpressionCollectionParameter* SnowAccumParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_SnowAccumulation, -1400, 1200);
	UMaterialExpressionCollectionParameter* FrostLevelParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_FrostLevel, -1400, -680);

	// -------------------------------------------------------------------------
	// Shared world/vertex geometry masks
	// -------------------------------------------------------------------------
	UMaterialExpressionVertexNormalWS* VertexNormalWS =
		AddFunctionExpression<UMaterialExpressionVertexNormalWS>(Func, -1400, 1400);
	UMaterialExpressionComponentMask* VertexNormalZ =
		AddComponentMask(Func, VertexNormalWS, false, false, true, false, -1180, 1400);

	// PuddleMask = Saturate((VertexNormalWS.Z - 0.85) * 6.0) * JW_PuddleLevel
	UMaterialExpressionSubtract* PuddleSlopeSub =
		AddFunctionExpression<UMaterialExpressionSubtract>(Func, -960, 1320);
	PuddleSlopeSub->A.Connect(0, VertexNormalZ);
	PuddleSlopeSub->ConstB = 0.85f;

	UMaterialExpressionMultiply* PuddleSlopeMul =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -760, 1320);
	PuddleSlopeMul->A.Connect(0, PuddleSlopeSub);
	PuddleSlopeMul->ConstB = 6.0f;

	UMaterialExpressionSaturate* PuddleSlopeSat =
		AddFunctionExpression<UMaterialExpressionSaturate>(Func, -560, 1320);
	PuddleSlopeSat->Input.Connect(0, PuddleSlopeMul);

	UMaterialExpressionMultiply* PuddleMask =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -360, 1320);
	PuddleMask->A.Connect(0, PuddleSlopeSat);
	PuddleMask->B.Connect(0, PuddleLevelParam);

	// SnowMask = Saturate((VertexNormalWS.Z - 0.35) * 2.5) * JW_SnowAccumulation
	UMaterialExpressionSubtract* SnowSlopeSub =
		AddFunctionExpression<UMaterialExpressionSubtract>(Func, -960, 1520);
	SnowSlopeSub->A.Connect(0, VertexNormalZ);
	SnowSlopeSub->ConstB = 0.35f;

	UMaterialExpressionMultiply* SnowSlopeMul =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -760, 1520);
	SnowSlopeMul->A.Connect(0, SnowSlopeSub);
	SnowSlopeMul->ConstB = 2.5f;

	UMaterialExpressionSaturate* SnowSlopeSat =
		AddFunctionExpression<UMaterialExpressionSaturate>(Func, -560, 1520);
	SnowSlopeSat->Input.Connect(0, SnowSlopeMul);

	UMaterialExpressionMultiply* SnowMask =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -360, 1520);
	SnowMask->A.Connect(0, SnowSlopeSat);
	SnowMask->B.Connect(0, SnowAccumParam);

	// NonSnowMask softens puddle ripples where snow covers the surface
	UMaterialExpressionOneMinus* OneMinusSnow =
		AddFunctionExpression<UMaterialExpressionOneMinus>(Func, -160, 1520);
	OneMinusSnow->Input.Connect(0, SnowMask);

	UMaterialExpressionSaturate* NonSnowMask =
		AddFunctionExpression<UMaterialExpressionSaturate>(Func, 20, 1520);
	NonSnowMask->Input.Connect(0, OneMinusSnow);

	// -------------------------------------------------------------------------
	// 1. Wetness: darken BaseColor (0.42x), drop Roughness -> 0.12, boost Specular -> 0.62
	// -------------------------------------------------------------------------
	UMaterialExpressionMultiply* WetDarkenColor =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -1060, -420);
	WetDarkenColor->A.Connect(0, InBaseColor);
	WetDarkenColor->ConstB = 0.42f;

	UMaterialExpressionLinearInterpolate* WetBaseColor =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -820, -480);
	WetBaseColor->A.Connect(0, InBaseColor);
	WetBaseColor->B.Connect(0, WetDarkenColor);
	WetBaseColor->Alpha.Connect(0, WetnessParam);

	UMaterialExpressionLinearInterpolate* WetRoughness =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -820, -120);
	WetRoughness->A.Connect(0, InRoughness);
	WetRoughness->ConstB = 0.12f;
	WetRoughness->Alpha.Connect(0, WetnessParam);

	UMaterialExpressionLinearInterpolate* WetSpecular =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -820, 120);
	WetSpecular->A.Connect(0, InSpecular);
	WetSpecular->ConstB = 0.62f;
	WetSpecular->Alpha.Connect(0, WetnessParam);

	// -------------------------------------------------------------------------
	// 2. Puddles & Animated Concentric Raindrop Ripples
	// -------------------------------------------------------------------------
	UMaterialExpressionLinearInterpolate* PuddleRoughness =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -520, -120);
	PuddleRoughness->A.Connect(0, WetRoughness);
	PuddleRoughness->ConstB = 0.04f;
	PuddleRoughness->Alpha.Connect(0, PuddleMask);

	UMaterialExpressionWorldPosition* WorldPos =
		AddFunctionExpression<UMaterialExpressionWorldPosition>(Func, -1400, 1740);
	WorldPos->WorldPositionShaderOffset = WPT_Default;

	UMaterialExpressionComponentMask* WorldPosXY =
		AddComponentMask(Func, WorldPos, true, true, false, false, -1180, 1740);

	UMaterialExpressionMultiply* ScaledRippleUV =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -980, 1740);
	ScaledRippleUV->A.Connect(0, WorldPosXY);
	ScaledRippleUV->ConstB = 0.015f;

	UMaterialExpressionFrac* TileUV =
		AddFunctionExpression<UMaterialExpressionFrac>(Func, -780, 1740);
	TileUV->Input.Connect(0, ScaledRippleUV);

	UMaterialExpressionConstant2Vector* TileCenter =
		AddFunctionExpression<UMaterialExpressionConstant2Vector>(Func, -780, 1880);
	TileCenter->R = 0.5f;
	TileCenter->G = 0.5f;

	UMaterialExpressionSubtract* TileOffset =
		AddFunctionExpression<UMaterialExpressionSubtract>(Func, -560, 1680);
	TileOffset->A.Connect(0, TileUV);
	TileOffset->B.Connect(0, TileCenter);

	UMaterialExpressionDistance* TileDist =
		AddFunctionExpression<UMaterialExpressionDistance>(Func, -560, 1840);
	TileDist->A.Connect(0, TileUV);
	TileDist->B.Connect(0, TileCenter);

	// Radial falloff: Saturate(1.0 - TileDist * 2.0) fades smoothly to 0 at tile border (r = 0.5)
	UMaterialExpressionMultiply* FalloffScale =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -360, 1980);
	FalloffScale->A.Connect(0, TileDist);
	FalloffScale->ConstB = 2.0f;

	UMaterialExpressionOneMinus* FalloffOneMinus =
		AddFunctionExpression<UMaterialExpressionOneMinus>(Func, -160, 1980);
	FalloffOneMinus->Input.Connect(0, FalloffScale);

	UMaterialExpressionSaturate* RadialFalloff =
		AddFunctionExpression<UMaterialExpressionSaturate>(Func, 40, 1980);
	RadialFalloff->Input.Connect(0, FalloffOneMinus);

	// Wave = Sin(Dist * 30.0 - Time * 10.0) in true radians (Period = 0.0f)
	UMaterialExpressionMultiply* DistPhase =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -360, 1800);
	DistPhase->A.Connect(0, TileDist);
	DistPhase->ConstB = 30.0f;

	UMaterialExpressionTime* TimeExpr =
		AddFunctionExpression<UMaterialExpressionTime>(Func, -560, 2120);
	TimeExpr->bIgnorePause = false;

	UMaterialExpressionMultiply* TimePhase =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -360, 2120);
	TimePhase->A.Connect(0, TimeExpr);
	TimePhase->ConstB = 10.0f;

	UMaterialExpressionSubtract* RipplePhase =
		AddFunctionExpression<UMaterialExpressionSubtract>(Func, -160, 1820);
	RipplePhase->A.Connect(0, DistPhase);
	RipplePhase->B.Connect(0, TimePhase);

	UMaterialExpressionSine* RippleWave =
		AddFunctionExpression<UMaterialExpressionSine>(Func, 40, 1820);
	RippleWave->Input.Connect(0, RipplePhase);
	RippleWave->Period = 0.0f;

	UMaterialExpressionMultiply* AttenuatedRipple =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 240, 1880);
	AttenuatedRipple->A.Connect(0, RippleWave);
	AttenuatedRipple->B.Connect(0, RadialFalloff);

	// Amplitude = PuddleMask * NonSnowMask * JW_RainIntensity * JW_PuddleRippleMultiplier * 0.12
	UMaterialExpressionMultiply* PuddleSnowFade =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 220, 1360);
	PuddleSnowFade->A.Connect(0, PuddleMask);
	PuddleSnowFade->B.Connect(0, NonSnowMask);

	UMaterialExpressionMultiply* RainRippleParams =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -160, 920);
	RainRippleParams->A.Connect(0, RainIntensityParam);
	RainRippleParams->B.Connect(0, RippleMultParam);

	UMaterialExpressionMultiply* RippleStrengthBase =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 40, 920);
	RippleStrengthBase->A.Connect(0, RainRippleParams);
	RippleStrengthBase->ConstB = 0.12f;

	UMaterialExpressionMultiply* RippleAmplitude =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 420, 1360);
	RippleAmplitude->A.Connect(0, PuddleSnowFade);
	RippleAmplitude->B.Connect(0, RippleStrengthBase);

	UMaterialExpressionMultiply* RippleScalar =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 600, 1520);
	RippleScalar->A.Connect(0, AttenuatedRipple);
	RippleScalar->B.Connect(0, RippleAmplitude);

	// Add ripple along radial tangent XY vector (zero at tile center -> NaN-free) and Normalize
	UMaterialExpressionMultiply* RipplePerturbXY =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 760, 1620);
	RipplePerturbXY->A.Connect(0, TileOffset);
	RipplePerturbXY->B.Connect(0, RippleScalar);

	UMaterialExpressionConstant* ZeroZ =
		AddFunctionExpression<UMaterialExpressionConstant>(Func, 760, 1780);
	ZeroZ->R = 0.0f;

	UMaterialExpressionAppendVector* RipplePerturbXYZ =
		AddFunctionExpression<UMaterialExpressionAppendVector>(Func, 940, 1640);
	RipplePerturbXYZ->A.Connect(0, RipplePerturbXY);
	RipplePerturbXYZ->B.Connect(0, ZeroZ);

	UMaterialExpressionAdd* PerturbedNormal =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, 1120, 380);
	PerturbedNormal->A.Connect(0, InNormal);
	PerturbedNormal->B.Connect(0, RipplePerturbXYZ);

	UMaterialExpressionNormalize* FinalNormal =
		AddFunctionExpression<UMaterialExpressionNormalize>(Func, 1300, 380);
	FinalNormal->VectorInput.Connect(0, PerturbedNormal);

	// -------------------------------------------------------------------------
	// 3. Frost Sheen (applied before snow so full snow coverage stays crisp)
	//    Cool tint (0.78, 0.88, 0.98) at JW_FrostLevel * 0.35; roughness -> 0.35
	// -------------------------------------------------------------------------
	UMaterialExpressionMultiply* FrostAlphaMul =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -960, -680);
	FrostAlphaMul->A.Connect(0, FrostLevelParam);
	FrostAlphaMul->ConstB = 0.35f;

	UMaterialExpressionSaturate* FrostAlpha =
		AddFunctionExpression<UMaterialExpressionSaturate>(Func, -760, -680);
	FrostAlpha->Input.Connect(0, FrostAlphaMul);

	UMaterialExpressionConstant3Vector* FrostTint =
		AddFunctionExpression<UMaterialExpressionConstant3Vector>(Func, -520, -680);
	FrostTint->Constant = FLinearColor(0.78f, 0.88f, 0.98f, 1.0f);

	UMaterialExpressionLinearInterpolate* FrostBaseColor =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -260, -480);
	FrostBaseColor->A.Connect(0, WetBaseColor);
	FrostBaseColor->B.Connect(0, FrostTint);
	FrostBaseColor->Alpha.Connect(0, FrostAlpha);

	UMaterialExpressionLinearInterpolate* FrostRoughness =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, -260, -120);
	FrostRoughness->A.Connect(0, PuddleRoughness);
	FrostRoughness->ConstB = 0.35f;
	FrostRoughness->Alpha.Connect(0, FrostAlpha);

	// -------------------------------------------------------------------------
	// 4. Top-Facing Snow Accumulation
	//    BaseColor -> (0.88, 0.91, 0.96), Roughness -> 0.78, Specular -> 0.35
	// -------------------------------------------------------------------------
	UMaterialExpressionConstant3Vector* SnowColor =
		AddFunctionExpression<UMaterialExpressionConstant3Vector>(Func, 40, -680);
	SnowColor->Constant = FLinearColor(0.88f, 0.91f, 0.96f, 1.0f);

	UMaterialExpressionLinearInterpolate* SnowBaseColor =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 300, -480);
	SnowBaseColor->A.Connect(0, FrostBaseColor);
	SnowBaseColor->B.Connect(0, SnowColor);
	SnowBaseColor->Alpha.Connect(0, SnowMask);

	UMaterialExpressionLinearInterpolate* SnowRoughness =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 300, -120);
	SnowRoughness->A.Connect(0, FrostRoughness);
	SnowRoughness->ConstB = 0.78f;
	SnowRoughness->Alpha.Connect(0, SnowMask);

	UMaterialExpressionClamp* RoughnessClamp =
		AddFunctionExpression<UMaterialExpressionClamp>(Func, 560, -120);
	RoughnessClamp->Input.Connect(0, SnowRoughness);
	RoughnessClamp->MinDefault = 0.04f;
	RoughnessClamp->MaxDefault = 1.0f;

	UMaterialExpressionLinearInterpolate* SnowSpecular =
		AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 300, 120);
	SnowSpecular->A.Connect(0, WetSpecular);
	SnowSpecular->ConstB = 0.35f;
	SnowSpecular->Alpha.Connect(0, SnowMask);

	UMaterialExpressionClamp* SpecularClamp =
		AddFunctionExpression<UMaterialExpressionClamp>(Func, 560, 120);
	SpecularClamp->Input.Connect(0, SnowSpecular);
	SpecularClamp->MinDefault = 0.0f;
	SpecularClamp->MaxDefault = 1.0f;

	// -------------------------------------------------------------------------
	// Function Outputs
	// -------------------------------------------------------------------------
	UMaterialExpressionFunctionOutput* OutBaseColor = AddFunctionOutput(
		Func, TEXT("BaseColor"), 0, 1540, -480, SnowBaseColor, 0,
		TEXT("Weather-modified BaseColor (wetness, frost, snow)."));
	UMaterialExpressionFunctionOutput* OutRoughness = AddFunctionOutput(
		Func, TEXT("Roughness"), 1, 1540, -120, RoughnessClamp, 0,
		TEXT("Weather-modified Roughness clamped to [0.04, 1.0]."));
	UMaterialExpressionFunctionOutput* OutNormal = AddFunctionOutput(
		Func, TEXT("Normal"), 2, 1540, 380, FinalNormal, 0,
		TEXT("Normalized surface Normal perturbed by animated puddle rain ripples."));
	UMaterialExpressionFunctionOutput* OutSpecular = AddFunctionOutput(
		Func, TEXT("Specular"), 3, 1540, 120, SpecularClamp, 0,
		TEXT("Weather-modified Specular clamped to [0.0, 1.0]."));

#if WITH_EDITOR
	InBaseColor->ValidateName();
	InRoughness->ValidateName();
	InNormal->ValidateName();
	InSpecular->ValidateName();
	OutBaseColor->ValidateName();
	OutRoughness->ValidateName();
	OutNormal->ValidateName();
	OutSpecular->ValidateName();
	Func->UpdateInputOutputTypes();
	Func->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Func, PackageName) ? Func : nullptr;
}

UMaterialFunction* UJWeatherStarterContentCommandlet::CreateFoliageWindMaterialFunction(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/MF_JWeatherFoliageWind");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFunction* Func = NewObject<UMaterialFunction>(
		Package, TEXT("MF_JWeatherFoliageWind"), RF_Public | RF_Standalone);
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->Description = TEXT("Computes procedural foliage wind WorldPositionOffset (primary directional sway + high-frequency leaf flutter) driven by MPC_JWeather. Compatible with DefaultLit and Substrate materials.");
	Func->bExposeToLibrary = true;
	Func->LibraryCategoriesText.Reset();
	Func->LibraryCategoriesText.Add(FText::FromString(TEXT("JWeather")));

	// -------------------------------------------------------------------------
	// Function Inputs (all optional via bUsePreviewValueAsDefault = true)
	// -------------------------------------------------------------------------
	UMaterialExpressionFunctionInput* InWindWeight = AddFunctionInput(
		Func, TEXT("WindWeight"), FunctionInput_Scalar, FVector4f(1.0f, 0.0f, 0.0f, 0.0f), 0, -1200, -320,
		TEXT("Vertex wind mask (e.g., VertexColor.R or UV.V so trunks stay rooted and tips sway)."));
	UMaterialExpressionFunctionInput* InSwayAmplitude = AddFunctionInput(
		Func, TEXT("SwayAmplitude"), FunctionInput_Scalar, FVector4f(12.0f, 0.0f, 0.0f, 0.0f), 1, -1200, -140,
		TEXT("Primary sway amplitude in centimeters."));
	UMaterialExpressionFunctionInput* InFlutterAmplitude = AddFunctionInput(
		Func, TEXT("FlutterAmplitude"), FunctionInput_Scalar, FVector4f(2.5f, 0.0f, 0.0f, 0.0f), 2, -1200, 420,
		TEXT("High-frequency leaf flutter amplitude in centimeters."));

	// -------------------------------------------------------------------------
	// Global MPC parameter reads
	// -------------------------------------------------------------------------
	UMaterialExpressionCollectionParameter* WindDirParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_WindDirection, -1200, -560);
	UMaterialExpressionCollectionParameter* WindSpeedParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_WindSpeed, -1200, 60);
	UMaterialExpressionCollectionParameter* WindGustParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_WindGust, -1200, 220);
	UMaterialExpressionCollectionParameter* WindTurbulenceParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_WindTurbulence, -1200, 600);

	UMaterialExpressionComponentMask* WindDirXY =
		AddComponentMask(Func, WindDirParam, true, true, false, false, -960, -560);

	// Exclude shader offsets so WPO never feeds back into its own phase calculation
	UMaterialExpressionWorldPosition* WorldPos =
		AddFunctionExpression<UMaterialExpressionWorldPosition>(Func, -1200, -780);
	WorldPos->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;

	UMaterialExpressionComponentMask* WorldPosXY =
		AddComponentMask(Func, WorldPos, true, true, false, false, -960, -780);
	UMaterialExpressionComponentMask* WorldPosX =
		AddComponentMask(Func, WorldPos, true, false, false, false, -960, 820);
	UMaterialExpressionComponentMask* WorldPosY =
		AddComponentMask(Func, WorldPos, false, true, false, false, -960, 940);
	UMaterialExpressionComponentMask* WorldPosZ =
		AddComponentMask(Func, WorldPos, false, false, true, false, -960, 1060);

	UMaterialExpressionTime* TimeExpr =
		AddFunctionExpression<UMaterialExpressionTime>(Func, -1200, 760);
	TimeExpr->bIgnorePause = false;

	// -------------------------------------------------------------------------
	// 1. Primary Directional Sway
	//    Sin(Time * (1.2 + Speed * 0.15) + Dot(Pos.XY, WindDirXY) * 0.004) + 0.35
	//    scaled by (Speed * 0.08 + Gust * 0.5) * SwayAmplitude * WindWeight
	//    along WindDirXY with subtle downward Z dip
	// -------------------------------------------------------------------------
	UMaterialExpressionMultiply* SwaySpeedFreq =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -920, -20);
	SwaySpeedFreq->A.Connect(0, WindSpeedParam);
	SwaySpeedFreq->ConstB = 0.15f;

	UMaterialExpressionAdd* SwayFreq =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -720, -20);
	SwayFreq->ConstA = 1.2f;
	SwayFreq->B.Connect(0, SwaySpeedFreq);

	UMaterialExpressionMultiply* SwayTimeTerm =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -520, -20);
	SwayTimeTerm->A.Connect(0, TimeExpr);
	SwayTimeTerm->B.Connect(0, SwayFreq);

	UMaterialExpressionDotProduct* SwayDot =
		AddFunctionExpression<UMaterialExpressionDotProduct>(Func, -720, -720);
	SwayDot->A.Connect(0, WorldPosXY);
	SwayDot->B.Connect(0, WindDirXY);

	UMaterialExpressionMultiply* SwaySpatialTerm =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -520, -720);
	SwaySpatialTerm->A.Connect(0, SwayDot);
	SwaySpatialTerm->ConstB = 0.004f;

	UMaterialExpressionAdd* SwayPhase =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -320, -320);
	SwayPhase->A.Connect(0, SwayTimeTerm);
	SwayPhase->B.Connect(0, SwaySpatialTerm);

	UMaterialExpressionSine* SwaySin =
		AddFunctionExpression<UMaterialExpressionSine>(Func, -120, -320);
	SwaySin->Input.Connect(0, SwayPhase);
	SwaySin->Period = 0.0f;

	UMaterialExpressionAdd* SwayWave =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, 80, -320);
	SwayWave->A.Connect(0, SwaySin);
	SwayWave->ConstB = 0.35f;

	UMaterialExpressionMultiply* SwaySpeedStrength =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -920, 120);
	SwaySpeedStrength->A.Connect(0, WindSpeedParam);
	SwaySpeedStrength->ConstB = 0.08f;

	UMaterialExpressionMultiply* SwayGustStrength =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -920, 240);
	SwayGustStrength->A.Connect(0, WindGustParam);
	SwayGustStrength->ConstB = 0.5f;

	UMaterialExpressionAdd* SwayStrength =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -720, 160);
	SwayStrength->A.Connect(0, SwaySpeedStrength);
	SwayStrength->B.Connect(0, SwayGustStrength);

	UMaterialExpressionMultiply* SwayAmpWeight =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -720, -240);
	SwayAmpWeight->A.Connect(0, InSwayAmplitude);
	SwayAmpWeight->B.Connect(0, InWindWeight);

	UMaterialExpressionMultiply* SwayScale =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -120, -100);
	SwayScale->A.Connect(0, SwayStrength);
	SwayScale->B.Connect(0, SwayAmpWeight);

	UMaterialExpressionMultiply* SwayMag =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 280, -220);
	SwayMag->A.Connect(0, SwayWave);
	SwayMag->B.Connect(0, SwayScale);

	UMaterialExpressionMultiply* SwayXY =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 480, -340);
	SwayXY->A.Connect(0, WindDirXY);
	SwayXY->B.Connect(0, SwayMag);

	// Subtle downward Z arc proportional to horizontal sway magnitude
	UMaterialExpressionAbs* SwayAbs =
		AddFunctionExpression<UMaterialExpressionAbs>(Func, 480, -140);
	SwayAbs->Input.Connect(0, SwayMag);

	UMaterialExpressionMultiply* SwayZ =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 660, -140);
	SwayZ->A.Connect(0, SwayAbs);
	SwayZ->ConstB = -0.15f;

	UMaterialExpressionAppendVector* SwayVec3 =
		AddFunctionExpression<UMaterialExpressionAppendVector>(Func, 840, -260);
	SwayVec3->A.Connect(0, SwayXY);
	SwayVec3->B.Connect(0, SwayZ);

	// -------------------------------------------------------------------------
	// 2. High-Frequency Leaf Flutter
	//    Sin(Time * (6.5 + Speed * 0.4) + (X + Y + Z) * 0.06)
	//    multiplied by Turbulence * (0.2 + Speed * 0.05) * FlutterAmplitude * WindWeight
	// -------------------------------------------------------------------------
	UMaterialExpressionMultiply* FlutterSpeedFreq =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -920, 680);
	FlutterSpeedFreq->A.Connect(0, WindSpeedParam);
	FlutterSpeedFreq->ConstB = 0.4f;

	UMaterialExpressionAdd* FlutterFreq =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -720, 680);
	FlutterFreq->ConstA = 6.5f;
	FlutterFreq->B.Connect(0, FlutterSpeedFreq);

	UMaterialExpressionMultiply* FlutterTimeTerm =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -520, 720);
	FlutterTimeTerm->A.Connect(0, TimeExpr);
	FlutterTimeTerm->B.Connect(0, FlutterFreq);

	UMaterialExpressionAdd* PosXY =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -720, 880);
	PosXY->A.Connect(0, WorldPosX);
	PosXY->B.Connect(0, WorldPosY);

	UMaterialExpressionAdd* PosXYZ =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -520, 920);
	PosXYZ->A.Connect(0, PosXY);
	PosXYZ->B.Connect(0, WorldPosZ);

	UMaterialExpressionMultiply* FlutterSpatialTerm =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -320, 920);
	FlutterSpatialTerm->A.Connect(0, PosXYZ);
	FlutterSpatialTerm->ConstB = 0.06f;

	UMaterialExpressionAdd* FlutterPhase =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -120, 800);
	FlutterPhase->A.Connect(0, FlutterTimeTerm);
	FlutterPhase->B.Connect(0, FlutterSpatialTerm);

	UMaterialExpressionSine* FlutterSin =
		AddFunctionExpression<UMaterialExpressionSine>(Func, 80, 800);
	FlutterSin->Input.Connect(0, FlutterPhase);
	FlutterSin->Period = 0.0f;

	UMaterialExpressionMultiply* FlutterSpeedBoost =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -920, 480);
	FlutterSpeedBoost->A.Connect(0, WindSpeedParam);
	FlutterSpeedBoost->ConstB = 0.05f;

	UMaterialExpressionAdd* FlutterSpeedFactor =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, -720, 480);
	FlutterSpeedFactor->ConstA = 0.2f;
	FlutterSpeedFactor->B.Connect(0, FlutterSpeedBoost);

	UMaterialExpressionMultiply* FlutterTurbFactor =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -520, 520);
	FlutterTurbFactor->A.Connect(0, WindTurbulenceParam);
	FlutterTurbFactor->B.Connect(0, FlutterSpeedFactor);

	UMaterialExpressionMultiply* FlutterAmpWeight =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -520, 380);
	FlutterAmpWeight->A.Connect(0, InFlutterAmplitude);
	FlutterAmpWeight->B.Connect(0, InWindWeight);

	UMaterialExpressionMultiply* FlutterAmp =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, -260, 460);
	FlutterAmp->A.Connect(0, FlutterTurbFactor);
	FlutterAmp->B.Connect(0, FlutterAmpWeight);

	UMaterialExpressionMultiply* FlutterScalar =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 280, 620);
	FlutterScalar->A.Connect(0, FlutterSin);
	FlutterScalar->B.Connect(0, FlutterAmp);

	UMaterialExpressionConstant3Vector* FlutterAxis =
		AddFunctionExpression<UMaterialExpressionConstant3Vector>(Func, 280, 420);
	FlutterAxis->Constant = FLinearColor(0.58f, 0.42f, 0.70f, 0.0f);

	UMaterialExpressionMultiply* FlutterVec3 =
		AddFunctionExpression<UMaterialExpressionMultiply>(Func, 560, 520);
	FlutterVec3->A.Connect(0, FlutterAxis);
	FlutterVec3->B.Connect(0, FlutterScalar);

	// -------------------------------------------------------------------------
	// Combine Sway + Flutter -> WorldPositionOffset
	// -------------------------------------------------------------------------
	UMaterialExpressionAdd* TotalWPO =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, 1080, 120);
	TotalWPO->A.Connect(0, SwayVec3);
	TotalWPO->B.Connect(0, FlutterVec3);

	UMaterialExpressionFunctionOutput* OutWPO = AddFunctionOutput(
		Func, TEXT("WorldPositionOffset"), 0, 1300, 120, TotalWPO, 0,
		TEXT("Combined sway and leaf flutter WorldPositionOffset in world centimeters."));

#if WITH_EDITOR
	InWindWeight->ValidateName();
	InSwayAmplitude->ValidateName();
	InFlutterAmplitude->ValidateName();
	OutWPO->ValidateName();
	Func->UpdateInputOutputTypes();
	Func->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Func, PackageName) ? Func : nullptr;
}

UMaterial* UJWeatherStarterContentCommandlet::CreateAnimeSkyMaterial(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/M_JWeather_AnimeSky");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterial* Mat = NewObject<UMaterial>(Package, TEXT("M_JWeather_AnimeSky"), RF_Public | RF_Standalone);
	if (!Mat)
	{
		return nullptr;
	}

	Mat->SetShadingModel(MSM_Unlit);
	Mat->TwoSided = true;
	Mat->BlendMode = BLEND_Opaque;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	// -------------------------------------------------------------------------
	// Global MPC parameter reads (masked to RGB for vector colors/direction)
	// -------------------------------------------------------------------------
	UMaterialExpressionCollectionParameter* ZenithRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_ZenithColor, -2200, -900);
	UMaterialExpressionCollectionParameter* HorizonRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_HorizonColor, -2200, -720);
	UMaterialExpressionCollectionParameter* NadirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NadirColor, -2200, -540);
	UMaterialExpressionCollectionParameter* HorizonExpParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_HorizonExponent, -2200, -360);
	UMaterialExpressionCollectionParameter* CelBandsParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CelShadingBands, -2200, -180);

	UMaterialExpressionCollectionParameter* SunDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDirection, -2200, 40);
	UMaterialExpressionCollectionParameter* SunSizeParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscSize, -2200, 220);
	UMaterialExpressionCollectionParameter* SunSharpParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscSharpness, -2200, 380);
	UMaterialExpressionCollectionParameter* SunColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscColor, -2200, 540);

	UMaterialExpressionCollectionParameter* CloudCovParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudCoverage, -2200, 740);
	UMaterialExpressionCollectionParameter* CloudDriftParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudWindDrift, -2200, 900);
	UMaterialExpressionCollectionParameter* CloudCrispParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudEdgeCrispness, -2200, 1060);
	UMaterialExpressionCollectionParameter* CloudLitRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudLitColor, -2200, 1220);
	UMaterialExpressionCollectionParameter* CloudShadowRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudShadowColor, -2200, 1380);
	UMaterialExpressionCollectionParameter* RimStrengthParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_RimLightStrength, -2200, 1540);
	UMaterialExpressionCollectionParameter* StarIntensityParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StarfieldIntensity, -2200, 1700);
	UMaterialExpressionCollectionParameter* MoonDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, JW_MoonDirectionParam, -2200, 1860);
	UMaterialExpressionCollectionParameter* MoonColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, JW_MoonColorParam, -2200, 2020);
	UMaterialExpressionCollectionParameter* MoonPhaseParam =
		AddMaterialMPCParam(Mat, SourceMPC, JW_MoonPhaseParam, -2200, 2180);
	UMaterialExpressionCollectionParameter* NightFactorParam =
		AddMaterialMPCParam(Mat, SourceMPC, JW_NightFactorParam, -2200, 2340);

	UMaterialExpressionComponentMask* ZenithColor = AddMaterialComponentMask(Mat, ZenithRaw, true, true, true, false, -1960, -900);
	UMaterialExpressionComponentMask* HorizonColor = AddMaterialComponentMask(Mat, HorizonRaw, true, true, true, false, -1960, -720);
	UMaterialExpressionComponentMask* NadirColor = AddMaterialComponentMask(Mat, NadirRaw, true, true, true, false, -1960, -540);
	UMaterialExpressionComponentMask* SunDirRGB = AddMaterialComponentMask(Mat, SunDirRaw, true, true, true, false, -1960, 40);
	UMaterialExpressionComponentMask* SunDiscColor = AddMaterialComponentMask(Mat, SunColorRaw, true, true, true, false, -1960, 540);
	UMaterialExpressionComponentMask* CloudLitColor = AddMaterialComponentMask(Mat, CloudLitRaw, true, true, true, false, -1960, 1220);
	UMaterialExpressionComponentMask* CloudShadowColor = AddMaterialComponentMask(Mat, CloudShadowRaw, true, true, true, false, -1960, 1380);
	UMaterialExpressionComponentMask* MoonDirRGB = AddMaterialComponentMask(Mat, MoonDirRaw, true, true, true, false, -1960, 1860);
	UMaterialExpressionComponentMask* MoonColorRGB = AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -1960, 2020);

	UMaterialExpressionSaturate* NightFactorSat = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1960, 2340);
	NightFactorSat->Input.Connect(0, NightFactorParam);

	UMaterialExpressionOneMinus* DayFactor = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, -1760, 2340);
	DayFactor->Input.Connect(0, NightFactorSat);

	UMaterialExpressionSaturate* MoonPhaseSat = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1960, 2180);
	MoonPhaseSat->Input.Connect(0, MoonPhaseParam);

	// Smoothly darken Zenith/Horizon toward deep night indigo as JW_NightFactor approaches 1.0
	UMaterialExpressionConstant3Vector* NightZenithConst = AddMaterialExpression<UMaterialExpressionConstant3Vector>(Mat, -1760, -980);
	NightZenithConst->Constant = FLinearColor(0.01f, 0.02f, 0.08f, 1.0f);

	UMaterialExpressionLinearInterpolate* DayNightZenith = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, -1560, -900);
	DayNightZenith->A.Connect(0, ZenithColor);
	DayNightZenith->B.Connect(0, NightZenithConst);
	DayNightZenith->Alpha.Connect(0, NightFactorSat);

	UMaterialExpressionConstant3Vector* NightHorizonConst = AddMaterialExpression<UMaterialExpressionConstant3Vector>(Mat, -1760, -640);
	NightHorizonConst->Constant = FLinearColor(0.04f, 0.07f, 0.18f, 1.0f);

	UMaterialExpressionLinearInterpolate* DayNightHorizon = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, -1560, -720);
	DayNightHorizon->A.Connect(0, HorizonColor);
	DayNightHorizon->B.Connect(0, NightHorizonConst);
	DayNightHorizon->Alpha.Connect(0, NightFactorSat);

	// Safe cel band count (>= 1.0)
	UMaterialExpressionMax* SafeBands = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1960, -180);
	SafeBands->A.Connect(0, CelBandsParam);
	SafeBands->ConstB = 1.0f;

	// -------------------------------------------------------------------------
	// 1. Outward Sky View Ray (-CameraVectorWS normalized)
	// -------------------------------------------------------------------------
	UMaterialExpressionCameraVectorWS* CamVec = AddMaterialExpression<UMaterialExpressionCameraVectorWS>(Mat, -2200, -1120);
	UMaterialExpressionMultiply* NegCamVec = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1980, -1120);
	NegCamVec->A.Connect(0, CamVec);
	NegCamVec->ConstB = -1.0f;

	UMaterialExpressionNormalize* Ray = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -1780, -1120);
	Ray->VectorInput.Connect(0, NegCamVec);

	UMaterialExpressionComponentMask* RayXY = AddMaterialComponentMask(Mat, Ray, true, true, false, false, -1580, -1040);
	UMaterialExpressionComponentMask* RayZ = AddMaterialComponentMask(Mat, Ray, false, false, true, false, -1580, -1200);

	// -------------------------------------------------------------------------
	// 2. Sky Gradient + Nadir + Optional Cel-Band Quantization
	// -------------------------------------------------------------------------
	UMaterialExpressionSaturate* Elevation = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1380, -1200);
	Elevation->Input.Connect(0, RayZ);

	UMaterialExpressionOneMinus* InvElev = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, -1200, -1200);
	InvElev->Input.Connect(0, Elevation);

	UMaterialExpressionMax* SafeInvElev = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1020, -1200);
	SafeInvElev->A.Connect(0, InvElev);
	SafeInvElev->ConstB = 0.0001f;

	UMaterialExpressionMax* SafeHorizonExp = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1760, -360);
	SafeHorizonExp->A.Connect(0, HorizonExpParam);
	SafeHorizonExp->ConstB = 0.1f;

	UMaterialExpressionPower* GradPow = AddMaterialExpression<UMaterialExpressionPower>(Mat, -820, -1140);
	GradPow->Base.Connect(0, SafeInvElev);
	GradPow->Exponent.Connect(0, SafeHorizonExp);

	UMaterialExpressionMultiply* GradScaled = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -620, -980);
	GradScaled->A.Connect(0, GradPow);
	GradScaled->B.Connect(0, SafeBands);

	UMaterialExpressionFloor* GradFloor = AddMaterialExpression<UMaterialExpressionFloor>(Mat, -440, -980);
	GradFloor->Input.Connect(0, GradScaled);

	UMaterialExpressionDivide* GradStepped = AddMaterialExpression<UMaterialExpressionDivide>(Mat, -260, -980);
	GradStepped->A.Connect(0, GradFloor);
	GradStepped->B.Connect(0, SafeBands);

	UMaterialExpressionIf* SkyFactor = AddMaterialExpression<UMaterialExpressionIf>(Mat, -60, -1060);
	SkyFactor->A.Connect(0, CelBandsParam);
	SkyFactor->ConstB = 1.0f;
	SkyFactor->AGreaterThanB.Connect(0, GradStepped);
	SkyFactor->AEqualsB.Connect(0, GradStepped);
	SkyFactor->ALessThanB.Connect(0, GradPow);

	UMaterialExpressionLinearInterpolate* UpperSky = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, 180, -900);
	UpperSky->A.Connect(0, DayNightZenith);
	UpperSky->B.Connect(0, DayNightHorizon);
	UpperSky->Alpha.Connect(0, SkyFactor);

	UMaterialExpressionMultiply* NegRayZ4 = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1380, -1360);
	NegRayZ4->A.Connect(0, RayZ);
	NegRayZ4->ConstB = -4.0f;

	UMaterialExpressionSaturate* BelowHorizonMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1180, -1360);
	BelowHorizonMask->Input.Connect(0, NegRayZ4);

	UMaterialExpressionLinearInterpolate* BaseSky = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, 400, -780);
	BaseSky->A.Connect(0, UpperSky);
	BaseSky->B.Connect(0, NadirColor);
	BaseSky->Alpha.Connect(0, BelowHorizonMask);

	// -------------------------------------------------------------------------
	// 3. Crisp Anime Sun Disc & Warm Halo
	// -------------------------------------------------------------------------
	UMaterialExpressionNormalize* SunDirNorm = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -1720, 40);
	SunDirNorm->VectorInput.Connect(0, SunDirRGB);

	UMaterialExpressionDotProduct* SunDotRaw = AddMaterialExpression<UMaterialExpressionDotProduct>(Mat, -1480, 40);
	SunDotRaw->A.Connect(0, Ray);
	SunDotRaw->B.Connect(0, SunDirNorm);

	UMaterialExpressionSaturate* SunDot = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1280, 40);
	SunDot->Input.Connect(0, SunDotRaw);

	UMaterialExpressionOneMinus* DiscThresh = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, -1480, 220);
	DiscThresh->Input.Connect(0, SunSizeParam);

	UMaterialExpressionSubtract* DiscDelta = AddMaterialExpression<UMaterialExpressionSubtract>(Mat, -1240, 200);
	DiscDelta->A.Connect(0, SunDot);
	DiscDelta->B.Connect(0, DiscThresh);

	UMaterialExpressionMultiply* DiscSharp = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1040, 240);
	DiscSharp->A.Connect(0, DiscDelta);
	DiscSharp->B.Connect(0, SunSharpParam);

	UMaterialExpressionSaturate* SunDiscMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -840, 240);
	SunDiscMask->Input.Connect(0, DiscSharp);

	UMaterialExpressionMax* SafeSunDot = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1040, 60);
	SafeSunDot->A.Connect(0, SunDot);
	SafeSunDot->ConstB = 0.0001f;

	UMaterialExpressionPower* SunHaloPow = AddMaterialExpression<UMaterialExpressionPower>(Mat, -840, 60);
	SunHaloPow->Base.Connect(0, SafeSunDot);
	SunHaloPow->ConstExponent = 12.0f;

	UMaterialExpressionMultiply* SunHaloMask = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -640, 60);
	SunHaloMask->A.Connect(0, SunHaloPow);
	SunHaloMask->ConstB = 0.45f;

	UMaterialExpressionAdd* SunStrength = AddMaterialExpression<UMaterialExpressionAdd>(Mat, -440, 140);
	SunStrength->A.Connect(0, SunDiscMask);
	SunStrength->B.Connect(0, SunHaloMask);

	UMaterialExpressionMultiply* SunDayFade = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -320, 140);
	SunDayFade->A.Connect(0, SunStrength);
	SunDayFade->B.Connect(0, DayFactor);

	UMaterialExpressionMultiply* SunContrib = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -220, 260);
	SunContrib->A.Connect(0, SunDiscColor);
	SunContrib->B.Connect(0, SunDayFade);

	UMaterialExpressionAdd* SkyWithSun = AddMaterialExpression<UMaterialExpressionAdd>(Mat, 620, -400);
	SkyWithSun->A.Connect(0, BaseSky);
	SkyWithSun->B.Connect(0, SunContrib);

	// -------------------------------------------------------------------------
	// 3b. Glowing Anime Moon Disc & Silver Halo along JW_MoonDirection scaled by JW_MoonPhase
	// -------------------------------------------------------------------------
	UMaterialExpressionNormalize* MoonDirNorm = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -1720, 1860);
	MoonDirNorm->VectorInput.Connect(0, MoonDirRGB);

	UMaterialExpressionDotProduct* MoonDotRaw = AddMaterialExpression<UMaterialExpressionDotProduct>(Mat, -1480, 1860);
	MoonDotRaw->A.Connect(0, Ray);
	MoonDotRaw->B.Connect(0, MoonDirNorm);

	UMaterialExpressionSaturate* MoonDot = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1280, 1860);
	MoonDot->Input.Connect(0, MoonDotRaw);

	UMaterialExpressionSubtract* MoonDiscDelta = AddMaterialExpression<UMaterialExpressionSubtract>(Mat, -1040, 1980);
	MoonDiscDelta->A.Connect(0, MoonDot);
	MoonDiscDelta->ConstB = 1.0f - 0.028f;

	UMaterialExpressionMultiply* MoonDiscSharp = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -840, 1980);
	MoonDiscSharp->A.Connect(0, MoonDiscDelta);
	MoonDiscSharp->ConstB = 120.0f;

	UMaterialExpressionSaturate* MoonDiscMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -640, 1980);
	MoonDiscMask->Input.Connect(0, MoonDiscSharp);

	UMaterialExpressionMultiply* MoonDiscGlow = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -440, 1980);
	MoonDiscGlow->A.Connect(0, MoonDiscMask);
	MoonDiscGlow->ConstB = 2.2f;

	UMaterialExpressionMax* SafeMoonDot = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1040, 1840);
	SafeMoonDot->A.Connect(0, MoonDot);
	SafeMoonDot->ConstB = 0.0001f;

	UMaterialExpressionPower* MoonHaloPow = AddMaterialExpression<UMaterialExpressionPower>(Mat, -840, 1840);
	MoonHaloPow->Base.Connect(0, SafeMoonDot);
	MoonHaloPow->ConstExponent = 20.0f;

	UMaterialExpressionMultiply* MoonHaloMask = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -640, 1840);
	MoonHaloMask->A.Connect(0, MoonHaloPow);
	MoonHaloMask->ConstB = 0.35f;

	UMaterialExpressionAdd* MoonStrengthRaw = AddMaterialExpression<UMaterialExpressionAdd>(Mat, -240, 1920);
	MoonStrengthRaw->A.Connect(0, MoonDiscGlow);
	MoonStrengthRaw->B.Connect(0, MoonHaloMask);

	UMaterialExpressionMultiply* MoonStrength = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -40, 1960);
	MoonStrength->A.Connect(0, MoonStrengthRaw);
	MoonStrength->B.Connect(0, MoonPhaseSat);

	UMaterialExpressionMultiply* MoonContrib = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 180, 2000);
	MoonContrib->A.Connect(0, MoonColorRGB);
	MoonContrib->B.Connect(0, MoonStrength);

	UMaterialExpressionAdd* SkyWithSunAndMoon = AddMaterialExpression<UMaterialExpressionAdd>(Mat, 820, -400);
	SkyWithSunAndMoon->A.Connect(0, SkyWithSun);
	SkyWithSunAndMoon->B.Connect(0, MoonContrib);

	// -------------------------------------------------------------------------
	// 4. Stylized Painterly Anime Clouds (projected upper dome, ALU multi-octave noise)
	// -------------------------------------------------------------------------
	UMaterialExpressionMax* SafeProjZ = AddMaterialExpression<UMaterialExpressionMax>(Mat, -1380, 740);
	SafeProjZ->A.Connect(0, RayZ);
	SafeProjZ->ConstB = 0.12f;

	UMaterialExpressionDivide* CloudProjXY = AddMaterialExpression<UMaterialExpressionDivide>(Mat, -1180, 740);
	CloudProjXY->A.Connect(0, RayXY);
	CloudProjXY->B.Connect(0, SafeProjZ);

	UMaterialExpressionTime* TimeExpr = AddMaterialExpression<UMaterialExpressionTime>(Mat, -1760, 900);
	TimeExpr->bIgnorePause = false;

	UMaterialExpressionMultiply* DriftSpeed = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1560, 900);
	DriftSpeed->A.Connect(0, CloudDriftParam);
	DriftSpeed->ConstB = 0.04f;

	UMaterialExpressionMultiply* DriftScalar = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1360, 900);
	DriftScalar->A.Connect(0, TimeExpr);
	DriftScalar->B.Connect(0, DriftSpeed);

	UMaterialExpressionMultiply* DriftY = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1180, 980);
	DriftY->A.Connect(0, DriftScalar);
	DriftY->ConstB = 0.35f;

	UMaterialExpressionAppendVector* DriftVec2 = AddMaterialExpression<UMaterialExpressionAppendVector>(Mat, -1000, 920);
	DriftVec2->A.Connect(0, DriftScalar);
	DriftVec2->B.Connect(0, DriftY);

	UMaterialExpressionAdd* CloudUV = AddMaterialExpression<UMaterialExpressionAdd>(Mat, -800, 820);
	CloudUV->A.Connect(0, CloudProjXY);
	CloudUV->B.Connect(0, DriftVec2);

	UMaterialExpressionConstant* ZeroZ = AddMaterialExpression<UMaterialExpressionConstant>(Mat, -800, 980);
	ZeroZ->R = 0.0f;

	UMaterialExpressionAppendVector* CloudCoord3D = AddMaterialExpression<UMaterialExpressionAppendVector>(Mat, -620, 840);
	CloudCoord3D->A.Connect(0, CloudUV);
	CloudCoord3D->B.Connect(0, ZeroZ);

	UMaterialExpressionNoise* MacroNoise = AddMaterialExpression<UMaterialExpressionNoise>(Mat, -420, 740);
	MacroNoise->Position.Connect(0, CloudCoord3D);
	MacroNoise->Scale = 0.85f;
	MacroNoise->Quality = 2;
	MacroNoise->NoiseFunction = NOISEFUNCTION_ValueALU;
	MacroNoise->bTurbulence = false;
	MacroNoise->Levels = 4;
	MacroNoise->OutputMin = 0.0f;
	MacroNoise->OutputMax = 1.0f;
	MacroNoise->LevelScale = 2.0f;
	MacroNoise->bTiling = false;

	UMaterialExpressionMultiply* DetailCoord = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -420, 980);
	DetailCoord->A.Connect(0, CloudCoord3D);
	DetailCoord->ConstB = 2.3f;

	UMaterialExpressionNoise* DetailNoise = AddMaterialExpression<UMaterialExpressionNoise>(Mat, -220, 980);
	DetailNoise->Position.Connect(0, DetailCoord);
	DetailNoise->Scale = 1.2f;
	DetailNoise->Quality = 1;
	DetailNoise->NoiseFunction = NOISEFUNCTION_ValueALU;
	DetailNoise->bTurbulence = true;
	DetailNoise->Levels = 3;
	DetailNoise->OutputMin = 0.0f;
	DetailNoise->OutputMax = 1.0f;
	DetailNoise->LevelScale = 2.2f;
	DetailNoise->bTiling = false;

	UMaterialExpressionLinearInterpolate* CloudDensity = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, 0, 820);
	CloudDensity->A.Connect(0, MacroNoise);
	CloudDensity->B.Connect(0, DetailNoise);
	CloudDensity->ConstAlpha = 0.28f;

	UMaterialExpressionOneMinus* CloudThresh = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, -200, 620);
	CloudThresh->Input.Connect(0, CloudCovParam);

	UMaterialExpressionSubtract* CloudDelta = AddMaterialExpression<UMaterialExpressionSubtract>(Mat, 180, 760);
	CloudDelta->A.Connect(0, CloudDensity);
	CloudDelta->B.Connect(0, CloudThresh);

	// Map normalized JW_CloudEdgeCrispness [0, 1] -> sharpness multiplier [1.5, 24.0]
	UMaterialExpressionSaturate* CrispSat = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -360, 1140);
	CrispSat->Input.Connect(0, CloudCrispParam);

	UMaterialExpressionLinearInterpolate* CrispScale = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, -180, 1140);
	CrispScale->ConstA = 1.5f;
	CrispScale->ConstB = 24.0f;
	CrispScale->Alpha.Connect(0, CrispSat);

	UMaterialExpressionMultiply* CloudSharp = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 360, 780);
	CloudSharp->A.Connect(0, CloudDelta);
	CloudSharp->B.Connect(0, CrispScale);

	UMaterialExpressionSaturate* CloudRawMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 540, 780);
	CloudRawMask->Input.Connect(0, CloudSharp);

	UMaterialExpressionMultiply* HorizonFadeMul = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 180, 620);
	HorizonFadeMul->A.Connect(0, RayZ);
	HorizonFadeMul->ConstB = 5.0f;

	UMaterialExpressionSaturate* HorizonFadeMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 360, 620);
	HorizonFadeMask->Input.Connect(0, HorizonFadeMul);

	UMaterialExpressionMultiply* CloudMask = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 720, 720);
	CloudMask->A.Connect(0, CloudRawMask);
	CloudMask->B.Connect(0, HorizonFadeMask);

	// Cloud lighting: shadow -> warm cream lit + optional cel stepping + silver-lining rim
	UMaterialExpressionMultiply* CloudDensWeight = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 180, 1020);
	CloudDensWeight->A.Connect(0, CloudDensity);
	CloudDensWeight->ConstB = 0.85f;

	UMaterialExpressionMultiply* CloudSunWeight = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 180, 1160);
	CloudSunWeight->A.Connect(0, SunDot);
	CloudSunWeight->ConstB = 0.45f;

	UMaterialExpressionAdd* CloudLitSum = AddMaterialExpression<UMaterialExpressionAdd>(Mat, 360, 1080);
	CloudLitSum->A.Connect(0, CloudDensWeight);
	CloudLitSum->B.Connect(0, CloudSunWeight);

	UMaterialExpressionSaturate* CloudLitSat = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 540, 1080);
	CloudLitSat->Input.Connect(0, CloudLitSum);

	UMaterialExpressionMultiply* CloudLitScaled = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 540, 1240);
	CloudLitScaled->A.Connect(0, CloudLitSat);
	CloudLitScaled->B.Connect(0, SafeBands);

	UMaterialExpressionFloor* CloudLitFloor = AddMaterialExpression<UMaterialExpressionFloor>(Mat, 720, 1240);
	CloudLitFloor->Input.Connect(0, CloudLitScaled);

	UMaterialExpressionDivide* CloudLitStepped = AddMaterialExpression<UMaterialExpressionDivide>(Mat, 880, 1240);
	CloudLitStepped->A.Connect(0, CloudLitFloor);
	CloudLitStepped->B.Connect(0, SafeBands);

	UMaterialExpressionIf* CloudLitFactor = AddMaterialExpression<UMaterialExpressionIf>(Mat, 1060, 1120);
	CloudLitFactor->A.Connect(0, CelBandsParam);
	CloudLitFactor->ConstB = 1.0f;
	CloudLitFactor->AGreaterThanB.Connect(0, CloudLitStepped);
	CloudLitFactor->AEqualsB.Connect(0, CloudLitStepped);
	CloudLitFactor->ALessThanB.Connect(0, CloudLitSat);

	UMaterialExpressionLinearInterpolate* CloudBodyColor = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, 1260, 1180);
	CloudBodyColor->A.Connect(0, CloudShadowColor);
	CloudBodyColor->B.Connect(0, CloudLitColor);
	CloudBodyColor->Alpha.Connect(0, CloudLitFactor);

	// Silver-lining rim: Pow(SunDot, 6) * JW_RimLightStrength * CloudMask
	UMaterialExpressionPower* RimPow = AddMaterialExpression<UMaterialExpressionPower>(Mat, 540, 1480);
	RimPow->Base.Connect(0, SafeSunDot);
	RimPow->ConstExponent = 6.0f;

	UMaterialExpressionMultiply* RimStrength = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 720, 1480);
	RimStrength->A.Connect(0, RimPow);
	RimStrength->B.Connect(0, RimStrengthParam);

	UMaterialExpressionMultiply* RimMask = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 900, 1480);
	RimMask->A.Connect(0, RimStrength);
	RimMask->B.Connect(0, CloudMask);

	UMaterialExpressionMultiply* RimColor = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1080, 1480);
	RimColor->A.Connect(0, SunDiscColor);
	RimColor->B.Connect(0, RimMask);

	UMaterialExpressionAdd* ShadedCloudColor = AddMaterialExpression<UMaterialExpressionAdd>(Mat, 1440, 1240);
	ShadedCloudColor->A.Connect(0, CloudBodyColor);
	ShadedCloudColor->B.Connect(0, RimColor);

	UMaterialExpressionLinearInterpolate* SkyWithClouds = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, 1620, 40);
	SkyWithClouds->A.Connect(0, SkyWithSunAndMoon);
	SkyWithClouds->B.Connect(0, ShadedCloudColor);
	SkyWithClouds->Alpha.Connect(0, CloudMask);

	// -------------------------------------------------------------------------
	// 5. Stylized Starfield
	// -------------------------------------------------------------------------
	UMaterialExpressionMultiply* StarCoord = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -620, 1680);
	StarCoord->A.Connect(0, Ray);
	StarCoord->ConstB = 48.0f;

	UMaterialExpressionNoise* StarNoise = AddMaterialExpression<UMaterialExpressionNoise>(Mat, -420, 1680);
	StarNoise->Position.Connect(0, StarCoord);
	StarNoise->Scale = 2.5f;
	StarNoise->Quality = 1;
	StarNoise->NoiseFunction = NOISEFUNCTION_ValueALU;
	StarNoise->bTurbulence = false;
	StarNoise->Levels = 1;
	StarNoise->OutputMin = 0.0f;
	StarNoise->OutputMax = 1.0f;
	StarNoise->bTiling = false;

	UMaterialExpressionSubtract* StarThresh = AddMaterialExpression<UMaterialExpressionSubtract>(Mat, -220, 1680);
	StarThresh->A.Connect(0, StarNoise);
	StarThresh->ConstB = 0.88f;

	UMaterialExpressionMultiply* StarSharp = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -40, 1680);
	StarSharp->A.Connect(0, StarThresh);
	StarSharp->ConstB = 25.0f;

	UMaterialExpressionSaturate* StarSparkle = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 140, 1680);
	StarSparkle->Input.Connect(0, StarSharp);

	UMaterialExpressionOneMinus* InvCloudMask = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, 900, 1620);
	InvCloudMask->Input.Connect(0, CloudMask);

	UMaterialExpressionMultiply* StarElevMul = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 900, 1780);
	StarElevMul->A.Connect(0, RayZ);
	StarElevMul->ConstB = 3.0f;

	UMaterialExpressionSaturate* StarElevMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 1080, 1780);
	StarElevMask->Input.Connect(0, StarElevMul);

	UMaterialExpressionMultiply* AutoNightStars = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1080, 1620);
	AutoNightStars->A.Connect(0, NightFactorSat);
	AutoNightStars->ConstB = 0.9f;

	UMaterialExpressionMax* EffectiveStarIntensity = AddMaterialExpression<UMaterialExpressionMax>(Mat, 1260, 1560);
	EffectiveStarIntensity->A.Connect(0, StarIntensityParam);
	EffectiveStarIntensity->B.Connect(0, AutoNightStars);

	UMaterialExpressionMultiply* StarVis1 = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1260, 1680);
	StarVis1->A.Connect(0, StarSparkle);
	StarVis1->B.Connect(0, EffectiveStarIntensity);

	UMaterialExpressionMultiply* StarVis2 = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1440, 1680);
	StarVis2->A.Connect(0, StarVis1);
	StarVis2->B.Connect(0, InvCloudMask);

	UMaterialExpressionMultiply* StarFinal = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1620, 1680);
	StarFinal->A.Connect(0, StarVis2);
	StarFinal->B.Connect(0, StarElevMask);

	UMaterialExpressionAdd* FinalSkyColor = AddMaterialExpression<UMaterialExpressionAdd>(Mat, 1840, 160);
	FinalSkyColor->A.Connect(0, SkyWithClouds);
	FinalSkyColor->B.Connect(0, StarFinal);

	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, FinalSkyColor);

#if WITH_EDITOR
	Mat->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Mat, PackageName) ? Mat : nullptr;
}

UMaterial* UJWeatherStarterContentCommandlet::CreateMoonDiscMaterial(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/M_JWeather_MoonDisc");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterial* Mat = NewObject<UMaterial>(Package, TEXT("M_JWeather_MoonDisc"), RF_Public | RF_Standalone);
	if (!Mat)
	{
		return nullptr;
	}

	Mat->SetShadingModel(MSM_Unlit);
	Mat->BlendMode = BLEND_Additive;
	Mat->TwoSided = false;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	UMaterialExpressionCollectionParameter* MoonColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, JW_MoonColorParam, -1400, -240);
	UMaterialExpressionComponentMask* MoonColorRGB =
		AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -1180, -240);
	UMaterialExpressionCollectionParameter* MoonPhaseParam =
		AddMaterialMPCParam(Mat, SourceMPC, JW_MoonPhaseParam, -1400, 120);

	UMaterialExpressionVertexNormalWS* VertexNormalWS =
		AddMaterialExpression<UMaterialExpressionVertexNormalWS>(Mat, -1400, 420);

	// Build a view-relative orthonormal side axis perpendicular to CameraVectorWS without zenith NaN:
	// SideRaw = (-CamVec.Y, CamVec.X + 0.0001, 0)
	UMaterialExpressionCameraVectorWS* CamVec =
		AddMaterialExpression<UMaterialExpressionCameraVectorWS>(Mat, -1400, -40);
	UMaterialExpressionComponentMask* CamX = AddMaterialComponentMask(Mat, CamVec, true, false, false, false, -1180, -40);
	UMaterialExpressionComponentMask* CamY = AddMaterialComponentMask(Mat, CamVec, false, true, false, false, -1180, 60);

	UMaterialExpressionMultiply* NegCamY = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -980, 60);
	NegCamY->A.Connect(0, CamY);
	NegCamY->ConstB = -1.0f;

	UMaterialExpressionAdd* CamXSafe = AddMaterialExpression<UMaterialExpressionAdd>(Mat, -980, -40);
	CamXSafe->A.Connect(0, CamX);
	CamXSafe->ConstB = 0.0001f;

	UMaterialExpressionAppendVector* SideXY = AddMaterialExpression<UMaterialExpressionAppendVector>(Mat, -780, 0);
	SideXY->A.Connect(0, NegCamY);
	SideXY->B.Connect(0, CamXSafe);

	UMaterialExpressionConstant* ZeroZ = AddMaterialExpression<UMaterialExpressionConstant>(Mat, -780, 120);
	ZeroZ->R = 0.0f;

	UMaterialExpressionAppendVector* SideRaw = AddMaterialExpression<UMaterialExpressionAppendVector>(Mat, -600, 20);
	SideRaw->A.Connect(0, SideXY);
	SideRaw->B.Connect(0, ZeroZ);

	UMaterialExpressionNormalize* SideAxis = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -420, 20);
	SideAxis->VectorInput.Connect(0, SideRaw);

	// Phase angle = (1 - MoonPhase) * PI via Period = 2.0f (avoids UE 5.9 Cosine Period == 0.0 bug where Cos returns 1.0):
	// MoonPhase = 1.0 -> InvPhase = 0.0 -> cos(0)=1,    sin(0)=0    (full moon facing camera)
	// MoonPhase = 0.5 -> InvPhase = 0.5 -> cos(PI/2)=0, sin(PI/2)=1 (crisp half moon)
	// MoonPhase = 0.0 -> InvPhase = 1.0 -> cos(PI)=-1,  sin(PI)=0   (dark new moon)
	UMaterialExpressionSaturate* PhaseSat = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, -1180, 200);
	PhaseSat->Input.Connect(0, MoonPhaseParam);

	UMaterialExpressionOneMinus* InvPhase = AddMaterialExpression<UMaterialExpressionOneMinus>(Mat, -980, 200);
	InvPhase->Input.Connect(0, PhaseSat);

	UMaterialExpressionCosine* CosAngle = AddMaterialExpression<UMaterialExpressionCosine>(Mat, -580, 160);
	CosAngle->Input.Connect(0, InvPhase);
	CosAngle->Period = 2.0f;

	UMaterialExpressionSine* SinAngle = AddMaterialExpression<UMaterialExpressionSine>(Mat, -580, 280);
	SinAngle->Input.Connect(0, InvPhase);
	SinAngle->Period = 2.0f;

	UMaterialExpressionMultiply* CamTerm = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -320, -100);
	CamTerm->A.Connect(0, CamVec);
	CamTerm->B.Connect(0, CosAngle);

	UMaterialExpressionMultiply* SideTerm = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -220, 120);
	SideTerm->A.Connect(0, SideAxis);
	SideTerm->B.Connect(0, SinAngle);

	UMaterialExpressionAdd* LightSum = AddMaterialExpression<UMaterialExpressionAdd>(Mat, -20, 40);
	LightSum->A.Connect(0, CamTerm);
	LightSum->B.Connect(0, SideTerm);

	UMaterialExpressionNormalize* LightDir = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, 160, 40);
	LightDir->VectorInput.Connect(0, LightSum);

	// Crisp phase terminator via NdotL
	UMaterialExpressionDotProduct* NdotL = AddMaterialExpression<UMaterialExpressionDotProduct>(Mat, 360, 220);
	NdotL->A.Connect(0, VertexNormalWS);
	NdotL->B.Connect(0, LightDir);

	UMaterialExpressionMultiply* LitScaled = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 540, 220);
	LitScaled->A.Connect(0, NdotL);
	LitScaled->ConstB = 6.0f;

	UMaterialExpressionSaturate* LitMask = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 720, 220);
	LitMask->Input.Connect(0, LitScaled);

	// Fade emissive cleanly to 0 when JW_MoonPhase <= 0.02 so a new moon is 100% transparent under BLEND_Additive
	UMaterialExpressionSubtract* PhaseFadeDelta = AddMaterialExpression<UMaterialExpressionSubtract>(Mat, 540, 360);
	PhaseFadeDelta->A.Connect(0, PhaseSat);
	PhaseFadeDelta->ConstB = 0.02f;

	UMaterialExpressionMultiply* PhaseFadeScaled = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 700, 360);
	PhaseFadeScaled->A.Connect(0, PhaseFadeDelta);
	PhaseFadeScaled->ConstB = 50.0f;

	UMaterialExpressionSaturate* PhaseFade = AddMaterialExpression<UMaterialExpressionSaturate>(Mat, 860, 360);
	PhaseFade->Input.Connect(0, PhaseFadeScaled);

	UMaterialExpressionMultiply* LitMaskFaded = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 880, 220);
	LitMaskFaded->A.Connect(0, LitMask);
	LitMaskFaded->B.Connect(0, PhaseFade);

	// Subtle procedural crater noise (pure ALU, zero texture dependencies)
	UMaterialExpressionMultiply* CraterCoord = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -980, 480);
	CraterCoord->A.Connect(0, VertexNormalWS);
	CraterCoord->ConstB = 4.5f;

	UMaterialExpressionNoise* CraterNoise = AddMaterialExpression<UMaterialExpressionNoise>(Mat, -760, 480);
	CraterNoise->Position.Connect(0, CraterCoord);
	CraterNoise->Scale = 1.6f;
	CraterNoise->Quality = 2;
	CraterNoise->NoiseFunction = NOISEFUNCTION_ValueALU;
	CraterNoise->bTurbulence = false;
	CraterNoise->Levels = 3;
	CraterNoise->OutputMin = 0.0f;
	CraterNoise->OutputMax = 1.0f;
	CraterNoise->LevelScale = 2.0f;
	CraterNoise->bTiling = false;

	UMaterialExpressionLinearInterpolate* CraterShade = AddMaterialExpression<UMaterialExpressionLinearInterpolate>(Mat, -500, 480);
	CraterShade->ConstA = 0.68f;
	CraterShade->ConstB = 1.0f;
	CraterShade->Alpha.Connect(0, CraterNoise);

	// Combine JW_MoonColor * LitMaskFaded * CraterShade * 3.5x emissive glow (0.0 adds nothing under BLEND_Additive)
	UMaterialExpressionMultiply* LitColor = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1040, -40);
	LitColor->A.Connect(0, MoonColorRGB);
	LitColor->B.Connect(0, LitMaskFaded);

	UMaterialExpressionMultiply* CrateredColor = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1220, 80);
	CrateredColor->A.Connect(0, LitColor);
	CrateredColor->B.Connect(0, CraterShade);

	UMaterialExpressionMultiply* EmissiveOut = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, 1400, 80);
	EmissiveOut->A.Connect(0, CrateredColor);
	EmissiveOut->ConstB = 3.5f;

	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, EmissiveOut);

#if WITH_EDITOR
	Mat->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Mat, PackageName) ? Mat : nullptr;
}

UMaterialFunction* UJWeatherStarterContentCommandlet::CreateStylizedSurfaceMaterialFunction(
	const FString& MountPath, UMaterialParameterCollection* SourceMPC)
{
	const FString PackageName = MountPath + TEXT("/Materials/MF_JWeatherStylizedSurface");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFunction* Func = NewObject<UMaterialFunction>(
		Package, TEXT("MF_JWeatherStylizedSurface"), RF_Public | RF_Standalone);
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->Description = TEXT("Applies cel-banded wetness darkening and crisp step-edge snow accumulation driven by MPC_JWeather for anime and toon world surfaces.");
	Func->bExposeToLibrary = true;
	Func->LibraryCategoriesText.Reset();
	Func->LibraryCategoriesText.Add(FText::FromString(TEXT("JWeather")));

	UMaterialExpressionFunctionInput* InBaseColor = AddFunctionInput(
		Func, TEXT("BaseColor"), FunctionInput_Vector3, FVector4f(0.5f, 0.5f, 0.5f, 1.0f), 0, -1100, -240,
		TEXT("Surface albedo/base color before stylized weather effects."));
	UMaterialExpressionFunctionInput* InRoughness = AddFunctionInput(
		Func, TEXT("Roughness"), FunctionInput_Scalar, FVector4f(0.7f, 0.0f, 0.0f, 0.0f), 1, -1100, 120,
		TEXT("Surface roughness before stylized weather effects."));

	UMaterialExpressionCollectionParameter* WetnessParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_Wetness, -1100, -40);
	UMaterialExpressionCollectionParameter* SnowAccumParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_SnowAccumulation, -1100, 340);
	UMaterialExpressionCollectionParameter* CelBandsParam =
		AddMPCParam(Func, SourceMPC, FJWeatherMPCParams::JW_CelShadingBands, -1100, -460);

	// Cel-banded wetness darkening
	UMaterialExpressionMax* SafeBands = AddFunctionExpression<UMaterialExpressionMax>(Func, -860, -460);
	SafeBands->A.Connect(0, CelBandsParam);
	SafeBands->ConstB = 1.0f;

	UMaterialExpressionSaturate* WetSat = AddFunctionExpression<UMaterialExpressionSaturate>(Func, -860, -40);
	WetSat->Input.Connect(0, WetnessParam);

	UMaterialExpressionMultiply* WetScaled = AddFunctionExpression<UMaterialExpressionMultiply>(Func, -680, -120);
	WetScaled->A.Connect(0, WetSat);
	WetScaled->B.Connect(0, SafeBands);

	UMaterialExpressionFloor* WetFloor = AddFunctionExpression<UMaterialExpressionFloor>(Func, -500, -120);
	WetFloor->Input.Connect(0, WetScaled);

	UMaterialExpressionDivide* WetStepped = AddFunctionExpression<UMaterialExpressionDivide>(Func, -320, -120);
	WetStepped->A.Connect(0, WetFloor);
	WetStepped->B.Connect(0, SafeBands);

	UMaterialExpressionIf* WetMask = AddFunctionExpression<UMaterialExpressionIf>(Func, -120, -60);
	WetMask->A.Connect(0, CelBandsParam);
	WetMask->ConstB = 1.0f;
	WetMask->AGreaterThanB.Connect(0, WetStepped);
	WetMask->AEqualsB.Connect(0, WetStepped);
	WetMask->ALessThanB.Connect(0, WetSat);

	UMaterialExpressionMultiply* WetDark = AddFunctionExpression<UMaterialExpressionMultiply>(Func, -420, -280);
	WetDark->A.Connect(0, InBaseColor);
	WetDark->ConstB = 0.48f;

	UMaterialExpressionLinearInterpolate* WetColor = AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 120, -220);
	WetColor->A.Connect(0, InBaseColor);
	WetColor->B.Connect(0, WetDark);
	WetColor->Alpha.Connect(0, WetMask);

	UMaterialExpressionLinearInterpolate* WetRoughness = AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 120, 120);
	WetRoughness->A.Connect(0, InRoughness);
	WetRoughness->ConstB = 0.16f;
	WetRoughness->Alpha.Connect(0, WetMask);

	// Crisp step-edge snow accumulation: Saturate((VertexNormalWS.Z - (1 - JW_SnowAccumulation)) * 12.0)
	UMaterialExpressionVertexNormalWS* VertexNormalWS =
		AddFunctionExpression<UMaterialExpressionVertexNormalWS>(Func, -1100, 540);
	UMaterialExpressionComponentMask* NormalZ =
		AddComponentMask(Func, VertexNormalWS, false, false, true, false, -880, 540);

	UMaterialExpressionOneMinus* SnowThresh = AddFunctionExpression<UMaterialExpressionOneMinus>(Func, -860, 340);
	SnowThresh->Input.Connect(0, SnowAccumParam);

	UMaterialExpressionSubtract* SnowDelta = AddFunctionExpression<UMaterialExpressionSubtract>(Func, -620, 440);
	SnowDelta->A.Connect(0, NormalZ);
	SnowDelta->B.Connect(0, SnowThresh);

	UMaterialExpressionMultiply* SnowSharp = AddFunctionExpression<UMaterialExpressionMultiply>(Func, -420, 440);
	SnowSharp->A.Connect(0, SnowDelta);
	SnowSharp->ConstB = 12.0f;

	UMaterialExpressionSaturate* SnowEdgeRaw = AddFunctionExpression<UMaterialExpressionSaturate>(Func, -220, 440);
	SnowEdgeRaw->Input.Connect(0, SnowSharp);

	// Ensure strictly zero snow when JW_SnowAccumulation == 0
	UMaterialExpressionMultiply* SnowEnableMul = AddFunctionExpression<UMaterialExpressionMultiply>(Func, -620, 260);
	SnowEnableMul->A.Connect(0, SnowAccumParam);
	SnowEnableMul->ConstB = 10.0f;

	UMaterialExpressionSaturate* SnowEnableMask = AddFunctionExpression<UMaterialExpressionSaturate>(Func, -420, 260);
	SnowEnableMask->Input.Connect(0, SnowEnableMul);

	UMaterialExpressionMultiply* SnowEdgeMask = AddFunctionExpression<UMaterialExpressionMultiply>(Func, -20, 380);
	SnowEdgeMask->A.Connect(0, SnowEdgeRaw);
	SnowEdgeMask->B.Connect(0, SnowEnableMask);

	UMaterialExpressionConstant3Vector* SnowColor = AddFunctionExpression<UMaterialExpressionConstant3Vector>(Func, 120, -400);
	SnowColor->Constant = FLinearColor(0.92f, 0.95f, 1.0f, 1.0f);

	UMaterialExpressionLinearInterpolate* FinalBaseColor = AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 380, -220);
	FinalBaseColor->A.Connect(0, WetColor);
	FinalBaseColor->B.Connect(0, SnowColor);
	FinalBaseColor->Alpha.Connect(0, SnowEdgeMask);

	UMaterialExpressionLinearInterpolate* SnowRoughness = AddFunctionExpression<UMaterialExpressionLinearInterpolate>(Func, 380, 120);
	SnowRoughness->A.Connect(0, WetRoughness);
	SnowRoughness->ConstB = 0.72f;
	SnowRoughness->Alpha.Connect(0, SnowEdgeMask);

	UMaterialExpressionClamp* FinalRoughness = AddFunctionExpression<UMaterialExpressionClamp>(Func, 580, 120);
	FinalRoughness->Input.Connect(0, SnowRoughness);
	FinalRoughness->MinDefault = 0.04f;
	FinalRoughness->MaxDefault = 1.0f;

	UMaterialExpressionFunctionOutput* OutBaseColor = AddFunctionOutput(
		Func, TEXT("BaseColor"), 0, 820, -220, FinalBaseColor, 0,
		TEXT("Stylized weather-modified BaseColor."));
	UMaterialExpressionFunctionOutput* OutRoughness = AddFunctionOutput(
		Func, TEXT("Roughness"), 1, 820, 120, FinalRoughness, 0,
		TEXT("Stylized weather-modified Roughness clamped to [0.04, 1.0]."));

#if WITH_EDITOR
	InBaseColor->ValidateName();
	InRoughness->ValidateName();
	OutBaseColor->ValidateName();
	OutRoughness->ValidateName();
	Func->UpdateInputOutputTypes();
	Func->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Func, PackageName) ? Func : nullptr;
}

UJWeatherPreset* UJWeatherStarterContentCommandlet::CreatePresetAsset(
	const FString& PackagePath, const FString& AssetName, TFunctionRef<void(UJWeatherPreset*)> ConfigureFn)
{
	const FString PackageName = PackagePath + TEXT("/") + AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UJWeatherPreset* Preset = NewObject<UJWeatherPreset>(
		Package, FName(*AssetName), RF_Public | RF_Standalone);
	if (!Preset)
	{
		return nullptr;
	}

	ConfigureFn(Preset);

	return SaveAssetPackage(Package, Preset, PackageName) ? Preset : nullptr;
}

UJWeatherTransitionGraph* UJWeatherStarterContentCommandlet::CreateDefaultTransitionGraph(
	const FString& MountPath,
	UJWeatherPreset* ClearPreset,
	UJWeatherPreset* OvercastPreset,
	UJWeatherPreset* RainPreset,
	UJWeatherPreset* ThunderstormPreset,
	UJWeatherPreset* HeavySnowPreset,
	UJWeatherPreset* FoggyPreset)
{
	const FString PackageName = MountPath + TEXT("/Presets/DA_JWeather_DefaultTransitionGraph");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UJWeatherTransitionGraph* Graph = NewObject<UJWeatherTransitionGraph>(
		Package, TEXT("DA_JWeather_DefaultTransitionGraph"), RF_Public | RF_Standalone);
	if (!Graph)
	{
		return nullptr;
	}

	Graph->InitialPreset = ClearPreset;
	Graph->Nodes.Reset();

	using JWeatherStarterContentInternal::MakeEdge;

	// Clear
	{
		FJWeatherTransitionNode Node;
		Node.Preset = ClearPreset;
		Node.MinHoldDuration = 120.0f;
		Node.MaxHoldDuration = 300.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 15.0f, 35.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.0f, 20.0f, 45.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 0.5f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	// Overcast
	{
		FJWeatherTransitionNode Node;
		Node.Preset = OvercastPreset;
		Node.MinHoldDuration = 90.0f;
		Node.MaxHoldDuration = 210.0f;
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 2.5f, 15.0f, 35.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 2.5f, 12.0f, 28.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.2f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(HeavySnowPreset, 0.8f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	// Rain
	{
		FJWeatherTransitionNode Node;
		Node.Preset = RainPreset;
		Node.MinHoldDuration = 75.0f;
		Node.MaxHoldDuration = 180.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 12.0f, 25.0f));
		Node.OutgoingEdges.Add(MakeEdge(ThunderstormPreset, 1.8f, 10.0f, 20.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.0f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 0.8f, 20.0f, 35.0f));
		Graph->Nodes.Add(Node);
	}

	// Thunderstorm
	{
		FJWeatherTransitionNode Node;
		Node.Preset = ThunderstormPreset;
		Node.MinHoldDuration = 45.0f;
		Node.MaxHoldDuration = 120.0f;
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 4.0f, 10.0f, 22.0f));
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 1.5f, 15.0f, 30.0f));
		Graph->Nodes.Add(Node);
	}

	// HeavySnow
	{
		FJWeatherTransitionNode Node;
		Node.Preset = HeavySnowPreset;
		Node.MinHoldDuration = 90.0f;
		Node.MaxHoldDuration = 210.0f;
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 3.0f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(FoggyPreset, 1.5f, 18.0f, 36.0f));
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 0.8f, 25.0f, 45.0f));
		Graph->Nodes.Add(Node);
	}

	// Foggy
	{
		FJWeatherTransitionNode Node;
		Node.Preset = FoggyPreset;
		Node.MinHoldDuration = 60.0f;
		Node.MaxHoldDuration = 160.0f;
		Node.OutgoingEdges.Add(MakeEdge(ClearPreset, 2.5f, 20.0f, 40.0f));
		Node.OutgoingEdges.Add(MakeEdge(OvercastPreset, 2.5f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(RainPreset, 1.0f, 15.0f, 30.0f));
		Node.OutgoingEdges.Add(MakeEdge(HeavySnowPreset, 0.6f, 20.0f, 40.0f));
		Graph->Nodes.Add(Node);
	}

	return SaveAssetPackage(Package, Graph, PackageName) ? Graph : nullptr;
}

bool UJWeatherStarterContentCommandlet::GenerateStarterNiagaraSystems(
	const FString& MountPath, UNiagaraParameterCollection* /*SourceNPC*/)
{
	using namespace JWeatherStarterContentInternal;

	struct FNiagaraSystemSpec
	{
		const TCHAR* AssetName;
		TArray<const TCHAR*> TemplateCandidates;
		FBox FixedBounds;
		bool bVelocityAlignedSprite;
		bool bExposePrecipitationParams;
		float DefaultIntensity;
		float DefaultSizeMultiplier;
		float DefaultFallSpeedMultiplier;
	};

	const FBox PrecipBounds(FVector(-2500.0, -2500.0, -1500.0), FVector(2500.0, 2500.0, 1500.0));
	const FBox LightningBounds(FVector(-5000.0, -5000.0, -1000.0), FVector(5000.0, 5000.0, 8000.0));

	const TArray<FNiagaraSystemSpec> Specs = {
		{
			TEXT("NS_JWeather_Rain"),
			{
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/RecycleParticlesInView.RecycleParticlesInView"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal")
			},
			PrecipBounds,
			true,
			true,
			1.0f,
			1.0f,
			1.25f
		},
		{
			TEXT("NS_JWeather_Snow"),
			{
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/HangingParticulates.HangingParticulates"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal")
			},
			PrecipBounds,
			false,
			true,
			1.0f,
			1.2f,
			0.75f
		},
		{
			TEXT("NS_JWeather_Dust"),
			{
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/HangingParticulates.HangingParticulates"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Fountain.Fountain"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal")
			},
			PrecipBounds,
			false,
			true,
			1.0f,
			1.0f,
			0.5f
		},
		{
			TEXT("NS_JWeather_Lightning"),
			{
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/SimpleSpriteBurst.SimpleSpriteBurst"),
				TEXT("/Niagara/DefaultAssets/Templates/Emitters/Minimal.Minimal")
			},
			LightningBounds,
			false,
			false,
			1.0f,
			1.0f,
			1.0f
		}
	};

	UMaterialInterface* DefaultSpriteMat = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Niagara/DefaultAssets/DefaultSpriteMaterial.DefaultSpriteMaterial"));

	bool bAllSucceeded = true;
	for (const FNiagaraSystemSpec& Spec : Specs)
	{
		const FString PackageName = MountPath + TEXT("/FX/") + Spec.AssetName;
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create package '%s'."), *PackageName);
			bAllSucceeded = false;
			continue;
		}

		UNiagaraSystem* System = NewObject<UNiagaraSystem>(
			Package, FName(Spec.AssetName), RF_Public | RF_Standalone | RF_Transactional);
		if (!System)
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to allocate UNiagaraSystem '%s'."), Spec.AssetName);
			bAllSucceeded = false;
			continue;
		}

		UNiagaraSystemFactoryNew::InitializeSystem(System, /*bCreateDefaultNodes=*/true);

		System->bFixedBounds = true;
		System->SetFixedBounds(Spec.FixedBounds);

		UNiagaraEmitter* TemplateEmitter = LoadFirstAvailableEmitterTemplate(Spec.TemplateCandidates);
		if (TemplateEmitter)
		{
			const FGuid VersionGuid = TemplateEmitter->GetExposedVersion().VersionGuid;
			const FGuid HandleId = FNiagaraEditorUtilities::AddEmitterToSystem(
				*System, *TemplateEmitter, VersionGuid, /*bCreateCopy=*/true);

			for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
			{
				if (Handle.GetId() != HandleId)
				{
					continue;
				}
				if (FVersionedNiagaraEmitterData* EmitterData = Handle.GetEmitterData())
				{
					EmitterData->SimTarget = ENiagaraSimTarget::GPUComputeSim;
					EmitterData->CalculateBoundsMode = ENiagaraEmitterCalculateBoundMode::Fixed;
					EmitterData->FixedBounds = Spec.FixedBounds;

					for (UNiagaraRendererProperties* Renderer : EmitterData->GetRenderers())
					{
						if (UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(Renderer))
						{
							if (Spec.bVelocityAlignedSprite)
							{
								SpriteRenderer->Alignment = ENiagaraSpriteAlignment::VelocityAligned;
								SpriteRenderer->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
							}
							if (!SpriteRenderer->Material && DefaultSpriteMat)
							{
								SpriteRenderer->Material = DefaultSpriteMat;
							}
						}
					}
				}
			}
		}
		else
		{
			UE_LOG(LogJWeather, Warning, TEXT("JWeatherStarterContentCommandlet: no emitter template found for '%s'; saving empty GPU system shell."), Spec.AssetName);
		}

		AddFloatUserParam(*System, TEXT("User.Intensity"), Spec.DefaultIntensity);
		if (Spec.bExposePrecipitationParams)
		{
			AddFloatUserParam(*System, TEXT("User.ParticleSizeMultiplier"), Spec.DefaultSizeMultiplier);
			AddFloatUserParam(*System, TEXT("User.FallSpeedMultiplier"), Spec.DefaultFallSpeedMultiplier);
			AddVec3UserParam(*System, TEXT("User.WindVelocity"), FVector3f::ZeroVector);
			AddRenderTargetUserParam(*System, TEXT("User.OcclusionRT"));
		}

		System->RequestCompile(false);
		System->WaitForCompilationComplete(false);

		if (!SaveAssetPackage(Package, System, PackageName))
		{
			bAllSucceeded = false;
		}
	}

	return bAllSucceeded;
}

bool UJWeatherStarterContentCommandlet::GenerateStarterMetaSounds(const FString& MountPath)
{
	using namespace JWeatherStarterContentInternal;

	UMetaSoundBuilderSubsystem* BuilderSubsystem = UMetaSoundBuilderSubsystem::Get();
	if (!BuilderSubsystem)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: UMetaSoundBuilderSubsystem is unavailable."));
		return false;
	}

	const FString AssetName = TEXT("MS_JWeather_Ambience");
	const FString AudioMount = MountPath + TEXT("/Audio");
	const FString PackageName = AudioMount + TEXT("/") + AssetName;

	FMetaSoundBuilderNodeOutputHandle OnPlayOut;
	FMetaSoundBuilderNodeInputHandle OnFinishedIn;
	TArray<FMetaSoundBuilderNodeInputHandle> AudioOutInputs;
	EMetaSoundBuilderResult BuildResult = EMetaSoundBuilderResult::Failed;

	UMetaSoundSourceBuilder* Builder = BuilderSubsystem->CreateSourceBuilder(
		TEXT("MS_JWeather_Ambience_Builder"),
		OnPlayOut,
		OnFinishedIn,
		AudioOutInputs,
		BuildResult,
		EMetaSoundOutputAudioFormat::Mono,
		/*bIsOneShot=*/false);

	if (!Builder || BuildResult != EMetaSoundBuilderResult::Succeeded || AudioOutInputs.IsEmpty())
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create MetaSound source builder."));
		return false;
	}

	// Graph inputs matching UJWeatherAudioModule
	const FMetaSoundBuilderNodeOutputHandle InRainIntensity = AddMetaSoundFloatInput(Builder, TEXT("RainIntensity"), 0.0f);
	const FMetaSoundBuilderNodeOutputHandle InWindSpeed = AddMetaSoundFloatInput(Builder, TEXT("WindSpeed"), 0.0f);
	AddMetaSoundFloatInput(Builder, TEXT("WindGust"), 0.0f);
	AddMetaSoundFloatInput(Builder, TEXT("ShelterFactor"), 0.0f);
	const FMetaSoundBuilderNodeOutputHandle InIndoorLPF = AddMetaSoundFloatInput(Builder, TEXT("IndoorLowPassCutoffHz"), 20000.0f);
	const FMetaSoundBuilderNodeOutputHandle InAmbientVol = AddMetaSoundFloatInput(Builder, TEXT("AmbientVolumeMultiplier"), 1.0f);
	const FMetaSoundBuilderNodeOutputHandle InThunderTrigger = AddMetaSoundTriggerInput(Builder, TEXT("ThunderTrigger"));

	const FMetasoundFrontendClassName NoiseClass{ TEXT("UE"), TEXT("Noise"), TEXT("Audio") };
	const FMetasoundFrontendClassName OnePoleLPFClass{ TEXT("UE"), TEXT("One-Pole Low Pass Filter"), TEXT("Audio") };
	const FMetasoundFrontendClassName BiquadClass{ TEXT("UE"), TEXT("Biquad Filter"), TEXT("Audio") };
	const FMetasoundFrontendClassName MulFloatClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Float") };
	const FMetasoundFrontendClassName MulAudioFloatClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Audio by Float") };
	const FMetasoundFrontendClassName MulAudioClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Audio") };
	const FMetasoundFrontendClassName MapRangeFloatClass{ TEXT("MapRange"), TEXT("MapRange"), TEXT("Float") };
	const FMetasoundFrontendClassName ADEnvelopeAudioClass{ TEXT("AD Envelope"), TEXT("AD Envelope"), TEXT("Audio") };
	const FMetasoundFrontendClassName MixerMono3Class{ TEXT("AudioMixer"), TEXT("Audio Mixer (Mono, 3)"), FName() };

	auto AddNodeChecked = [Builder](const FMetasoundFrontendClassName& ClassName, const int32 MajorVersion, const TCHAR* Label) -> FMetaSoundNodeHandle
	{
		EMetaSoundBuilderResult NodeRes = EMetaSoundBuilderResult::Failed;
		const FMetaSoundNodeHandle Handle = Builder->AddNodeByClassName(ClassName, NodeRes, MajorVersion);
		if (NodeRes != EMetaSoundBuilderResult::Succeeded || !Handle.IsSet())
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to add MetaSound node '%s'."), Label);
		}
		return Handle;
	};

	// 1. Rain branch: Pink Noise -> One-Pole LPF (4500 Hz) -> gain (RainIntensity * 0.45)
	const FMetaSoundNodeHandle RainNoise = AddNodeChecked(NoiseClass, 1, TEXT("RainNoise"));
	const FMetaSoundNodeHandle RainLPF = AddNodeChecked(OnePoleLPFClass, 1, TEXT("RainLPF"));
	const FMetaSoundNodeHandle RainGain = AddNodeChecked(MulFloatClass, 1, TEXT("RainGain"));
	const FMetaSoundNodeHandle RainMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("RainMul"));

	SetMetaSoundIntDefault(Builder, RainNoise, TEXT("Seed"), -1);
	SetMetaSoundIntDefault(Builder, RainNoise, TEXT("Type"), 0); // Pink
	SetMetaSoundFloatDefault(Builder, RainLPF, TEXT("Cutoff Frequency"), 4500.0f);
	SetMetaSoundFloatDefault(Builder, RainGain, TEXT("AdditionalOperands"), 0.45f);

	ConnectMetaSoundNodes(Builder, RainNoise, TEXT("Audio"), RainLPF, TEXT("In"));
	ConnectMetaSoundHandles(Builder, InRainIntensity, RainGain, TEXT("PrimaryOperand"));
	ConnectMetaSoundNodes(Builder, RainLPF, TEXT("Out"), RainMul, TEXT("PrimaryOperand"));
	ConnectMetaSoundNodes(Builder, RainGain, TEXT("Out"), RainMul, TEXT("AdditionalOperands"));

	// 2. Wind branch: Pink Noise -> One-Pole LPF (380 Hz) -> gain (Clamp(WindSpeed / 25, 0, 1) * 0.55)
	const FMetaSoundNodeHandle WindNoise = AddNodeChecked(NoiseClass, 1, TEXT("WindNoise"));
	const FMetaSoundNodeHandle WindLPF = AddNodeChecked(OnePoleLPFClass, 1, TEXT("WindLPF"));
	const FMetaSoundNodeHandle WindMap = AddNodeChecked(MapRangeFloatClass, 1, TEXT("WindMap"));
	const FMetaSoundNodeHandle WindGain = AddNodeChecked(MulFloatClass, 1, TEXT("WindGain"));
	const FMetaSoundNodeHandle WindMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("WindMul"));

	SetMetaSoundIntDefault(Builder, WindNoise, TEXT("Seed"), 1337);
	SetMetaSoundIntDefault(Builder, WindNoise, TEXT("Type"), 0); // Pink
	SetMetaSoundFloatDefault(Builder, WindLPF, TEXT("Cutoff Frequency"), 380.0f);
	SetMetaSoundFloatDefault(Builder, WindMap, TEXT("In Range A"), 0.0f);
	SetMetaSoundFloatDefault(Builder, WindMap, TEXT("In Range B"), 25.0f);
	SetMetaSoundFloatDefault(Builder, WindMap, TEXT("Out Range A"), 0.0f);
	SetMetaSoundFloatDefault(Builder, WindMap, TEXT("Out Range B"), 1.0f);
	SetMetaSoundBoolDefault(Builder, WindMap, TEXT("Clamped"), true);
	SetMetaSoundFloatDefault(Builder, WindGain, TEXT("AdditionalOperands"), 0.55f);

	ConnectMetaSoundNodes(Builder, WindNoise, TEXT("Audio"), WindLPF, TEXT("In"));
	ConnectMetaSoundHandles(Builder, InWindSpeed, WindMap, TEXT("In"));
	ConnectMetaSoundNodes(Builder, WindMap, TEXT("Out Value"), WindGain, TEXT("PrimaryOperand"));
	ConnectMetaSoundNodes(Builder, WindLPF, TEXT("Out"), WindMul, TEXT("PrimaryOperand"));
	ConnectMetaSoundNodes(Builder, WindGain, TEXT("Out"), WindMul, TEXT("AdditionalOperands"));

	// 3. Thunder branch: Pink Noise -> Biquad LPF v2 (140 Hz) * AD Envelope (Attack 0.08s, Decay 2.8s)
	const FMetaSoundNodeHandle ThunderNoise = AddNodeChecked(NoiseClass, 1, TEXT("ThunderNoise"));
	const FMetaSoundNodeHandle ThunderFilter = AddNodeChecked(BiquadClass, 2, TEXT("ThunderFilter"));
	const FMetaSoundNodeHandle ThunderEnv = AddNodeChecked(ADEnvelopeAudioClass, 1, TEXT("ThunderEnv"));
	const FMetaSoundNodeHandle ThunderMul = AddNodeChecked(MulAudioClass, 1, TEXT("ThunderMul"));

	SetMetaSoundIntDefault(Builder, ThunderNoise, TEXT("Seed"), 7777);
	SetMetaSoundIntDefault(Builder, ThunderNoise, TEXT("Type"), 0); // Pink
	SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Cutoff Frequency"), 140.0f);
	SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Bandwidth"), 1.2f);
	SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Gain"), 0.0f);
	SetMetaSoundIntDefault(Builder, ThunderFilter, TEXT("Type"), 0); // Lowpass
	SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Attack Time"), 0.08f);
	SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Decay Time"), 2.8f);
	SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Attack Curve"), 0.5f);
	SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Decay Curve"), 1.8f);
	SetMetaSoundBoolDefault(Builder, ThunderEnv, TEXT("Looping"), false);
	SetMetaSoundBoolDefault(Builder, ThunderEnv, TEXT("Hard Reset"), true);

	ConnectMetaSoundNodes(Builder, ThunderNoise, TEXT("Audio"), ThunderFilter, TEXT("In"));
	ConnectMetaSoundHandles(Builder, InThunderTrigger, ThunderEnv, TEXT("Trigger"));
	ConnectMetaSoundNodes(Builder, ThunderFilter, TEXT("Out"), ThunderMul, TEXT("PrimaryOperand"));
	ConnectMetaSoundNodes(Builder, ThunderEnv, TEXT("Out Envelope"), ThunderMul, TEXT("AdditionalOperands"));

	// Mix 3 branches -> Shelter Biquad LPF v2 -> AmbientVolumeMultiplier -> Mono Out
	const FMetaSoundNodeHandle Mixer = AddNodeChecked(MixerMono3Class, 1, TEXT("Mixer"));
	const FMetaSoundNodeHandle ShelterFilter = AddNodeChecked(BiquadClass, 2, TEXT("ShelterFilter"));
	const FMetaSoundNodeHandle MasterMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("MasterMul"));

	SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 0"), 1.0f);
	SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 1"), 1.0f);
	SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 2"), 1.0f);
	SetMetaSoundFloatDefault(Builder, ShelterFilter, TEXT("Bandwidth"), 1.0f);
	SetMetaSoundFloatDefault(Builder, ShelterFilter, TEXT("Gain"), 0.0f);
	SetMetaSoundIntDefault(Builder, ShelterFilter, TEXT("Type"), 0); // Lowpass

	ConnectMetaSoundNodes(Builder, RainMul, TEXT("Out"), Mixer, TEXT("In 0"));
	ConnectMetaSoundNodes(Builder, WindMul, TEXT("Out"), Mixer, TEXT("In 1"));
	ConnectMetaSoundNodes(Builder, ThunderMul, TEXT("Out"), Mixer, TEXT("In 2"));
	ConnectMetaSoundNodes(Builder, Mixer, TEXT("Out"), ShelterFilter, TEXT("In"));
	ConnectMetaSoundHandles(Builder, InIndoorLPF, ShelterFilter, TEXT("Cutoff Frequency"));
	ConnectMetaSoundNodes(Builder, ShelterFilter, TEXT("Out"), MasterMul, TEXT("PrimaryOperand"));
	ConnectMetaSoundHandles(Builder, InAmbientVol, MasterMul, TEXT("AdditionalOperands"));

	EMetaSoundBuilderResult OutFindRes = EMetaSoundBuilderResult::Failed;
	const FMetaSoundBuilderNodeOutputHandle MasterOut = Builder->FindNodeOutputByName(MasterMul, TEXT("Out"), OutFindRes);
	if (OutFindRes == EMetaSoundBuilderResult::Succeeded)
	{
		EMetaSoundBuilderResult FinalConnRes = EMetaSoundBuilderResult::Failed;
		Builder->ConnectNodes(MasterOut, AudioOutInputs[0], FinalConnRes);
		if (FinalConnRes != EMetaSoundBuilderResult::Succeeded)
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to connect MetaSound output."));
			return false;
		}
	}
	else
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to find MasterMul Out pin."));
		return false;
	}

	// Build asset (commandlet-safe: prefer UMetaSoundEditorSubsystem when GEditor is initialized,
	// otherwise build directly into a newly created UPackage + UMetaSoundSource).
	UObject* BuiltObject = nullptr;
	UPackage* BuiltPackage = nullptr;

	if (GEditor)
	{
		if (UMetaSoundEditorSubsystem* MetaSoundEditor = GEditor->GetEditorSubsystem<UMetaSoundEditorSubsystem>())
		{
			EMetaSoundBuilderResult ExportResult = EMetaSoundBuilderResult::Failed;
			const TScriptInterface<IMetaSoundDocumentInterface> BuiltAsset = MetaSoundEditor->BuildToAsset(
				Builder, TEXT("JWeather"), AssetName, AudioMount, ExportResult, nullptr);
			if (ExportResult == EMetaSoundBuilderResult::Succeeded && BuiltAsset.GetObject())
			{
				BuiltObject = BuiltAsset.GetObject();
				BuiltPackage = BuiltObject->GetOutermost();
			}
		}
	}

	if (!BuiltObject)
	{
		BuiltPackage = CreatePackage(*PackageName);
		if (!BuiltPackage)
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create package '%s'."), *PackageName);
			return false;
		}

		UMetaSoundSource* Source = NewObject<UMetaSoundSource>(
			BuiltPackage, FName(*AssetName), RF_Public | RF_Standalone);
		if (!Source)
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to allocate UMetaSoundSource '%s'."), *AssetName);
			return false;
		}

		Builder->InitNodeLocations();
#if WITH_EDITOR
		Builder->SetAuthor(TEXT("JWeather"));
		EMetaSoundBuilderResult InjectResult = EMetaSoundBuilderResult::Failed;
		Builder->InjectInputTemplateNodes(true, InjectResult);
#endif

#if WITH_EDITORONLY_DATA
		FMetaSoundBuilderOptions BuilderOptions;
		BuilderOptions.Name = FName(*AssetName);
		BuilderOptions.bForceUniqueClassName = true;
		BuilderOptions.bAddToRegistry = true;
		BuilderOptions.ExistingMetaSound = Source;
		Builder->Build(BuilderOptions);
#endif

		Source->RebuildReferencedAssetClasses();
		BuiltObject = Source;
	}

	// Explicitly save because BuildToAsset only auto-saves when source control is enabled.
	return SaveAssetPackage(BuiltPackage, BuiltObject, PackageName);
}
