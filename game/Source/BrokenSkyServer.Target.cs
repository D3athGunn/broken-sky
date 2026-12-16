using UnrealBuildTool;
using System.Collections.Generic;

// The dedicated server (online stage 2, task online-003): the game's own rules with no window, no sound and no
// drawing. It needs the engine built from source; the launcher's engine cannot build
// it. How to build and package it: game/Tools/Online/README.md and server/README.md.
public class BrokenSkyServerTarget : TargetRules
{
	public BrokenSkyServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.V8;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
		// The engine's write barrier, which the garbage collection spread over several ticks needs (the settings in
		// Config/DedicatedServerEngine.ini). The engine puts it into the editor's program only: without this line a packaged
		// server said at its start that it cannot, and collected everything in one tick (online piece KK, 13 Dec 2026).
		bWithGCBarrier = true;
		ExtraModuleNames.Add("BrokenSky");
	}
}
