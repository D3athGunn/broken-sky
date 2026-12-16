using UnrealBuildTool;
using System.Collections.Generic;

public class BrokenSkyTarget : TargetRules
{
	public BrokenSkyTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("BrokenSky");
	}
}
