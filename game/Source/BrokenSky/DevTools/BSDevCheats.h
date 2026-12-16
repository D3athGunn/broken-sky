#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSDevCheats.generated.h"

/**
 * The admin panel's console commands (UBSDevSubsystem), in development builds and test scripts. Each takes the rest of
 * its line as one string and reads its own words, so a packaged game (which fills in no default argument) runs
 * exactly what the editor's game does.
 *
 *   BSDev place gate_court        BSDev quest q_the_dark_beacon key     BSDev time golden     BSDev tour 3
 *   BSDevPanel 1 | 0 | toggle | <page>      BSDevClick Gate Court      BSDevExpect at gate_court 5
 */
UCLASS()
class BROKENSKY_API UBSDevCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** One action of the panel: panel, page, place, goto, race, class, level, gear, bag, quest, spawn, party, time, photo, ui, god, fly, speed, slomo, tour, title, wait, reset, status. */
	UFUNCTION(Exec)
	void BSDev(const FString& Line);

	/** Open (1) or close (0) the panel, the other of the two (toggle or nothing), or open it at a page (its number or name). */
	UFUNCTION(Exec)
	void BSDevPanel(const FString& Line);

	/** A test's check: idle, panel, page, at, mount, class, level, race, creature, party, sun, god, fly, speed, ui. Error unless it holds. */
	UFUNCTION(Exec)
	void BSDevExpect(const FString& Line);

	/** A click through Slate on the panel's button or tab with these words, as the mouse would make it. */
	UFUNCTION(Exec)
	void BSDevClick(const FString& Words);

	/**
	 * A test's check of the level itself (levelfix-001, 9 Dec 2026): BSLevelExpect <tag> [<tag> ...] <least> [<most>]
	 * [mesh <name>] [near <x> <y> <cm>] [pieces], in that order, the bounds whole numbers. So many actors the game
	 * shows carry every tag given (and that mesh, within so many cm of that point); with "pieces", each instance of
	 * their instanced meshes counts (Highcrown's modules), and each plain mesh; error unless they do. A builder tags each piece with its own
	 * tag and its group's (Tools/Land/ue_place_land.py: "QuestSites quest_croft"), and tags are kept in a packaged
	 * build, so a test there sees whether the level it was packaged with holds the builder's pieces. The first one's
	 * place and mesh go into the log.
	 */
	UFUNCTION(Exec)
	void BSLevelExpect(const FString& Line);

	/** The panel's state and the hero's in the log. */
	UFUNCTION(Exec)
	void BSDevStatus();

	/**
	 * What runs: actors and components whose tick is on, by class, and the skeletal meshes, how many were drawn
	 * lately and how many would pose this frame. A measure for the performance pass; it changes nothing.
	 */
	UFUNCTION(Exec)
	void BSPerfCount();

	/**
	 * How often far bodies are posed (Animation/BSAnimCost.h), set anew for every body in the level: posed every frame
	 * within EveryFrameWithin cm, every second frame within SecondFrameWithin cm and every third beyond; Fill 1 fills
	 * the skipped frames in between two poses; Carry 1 carries a far AI player on along his way between two placings.
	 * A test's hand for a before and an after in one game: "BSAnimCost 238 336 1 0" is the game as it was until
	 * 2 Dec 2026 (the engine's own numbers, which fill the skipped frames in), "BSAnimCost 7000 13000 1 1" the game as it is.
	 */
	UFUNCTION(Exec)
	void BSAnimCost(float EveryFrameWithin = 7000.f, float SecondFrameWithin = 13000.f, int32 Fill = 1, int32 Carry = 1);

	/**
	 * The bodies the game saves on that were drawn lately, by distance from the player: how many are posed every frame,
	 * every second, every third; how many have their skipped frames filled in; the nearest body posed less than every frame.
	 */
	UFUNCTION(Exec)
	void BSAnimRates();
};
