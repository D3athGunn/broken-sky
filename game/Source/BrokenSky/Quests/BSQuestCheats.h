#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSQuestCheats.generated.h"

class UBSQuestSubsystem;
class UBSBeaconEyeComponent;

/**
 * The quests' test commands, on the console and in test scripts (Tools/Tests/quests_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 * A quest is named by id (q_furrows_and_tusks) or by the id without its prefix (furrows_and_tusks).
 */
UCLASS()
class BROKENSKY_API UBSQuestCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** Every quest's state, the hero's level, silver, items and titles, the open window and the tracker. 1 lists the unavailable quests too. */
	UFUNCTION(Exec)
	void BSQuestStatus(int32 Everything = 1);

	/** The quest log as the interface gets it: each quest with its text, objectives and rewards. */
	UFUNCTION(Exec)
	void BSQuestLogDump();

	/** The Y key: accept the offer that is open, or hand in the open turn-in with the suggested reward. */
	UFUNCTION(Exec)
	void BSQuestYes();

	/** The N key: decline the offer, or close the window. */
	UFUNCTION(Exec)
	void BSQuestNo();

	UFUNCTION(Exec)
	void BSQuestAccept();

	UFUNCTION(Exec)
	void BSQuestDecline();

	/**
	 * The person's window asks for a thing of the bag (quests-002, the wounded man): give it this one (none: the first it
	 * lists), as the window's Give does. Then the window says what it lists.
	 */
	UFUNCTION(Exec)
	void BSQuestHandOver(FName Item = NAME_None);

	/** Hand in the open turn-in. Choice is the number of the reward to take, 1 to 5; 0 takes the one of the hero's class. */
	UFUNCTION(Exec)
	void BSQuestComplete(int32 Choice = 0);

	/** Give a quest up. */
	UFUNCTION(Exec)
	void BSQuestAbandon(const FString& Quest);

	/** A test only: give the quest up as a build before 22 Nov 2026 did (the lamps it lit stay lit) and forget which quest
	 *  used each point, as a save of such a build has it ("none": only the second). Then BSSaveNow writes a save of the
	 *  old kind, for the restore's reconcile. */
	UFUNCTION(Exec)
	void BSQuestAbandonOld(const FString& Quest);

	/** CHEAT: count an objective (o1, o2, ...) of an active quest Amount times, as if it had happened. */
	UFUNCTION(Exec)
	void BSQuestCount(const FString& Quest, FName Objective, int32 Amount = 1);

	/** CHEAT: every objective of an active quest is met: it is ready to hand in. */
	UFUNCTION(Exec)
	void BSQuestFinish(const FString& Quest);

	/** CHEAT: put a quest into the log without its giver and without asking its prerequisites. */
	UFUNCTION(Exec)
	void BSQuestStart(const FString& Quest);

	/**
	 * CHEAT: the quest window with one of a quest's own texts, whatever the log holds: "offer", "reminder" or
	 * "handin"; "none" closes it. For the check that no quest's words are cut (BSUICuts) in either language.
	 */
	UFUNCTION(Exec)
	void BSQuestShow(const FString& Quest, const FString& Which = TEXT("offer"));

	/** CHECK: at least Least and at most Most of a thing's bodies in the level glow now, as things an open quest wants gathered do. */
	UFUNCTION(Exec)
	void BSQuestExpectGlow(FName Object, int32 Least = 1, int32 Most = 100000);

	/** An error line unless between Least and Most bodies of the thing stand in the level (a quest-only thing has none
	 *  until its step comes; board-001). */
	UFUNCTION(Exec)
	void BSQuestExpectBodies(FName Object, int32 Least = 1, int32 Most = 100000);

	/** CHEAT: forget every quest, item, coin and title. */
	UFUNCTION(Exec)
	void BSQuestReset();

	/** A test's: 1 holds back the counting of deeds done already (a guild joined, a mount chosen) as a build from before
	 *  task items-001 did, to write an old save; 0 lets it count again. Memory only. */
	UFUNCTION(Exec)
	void BSQuestHoldCredits(int32 On = 1);

	/** A test's check: an Error in the log (so the test fails) unless the quest is in this state: unavailable, available, active, ready or done. */
	UFUNCTION(Exec)
	void BSQuestExpect(const FString& Quest, const FString& State);

	/** A test's check: an Error in the log unless the objective's count is this. */
	UFUNCTION(Exec)
	void BSQuestExpectCount(const FString& Quest, FName Objective, int32 Count);

	/** A test's check: an Error unless this point of a thing (from 1) is remembered as used (Used 1) or not (Used 0): a pig fed. */
	UFUNCTION(Exec)
	void BSQuestExpectUsed(FName Object, int32 Point, int32 Used);

	/** An error while the hero's body plays any clip of its own (a montage); the walk, run and idle of the graph are not
	 *  clips. Said where none may play: a thing used from a mount. (On foot his hands have had their clips since 14 Dec 2026: BSHandWorkExpect.) */
	UFUNCTION(Exec)
	void BSQuestExpectHeroStill();

	/** Answer the choice the open window asks (quests-002): Answer is its number, 1 or 2 (the swindler's plea; his table). */
	UFUNCTION(Exec)
	void BSQuestAnswer(int32 Answer);

	/** The swindler's shell game (quests-002): talk to him if need be and play a round (his window's first answer). */
	UFUNCTION(Exec)
	void BSShellPlay();

	/** Pick the cup in slot 1, 2 or 3 (from the hero's left) while a round waits for it. An Error if it does not. */
	UFUNCTION(Exec)
	void BSShellPick(int32 Slot);

	/** The round on a line: its phase, the swaps, where the ball was and is, the rounds played and won, the silver lost there. */
	UFUNCTION(Exec)
	void BSShellStatus();

	/** A test's check: an Error unless so many rounds were played since the level began and so much silver is lost at the table (the session's tally). Won must be 0. */
	UFUNCTION(Exec)
	void BSShellExpect(int32 Rounds, int32 Lost);

	/** A test's check: an Error unless the swindler is where his quest puts him: table, fled, bribed or held. */
	UFUNCTION(Exec)
	void BSSwindleExpect(const FString& State);

	/** A test's wait: the script holds until the swindler and his table are in the level (the people placed, his state
	 *  shown), at most Most seconds; an Error if they never come. A slow first start loads the people late. */
	UFUNCTION(Exec)
	void BSShellWait(float Most = 60.f);

	/** A click on the cup in a slot (1 to 3) as a player makes it: where that cup is on the screen now, through the
	 *  table's own test of what lies under the pointer. Says which slot the click found. */
	UFUNCTION(Exec)
	void BSShellClick(int32 Slot);

	/** A test's check: an Error unless no round runs and it left nothing behind (the hero's camera, his moves, his body
	 *  shown, the bars back). */
	UFUNCTION(Exec)
	void BSShellExpectIdle();

	/** The things of the world the quests name: counts, then each thing with a body or wanted by a quest (1: every thing) with its place and state. */
	UFUNCTION(Exec)
	void BSQuestObjects(int32 Everything = 0);

	/**
	 * Put the hero Distance cm from a thing, facing it along Yaw (0: he stands west of it and looks east; 180: east of it,
	 * looking west). Point counts from 1 (the third lamp: ob_skysteps_lamp 3).
	 */
	UFUNCTION(Exec)
	void BSQuestGoto(FName Object, int32 Point = 1, float Distance = 200.f, float Yaw = 0.f);

	/** The F key: pick up or use the nearest thing in reach; if there is none, talk to the nearest person as F does. */
	UFUNCTION(Exec)
	void BSQuestUse();

	/** Pick up or use a thing by name as a right click on it would (reach is checked). */
	UFUNCTION(Exec)
	void BSQuestUseAt(FName Object, int32 Point = 1);

	/** Take a mount at the open choice: its number, 1 to 6. */
	UFUNCTION(Exec)
	void BSQuestChoose(int32 Number = 1);

	/** CHEAT: hand the hero a quest item (it_beacon_lens), as if it had been looted or given: it goes into his bag. */
	UFUNCTION(Exec)
	void BSQuestGive(FName Item, int32 Count = 1);

	/** A test's check: an Error in the log unless the hero holds exactly this many of an item. */
	UFUNCTION(Exec)
	void BSQuestExpectItem(FName Item, int32 Count);

	/** A test's check: an Error in the log unless the quests of the log still need exactly this many of an item (what cannot be sold or thrown away). */
	UFUNCTION(Exec)
	void BSQuestExpectNeeded(FName Item, int32 Count);

	/**
	 * A test's check of a glide's mark (ob_glide_ring: the Practice Step; ob_leap_mark; ob_landing_ring): an Error unless
	 * so many of its poles have a body in the level now, its name shows (1) or is hidden (0), and the map has it as a goal
	 * of its own (1) or not (0). The line says where the first pole stands.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectMark(FName Object, int32 Poles = 1, int32 Named = 0, int32 Goal = 0);

	/** Log every seat (the chair, the benches, the fountain's ring): where, free or taken, and the one F would take now. */
	UFUNCTION(Exec)
	void BSQuestSeats();

	/** A test's legs: put the hero Distance cm in front of a seat (bench_1_a, fountain_seat_04, ob_sixth_chair), looking at it, the camera behind him. A thing's id (fountain_seat, bench_2) stands for its first spot nobody is on. */
	UFUNCTION(Exec)
	void BSQuestSeatGoto(FName Seat, float Distance = 150.f);

	/** A test's check: an Error in the log unless the hero is seated on this seat, or on any spot of this thing (none: unless he stands). */
	UFUNCTION(Exec)
	void BSQuestExpectSeated(FName Seat);

	/** A test's check, online: an Error in the log unless this machine has the hero of that name (spaces as underscores)
	 *  under this guild (none: under none), as his plate shows it here (his identity on this machine). */
	UFUNCTION(Exec)
	void BSQuestExpectGuildOf(const FString& Who, const FString& Guild);

	/** A right click on the seat F would take now, where it is on the screen (the world click's own code). */
	UFUNCTION(Exec)
	void BSQuestSeatClick();

	/** A test's check: an Error in the log unless this seat is taken (1) or free (0). */
	UFUNCTION(Exec)
	void BSQuestExpectSeatTaken(FName Seat, int32 Taken = 1);

	/** A test's check: an Error in the log unless this talk or told piece is being spoken now (sc_sixth_chair_tale). */
	UFUNCTION(Exec)
	void BSQuestExpectSaying(FName SequenceId);

	/** A test's hand: the creature the hero leads (the Lost Lamb) is put Forward cm ahead of him, as if he had led it there. */
	UFUNCTION(Exec)
	void BSQuestLedHere(FName Creature, float Forward = 300.f);

	/**
	 * A test's check of an escort's ambushes (wolf-001: Home Before Dark's wolves), the run now or else the one that
	 * ended last: an Error unless Sprung of them came out, none was passed by, none is out now and none was still alive
	 * when the run ended, every creature of those that came out stood in the world (each ambush's count, and no ambush
	 * ended without its bodies), each first stood inside its lair (its radius and 3 m), no other creature of their kinds
	 * came within 150 m of the creature led, and that creature never fell below combat's PreySliver of its health. The
	 * line gives the run's numbers.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectAmbushes(const FString& Quest, int32 Sprung = 3);

	/** A test's check: an Error unless the creature the quests know by this id is alive (Alive 1) or has no living body (0), and follows the hero or not. */
	UFUNCTION(Exec)
	void BSQuestExpectLed(FName Creature, int32 Alive = 1, int32 Following = 1);

	/** A test's check: an Error unless this told piece waits for its listener (Held 1) or is being told on (Held 0). */
	UFUNCTION(Exec)
	void BSQuestExpectHeld(FName SequenceId, int32 Held = 1);

	/** A test's check: an Error unless the hero stands within so many metres of this point of the design (centimetres);
	 *  with FeetZ, also unless he is on the ground with his feet within 1.5 m of that height. */
	UFUNCTION(Exec)
	void BSQuestExpectAt(float X, float Y, float WithinMetres = 10.f, float FeetZ = -1000000.f);

	/** A test's check: an Error in the log unless the hero's chosen mount is this (WhiteStag; none for no choice made). */
	UFUNCTION(Exec)
	void BSQuestExpectMount(FName MountId);

	/**
	 * A test's check: an Error in the log unless the gate of light stands at this thing (ob_ride_post 2: the second post) with
	 * its arch and its column shown; "none" for no gate at all.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectGate(FName Object, int32 Point = 1);

	/** A test's check: an Error in the log unless a person's window is open and offers the choice of a mount (1) or does not (0). */
	UFUNCTION(Exec)
	void BSQuestExpectMountOffer(int32 Offered);

	/** CHEAT for a test that rides as a player before A Mount of Your Own: 1 the H key, the bar and the whistle call a mount, 0 they do not, -1 as the quests say. */
	UFUNCTION(Exec)
	void BSQuestRiding(int32 May = -1);

	/** A test's check: an Error unless the player may (1) or may not (0) call a mount with H now. */
	UFUNCTION(Exec)
	void BSQuestExpectRiding(int32 May = 1);

	/**
	 * A test's hands: the hero fights creatures of a kind as a player would, until Count have fallen or Seconds are over:
	 * the nearest first, walking into reach, stepping out of a rush's line at its tell, resting between fights. With none
	 * near he walks towards X, Y (0 0: stays). The log says how it went, with an Error if he died or the time ran out.
	 */
	UFUNCTION(Exec)
	void BSQuestFight(FName Creature, int32 Count = 1, float Seconds = 60.f, float X = 0.f, float Y = 0.f);

	/**
	 * A test's hands at a camp: the hero fights like a player until nothing lives within Radius cm of X, Y: whatever
	 * attacks him is fought (the nearest and weakest first), an enemy that shoots is closed with, he steps out of what a
	 * tell announces, uses his four slots, and with nothing at him rests while under RestUnder percent of his health
	 * before he pulls the next. The last line is "BSQuestFight: done: the camp at ...: n fell ... lowest health ...". An
	 * Error if he died or Seconds ran out, or if the camp emptied (or nothing was at him any more) with fewer than Goal
	 * fallen. MayDie 1: the test means him to die, and it is an Error if he lived; MayDie 2: to die, or to live through it
	 * with his lowest health under 15% of it, and it is an Error if he ended it with more. Radius 0: no camp of his own
	 * choosing, he fights what is at him; a Goal under 0 then says nothing should come at him (an Error names what did).
	 */
	UFUNCTION(Exec)
	void BSQuestClear(float X, float Y, float Radius = 1200.f, float Seconds = 180.f, float RestUnder = 80.f, int32 MayDie = 0, int32 Goal = 0);

	/**
	 * The same fight for a quest: he fights on at the camp until this quest of his is ready to hand in, whoever's blow
	 * felled what (a party's kills count for each of it), and waits for new ones when the camp is empty. With Goal he stops
	 * before that, when so many have fallen. He leaves those that only run from him (a Furrowling runs as fast as he does)
	 * and pulls from near, so that none turns for home on its way to him. An Error if he has not taken the quest, if he
	 * died or if Seconds ran out.
	 */
	UFUNCTION(Exec)
	void BSQuestClearFor(const FString& Quest, float X, float Y, float Radius = 1200.f, float Seconds = 180.f, float RestUnder = 80.f, int32 Goal = 0);

	/** A test's check: an Error unless the hero is this level now and was this level all through the camp's fight that ran last (BSQuestClear). */
	UFUNCTION(Exec)
	void BSQuestExpectLevel(int32 Level);

	/** A test's check: an Error unless at least this many fought the hero at once in the camp's fight that ran last. */
	UFUNCTION(Exec)
	void BSQuestExpectAtOnce(int32 Least);

	/** A test's check: an Error unless a creature of this kind came at the hero in the camp's fight that ran last (Came 1), or none did (Came 0). */
	UFUNCTION(Exec)
	void BSQuestExpectCame(FName Creature, int32 Came = 0);

	/**
	 * A test's check: an Error unless, since BSQuestHurtWatch, at least Least casts of this ability (ab_sledge_swing)
	 * began with the hero in its reach and came to their blow, and the test's hands stepped out of every one of them, out
	 * of that very cast. (With BSQuestExpectHurt <ability> 0 0 it proves the step out; without a blow it proves nothing.)
	 */
	UFUNCTION(Exec)
	void BSQuestExpectTells(FName Ability, int32 Least = 1);

	/**
	 * A test's check of where the tracker and the map send a player: an Error unless the objective is open, has a mark
	 * of its own on the map, and what it asks for (a creature kind with a living body, or a thing: ob_beacon_brazier) is
	 * within Within cm of that mark. The line gives the tracker's words, the mark's name and place, and the distance.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectWhere(const FString& Quest, FName Objective, FName Wanted, float Within = 2500.f);

	/** A script's mark where a round begins (a class's turn at a quest): a fight or a walk that fails ends its round, and the script goes on at the next of these. The word is logged. */
	UFUNCTION(Exec)
	void BSQuestRound(const FString& Name);

	/**
	 * A round's hero begins his level anew: no experience inside it, whole health. BSCombatLevel sets the level and keeps
	 * the experience, so without this a second round began with what the first had earned and was a level higher at
	 * its first kill. The log says what he is.
	 */
	UFUNCTION(Exec)
	void BSQuestFresh();

	/**
	 * A check: a thing that burns once used (the settings' Fires) has its fire in the level now (1: its flame, heart, beam
	 * and light made, in the world and shown, each with a mesh and a size) or has none shown (0); an Error if not, or if
	 * the thing is not in the level at all. The log says how far it is from the hero and what of the fire is there.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectFire(FName Object, int32 Burning = 1);

	/** The beacon's watching eye (fx-003): its state in words (open, gaze, what it looks at, the counts, glow, night). */
	UFUNCTION(Exec)
	void BSBeaconEye();

	/** The eye looks into the player's camera for Seconds from now (0: it goes back to looking round). For a film; not
	 *  counted among its own looks (BSBeaconEyeExpect looks, player). */
	UFUNCTION(Exec)
	void BSBeaconEyeLook(float Seconds = 4.f);

	/** 0: the eye and its light hidden and its ticking stopped, as if it were not there; 1: back as its state wants it. For
	 *  measuring what it costs in one run (fx3_eye_cost). */
	UFUNCTION(Exec)
	void BSBeaconEyeShow(int32 On = 1);

	/** Remembers the eye's counts now; BSBeaconEyeExpect counts from here (from 0 for another eye, or one made again). */
	UFUNCTION(Exec)
	void BSBeaconEyeMark();

	/**
	 * A check of the eye since BSBeaconEyeMark: What is blinks, looks, player, things or narrows (at least AtLeast of them),
	 * or awake or asleep (AtLeast ignored): each piece shown as that state wants it. An
	 * Error when it is not so, or when there is no eye in the level.
	 */
	UFUNCTION(Exec)
	void BSBeaconEyeExpect(const FString& What, float AtLeast = 1.f);

	/** A test's legs to a point of the ground: the hero runs straight to X, Y and stops StopDistance cm short ("BSQuestWalkXY: yes ..."). The order ends too when something attacks him; an Error if he is held or Seconds run out. */
	UFUNCTION(Exec)
	void BSQuestWalkXY(float X, float Y, float StopDistance = 150.f, float Seconds = 40.f);

	/**
	 * A test's eye: a picture (Saved/Tests/<Name>.png) at a moment the script's clock cannot know. What is
	 * tell:<ability id> (the hero's target shows half of that tell: its name is on the cast bar) or
	 * blow:<ability id>:<seconds> (that long after a creature near him has done it). Taken once.
	 */
	UFUNCTION(Exec)
	void BSQuestShotWhen(const FString& What, const FString& Name);

	/** A test's check: a line for each picture asked for with BSQuestShotWhen, an Error for each that was never taken. */
	UFUNCTION(Exec)
	void BSQuestExpectShots();

	/** From now on what strikes the hero is counted by skill or ability (for BSQuestExpectHurt); the count begins at nothing. */
	UFUNCTION(Exec)
	void BSQuestHurtWatch();

	/** A test's check: an Error unless the hero was struck by this skill or ability (ab_pick_swing) at least Least and at most Most times since the watch began. */
	UFUNCTION(Exec)
	void BSQuestExpectHurt(FName Skill, int32 Least = 1, int32 Most = 999);

	/** A test's check: an Error unless the camp's fight that ran last (BSQuestClear) stepped out of at least this many tells. */
	UFUNCTION(Exec)
	void BSQuestExpectDodges(int32 Least = 1);

	/** CHEAT for a test that begins in the middle of the quest line: these quests count as handed in, with no reward. */
	UFUNCTION(Exec)
	void BSQuestDone(const FString& Quest);

	/** Checks for what a save must bring back: the silver in the purse, the number of titles earned, a state of the world (1 on, 0 off). An Error if not. */
	UFUNCTION(Exec)
	void BSQuestExpectSilver(int32 Silver);

	UFUNCTION(Exec)
	void BSQuestExpectTitles(int32 Count);

	UFUNCTION(Exec)
	void BSQuestExpectWorld(FName State, int32 On = 1);

	/** A check: the hero stands within reach of a thing (the F key's own rule, across and in height); an Error if not, with the distances. */
	UFUNCTION(Exec)
	void BSQuestExpectReach(FName Object, int32 Point = 1);

	/** A test's legs: walk (or ride, in the saddle) the hero straight to a thing and stop that far short. The log says when he is there. */
	UFUNCTION(Exec)
	void BSQuestWalkTo(FName Object, int32 Point = 1, float StopDistance = 200.f);

	/** The markers over every person in the level, as the quests give them. */
	UFUNCTION(Exec)
	void BSQuestMarkers();

	/**
	 * A test's finger: press a key (SpaceBar) through the game's own input the first moment the hero is falling at least
	 * MinHeight centimetres over the ground. A player sees he is in the air; a script cannot, so this looks for it. An
	 * Error if that never happens within Seconds.
	 */
	UFUNCTION(Exec)
	void BSQuestKeyInAir(FName Key, float MinHeight = 300.f, float Seconds = 5.f);

	/** The glider the quests give or lend, the open glide objectives and how far the hero is from each of their places. */
	UFUNCTION(Exec)
	void BSQuestGlide();

	/** Write every quest event to the log: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSQuestLog(int32 On = 1);

	/**
	 * Everything the player is shown about a quest in its state now, against the design (the comb, 22 Nov 2026): the
	 * person's window and the words said in it (the offer, the reminder, the hand-in: each the design's own text for
	 * that state, its title and rewards), the tracker's lines (the title, the step's objectives with their counts, or
	 * "Return to ..."), the log's entry, the marks over the giver and the one who takes it in, a mark on the map where
	 * each open objective is, and after the hand-in the quests it leads to. "BSQuestExpectShown <quest> (<state>): yes"
	 * with what was seen, or NO with every difference. Wanted names the state the test means (unavailable, available,
	 * active, ready, done); "any" for whatever it is.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectShown(const FString& Quest, const FString& Wanted);

	/**
	 * board-001: every quest of the design taken and walked through its steps by the test command; at each step what the
	 * tracker has left to do against what the log has left to do. One line per step, "BSQuestCheckAllShown <quest> step
	 * <n>: tracker [...] log [...]", and at the end how many differed. Old 1: the rule from before board-001 (the log listed
	 * every step at once), to list what differed then; 0: today's, where any difference is an error. Forgets every quest
	 * before and after.
	 */
	UFUNCTION(Exec)
	void BSQuestCheckAllShown(int32 Old = 0);

	/**
	 * The words a person says to the hero now, against a quest's text: the last line the people's chat has from Npc
	 * must be the quest's Which (offer, progress, completion) or, for "greeting", none of the quest's texts. A test's
	 * check of what the player reads above the person and in the chat.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectSaid(FName Npc, const FString& Quest, const FString& Which);

	/**
	 * The last line the chat has from Npc is a greeting of his own that is written for the world's state When (npc_vethaan
	 * beacon_lit), or with none, one written for no state. Online each player's people speak by his own quests.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectGreeted(FName Npc, FName When);

	/** How a quest has a person stand in this player's world: lie (the wounded man until he is helped), or none. */
	UFUNCTION(Exec)
	void BSQuestExpectPose(FName Npc, FName Pose);

	/** How many living creatures of a kind this machine has a body of now (online each player has his own animal, and
	 *  nobody else's). Within: only those no further than this from the player's hero, cm (0: all). */
	UFUNCTION(Exec)
	void BSQuestExpectAnimals(FName Creature, int32 Count, float Within = 0.f);

	/** Before a walk: where the player's hero and the nearest living creature of a kind stand now (BSQuestExpectWalked). */
	UFUNCTION(Exec)
	void BSQuestMarkWalk(FName Creature);

	/** After it: since the mark the hero has gone at least HeroCm and that creature at least AnimalCm, and it is no
	 *  further than Within from him. No hero, no mark or no such creature any more: NO. */
	UFUNCTION(Exec)
	void BSQuestExpectWalked(FName Creature, float HeroCm, float AnimalCm, float Within);

	/** Of the living creatures of a kind this machine has: exactly Hurt are under their full health, and at least Whole
	 *  are at it no further than Within cm (0: anywhere) from this player's hero, or with Other 1 from the other
	 *  player's hero nearest him (what a bystander's blow all round him would have reached). With Aimed 1, this player's
	 *  target is of that kind and every hurt one is it: health comes from the server, so the one the server struck is
	 *  the one this client has as its target. */
	UFUNCTION(Exec)
	void BSQuestExpectAnimalsHurt(FName Creature, int32 Hurt, int32 Whole, float Within = 0.f, int32 Other = 0, int32 Aimed = 0);

	/**
	 * One of a thing's points (1 for the first) lit, passed or used (Spent 1) or not (Spent 0), as the quests record it
	 * and as its body in the level shows it: a lamp of the Skysteps dark until the player lights it, the brazier.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectSpent(FName Object, int32 Point, int32 Spent);

	/** A test's check of what a thing's body is (paddock-fence-001), by the record of that very point: Kind "level", an
	 *  error line unless the thing is made, is a model of the level (its row's LevelModel) and shows no mesh of its own
	 *  ("level=SM_Dawnglade_FenceGate": and that model's mesh is this one); "own", unless it shows the mesh of its row
	 *  (a plain stand-in is not it) and is no model of the level; any other word is a mesh's name (SM_PaddockGate):
	 *  unless its own mesh is that one. The hero must be near enough for the thing to be made. */
	UFUNCTION(Exec)
	void BSQuestExpectBody(FName Object, int32 Point, const FString& Kind);

	/** An error line unless that point of a thing stands within Within cm of x, y: the place a test names, not the one
	 *  the game found. */
	UFUNCTION(Exec)
	void BSQuestExpectThingAt(FName Object, int32 Point, float X, float Y, float Within = 50.f);

	/** An error line unless a click on that point of a thing, where it is on the screen now, chooses it (the game's own
	 *  look for a thing under the pointer, with its check that the camera sees it). A step must want the thing, and its
	 *  place must be inside the window. Chosen 0: unless the click does not choose it (something hides it). */
	UFUNCTION(Exec)
	void BSQuestExpectClick(FName Object, int32 Point = 1, int32 Chosen = 1);

	/** An error line if a thing of the quests (its record or its body) stands within Radius cm of x, y, or, with Mesh, a
	 *  model with that mesh shows there, whoever made it: the place a thing was taken from (paddock-fence-001). */
	UFUNCTION(Exec)
	void BSQuestExpectNothingAt(float X, float Y, float Radius = 300.f, FName Mesh = NAME_None);

	/** An error line unless the list of the mounts to choose from is open (1) or shut (0). */
	UFUNCTION(Exec)
	void BSQuestExpectMountChoice(int32 Open = 1);

	/** The open list of the mounts is left with nothing chosen, as the No key leaves it. */
	UFUNCTION(Exec)
	void BSQuestLeaveChoice();

	// ---- the guild book (task items-001; BSQuestGuild.cpp, UI/BSUIGuild.cpp)

	/** The guild book's state to the log: the hero's guild, may he sign and why not, the wait left, a click that asks, the rows. */
	UFUNCTION(Exec)
	void BSGuildState();

	/**
	 * A test's check, an Error unless it is so: ask none|leave|switch (a click waits for its second); mayjoin yes|no;
	 * wait yes|no (the wait after a leave runs); gate none, or gate <word> (the book's reason holds it, underscores as
	 * spaces: gate Yrvane).
	 */
	UFUNCTION(Exec)
	void BSGuildExpect(const FString& What, const FString& Value);

	/** A test's check: the book's row of this guild (underscores as spaces) shows this many members. */
	UFUNCTION(Exec)
	void BSGuildExpectMembers(const FString& Guild, int32 Count);

	/** CHEAT for a test: the wait after a leave lasts this many seconds in this session (-1: the settings' again). */
	UFUNCTION(Exec)
	void BSGuildRejoinSeconds(float Seconds);

	/** The button "The guild book" of the open window of a person (Yrvane's), as its click does. */
	UFUNCTION(Exec)
	void BSGuildBookButton();

	/**
	 * For a test, the guild book's window as its clicks use it, through the window's own code: pick <Guild> (a row, by
	 * its name, underscores as spaces), type <Name> (the name's field, underscores as spaces, letter by letter), or
	 * join, found, leave, switch, close (its buttons). A game without windows paints nothing, and the window's boxes
	 * for a click are measured as it paints (online-a-001): there BSUIClick on it finds no row and no button.
	 */
	UFUNCTION(Exec)
	void BSGuildPress(const FString& What, const FString& Value);

	/** For a test: the nearest AI player of a guild whispers its invitation now, to be answered by /accept guild or "yes". */
	UFUNCTION(Exec)
	void BSGuildInvite();

	/**
	 * A test's check: the last line Npc said in the chat (since the check before, as BSQuestExpectSaid) is the "say" of
	 * the quest's objective: Yrvane's own line when her greeting counts for Know Your Neighbours.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectStepSaid(FName Npc, const FString& Quest, FName Objective);

	// ---- the villages' notice boards (task board-001; BSQuestBoard.cpp)

	/** A board's notices to the log: each place's kind, task, count, person, reward, and whether it is taken. Board: bd_dawnglade, bd_highcrown. */
	UFUNCTION(Exec)
	void BSBoardStatus(FName Board);

	/** A board's whole state kept aside (its notices in their places, which are taken, its counts, the last people thanked), for
	 *  BSBoardExpectSame and BSBoardExpectOneNew. */
	UFUNCTION(Exec)
	void BSBoardRemember(FName Board);

	/** A test's check after a save is read back: the board's state is what BSBoardRemember kept, to the last number. */
	UFUNCTION(Exec)
	void BSBoardExpectSame(FName Board);

	/** A test's check: the board shows its "!" (it has a notice the hero may take) when Wanted is 1, not when 0. */
	UFUNCTION(Exec)
	void BSBoardExpectNotice(FName Board, int32 Wanted = 1);

	/** The open board's free notice of this kind (hunt, gather, deliver), or in that place ("1" to "3"), taken, as its
	 *  button does. An Error if none. */
	UFUNCTION(Exec)
	void BSBoardTake(FName Kind);

	/** The open board's "Take all", as its button does. An Error unless Wanted notices were taken (-1: any number). */
	UFUNCTION(Exec)
	void BSBoardTakeAll(int32 Wanted = -1);

	/**
	 * Online, a joined client (online-h): a board's request sent as it is, past the window's own checks, as a cheater
	 * may send it. Verb "open", "all", "allold" ("all" for the board as it was one notice ago), "allmask" ("all" for the
	 * places of Place's bits only: 1 the first, 2 the second, 4 the third), "take" (Place 1 to 3;
	 * Task: "mine", the task of his own notice there as his client was told it, "oldnumber", that task with the number of
	 * the notice before it, "notmine", a task of the board that is not his notice there, or a task's id; each with the
	 * number of his notice there but for "oldnumber"; "others": his notice's task with each number from 3 below its own
	 * to 3 above, his own not among them, six requests), "keep" (his notice in Place kept on this machine), "takekept"
	 * (a take of the kept notice's number, with the task of his notice in Place now), "turnin" (the quest of Place's notice handed in to its person, done or not),
	 * "goto" (the server is asked to put him 250 cm before Place's notice's person, at the height of the floor there,
	 * BSNetPlace), "talk" (BSNpcTalk to that person), or "thing" (BSNetPlace 150 cm before the thing Task's point Place,
	 * facing it: a BSQuestUse then uses it, as a player does). One Display line of what was sent; an Error line when
	 * nothing was.
	 */
	UFUNCTION(Exec)
	void BSBoardAsk(FName Verb, FName Board, int32 Place = 1, FName Task = NAME_None);

	/**
	 * The hero put Distance in front of a taken notice's person: Who "reporter" (the one it is handed in to) or "target"
	 * (a parcel's). Which: the notice, as BSBoardWork's.
	 */
	UFUNCTION(Exec)
	void BSBoardGoto(FName Who, float Distance = 260.f, FName Which = NAME_None);

	/**
	 * A taken notice counted by the test's hands: Amount of its hunt or gather (0: to its end), or its parcel handed over
	 * (taken from the bag, as its person does; BSBoardGoto target carries it for real). Which: "hunt", "gather" or
	 * "deliver" (the first taken of that kind), "1" to "3" (the notice in that place of the first board where it is taken),
	 * "ready" (the first taken whose quest is ready to hand in), or none (the first taken). Boards in the data's order.
	 */
	UFUNCTION(Exec)
	void BSBoardWork(FName Which = NAME_None, int32 Amount = 0);

	/** A test's check: the count of a taken notice (Which: as BSBoardWork's) is Count. */
	UFUNCTION(Exec)
	void BSBoardExpectCount(FName Which, int32 Count);

	/**
	 * board-002's check of a board's rules, a test's step: it shows three notices; Taken of them are taken (-1: any number),
	 * each of those a quest of the log in its place's quest with the notice's own count and person; no two of its notices
	 * are one task or name the same creature, thing or person; no notice the hero holds (of any board) names what another
	 * he holds names; and a free notice names what one he holds names only when its board has no other task (it says so).
	 */
	UFUNCTION(Exec)
	void BSBoardExpectShown(FName Board, int32 Taken = -1);

	/**
	 * online-h, a joined client: the script waits until this client's own state of the board has Taken notices taken (at
	 * most Most seconds; then an Error line, and the script goes on). The server's word of a take comes on its own way,
	 * after a snapshot of the log may have come: look at the board only once it is here.
	 */
	UFUNCTION(Exec)
	void BSBoardWaitTaken(FName Board, int32 Taken, float Most = 10.f);

	/**
	 * online-h, a joined client with a board open (the judge's sixth read): the window draws notice Place (1 to 3) as one
	 * he may not take (the taken notice in LikePlace asks for the same, set so on this machine alone), LikePlace is set
	 * back with nothing drawn again, and Place is clicked. Yes when nothing is asked and nothing taken: a click asks only
	 * for what the window drew as his. (The line he is told: BSUIExpect errorline.)
	 */
	UFUNCTION(Exec)
	void BSBoardClickUndrawn(int32 Place, int32 LikePlace);

	/**
	 * online-h, a joined client with a board open (the judge's seventh read): notice Place (1 to 3) is drawn as his to
	 * take, then his state has another notice there (on this machine alone: another number and reporter, its quest filled
	 * from it), and Place is clicked with nothing drawn again. Yes when the ask names the notice he saw and his quest still
	 * names the replacement's reporter. The server takes the notice he saw (still his there).
	 */
	UFUNCTION(Exec)
	void BSBoardClickStale(int32 Place);

	/**
	 * online-i, a joined client: another player's hero (Who, _ for a space) as this machine shows him. Seat (a seat's id
	 * or its thing's, as BSQuestExpectSeated takes it): he is seen seated on it, the seat's loop playing on his body, his
	 * capsule's foot on the grounded seat's point and his body raised by the lift his own client gives (and by Lift, the
	 * lift his own machine measured, when the script names it). none: he is seen on his feet, no seat clip playing and his
	 * body where it rests (and where BSSeatRememberRest measured it). mounted: his body is in a saddle and no seat clip
	 * plays. gone: no hero of that name is on this machine. How: for a seat, how this machine began showing
	 * it (down: the clip of sitting down; loop: seated at once); for none, how it ended (rise or stop); none: either. The
	 * script waits for it at most Most seconds, then writes yes, or NO as an error (and goes on).
	 */
	UFUNCTION(Exec)
	void BSSeatExpectSeen(const FString& Who, FName Seat, FName How = NAME_None, float Most = 10.f, float Lift = -1000.f);

	/** online-i: this machine measures where this hero's body is in his capsule (before he sits): BSSeatExpectSeen none. A
	 *  second measure of the same name (his hero made anew here) has to be the first one's, or it is NO. Anew 1: forgotten
	 *  first (another body, BSBody). His feet are measured with it (BSSeatExpectFeet). */
	UFUNCTION(Exec)
	void BSSeatRememberRest(const FString& Who, int32 Anew = 0);

	/** online-i: the script waits until this clip (SitSeatDown, SitSeatUp) is seen playing on this hero's body here, at
	 *  most Most seconds, then writes yes, or NO as an error (and goes on). */
	UFUNCTION(Exec)
	void BSSeatExpectClip(const FString& Who, FName Clip, float Most = 10.f);

	/**
	 * online-i: the script waits until this machine has shown this hero sitting down and a second of him seated, at most
	 * Most seconds, looked at every frame: the clip of sitting down plays all the while he is shown sitting down, the loop
	 * all the while he is shown seated. A gap of more than 0.1 s, or no sitting down at all, is NO, an error.
	 */
	UFUNCTION(Exec)
	void BSSeatExpectSitDown(const FString& Who, float Most = 10.f);

	/**
	 * online-i: a mount takes this hero off his seat while this machine shows him in this phase (sitting_down, seated or
	 * getting_up). Looked at every frame from now on: the last phase on the seat he is shown in has to be this one, with his
	 * body on the mount's within a second of it, and from the second look in the saddle on (the first comes before the seat's own tick of that frame, and is not
	 * drawn) no seat clip plays on him for Seconds. The script waits; NO is an error.
	 */
	UFUNCTION(Exec)
	void BSSeatExpectTaken(const FString& Who, const FString& Phase, float Seconds = 3.f);

	/**
	 * light-seat-mount: this hero gets on this mount (Who, _ for a space; called in the lines that follow), looked at every
	 * frame here from the call until he has sat in its saddle for Seconds on end. In every look his body hangs on the mount, on its own place for a
	 * rider (the stable's RiderLocation) to 0.1 cm; the clip of getting on begins by 0.15 of the climb and runs on to three
	 * quarters of it. Seconds 0: a mount the server refuses; he is seen on it, and then on his feet again. The script goes
	 * on; yes or NO (an error) comes when the looks end, and the checks after a ride (BSSeatExpectBody, BSSeatExpectFeet)
	 * are NO while one has not ended.
	 */
	UFUNCTION(Exec)
	void BSSeatWatchRide(const FString& Who, float Seconds, FName Mount);

	/** The script waits here until the player's own hero is in this phase of his seat: walking, easing (the last step), asked
	 *  (the last step online, while the server's answer is on its way), down, seated, rising. Error after Most seconds. With
	 *  Mount he gets on that mount (BSMount) in the very moment he is seen in the phase. */
	UFUNCTION(Exec)
	void BSSeatExpectPhase(FName Phase, float Most = 8.f, FName Mount = NAME_None);

	/**
	 * light-seat-mount: where the mount set him down, this hero's body is at the same place in his capsule as when
	 * BSSeatRememberRest measured him (0.05 cm, all three ways), and he stands: walking, on his own machine with his capsule
	 * on its floor (3 cm). For 0.3 s on end; waits at most Most seconds, then NO as an error.
	 */
	UFUNCTION(Exec)
	void BSSeatExpectBody(const FString& Who, float Most = 5.f);

	/**
	 * light-seat-mount: the same on the very ground where he was measured, with his feet: each of his toes as high over the ground
	 * as then to 2 cm (he shifts his weight), the lower of them to 1 cm, his capsule over the ground to 3 cm.
	 */
	UFUNCTION(Exec)
	void BSSeatExpectFeet(const FString& Who, float Most = 5.f);

	/** online-i, his own machine: his own body is raised by Lift cm (to half a cm) on the seat he sits on (UpdateSeat). */
	UFUNCTION(Exec)
	void BSSeatExpectOwnLift(float Lift);

	/**
	 * board-002's check after a notice was handed in or given up: against what BSBoardRemember kept, exactly one place of
	 * the board has another notice, that one is free and is another task than the one it replaces (unless the board has
	 * no other that may hang there), and the other two places are as they were, to the last number.
	 */
	UFUNCTION(Exec)
	void BSBoardExpectOneNew(FName Board);

	/** board-002's tracker check, as it was drawn on the last frame: it shows Quests quests, Notices of them a board's, and
	 *  folds Folded into "+N more" (-1: any number); every quest of the log is drawn or folded. */
	UFUNCTION(Exec)
	void BSBoardExpectTracker(int32 Quests, int32 Notices, int32 Folded);

	/**
	 * A test's check after a notice is handed in: the experience and silver the hero gained are what the notice offered
	 * (its experience times the worn gear's share, as a story quest's), and its accessory, if any, is in the bag. Each
	 * check also keeps the notice's kind and person; from the second on, an Error if one repeats ("three notices in a
	 * row: three kinds, different villagers").
	 */
	UFUNCTION(Exec)
	void BSBoardExpectPaid(int32 InRow = 1);

	/**
	 * board-001's marker check, a test's step: the person has a body in the level, the quests give them the marker
	 * Wanted (available, turnin, inactive, step) and the map has their mark with it (the minimap draws the same marks).
	 * One line with the distance from the hero; an Error unless all three hold.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectPersonMark(FName Npc, FName Wanted);

	/**
	 * board-001's marker check for a thing a step wants: it has bodies in the level, at least one of them carries the
	 * step's marker over its name, shown from 50 m at least (a thing to use), or glows (a thing to gather), and the map
	 * has a quest's mark within 40 m of one of them. One line with the distance from the hero; an Error unless all three hold.
	 */
	UFUNCTION(Exec)
	void BSQuestExpectThingMark(FName Object);

	/**
	 * The boards' check. For every notice board of the
	 * data whose thing is in the level near the hero: where its name hangs against the board's model in the level
	 * (the model is looked for on its own, by any mesh named a notice board): how far off the model's middle, how
	 * high over its roof; whether its name and its "!" are drawn now; whether the map has its mark. One line a board,
	 * PASS or FAIL. Then every board's model near the hero that no board of the data stands at. LimitCm: how far off
	 * the middle still passes.
	 */
	UFUNCTION(Exec)
	void BSBoardMarkers(float LimitCm = 10.f);

	/** The boards' check, summed over the run: every board of the data must have passed BSBoardMarkers at least once
	 *  and never failed, and no model may stand without a board. An Error line otherwise. */
	UFUNCTION(Exec)
	void BSBoardMarkersReport();

	/**
	 * The same for every other thing of the quests with a name over it (task hud-001: "The same for every other
	 * object with a marker"): for each thing with a body near the hero that is not a notice board, how far its name's
	 * point hangs off the middle of its own body (its mesh or its stand-in; for one of the stable's animals, off the
	 * animal's hooves), how high over its top, and how far the game moved it from the design's point. One line a
	 * thing, PASS or FAIL. LimitCm: how far off the middle still passes.
	 */
	UFUNCTION(Exec)
	void BSThingMarkers(float LimitCm = 10.f);

	/** BSThingMarkers summed over the run: how many things of the level were looked at, and every one that was off. An
	 *  Error line if one was off. */
	UFUNCTION(Exec)
	void BSThingMarkersReport();

	/**
	 * lap-001: a route looked at over open ground before gates stand on it. Points: "x,y x,y ..." in the design's
	 * centimetres (X east, Y south); a word "@ob_ride_post" stands for every point of that thing as the game has loaded
	 * it, each where a rider passes it, so a kept test surveys the gates where the data has them now. For each point: the
	 * ground's height, its slope, water, and what stands within ClearCm of it. Along each leg (and from the last point
	 * back to the first when Loop is 1), every StepCm: the ground's height, the steepest slope, water, and everything a
	 * mount's body touches on the way (a box as wide and high as the body, a little over the ground). Ends with
	 * "BSQuestRouteSurvey: CLEAR", or with an Error line "BLOCKED" and the reasons.
	 */
	UFUNCTION(Exec)
	void BSQuestRouteSurvey(const FString& Points, int32 Loop, float StepCm, float ClearCm);

	/** lap-001: the faint gate that shows the point after the next: at Object's Point (1 is the first), or none (Point 0).
	 *  Also an Error if the level holds a gate or ring of light that the quests no longer hold (one left behind). */
	UFUNCTION(Exec)
	void BSQuestExpectGateAfter(const FString& Object, int32 Point);

	/** lap-001: a name plate whose name has these words (spaces as underscores) is among the interface's plates and not
	 *  hidden by the world (Shown 1), or is not (0). For a goal seen from afar: Fledgling Green's marker from the wall. */
	UFUNCTION(Exec)
	void BSQuestExpectPlate(const FString& NamePart, int32 Shown);

	/** lap-001: the wing of a hero in the air steered along a path, as the AI's gliders fly theirs: Points "x,y_x,y_..."
	 *  (or with spaces, in quotes) in centimetres, landing at the ground's height Z (cm) at the last. The steering dives when the path left is short
	 *  for his height and flares at the end. */
	UFUNCTION(Exec)
	void BSQuestGlideAlong(const FString& Points, float Z);

	/** firstwind-001: the hero put Height (cm) over the ground at X, Y (the level's centimetres), his wing shut, and let fall:
	 *  a fall without the glider into First Wind's ring, or anywhere. */
	UFUNCTION(Exec)
	void BSQuestDropAt(float X, float Y, float Height);

private:
	UBSQuestSubsystem* GetQuests() const;
	/** BSSeatExpectBody and BSSeatExpectFeet. */
	void SeatExpectOnFeet(const TCHAR* Word, const FString& Who, float Most, bool bFeet);
	FName QuestId(const FString& Word) const;

private:
	/** BSQuestMarkWalk: the creature and where it and the hero stood. */
	TWeakObjectPtr<class ABSCreature> WalkAnimal;
	FVector WalkAnimalAt = FVector::ZeroVector;
	FVector WalkHeroAt = FVector::ZeroVector;
	bool bWalkMarked = false;

private:
	/** The newest chat message a BSQuestExpectSaid has seen: the next one wants a line said after it. */
	int32 SaidSeenId = 0;
	/** The kinds and the people of the notices BSBoardExpectPaid has checked, in order. */
	TArray<FName> BoardKindsPaid;
	TArray<FName> BoardPeoplePaid;

private:
	/** BSBoardMarkers' results of this run: "ob_notice_board #1" -> the last line said of it, and whether it ever failed. */
	TMap<FString, bool> BoardMarkerResults;
	TSet<FString> BoardModelsAlone;
	/** BSThingMarkers' results of this run: "ob_sky_shard #3" -> what was wrong with it ("" for nothing). */
	TMap<FString, FString> ThingMarkerResults;

	/** The eye's counts at BSBeaconEyeMark, for the eye they were taken from (another eye, or one made again, counts from
	 *  0). Each cheat manager (each world) keeps its own. */
	struct FEyeMark
	{
		TWeakObjectPtr<const UBSBeaconEyeComponent> Eye;
		int32 Blinks = 0;
		int32 Looks = 0;
		int32 Player = 0;
		int32 Things = 0;
		int32 Narrows = 0;
	};
	FEyeMark EyeMark;
};
