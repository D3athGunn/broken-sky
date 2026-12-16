#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSShellCheats.generated.h"

/**
 * Test commands for choosing a cup in the swindler's shell game (task quests-002-fix-1, 7 Dec 2026), on the console and
 * in test scripts. A cheat manager extension: there in development builds, gone in shipping. Results go to
 * LogBrokenSky; a check that fails is an Error line. The round's older commands (BSShellPlay, BSShellPick,
 * BSShellStatus, BSShellExpect, BSShellClick, BSShellExpectIdle, BSShellWait) are in BSQuestCheats.h.
 *
 * Why these exist: BSShellClick hands its point straight to the quests and so passed while a player's left click did
 * nothing at all. BSShellPress presses the way the machine's mouse does: the widgets under the point are asked, the
 * top one first, and only then the game (BSCamPress).
 */
UCLASS()
class BROKENSKY_API UBSShellCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/**
	 * A test's pointer glides to the cup Cup (1 to 3 from the hero's left; 0: to its rest beside the cups) over Seconds.
	 * It is drawn into the picture (a film has no pointer of the machine's) and lights the cups as the real one does.
	 */
	UFUNCTION(Exec)
	void BSShellPoint(int32 Cup, float Seconds);

	/**
	 * A real press and release of a mouse button (left, right) on the cup Cup (1 to 3), the way the machine's mouse
	 * presses. Aside moves the press off the cup's middle, in shares of how far a press is still the cup's: 0.9 is
	 * just inside on the hero's right, -0.9 on his left, 1.3 beside it (the judge's read: a press at a cup's edge
	 * shows that the pointer's place and the cups' places in the picture are one measure, at any interface scale).
	 */
	UFUNCTION(Exec)
	void BSShellPress(int32 Cup, FName Button, float Aside = 0.f);

	/**
	 * An Error unless the round waits for a pick and has waited AfterSeconds or more, the line "Choose a cup" stands on
	 * the screen, the round's layer is up (a press on a cup would choose it), and the cursor shows and is free (the
	 * game holds no mouse button and has not taken the pointer).
	 */
	UFUNCTION(Exec)
	void BSShellExpectChoosing(float AfterSeconds);

	/** An Error unless the cup Cup (1 to 3; 0: none) is the one lit now, and wears the outline when it is one. */
	UFUNCTION(Exec)
	void BSShellExpectLit(int32 Cup);

	/**
	 * An Error unless the cup chosen in this round is Cup (1 to 3), it was chosen by Way (mouse, number, interact; any:
	 * however), it is the cup that lifts, and it still wears the outline.
	 */
	UFUNCTION(Exec)
	void BSShellExpectPicked(int32 Cup, FName Way);

	/**
	 * An Error unless the round's picture and the hero held still: the view is the table's camera where the table has
	 * it, the hero stands at the table's spot, the game holds no mouse button, and the round's layer took at least
	 * Presses presses of the mouse (the camera, the fight and the people saw none of them).
	 */
	UFUNCTION(Exec)
	void BSShellExpectStill(int32 Presses, int32 Exactly = 0);

	/**
	 * An Error unless the three cups wear their own lighter wood and have an outline to wear, and the table is there
	 * and does not wear it; names the materials. Old 1, the old way: unless each of the three cups has its mesh and
	 * wears in every slot what that mesh came with, and the outline's shell is there and not shown.
	 */
	UFUNCTION(Exec)
	void BSShellExpectLook(int32 Old);

	/**
	 * An Error unless that is what lies over the table: "none", "menu" (the game's menu, and not its settings) or
	 * "settings". For the presses and the Escape a menu over the cups must have before the round does.
	 */
	UFUNCTION(Exec)
	void BSShellExpectOver(FName What);

	/**
	 * A TEST COMMAND a player does not have: the round's choosing layer is taken out of the picture behind the
	 * round's back, as when the picture is closed under it while the player and his picture's client stay. The round
	 * must end by itself and leave nothing behind (BSShellExpectIdle after it).
	 */
	UFUNCTION(Exec)
	void BSShellDropLayer();

	/**
	 * Says whether the game's switch bs.OldWay.<Name> is on: "BSOldWay <Name>: on", or an Error line when it is off or
	 * the game has no such switch. The capture tool asks it after it has set a switch for a "before" of the same build
	 * (capture.py --old-way), and keeps nothing of a run whose log does not say "on" (the judge's read of
	 * quests-002-fix-1: a switch the game ignored would label today's game as the before).
	 */
	UFUNCTION(Exec)
	void BSOldWay(const FString& Name);
};
