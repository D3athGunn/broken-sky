using UnrealBuildTool;
using System.Collections.Generic;

public class BrokenSkyEditorTarget : TargetRules
{
	public BrokenSkyEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("BrokenSky");
	}
}
