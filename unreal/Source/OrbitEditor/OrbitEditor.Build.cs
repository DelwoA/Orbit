using UnrealBuildTool;

public class OrbitEditor : ModuleRules
{
	public OrbitEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Landscape", "Json", "MeshDescription", "StaticMeshDescription", "AssetRegistry", "Orbit", "OrbitCore" });
	}
}
