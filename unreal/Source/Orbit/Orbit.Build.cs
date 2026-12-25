using UnrealBuildTool;

public class Orbit : ModuleRules
{
	public Orbit(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;                        // each file stands alone, and a change builds one file
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "OrbitCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AnimationCore", "Landscape", "Json", "RenderCore", "RHI", "Slate", "SlateCore", "PhysicsCore", "Chaos", "MeshDescription", "StaticMeshDescription" });
	}
}
