using UnrealBuildTool;

// Starts earlier than the rest of the plugin, and does one thing only: it takes the first place in the list that Unreal asks who draws the wires.
public class UnspaghettiWires : ModuleRules
{
	public UnspaghettiWires(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "UnrealEd" });
		PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine" });
	}
}
