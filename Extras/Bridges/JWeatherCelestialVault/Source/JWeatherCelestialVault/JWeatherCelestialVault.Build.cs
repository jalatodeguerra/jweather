// Copyright JWeather. All Rights Reserved.

using UnrealBuildTool;

public class JWeatherCelestialVault : ModuleRules
{
	public JWeatherCelestialVault(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"JWeatherCore",
				"JWeatherDaySequence",
				"DaySequence",
				"CelestialVault"
			}
		);
	}
}
