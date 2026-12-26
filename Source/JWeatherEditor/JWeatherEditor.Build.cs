// Copyright JWeather. All Rights Reserved.

using UnrealBuildTool;

public class JWeatherEditor : ModuleRules
{
	public JWeatherEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"JWeatherCore"
			}
		);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"UnrealEd",
				"Slate",
				"SlateCore",
				"GameplayTags",
				"Niagara",
				"AssetRegistry"
			}
		);
	}
}
