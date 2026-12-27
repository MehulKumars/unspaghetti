using UnrealBuildTool;

public class UnspaghettiEditor : ModuleRules
{
	public UnspaghettiEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"ApplicationCore", "AssetRegistry", "BlueprintGraph", "GraphEditor", "InputCore", "Json", "Kismet", "Projects",
			"ScriptDisassembler", "Slate", "SlateCore", "ToolMenus", "UnrealEd", "UnspaghettiCore"
		});
	}
}
