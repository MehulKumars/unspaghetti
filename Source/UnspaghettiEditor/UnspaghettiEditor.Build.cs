using UnrealBuildTool;

public class UnspaghettiEditor : ModuleRules
{
	public UnspaghettiEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "DeveloperSettings" });
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"ApplicationCore", "AssetRegistry", "BlueprintGraph", "GraphEditor", "ImageCore", "InputCore", "Json", "Kismet", "Projects", "RenderCore", "RHI",
			"ScriptDisassembler", "Slate", "SlateCore", "ToolMenus", "UMG", "UnrealEd", "UnspaghettiCore", "UnspaghettiWires"
		});
	}
}
