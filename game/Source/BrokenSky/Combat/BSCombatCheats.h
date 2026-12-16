#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSCombatCheats.generated.h"

class UBSCombatComponent;

/**
 * Combat's test commands, on the console and in test scripts (Tools/Tests/combat_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 */
UCLASS()
class BROKENSKY_API UBSCombatCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** One creature of a kind, Forward cm in front of the player and Right cm to its right. It lives there. */
	UFUNCTION(Exec)
	void BSCombatSpawn(FName CreatureId = NAME_None, float Forward = 800.f, float Right = 0.f);

	/** A camp of Count creatures within Radius of a point Forward cm in front of the player. */
	UFUNCTION(Exec)
	void BSCombatCamp(FName CreatureId = NAME_None, int32 Count = 4, float Radius = 1200.f, float Forward = 2500.f);

	/** The design's own camps, where they are in the zone. */
	UFUNCTION(Exec)
	void BSCombatDesignCamps();

	/** Every creature and camp goes. */
	UFUNCTION(Exec)
	void BSCombatClear();

	/** Every herd with bodies in the level gallops its loop now (by itself it does every two to four minutes). */
	UFUNCTION(Exec)
	void BSCombatHerdRun();

	/** The player's keys, pressed by a script: Tab (1 goes backwards), a click on the nearest creature, Escape, a slot of the action bar. */
	UFUNCTION(Exec)
	void BSCombatTab(int32 Backwards = 0);

	UFUNCTION(Exec)
	void BSCombatClickNearest();

	/** The player's target becomes the nearest living creature of a kind within Radius cm, wherever the camera looks. */
	UFUNCTION(Exec)
	void BSCombatTargetNearest(FName CreatureId = NAME_None, float Radius = 8000.f);

	/** The nearest creature of a kind within 60 m follows the player's hero (1), or stops following (0). */
	UFUNCTION(Exec)
	void BSCombatFollow(FName CreatureId = NAME_None, int32 On = 1);

	/** An error line (a failed test) if the player has killed fewer than this many since the level began. */
	UFUNCTION(Exec)
	void BSCombatExpectKills(int32 AtLeast = 1);

	/** An error line unless the player and those who fight for him (his party) have killed so many creatures of this kind since the level began. */
	UFUNCTION(Exec)
	void BSCombatExpectKilled(FName CreatureId = NAME_None, int32 AtLeast = 1);

	/**
	 * board-001's check of a kill's experience: the player's last kill was of CreatureId and taught Expected experience
	 * (-1: what the design's rule gives, round(the creature's xp x the share for the two levels x worn gear)). One line
	 * with the levels, the share and the sum, for the table; an Error if it is not so.
	 */
	UFUNCTION(Exec)
	void BSCombatExpectKillXp(FName CreatureId, int32 Expected = -1);

	/**
	 * armour-light-001's check of a creature's loot: the kill's own roll (UBSCombatSubsystem::RollDrops)
	 * run Times times with nobody given anything; one line per item with how often it came up. With an Item,
	 * an Error unless it came up AtLeast to AtMost times.
	 */
	UFUNCTION(Exec)
	void BSCombatRollDrops(FName CreatureId, int32 Times = 1000, FName Item = NAME_None, int32 AtLeast = 0, int32 AtMost = 0);

	/** A click at a point of the screen, in pixels. */
	UFUNCTION(Exec)
	void BSCombatClick(float X = 640.f, float Y = 360.f);

	UFUNCTION(Exec)
	void BSCombatEscape();

	UFUNCTION(Exec)
	void BSCombatUse(int32 Slot = 1);

	/** The action bar's key-down and key-up path. */
	UFUNCTION(Exec)
	void BSCombatKey(int32 Slot, int32 Down);

	/** Auto-attack on (1) or off (0). */
	UFUNCTION(Exec)
	void BSCombatAuto(int32 On = 1);

	/** Turn the player's hero to its target (the camera stays). */
	UFUNCTION(Exec)
	void BSCombatFaceTarget();

	/** Make the player a hero of this class (cl_knight, cl_archer, cl_mage, cl_mender, cl_skirmisher) at its level. */
	UFUNCTION(Exec)
	void BSCombatClass(FName ClassId = NAME_None);

	/** He is made at this level: he knows what it allows of his class and his tree. */
	UFUNCTION(Exec)
	void BSCombatLevel(int32 Level = 1);

	/**
	 * A level gained in play (task skills-001): nothing of the tree is taught, the trainer does that. A command of its own
	 * and not a second word of BSCombatLevel: a packaged build has no default values for a command's words, so
	 * "BSCombatLevel 6" failed there with a second one ("Bad or missing property").
	 */
	UFUNCTION(Exec)
	void BSCombatLevelUp(int32 Level = 1);

	// ---- the skill trees and the races (task skills-001)

	/** The branch a hero made at a level takes ("a", "b"; "none": his name chooses), and he is made at his level again with it. */
	UFUNCTION(Exec)
	void BSCombatBranch(FName Branch = NAME_None);

	/** A node of his tree is taught to him at once, with no trainer and no silver (a test's hand). */
	UFUNCTION(Exec)
	void BSCombatTeach(FName NodeId = NAME_None);

	/** The level 6 choice is undone, with no trainer and no silver. */
	UFUNCTION(Exec)
	void BSCombatForgetChoice();

	/** He is of this race for combat, whatever his body (the War Pigs' stand-in); "none" gives the body's race back. */
	UFUNCTION(Exec)
	void BSCombatRace(FName RaceId = NAME_None);

	/** An error line if he does not hold the node (Known 1) or holds it (Known 0); and what its state is. */
	UFUNCTION(Exec)
	void BSCombatExpectNode(FName NodeId = NAME_None, int32 Known = 1);

	/** Every skill he has, slot by slot, with its numbers as they are now (rank and talents in), his branch and his race. */
	UFUNCTION(Exec)
	void BSCombatSkills();

	/** The player's aiming: classic (a skill for one foe needs a chosen target) or mixed (it finds its own aim). Saved for the machine. */
	UFUNCTION(Exec)
	void BSCombatAim(const FString& Mode = TEXT("classic"));

	/** A test's check (skills-001): 1, a slot's key is held in mixed aiming and its ring is shown (of that slot, if one is named); 0, no key is held and no ring is shown. */
	UFUNCTION(Exec)
	void BSCombatExpectRing(int32 Shown = 1, int32 Slot = 0);

	/**
	 * For a test: where the aim's pointer stands, as if the mouse were there. "unit <creature id>": over the nearest such
	 * creature; "ahead <cm>": over the ground that far along the hero's facing; "none": the real pointer again.
	 */
	UFUNCTION(Exec)
	void BSCombatPointer(const FString& Where = TEXT("none"));

	/**
	 * The server's check of whose skill it is (FBSNetSkill::MayUse, task skills-001), asked in single player for every
	 * skill of the player's bar, for another race's ability and for a node he does not hold: an error line wherever the
	 * server's verdict and the client's own (CanUseSkill) disagree on "his" and "not his", or on a cooldown.
	 */
	UFUNCTION(Exec)
	void BSCombatServerCheck();

	/** An error line if the player's target is not of this creature kind (none: if he has any target), or is not picked by the game when Picked is 1. */
	UFUNCTION(Exec)
	void BSCombatExpectTarget(FName CreatureId = NAME_None, int32 Picked = -1);

	/** Set the player's health (to be killed quickly, or to see it come back out of combat). */
	UFUNCTION(Exec)
	void BSCombatHealth(float Health = 10.f);

	/** Set the health of the player's target (a creature brought under half its health for a test). */
	UFUNCTION(Exec)
	void BSCombatTargetHealth(float Health = 10.f);

	/** The creatures' cost measures (pose only when seen, a lower rate when far, no movement for one that stands alone): 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSCombatSaving(int32 On = 1);

	/** A test's player fights for the hero until it has killed Goal creatures of a kind, or the hero dies (an error line). Goal 0 stops it. With QuitWhenDone 1 the game ends two seconds after. Between fights it rests while its health is under RestUnderPercent (0: never). */
	UFUNCTION(Exec)
	void BSCombatBot(FName CreatureId = NAME_None, int32 Goal = 6, int32 QuitWhenDone = 0, float RestUnderPercent = 60.f, int32 MayDie = 0);
	// With MayDie 1 the test means the hero to die: his death is no error line, and it is one if he has not died within 90 s.

	/**
	 * The same fight by one class after another at one place of the zone: for each of the five classes (or the one
	 * named) the design's camps are made anew, the hero is put at X, Y as that class at Level with all his health,
	 * and the test's player is to kill Goal of the kind, resting between fights. One line for each class
	 * ("BSCombatBot: done." or "died."), one for the series; with QuitWhenDone 1 the game ends after it.
	 */
	UFUNCTION(Exec)
	void BSCombatSeries(FName CreatureId = NAME_None, int32 Goal = 6, int32 Level = 1, float X = 0.f, float Y = 0.f, int32 QuitWhenDone = 1, float RestUnderPercent = 60.f, FName OnlyClass = NAME_None);

	/** How many creatures may fight one hero at once, for this run of the game (the design: 2; 0: no limit; -1: the settings' again). */
	UFUNCTION(Exec)
	void BSCombatEngagers(int32 Most = -1);

	/** Every creature of a kind (any kind if none) with a body within Radius cm of the player fights him now: a whole ground pulled at once. */
	UFUNCTION(Exec)
	void BSCombatGather(FName CreatureId = NAME_None, float Radius = 6000.f);

	/** One line for each camp: where it is, how many live there and how their homes sit on the ground. */
	UFUNCTION(Exec)
	void BSCombatGrounds();

	/** An error line unless the player is dead (Dead 1) or alive (Dead 0). */
	UFUNCTION(Exec)
	void BSCombatExpectDead(int32 Dead = 1);

	/** An error line unless a living creature of the kind within Radius cm of the player is in this state ("fight", "return", "idle", "waiting": in a fight and waiting its turn), or, with Wanted 0, unless none is. */
	UFUNCTION(Exec)
	void BSCombatExpectState(FName CreatureId = NAME_None, FName StateWord = NAME_None, int32 Wanted = 1, float Radius = 6000.f);

	/**
	 * The player gains experience (levels rise by the design's curve, and with them the skills learned). With the word
	 * "other" the nearest other living player (an AI player) gains it instead: a test's way to see another's level
	 * gained; the line says who it was and how far away. With a third word, an Error line unless the level is that
	 * afterwards (a test that needs the level to rise). Any other second word is an Error and gives nothing.
	 */
	UFUNCTION(Exec)
	void BSCombatXp(int32 Amount = 100, FName Whom = NAME_None, int32 ExpectLevel = 0);

	/** The dead player stands again at once (what the interface's release button calls). */
	UFUNCTION(Exec)
	void BSCombatRelease();

	/** Log the player, its target, its action bar and every creature. */
	UFUNCTION(Exec)
	void BSCombatStatus();

	/** Hold the target on its mark and check how far a real skill moved it on the floor. */
	UFUNCTION(Exec)
	void BSCombatPushMark();

	UFUNCTION(Exec)
	void BSCombatExpectPush(float Least, float Most);

	/** Check the same view the player sees. Use -1 for an absent effect. */
	UFUNCTION(Exec)
	void BSCombatExpectStatus(FName Who, FName Kind, float MinLeft, float MaxLeft, int32 Points = -1);

	/** Log every combat event as it happens: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSCombatLog(int32 On = 1);

	/** Names, health and state over every unit, a ring under the target: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSCombatDebug(int32 On = 1);

	/** A test's watch of bodies sharing a place: 1 begins counting (and clears the count), 0 ends it. */
	UFUNCTION(Exec)
	void BSCombatApartWatch(int32 On = 1);

	/**
	 * Says how near every creature within 8 m of the player is to the nearest body now, and what the watch has
	 * counted since the last call. An error line (a failed test) if two bodies overlap now; if a creature and a
	 * hero or an AI player overlapped deeper than 10 cm for more than MaxSeconds, or deeper than MaxDeep cm; or if
	 * two creatures did for more than MaxBeastSeconds or deeper than MaxBeastDeep (long bodies that turn beside
	 * each other brush flanks for moments: the push parts them).
	 */
	UFUNCTION(Exec)
	void BSCombatApart(float MaxSeconds = 0.3f, float MaxDeep = 30.f, float MaxBeastSeconds = 2.f, float MaxBeastDeep = 60.f);

	/**
	 * A fixed camera of the test's own, Distance cm from the player (What "player") or from the nearest creature of
	 * a kind, looking along Yaw and Pitch (a pitch of -89 looks straight down on it). It stays where it is put.
	 */
	UFUNCTION(Exec)
	void BSCombatWatch(FName What = NAME_None, float Distance = 700.f, float Yaw = 0.f, float Pitch = -10.f);

	/** The view goes back to the player's own camera. */
	UFUNCTION(Exec)
	void BSCombatWatchOff();

	/** An error line (a failed test) unless the nearest living creature of that kind is within Within cm of the player's body. */
	UFUNCTION(Exec)
	void BSCombatExpectNear(FName CreatureId = NAME_None, float Within = 500.f);

	/**
	 * A test's check of the howls (wolf-001): an error line unless the living creatures of that kind within Radius cm of
	 * the player's hero have howled at least AtLeast times in all since they were made; with AtLeast 0, unless there are
	 * such creatures and none of them has howled (by day). The line names each, its level, its state and its howls, and
	 * the sun's height.
	 */
	UFUNCTION(Exec)
	void BSCombatExpectHowls(FName CreatureId = NAME_None, int32 AtLeast = 1, float Radius = 20000.f);

	/** An error line (a failed test) unless the player's hero is in the saddle (1) or on foot (0): the end states
	 *  exactly; getting on is not yet in the saddle and getting off is not yet on foot. */
	UFUNCTION(Exec)
	void BSCombatExpectMount(int32 Riding = 1);

	/** The player's next dash (Slip Step, Shield Rush, Leap Back) is cut short after so many cm, as a stun would cut
	 *  it; with -1, in its target's middle: a test puts him inside his target and reads where the dash leaves him. */
	UFUNCTION(Exec)
	void BSCombatDashCut(float AfterCm = -1.f);

	/** An error line (a failed test) unless the player's hero stands free (in no wall and in no other body), on
	 *  ground he can walk on, with his feet at AboveZ or higher (a dash that did not go off a ledge). */
	UFUNCTION(Exec)
	void BSCombatExpectFree(float AboveZ = -100000.f);

	/** The player's target dies of a blow of his, now; with FromInside 1 he is first put in its middle (a test of
	 *  where a body falls when its killer stands in it). */
	UFUNCTION(Exec)
	void BSCombatKillTarget(int32 FromInside = 0);

	/** The player's hero dies now, as of a blow from nobody (pig-fall-001: a test that knows when he falls, to take its
	 *  pictures at set times of the fall; BSCombatHealth 1 waits for a creature's next blow). */
	UFUNCTION(Exec)
	void BSCombatDieNow();

	/** An error line (a failed test) unless a dead creature lies within Radius cm of the player's hero and every one
	 *  that does lies Gap cm or more from his body (footprint to footprint). */
	UFUNCTION(Exec)
	void BSCombatExpectDeadClear(float Gap = 25.f, float Radius = 600.f);

	/** A blow out of nowhere on the player's hero, for this much: it puts him in a fight as a creature's blow does,
	 *  and one for more than his health kills him (the mount's tests: struck or killed while getting on). */
	UFUNCTION(Exec)
	void BSCombatStrike(float Amount = 1.f);

	/** An error line (a failed test) unless the player's hero is in a fight (1) or out of one (0). */
	UFUNCTION(Exec)
	void BSCombatExpectFight(int32 Fighting = 1);

	/**
	 * The line of sight's two holes, before and after 947745bf (the reviewer's first finding, 22 Nov 2026), on the
	 * player's hero and his target. Ask 0 puts the case's boxes on the line from his eyes to his target (box shapes
	 * that block a look and nobody's step) and stuns the target; Ask 1 asks the line the old way (bs.OldWay.Sight 1)
	 * and now, says both (yes where the answer is the right one), and takes the boxes away. 1: seventeen hidden boxes
	 * (seen through), then a wall; 2: his eyes inside a box 4 m deep; 3: inside one 1 m deep (in sight both ways).
	 */
	UFUNCTION(Exec)
	void BSCombatSightHole(int32 Case = 1, int32 Ask = 0);

	/** Asked while a loading screen or the title hides the world: the player's hero's health now, and again in the frame
	 *  it lifts (MaxSeconds at the most); unchanged, and alive, is a yes (the playtest, 22 Nov 2026: struck under it). */
	UFUNCTION(Exec)
	void BSCombatExpectSpared(float MaxSeconds = 30.f);

	/** One creature made Offset cm from the middle of the nearest AI player's body (0: in the very place he stands). */
	UFUNCTION(Exec)
	void BSCombatSpawnOnAI(FName CreatureId = NAME_None, float Offset = 0.f);

	/**
	 * The comb (BSCombatComb.h): every skill of the class, then the plain attack, used once by the player's hero on
	 * creatures of a kind, on every body the class can be ("all") or one ("orc_f"), each use checked against
	 * classes.json, effects.json and audio.json. Pictures: the first word of the pictures' names (the test's name), or
	 * none. With 1 the game ends three seconds after its last line.
	 */
	UFUNCTION(Exec)
	void BSCombatComb(FName ClassId = NAME_None, int32 Level = 4, FName CreatureId = NAME_None, const FString& Bodies = TEXT("all"), const FString& Pictures = TEXT("none"), int32 QuitWhenDone = 0);

	/**
	 * The comb of the creatures (BSCombatComb.h): every kind of creatures.json ("all") or one, met by a knight of its
	 * own level and checked against the design: numbers, notice, blows, abilities, giving up, death, xp, drops, voice.
	 */
	UFUNCTION(Exec)
	void BSCombatCombKinds(const FString& Kinds = TEXT("all"), const FString& Pictures = TEXT("none"), int32 QuitWhenDone = 0);

	/**
	 * The line of sight (BSCombatSight.h): every ranged skill of one class or all five, asked and used with nothing, a
	 * house, a rock, a wall, the ground, a tree, a bush, a fence or a creature between the player's hero and his target.
	 */
	UFUNCTION(Exec)
	void BSCombatSight(const FString& Classes = TEXT("all"), const FString& Pictures = TEXT("none"), int32 QuitWhenDone = 0);

	/**
	 * Attacks go on while he moves (BSCombatCircle.h, task combat-001): one class or all five fight a Furrow Boar, turn,
	 * side-step, run round it for Seconds with jumps and the other skills pressed, stop, run away and come back; the
	 * swings, the blows and the skills are counted. OldWay 1 plays it by the rules of before the task (bs.OldWay.Fight 1)
	 * and a failed check is then a plain line. LagSeconds: how much later a server's judgement of each attack is played.
	 */
	UFUNCTION(Exec)
	void BSCombatCircle(const FString& Classes = TEXT("all"), float Seconds = 10.f, const FString& Pictures = TEXT("none"), int32 QuitWhenDone = 0, int32 OldWay = 0, float LagSeconds = 0.3f);

	/**
	 * A left click in a fight (BSCombatClickTest.h, task combat-001): a Knight fights a Furrow Boar and clicks the ground,
	 * a wall, the sky, another boar, the foe and its name plate, the action bar and the target frame, clicks in a cast,
	 * and drags; whether the plain attack and the target stay is checked after each. OldWay 1 switches on the click of
	 * before the task's last point (bs.OldWay.Click 1), and a failed check is then a plain line.
	 */
	UFUNCTION(Exec)
	void BSCombatClickTest(const FString& Pictures = TEXT("none"), int32 QuitWhenDone = 0, int32 OldWay = 0);

	/**
	 * The trees' test (BSCombatTrees.h, task skills-001): every skill of each class's bar, slots 1 to 7, used through the
	 * player's own path on Furrow Boars, in classic aiming (branch a) and mixed aiming (branch b), each use judged by
	 * whom it struck or healed and what it laid. Classes "all" or a list; Aims "classic", "mixed" or "both". With Races
	 * set ("all" or a list), the races' test instead: each race's trait measured and its ability used and judged.
	 */
	UFUNCTION(Exec)
	void BSCombatTrees(const FString& Classes = TEXT("all"), const FString& Aims = TEXT("both"), int32 Level = 10, const FString& Races = TEXT("none"), int32 QuitWhenDone = 0);

private:
	UBSCombatComponent* GetPlayer() const;
	TWeakObjectPtr<UBSCombatComponent> PushTarget;
	FVector PushStart = FVector::ZeroVector;

	TWeakObjectPtr<class ACameraActor> TestCamera;

	TArray<TWeakObjectPtr<class AActor>> SightHoleBoxes;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatComb> Comb;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatCombKinds> CombKinds;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatSight> Sight;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatCircle> Circle;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatClickTest> ClickTest;

	UPROPERTY(Transient)
	TObjectPtr<class UBSCombatTrees> Trees;
};
