using UnrealBuildTool;

public class OrbitTarget : TargetRules
{
	public OrbitTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.AddRange(new string[] { "OrbitShaders", "OrbitCore", "OrbitUpdate", "Orbit", "OrbitSound", "OrbitUi" });
	}
}
