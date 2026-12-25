using UnrealBuildTool;

// Everything on the screen: menus, map, display, photo mode, options and saves. It depends on Orbit; Orbit does not know it.
public class OrbitUi : ModuleRules
{
	public OrbitUi(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Orbit", "OrbitCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "EnhancedInput", "InputCore", "Json", "OrbitUpdate", "Slate", "SlateCore" });
	}
}
