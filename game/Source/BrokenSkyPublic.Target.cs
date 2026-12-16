using UnrealBuildTool;
using System.Collections.Generic;

// Piece L (12 Dec 2026): the public game, for every build that reaches players (the Steam demo, any store build). It is
// the same game as BrokenSky.Target.cs; BrokenSky.Build.cs gives this target BS_PUBLIC_BUILD=1, which takes out the admin
// panel, the test scripts and the cheats. Tools/package.ps1 -Public packages it, as Shipping (no console, no cheat
// manager). Development builds stay the BrokenSky target and keep all of them; DefaultEngine.ini names
// BrokenSky the default game target, so every tool that names no target builds that one.
public class BrokenSkyPublicTarget : TargetRules
{
	public BrokenSkyPublicTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		ExtraModuleNames.Add("BrokenSky");
	}
}
