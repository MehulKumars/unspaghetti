using UnrealBuildTool;

// The layout engine. Plain C++17 without Unreal types, so it also builds and tests with CMake alone.
public class UnspaghettiCore : ModuleRules
{
	public UnspaghettiCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		PublicDependencyModuleNames.Add("Core");
	}
}
