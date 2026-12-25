using UnrealBuildTool;

// Rules of the world in plain C++20, with no Unreal types: only OrbitCoreModule.cpp includes the engine.
// Scripts/test_core.sh builds the same files with clang alone and runs their tests.
public class OrbitCore : ModuleRules
{
	public OrbitCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.Add("Core");
	}
}
