using UnrealBuildTool;

// Tells the engine where unreal/Shaders is. It is a module of its own because that has to happen before any shader compiles.
public class OrbitShaders : ModuleRules
{
	public OrbitShaders(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "RenderCore" });
	}
}
