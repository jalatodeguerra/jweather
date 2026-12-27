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
		string DynamicWindInternalPath = Path.Combine(
			EngineDirectory, "Plugins", "Experimental", "DynamicWind", "Source", "DynamicWind", "Internal");
		if (Directory.Exists(DynamicWindInternalPath))
		{
			PrivateIncludePaths.Add(DynamicWindInternalPath);
		}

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
