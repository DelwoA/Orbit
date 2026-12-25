using UnrealBuildTool;

// Everything one hears. It depends on Orbit; Orbit does not know it. The rules and the engines are in OrbitCore/Sound*.h.
public class OrbitSound : ModuleRules
{
	public OrbitSound(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Orbit", "OrbitCore", "AudioMixer" });
		PrivateDependencyModuleNames.AddRange(new string[] { "AssetRegistry" });
	}
}
