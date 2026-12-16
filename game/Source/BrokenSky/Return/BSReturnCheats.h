#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSReturnCheats.generated.h"

class APawn;
class UBSReturnSubsystem;

/**
 * The test commands of the way back to the village (hud-001 point 5; Tools/Tests/hud_return.txt, hud_return_words.txt),
 * on the console and in test scripts, in development builds (a packaged one too). Checks write a line that ends in
 * PASS, or an Error line that ends in FAIL. The player's own hero is the one asked.
 */
UCLASS()
class BROKENSKY_API UBSReturnCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call every frame. */
	static void RegisterWithCheatManagers();

	/** Ask to return, as the pause menu's row does. */
	UFUNCTION(Exec)
	void BSReturn();

	/** End the wait, as Escape does. */
	UFUNCTION(Exec)
	void BSReturnCancel();

	/** May he return, why not or when, why he counts as stuck, the villages found, where he would go. */
	UFUNCTION(Exec)
	void BSReturnStatus();

	/**
	 * A PASS line if it is so, else an Error line with FAIL. What: refused (none dead fight waiting cooldown),
	 * refused_last (the last refusal), stuck (none water trap noground noroom falling underworld), waiting (0 1),
	 * ended (the last end: arrived damage fight cast died cancelled noplace), village (the place he would go to now),
	 * near (a place id and metres, as "pl_dawnglade_square,60": he stands within that of its point), mounted (0 1),
	 * bar (1: the cast bar shows his wait), menu (0 1: the pause menu is open), reason (the row's small line in English,
	 * spaces as underscores; none for no line), row_enabled (0 1), found (a place id and 0 or 1, as "pl_gate_court,1"),
	 * rescued (at least so many falls under the world caught), in_trap (a trap's id, none or any), trap_watch (0 1: loaded
	 * in a trap and not yet put at the village), far (a safe place's id and metres: farther than that from its point).
	 */
	UFUNCTION(Exec)
	void BSReturnExpect(const FString& What, const FString& Value);

	/** The villages he has found: reset (Dawnglade only), add <id>, all. */
	UFUNCTION(Exec)
	void BSReturnFound(const FString& What = TEXT("reset"), FName PlaceId = NAME_None);

	/** The button rests so many more seconds (0: ready). */
	UFUNCTION(Exec)
	void BSReturnCooldown(float Seconds = 0.f);

	/** Write the save as if he stood with his feet at this point (inside rock, under the world, in a trap). */
	UFUNCTION(Exec)
	void BSReturnSaveAt(float X, float Y, float Z);

	/** The same, written as a save of a game before the way back (no section "return"): the slot is emptied first. */
	UFUNCTION(Exec)
	void BSReturnSaveOld(float X, float Y, float Z);

	/** Keep every save section but the hero's own and the way back's, and the hero's health, for BSReturnExpectSame. */
	UFUNCTION(Exec)
	void BSReturnRemember();

	/** PASS if the sections and the health kept by BSReturnRemember are as they were (quests, the bag and the rest). */
	UFUNCTION(Exec)
	void BSReturnExpectSame();

	/**
	 * The row's words and its small lines as the game shows them now, in the language it is in (for a run that switches
	 * the language with the menu's own row: the log stays in Saved). expect_translated: PASS if each differs from its
	 * English source; expect_english: PASS if each is its English source.
	 */
	UFUNCTION(Exec)
	void BSReturnRowText(const FString& Expect = TEXT(""));

private:
	APawn* GetHero() const;
	UBSReturnSubsystem* GetReturn() const;
	void Verdict(const FString& Line, bool bPass) const;

	/** BSReturnRemember's sections and health. */
	FString Remembered;
	float RememberedHealth = -1.f;
};
