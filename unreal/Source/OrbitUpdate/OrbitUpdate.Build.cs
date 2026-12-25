using UnrealBuildTool;

// Updates the game. This module only shows it and starts the program that does the work: Helper/, which package.sh compiles and puts into the
// app. The rules are in OrbitCore/Update*.h. It loads before the renderer, to tell a Mac with an M1 in plain words that this version is not for it.
public class OrbitUpdate : ModuleRules
{
	public OrbitUpdate(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.Add("Core");
		PrivateDependencyModuleNames.Add("OrbitCore");
		PublicFrameworks.Add("CoreFoundation");
		SkipSourceDirectories.AddRange(new string[] { "Helper", "Tests", "Tools" });     // programs of their own, without Unreal
	}
}
