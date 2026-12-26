// Copyright JWeather. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class JWeatherDynamicWind : ModuleRules
{
	public JWeatherDynamicWind(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Workaround for UE 5.9.0 DynamicWind v0.1: Public/DynamicWindSubsystem.h includes
		// "DynamicWindLog.h", which Epic placed in DynamicWind/Internal/ rather than Public/.
		PrivateIncludePaths.AddRange(
			new string[]
			{
				Path.Combine(EngineDirectory, "Plugins", "Experimental", "DynamicWind", "Source", "DynamicWind", "Internal")
			}
		);

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"JWeatherCore",
				"DynamicWind"
			}
		);
	}
}
