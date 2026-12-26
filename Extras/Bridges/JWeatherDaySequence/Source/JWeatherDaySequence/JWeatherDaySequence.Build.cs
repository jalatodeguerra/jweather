// Copyright JWeather. All Rights Reserved.

using UnrealBuildTool;

public class JWeatherDaySequence : ModuleRules
{
	public JWeatherDaySequence(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"JWeatherCore",
				"DaySequence"
			}
		);
	}
}
