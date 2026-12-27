// Copyright JWeather. All Rights Reserved.

#include "JWeatherStarterContentCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Data/JWeatherFragment.h"
#include "Data/JWeatherPreset.h"
#include "Data/JWeatherTypes.h"
#include "Drivers/JWeatherTransitionGraphDriver.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureDefines.h"
#include "Engine/VolumeTexture.h"
#include "GameplayTagContainer.h"
#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageCore.h"
#include "Interfaces/IPluginManager.h"
#include "JWeatherLog.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAbs.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionCloudLayer.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCosine.h"
#include "Materials/MaterialExpressionCustom.h"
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
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionSkyAtmosphereLightIlluminance.h"
#include "Materials/MaterialExpressionSkyAtmosphereViewLuminance.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVolumetricAdvancedMaterialOutput.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "MetasoundBuilderBase.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundEditorSubsystem.h"
#include "MetasoundFrontendDocument.h"
#include "MetasoundFrontendLiteral.h"
#include "MetasoundSource.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/JWeatherSurfaceModule.h"
#include "Modules/ModuleManager.h"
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
	static FGuid MakeDeterministicGuid(const FString& Key)
	{
		uint8 Digest[16] = {};
		FMD5 Md5;
		const FTCHARToUTF8 Utf8(*Key);
		Md5.Update(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		Md5.Final(Digest);

		uint32 A = 0;
		uint32 B = 0;
		uint32 C = 0;
		uint32 D = 0;
		FMemory::Memcpy(&A, Digest + 0, sizeof(uint32));
		FMemory::Memcpy(&B, Digest + 4, sizeof(uint32));
		FMemory::Memcpy(&C, Digest + 8, sizeof(uint32));
		FMemory::Memcpy(&D, Digest + 12, sizeof(uint32));
		return FGuid(A, B, C, D);
	}

	template <typename T>
	static T* FindOrCreateAsset(UPackage* Package, const FName AssetName, const EObjectFlags Flags = RF_Public | RF_Standalone)
	{
		if (!Package)
		{
			return nullptr;
		}

		if (!Package->IsFullyLoaded())
		{
			Package->FullyLoad();
		}

		if (T* Existing = FindObject<T>(Package, *AssetName.ToString()))
		{
			Existing->SetFlags(Flags);
			return Existing;
		}

		return NewObject<T>(Package, AssetName, Flags);
	}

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
		Param.Id = MakeDeterministicGuid(FString::Printf(TEXT("JWeather.MPC.Scalar.%s"), *Name.ToString()));
		MPC->ScalarParameters.Add(Param);
	}

	static void AddVectorParam(UMaterialParameterCollection* MPC, const FName& Name, const FLinearColor& DefaultValue)
	{
		FCollectionVectorParameter Param;
		Param.ParameterName = Name;
		Param.DefaultValue = DefaultValue;
		Param.Id = MakeDeterministicGuid(FString::Printf(TEXT("JWeather.MPC.Vector.%s"), *Name.ToString()));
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

	struct FCustomPinArg
	{
		const TCHAR* Name;
		UMaterialExpression* Expr;
		int32 OutputIndex = 0;
	};

	static UMaterialExpressionCustom* AddCustomExpression(
		UMaterial* Material,
		const TCHAR* Desc,
		const ECustomMaterialOutputType OutputType,
		const TCHAR* Code,
		TConstArrayView<FCustomPinArg> NamedInputs,
		const int32 PosX,
		const int32 PosY,
		TConstArrayView<const TCHAR*> IncludePaths = {})
	{
		UMaterialExpressionCustom* Expr = AddMaterialExpression<UMaterialExpressionCustom>(Material, PosX, PosY);
		Expr->Description = Desc;
		Expr->OutputType = OutputType;
		Expr->Code = Code;
		Expr->IncludeFilePaths.Reset();
		for (const TCHAR* IncPath : IncludePaths)
		{
			if (IncPath && *IncPath)
			{
				Expr->IncludeFilePaths.Add(FString(IncPath));
			}
		}
		Expr->Inputs.Reset();
		for (const FCustomPinArg& Arg : NamedInputs)
		{
			FCustomInput CustomInput;
			CustomInput.InputName = FName(Arg.Name);
			if (Arg.Expr)
			{
				CustomInput.Input.Connect(Arg.OutputIndex, Arg.Expr);
			}
			Expr->Inputs.Add(CustomInput);
		}
#if WITH_EDITOR
		Expr->RebuildOutputs();
#endif
		return Expr;
	}

	static UMaterialExpressionScalarParameter* AddScalarParameter(
		UMaterial* Material,
		const FName& ParameterName,
		const float DefaultValue,
		const int32 PosX,
		const int32 PosY,
		const FName& GroupName = NAME_None)
	{
		UMaterialExpressionScalarParameter* Param = AddMaterialExpression<UMaterialExpressionScalarParameter>(Material, PosX, PosY);
		Param->ParameterName = ParameterName;
		Param->DefaultValue = DefaultValue;
		Param->Group = GroupName;
		Param->ExpressionGUID = MakeDeterministicGuid(
			FString::Printf(TEXT("JWeather.Mat.%s.ScalarParam.%s"), *Material->GetName(), *ParameterName.ToString()));
		return Param;
	}

	static UMaterialExpressionTextureObjectParameter* AddTextureObjectParameter(
		UMaterial* Material,
		const FName& ParameterName,
		UTexture2D* DefaultTexture,
		const int32 PosX,
		const int32 PosY,
		const FName& GroupName = NAME_None)
	{
		UMaterialExpressionTextureObjectParameter* Param = AddMaterialExpression<UMaterialExpressionTextureObjectParameter>(Material, PosX, PosY);
		Param->ParameterName = ParameterName;
		Param->Group = GroupName;
		Param->ExpressionGUID = MakeDeterministicGuid(
			FString::Printf(TEXT("JWeather.Mat.%s.TexObjParam.%s"), *Material->GetName(), *ParameterName.ToString()));
		Param->Texture = DefaultTexture;
		if (DefaultTexture)
		{
			Param->SamplerType = DefaultTexture->SRGB ? SAMPLERTYPE_Color : SAMPLERTYPE_LinearColor;
#if WITH_EDITOR
			Param->AutoSetSampleType();
#endif
		}
		return Param;
	}

	static UMaterialExpressionTextureObject* AddTextureObject(
		UMaterial* Material,
		UTexture2D* Texture,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionTextureObject* TexObj = AddMaterialExpression<UMaterialExpressionTextureObject>(Material, PosX, PosY);
		TexObj->Texture = Texture;
		if (Texture)
		{
			TexObj->SamplerType = Texture->SRGB ? SAMPLERTYPE_Color : SAMPLERTYPE_LinearColor;
#if WITH_EDITOR
			TexObj->AutoSetSampleType();
#endif
		}
		return TexObj;
	}

	static UMaterialExpressionTextureObject* AddVolumeTextureObject(
		UMaterial* Material,
		UVolumeTexture* Texture,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionTextureObject* TexObj = AddMaterialExpression<UMaterialExpressionTextureObject>(Material, PosX, PosY);
		TexObj->Texture = Texture;
		if (Texture)
		{
			TexObj->SamplerType = Texture->SRGB ? SAMPLERTYPE_Color : SAMPLERTYPE_LinearColor;
#if WITH_EDITOR
			TexObj->AutoSetSampleType();
#endif
		}
		return TexObj;
	}

	static UMaterialExpressionTextureSample* AddTextureSample(
		UMaterial* Material,
		UTexture2D* Texture,
		UMaterialExpression* UVExpr,
		const int32 UVOutputIndex,
		const int32 PosX,
		const int32 PosY)
	{
		UMaterialExpressionTextureSample* Sample = AddMaterialExpression<UMaterialExpressionTextureSample>(Material, PosX, PosY);
		Sample->Texture = Texture;
		Sample->SamplerSource = SSM_FromTextureAsset;
		if (Texture)
		{
			Sample->SamplerType = Texture->SRGB ? SAMPLERTYPE_Color : SAMPLERTYPE_LinearColor;
#if WITH_EDITOR
			Sample->AutoSetSampleType();
#endif
		}
		if (UVExpr)
		{
			Sample->Coordinates.Connect(UVOutputIndex, UVExpr);
		}
		return Sample;
	}

	static UMaterialExpressionTextureSampleParameter2D* AddTextureSampleParameter2D(
		UMaterial* Material,
		const FName& ParameterName,
		UTexture2D* DefaultTexture,
		UMaterialExpression* UVExpr,
		const int32 UVOutputIndex,
		const int32 PosX,
		const int32 PosY,
		const FName& GroupName = NAME_None)
	{
		UMaterialExpressionTextureSampleParameter2D* Sample =
			AddMaterialExpression<UMaterialExpressionTextureSampleParameter2D>(Material, PosX, PosY);
		Sample->ParameterName = ParameterName;
		Sample->ExpressionGUID = MakeDeterministicGuid(
			FString::Printf(TEXT("JWeather.Mat.%s.TexParam.%s"), *Material->GetName(), *ParameterName.ToString()));
		Sample->Group = GroupName;
		Sample->Texture = DefaultTexture;
		Sample->SamplerSource = SSM_FromTextureAsset;
		if (DefaultTexture)
		{
			Sample->SamplerType = DefaultTexture->SRGB ? SAMPLERTYPE_Color : SAMPLERTYPE_LinearColor;
#if WITH_EDITOR
			Sample->AutoSetSampleType();
#endif
		}
		if (UVExpr)
		{
			Sample->Coordinates.Connect(UVOutputIndex, UVExpr);
		}
		return Sample;
	}

	static constexpr const TCHAR* GSkyboxEquirectUVHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float SafeX = D.x + ((abs(D.x) + abs(D.y) < 1e-5) ? 1e-5 : 0.0);\n"
		"float U = frac(atan2(D.y, SafeX) / 6.2831853 + 0.5 + SkyboxRotRad / 6.2831853);\n"
		"float V = acos(clamp(D.z, -1.0, 1.0)) / 3.14159265;\n"
		"return float2(U, clamp(V, 0.002, 0.998));"
	);

	static constexpr const TCHAR* GMoonDiscUVHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float MLen = length(MoonDir);\n"
		"float3 M = (MLen > 1e-4) ? (MoonDir / MLen) : float3(0.0, 0.0, 1.0);\n"
		"float3 UpRef = (abs(M.z) > 0.95) ? float3(1.0, 0.0, 0.0) : float3(0.0, 0.0, 1.0);\n"
		"float3 RightRaw = cross(UpRef, M);\n"
		"float3 Right = RightRaw / max(length(RightRaw), 1e-5);\n"
		"float3 UpRaw = cross(M, Right);\n"
		"float3 Up = UpRaw / max(length(UpRaw), 1e-5);\n"
		"float MS = clamp(MoonSize, 0.2, 5.0);\n"
		"float DiscRad = 0.048 * MS;\n"
		"float Facing = dot(D, M);\n"
		"float2 LocalUV = float2(dot(D, Right), -dot(D, Up)) * (0.415 / DiscRad);\n"
		"float2 UV = saturate(0.5 + LocalUV);\n"
		"float InFront = step(0.5, Facing);\n"
		"return float3(UV.x, UV.y, InFront);"
	);

	static constexpr const TCHAR* GMoonShadeHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float MLen = length(MoonDir);\n"
		"float3 M = (MLen > 1e-4) ? (MoonDir / MLen) : float3(0.0, 0.0, 1.0);\n"
		"float MS = clamp(MoonSize, 0.2, 5.0);\n"
		"float Phase = saturate(MoonPhase);\n"
		"float PhaseVis = saturate((Phase - 0.02) * 25.0);\n"
		"float HorizonMask = saturate(D.z * 8.0 + 0.12);\n"
		"float2 P = (MoonUV.xy - 0.5) / 0.415;\n"
		"float R2 = dot(P, P);\n"
		"float R = sqrt(max(R2, 0.0));\n"
		"float EdgeSharp = clamp(28.0 * MS, 6.0, 90.0);\n"
		"float DiscMask = saturate((1.0 - R) * EdgeSharp) * MoonUV.z;\n"
		"float3 N = float3(P.x, -P.y, sqrt(saturate(1.0 - R2)));\n"
		"float PhaseAng = (1.0 - Phase) * 3.14159265;\n"
		"float3 L = float3(sin(PhaseAng), 0.0, cos(PhaseAng));\n"
		"float Lit = smoothstep(-0.04, 0.24, dot(N, L));\n"
		"float MoonDiscAlpha = DiscMask * Lit * PhaseVis * HorizonMask;\n"
		"float FullDiscOcc = DiscMask * HorizonMask;\n"
		"float3 CraterAlbedo = pow(max(MoonTex, 0.0001), 0.9) * 1.15;\n"
		"float Brightness = lerp(1.6, 3.2, saturate(NightFactor));\n"
		"float3 DiscRGB = CraterAlbedo * MoonColor * (MoonDiscAlpha * Brightness);\n"
		"float Ang = acos(clamp(dot(D, M), -1.0, 1.0));\n"
		"float ScaledAng = Ang / MS;\n"
		"float Halo = (exp(-ScaledAng * ScaledAng * 48.0) * 0.42 + exp(-ScaledAng * ScaledAng * 8.0) * 0.08) * PhaseVis * HorizonMask * lerp(0.25, 1.0, saturate(NightFactor));\n"
		"return float4(DiscRGB + MoonColor * Halo, FullDiscOcc);"
	);

	static constexpr const TCHAR* GProceduralStarryNightHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float Night = saturate(NightFactor);\n"
		"float StarVis = max(Night * 0.92, saturate(StarIntensity));\n"
		"float MWVis = max(Night, saturate(StarIntensity) * 0.85) * max(MilkyWayIntensity, 0.0);\n"
		"float Horizon = saturate(D.z * 5.0);\n"
		"if (Horizon <= 0.001 || (StarVis <= 0.001 && MWVis <= 0.001)) return float3(0.0, 0.0, 0.0);\n"
		"float3 GalNormal = normalize(float3(0.42, 0.78, 0.46));\n"
		"float GalLat = dot(D, GalNormal);\n"
		"float Band = exp(-abs(GalLat) * 5.2);\n"
		"float3 GalAxisRaw = cross(GalNormal, float3(0.0, 0.0, 1.0));\n"
		"float GalAxisLen = length(GalAxisRaw);\n"
		"float3 GalAxisA = (GalAxisLen > 1e-4) ? (GalAxisRaw / GalAxisLen) : float3(1.0, 0.0, 0.0);\n"
		"float3 GalAxisB = cross(GalNormal, GalAxisA);\n"
		"float CoreDot = saturate(dot(D, GalAxisB) * 0.65 + 0.35);\n"
		"float CoreBoost = 0.45 + 0.75 * CoreDot * CoreDot;\n"
		"float3 FP = D * 3.8;\n"
		"float FBM = 0.0;\n"
		"float Amp = 0.52;\n"
		"float3 Warp = float3(0.0, 0.0, 0.0);\n"
		"[unroll]\n"
		"for (int oi = 0; oi < 4; oi++)\n"
		"{\n"
		"    float3 Q = FP + Warp;\n"
		"    float N1 = sin(Q.x * 2.1 + sin(Q.y * 1.9 + Q.z * 1.4)) * cos(Q.z * 2.3 + sin(Q.x * 1.7 - Q.y * 1.5));\n"
		"    float N2 = sin(Q.y * 2.7 - Q.x * 1.6 + cos(Q.z * 2.2)) * 0.5 + 0.5;\n"
		"    float OctVal = saturate(N1 * 0.38 + 0.5) * 0.62 + N2 * 0.38;\n"
		"    FBM += OctVal * Amp;\n"
		"    Warp = float3(OctVal * 1.35, -OctVal * 1.15, OctVal * 0.95);\n"
		"    FP = FP * 2.07 + float3(1.7, -2.3, 3.1);\n"
		"    Amp *= 0.50;\n"
		"}\n"
		"float DustWarp = (FBM - 0.5) * 0.14;\n"
		"float DustBand = exp(-abs(GalLat + DustWarp * 0.7) * 18.0);\n"
		"float DustMask = saturate(1.0 - DustBand * saturate(FBM * 1.45 - 0.28) * 0.88);\n"
		"float3 NebOuter = float3(0.08, 0.19, 0.50);\n"
		"float3 NebViolet = float3(0.34, 0.25, 0.72);\n"
		"float3 NebCore = float3(0.92, 0.78, 0.66);\n"
		"float NebMask = smoothstep(0.28, 0.82, FBM);\n"
		"float3 MWColor = lerp(NebOuter, NebViolet, smoothstep(0.32, 0.74, FBM));\n"
		"MWColor = lerp(MWColor, NebCore, smoothstep(0.58, 0.95, FBM) * Band * CoreBoost);\n"
		"float3 MilkyWay = MWColor * (Band * (0.28 + 1.15 * NebMask) * CoreBoost * DustMask * MWVis * 0.85);\n"
		"MilkyWay += float3(0.22, 0.30, 0.58) * (Band * Band * DustMask * MWVis * 0.18);\n"
		"float3 Stars = float3(0.0, 0.0, 0.0);\n"
		"[unroll]\n"
		"for (int si = 0; si < 3; si++)\n"
		"{\n"
		"    float Scale = (si == 0) ? 95.0 : ((si == 1) ? 190.0 : 360.0);\n"
		"    float JitterHalf = (si == 0) ? 0.30 : ((si == 1) ? 0.28 : 0.22);\n"
		"    float Radius = (si == 0) ? 0.16 : ((si == 1) ? 0.18 : 0.24);\n"
		"    float Thresh = (si == 0) ? 0.94 : ((si == 1) ? 0.94 : 0.95);\n"
		"    float LayerGain = (si == 0) ? 3.2 : ((si == 1) ? 1.45 : 0.58);\n"
		"    float TwinkleAmt = (si == 0) ? 0.35 : ((si == 1) ? 0.25 : 0.14);\n"
		"    float SeedOff = (si == 0) ? 0.0 : ((si == 1) ? 17.3 : 41.9);\n"
		"    float3 P = D * Scale;\n"
		"    float3 Cell = floor(P) + SeedOff;\n"
		"    float3 Local = frac(P);\n"
		"    float3 H3 = frac(Cell * float3(0.1031, 0.1030, 0.0973));\n"
		"    H3 += dot(H3, H3.yxz + 33.33);\n"
		"    float H0 = frac((H3.x + H3.y) * H3.z);\n"
		"    float H1 = frac((H3.x + H3.z) * H3.y);\n"
		"    float H2 = frac((H3.y + H3.z) * H3.x);\n"
		"    float3 StarCenter = 0.5 + (float3(H0, H1, H2) - 0.5) * (JitterHalf * 2.0);\n"
		"    float Dist = length(Local - StarCenter);\n"
		"    float CoreT = saturate(1.0 - Dist / max(Radius, 1e-4));\n"
		"    float Shape = CoreT * CoreT * CoreT + CoreT * CoreT * 0.25;\n"
		"    float Present = step(Thresh, H0);\n"
		"    float Mag = (si == 0) ? pow(max(H2, 1e-4), 1.3) : pow(max(H2, 1e-4), 1.8);\n"
		"    float Twinkle = (1.0 - TwinkleAmt) + TwinkleAmt * sin(Time * (1.2 + H2 * 3.8) + H0 * 62.831853);\n"
		"    float3 CoolCol = float3(0.70, 0.84, 1.0);\n"
		"    float3 WhiteCol = float3(0.97, 0.98, 1.0);\n"
		"    float3 WarmCol = float3(1.0, 0.84, 0.60);\n"
		"    float3 SpecCol = (H1 < 0.5) ? lerp(CoolCol, WhiteCol, H1 * 2.0) : lerp(WhiteCol, WarmCol, (H1 - 0.5) * 2.0);\n"
		"    float BandBoost = 1.0 + Band * ((si == 2) ? 0.95 : 0.45);\n"
		"    Stars += SpecCol * (Present * Shape * (0.35 + 0.65 * Mag) * Twinkle * LayerGain * BandBoost * StarVis);\n"
		"}\n"
		"float MeteorPeriod = 7.0;\n"
		"float MeteorIdx = floor(Time / MeteorPeriod);\n"
		"float MeteorT = frac(Time / MeteorPeriod);\n"
		"float ActiveDur = 0.18;\n"
		"float3 MeteorCol = float3(0.0, 0.0, 0.0);\n"
		"if (MeteorT < ActiveDur)\n"
		"{\n"
		"    float Phase = MeteorT / ActiveDur;\n"
		"    float MH0 = frac(sin(MeteorIdx * 127.1 + 31.7) * 43758.5453);\n"
		"    float MH1 = frac(sin(MeteorIdx * 269.5 + 18.3) * 43758.5453);\n"
		"    float MH2 = frac(sin(MeteorIdx * 419.2 + 53.9) * 43758.5453);\n"
		"    float Az = MH0 * 6.2831853;\n"
		"    float El = 0.38 + MH1 * 0.42;\n"
		"    float CosEl = cos(El);\n"
		"    float3 StartPos = float3(cos(Az) * CosEl, sin(Az) * CosEl, sin(El));\n"
		"    float AzDir = Az + 0.55 + (MH2 - 0.5) * 0.7;\n"
		"    float EndEl = El - 0.22;\n"
		"    float3 EndRaw = float3(cos(AzDir) * cos(EndEl), sin(AzDir) * cos(EndEl), max(sin(EndEl), 0.12));\n"
		"    float EndLen = length(EndRaw);\n"
		"    float3 EndPos = (EndLen > 1e-4) ? (EndRaw / EndLen) : StartPos;\n"
		"    float3 HeadRaw = lerp(StartPos, EndPos, Phase);\n"
		"    float HeadLen = length(HeadRaw);\n"
		"    float3 HeadDir = (HeadLen > 1e-4) ? (HeadRaw / HeadLen) : StartPos;\n"
		"    float3 SegDiff = EndPos - StartPos;\n"
		"    float SegLen = length(SegDiff);\n"
		"    float3 SegDir = (SegLen > 1e-4) ? (SegDiff / SegLen) : float3(1.0, 0.0, 0.0);\n"
		"    float TrailLen = 0.24;\n"
		"    float3 Rel = D - HeadDir;\n"
		"    float Along = dot(Rel, -SegDir);\n"
		"    float3 Perp = Rel - (-SegDir) * Along;\n"
		"    float PerpDist = length(Perp);\n"
		"    float TrailMask = saturate(1.0 - Along / TrailLen) * step(0.0, Along) * step(Along, TrailLen);\n"
		"    float Width = lerp(0.0045, 0.0012, saturate(Along / TrailLen));\n"
		"    float Streak = exp(-(PerpDist * PerpDist) / max(Width * Width, 1e-7)) * TrailMask;\n"
		"    float HeadGlow = exp(-dot(Rel, Rel) / 0.00008) * 1.6;\n"
		"    float LifeFade = sin(Phase * 3.14159265);\n"
		"    float3 MCol = lerp(float3(0.55, 0.78, 1.0), float3(1.0, 0.96, 0.88), saturate(1.0 - Along / TrailLen));\n"
		"    MeteorCol = MCol * ((Streak * 1.8 + HeadGlow) * LifeFade * StarVis * 1.9);\n"
		"}\n"
		"return (MilkyWay + Stars + MeteorCol) * Horizon;"
	);

	static constexpr const TCHAR* GDoubleRainbowHLSL = TEXT(
		"float Str = saturate(Intensity);\n"
		"if (Str <= 0.001) return float3(0.0, 0.0, 0.0);\n"
		"float3 D = normalize(Ray);\n"
		"float SLen = length(SunDir);\n"
		"float3 S = (SLen > 1e-4) ? (SunDir / SLen) : float3(0.0, 0.5, 0.866);\n"
		"float CosA = clamp(dot(D, -S), -1.0, 1.0);\n"
		"float Deg = acos(CosA) * 57.2957795;\n"
		"float T1 = (Deg - 39.4) / 5.2;\n"
		"float E1 = (Deg - 42.0) / 1.85;\n"
		"float Mask1 = exp(-E1 * E1) * step(0.0, T1) * step(T1, 1.0);\n"
		"float3 Spec1 = float3(\n"
		"    smoothstep(0.35, 0.78, T1) + 0.25 * (1.0 - smoothstep(0.0, 0.22, T1)),\n"
		"    sin(saturate(T1) * 3.14159265),\n"
		"    1.0 - smoothstep(0.18, 0.62, T1));\n"
		"float T2 = 1.0 - (Deg - 47.8) / 6.4;\n"
		"float E2 = (Deg - 51.0) / 2.35;\n"
		"float Mask2 = exp(-E2 * E2) * 0.40 * step(0.0, T2) * step(T2, 1.0);\n"
		"float3 Spec2 = float3(\n"
		"    smoothstep(0.35, 0.78, T2) + 0.25 * (1.0 - smoothstep(0.0, 0.22, T2)),\n"
		"    sin(saturate(T2) * 3.14159265),\n"
		"    1.0 - smoothstep(0.18, 0.62, T2));\n"
		"float Horizon = saturate(D.z * 6.0);\n"
		"float SunVis = saturate(S.z * 4.0 + 0.35);\n"
		"return (Spec1 * Mask1 + Spec2 * Mask2) * (Str * Horizon * SunVis * 1.15);"
	);

	static constexpr const TCHAR* GBackdropCloudsShadeHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float SLen = length(SunDir);\n"
		"float3 S = (SLen > 1e-4) ? (SunDir / SLen) : float3(0.0, 0.5, 0.866);\n"
		"float MLen = length(MoonDir);\n"
		"float3 M = (MLen > 1e-4) ? (MoonDir / MLen) : float3(0.0, 0.0, 1.0);\n"
		"float Night = saturate(NightFactor);\n"
		"float3 KeyBlend = lerp(S, M, Night);\n"
		"float KeyLen = length(KeyBlend);\n"
		"float3 KeyDir = (KeyLen > 1e-4) ? (KeyBlend / KeyLen) : ((Night > 0.5) ? M : S);\n"
		"float KeyDot = saturate(dot(D, KeyDir));\n"
		"float Horizon = saturate(D.z * 5.0);\n"
		"float Storminess = saturate(CloudLightAttenuation);\n"
		"float StormCurve = smoothstep(0.05, 1.0, Storminess);\n"
		"float Seed = clamp(CloudVariationSeed, 0.0, 100.0);\n"
		"float RotAngle = Seed * 1.73205;\n"
		"float CR = cos(RotAngle);\n"
		"float SR = sin(RotAngle);\n"
		"float SeedScale = lerp(0.85, 1.18, frac(Seed * 0.4173));\n"
		"float InvScale = SeedScale / max(CloudScale, 0.25);\n"
		"float WarpAmt = saturate(CloudShapeWarp);\n"
		"float2 BaseP = D.xy / max(D.z, 0.14);\n"
		"float2 RotBase = float2(BaseP.x * CR - BaseP.y * SR, BaseP.x * SR + BaseP.y * CR);\n"
		"float2 WP = RotBase * (0.42 * InvScale) + float2(CloudDrift * 0.0022, -CloudDrift * 0.0014) + frac(Seed * float2(0.191, 0.353));\n"
		"float2 WarpVec = float2(0.0, 0.0);\n"
		"float WAmp = 0.52;\n"
		"[unroll]\n"
		"for (int wi = 0; wi < 3; wi++)\n"
		"{\n"
		"    float2 WQ = WP + WarpVec * 0.45;\n"
		"    float WNx = sin(WQ.x * 2.13 + sin(WQ.y * 1.87 + 0.6)) * cos(WQ.y * 2.29 - WQ.x * 1.41);\n"
		"    float WNy = cos(WQ.y * 2.07 + sin(WQ.x * 1.93 - 0.9)) * sin(WQ.x * 2.31 + WQ.y * 1.53);\n"
		"    WarpVec += float2(WNx, WNy) * WAmp;\n"
		"    WP = float2(WP.x * 1.62 - WP.y * 1.24, WP.x * 1.24 + WP.y * 1.62) + float2(1.73, -2.41);\n"
		"    WAmp *= 0.50;\n"
		"}\n"
		"float2 DomainWarp = WarpVec * (WarpAmt * 0.28);\n"
		"float2 TowP = (D.xy * 0.92) / max(D.z + 0.08 * (1.0 - saturate(D.z)), 0.16);\n"
		"float2 RotTow = float2(TowP.x * CR - TowP.y * SR, TowP.x * SR + TowP.y * CR);\n"
		"float2 MackP = D.xy / max(D.z, 0.15);\n"
		"float2 RotMack = float2(MackP.x * CR - MackP.y * SR, MackP.x * SR + MackP.y * CR);\n"
		"float2 StratP = D.xy / max(D.z, 0.12);\n"
		"float2 RotStrat = float2(StratP.x * CR - StratP.y * SR, StratP.x * SR + StratP.y * CR);\n"
		"float2 AnvP = D.xy / max(D.z + 0.06 * (1.0 - saturate(D.z)), 0.16);\n"
		"float2 RotAnv = float2(AnvP.x * CR - AnvP.y * SR, AnvP.x * SR + AnvP.y * CR);\n"
		"float2 CumUV = RotBase * (0.28 * InvScale) + DomainWarp + float2(CloudDrift * 0.011, CloudDrift * 0.0042) + frac(Seed * float2(0.137, 0.293));\n"
		"float2 TowUV1 = RotTow * (0.15 * InvScale) + DomainWarp * 1.15 + float2(CloudDrift * 0.0075, CloudDrift * 0.0028) + float2(0.37, 0.61) + frac(Seed * float2(0.271, 0.193));\n"
		"float2 TowUV2 = float2(TowUV1.x * 1.66 - TowUV1.y * 1.27, TowUV1.x * 1.27 + TowUV1.y * 1.66) + float2(0.19, 0.47) - DomainWarp * 0.45;\n"
		"float2 MackUV = RotMack * (0.38 * InvScale) + DomainWarp * 0.85 + float2(CloudDrift * 0.0085, -CloudDrift * 0.0032) + float2(0.23, 0.71) + frac(Seed * float2(0.419, 0.163));\n"
		"float2 CirUV = float2(RotBase.x * 0.62, RotBase.y * 1.32) * (0.19 * InvScale) + DomainWarp * 0.90 + float2(CloudDrift * 0.0055, CloudDrift * 0.0018) + frac(Seed * float2(0.311, 0.487));\n"
		"float2 StratUV = RotStrat * (0.09 * InvScale) + DomainWarp * 0.75 + float2(CloudDrift * 0.0045, CloudDrift * 0.0016) + float2(0.51, 0.19) + frac(Seed * float2(0.523, 0.109));\n"
		"float2 AnvUV = RotAnv * (0.14 * InvScale) + DomainWarp * 0.72 + float2(CloudDrift * 0.0062, CloudDrift * 0.0022) + float2(0.17, 0.43) + frac(Seed * float2(0.613, 0.379));\n"
		"float2 LentUV = float2(RotBase.x * 0.72, RotBase.y * 1.15) * (0.20 * InvScale) + DomainWarp * 0.38 + float2(CloudDrift * 0.0048, -CloudDrift * 0.0015) + float2(0.63, 0.29) + frac(Seed * float2(0.733, 0.227));\n"
		"float CirVal = Texture2DSample(CirrusTex, CirrusTexSampler, CirUV).r;\n"
		"float LentVal = Texture2DSample(LenticularTex, LenticularTexSampler, LentUV).r;\n"
		"float MackVal = Texture2DSample(CirrusTex, CirrusTexSampler, MackUV).r;\n"
		"float StratVal = Texture2DSample(CumulusTex, CumulusTexSampler, StratUV).r;\n"
		"float TowOct1 = Texture2DSample(CumulusTex, CumulusTexSampler, TowUV1).r;\n"
		"float TowOct2 = Texture2DSample(CumulusTex, CumulusTexSampler, TowUV2).r;\n"
		"float TowVal = saturate(TowOct1 * 0.70 + TowOct2 * 0.42 - 0.04);\n"
		"float AnvVal = Texture2DSample(AnvilTex, AnvilTexSampler, AnvUV).r;\n"
		"float CumVal = Texture2DSample(CumulusTex, CumulusTexSampler, CumUV).r;\n"
		"float EffCov = lerp(CloudCoverage, max(CloudCoverage, 0.92), StormCurve * 0.85);\n"
		"float CovGate = saturate(EffCov * 20.0);\n"
		"float Thresh = max(lerp(0.76, 0.14, EffCov), 0.12);\n"
		"float MackThresh = max(lerp(0.76, 0.14, max(EffCov, saturate(MackerelWeight) * 0.55)), 0.12);\n"
		"float EffStratusW = max(saturate(StratusWeight), StormCurve * 0.88);\n"
		"float EffAnvilW = saturate(AnvilStormWeight + StormCurve * 0.35);\n"
		"float EffAnvilCov = max(EffCov, EffAnvilW * 0.65);\n"
		"float AnvilThresh = max(lerp(0.74, 0.14, EffAnvilCov), 0.12);\n"
		"float AnvilGate = saturate(EffAnvilCov * 10.0);\n"
		"float ContrastPow = lerp(1.0, 1.45, Storminess);\n"
		"float RimBoost = 1.0 + Storminess * 0.55;\n"
		"float SunsetFactor = saturate(1.0 - abs(S.z - 0.12) * 3.8) * saturate(S.z * 5.0 + 0.4);\n"
		"float3 DayLit = lerp(float3(0.97, 0.98, 1.0), float3(1.0, 0.72, 0.48), SunsetFactor) * CloudTint;\n"
		"float3 DayShadow = lerp(float3(0.30, 0.36, 0.48), float3(0.36, 0.24, 0.38), SunsetFactor) * CloudTint;\n"
		"float3 NightLit = float3(0.42, 0.52, 0.76) * saturate(NightCloudVis) * CloudTint;\n"
		"float3 NightShadow = float3(0.08, 0.11, 0.22) * saturate(NightCloudVis);\n"
		"float3 LitCol = lerp(DayLit, NightLit, Night);\n"
		"float3 ShadowCol = lerp(DayShadow, NightShadow, Night);\n"
		"float3 StormTintMix = lerp(float3(1.0, 1.0, 1.0), CloudTint, 0.40);\n"
		"float3 StormLit = lerp(float3(0.46, 0.52, 0.62) * StormTintMix, float3(0.20, 0.25, 0.38) * max(saturate(NightCloudVis), 0.25), Night);\n"
		"float3 StormShadow = lerp(float3(0.08, 0.10, 0.16), float3(0.03, 0.04, 0.09) * max(saturate(NightCloudVis), 0.25), Night);\n"
		"LitCol = lerp(LitCol, StormLit, Storminess * 0.55);\n"
		"ShadowCol = lerp(ShadowCol, StormShadow, Storminess * 0.78);\n"
		"float3 RimCol = lerp(lerp(float3(1.0, 0.95, 0.85), float3(1.0, 0.70, 0.44), SunsetFactor), float3(0.68, 0.80, 1.0) * saturate(NightCloudVis), Night);\n"
		"float SunFwd = pow(max(KeyDot, 0.0001), 7.0);\n"
		"float3 Premul = float3(0.0, 0.0, 0.0);\n"
		"float OutA = 0.0;\n"
		"float CirA = smoothstep(0.14, 0.80, CirVal) * saturate(CirrusCoverage) * Horizon * 0.72;\n"
		"float CirShade = pow(max(saturate(CirVal * 1.4 - 0.15 + KeyDot * 0.45), 0.0001), ContrastPow);\n"
		"float3 CirRGB = lerp(ShadowCol, LitCol, lerp(0.55, 1.0, CirShade)) + RimCol * (SunFwd * 0.38 * RimBoost);\n"
		"Premul = CirRGB * CirA + Premul * (1.0 - CirA);\n"
		"OutA = CirA + OutA * (1.0 - CirA);\n"
		"float LentA = smoothstep(0.14, 0.76, LentVal) * saturate(LenticularWeight) * Horizon * 0.82;\n"
		"float LentShade = pow(max(saturate(LentVal * 1.38 - 0.08 + KeyDot * 0.42), 0.0001), ContrastPow);\n"
		"float LentEdge = saturate(1.0 - abs(LentVal - 0.42) * 3.2);\n"
		"float3 LentRGB = lerp(ShadowCol * 0.92, LitCol * 1.04, lerp(0.38, 1.0, LentShade)) + RimCol * (SunFwd * (0.35 + 0.42 * LentEdge) * RimBoost);\n"
		"Premul = LentRGB * LentA + Premul * (1.0 - LentA);\n"
		"OutA = LentA + OutA * (1.0 - LentA);\n"
		"float MackA = smoothstep(MackThresh - 0.22, MackThresh + 0.22, MackVal) * saturate(MackerelWeight) * Horizon * 0.78;\n"
		"float MackShade = pow(max(saturate(MackVal * 1.4 - 0.15 + KeyDot * 0.45), 0.0001), ContrastPow);\n"
		"float3 MackRGB = lerp(ShadowCol, LitCol, lerp(0.28, 1.0, MackShade)) + RimCol * (SunFwd * 0.45 * RimBoost);\n"
		"Premul = MackRGB * MackA + Premul * (1.0 - MackA);\n"
		"OutA = MackA + OutA * (1.0 - MackA);\n"
		"float StratA = smoothstep(Thresh - 0.28, Thresh + 0.30, StratVal) * EffStratusW * Horizon * 0.92 * CovGate;\n"
		"float StratShade = pow(max(saturate(StratVal * 1.4 - 0.15 + KeyDot * 0.45), 0.0001), ContrastPow);\n"
		"float3 StratRGB = lerp(ShadowCol * 0.82, LitCol * 0.90, StratShade) + RimCol * (SunFwd * 0.25 * RimBoost);\n"
		"Premul = StratRGB * StratA + Premul * (1.0 - StratA);\n"
		"OutA = StratA + OutA * (1.0 - StratA);\n"
		"float TowA = smoothstep(Thresh - 0.18, Thresh + 0.18, TowVal) * saturate(ToweringWeight) * Horizon * CovGate;\n"
		"float TowShade = pow(max(saturate(TowVal * 1.55 - 0.28 + KeyDot * 0.45), 0.0001), ContrastPow);\n"
		"float TowEdge = saturate(1.0 - abs(TowVal - Thresh) * 4.0);\n"
		"float3 TowRGB = lerp(ShadowCol * 0.76, LitCol * 1.05, TowShade) + RimCol * (SunFwd * (0.35 + 0.55 * TowEdge) * RimBoost);\n"
		"Premul = TowRGB * TowA + Premul * (1.0 - TowA);\n"
		"OutA = TowA + OutA * (1.0 - TowA);\n"
		"float AnvA = smoothstep(AnvilThresh - 0.16, AnvilThresh + 0.16, AnvVal) * EffAnvilW * Horizon * AnvilGate;\n"
		"float AnvShade = pow(max(saturate(AnvVal * 1.65 - 0.32 + KeyDot * 0.42), 0.0001), lerp(1.15, 1.55, Storminess));\n"
		"float AnvEdge = saturate(1.0 - abs(AnvVal - AnvilThresh) * 4.2);\n"
		"float3 AnvRGB = lerp(ShadowCol * lerp(0.72, 0.48, Storminess), LitCol * 1.08, AnvShade) + RimCol * (SunFwd * (0.45 + 0.70 * AnvEdge) * RimBoost);\n"
		"Premul = AnvRGB * AnvA + Premul * (1.0 - AnvA);\n"
		"OutA = AnvA + OutA * (1.0 - AnvA);\n"
		"float CumA = smoothstep(Thresh - 0.17, Thresh + 0.17, CumVal) * saturate(CumulusWeight) * Horizon * CovGate;\n"
		"float CumShade = pow(max(saturate(CumVal * 1.4 - 0.15 + KeyDot * 0.45), 0.0001), ContrastPow);\n"
		"float CumEdge = saturate(1.0 - abs(CumVal - Thresh) * 4.0);\n"
		"float3 CumRGB = lerp(ShadowCol, LitCol, CumShade) + RimCol * (SunFwd * (0.35 + 0.50 * CumEdge) * RimBoost);\n"
		"Premul = CumRGB * CumA + Premul * (1.0 - CumA);\n"
		"OutA = CumA + OutA * (1.0 - CumA);\n"
		"float3 FinalRGB = (OutA > 1e-4) ? (Premul / OutA) : float3(0.0, 0.0, 0.0);\n"
		"return float4(FinalRGB, saturate(OutA));"
	);
#endif // WITH_EDITORONLY_DATA

	static constexpr const TCHAR* GVolumetricCloudConservativeHLSL = TEXT(
		"float Op = saturate(VolumetricOpacity);\n"
		"if (Op <= 0.01) return float3(0.0, 0.0, 0.0);\n"
		"float h = saturate(NormAlt);\n"
		"if (h < 0.005 || h > 0.995) return float3(0.0, 0.0, 0.0);\n"
		"float Storm = saturate(CloudLightAtten);\n"
		"float StormCurve = smoothstep(0.05, 1.0, Storm);\n"
		"float EffCov = lerp(saturate(CloudCoverage), max(saturate(CloudCoverage), 0.88), StormCurve * 0.82);\n"
		"float MaxCov = max(max(EffCov, saturate(CirrusCoverage)), max(saturate(LenticularWeight), saturate(AnvilStormWeight + StormCurve * 0.35)));\n"
		"if (MaxCov <= 0.01) return float3(0.0, 0.0, 0.0);\n"
		"return float3(saturate(MaxCov + 0.35), 1.0, 0.0);"
	);

	static constexpr const TCHAR* GVolumetricCloudsHLSL = TEXT(
		"Extinction = float3(0.0, 0.0, 0.0);\n"
		"Emissive = float3(0.0, 0.0, 0.0);\n"
		"float Op = saturate(VolumetricOpacity);\n"
		"float h = saturate(NormAlt);\n"
		"if (Op <= 0.005 || h <= 0.002 || h >= 0.998) return float3(1.0, 1.0, 1.0);\n"
		"float Storm = saturate(CloudLightAtten);\n"
		"float StormCurve = smoothstep(0.05, 1.0, Storm);\n"
		"float EffCov = lerp(saturate(CloudCoverage), max(saturate(CloudCoverage), 0.88), StormCurve * 0.82);\n"
		"float wCum = saturate(CumulusWeight);\n"
		"float wTow = saturate(ToweringWeight);\n"
		"float wAnv = saturate(AnvilStormWeight + StormCurve * 0.35);\n"
		"float wMack = saturate(MackerelWeight);\n"
		"float wCir = saturate(CirrusCoverage);\n"
		"float wLent = saturate(LenticularWeight);\n"
		"float wStr = max(saturate(StratusWeight), StormCurve * 0.85);\n"
		"float maxCov = max(max(EffCov, wCir), max(wLent, wAnv));\n"
		"if (maxCov <= 0.005) return float3(1.0, 1.0, 1.0);\n"
		"if (wCum + wTow + wAnv + wMack + wCir + wLent + wStr < 0.01) { wCum = 1.0; }\n"
		"float2 wRaw = WindDir.xy;\n"
		"float wLen = length(wRaw);\n"
		"float2 wDir = (wLen > 1e-4) ? (wRaw / wLen) : float2(1.0, 0.0);\n"
		"float2 wPerp = float2(-wDir.y, wDir.x);\n"
		"float Seed = clamp(CloudSeed, 0.0, 100.0);\n"
		"float Ang = Seed * 1.73205;\n"
		"float CR = cos(Ang);\n"
		"float SR = sin(Ang);\n"
		"float3 SeedOff = frac(float3(Seed * 0.137, Seed * 0.293, Seed * 0.419));\n"
		"float InvScale = lerp(0.86, 1.16, frac(Seed * 0.371)) / clamp(CloudScale, 0.25, 4.0);\n"
		"float3 pKm = WorldPos * 0.00001;\n"
		"float2 pRot = float2(pKm.x * CR - pKm.y * SR, pKm.x * SR + pKm.y * CR) * InvScale;\n"
		"float3 pBase = float3(pRot, pKm.z * InvScale) + float3(wDir * (WindDrift * 0.35), 0.0) + SeedOff * 12.0;\n"
		"float3 warpSample = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, pBase * 0.035, 0).rgb - 0.5;\n"
		"float warpAmt = saturate(CloudShapeWarp) * 3.2;\n"
		"float3 p = pBase + float3(warpSample.xy * warpAmt, warpSample.z * warpAmt * 0.22);\n"
		"float pAlong = dot(p.xy, wDir);\n"
		"float pAcross = dot(p.xy, wPerp);\n"
		"float dCum = 0.0;\n"
		"if (wCum > 0.01)\n"
		"{\n"
		"    float hCum = smoothstep(0.05, 0.14, h) * (1.0 - smoothstep(0.38, 0.65, h));\n"
		"    if (hCum > 0.001)\n"
		"    {\n"
		"        float4 sCum = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, p * 0.085, 0);\n"
		"        float fbmCum = sCum.r * 0.62 + dot(sCum.gba, float3(0.55, 0.30, 0.15)) * 0.38;\n"
		"        dCum = fbmCum * hCum;\n"
		"    }\n"
		"}\n"
		"float dTow = 0.0;\n"
		"if (wTow > 0.01)\n"
		"{\n"
		"    float hTow = smoothstep(0.05, 0.13, h) * (1.0 - smoothstep(0.76, 0.96, h));\n"
		"    if (hTow > 0.001)\n"
		"    {\n"
		"        float4 sTow = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, float3(p.x, p.y, p.z * 0.45) * 0.068 + float3(0.31, 0.73, 0.19), 0);\n"
		"        float fbmTow = sTow.r * 0.58 + dot(sTow.gba, float3(0.50, 0.32, 0.18)) * 0.42;\n"
		"        dTow = fbmTow * hTow * 1.18;\n"
		"    }\n"
		"}\n"
		"float hAnvMask = smoothstep(0.66, 0.76, h) * (1.0 - smoothstep(0.89, 0.97, h));\n"
		"float dAnv = 0.0;\n"
		"if (wAnv > 0.01 && hAnvMask > 0.001)\n"
		"{\n"
		"    float4 sAnv = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, float3(p.x, p.y, p.z * 0.95) * 0.048 + float3(0.61, 0.17, 0.43), 0);\n"
		"    dAnv = (sAnv.r * 0.68 + sAnv.g * 0.32) * hAnvMask * 1.25;\n"
		"}\n"
		"float dMack = 0.0;\n"
		"if (wMack > 0.01)\n"
		"{\n"
		"    float hMack = smoothstep(0.42, 0.50, h) * (1.0 - smoothstep(0.62, 0.72, h));\n"
		"    if (hMack > 0.001)\n"
		"    {\n"
		"        float3 pMack = float3(pAlong * 0.85, pAcross * 1.65, p.z * 0.75) * 0.148 + float3(0.19, 0.53, 0.81);\n"
		"        float4 sMack = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, pMack, 0);\n"
		"        float ripple = 0.84 + 0.16 * sin(pAlong * 1.35 + sMack.g * 3.0);\n"
		"        dMack = (sMack.r * 0.52 + sMack.g * 0.48) * hMack * ripple * 1.10;\n"
		"    }\n"
		"}\n"
		"float hCirMask = smoothstep(0.75, 0.83, h) * (1.0 - smoothstep(0.92, 0.98, h));\n"
		"float dCir = 0.0;\n"
		"if (wCir > 0.01 && hCirMask > 0.001)\n"
		"{\n"
		"    float3 pCir = float3(pAlong * 0.55, pAcross * 3.0, p.z * 0.60) * 0.065 + float3(0.47, 0.29, 0.67);\n"
		"    float4 sCir = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, pCir, 0);\n"
		"    dCir = saturate(sCir.r * 0.75 + sCir.b * 0.35 - 0.12) * hCirMask * 0.95;\n"
		"}\n"
		"float hLentMask = smoothstep(0.47, 0.55, h) * (1.0 - smoothstep(0.75, 0.84, h));\n"
		"float dLent = 0.0;\n"
		"if (wLent > 0.01 && hLentMask > 0.001)\n"
		"{\n"
		"    float strata = 0.55 + 0.45 * sin((h - 0.48) * 34.0);\n"
		"    float3 pLent = float3(pAlong * 0.55, pAcross * 0.92, p.z * 2.2) * 0.085 + float3(0.73, 0.37, 0.13);\n"
		"    float4 sLent = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, pLent, 0);\n"
		"    dLent = (sLent.r * 0.82 + sLent.g * 0.18) * hLentMask * strata * 1.15;\n"
		"}\n"
		"float dStr = 0.0;\n"
		"if (wStr > 0.01)\n"
		"{\n"
		"    float hStr = smoothstep(0.06, 0.15, h) * (1.0 - smoothstep(0.28, 0.42, h));\n"
		"    if (hStr > 0.001)\n"
		"    {\n"
		"        float4 sStr = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, float3(p.x, p.y, p.z * 0.75) * 0.044 + float3(0.11, 0.83, 0.37), 0);\n"
		"        dStr = (sStr.r * 0.72 + sStr.g * 0.28) * hStr * 1.12;\n"
		"    }\n"
		"}\n"
		"float baseField = max(max(dCum * wCum, dTow * wTow), dStr * wStr);\n"
		"float midField = max(dMack * wMack, dLent * wLent);\n"
		"float highField = max(dAnv * wAnv, dCir * wCir);\n"
		"float shapeField = max(max(baseField, midField), highField);\n"
		"if (shapeField <= 0.005) return float3(1.0, 1.0, 1.0);\n"
		"float localBias = max(wCir * hCirMask * 0.24, max(wLent * hLentMask * 0.22, wAnv * hAnvMask * 0.28));\n"
		"float thresh = max(lerp(0.64, 0.16, EffCov) - localBias, 0.14);\n"
		"float baseDensity = saturate((shapeField - thresh) / max(1.0 - thresh, 0.05));\n"
		"if (baseDensity <= 0.001) return float3(1.0, 1.0, 1.0);\n"
		"float invSF = 1.0 / max(shapeField, 0.001);\n"
		"float lentShare = saturate(dLent * wLent * invSF);\n"
		"float cirShare = saturate(dCir * wCir * invSF);\n"
		"float d = baseDensity;\n"
		"if (ShadowDist <= 12000.0)\n"
		"{\n"
		"    float3 ero = Texture3DSampleLevel(ErosionTex, ErosionTexSampler, p * 0.36 + float3(0.0, 0.0, WindDrift * 0.08), 0).rgb;\n"
		"    float eroVal = dot(ero, float3(0.58, 0.28, 0.14));\n"
		"    float eroAmt = lerp(lerp(0.42, 0.10, lentShare), 0.22, cirShare);\n"
		"    float eroCut = eroVal * eroAmt * (1.0 - baseDensity * 0.55);\n"
		"    d = saturate((baseDensity - eroCut) / max(1.0 - eroCut, 0.15));\n"
		"}\n"
		"float Stylized = saturate(StylizedBlend);\n"
		"float crisp = Stylized * saturate(CloudEdgeCrispness);\n"
		"d = smoothstep(lerp(0.0, 0.16, crisp), lerp(1.0, 0.42, crisp), d);\n"
		"d = saturate(d * (1.0 + Storm * 0.75));\n"
		"float extScale = lerp(0.004, 0.038, saturate(CloudDensity)) * Op;\n"
		"float extScalar = d * extScale;\n"
		"Extinction = float3(extScalar, extScalar, extScalar);\n"
		"if (d <= 0.001 || ShadowDist > 0.5) return CloudTint;\n"
		"float SLen = length(SunDir);\n"
		"float3 S = (SLen > 1e-4) ? (SunDir / SLen) : float3(0.0, 0.5, 0.866);\n"
		"float MLen = length(MoonDir);\n"
		"float3 M = (MLen > 1e-4) ? (MoonDir / MLen) : float3(0.0, 0.0, 1.0);\n"
		"float Night = saturate(NightFactor);\n"
		"float3 KBlend = lerp(S, M, Night);\n"
		"float KLen = length(KBlend);\n"
		"float3 K = (KLen > 1e-4) ? (KBlend / KLen) : S;\n"
		"float3 VRaw = WorldPos - CamPos;\n"
		"float VLen = length(VRaw);\n"
		"float3 V = (VLen > 1e-4) ? (VRaw / VLen) : float3(0.0, 0.0, 1.0);\n"
		"float sLitTap = Texture3DSampleLevel(ShapeTex, ShapeTexSampler, (p + K * 0.55) * 0.085, 0).r;\n"
		"float sunLit = saturate((1.0 - sLitTap * 1.15) * 0.65 + h * 0.52);\n"
		"float vDotK = dot(V, K);\n"
		"float fwd = pow(max(saturate(vDotK), 0.0001), 5.0);\n"
		"float edgeThin = saturate(1.0 - d * 1.15);\n"
		"float rim = saturate(fwd * (0.35 + 0.85 * edgeThin) + edgeThin * saturate(vDotK * 0.5 + 0.5) * 0.28);\n"
		"float bands = max(2.0, floor(CelShadingBands + 0.5));\n"
		"float rawBand = saturate(sunLit * 0.85 + fwd * 0.25) * bands;\n"
		"float halfSoft = lerp(0.32, 0.05, saturate(CloudEdgeCrispness));\n"
		"float celT = saturate((floor(rawBand) + smoothstep(0.5 - halfSoft, 0.5 + halfSoft, frac(rawBand))) / bands);\n"
		"float moonLit = pow(max(saturate(MoonPhase), 0.0001), 1.35) * saturate(NightCloudVis);\n"
		"float3 realDayCol = lerp(CloudTint, float3(0.26, 0.30, 0.38), Storm * saturate(1.0 - h * 0.85) * 0.85);\n"
		"float3 realNightCol = CloudTint * float3(0.45, 0.56, 0.82) * moonLit;\n"
		"float3 realAlbedo = lerp(realDayCol, realNightCol, Night);\n"
		"float nightTone = lerp(1.0, max(moonLit, 0.14) * 0.65, Night);\n"
		"float3 animeLit = CloudLitColor * lerp(1.0, 0.58, Storm * 0.75) * nightTone;\n"
		"float3 animeShadow = CloudShadowColor * lerp(1.0, 0.42, Storm * 0.85) * nightTone;\n"
		"float3 animeCol = lerp(animeShadow, animeLit, celT);\n"
		"float3 finalAlbedo = saturate(lerp(realAlbedo, animeCol, Stylized));\n"
		"float sunAbove = smoothstep(-0.08, 0.12, S.z);\n"
		"float3 animeBounce = animeCol * (Stylized * lerp(0.55, 0.06, Night) * sunAbove * 0.72);\n"
		"float3 rimTint = lerp(lerp(CloudLitColor, float3(1.0, 0.94, 0.80), 0.35), MoonColor * moonLit, Night);\n"
		"float3 animeRim = rimTint * (Stylized * rim * max(RimLightStrength, 0.0) * lerp(1.0, 0.20, Night) * 0.85);\n"
		"float3 nightGlow = MoonColor * (Night * moonLit * 0.32 * lerp(0.55, 1.0, sunLit));\n"
		"float3 lightningGlow = LightningColor * (max(LightningFlash, 0.0) * d * 0.85);\n"
		"Emissive = (animeBounce + animeRim + nightGlow + lightningGlow) * extScalar;\n"
		"return finalAlbedo;"
	);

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

	UTexture2D* MilkyWayTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_MilkyWay"), TEXT("T_JWeather_MilkyWay.png"), TA_Wrap, TA_Clamp, true);
	UTexture2D* CumulusTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Clouds_Cumulus"), TEXT("T_JWeather_Clouds_Cumulus.png"), TA_Wrap, TA_Wrap, false);
	UTexture2D* CirrusTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Clouds_CirrusMackerel"), TEXT("T_JWeather_Clouds_CirrusMackerel.png"), TA_Wrap, TA_Wrap, false);
	UTexture2D* AnvilTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Clouds_AnvilStorm"), TEXT("T_JWeather_Clouds_AnvilStorm.png"), TA_Wrap, TA_Wrap, false);
	UTexture2D* LenticularTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Clouds_LenticularWisps"), TEXT("T_JWeather_Clouds_LenticularWisps.png"), TA_Wrap, TA_Wrap, false);
	UTexture2D* MoonTex = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_MoonSurface"), TEXT("T_JWeather_MoonSurface.png"), TA_Clamp, TA_Clamp, true);

	if (!MilkyWayTex || !CumulusTex || !CirrusTex || !AnvilTex || !LenticularTex || !MoonTex)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to import one or more sky/cloud/moon textures from Resources/SourceTextures/."));
		return 1;
	}

	UTexture2D* SkyboxAnimeDay = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Skybox_AnimeDay"), TEXT("T_JWeather_Skybox_AnimeDay.png"),
		TA_Wrap, TA_Clamp, true, TEXT("Resources/SourceSkyboxes"), TEXT("/Skyboxes/"));
	UTexture2D* SkyboxAnimeSunset = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Skybox_AnimeSunset"), TEXT("T_JWeather_Skybox_AnimeSunset.png"),
		TA_Wrap, TA_Clamp, true, TEXT("Resources/SourceSkyboxes"), TEXT("/Skyboxes/"));
	UTexture2D* SkyboxStarryCosmos = ImportTextureFromPNG(
		OutputMount, TEXT("T_JWeather_Skybox_StarryCosmos"), TEXT("T_JWeather_Skybox_StarryCosmos.png"),
		TA_Wrap, TA_Clamp, true, TEXT("Resources/SourceSkyboxes"), TEXT("/Skyboxes/"));

	if (!SkyboxAnimeDay || !SkyboxAnimeSunset || !SkyboxStarryCosmos)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to import one or more optional skybox textures from Resources/SourceSkyboxes/."));
		return 1;
	}

	UMaterial* SkyBackdropMat = CreateSkyBackdropMaterial(
		OutputMount, MPC, CumulusTex, CirrusTex, AnvilTex, LenticularTex, MoonTex, SkyboxAnimeDay);
	if (!SkyBackdropMat)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create M_JWeather_SkyBackdrop."));
		return 1;
	}

	UMaterial* AnimeSkyMat = CreateAnimeSkyMaterial(
		OutputMount, MPC, CumulusTex, CirrusTex, AnvilTex, LenticularTex, MoonTex, SkyboxAnimeDay);
	if (!AnimeSkyMat)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create M_JWeather_AnimeSky."));
		return 1;
	}

	UMaterial* VolumetricCloudsMat = CreateVolumetricCloudsMaterial(OutputMount, MPC);
	if (!VolumetricCloudsMat)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to create M_JWeather_VolumetricClouds."));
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
		Atmos.LightShaftBloomScale = 0.35f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.18f;
		Cloud.Density = 0.35f;
		Cloud.AltitudeKm = 2.5f;
		Cloud.LayerHeightKm = 3.5f;
		Cloud.WindDriftSpeed = 0.8f;
		Cloud.LightAttenuation = 0.05f;
		Cloud.CloudTint = FLinearColor::White;
		Cloud.CloudType = EJWeatherCloudType::Cumulus;
		Cloud.CirrusCoverage = 0.30f;
		Cloud.CumulusWeight = 0.80f;
		Cloud.ToweringWeight = 0.0f;
		Cloud.MackerelWeight = 0.0f;
		Cloud.StratusWeight = 0.0f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.15f;
		Cloud.CloudShapeWarp = 0.35f;
		Cloud.CloudVariationSeed = 3.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Cloud.CloudType = EJWeatherCloudType::StratusOvercast;
		Cloud.CirrusCoverage = 0.10f;
		Cloud.CumulusWeight = 0.40f;
		Cloud.ToweringWeight = 0.0f;
		Cloud.MackerelWeight = 0.30f;
		Cloud.StratusWeight = 0.85f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Cloud.CloudType = EJWeatherCloudType::StratusOvercast;
		Cloud.CirrusCoverage = 0.0f;
		Cloud.CumulusWeight = 0.35f;
		Cloud.ToweringWeight = 0.65f;
		Cloud.MackerelWeight = 0.10f;
		Cloud.StratusWeight = 0.70f;
		Cloud.AnvilStormWeight = 0.35f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Cloud.LightAttenuation = 0.85f;
		Cloud.CloudTint = FLinearColor(0.18f, 0.21f, 0.28f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
		Cloud.CirrusCoverage = 0.0f;
		Cloud.CumulusWeight = 0.40f;
		Cloud.ToweringWeight = 0.95f;
		Cloud.MackerelWeight = 0.0f;
		Cloud.StratusWeight = 0.45f;
		Cloud.AnvilStormWeight = 0.90f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.CloudShapeWarp = 0.55f;
		Cloud.CloudVariationSeed = 17.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Cloud.CloudType = EJWeatherCloudType::StratusOvercast;
		Cloud.CirrusCoverage = 0.10f;
		Cloud.CumulusWeight = 0.50f;
		Cloud.ToweringWeight = 0.10f;
		Cloud.MackerelWeight = 0.20f;
		Cloud.StratusWeight = 0.85f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Cloud.Coverage = 0.58f;
		Cloud.Density = 0.50f;
		Cloud.AltitudeKm = 1.6f;
		Cloud.LayerHeightKm = 3.0f;
		Cloud.WindDriftSpeed = 0.5f;
		Cloud.LightAttenuation = 0.35f;
		Cloud.CloudTint = FLinearColor(0.85f, 0.86f, 0.88f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::StratusOvercast;
		Cloud.CirrusCoverage = 0.15f;
		Cloud.CumulusWeight = 0.15f;
		Cloud.ToweringWeight = 0.0f;
		Cloud.MackerelWeight = 0.20f;
		Cloud.StratusWeight = 0.72f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Atmos.LightShaftBloomScale = 0.75f;
		Atmos.SunSize = 1.35f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.52f;
		Cloud.Density = 0.78f;
		Cloud.AltitudeKm = 2.6f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 0.9f;
		Cloud.LightAttenuation = 0.10f;
		Cloud.CloudTint = FLinearColor(1.0f, 0.98f, 0.94f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
		Cloud.CirrusCoverage = 0.30f;
		Cloud.CumulusWeight = 0.85f;
		Cloud.ToweringWeight = 0.75f;
		Cloud.MackerelWeight = 0.0f;
		Cloud.StratusWeight = 0.0f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.CloudShapeWarp = 0.35f;
		Cloud.CloudVariationSeed = 5.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Stylized.SkyStyle = EJWeatherSkyStyle::Anime;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.06f, 0.26f, 0.88f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.18f, 0.54f, 0.96f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.42f, 0.84f, 1.0f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.05f, 0.14f, 0.36f, 1.0f);
		Stylized.HorizonExponent = 2.0f;
		Stylized.SunDiscSize = 0.04f;
		Stylized.SunDiscSharpness = 65.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.97f, 0.86f, 1.0f);
		Stylized.CelShadingBands = 3.0f;
		Stylized.CloudLitColor = FLinearColor(1.0f, 0.98f, 0.93f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.40f, 0.46f, 0.78f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.85f;
		Stylized.RimLightStrength = 1.4f;
		Stylized.StarfieldIntensity = 0.0f;
		Stylized.SkyboxBlend = 0.0f;
		Stylized.SkyboxExposure = 1.0f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;
		{
			FJWeatherCloudLayerConfig L0;
			L0.LayerName = TEXT("Anime Cumulus");
			L0.Shape.Shape = EJWeatherCloudShape::ClassicCumulus;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L0.Shape.Seed = 5.0f;
			L0.Shape.Coverage = 0.48f;
			L0.Shape.AltitudeKm = 2.4f;
			L0.Shading.Shader = EJWeatherCloudShader::Anime;
			L0.Shading.HighlightColor = Stylized.CloudLitColor;
			L0.Shading.MidtoneColor = FLinearColor(0.78f, 0.86f, 0.98f, 1.0f);
			L0.Shading.ShadowColor = Stylized.CloudShadowColor;
			L0.Shading.RimIntensity = 1.15f;
			Stylized.CloudLayers.Add(L0);
		}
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
		Atmos.LightShaftBloomScale = 0.65f;
		Atmos.SunSize = 1.8f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.56f;
		Cloud.Density = 0.75f;
		Cloud.AltitudeKm = 2.2f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 1.2f;
		Cloud.LightAttenuation = 0.22f;
		Cloud.CloudTint = FLinearColor(1.0f, 0.76f, 0.50f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::AltocumulusMackerel;
		Cloud.CirrusCoverage = 0.45f;
		Cloud.CumulusWeight = 0.30f;
		Cloud.ToweringWeight = 0.65f;
		Cloud.MackerelWeight = 0.45f;
		Cloud.StratusWeight = 0.0f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.55f;
		Cloud.CloudShapeWarp = 0.40f;
		Cloud.CloudVariationSeed = 12.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Stylized.SkyStyle = EJWeatherSkyStyle::Anime;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.16f, 0.12f, 0.42f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.76f, 0.32f, 0.45f, 1.0f);
		Stylized.HorizonColor = FLinearColor(1.0f, 0.44f, 0.24f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.10f, 0.06f, 0.20f, 1.0f);
		Stylized.bUseTimeOfDayPalettes = false;
		Stylized.HorizonExponent = 2.4f;
		Stylized.SunDiscSize = 0.065f;
		Stylized.SunDiscSharpness = 55.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.76f, 0.42f, 1.0f);
		Stylized.SunGlowColor = FLinearColor(1.0f, 0.52f, 0.26f, 1.0f);
		Stylized.CelShadingBands = 0.0f;
		Stylized.CloudLitColor = FLinearColor(1.0f, 0.78f, 0.48f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.34f, 0.18f, 0.45f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.72f;
		Stylized.RimLightStrength = 1.8f;
		Stylized.StarfieldIntensity = 0.25f;
		Stylized.SkyboxBlend = 0.0f;
		Stylized.SkyboxExposure = 1.0f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;
		{
			FJWeatherCloudLayerConfig L0;
			L0.LayerName = TEXT("Sunset Mackerel");
			L0.Shape.Shape = EJWeatherCloudShape::Altocumulus;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L0.Shape.Seed = 12.0f;
			L0.Shape.Coverage = 0.56f;
			L0.Shape.AltitudeKm = 3.2f;
			L0.Shading.Shader = EJWeatherCloudShader::Anime;
			L0.Shading.HighlightColor = Stylized.CloudLitColor;
			L0.Shading.MidtoneColor = FLinearColor(0.84f, 0.44f, 0.52f, 1.0f);
			L0.Shading.ShadowColor = Stylized.CloudShadowColor;
			L0.Shading.RimColor = FLinearColor(1.0f, 0.72f, 0.36f, 1.0f);
			L0.Shading.RimIntensity = 1.55f;
			Stylized.CloudLayers.Add(L0);
		}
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
		Cloud.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
		Cloud.CirrusCoverage = 0.0f;
		Cloud.CumulusWeight = 0.35f;
		Cloud.ToweringWeight = 0.90f;
		Cloud.MackerelWeight = 0.0f;
		Cloud.StratusWeight = 0.45f;
		Cloud.AnvilStormWeight = 0.95f;
		Cloud.LenticularWeight = 0.0f;
		Cloud.CloudShapeWarp = 0.50f;
		Cloud.CloudVariationSeed = 31.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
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
		Stylized.SkyStyle = EJWeatherSkyStyle::Toon;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.06f, 0.08f, 0.24f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.12f, 0.17f, 0.38f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.20f, 0.28f, 0.52f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.03f, 0.04f, 0.12f, 1.0f);
		Stylized.HorizonExponent = 1.8f;
		Stylized.SkyBandCount = 4.0f;
		Stylized.SkyBandSoftness = 0.08f;
		Stylized.SunDiscSize = 0.02f;
		Stylized.SunDiscSharpness = 80.0f;
		Stylized.SunDiscColor = FLinearColor(0.75f, 0.86f, 1.0f, 1.0f);
		Stylized.CelShadingBands = 3.0f;
		Stylized.CloudLitColor = FLinearColor(0.46f, 0.54f, 0.74f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.11f, 0.13f, 0.28f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.90f;
		Stylized.RimLightStrength = 1.2f;
		Stylized.StarfieldIntensity = 0.0f;
		Stylized.SkyboxBlend = 0.0f;
		Stylized.SkyboxExposure = 1.0f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;
		{
			FJWeatherCloudLayerConfig L0;
			L0.LayerName = TEXT("Toon Stormhead");
			L0.Shape.Shape = EJWeatherCloudShape::Cumulonimbus;
			L0.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
			L0.Shape.Seed = 31.0f;
			L0.Shape.Coverage = 0.86f;
			L0.Shape.AltitudeKm = 1.4f;
			L0.Shading.Shader = EJWeatherCloudShader::CelShading;
			L0.Shading.Bands = 4;
			L0.Shading.Softness = 0.08f;
			L0.Shading.OutlineWidth = 0.28f;
			L0.Shading.OutlineColor = FLinearColor(0.05f, 0.07f, 0.16f, 1.0f);
			L0.Shading.HighlightColor = Stylized.CloudLitColor;
			L0.Shading.MidtoneColor = FLinearColor(0.26f, 0.32f, 0.52f, 1.0f);
			L0.Shading.ShadowColor = Stylized.CloudShadowColor;
			L0.Shading.RimIntensity = 1.15f;
			Stylized.CloudLayers.Add(L0);
		}
		Preset->SetFragment(Stylized);
	});

	// 10. StarryNight (Milky Way + Moon behind clouds; StylizedBlend 0->1 flips to Makoto Shinkai night)
	UJWeatherPreset* StarryNightPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_StarryNight"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.StarryNight"));
		Preset->DisplayName = FText::FromString(TEXT("Starry Night"));
		Preset->DefaultTransitionDuration = 14.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.85f;
		Atmos.MoonIntensityMultiplier = 1.35f;
		Atmos.SkyLightIntensityMultiplier = 1.05f;
		Atmos.RayleighScatteringMultiplier = 1.15f;
		Atmos.MieScatteringMultiplier = 0.65f;
		Atmos.AerialPerspectiveDistanceScale = 1.1f;
		Atmos.AtmosphereTint = FLinearColor(0.76f, 0.84f, 1.0f, 1.0f);
		Atmos.LightShaftBloomScale = 0.45f;
		Atmos.MoonSize = 1.5f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.28f;
		Cloud.Density = 0.52f;
		Cloud.AltitudeKm = 2.6f;
		Cloud.LayerHeightKm = 4.5f;
		Cloud.WindDriftSpeed = 0.7f;
		Cloud.LightAttenuation = 0.08f;
		Cloud.CloudTint = FLinearColor(0.72f, 0.80f, 0.96f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
		Cloud.CirrusCoverage = 0.25f;
		Cloud.NightCloudVisibility = 1.2f;
		Cloud.CumulusWeight = 0.10f;
		Cloud.ToweringWeight = 0.0f;
		Cloud.MackerelWeight = 0.0f;
		Cloud.StratusWeight = 0.0f;
		Cloud.AnvilStormWeight = 0.0f;
		Cloud.LenticularWeight = 0.20f;
		Cloud.CloudVariationSeed = 7.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.002f;
		Fog.FogHeightFalloff = 0.28f;
		Fog.StartDistance = 2000.0f;
		Fog.FogInscatteringColor = FLinearColor(0.14f, 0.20f, 0.42f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.2f;
		Fog.VolumetricFogExtinctionScale = 0.75f;
		Fog.SkyLightInscatteringStrength = 1.0f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.RainIntensity = 0.0f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 35.0f;
		Wind.WindSpeed = 2.0f;
		Wind.GustStrength = 0.1f;
		Wind.GustFrequency = 0.25f;
		Wind.Turbulence = 0.06f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.0f;
		Surface.WetnessDryingRate = 0.08f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.TemperatureCelsius = 14.0f;
		Surface.Humidity = 0.45f;
		Surface.PuddleRippleMultiplier = 0.0f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.45f;
		Audio.IndoorLowPassCutoffHz = 1400.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.StylizedBlend = 0.0f;
		Stylized.ZenithColor = FLinearColor(0.015f, 0.03f, 0.14f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.10f, 0.18f, 0.42f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.01f, 0.02f, 0.08f, 1.0f);
		Stylized.HorizonExponent = 2.2f;
		Stylized.SunDiscSize = 0.035f;
		Stylized.SunDiscSharpness = 65.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.96f, 0.86f, 1.0f);
		Stylized.CelShadingBands = 0.0f;
		Stylized.CloudLitColor = FLinearColor(0.76f, 0.84f, 1.0f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.14f, 0.18f, 0.38f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.72f;
		Stylized.RimLightStrength = 1.35f;
		Stylized.StarfieldIntensity = 1.0f;
		Stylized.MilkyWayIntensity = 1.0f;
		Stylized.SkyboxBlend = 0.0f;
		Stylized.SkyboxExposure = 1.0f;
		Preset->SetFragment(Stylized);
	});

	// 11. AfterRainRainbow (sunbreak, wet ground, vivid double rainbow, towering clouds)
	UJWeatherPreset* AfterRainRainbowPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_AfterRainRainbow"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.AfterRainRainbow"));
		Preset->DisplayName = FText::FromString(TEXT("After Rain Rainbow"));
		Preset->DefaultTransitionDuration = 12.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.15f;
		Atmos.MoonIntensityMultiplier = 0.85f;
		Atmos.SkyLightIntensityMultiplier = 1.05f;
		Atmos.RayleighScatteringMultiplier = 1.15f;
		Atmos.MieScatteringMultiplier = 1.25f;
		Atmos.AerialPerspectiveDistanceScale = 1.0f;
		Atmos.AtmosphereTint = FLinearColor(0.96f, 0.98f, 1.0f, 1.0f);
		Atmos.bEnableLightShafts = true;
		Atmos.LightShaftBloomScale = 0.95f;
		Atmos.RainbowIntensity = 0.95f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.58f;
		Cloud.Density = 0.72f;
		Cloud.AltitudeKm = 2.2f;
		Cloud.LayerHeightKm = 5.0f;
		Cloud.WindDriftSpeed = 1.35f;
		Cloud.LightAttenuation = 0.25f;
		Cloud.CloudTint = FLinearColor(0.96f, 0.97f, 1.0f, 1.0f);
		Cloud.CloudType = EJWeatherCloudType::ToweringCumulonimbus;
		Cloud.CirrusCoverage = 0.25f;
		Cloud.CumulusWeight = 0.65f;
		Cloud.ToweringWeight = 0.60f;
		Cloud.MackerelWeight = 0.15f;
		Cloud.StratusWeight = 0.10f;
		Cloud.AnvilStormWeight = 0.45f;
		Cloud.LenticularWeight = 0.15f;
		Cloud.CloudShapeWarp = 0.45f;
		Cloud.CloudVariationSeed = 42.0f;
		Cloud.PaintedCloudOpacity = 0.0f;
		Cloud.VolumetricCloudOpacity = 1.0f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.006f;
		Fog.FogHeightFalloff = 0.22f;
		Fog.StartDistance = 900.0f;
		Fog.FogInscatteringColor = FLinearColor(0.55f, 0.76f, 0.98f, 1.0f);
		Fog.VolumetricFogScatteringDistribution = 0.42f;
		Fog.VolumetricFogExtinctionScale = 0.95f;
		Fog.SkyLightInscatteringStrength = 1.1f;
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 0.12f;
		Precip.SnowIntensity = 0.0f;
		Precip.DustIntensity = 0.0f;
		Precip.ParticleSizeMultiplier = 0.9f;
		Precip.FallSpeedMultiplier = 1.05f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 95.0f;
		Wind.WindSpeed = 5.5f;
		Wind.GustStrength = 0.2f;
		Wind.GustFrequency = 0.4f;
		Wind.Turbulence = 0.16f;
		Preset->SetFragment(Wind);

		FJWeatherSurfaceFragment Surface;
		Surface.TargetWetness = 0.85f;
		Surface.WetnessAccumulationRate = 0.2f;
		Surface.WetnessDryingRate = 0.05f;
		Surface.TargetSnowAccumulation = 0.0f;
		Surface.TemperatureCelsius = 17.0f;
		Surface.Humidity = 0.82f;
		Surface.PuddleRippleMultiplier = 0.4f;
		Preset->SetFragment(Surface);

		FJWeatherAudioFragment Audio;
		Audio.AmbientVolumeMultiplier = 0.75f;
		Audio.IndoorLowPassCutoffHz = 1250.0f;
		Preset->SetFragment(Audio);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = false;
		Lightning.StrikesPerMinute = 0.0f;
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.StylizedBlend = 0.0f;
		Stylized.ZenithColor = FLinearColor(0.08f, 0.30f, 0.88f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.55f, 0.86f, 1.0f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.08f, 0.18f, 0.40f, 1.0f);
		Stylized.HorizonExponent = 2.1f;
		Stylized.SunDiscSize = 0.042f;
		Stylized.SunDiscSharpness = 60.0f;
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.96f, 0.82f, 1.0f);
		Stylized.CelShadingBands = 0.0f;
		Stylized.CloudLitColor = FLinearColor(1.0f, 0.98f, 0.94f, 1.0f);
		Stylized.CloudShadowColor = FLinearColor(0.36f, 0.44f, 0.68f, 1.0f);
		Stylized.CloudEdgeCrispness = 0.76f;
		Stylized.RimLightStrength = 1.6f;
		Stylized.StarfieldIntensity = 0.0f;
		Stylized.MilkyWayIntensity = 0.85f;
		Stylized.SkyboxBlend = 0.0f;
		Stylized.SkyboxExposure = 1.0f;
		Preset->SetFragment(Stylized);
	});

	// 12. AnimeSummer (Editable Example Preset #1: luminous Makoto Shinkai summer sky + Towering Cumulus & high Cirrus)
	UJWeatherPreset* AnimeSummerPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_AnimeSummer"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.AnimeSummer"));
		Preset->DisplayName = FText::FromString(TEXT("Anime Summer"));
		Preset->DefaultTransitionDuration = 10.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.18f;
		Atmos.SkyLightIntensityMultiplier = 1.12f;
		Atmos.AtmosphereTint = FLinearColor(0.95f, 0.98f, 1.0f, 1.0f);
		Atmos.LightShaftBloomScale = 0.65f;
		Atmos.SunSize = 1.25f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.52f;
		Cloud.Density = 0.75f;
		Cloud.WindDriftSpeed = 0.9f;
		Cloud.LightAttenuation = 0.08f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.0018f;
		Fog.FogInscatteringColor = FLinearColor(0.46f, 0.84f, 1.0f, 1.0f);
		Preset->SetFragment(Fog);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 55.0f;
		Wind.WindSpeed = 3.5f;
		Preset->SetFragment(Wind);

		FJWeatherStylizedFragment Stylized;
		Stylized.SkyStyle = EJWeatherSkyStyle::Anime;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.03f, 0.22f, 0.86f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.16f, 0.56f, 0.98f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.56f, 0.90f, 1.0f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.08f, 0.20f, 0.44f, 1.0f);
		Stylized.GradientPositions = FVector2D(0.16f, 0.56f);
		Stylized.GradientSoftness = 0.42f;
		Stylized.SunDisc = 1.2f;
		Stylized.SunHalo = 0.85f;
		Stylized.SunGlow = 0.95f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;

		FJWeatherCloudLayerConfig Towering;
		Towering.LayerName = TEXT("Summer Thunderheads");
		Towering.Shape.Shape = EJWeatherCloudShape::ToweringCumulus;
		Towering.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
		Towering.Shape.Seed = 14.0f;
		Towering.Shape.Coverage = 0.54f;
		Towering.Shape.PuffCount = 10;
		Towering.Shape.Size = 1.15f;
		Towering.Shape.Roundness = 0.72f;
		Towering.Shape.VerticalGrowth = 1.25f;
		Towering.Shape.BaseFlatness = 0.60f;
		Towering.Shape.AltitudeKm = 2.2f;
		Towering.Shape.SeparationKm = 2.0f;
		Towering.Shading.Shader = EJWeatherCloudShader::Anime;
		Towering.Shading.HighlightColor = FLinearColor(1.0f, 0.99f, 0.94f, 1.0f);
		Towering.Shading.MidtoneColor = FLinearColor(0.76f, 0.87f, 0.99f, 1.0f);
		Towering.Shading.ShadowColor = FLinearColor(0.32f, 0.44f, 0.78f, 1.0f);
		Towering.Shading.RimColor = FLinearColor(1.0f, 0.96f, 0.84f, 1.0f);
		Towering.Shading.RimIntensity = 1.35f;
		Towering.Shading.RimWidth = 0.36f;
		Towering.Shading.Softness = 0.24f;
		Towering.Motion.WindSpeed = 1.1f;
		Stylized.CloudLayers.Add(Towering);

		FJWeatherCloudLayerConfig HighCirrus;
		HighCirrus.LayerName = TEXT("High Cirrus Wisps");
		HighCirrus.Shape.Shape = EJWeatherCloudShape::Cirrus;
		HighCirrus.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::FractalNoise;
		HighCirrus.Shape.Seed = 42.0f;
		HighCirrus.Shape.Coverage = 0.42f;
		HighCirrus.Shape.Stretch = 2.4f;
		HighCirrus.Shape.AltitudeKm = 7.8f;
		HighCirrus.Shape.SeparationKm = 0.8f;
		HighCirrus.Shading.Shader = EJWeatherCloudShader::Anime;
		HighCirrus.Shading.HighlightColor = FLinearColor(1.0f, 0.99f, 0.98f, 1.0f);
		HighCirrus.Shading.MidtoneColor = FLinearColor(0.84f, 0.92f, 1.0f, 1.0f);
		HighCirrus.Shading.ShadowColor = FLinearColor(0.55f, 0.70f, 0.92f, 1.0f);
		HighCirrus.Shading.Opacity = 0.72f;
		HighCirrus.Shading.RimIntensity = 0.65f;
		HighCirrus.Motion.WindSpeed = 2.2f;
		Stylized.CloudLayers.Add(HighCirrus);

		Preset->SetFragment(Stylized);
	});

	// 13. CartoonAdventure (Editable Example Preset #2: Cel Sky + Bubble Outlined Metaballs + Cotton Soft Toon Worley)
	UJWeatherPreset* CartoonAdventurePreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_CartoonAdventure"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.CartoonAdventure"));
		Preset->DisplayName = FText::FromString(TEXT("Cartoon Adventure"));
		Preset->DefaultTransitionDuration = 8.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 1.10f;
		Atmos.SkyLightIntensityMultiplier = 1.15f;
		Atmos.SunSize = 1.35f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.56f;
		Cloud.LightAttenuation = 0.05f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.0014f;
		Fog.FogInscatteringColor = FLinearColor(0.52f, 0.90f, 1.0f, 1.0f);
		Preset->SetFragment(Fog);

		FJWeatherStylizedFragment Stylized;
		Stylized.SkyStyle = EJWeatherSkyStyle::CelSky;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.08f, 0.36f, 0.90f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.24f, 0.72f, 0.98f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.68f, 0.96f, 0.98f, 1.0f);
		Stylized.SkyBandCount = 5.0f;
		Stylized.SkyBandSoftness = 0.06f;
		Stylized.SunDisc = 1.3f;
		Stylized.SunHalo = 1.0f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Stylized3D;

		FJWeatherCloudLayerConfig BubbleLayer;
		BubbleLayer.LayerName = TEXT("Outlined Cartoon Bubbles");
		BubbleLayer.Shape.Shape = EJWeatherCloudShape::Bubble;
		BubbleLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::Metaballs;
		BubbleLayer.Shape.Seed = 21.0f;
		BubbleLayer.Shape.Coverage = 0.58f;
		BubbleLayer.Shape.PuffCount = 10;
		BubbleLayer.Shape.Roundness = 0.92f;
		BubbleLayer.Shape.EdgeErosion = 0.05f;
		BubbleLayer.Shape.AltitudeKm = 2.0f;
		BubbleLayer.Shape.SeparationKm = 1.3f;
		BubbleLayer.Shading.Shader = EJWeatherCloudShader::Outlined;
		BubbleLayer.Shading.HighlightColor = FLinearColor(1.0f, 1.0f, 0.97f, 1.0f);
		BubbleLayer.Shading.MidtoneColor = FLinearColor(0.84f, 0.93f, 1.0f, 1.0f);
		BubbleLayer.Shading.ShadowColor = FLinearColor(0.45f, 0.64f, 0.88f, 1.0f);
		BubbleLayer.Shading.Bands = 3;
		BubbleLayer.Shading.Softness = 0.08f;
		BubbleLayer.Shading.OutlineWidth = 0.45f;
		BubbleLayer.Shading.OutlineColor = FLinearColor(0.14f, 0.24f, 0.46f, 1.0f);
		BubbleLayer.Shading.RimIntensity = 0.55f;
		Stylized.CloudLayers.Add(BubbleLayer);

		FJWeatherCloudLayerConfig CottonLayer;
		CottonLayer.LayerName = TEXT("Soft Toon Cotton Puffs");
		CottonLayer.Shape.Shape = EJWeatherCloudShape::Cotton;
		CottonLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::WorleyVoronoi;
		CottonLayer.Shape.Seed = 63.0f;
		CottonLayer.Shape.Coverage = 0.44f;
		CottonLayer.Shape.AltitudeKm = 4.8f;
		CottonLayer.Shape.SeparationKm = 1.2f;
		CottonLayer.Shading.Shader = EJWeatherCloudShader::SoftToon;
		CottonLayer.Shading.HighlightColor = FLinearColor(1.0f, 0.99f, 0.96f, 1.0f);
		CottonLayer.Shading.MidtoneColor = FLinearColor(0.86f, 0.92f, 1.0f, 1.0f);
		CottonLayer.Shading.ShadowColor = FLinearColor(0.56f, 0.72f, 0.92f, 1.0f);
		CottonLayer.Shading.Softness = 0.48f;
		CottonLayer.Shading.Opacity = 0.82f;
		Stylized.CloudLayers.Add(CottonLayer);

		Preset->SetFragment(Stylized);
	});

	// 14. FantasySunset (Editable Example Preset #3: Fantasy Sky + Floating Islands Rim Light SDF + Ribbon Gradient)
	UJWeatherPreset* FantasySunsetPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_FantasySunset"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.FantasySunset"));
		Preset->DisplayName = FText::FromString(TEXT("Fantasy Sunset"));
		Preset->DefaultTransitionDuration = 12.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.90f;
		Atmos.SkyLightIntensityMultiplier = 0.85f;
		Atmos.AtmosphereTint = FLinearColor(1.0f, 0.72f, 0.62f, 1.0f);
		Atmos.SunSize = 1.55f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.56f;
		Cloud.LightAttenuation = 0.16f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.0045f;
		Fog.FogInscatteringColor = FLinearColor(0.95f, 0.46f, 0.52f, 1.0f);
		Preset->SetFragment(Fog);

		FJWeatherStylizedFragment Stylized;
		Stylized.SkyStyle = EJWeatherSkyStyle::Fantasy;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.14f, 0.08f, 0.44f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.76f, 0.28f, 0.62f, 1.0f);
		Stylized.HorizonColor = FLinearColor(1.0f, 0.52f, 0.26f, 1.0f);
		Stylized.NadirColor = FLinearColor(0.08f, 0.04f, 0.18f, 1.0f);
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.84f, 0.52f, 1.0f);
		Stylized.SunGlowColor = FLinearColor(1.0f, 0.56f, 0.72f, 1.0f);
		Stylized.SunHalo = 1.25f;
		Stylized.SunGlow = 1.15f;
		Stylized.StarfieldIntensity = 0.45f;
		Stylized.bUseTimeOfDayPalettes = false;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Volumetric;

		FJWeatherCloudLayerConfig Islands;
		Islands.LayerName = TEXT("Rimlit Floating Islands");
		Islands.Shape.Shape = EJWeatherCloudShape::FloatingIslands;
		Islands.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::SignedDistanceField;
		Islands.Shape.Seed = 33.0f;
		Islands.Shape.Coverage = 0.54f;
		Islands.Shape.Roundness = 0.55f;
		Islands.Shape.AltitudeKm = 2.6f;
		Islands.Shape.SeparationKm = 1.8f;
		Islands.Shading.Shader = EJWeatherCloudShader::RimLight;
		Islands.Shading.HighlightColor = FLinearColor(1.0f, 0.84f, 0.58f, 1.0f);
		Islands.Shading.MidtoneColor = FLinearColor(0.62f, 0.30f, 0.58f, 1.0f);
		Islands.Shading.ShadowColor = FLinearColor(0.18f, 0.10f, 0.34f, 1.0f);
		Islands.Shading.RimColor = FLinearColor(1.0f, 0.74f, 0.34f, 1.0f);
		Islands.Shading.RimIntensity = 1.85f;
		Islands.Shading.RimWidth = 0.45f;
		Stylized.CloudLayers.Add(Islands);

		FJWeatherCloudLayerConfig Ribbons;
		Ribbons.LayerName = TEXT("Twilight Gradient Ribbons");
		Ribbons.Shape.Shape = EJWeatherCloudShape::Ribbon;
		Ribbons.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::FractalNoise;
		Ribbons.Shape.Seed = 77.0f;
		Ribbons.Shape.Coverage = 0.48f;
		Ribbons.Shape.Stretch = 2.0f;
		Ribbons.Shape.AltitudeKm = 6.2f;
		Ribbons.Shape.SeparationKm = 1.0f;
		Ribbons.Shading.Shader = EJWeatherCloudShader::Gradient;
		Ribbons.Shading.HighlightColor = FLinearColor(1.0f, 0.76f, 0.54f, 1.0f);
		Ribbons.Shading.MidtoneColor = FLinearColor(0.88f, 0.42f, 0.68f, 1.0f);
		Ribbons.Shading.ShadowColor = FLinearColor(0.32f, 0.18f, 0.52f, 1.0f);
		Ribbons.Shading.Opacity = 0.76f;
		Stylized.CloudLayers.Add(Ribbons);

		Preset->SetFragment(Stylized);
	});

	// 15. AnimeStorm (Editable Example Preset #4: Toon Storm Sky + Cumulonimbus Cel+Outline + Stratocumulus CA)
	UJWeatherPreset* AnimeStormPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_AnimeStorm"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.AnimeStorm"));
		Preset->DisplayName = FText::FromString(TEXT("Anime Storm"));
		Preset->DefaultTransitionDuration = 8.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.20f;
		Atmos.SkyLightIntensityMultiplier = 0.52f;
		Atmos.AtmosphereTint = FLinearColor(0.42f, 0.48f, 0.70f, 1.0f);
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.92f;
		Cloud.Density = 0.95f;
		Cloud.LightAttenuation = 0.85f;
		Cloud.WindDriftSpeed = 4.0f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.020f;
		Fog.FogInscatteringColor = FLinearColor(0.18f, 0.24f, 0.42f, 1.0f);
		Preset->SetFragment(Fog);

		FJWeatherPrecipitationFragment Precip;
		Precip.PrecipitationTypeTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Precipitation.Rain"));
		Precip.RainIntensity = 0.95f;
		Preset->SetFragment(Precip);

		FJWeatherWindFragment Wind;
		Wind.WindDirectionDegrees = 130.0f;
		Wind.WindSpeed = 22.0f;
		Wind.GustStrength = 0.80f;
		Wind.Turbulence = 0.65f;
		Preset->SetFragment(Wind);

		FJWeatherLightningFragment Lightning;
		Lightning.bEnabled = true;
		Lightning.StrikesPerMinute = 7.0f;
		Lightning.FlashIntensity = 6.0f;
		Lightning.FlashColor = FLinearColor(0.78f, 0.90f, 1.0f, 1.0f);
		Preset->SetFragment(Lightning);

		FJWeatherStylizedFragment Stylized;
		Stylized.SkyStyle = EJWeatherSkyStyle::Toon;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.04f, 0.06f, 0.18f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.10f, 0.15f, 0.34f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.22f, 0.29f, 0.48f, 1.0f);
		Stylized.SkyBandCount = 4.0f;
		Stylized.SkyBandSoftness = 0.10f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Volumetric;

		FJWeatherCloudLayerConfig StormHead;
		StormHead.LayerName = TEXT("Anvil Stormhead");
		StormHead.Shape.Shape = EJWeatherCloudShape::Cumulonimbus;
		StormHead.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::PerlinWorley;
		StormHead.Shape.Seed = 88.0f;
		StormHead.Shape.Coverage = 0.82f;
		StormHead.Shape.VerticalGrowth = 1.45f;
		StormHead.Shape.AltitudeKm = 1.4f;
		StormHead.Shape.SeparationKm = 2.4f;
		StormHead.Shading.Shader = EJWeatherCloudShader::CelShading;
		StormHead.Shading.Bands = 4;
		StormHead.Shading.Softness = 0.12f;
		StormHead.Shading.OutlineWidth = 0.30f;
		StormHead.Shading.OutlineColor = FLinearColor(0.04f, 0.05f, 0.14f, 1.0f);
		StormHead.Shading.HighlightColor = FLinearColor(0.56f, 0.64f, 0.84f, 1.0f);
		StormHead.Shading.MidtoneColor = FLinearColor(0.24f, 0.29f, 0.48f, 1.0f);
		StormHead.Shading.ShadowColor = FLinearColor(0.08f, 0.10f, 0.22f, 1.0f);
		StormHead.Shading.RimColor = FLinearColor(0.76f, 0.88f, 1.0f, 1.0f);
		StormHead.Shading.RimIntensity = 1.35f;
		StormHead.Motion.WindSpeed = 4.2f;
		StormHead.Motion.Turbulence = 0.70f;
		Stylized.CloudLayers.Add(StormHead);

		FJWeatherCloudLayerConfig RollingDeck;
		RollingDeck.LayerName = TEXT("Cellular Automata Storm Deck");
		RollingDeck.Shape.Shape = EJWeatherCloudShape::Stratocumulus;
		RollingDeck.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::CellularAutomata;
		RollingDeck.Shape.Seed = 19.0f;
		RollingDeck.Shape.Coverage = 0.72f;
		RollingDeck.Shape.AltitudeKm = 3.8f;
		RollingDeck.Shape.SeparationKm = 1.4f;
		RollingDeck.Shading.Shader = EJWeatherCloudShader::Anime;
		RollingDeck.Shading.HighlightColor = FLinearColor(0.48f, 0.56f, 0.76f, 1.0f);
		RollingDeck.Shading.MidtoneColor = FLinearColor(0.20f, 0.24f, 0.40f, 1.0f);
		RollingDeck.Shading.ShadowColor = FLinearColor(0.07f, 0.08f, 0.18f, 1.0f);
		RollingDeck.Shading.Opacity = 0.85f;
		RollingDeck.Motion.WindSpeed = 3.2f;
		RollingDeck.Motion.Evolution = 0.85f;
		RollingDeck.Motion.Growth = 0.70f;
		RollingDeck.Motion.Dissipation = 0.30f;
		Stylized.CloudLayers.Add(RollingDeck);

		Preset->SetFragment(Stylized);
	});

	// 16. Minimalist (Editable Example Preset #5: Minimalist Sky + Lenticular Flat Toon SDF + Stratus Gradient Perlin)
	UJWeatherPreset* MinimalistPreset = CreatePresetAsset(PresetsMount, TEXT("DA_JWeather_Minimalist"), [](UJWeatherPreset* Preset)
	{
		Preset->PresetTag = JWeatherStarterContentInternal::GetOrAddTag(TEXT("JWeather.Preset.Minimalist"));
		Preset->DisplayName = FText::FromString(TEXT("Minimalist"));
		Preset->DefaultTransitionDuration = 10.0f;

		FJWeatherAtmosphereFragment Atmos;
		Atmos.SunIntensityMultiplier = 0.95f;
		Atmos.SkyLightIntensityMultiplier = 1.05f;
		Atmos.SunSize = 1.15f;
		Preset->SetFragment(Atmos);

		FJWeatherCloudFragment Cloud;
		Cloud.Coverage = 0.36f;
		Cloud.LightAttenuation = 0.0f;
		Preset->SetFragment(Cloud);

		FJWeatherFogFragment Fog;
		Fog.FogDensity = 0.0012f;
		Fog.FogInscatteringColor = FLinearColor(0.84f, 0.90f, 0.95f, 1.0f);
		Preset->SetFragment(Fog);

		FJWeatherStylizedFragment Stylized;
		Stylized.SkyStyle = EJWeatherSkyStyle::Minimalist;
		Stylized.StylizedBlend = 1.0f;
		Stylized.ZenithColor = FLinearColor(0.36f, 0.56f, 0.78f, 1.0f);
		Stylized.MiddleColor = FLinearColor(0.64f, 0.78f, 0.90f, 1.0f);
		Stylized.HorizonColor = FLinearColor(0.92f, 0.94f, 0.96f, 1.0f);
		Stylized.SunDiscColor = FLinearColor(1.0f, 0.98f, 0.92f, 1.0f);
		Stylized.SunDisc = 1.0f;
		Stylized.SunHalo = 0.25f;
		Stylized.SunGlow = 0.20f;
		Stylized.bUseProceduralCloudLayers = true;
		Stylized.CloudRenderMode = EJWeatherCloudRenderMode::Procedural2DLayers;

		FJWeatherCloudLayerConfig LentLayer;
		LentLayer.LayerName = TEXT("Minimal Lenticular");
		LentLayer.Shape.Shape = EJWeatherCloudShape::Lenticular;
		LentLayer.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::SignedDistanceField;
		LentLayer.Shape.Seed = 9.0f;
		LentLayer.Shape.Coverage = 0.42f;
		LentLayer.Shape.EdgeErosion = 0.02f;
		LentLayer.Shape.AltitudeKm = 3.2f;
		LentLayer.Shape.SeparationKm = 0.9f;
		LentLayer.Shading.Shader = EJWeatherCloudShader::FlatToon;
		LentLayer.Shading.HighlightColor = FLinearColor(0.98f, 0.98f, 0.97f, 1.0f);
		LentLayer.Shading.MidtoneColor = FLinearColor(0.88f, 0.92f, 0.96f, 1.0f);
		LentLayer.Shading.ShadowColor = FLinearColor(0.74f, 0.82f, 0.90f, 1.0f);
		LentLayer.Shading.Softness = 0.08f;
		LentLayer.Shading.RimIntensity = 0.20f;
		LentLayer.Shading.Opacity = 0.90f;
		Stylized.CloudLayers.Add(LentLayer);

		FJWeatherCloudLayerConfig StratusVeil;
		StratusVeil.LayerName = TEXT("Pastel Horizon Veil");
		StratusVeil.Shape.Shape = EJWeatherCloudShape::Stratus;
		StratusVeil.Shape.GenerationMethod = EJWeatherCloudGenerationMethod::Perlin;
		StratusVeil.Shape.Seed = 51.0f;
		StratusVeil.Shape.Coverage = 0.34f;
		StratusVeil.Shape.EdgeErosion = 0.08f;
		StratusVeil.Shape.AltitudeKm = 5.8f;
		StratusVeil.Shape.SeparationKm = 0.7f;
		StratusVeil.Shading.Shader = EJWeatherCloudShader::Gradient;
		StratusVeil.Shading.HighlightColor = FLinearColor(0.96f, 0.97f, 0.98f, 1.0f);
		StratusVeil.Shading.MidtoneColor = FLinearColor(0.84f, 0.90f, 0.95f, 1.0f);
		StratusVeil.Shading.ShadowColor = FLinearColor(0.72f, 0.80f, 0.88f, 1.0f);
		StratusVeil.Shading.RimIntensity = 0.0f;
		StratusVeil.Shading.Opacity = 0.55f;
		Stylized.CloudLayers.Add(StratusVeil);

		Preset->SetFragment(Stylized);
	});

	if (!ClearPreset || !OvercastPreset || !RainPreset || !ThunderstormPreset || !HeavySnowPreset || !FoggyPreset
		|| !AnimeClearPreset || !AnimeSunsetPreset || !ToonStormPreset || !StarryNightPreset || !AfterRainRainbowPreset
		|| !AnimeSummerPreset || !CartoonAdventurePreset || !FantasySunsetPreset || !AnimeStormPreset || !MinimalistPreset)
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

UTexture2D* UJWeatherStarterContentCommandlet::ImportTextureFromPNG(
	const FString& MountPath,
	const FString& AssetName,
	const FString& FileName,
	const TextureAddress AddressX,
	const TextureAddress AddressY,
	const bool bSRGB,
	const FString& SourceSubDir,
	const FString& DestSubFolder)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("JWeather"));
	const FString PluginDir = Plugin.IsValid() ? Plugin->GetBaseDir() : (FPaths::ProjectPluginsDir() / TEXT("JWeather"));
	const FString SourcePath = PluginDir / SourceSubDir / FileName;

	TArray<uint8> FileData;
	if (!FFileHelper::LoadFileToArray(FileData, *SourcePath) || FileData.IsEmpty())
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to read source PNG '%s'."), *SourcePath);
		return nullptr;
	}

	IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	FImage DecompressedImage;
	if (!ImageWrapperModule.DecompressImage(FileData.GetData(), static_cast<int64>(FileData.Num()), DecompressedImage))
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to decompress PNG '%s'."), *SourcePath);
		return nullptr;
	}

	FString NormalizedDest = DestSubFolder;
	if (!NormalizedDest.StartsWith(TEXT("/")))
	{
		NormalizedDest = TEXT("/") + NormalizedDest;
	}
	if (!NormalizedDest.EndsWith(TEXT("/")))
	{
		NormalizedDest += TEXT("/");
	}
	const FString PackageName = MountPath + NormalizedDest + AssetName;
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UTexture2D* Texture = JWeatherStarterContentInternal::FindOrCreateAsset<UTexture2D>(Package, FName(*AssetName));
	if (!Texture)
	{
		return nullptr;
	}

#if WITH_EDITOR
	Texture->PreEditChange(nullptr);
#endif
	Texture->Source.Init(FImageView(DecompressedImage));
	Texture->SRGB = bSRGB;
	Texture->CompressionSettings = TC_Default;
	Texture->MipGenSettings = TMGS_FromTextureGroup;
	Texture->AddressX = AddressX;
	Texture->AddressY = AddressY;
	Texture->LODGroup = TEXTUREGROUP_World;
	Texture->UpdateResource();
#if WITH_EDITOR
	Texture->PostEditChange();
#endif

	return SaveAssetPackage(Package, Texture, PackageName) ? Texture : nullptr;
}

UMaterialParameterCollection* UJWeatherStarterContentCommandlet::CreateMaterialParameterCollection(const FString& MountPath)
{
	const FString PackageName = MountPath + TEXT("/Materials/MPC_JWeather");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialParameterCollection* MPC = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterialParameterCollection>(
		Package, TEXT("MPC_JWeather"));
	if (!MPC)
	{
		return nullptr;
	}

	MPC->ScalarParameters.Reset();
	MPC->VectorParameters.Reset();

	// 51 scalar parameters matching FJWeatherMPCParams (including V2.2 sun/moon scale + 7-layer cloud variation) + moon parameters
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
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudWindDrift, 0.0f);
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
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudType, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CirrusCoverage, 0.2f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudScaleMultiplier, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_NightCloudVisibility, 0.65f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_RainbowIntensity, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_MilkyWayIntensity, 0.85f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CumulusWeight, 0.7f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_ToweringWeight, 0.35f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_MackerelWeight, 0.25f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_StratusWeight, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_PaintedCloudOpacity, 0.45f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_VolumetricCloudOpacity, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyboxBlend, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyboxExposure, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyboxRotationRad, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunSize, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_MoonSize, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudVariationSeed, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudShapeWarp, 0.35f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_AnvilStormWeight, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_LenticularWeight, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_MoonPhase, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_NightFactor, 0.0f);

	// Procedural Sky & Multi-Layer Cloud Stack scalars
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyStyle, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyBandCount, 5.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SkyBandSoftness, 0.12f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_GradientPosA, 0.18f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_GradientPosB, 0.58f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_GradientSoftness, 0.35f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunDiscIntensity, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunHaloIntensity, 0.65f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_SunGlowIntensity, 0.70f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_UseProceduralCloudLayers, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_CloudRenderMode, 1.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_ActiveCloudLayerCount, 0.0f);
	JWeatherStarterContentInternal::AddScalarParam(MPC, FJWeatherMPCParams::JW_WeatherTimeSeconds, 0.0f);

	// Vector parameters matching FJWeatherMPCParams
	const FVector DefaultSunDir = FVector(0.55, 0.35, 0.75).GetSafeNormal();
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_WindDirection, FLinearColor(1.0f, 0.0f, 0.0f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_AtmosphereTint, FLinearColor::White);
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_LightningColor, FLinearColor(0.85f, 0.92f, 1.0f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_ZenithColor, FLinearColor(0.08f, 0.24f, 0.72f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_MiddleSkyColor, FLinearColor(0.18f, 0.52f, 0.94f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_HorizonColor, FLinearColor(0.45f, 0.76f, 0.98f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_NadirColor, FLinearColor(0.04f, 0.08f, 0.18f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_SunDiscColor, FLinearColor(1.0f, 0.95f, 0.80f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_SunGlowColor, FLinearColor(1.0f, 0.86f, 0.58f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudLitColor, FLinearColor(1.0f, 0.97f, 0.92f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_CloudShadowColor, FLinearColor(0.42f, 0.48f, 0.72f, 1.0f));
	JWeatherStarterContentInternal::AddVectorParam(
		MPC,
		FJWeatherMPCParams::JW_SunDirection,
		FLinearColor(static_cast<float>(DefaultSunDir.X), static_cast<float>(DefaultSunDir.Y), static_cast<float>(DefaultSunDir.Z), 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_MoonDirection, FLinearColor(0.0f, -0.5f, 0.8660254f, 0.0f));
	JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::JW_MoonColor, FLinearColor(0.78f, 0.86f, 1.0f, 1.0f));

	// Per-layer procedural cloud stack vectors (4 simultaneous independent GPU layers)
	for (int32 LayerIdx = 0; LayerIdx < FJWeatherMPCParams::MaxGPUCloudLayers; ++LayerIdx)
	{
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("Meta")), FLinearColor(0.0f, 2.0f, 1.0f, 3.0f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeA")), FLinearColor(7.0f, 0.48f, 8.0f, 1.0f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeB")), FLinearColor(0.65f, 1.0f, 0.60f, 0.45f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShapeC")), FLinearColor(0.35f, 2.4f, 1.4f, 0.0f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShadeA")), FLinearColor(3.0f, 0.22f, 0.78f, 0.0f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ShadeB")), FLinearColor(0.75f, 0.35f, 0.35f, 0.30f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("Motion")), FLinearColor(0.0f, 0.0f, 0.0f, 0.10f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColLit")), FLinearColor(1.0f, 0.99f, 0.95f, 0.35f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColMid")), FLinearColor(0.76f, 0.85f, 0.96f, 0.25f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColShad")), FLinearColor(0.32f, 0.44f, 0.72f, 1.2f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColOut")), FLinearColor(0.14f, 0.20f, 0.36f, 0.785f));
		JWeatherStarterContentInternal::AddVectorParam(MPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, TEXT("ColRim")), FLinearColor(1.0f, 0.95f, 0.82f, 1.0f));
	}

	MPC->StateId = JWeatherStarterContentInternal::MakeDeterministicGuid(TEXT("JWeather.MPC.StateId"));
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

	UNiagaraParameterCollection* NPC = JWeatherStarterContentInternal::FindOrCreateAsset<UNiagaraParameterCollection>(
		Package, TEXT("NPC_JWeather"));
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

	UMaterialFunction* Func = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterialFunction>(
		Package, TEXT("MF_JWeatherSurface"));
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->GetExpressionCollection().Empty();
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

	// Wave = Sin(Dist * 30.0 - Time * 10.0) in true radians (Period = UE_TWO_PI avoids UE 5.9 Period == 0.0 bug)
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
	RippleWave->Period = UE_TWO_PI;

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

	// Add ripple along radial world XY vector (zero at tile center -> NaN-free), transform to tangent space, and Normalize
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

	UMaterialExpressionTransform* RipplePerturbTS =
		AddFunctionExpression<UMaterialExpressionTransform>(Func, 1030, 1640);
	RipplePerturbTS->TransformSourceType = TRANSFORMSOURCE_World;
	RipplePerturbTS->TransformType = TRANSFORM_Tangent;
	RipplePerturbTS->Input.Connect(0, RipplePerturbXYZ);

	UMaterialExpressionAdd* PerturbedNormal =
		AddFunctionExpression<UMaterialExpressionAdd>(Func, 1180, 380);
	PerturbedNormal->A.Connect(0, InNormal);
	PerturbedNormal->B.Connect(0, RipplePerturbTS);

	UMaterialExpressionNormalize* FinalNormal =
		AddFunctionExpression<UMaterialExpressionNormalize>(Func, 1360, 380);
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

	UMaterialFunction* Func = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterialFunction>(
		Package, TEXT("MF_JWeatherFoliageWind"));
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->GetExpressionCollection().Empty();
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
	SwaySin->Period = UE_TWO_PI;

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
	FlutterSin->Period = UE_TWO_PI;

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

UMaterial* UJWeatherStarterContentCommandlet::CreateSkyBackdropMaterial(
	const FString& MountPath,
	UMaterialParameterCollection* SourceMPC,
	UTexture2D* CumulusTex,
	UTexture2D* CirrusTex,
	UTexture2D* AnvilTex,
	UTexture2D* LenticularTex,
	UTexture2D* MoonTex,
	UTexture2D* DefaultSkyboxTex)
{
	const FString PackageName = MountPath + TEXT("/Materials/M_JWeather_SkyBackdrop");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterial* Mat = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterial>(Package, TEXT("M_JWeather_SkyBackdrop"));
	if (!Mat)
	{
		return nullptr;
	}

	Mat->SetShadingModel(MSM_Unlit);
	Mat->TwoSided = true;
	Mat->BlendMode = BLEND_Opaque;
	Mat->bIsSky = true;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Mat->GetExpressionCollection().Empty();
	Mat->GetEditorOnlyData()->EmissiveColor.Expression = nullptr;

	// Outward view ray (-CameraVectorWS normalized)
	UMaterialExpressionCameraVectorWS* CamVec = AddMaterialExpression<UMaterialExpressionCameraVectorWS>(Mat, -2400, -400);
	UMaterialExpressionMultiply* NegCamVec = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -2180, -400);
	NegCamVec->A.Connect(0, CamVec);
	NegCamVec->ConstB = -1.0f;
	UMaterialExpressionNormalize* Ray = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -1980, -400);
	Ray->VectorInput.Connect(0, NegCamVec);

	UMaterialExpressionTime* TimeExpr = AddMaterialExpression<UMaterialExpressionTime>(Mat, -2400, 620);
	TimeExpr->bIgnorePause = false;

	// Global MPC parameter reads
	UMaterialExpressionCollectionParameter* SunDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDirection, -2400, -160);
	UMaterialExpressionCollectionParameter* SunSizeParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunSize, -2400, -80);
	UMaterialExpressionCollectionParameter* MoonDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonDirection, -2400, 20);
	UMaterialExpressionCollectionParameter* MoonColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonColor, -2400, 180);
	UMaterialExpressionCollectionParameter* MoonPhaseParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonPhase, -2400, 340);
	UMaterialExpressionCollectionParameter* MoonSizeParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonSize, -2400, 410);
	UMaterialExpressionCollectionParameter* NightFactorParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NightFactor, -2400, 480);
	UMaterialExpressionCollectionParameter* MilkyWayIntParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MilkyWayIntensity, -2400, 780);
	UMaterialExpressionCollectionParameter* StarIntParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StarfieldIntensity, -2400, 920);
	UMaterialExpressionCollectionParameter* RainbowIntParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_RainbowIntensity, -2400, 1060);
	UMaterialExpressionCollectionParameter* CloudCovParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudCoverage, -2400, 1200);
	UMaterialExpressionCollectionParameter* CloudLightAttenParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudLightAttenuation, -2400, 1270);
	UMaterialExpressionCollectionParameter* CirrusCovParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CirrusCoverage, -2400, 1340);
	UMaterialExpressionCollectionParameter* CumulusWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CumulusWeight, -2400, 1480);
	UMaterialExpressionCollectionParameter* ToweringWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_ToweringWeight, -2400, 1620);
	UMaterialExpressionCollectionParameter* MackerelWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MackerelWeight, -2400, 1760);
	UMaterialExpressionCollectionParameter* StratusWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StratusWeight, -2400, 1900);
	UMaterialExpressionCollectionParameter* AnvilWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_AnvilStormWeight, -2400, 1970);
	UMaterialExpressionCollectionParameter* LenticularWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LenticularWeight, -2400, 2040);
	UMaterialExpressionCollectionParameter* PaintedOpacityParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_PaintedCloudOpacity, -2400, 2110);
	UMaterialExpressionCollectionParameter* CloudDriftParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudWindDrift, -2400, 2180);
	UMaterialExpressionCollectionParameter* CloudScaleParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudScaleMultiplier, -2400, 2320);
	UMaterialExpressionCollectionParameter* CloudSeedParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudVariationSeed, -2400, 2390);
	UMaterialExpressionCollectionParameter* CloudShapeWarpParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudShapeWarp, -2400, 2460);
	UMaterialExpressionCollectionParameter* CloudTintRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudTint, -2400, 2540);
	UMaterialExpressionCollectionParameter* NightCloudVisParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NightCloudVisibility, -2400, 2680);
	UMaterialExpressionCollectionParameter* SkyboxBlendParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxBlend, -2400, 2820);
	UMaterialExpressionCollectionParameter* SkyboxExposureParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxExposure, -2400, 2960);
	UMaterialExpressionCollectionParameter* SkyboxRotRadParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxRotationRad, -2400, 3100);

	UMaterialExpressionComponentMask* SunDirRGB = AddMaterialComponentMask(Mat, SunDirRaw, true, true, true, false, -2140, -160);
	UMaterialExpressionComponentMask* MoonDirRGB = AddMaterialComponentMask(Mat, MoonDirRaw, true, true, true, false, -2140, 20);
	UMaterialExpressionComponentMask* MoonColorRGB = AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -2140, 180);
	UMaterialExpressionComponentMask* CloudTintRGB = AddMaterialComponentMask(Mat, CloudTintRaw, true, true, true, false, -2140, 2540);

	// 1. Physical Sky Atmosphere Base + Single Aligned Physical Sun Disk (LightIndex = 0, locked to Scene.AtmosphereLights[0])
	UMaterialExpressionSkyAtmosphereViewLuminance* SkyAtmos =
		AddMaterialExpression<UMaterialExpressionSkyAtmosphereViewLuminance>(Mat, -420, -760);

	UMaterialExpressionClamp* SunSizeClamped = AddMaterialExpression<UMaterialExpressionClamp>(Mat, -1260, -640);
	SunSizeClamped->Input.Connect(0, SunSizeParam);
	SunSizeClamped->MinDefault = 0.2f;
	SunSizeClamped->MaxDefault = 5.0f;

	UMaterialExpressionMultiply* SunDiskDiameterDeg = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -1040, -640);
	SunDiskDiameterDeg->A.Connect(0, SunSizeClamped);
	SunDiskDiameterDeg->ConstB = 1.4f;

	UMaterialExpressionSkyAtmosphereLightDiskLuminance* SunDiskLum =
		AddMaterialExpression<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(Mat, -720, -640);
	SunDiskLum->LightIndex = 0;
	SunDiskLum->DiskAngularDiameterOverride.Connect(0, SunDiskDiameterDeg);

	// 2. Textured Moon Disc with scalable JW_MoonSize (0.2..5.0) and crisp phase shading (zero dark ball)
	const FCustomPinArg MoonUVInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("MoonSize"), MoonSizeParam, 0 }
	};
	UMaterialExpressionCustom* MoonUVExpr = AddCustomExpression(
		Mat, TEXT("MoonDiscUV"), CMOT_Float3, GMoonDiscUVHLSL, MoonUVInputs, -1520, 40);
	UMaterialExpressionComponentMask* MoonUV2 = AddMaterialComponentMask(Mat, MoonUVExpr, true, true, false, false, -1260, 40);
	UMaterialExpressionTextureSample* MoonTexSample = AddTextureSample(Mat, MoonTex, MoonUV2, 0, -1040, 40);

	const FCustomPinArg MoonShadeInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("MoonUV"), MoonUVExpr, 0 },
		{ TEXT("MoonTex"), MoonTexSample, 0 },
		{ TEXT("MoonColor"), MoonColorRGB, 0 },
		{ TEXT("MoonPhase"), MoonPhaseParam, 0 },
		{ TEXT("MoonSize"), MoonSizeParam, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 }
	};
	UMaterialExpressionCustom* MoonShadeExpr = AddCustomExpression(
		Mat, TEXT("MoonShade"), CMOT_Float4, GMoonShadeHLSL, MoonShadeInputs, -680, 80);
	UMaterialExpressionComponentMask* MoonRGB = AddMaterialComponentMask(Mat, MoonShadeExpr, true, true, true, false, -400, 40);
	UMaterialExpressionComponentMask* MoonOcc = AddMaterialComponentMask(Mat, MoonShadeExpr, false, false, false, true, -400, 180);

	// 3. 100% Procedural Starry Night (3D unit-sphere hash stars + Milky Way FBM + dust lanes + shooting stars)
	const FCustomPinArg StarryInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("Time"), TimeExpr, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("StarIntensity"), StarIntParam, 0 },
		{ TEXT("MilkyWayIntensity"), MilkyWayIntParam, 0 }
	};
	UMaterialExpressionCustom* ProceduralStarsExpr = AddCustomExpression(
		Mat, TEXT("ProceduralStarryNight"), CMOT_Float3, GProceduralStarryNightHLSL, StarryInputs, -420, -480);

	// 4. Optional Equirectangular Skybox Texture Parameter (blended over procedural sky base by JW_SkyboxBlend)
	const FCustomPinArg SkyboxUVInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SkyboxRotRad"), SkyboxRotRadParam, 0 }
	};
	UMaterialExpressionCustom* SkyboxUVExpr = AddCustomExpression(
		Mat, TEXT("SkyboxEquirectUV"), CMOT_Float2, GSkyboxEquirectUVHLSL, SkyboxUVInputs, -1520, -240);
	UMaterialExpressionTextureSampleParameter2D* OptionalSkyboxSample = AddTextureSampleParameter2D(
		Mat, TEXT("OptionalSkyboxTexture"), DefaultSkyboxTex, SkyboxUVExpr, 0, -1180, -240, TEXT("Skybox"));
	// Explicit MipLevel 0 prevents 1px vertical seam artifacts where atan2 wraps U from 1 to 0.
	OptionalSkyboxSample->MipValueMode = TMVM_MipLevel;
	OptionalSkyboxSample->ConstMipValue = 0;

	// 5. Double Rainbow (primary ~42 deg + inverted secondary ~51 deg)
	const FCustomPinArg RainbowInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("Intensity"), RainbowIntParam, 0 }
	};
	UMaterialExpressionCustom* RainbowExpr = AddCustomExpression(
		Mat, TEXT("DoubleRainbow"), CMOT_Float3, GDoubleRainbowHLSL, RainbowInputs, -420, 420);

	// 6. Simultaneous 7-Layer Domain-Warped Painted Cloud Projections (4 texture objects total -> D3D11/SM6 safe)
	UMaterialExpressionTextureObject* CumulusTexObj = AddTextureObject(Mat, CumulusTex, -1220, 1280);
	UMaterialExpressionTextureObject* CirrusTexObj = AddTextureObject(Mat, CirrusTex, -1220, 1520);
	UMaterialExpressionTextureObject* AnvilTexObj = AddTextureObject(Mat, AnvilTex, -1220, 1760);
	UMaterialExpressionTextureObject* LenticularTexObj = AddTextureObject(Mat, LenticularTex, -1220, 2000);

	const FCustomPinArg CloudShadeInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("CumulusTex"), CumulusTexObj, 0 },
		{ TEXT("CirrusTex"), CirrusTexObj, 0 },
		{ TEXT("AnvilTex"), AnvilTexObj, 0 },
		{ TEXT("LenticularTex"), LenticularTexObj, 0 },
		{ TEXT("CloudCoverage"), CloudCovParam, 0 },
		{ TEXT("CloudLightAttenuation"), CloudLightAttenParam, 0 },
		{ TEXT("CumulusWeight"), CumulusWeightParam, 0 },
		{ TEXT("ToweringWeight"), ToweringWeightParam, 0 },
		{ TEXT("MackerelWeight"), MackerelWeightParam, 0 },
		{ TEXT("CirrusCoverage"), CirrusCovParam, 0 },
		{ TEXT("StratusWeight"), StratusWeightParam, 0 },
		{ TEXT("AnvilStormWeight"), AnvilWeightParam, 0 },
		{ TEXT("LenticularWeight"), LenticularWeightParam, 0 },
		{ TEXT("CloudDrift"), CloudDriftParam, 0 },
		{ TEXT("CloudScale"), CloudScaleParam, 0 },
		{ TEXT("CloudVariationSeed"), CloudSeedParam, 0 },
		{ TEXT("CloudShapeWarp"), CloudShapeWarpParam, 0 },
		{ TEXT("CloudTint"), CloudTintRGB, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("NightCloudVis"), NightCloudVisParam, 0 }
	};
	UMaterialExpressionCustom* CloudsShadeExpr = AddCustomExpression(
		Mat, TEXT("BackdropMultiClouds"), CMOT_Float4, GBackdropCloudsShadeHLSL, CloudShadeInputs, -420, 1680);

	// Final Composite -> EmissiveColor (single aligned physical sun disk; smooth overcast desaturation & brooding storm deck at high Storminess)
	static constexpr const TCHAR* CompositeHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"float Night = saturate(NightFactor);\n"
		"float DayAmt = 1.0 - Night;\n"
		"float Storminess = saturate(CloudLightAttenuation);\n"
		"float StormCurve = smoothstep(0.05, 1.0, Storminess);\n"
		"float StormSkyDim = lerp(1.0, 0.52, StormCurve * DayAmt);\n"
		"float StormSunVis = pow(max(1.0 - StormCurve, 0.0), 2.2);\n"
		"float3 PhysSky = max(SkyAtmos, 0.0) + max(SunDiskLum, 0.0) * (DayAmt * StormSunVis);\n"
		"if (StormCurve > 0.001)\n"
		"{\n"
		"    float Elev = saturate(D.z);\n"
		"    float Lum = dot(PhysSky, float3(0.2126, 0.7152, 0.0722));\n"
		"    float3 Desat = float3(Lum, Lum, Lum) * float3(0.90, 0.94, 1.02);\n"
		"    float3 StormZen = lerp(float3(0.07, 0.09, 0.13), float3(0.012, 0.016, 0.028), Night);\n"
		"    float3 StormHor = lerp(float3(0.19, 0.22, 0.27), float3(0.028, 0.036, 0.058), Night);\n"
		"    float3 OvercastGrad = lerp(StormHor, StormZen, pow(Elev, 0.62));\n"
		"    float2 P = D.xy / max(D.z + 0.18, 0.18);\n"
		"    float W1 = sin(P.x * 2.1 + cos(P.y * 1.9 + Time * 0.04)) * 0.5 + 0.5;\n"
		"    float W2 = cos(P.y * 3.7 - sin(P.x * 3.1 - Time * 0.05)) * 0.5 + 0.5;\n"
		"    float3 OvercastDeck = OvercastGrad * lerp(0.76, 1.24, saturate(W1 * 0.62 + W2 * 0.38));\n"
		"    float3 Dimmed = lerp(PhysSky, Desat, StormCurve * 0.72) * StormSkyDim;\n"
		"    PhysSky = lerp(Dimmed, OvercastDeck, StormCurve * 0.84 * saturate(D.z * 6.0 + 0.25));\n"
		"}\n"
		"float3 SkyBase = PhysSky + Stars * (saturate(1.0 - MoonOcc) * lerp(1.0, 0.10, StormCurve));\n"
		"float3 OptBox = SkyboxRGB * max(SkyboxExposure, 0.0);\n"
		"float3 Blended = lerp(SkyBase, OptBox, saturate(SkyboxBlend)) + MoonRGB * lerp(1.0, 0.25, StormCurve) + Rainbow * (1.0 - StormCurve * 0.85);\n"
		"float EffCloudOpacity = max(saturate(PaintedCloudOpacity), StormCurve * 0.78);\n"
		"return lerp(Blended, Clouds.rgb, saturate(Clouds.a * EffCloudOpacity));"
	);
	const FCustomPinArg CompositeInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("Time"), TimeExpr, 0 },
		{ TEXT("SkyAtmos"), SkyAtmos, 0 },
		{ TEXT("SunDiskLum"), SunDiskLum, 0 },
		{ TEXT("Stars"), ProceduralStarsExpr, 0 },
		{ TEXT("MoonOcc"), MoonOcc, 0 },
		{ TEXT("SkyboxRGB"), OptionalSkyboxSample, 0 },
		{ TEXT("SkyboxBlend"), SkyboxBlendParam, 0 },
		{ TEXT("SkyboxExposure"), SkyboxExposureParam, 0 },
		{ TEXT("MoonRGB"), MoonRGB, 0 },
		{ TEXT("Rainbow"), RainbowExpr, 0 },
		{ TEXT("Clouds"), CloudsShadeExpr, 0 },
		{ TEXT("PaintedCloudOpacity"), PaintedOpacityParam, 0 },
		{ TEXT("CloudLightAttenuation"), CloudLightAttenParam, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 }
	};
	UMaterialExpressionCustom* FinalExpr = AddCustomExpression(
		Mat, TEXT("SkyBackdropComposite"), CMOT_Float3, CompositeHLSL, CompositeInputs, 160, -40);

	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, FinalExpr);

#if WITH_EDITOR
	Mat->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Mat, PackageName) ? Mat : nullptr;
}

UMaterial* UJWeatherStarterContentCommandlet::CreateAnimeSkyMaterial(
	const FString& MountPath,
	UMaterialParameterCollection* SourceMPC,
	UTexture2D* /*CumulusTex*/,
	UTexture2D* /*CirrusTex*/,
	UTexture2D* /*AnvilTex*/,
	UTexture2D* /*LenticularTex*/,
	UTexture2D* /*MoonTex*/,
	UTexture2D* DefaultSkyboxTex)
{
	const FString PackageName = MountPath + TEXT("/Materials/M_JWeather_AnimeSky");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterial* Mat = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterial>(Package, TEXT("M_JWeather_AnimeSky"));
	if (!Mat)
	{
		return nullptr;
	}

	Mat->SetShadingModel(MSM_Unlit);
	Mat->TwoSided = true;
	Mat->BlendMode = BLEND_Opaque;
	Mat->bIsSky = true;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Mat->GetExpressionCollection().Empty();
	Mat->GetEditorOnlyData()->EmissiveColor.Expression = nullptr;

	// Outward view ray (-CameraVectorWS normalized)
	UMaterialExpressionCameraVectorWS* CamVec = AddMaterialExpression<UMaterialExpressionCameraVectorWS>(Mat, -2600, -900);
	UMaterialExpressionMultiply* NegCamVec = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -2380, -900);
	NegCamVec->A.Connect(0, CamVec);
	NegCamVec->ConstB = -1.0f;
	UMaterialExpressionNormalize* Ray = AddMaterialExpression<UMaterialExpressionNormalize>(Mat, -2180, -900);
	Ray->VectorInput.Connect(0, NegCamVec);

	UMaterialExpressionTime* TimeExpr = AddMaterialExpression<UMaterialExpressionTime>(Mat, -2600, 1280);
	TimeExpr->bIgnorePause = false;

	// Physical sky luminance & aligned physical sun disk (used ONLY when SkyStyle == Physical so Physical Sky + Procedural Clouds has 1 aligned sun!)
	UMaterialExpressionSkyAtmosphereViewLuminance* SkyAtmos =
		AddMaterialExpression<UMaterialExpressionSkyAtmosphereViewLuminance>(Mat, -2180, -1100);
	UMaterialExpressionCollectionParameter* SunSizeScaleParamEarly =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunSize, -2600, -1240);
	UMaterialExpressionClamp* AnimeSunSizeClamped = AddMaterialExpression<UMaterialExpressionClamp>(Mat, -2380, -1240);
	AnimeSunSizeClamped->Input.Connect(0, SunSizeScaleParamEarly);
	AnimeSunSizeClamped->MinDefault = 0.2f;
	AnimeSunSizeClamped->MaxDefault = 5.0f;
	UMaterialExpressionMultiply* AnimeSunDiskDiam = AddMaterialExpression<UMaterialExpressionMultiply>(Mat, -2180, -1240);
	AnimeSunDiskDiam->A.Connect(0, AnimeSunSizeClamped);
	AnimeSunDiskDiam->ConstB = 1.4f;
	UMaterialExpressionSkyAtmosphereLightDiskLuminance* AnimeSunDiskLum =
		AddMaterialExpression<UMaterialExpressionSkyAtmosphereLightDiskLuminance>(Mat, -1960, -1240);
	AnimeSunDiskLum->LightIndex = 0;
	AnimeSunDiskLum->DiskAngularDiameterOverride.Connect(0, AnimeSunDiskDiam);

	// Global Sky & Scene MPC parameters
	UMaterialExpressionCollectionParameter* ZenithRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_ZenithColor, -2600, -760);
	UMaterialExpressionCollectionParameter* MiddleRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MiddleSkyColor, -2600, -640);
	UMaterialExpressionCollectionParameter* HorizonRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_HorizonColor, -2600, -520);
	UMaterialExpressionCollectionParameter* NadirRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NadirColor, -2600, -400);
	UMaterialExpressionCollectionParameter* SkyStyleParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyStyle, -2600, -280);
	UMaterialExpressionCollectionParameter* HorizonExpParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_HorizonExponent, -2600, -180);
	UMaterialExpressionCollectionParameter* SkyBandCountParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyBandCount, -2600, -80);
	UMaterialExpressionCollectionParameter* SkyBandSoftParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyBandSoftness, -2600, 20);
	UMaterialExpressionCollectionParameter* GradPosAParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_GradientPosA, -2600, 120);
	UMaterialExpressionCollectionParameter* GradPosBParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_GradientPosB, -2600, 220);
	UMaterialExpressionCollectionParameter* GradSoftParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_GradientSoftness, -2600, 320);

	UMaterialExpressionCollectionParameter* SunDirRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDirection, -2600, 440);
	UMaterialExpressionCollectionParameter* SunDiscIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscIntensity, -2600, 540);
	UMaterialExpressionCollectionParameter* SunSizeParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscSize, -2600, 640);
	UMaterialExpressionCollectionParameter* SunSizeScaleParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunSize, -2600, 740);
	UMaterialExpressionCollectionParameter* SunSharpParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscSharpness, -2600, 840);
	UMaterialExpressionCollectionParameter* SunColorRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDiscColor, -2600, 940);
	UMaterialExpressionCollectionParameter* SunGlowColorRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunGlowColor, -2600, 1040);
	UMaterialExpressionCollectionParameter* SunHaloIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunHaloIntensity, -2600, 1140);
	UMaterialExpressionCollectionParameter* SunGlowIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunGlowIntensity, -2600, 1240);

	UMaterialExpressionCollectionParameter* MoonDirRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonDirection, -2600, 1400);
	UMaterialExpressionCollectionParameter* MoonColorRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonColor, -2600, 1520);
	UMaterialExpressionCollectionParameter* MoonPhaseParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonPhase, -2600, 1640);
	UMaterialExpressionCollectionParameter* MoonSizeParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonSize, -2600, 1740);
	UMaterialExpressionCollectionParameter* NightFactorParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NightFactor, -2600, 1840);
	UMaterialExpressionCollectionParameter* MilkyWayIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MilkyWayIntensity, -2600, 1940);
	UMaterialExpressionCollectionParameter* StarIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StarfieldIntensity, -2600, 2040);
	UMaterialExpressionCollectionParameter* RainbowIntParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_RainbowIntensity, -2600, 2140);
	UMaterialExpressionCollectionParameter* CloudLightAttenParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudLightAttenuation, -2600, 2240);
	UMaterialExpressionCollectionParameter* LightningFlashParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LightningFlash, -2600, 2340);
	UMaterialExpressionCollectionParameter* LightningColorRaw = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LightningColor, -2600, 2440);
	UMaterialExpressionCollectionParameter* UseProcLayersParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_UseProceduralCloudLayers, -2600, 2540);
	UMaterialExpressionCollectionParameter* RenderModeParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudRenderMode, -2600, 2640);
	UMaterialExpressionCollectionParameter* WeatherTimeParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_WeatherTimeSeconds, -2600, 2740);
	UMaterialExpressionCollectionParameter* SkyboxBlendParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxBlend, -2600, 2860);
	UMaterialExpressionCollectionParameter* SkyboxExposureParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxExposure, -2600, 2960);
	UMaterialExpressionCollectionParameter* SkyboxRotRadParam = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SkyboxRotationRad, -2600, 3060);

	UMaterialExpressionComponentMask* ZenithColor = AddMaterialComponentMask(Mat, ZenithRaw, true, true, true, false, -2300, -760);
	UMaterialExpressionComponentMask* MiddleColor = AddMaterialComponentMask(Mat, MiddleRaw, true, true, true, false, -2300, -640);
	UMaterialExpressionComponentMask* HorizonColor = AddMaterialComponentMask(Mat, HorizonRaw, true, true, true, false, -2300, -520);
	UMaterialExpressionComponentMask* NadirColor = AddMaterialComponentMask(Mat, NadirRaw, true, true, true, false, -2300, -400);
	UMaterialExpressionComponentMask* SunDirRGB = AddMaterialComponentMask(Mat, SunDirRaw, true, true, true, false, -2300, 440);
	UMaterialExpressionComponentMask* SunDiscColor = AddMaterialComponentMask(Mat, SunColorRaw, true, true, true, false, -2300, 940);
	UMaterialExpressionComponentMask* SunGlowColor = AddMaterialComponentMask(Mat, SunGlowColorRaw, true, true, true, false, -2300, 1040);
	UMaterialExpressionComponentMask* MoonDirRGB = AddMaterialComponentMask(Mat, MoonDirRaw, true, true, true, false, -2300, 1400);
	UMaterialExpressionComponentMask* MoonColorRGB = AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -2300, 1520);
	UMaterialExpressionComponentMask* LightningColorRGB = AddMaterialComponentMask(Mat, LightningColorRaw, true, true, true, false, -2300, 2440);

	// 1. 100% Procedural Sky Base supporting all 7 Sky Styles (via /Plugin/JWeather/Private/JWeatherProceduralSky.ush)
	static const TCHAR* SkyIncludes[] = { TEXT("/Plugin/JWeather/Private/JWeatherProceduralSky.ush") };
	static constexpr const TCHAR* CallProceduralSkyHLSL = TEXT(
		"return JW_EvalProceduralSky(\n"
		"    Ray, SkyAtmos, SkyAtmosSunDisk, SunDir,\n"
		"    HorizonColor, MiddleColor, ZenithColor, NadirColor,\n"
		"    SunDiscColor, SunGlowColor,\n"
		"    SkyStyle, HorizonExp, SkyBandCount, SkyBandSoftness,\n"
		"    GradPosA, GradPosB, GradSoftness,\n"
		"    SunDiscInt, SunDiscSize, SunSizeScale, SunSharpness,\n"
		"    SunHaloInt, SunGlowInt,\n"
		"    NightFactor, Storminess, WeatherTime);"
	);
	const FCustomPinArg SkyBaseInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SkyAtmos"), SkyAtmos, 0 },
		{ TEXT("SkyAtmosSunDisk"), AnimeSunDiskLum, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("HorizonColor"), HorizonColor, 0 },
		{ TEXT("MiddleColor"), MiddleColor, 0 },
		{ TEXT("ZenithColor"), ZenithColor, 0 },
		{ TEXT("NadirColor"), NadirColor, 0 },
		{ TEXT("SunDiscColor"), SunDiscColor, 0 },
		{ TEXT("SunGlowColor"), SunGlowColor, 0 },
		{ TEXT("SkyStyle"), SkyStyleParam, 0 },
		{ TEXT("HorizonExp"), HorizonExpParam, 0 },
		{ TEXT("SkyBandCount"), SkyBandCountParam, 0 },
		{ TEXT("SkyBandSoftness"), SkyBandSoftParam, 0 },
		{ TEXT("GradPosA"), GradPosAParam, 0 },
		{ TEXT("GradPosB"), GradPosBParam, 0 },
		{ TEXT("GradSoftness"), GradSoftParam, 0 },
		{ TEXT("SunDiscInt"), SunDiscIntParam, 0 },
		{ TEXT("SunDiscSize"), SunSizeParam, 0 },
		{ TEXT("SunSizeScale"), SunSizeScaleParam, 0 },
		{ TEXT("SunSharpness"), SunSharpParam, 0 },
		{ TEXT("SunHaloInt"), SunHaloIntParam, 0 },
		{ TEXT("SunGlowInt"), SunGlowIntParam, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("Storminess"), CloudLightAttenParam, 0 },
		{ TEXT("WeatherTime"), WeatherTimeParam, 0 }
	};
	UMaterialExpressionCustom* SkyBaseExpr = AddCustomExpression(
		Mat, TEXT("ProceduralSky7Styles"), CMOT_Float3, CallProceduralSkyHLSL, SkyBaseInputs, -680, -680, SkyIncludes);

	// 2. 100% Procedural Moon Disc (zero moon texture!)
	static constexpr const TCHAR* CallProceduralMoonHLSL = TEXT(
		"float RayLen = length(Ray);\n"
		"float3 D = (RayLen > 1e-5) ? (Ray / RayLen) : float3(0.0, 0.0, 1.0);\n"
		"return JW_EvalProceduralMoon(D, MoonDir, MoonColor, MoonPhase, MoonSize, NightFactor, (int)floor(SkyStyle + 0.5));"
	);
	const FCustomPinArg MoonInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("MoonColor"), MoonColorRGB, 0 },
		{ TEXT("MoonPhase"), MoonPhaseParam, 0 },
		{ TEXT("MoonSize"), MoonSizeParam, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("SkyStyle"), SkyStyleParam, 0 }
	};
	UMaterialExpressionCustom* MoonShadeExpr = AddCustomExpression(
		Mat, TEXT("ProceduralMoon"), CMOT_Float4, CallProceduralMoonHLSL, MoonInputs, -680, 620, SkyIncludes);
	UMaterialExpressionComponentMask* MoonRGB = AddMaterialComponentMask(Mat, MoonShadeExpr, true, true, true, false, -420, 580);
	UMaterialExpressionComponentMask* MoonOcc = AddMaterialComponentMask(Mat, MoonShadeExpr, false, false, false, true, -420, 720);

	// 3. 100% Procedural Starry Night
	const FCustomPinArg StarryInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("Time"), TimeExpr, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("StarIntensity"), StarIntParam, 0 },
		{ TEXT("MilkyWayIntensity"), MilkyWayIntParam, 0 }
	};
	UMaterialExpressionCustom* ProceduralStarsExpr = AddCustomExpression(
		Mat, TEXT("ProceduralStarryNight"), CMOT_Float3, GProceduralStarryNightHLSL, StarryInputs, -680, -240);

	// 4. Optional Equirectangular Skybox Texture Parameter (only blended when SkyboxBlend > 0)
	const FCustomPinArg SkyboxUVInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SkyboxRotRad"), SkyboxRotRadParam, 0 }
	};
	UMaterialExpressionCustom* SkyboxUVExpr = AddCustomExpression(
		Mat, TEXT("SkyboxEquirectUV"), CMOT_Float2, GSkyboxEquirectUVHLSL, SkyboxUVInputs, -1580, -80);
	UMaterialExpressionTextureSampleParameter2D* OptionalSkyboxSample = AddTextureSampleParameter2D(
		Mat, TEXT("OptionalSkyboxTexture"), DefaultSkyboxTex, SkyboxUVExpr, 0, -1240, -80, TEXT("Skybox"));
	OptionalSkyboxSample->MipValueMode = TMVM_MipLevel;
	OptionalSkyboxSample->ConstMipValue = 0;

	// 5. 100% Procedural Double Rainbow
	const FCustomPinArg RainbowInputs[] = {
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("Intensity"), RainbowIntParam, 0 }
	};
	UMaterialExpressionCustom* RainbowExpr = AddCustomExpression(
		Mat, TEXT("DoubleRainbow"), CMOT_Float3, GDoubleRainbowHLSL, RainbowInputs, -680, 1080);

	// 6. Runtime CA & Voxel Simulation Data Buffers (neutral 1x1 engine fallback, live-populated by CPU CA/Voxel sims)
	UTexture2D* NeutralDataFallback = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	if (!NeutralDataFallback)
	{
		NeutralDataFallback = DefaultSkyboxTex;
	}
	UMaterialExpressionTextureObjectParameter* CABufferParam = AddTextureObjectParameter(
		Mat, TEXT("CloudCABuffer"), NeutralDataFallback, -1720, 1800, TEXT("ProceduralSimBuffers"));
	UMaterialExpressionScalarParameter* CABufferValidParam = AddScalarParameter(
		Mat, TEXT("CloudCABufferValid"), 0.0f, -1720, 1980, TEXT("ProceduralSimBuffers"));
	UMaterialExpressionTextureObjectParameter* VoxelBufferParam = AddTextureObjectParameter(
		Mat, TEXT("CloudVoxelBuffer"), NeutralDataFallback, -1720, 2140, TEXT("ProceduralSimBuffers"));
	UMaterialExpressionScalarParameter* VoxelBufferValidParam = AddScalarParameter(
		Mat, TEXT("CloudVoxelBufferValid"), 0.0f, -1720, 2320, TEXT("ProceduralSimBuffers"));

	// 7. Single-loop 4-Layer 100% Procedural Cloud Stack (keeps compiled HLSL compact & fast on both SM5 and SM6!)
	static const TCHAR* CloudIncludes[] = { TEXT("/Plugin/JWeather/Private/JWeatherProceduralClouds.ush") };
	static constexpr const TCHAR* CallCloudStackHLSL = TEXT(
		"float StormCurve = smoothstep(0.05, 1.0, saturate(Storminess));\n"
		"float3 Behind = SkyBase + Stars * (saturate(1.0 - MoonOcc) * lerp(1.0, 0.10, StormCurve));\n"
		"float3 OptBox = SkyboxRGB * max(SkyboxExposure, 0.0);\n"
		"float3 Result = lerp(Behind, OptBox, saturate(SkyboxBlend)) + MoonRGB * lerp(1.0, 0.25, StormCurve) + Rainbow * (1.0 - StormCurve * 0.85);\n"
		"[branch] if (UseProcLayers > 0.5)\n"
		"{\n"
		"    float4 MetaArr[4]    = { L0_Meta,    L1_Meta,    L2_Meta,    L3_Meta };\n"
		"    float4 ShapeAArr[4]  = { L0_ShapeA,  L1_ShapeA,  L2_ShapeA,  L3_ShapeA };\n"
		"    float4 ShapeBArr[4]  = { L0_ShapeB,  L1_ShapeB,  L2_ShapeB,  L3_ShapeB };\n"
		"    float4 ShapeCArr[4]  = { L0_ShapeC,  L1_ShapeC,  L2_ShapeC,  L3_ShapeC };\n"
		"    float4 ShadeAArr[4]  = { L0_ShadeA,  L1_ShadeA,  L2_ShadeA,  L3_ShadeA };\n"
		"    float4 ShadeBArr[4]  = { L0_ShadeB,  L1_ShadeB,  L2_ShadeB,  L3_ShadeB };\n"
		"    float4 MotionArr[4]  = { L0_Motion,  L1_Motion,  L2_Motion,  L3_Motion };\n"
		"    float4 ColLitArr[4]  = { L0_ColLit,  L1_ColLit,  L2_ColLit,  L3_ColLit };\n"
		"    float4 ColMidArr[4]  = { L0_ColMid,  L1_ColMid,  L2_ColMid,  L3_ColMid };\n"
		"    float4 ColShadArr[4] = { L0_ColShad, L1_ColShad, L2_ColShad, L3_ColShad };\n"
		"    float4 ColOutArr[4]  = { L0_ColOut,  L1_ColOut,  L2_ColOut,  L3_ColOut };\n"
		"    float4 ColRimArr[4]  = { L0_ColRim,  L1_ColRim,  L2_ColRim,  L3_ColRim };\n"
		"    [loop]\n"
		"    for (int li = 0; li < 4; li++)\n"
		"    {\n"
		"        [branch] if (MetaArr[li].x > 0.5 && ShapeCArr[li].w > 0.001)\n"
		"        {\n"
		"            float4 LayerRGBA = JW_EvalProceduralCloudLayer(\n"
		"                Ray, SunDir, MoonDir, NightFactor, Storminess,\n"
		"                LightningFlash, LightningColor, RenderMode,\n"
		"                MetaArr[li], ShapeAArr[li], ShapeBArr[li], ShapeCArr[li],\n"
		"                ShadeAArr[li], ShadeBArr[li], MotionArr[li],\n"
		"                ColLitArr[li], ColMidArr[li], ColShadArr[li], ColOutArr[li], ColRimArr[li],\n"
		"                CABuffer, CABufferSampler, CABufferValid,\n"
		"                VoxelBuffer, VoxelBufferSampler, VoxelBufferValid);\n"
		"            Result = lerp(Result, LayerRGBA.rgb, saturate(LayerRGBA.a));\n"
		"        }\n"
		"    }\n"
		"}\n"
		"else if (StormCurve > 0.001)\n"
		"{\n"
		"    float3 D = normalize(Ray);\n"
		"    float Horizon = smoothstep(0.02, 0.22, D.z);\n"
		"    float2 P = D.xy / max(D.z + 0.16, 0.16);\n"
		"    float N = JW_CloudFbm3D(float3(P * 0.65, 0.45));\n"
		"    float DeckA = smoothstep(lerp(0.68, 0.22, StormCurve), lerp(0.88, 0.62, StormCurve), N) * StormCurve * 0.85 * Horizon;\n"
		"    float3 StormCol = lerp(lerp(float3(0.09, 0.11, 0.16), float3(0.30, 0.34, 0.42), N), float3(0.03, 0.04, 0.08), saturate(NightFactor));\n"
		"    Result = lerp(Result, StormCol, DeckA);\n"
		"}\n"
		"return Result;"
	);

	TArray<FCustomPinArg> StackInputs = {
		{ TEXT("SkyBase"), SkyBaseExpr, 0 },
		{ TEXT("Stars"), ProceduralStarsExpr, 0 },
		{ TEXT("MoonOcc"), MoonOcc, 0 },
		{ TEXT("SkyboxRGB"), OptionalSkyboxSample, 0 },
		{ TEXT("SkyboxBlend"), SkyboxBlendParam, 0 },
		{ TEXT("SkyboxExposure"), SkyboxExposureParam, 0 },
		{ TEXT("MoonRGB"), MoonRGB, 0 },
		{ TEXT("Rainbow"), RainbowExpr, 0 },
		{ TEXT("UseProcLayers"), UseProcLayersParam, 0 },
		{ TEXT("Ray"), Ray, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("Storminess"), CloudLightAttenParam, 0 },
		{ TEXT("LightningFlash"), LightningFlashParam, 0 },
		{ TEXT("LightningColor"), LightningColorRGB, 0 },
		{ TEXT("RenderMode"), RenderModeParam, 0 },
		{ TEXT("CABuffer"), CABufferParam, 0 },
		{ TEXT("CABufferValid"), CABufferValidParam, 0 },
		{ TEXT("VoxelBuffer"), VoxelBufferParam, 0 },
		{ TEXT("VoxelBufferValid"), VoxelBufferValidParam, 0 }
	};

	static const TCHAR* LayerPinNames[FJWeatherMPCParams::MaxGPUCloudLayers][12] = {
		{ TEXT("L0_Meta"), TEXT("L0_ShapeA"), TEXT("L0_ShapeB"), TEXT("L0_ShapeC"), TEXT("L0_ShadeA"), TEXT("L0_ShadeB"), TEXT("L0_Motion"), TEXT("L0_ColLit"), TEXT("L0_ColMid"), TEXT("L0_ColShad"), TEXT("L0_ColOut"), TEXT("L0_ColRim") },
		{ TEXT("L1_Meta"), TEXT("L1_ShapeA"), TEXT("L1_ShapeB"), TEXT("L1_ShapeC"), TEXT("L1_ShadeA"), TEXT("L1_ShadeB"), TEXT("L1_Motion"), TEXT("L1_ColLit"), TEXT("L1_ColMid"), TEXT("L1_ColShad"), TEXT("L1_ColOut"), TEXT("L1_ColRim") },
		{ TEXT("L2_Meta"), TEXT("L2_ShapeA"), TEXT("L2_ShapeB"), TEXT("L2_ShapeC"), TEXT("L2_ShadeA"), TEXT("L2_ShadeB"), TEXT("L2_Motion"), TEXT("L2_ColLit"), TEXT("L2_ColMid"), TEXT("L2_ColShad"), TEXT("L2_ColOut"), TEXT("L2_ColRim") },
		{ TEXT("L3_Meta"), TEXT("L3_ShapeA"), TEXT("L3_ShapeB"), TEXT("L3_ShapeC"), TEXT("L3_ShadeA"), TEXT("L3_ShadeB"), TEXT("L3_Motion"), TEXT("L3_ColLit"), TEXT("L3_ColMid"), TEXT("L3_ColShad"), TEXT("L3_ColOut"), TEXT("L3_ColRim") }
	};
	static const TCHAR* Suffixes[12] = {
		TEXT("Meta"), TEXT("ShapeA"), TEXT("ShapeB"), TEXT("ShapeC"),
		TEXT("ShadeA"), TEXT("ShadeB"), TEXT("Motion"),
		TEXT("ColLit"), TEXT("ColMid"), TEXT("ColShad"), TEXT("ColOut"), TEXT("ColRim")
	};

	for (int32 LayerIdx = 0; LayerIdx < FJWeatherMPCParams::MaxGPUCloudLayers; ++LayerIdx)
	{
		const int32 BaseY = 1600 + LayerIdx * 620;
		for (int32 p = 0; p < 12; ++p)
		{
			auto* ParamExpr = AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::GetCloudLayerParamName(LayerIdx, Suffixes[p]), -1380, BaseY + p * 50);
			StackInputs.Add({ LayerPinNames[LayerIdx][p], ParamExpr, 0 });
		}
	}

	UMaterialExpressionCustom* FinalSkyExpr = AddCustomExpression(
		Mat, TEXT("ProceduralSkyCloudComposite"), CMOT_Float3, CallCloudStackHLSL, StackInputs, 220, 620, CloudIncludes);

	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, FinalSkyExpr);

#if WITH_EDITOR
	Mat->PostEditChange();
#endif
#endif // WITH_EDITORONLY_DATA

	return SaveAssetPackage(Package, Mat, PackageName) ? Mat : nullptr;
}

UMaterial* UJWeatherStarterContentCommandlet::CreateVolumetricCloudsMaterial(
	const FString& MountPath,
	UMaterialParameterCollection* SourceMPC)
{
	UVolumeTexture* ShapeNoiseTex = LoadObject<UVolumeTexture>(
		nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseShape128.T_VolumeNoiseShape128"));
	if (!ShapeNoiseTex)
	{
		ShapeNoiseTex = LoadObject<UVolumeTexture>(
			nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseShape64.T_VolumeNoiseShape64"));
	}
	UVolumeTexture* ErosionNoiseTex = LoadObject<UVolumeTexture>(
		nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseErosion32.T_VolumeNoiseErosion32"));

	if (!ShapeNoiseTex || !ErosionNoiseTex)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to load engine volumetric cloud 3D noise textures (Shape=%p, Erosion=%p)."), ShapeNoiseTex, ErosionNoiseTex);
		return nullptr;
	}

	const FString PackageName = MountPath + TEXT("/Materials/M_JWeather_VolumetricClouds");
	UPackage* Package = CreatePackage(*PackageName);
	if (!Package)
	{
		return nullptr;
	}

	UMaterial* Mat = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterial>(Package, TEXT("M_JWeather_VolumetricClouds"));
	if (!Mat)
	{
		return nullptr;
	}

	Mat->MaterialDomain = MD_Volume;
	Mat->BlendMode = BLEND_Additive;
	Mat->bUsedWithVolumetricCloud = true;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Mat->GetExpressionCollection().Empty();
	Mat->GetEditorOnlyData()->BaseColor.Expression = nullptr;
	Mat->GetEditorOnlyData()->SubsurfaceColor.Expression = nullptr;
	Mat->GetEditorOnlyData()->EmissiveColor.Expression = nullptr;

	// World space coordinates and cloud sample attributes
	UMaterialExpressionWorldPosition* WorldPos = AddMaterialExpression<UMaterialExpressionWorldPosition>(Mat, -2200, -560);
	WorldPos->WorldPositionShaderOffset = WPT_Default;
	UMaterialExpressionCameraPositionWS* CamPos = AddMaterialExpression<UMaterialExpressionCameraPositionWS>(Mat, -2200, -440);
	UMaterialExpressionCloudSampleAttribute* CloudSampleAttr = AddMaterialExpression<UMaterialExpressionCloudSampleAttribute>(Mat, -2200, -300);
	// Output 2 = NormAltitudeInLayer (0 bottom, 1 top), Output 3 = ShadowSampleDistance (0 primary ray, >0 shadow ray)

	// 3D noise volume textures
	UMaterialExpressionTextureObject* ShapeTexObj = AddVolumeTextureObject(Mat, ShapeNoiseTex, -1800, -140);
	UMaterialExpressionTextureObject* ErosionTexObj = AddVolumeTextureObject(Mat, ErosionNoiseTex, -1800, 40);

	// Global MPC parameter reads
	UMaterialExpressionCollectionParameter* SunDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_SunDirection, -2200, 220);
	UMaterialExpressionCollectionParameter* MoonDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonDirection, -2200, 340);
	UMaterialExpressionCollectionParameter* MoonColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonColor, -2200, 460);
	UMaterialExpressionCollectionParameter* WindDirRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_WindDirection, -2200, 580);
	UMaterialExpressionCollectionParameter* CloudTintRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudTint, -2200, 700);
	UMaterialExpressionCollectionParameter* CloudLitRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudLitColor, -2200, 820);
	UMaterialExpressionCollectionParameter* CloudShadowRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudShadowColor, -2200, 940);
	UMaterialExpressionCollectionParameter* LightningColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LightningColor, -2200, 1060);

	UMaterialExpressionComponentMask* SunDirRGB = AddMaterialComponentMask(Mat, SunDirRaw, true, true, true, false, -1900, 220);
	UMaterialExpressionComponentMask* MoonDirRGB = AddMaterialComponentMask(Mat, MoonDirRaw, true, true, true, false, -1900, 340);
	UMaterialExpressionComponentMask* MoonColorRGB = AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -1900, 460);
	UMaterialExpressionComponentMask* WindDirRGB = AddMaterialComponentMask(Mat, WindDirRaw, true, true, true, false, -1900, 580);
	UMaterialExpressionComponentMask* CloudTintRGB = AddMaterialComponentMask(Mat, CloudTintRaw, true, true, true, false, -1900, 700);
	UMaterialExpressionComponentMask* CloudLitRGB = AddMaterialComponentMask(Mat, CloudLitRaw, true, true, true, false, -1900, 820);
	UMaterialExpressionComponentMask* CloudShadowRGB = AddMaterialComponentMask(Mat, CloudShadowRaw, true, true, true, false, -1900, 940);
	UMaterialExpressionComponentMask* LightningColorRGB = AddMaterialComponentMask(Mat, LightningColorRaw, true, true, true, false, -1900, 1060);

	UMaterialExpressionCollectionParameter* WindDriftParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudWindDrift, -1600, 220);
	UMaterialExpressionCollectionParameter* CloudCovParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudCoverage, -1600, 320);
	UMaterialExpressionCollectionParameter* CloudDensityParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudDensity, -1600, 420);
	UMaterialExpressionCollectionParameter* CloudLightAttenParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudLightAttenuation, -1600, 520);
	UMaterialExpressionCollectionParameter* CloudScaleParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudScaleMultiplier, -1600, 620);
	UMaterialExpressionCollectionParameter* CloudSeedParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudVariationSeed, -1600, 720);
	UMaterialExpressionCollectionParameter* CloudShapeWarpParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudShapeWarp, -1600, 820);
	UMaterialExpressionCollectionParameter* VolOpacityParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_VolumetricCloudOpacity, -1600, 920);
	UMaterialExpressionCollectionParameter* CumulusWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CumulusWeight, -1600, 1020);
	UMaterialExpressionCollectionParameter* ToweringWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_ToweringWeight, -1600, 1120);
	UMaterialExpressionCollectionParameter* MackerelWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MackerelWeight, -1600, 1220);
	UMaterialExpressionCollectionParameter* CirrusCovParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CirrusCoverage, -1600, 1320);
	UMaterialExpressionCollectionParameter* StratusWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StratusWeight, -1600, 1420);
	UMaterialExpressionCollectionParameter* AnvilWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_AnvilStormWeight, -1600, 1520);
	UMaterialExpressionCollectionParameter* LenticularWeightParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LenticularWeight, -1600, 1620);
	UMaterialExpressionCollectionParameter* NightFactorParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NightFactor, -1600, 1720);
	UMaterialExpressionCollectionParameter* NightCloudVisParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_NightCloudVisibility, -1600, 1820);
	UMaterialExpressionCollectionParameter* MoonPhaseParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonPhase, -1600, 1920);
	UMaterialExpressionCollectionParameter* StylizedBlendParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_StylizedBlend, -1600, 2020);
	UMaterialExpressionCollectionParameter* CelBandsParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CelShadingBands, -1600, 2120);
	UMaterialExpressionCollectionParameter* EdgeCrispParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_CloudEdgeCrispness, -1600, 2220);
	UMaterialExpressionCollectionParameter* RimStrengthParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_RimLightStrength, -1600, 2320);
	UMaterialExpressionCollectionParameter* LightningFlashParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_LightningFlash, -1600, 2420);

	// Fast conservative density node so empty air and disabled clouds skip raymarching cleanly
	const FCustomPinArg ConservativeInputs[] = {
		{ TEXT("NormAlt"), CloudSampleAttr, 2 },
		{ TEXT("VolumetricOpacity"), VolOpacityParam, 0 },
		{ TEXT("CloudCoverage"), CloudCovParam, 0 },
		{ TEXT("CloudLightAtten"), CloudLightAttenParam, 0 },
		{ TEXT("CirrusCoverage"), CirrusCovParam, 0 },
		{ TEXT("LenticularWeight"), LenticularWeightParam, 0 },
		{ TEXT("AnvilStormWeight"), AnvilWeightParam, 0 }
	};
	UMaterialExpressionCustom* ConservativeExpr = AddCustomExpression(
		Mat, TEXT("ConservativeDensity"), CMOT_Float3, GVolumetricCloudConservativeHLSL, ConservativeInputs, -300, 480);

	// Main 3D Volumetric Cloud node (outputs Albedo=0, Extinction=1, Emissive=2)
	const FCustomPinArg CloudInputs[] = {
		{ TEXT("WorldPos"), WorldPos, 0 },
		{ TEXT("CamPos"), CamPos, 0 },
		{ TEXT("NormAlt"), CloudSampleAttr, 2 },
		{ TEXT("ShadowDist"), CloudSampleAttr, 3 },
		{ TEXT("ShapeTex"), ShapeTexObj, 0 },
		{ TEXT("ErosionTex"), ErosionTexObj, 0 },
		{ TEXT("SunDir"), SunDirRGB, 0 },
		{ TEXT("MoonDir"), MoonDirRGB, 0 },
		{ TEXT("MoonColor"), MoonColorRGB, 0 },
		{ TEXT("WindDir"), WindDirRGB, 0 },
		{ TEXT("WindDrift"), WindDriftParam, 0 },
		{ TEXT("CloudCoverage"), CloudCovParam, 0 },
		{ TEXT("CloudDensity"), CloudDensityParam, 0 },
		{ TEXT("CloudLightAtten"), CloudLightAttenParam, 0 },
		{ TEXT("CloudScale"), CloudScaleParam, 0 },
		{ TEXT("CloudSeed"), CloudSeedParam, 0 },
		{ TEXT("CloudShapeWarp"), CloudShapeWarpParam, 0 },
		{ TEXT("CloudTint"), CloudTintRGB, 0 },
		{ TEXT("VolumetricOpacity"), VolOpacityParam, 0 },
		{ TEXT("CumulusWeight"), CumulusWeightParam, 0 },
		{ TEXT("ToweringWeight"), ToweringWeightParam, 0 },
		{ TEXT("MackerelWeight"), MackerelWeightParam, 0 },
		{ TEXT("CirrusCoverage"), CirrusCovParam, 0 },
		{ TEXT("StratusWeight"), StratusWeightParam, 0 },
		{ TEXT("AnvilStormWeight"), AnvilWeightParam, 0 },
		{ TEXT("LenticularWeight"), LenticularWeightParam, 0 },
		{ TEXT("NightFactor"), NightFactorParam, 0 },
		{ TEXT("NightCloudVis"), NightCloudVisParam, 0 },
		{ TEXT("MoonPhase"), MoonPhaseParam, 0 },
		{ TEXT("StylizedBlend"), StylizedBlendParam, 0 },
		{ TEXT("CelShadingBands"), CelBandsParam, 0 },
		{ TEXT("CloudEdgeCrispness"), EdgeCrispParam, 0 },
		{ TEXT("RimLightStrength"), RimStrengthParam, 0 },
		{ TEXT("CloudLitColor"), CloudLitRGB, 0 },
		{ TEXT("CloudShadowColor"), CloudShadowRGB, 0 },
		{ TEXT("LightningFlash"), LightningFlashParam, 0 },
		{ TEXT("LightningColor"), LightningColorRGB, 0 }
	};
	UMaterialExpressionCustom* VolCloudExpr = AddCustomExpression(
		Mat, TEXT("JWeatherVolumetricClouds3D"), CMOT_Float3, GVolumetricCloudsHLSL, CloudInputs, -300, -120);

	FCustomOutput ExtinctionOut;
	ExtinctionOut.OutputName = TEXT("Extinction");
	ExtinctionOut.OutputType = CMOT_Float3;
	VolCloudExpr->AdditionalOutputs.Add(ExtinctionOut);

	FCustomOutput EmissiveOut;
	EmissiveOut.OutputName = TEXT("Emissive");
	EmissiveOut.OutputType = CMOT_Float3;
	VolCloudExpr->AdditionalOutputs.Add(EmissiveOut);
#if WITH_EDITOR
	VolCloudExpr->RebuildOutputs();
#endif

	// MD_Volume pin mapping: BaseColor = Albedo, SubsurfaceColor = Extinction, EmissiveColor = Emissive
	Mat->GetEditorOnlyData()->BaseColor.Connect(0, VolCloudExpr);
	Mat->GetEditorOnlyData()->SubsurfaceColor.Connect(1, VolCloudExpr);
	Mat->GetEditorOnlyData()->EmissiveColor.Connect(2, VolCloudExpr);

	UMaterialExpressionVolumetricAdvancedMaterialOutput* VolAdvOut =
		AddMaterialExpression<UMaterialExpressionVolumetricAdvancedMaterialOutput>(Mat, 260, 380);
	VolAdvOut->ConstPhaseG = 0.58f;
	VolAdvOut->ConstPhaseG2 = -0.25f;
	VolAdvOut->ConstPhaseBlend = 0.25f;
	VolAdvOut->MultiScatteringApproximationOctaveCount = 1;
	VolAdvOut->ConstMultiScatteringContribution = 0.65f;
	VolAdvOut->ConstMultiScatteringOcclusion = 0.45f;
	VolAdvOut->ConstMultiScatteringEccentricity = 0.55f;
	VolAdvOut->bRayMarchVolumeShadow = true;
	VolAdvOut->bGroundContribution = false;
	VolAdvOut->bGrayScaleMaterial = false;
	VolAdvOut->ConservativeDensity.Connect(0, ConservativeExpr);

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

	UMaterial* Mat = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterial>(Package, TEXT("M_JWeather_MoonDisc"));
	if (!Mat)
	{
		return nullptr;
	}

	Mat->SetShadingModel(MSM_Unlit);
	Mat->BlendMode = BLEND_Additive;
	Mat->TwoSided = false;
	Mat->bIsSky = true;

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Mat->GetExpressionCollection().Empty();
	Mat->GetEditorOnlyData()->EmissiveColor.Expression = nullptr;

	UMaterialExpressionCollectionParameter* MoonColorRaw =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonColor, -1400, -240);
	UMaterialExpressionComponentMask* MoonColorRGB =
		AddMaterialComponentMask(Mat, MoonColorRaw, true, true, true, false, -1180, -240);
	UMaterialExpressionCollectionParameter* MoonPhaseParam =
		AddMaterialMPCParam(Mat, SourceMPC, FJWeatherMPCParams::JW_MoonPhase, -1400, 120);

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

	UMaterialFunction* Func = JWeatherStarterContentInternal::FindOrCreateAsset<UMaterialFunction>(
		Package, TEXT("MF_JWeatherStylizedSurface"));
	if (!Func)
	{
		return nullptr;
	}

#if WITH_EDITORONLY_DATA
	using namespace JWeatherStarterContentInternal;

	Func->GetExpressionCollection().Empty();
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

	// Cel-banded wetness darkening (requires CelBands >= 2 to quantize; 0/1 stays smooth)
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
	WetMask->ConstB = 2.0f;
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

	UJWeatherPreset* Preset = JWeatherStarterContentInternal::FindOrCreateAsset<UJWeatherPreset>(
		Package, FName(*AssetName));
	if (!Preset)
	{
		return nullptr;
	}

	Preset->PresetTag = FGameplayTag();
	Preset->DisplayName = FText::GetEmpty();
	Preset->DefaultTransitionDuration = 10.0f;
	Preset->TransitionCurve = nullptr;
	Preset->Fragments.Reset();
	Preset->CustomScalars.Reset();
	Preset->CustomColors.Reset();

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

	UJWeatherTransitionGraph* Graph = JWeatherStarterContentInternal::FindOrCreateAsset<UJWeatherTransitionGraph>(
		Package, TEXT("DA_JWeather_DefaultTransitionGraph"));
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
		if (!Package->IsFullyLoaded())
		{
			Package->FullyLoad();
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
	const FMetaSoundBuilderNodeOutputHandle InWindGust = AddMetaSoundFloatInput(Builder, TEXT("WindGust"), 0.0f);
	const FMetaSoundBuilderNodeOutputHandle InShelterFactor = AddMetaSoundFloatInput(Builder, TEXT("ShelterFactor"), 0.0f);
	const FMetaSoundBuilderNodeOutputHandle InIndoorLPF = AddMetaSoundFloatInput(Builder, TEXT("IndoorLowPassCutoffHz"), 20000.0f);
	const FMetaSoundBuilderNodeOutputHandle InAmbientVol = AddMetaSoundFloatInput(Builder, TEXT("AmbientVolumeMultiplier"), 1.0f);
	const FMetaSoundBuilderNodeOutputHandle InThunderIntensity = AddMetaSoundFloatInput(Builder, TEXT("ThunderIntensity"), 1.0f);
	const FMetaSoundBuilderNodeOutputHandle InThunderTrigger = AddMetaSoundTriggerInput(Builder, TEXT("ThunderTrigger"));

	bool bGraphOk =
		InRainIntensity.IsSet()
		&& InWindSpeed.IsSet()
		&& InWindGust.IsSet()
		&& InShelterFactor.IsSet()
		&& InIndoorLPF.IsSet()
		&& InAmbientVol.IsSet()
		&& InThunderIntensity.IsSet()
		&& InThunderTrigger.IsSet();

	const FMetasoundFrontendClassName NoiseClass{ TEXT("UE"), TEXT("Noise"), TEXT("Audio") };
	const FMetasoundFrontendClassName OnePoleLPFClass{ TEXT("UE"), TEXT("One-Pole Low Pass Filter"), TEXT("Audio") };
	const FMetasoundFrontendClassName BiquadClass{ TEXT("UE"), TEXT("Biquad Filter"), TEXT("Audio") };
	const FMetasoundFrontendClassName AddFloatClass{ TEXT("UE"), TEXT("Add"), TEXT("Float") };
	const FMetasoundFrontendClassName MulFloatClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Float") };
	const FMetasoundFrontendClassName MulAudioFloatClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Audio by Float") };
	const FMetasoundFrontendClassName MulAudioClass{ TEXT("UE"), TEXT("Multiply"), TEXT("Audio") };
	const FMetasoundFrontendClassName MapRangeFloatClass{ TEXT("MapRange"), TEXT("MapRange"), TEXT("Float") };
	const FMetasoundFrontendClassName ADEnvelopeAudioClass{ TEXT("AD Envelope"), TEXT("AD Envelope"), TEXT("Audio") };
	const FMetasoundFrontendClassName MixerMono3Class{ TEXT("AudioMixer"), TEXT("Audio Mixer (Mono, 3)"), FName() };

	auto AddNodeChecked = [Builder, &bGraphOk](const FMetasoundFrontendClassName& ClassName, const int32 MajorVersion, const TCHAR* Label) -> FMetaSoundNodeHandle
	{
		EMetaSoundBuilderResult NodeRes = EMetaSoundBuilderResult::Failed;
		const FMetaSoundNodeHandle Handle = Builder->AddNodeByClassName(ClassName, NodeRes, MajorVersion);
		if (NodeRes != EMetaSoundBuilderResult::Succeeded || !Handle.IsSet())
		{
			UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to add MetaSound node '%s'."), Label);
			bGraphOk = false;
		}
		return Handle;
	};

	// 1. Rain branch: Pink Noise -> One-Pole LPF (4500 Hz) -> gain (RainIntensity * 0.45)
	const FMetaSoundNodeHandle RainNoise = AddNodeChecked(NoiseClass, 1, TEXT("RainNoise"));
	const FMetaSoundNodeHandle RainLPF = AddNodeChecked(OnePoleLPFClass, 1, TEXT("RainLPF"));
	const FMetaSoundNodeHandle RainGain = AddNodeChecked(MulFloatClass, 1, TEXT("RainGain"));
	const FMetaSoundNodeHandle RainMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("RainMul"));

	bGraphOk &= SetMetaSoundIntDefault(Builder, RainNoise, TEXT("Seed"), -1);
	bGraphOk &= SetMetaSoundIntDefault(Builder, RainNoise, TEXT("Type"), 0); // Pink
	bGraphOk &= SetMetaSoundFloatDefault(Builder, RainLPF, TEXT("Cutoff Frequency"), 4500.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, RainGain, TEXT("AdditionalOperands"), 0.45f);

	bGraphOk &= ConnectMetaSoundNodes(Builder, RainNoise, TEXT("Audio"), RainLPF, TEXT("In"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InRainIntensity, RainGain, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, RainLPF, TEXT("Out"), RainMul, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, RainGain, TEXT("Out"), RainMul, TEXT("AdditionalOperands"));

	// 2. Wind branch: Pink Noise -> One-Pole LPF (380 Hz) -> gain (Clamp((WindSpeed + WindGust * 8.0) / 25, 0, 1) * 0.55)
	const FMetaSoundNodeHandle WindNoise = AddNodeChecked(NoiseClass, 1, TEXT("WindNoise"));
	const FMetaSoundNodeHandle WindLPF = AddNodeChecked(OnePoleLPFClass, 1, TEXT("WindLPF"));
	const FMetaSoundNodeHandle WindGustBoost = AddNodeChecked(MulFloatClass, 1, TEXT("WindGustBoost"));
	const FMetaSoundNodeHandle WindSpeedSum = AddNodeChecked(AddFloatClass, 1, TEXT("WindSpeedSum"));
	const FMetaSoundNodeHandle WindMap = AddNodeChecked(MapRangeFloatClass, 1, TEXT("WindMap"));
	const FMetaSoundNodeHandle WindGain = AddNodeChecked(MulFloatClass, 1, TEXT("WindGain"));
	const FMetaSoundNodeHandle WindMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("WindMul"));

	bGraphOk &= SetMetaSoundIntDefault(Builder, WindNoise, TEXT("Seed"), 1337);
	bGraphOk &= SetMetaSoundIntDefault(Builder, WindNoise, TEXT("Type"), 0); // Pink
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindLPF, TEXT("Cutoff Frequency"), 380.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindGustBoost, TEXT("AdditionalOperands"), 8.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindMap, TEXT("In Range A"), 0.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindMap, TEXT("In Range B"), 25.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindMap, TEXT("Out Range A"), 0.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindMap, TEXT("Out Range B"), 1.0f);
	bGraphOk &= SetMetaSoundBoolDefault(Builder, WindMap, TEXT("Clamped"), true);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, WindGain, TEXT("AdditionalOperands"), 0.55f);

	bGraphOk &= ConnectMetaSoundNodes(Builder, WindNoise, TEXT("Audio"), WindLPF, TEXT("In"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InWindGust, WindGustBoost, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InWindSpeed, WindSpeedSum, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindGustBoost, TEXT("Out"), WindSpeedSum, TEXT("AdditionalOperands"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindSpeedSum, TEXT("Out"), WindMap, TEXT("In"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindMap, TEXT("Out Value"), WindGain, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindLPF, TEXT("Out"), WindMul, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindGain, TEXT("Out"), WindMul, TEXT("AdditionalOperands"));

	// 3. Thunder branch: Pink Noise -> Biquad LPF v2 (140 Hz) * AD Envelope (Attack 0.08s, Decay 2.8s) * ThunderIntensity
	const FMetaSoundNodeHandle ThunderNoise = AddNodeChecked(NoiseClass, 1, TEXT("ThunderNoise"));
	const FMetaSoundNodeHandle ThunderFilter = AddNodeChecked(BiquadClass, 2, TEXT("ThunderFilter"));
	const FMetaSoundNodeHandle ThunderEnv = AddNodeChecked(ADEnvelopeAudioClass, 1, TEXT("ThunderEnv"));
	const FMetaSoundNodeHandle ThunderMul = AddNodeChecked(MulAudioClass, 1, TEXT("ThunderMul"));
	const FMetaSoundNodeHandle ThunderIntensityMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("ThunderIntensityMul"));

	bGraphOk &= SetMetaSoundIntDefault(Builder, ThunderNoise, TEXT("Seed"), 7777);
	bGraphOk &= SetMetaSoundIntDefault(Builder, ThunderNoise, TEXT("Type"), 0); // Pink
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Cutoff Frequency"), 140.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Bandwidth"), 1.2f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderFilter, TEXT("Gain"), 0.0f);
	bGraphOk &= SetMetaSoundIntDefault(Builder, ThunderFilter, TEXT("Type"), 0); // Lowpass
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Attack Time"), 0.08f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Decay Time"), 2.8f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Attack Curve"), 0.5f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ThunderEnv, TEXT("Decay Curve"), 1.8f);
	bGraphOk &= SetMetaSoundBoolDefault(Builder, ThunderEnv, TEXT("Looping"), false);
	bGraphOk &= SetMetaSoundBoolDefault(Builder, ThunderEnv, TEXT("Hard Reset"), true);

	bGraphOk &= ConnectMetaSoundNodes(Builder, ThunderNoise, TEXT("Audio"), ThunderFilter, TEXT("In"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InThunderTrigger, ThunderEnv, TEXT("Trigger"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, ThunderFilter, TEXT("Out"), ThunderMul, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, ThunderEnv, TEXT("Out Envelope"), ThunderMul, TEXT("AdditionalOperands"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, ThunderMul, TEXT("Out"), ThunderIntensityMul, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InThunderIntensity, ThunderIntensityMul, TEXT("AdditionalOperands"));

	// Mix 3 branches -> Shelter Biquad LPF v2 -> AmbientVolumeMultiplier -> Mono Out
	const FMetaSoundNodeHandle Mixer = AddNodeChecked(MixerMono3Class, 1, TEXT("Mixer"));
	const FMetaSoundNodeHandle ShelterFilter = AddNodeChecked(BiquadClass, 2, TEXT("ShelterFilter"));
	const FMetaSoundNodeHandle MasterMul = AddNodeChecked(MulAudioFloatClass, 1, TEXT("MasterMul"));

	bGraphOk &= SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 0"), 1.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 1"), 1.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, Mixer, TEXT("Gain 2"), 1.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ShelterFilter, TEXT("Bandwidth"), 1.0f);
	bGraphOk &= SetMetaSoundFloatDefault(Builder, ShelterFilter, TEXT("Gain"), 0.0f);
	bGraphOk &= SetMetaSoundIntDefault(Builder, ShelterFilter, TEXT("Type"), 0); // Lowpass

	bGraphOk &= ConnectMetaSoundNodes(Builder, RainMul, TEXT("Out"), Mixer, TEXT("In 0"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, WindMul, TEXT("Out"), Mixer, TEXT("In 1"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, ThunderIntensityMul, TEXT("Out"), Mixer, TEXT("In 2"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, Mixer, TEXT("Out"), ShelterFilter, TEXT("In"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InIndoorLPF, ShelterFilter, TEXT("Cutoff Frequency"));
	bGraphOk &= ConnectMetaSoundNodes(Builder, ShelterFilter, TEXT("Out"), MasterMul, TEXT("PrimaryOperand"));
	bGraphOk &= ConnectMetaSoundHandles(Builder, InAmbientVol, MasterMul, TEXT("AdditionalOperands"));

	if (!bGraphOk)
	{
		UE_LOG(LogJWeather, Error, TEXT("JWeatherStarterContentCommandlet: failed to wire one or more MetaSound nodes for '%s'."), *AssetName);
		return false;
	}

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

		UMetaSoundSource* Source = FindOrCreateAsset<UMetaSoundSource>(BuiltPackage, FName(*AssetName));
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
