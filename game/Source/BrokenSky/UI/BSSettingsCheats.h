#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSSettingsCheats.generated.h"

/**
 * The graphics settings' test commands, on the console and in test scripts (Tools/Tests/settings_*.txt, perf_presets.txt).
 * An extension of the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky; a
 * line that begins "Error:" fails the test.
 */
UCLASS()
class BROKENSKY_API UBSSettingsCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The graphics settings in a line, what was done to the world's foliage, and the console variables they drive. */
	UFUNCTION(Exec)
	void BSGraphics();

	/** The preset: 0 Low, 1 Medium, 2 High, 3 Epic. */
	UFUNCTION(Exec)
	void BSGraphicsPreset(int32 Level = 3);

	/** One group (view, shadows, gi, reflections, foliage, effects, post, textures, antialiasing) to a level. */
	UFUNCTION(Exec)
	void BSGraphicsGroup(FName Group = NAME_None, int32 Level = 3);

	/** The resolution scale in percent (50 to 100; 0: the engine's own), the frame cap (0: none), V-sync (1 or 0). */
	UFUNCTION(Exec)
	void BSGraphicsScale(int32 Percent = 0);

	UFUNCTION(Exec)
	void BSGraphicsCap(int32 Frames = 0);

	UFUNCTION(Exec)
	void BSGraphicsVSync(int32 On = 0);

	/** The window's mode (0 full screen, 1 borderless, 2 a window) and size. A test only writes them down: its window stays. */
	UFUNCTION(Exec)
	void BSGraphicsWindow(int32 Mode = 2);

	UFUNCTION(Exec)
	void BSGraphicsSize(int32 Width = 1920, int32 Height = 1080);

	/** Everything back to the defaults, as the window's button. */
	UFUNCTION(Exec)
	void BSGraphicsReset();

	/**
	 * An error line unless: preset N | <group> N | shading N | landscape N | scale N | cap N | vsync N | window N |
	 * width N | height N (the settings' size) | viewwidth N | viewheight N | viewmode N (the window as it really is now).
	 */
	UFUNCTION(Exec)
	void BSGraphicsExpect(FName What = NAME_None, int32 Value = 0);

	/**
	 * An error line unless some of the level's foliage components stand otherwise than BSGraphicsRemember kept them
	 * (Some 1: their cull distances or their density flag were changed) or none does (Some 0). Read from the
	 * components themselves. On a level without placed foliage it is an error: use it on the zone.
	 */
	UFUNCTION(Exec)
	void BSGraphicsExpectFoliage(int32 Some = 1);

	/**
	 * An error line unless some foliage components have fewer instances built to be drawn than BSGraphicsRemember kept
	 * (Some 1: the density scale really thinned them) or none has (Some 0). An error too while the engine still builds.
	 */
	UFUNCTION(Exec)
	void BSGraphicsExpectThinned(int32 Some = 1);

	/** An error line unless the console variable has this value (to two decimals): the proof that a level reached the engine. */
	UFUNCTION(Exec)
	void BSCVarExpect(const FString& Name = TEXT(""), float Value = 0.f);

	/**
	 * Every console variable that any quality level of the engine's or the game's scalability file names, as it stands now,
	 * and every foliage component's cull distances and density flag: kept in memory (BSGraphicsRemember) and compared
	 * with what was kept (BSGraphicsExpectSame: an error line for each variable that differs, and one for the foliage).
	 * The variables can also be written to Saved/Graphics/<name>.txt (BSGraphicsDump) and compared with such a file of
	 * another run (BSGraphicsExpectFile). The proof that Epic after Low is Epic again.
	 */
	UFUNCTION(Exec)
	void BSGraphicsRemember();

	UFUNCTION(Exec)
	void BSGraphicsExpectSame();

	UFUNCTION(Exec)
	void BSGraphicsDump(const FString& Name = TEXT("now"));

	UFUNCTION(Exec)
	void BSGraphicsExpectFile(const FString& Name = TEXT("now"));

	/** The settings window's tab: general or graphics (the window must be open to see it). */
	UFUNCTION(Exec)
	void BSSettingsTab(FName Tab = NAME_None);

	/** An error line unless the settings window's tab is this one. */
	UFUNCTION(Exec)
	void BSSettingsTabExpect(FName Tab = NAME_None);
};
