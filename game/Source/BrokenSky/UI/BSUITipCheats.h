#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSUITypes.h"
#include "BSUITipCheats.generated.h"

class ACharacter;
class UBSCombatComponent;
class UBSInventoryComponent;
class UBSUISubsystem;

/**
 * The checks that a tooltip's numbers are the numbers the game applies, on the
 * console and in test scripts (Tools/Tests/tips_*.txt). An extension of the cheat manager like UBSUICheats: there in
 * development builds, gone in shipping.
 *
 * A tooltip tells its numbers twice: in its lines, and under names in FBSUITooltip::Facts ("if.health", "damage.min",
 * "use.cooldown"), written at the same place from the same value. These commands do the thing for real (wear the
 * piece, eat the loaf, cast the skill on a target) and compare what the game did with the facts. A difference is an
 * Error line ("BSTipCheck... NO, ..."), which a test run counts.
 */
UCLASS()
class BROKENSKY_API UBSUITipCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/**
	 * Put on every wearable of the design this hero may wear, one after another, and take each off again. Before each:
	 * its tooltip. After each: his greatest health, the factor on his damage and his healing, the share of a blow he
	 * takes (a real blow too, when his health allows one of 200), his critical chance, his speed on foot, his
	 * experience from kills, his jump and his camera, and the accessories' effects (acc-001: the factor on a quest's
	 * experience, on his mount's speed, the health a kill gives back), each compared with what the tooltip's "if you
	 * equip it" told. Every stat and the effect of the design's row must have its line with the row's number, and no
	 * wearable may do nothing. A weapon's damage line is compared with what his first skill does with it in the hand.
	 * Run it as each class, then BSTipCheckWearAll.
	 */
	UFUNCTION(Exec)
	void BSTipCheckWear();

	/**
	 * An accessory's "health back on a kill" for real (acc-001): the hero needs a living target. The item is put on
	 * (given first), his health set to half, the target killed by a blow of his through the path every kill takes; the
	 * health he got back is compared with the tooltip's "Each creature you kill gives you back N% of your health". The
	 * item comes off again. Run it at the top level (a kill that raises his level fills his health anyway).
	 */
	UFUNCTION(Exec)
	void BSTipCheckKill(FName ItemId);

	/**
	 * An accessory's "mounted speed" for real (acc-001): the hero must sit on his mount. His top speed now (what his
	 * movement is given each frame), then with the item put on (given first); the share it rose by is compared with the
	 * tooltip's "Your mount runs N% faster". The item comes off again.
	 */
	UFUNCTION(Exec)
	void BSTipCheckMount(FName ItemId);

	/** After BSTipCheckWear as every class: an Error for each wearable of the design nobody could put on. */
	UFUNCTION(Exec)
	void BSTipCheckWearAll();

	/**
	 * Use one thing from the bag (it is given if he has none; his health is set low first if it restores health) and
	 * compare: health at once, health over its seconds (measured at half and at nine tenths of the time), the wait
	 * that begins (and that every thing sharing the wait waits too), the slots a pack adds, whether one is used up.
	 * The measurements over time write their lines when they are due: give the test the seconds.
	 */
	UFUNCTION(Exec)
	void BSTipCheckUse(FName ItemId = NAME_None);

	/**
	 * The skills. What is one of:
	 *   begin   read the tooltip of every skill of his class he knows (his race's ability must have one too, but is
	 *           not measured here: see races) and watch every hit and heal of his from now on: each is
	 *           compared, as it lands, with the tooltip's range (the critical range for a critical hit; the number a
	 *           second for a circle on the ground), and each use's length and the cooldown it begins with the
	 *           tooltip's, at the moment it begins;
	 *   ward    his shell of light now is what the tooltip of his warding skill told;
	 *   guard   a blow of 100 now takes what the tooltip of his guarding skill told, and the guard runs as long;
	 *   target  his target's stun, hold or slow now is what the tooltip of the skill named in AtLeast's place told
	 *           (BSTipCheckSkills target 2: the skill of slot 2);
	 *   races   (skills_races) watch his race's ability, whichever race he is when he uses it: its tooltip is read at
	 *           the use, and the use is compared with it as above (hits, heals, the use's length and cooldown); a
	 *           shell, a guard or a burst it lays is compared on the next frame (the judge's read of the answers);
	 *   expect  every skill whose tooltip was read was used at least AtLeast times, and each told thing measured
	 *           apart: a skill that does damage hit at least AtLeast times its hits a use (Six Cuts: 6), one that heals
	 *           healed AtLeast times, a stun, hold, slow, shell, guard or burst was compared AtLeast times; nothing was
	 *           wrong.
	 */
	UFUNCTION(Exec)
	void BSTipCheckSkills(FName What = NAME_None, int32 AtLeast = 1);

	/**
	 * A weapon in a fight (weapons-002): put it in his hand (into the bag first if he has none), read its tooltip's blow
	 * and, from now on, compare every hit of his class's first skill as it lands with that blow (the critical range for a
	 * critical hit), as BSTipCheckSkills begin does for the skills: then use the skill on a creature and end with
	 * "BSTipCheckSkills expect N". RuleMin and RuleMax, when given, are the blow the weapon's rule makes for a hero of
	 * his level (game/Tools/Gear/make_weapon_tests.py works them out from design/items.json): the tooltip must say them.
	 * The skill's own tooltip must say the same blow.
	 */
	UFUNCTION(Exec)
	void BSTipCheckWeapon(FName ItemId = NAME_None, float RuleMin = -1.f, float RuleMax = -1.f);

	/**
	 * Every item's tooltip and every skill's of this hero's class as text, in the language now, into
	 * Saved/Rounds/<Name>_<language>.md: the lines as they are drawn, a section's gap as an empty line, a green line
	 * marked [+], a red one [-], an italic one in asterisks. Tools/Items/tooltips.py lays the languages side by side.
	 */
	UFUNCTION(Exec)
	void BSTipExport(const FString& Name = TEXT("tooltips"));

	/** One item's tooltip (or a skill's, by its id) in the log, line by line, with its facts. */
	UFUNCTION(Exec)
	void BSTipShow(FName Id = NAME_None);

	/**
	 * The tooltip of an item or a skill has a line with these words (spaces written as underscores); Wanted 0: it has
	 * none. An Error line when it is otherwise.
	 */
	UFUNCTION(Exec)
	void BSTipExpect(FName Id = NAME_None, const FString& Words = TEXT(""), int32 Wanted = 1);

private:
	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);

	UFUNCTION()
	void HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);

	UFUNCTION()
	void HandleCast(UBSCombatComponent* Unit, FName SkillId, float Seconds);

	/** The player's hero and what the checks need of him; false (with an Error line under Command's name) when something is missing. */
	bool FindHero(const TCHAR* Command, UBSUISubsystem*& OutUI, UBSCombatComponent*& OutCombat, UBSInventoryComponent*& OutBag, ACharacter*& OutBody) const;

	/** The tooltip of an item or of a skill, by the id. */
	bool BuildTip(UBSUISubsystem* UI, FName Id, FBSUITooltip& Out) const;

	/** The skills' check: the tooltips read at "begin", and what landed since. */
	TMap<FName, FBSUITooltip> SkillTips;
	TMap<FName, int32> SkillHits;
	TMap<FName, int32> SkillHeals;
	/** A stun, hold, slow, shell or guard compared with the tooltip. */
	TMap<FName, int32> SkillEffects;
	TMap<FName, int32> SkillCasts;
	int32 SkillFaults = 0;
	/** BSTipCheckSkills races: the race's ability is read at its use. */
	bool bRaceWatch = false;
	TWeakObjectPtr<UBSCombatComponent> Watched;
};
