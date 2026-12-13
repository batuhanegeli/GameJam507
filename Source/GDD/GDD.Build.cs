using UnrealBuildTool;

public class GDD : ModuleRules
{
	public GDD(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "AIModule", "NavigationSystem", "GameplayTasks", "Slate", "SlateCore", "Niagara", "UMG", "MediaAssets", "AudioMixer"
		});
	}
}
