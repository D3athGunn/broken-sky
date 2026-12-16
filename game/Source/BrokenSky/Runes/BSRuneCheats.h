#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSRuneCheats.generated.h"

class APawn;
class UBSRuneSubsystem;

/**
 * The test commands of the rune stones (runes-001; Tools/Tests/runes_*.txt), on the console and in test scripts, in
 * development builds (a packaged one too). Checks write a line that ends in PASS, or an Error line that ends in FAIL. The
 * player's own hero is the one asked.
 */
UCLASS()
class BROKENSKY_API UBSRuneCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call every frame. */
	static void RegisterWithCheatManagers();

	/** Every stone: its kind, where it stands, whether it is in the level, found, resting for him. */
	UFUNCTION(Exec)
	void BSRuneList();

	/** Stand Metres before the stone's carved face, facing it (on the ground there). */
	UFUNCTION(Exec)
	void BSRuneGo(FName StoneId = NAME_None, float Metres = 2.2f, float Turn = 0.f);

	/** Touch the stone (none: the one in his reach, as F does). */
	UFUNCTION(Exec)
	void BSRuneTouch(FName StoneId = NAME_None);

	/** Sped-up time: the clock of the blessings runs so many seconds on at once (where the rules run). */
	UFUNCTION(Exec)
	void BSRuneSkip(float Seconds = 60.f);

	/** His blessings, their time, the stones that rest for him, what they do. */
	UFUNCTION(Exec)
	void BSRuneStatus();

	/** Every stone found (on, for the map's pictures), or none (off). */
	UFUNCTION(Exec)
	void BSRuneFindAll(int32 On = 1);

	/** The stone's actor taken out of the world (a test's hand): the level has not got it now, as a checkout's level before
	 *  the stones were handed over has none of them. */
	UFUNCTION(Exec)
	void BSRuneRemove(FName StoneId);

	/** His health set to this share of his greatest (a wounded hero, for the check "kept"). */
	UFUNCTION(Exec)
	void BSRuneWound(float Share = 0.5f);

	/** The script's later lines wait until this machine has shown at least Count flares (any stone, any hero), at most
	 *  Most seconds; an Error line with FAIL when it gives up. Online: one client's step waits for another's touch. */
	UFUNCTION(Exec)
	void BSRuneWaitFlares(int32 Count = 1, float Most = 20.f);

	/**
	 * A PASS line if it is so, else an Error line with FAIL. What:
	 *  count (his blessings), has (a kind), lacks (a kind), left ("vigour,590,600": seconds left within),
	 *  refused (the last refusal: none nohero nostone dead far resting; "resting,2": and it was his second refusal, so
	 *    that an old refusal never passes for a new one), given (exactly so many blessings given),
	 *  effect ("vigour,10": a kind and the design's percent: its stat now against his without blessings, exactly as its
	 *    tooltip says, and the tooltip's time), blows ("warding,-10": the same, and real blows of a beast and of another
	 *    creature near him through the combat's own sum; his health is put back as it was),
	 *  kept (up or down: the last change of his greatest health by his blessings since his last BSRuneWound, in the last
	 *    2 s, went so, and his health, alive and wounded, kept its share of it, read in that change's own frame),
	 *  killxp ("cr_meadow_horse,10,1": the player's last kill was of this creature and was his first (a new one), and the
	 *    experience it gave was his gear's factor and this percent more, as the combat's own sum rounds it),
	 *  unblessed (1: every number of his as without blessings),
	 *  found (so many stones found), marks (so many rune stones on his map), row (so many icons under his frame),
	 *  inlevel (so many stones' actors in the level), glow ("rune_x,3": the stone's glow now at least that),
	 *  flares (exactly so many flares shown on this machine: another player's touch flares here too),
	 *  lights (exactly so many point lights registered on the stones' actors now: one while a stone flares, none after),
	 *  prompt (1: the prompt is the stone's), dead (0 1).
	 */
	UFUNCTION(Exec)
	void BSRuneExpect(const FString& What, const FString& Value);

private:
	APawn* GetHero() const;
	UBSRuneSubsystem* GetRunes() const;
	void Verdict(const FString& Line, bool bPass) const;
};
