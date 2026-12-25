using UnrealBuildTool;

public class OrbitEditorTarget : TargetRules
{
	public OrbitEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[] { "OrbitShaders", "OrbitCore", "OrbitUpdate", "Orbit", "OrbitSound", "OrbitUi", "OrbitEditor" });
	}
}
