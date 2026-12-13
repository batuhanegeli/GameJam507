using UnrealBuildTool;

public class GDD : ModuleRules
{
	public GDD(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Several .cpp files share helper names in anonymous namespaces (GetNumber, GetObj, ...): compile them separately
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "AIModule", "NavigationSystem", "GameplayTasks", "Slate", "SlateCore", "Niagara", "UMG", "MediaAssets", "AudioMixer"
		});
	}
}
