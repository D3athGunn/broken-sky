#pragma once

#include "CoreMinimal.h"

class UBSNetPlayerComponent;
class UWorld;

/**
 * The online game's test tools (stage 1): what a test script writes and asks for. Console commands, so they work on
 * a client joined to a server, where no cheat manager is, and in single player:
 *
 *   BSNetSee <tag> [who=<name> key=value ...]   every machine writes one line for each player's hero as it has him:
 *                                               the server and every client, under the same tag. With who=..., each
 *                                               machine also checks that hero against the pairs and writes yes, or
 *                                               NO as an error (riding=1 mount=RidingHorse glide=0 x_over=-63000 ...).
 *                                               The line also says where the body is shown: body_off (cm from the
 *                                               capsule's foot), body_on (what it hangs on), body_drawn (1 if it was
 *                                               drawn in the last half second); "na" on a server, which passes.
 *   BSNetGuard <tag> [who=<name> refused=0 wall_over=0 speed_under=3 since=<tag> refused_since=0 ...]
 *                                               the server's count of places taken and refused, for each hero; with
 *                                               who=..., a count of that hero against a number (equal, _over, _under);
 *                                               _since (refused_since=0): its rise since the line since=<tag> names,
 *                                               of that hero (no such line: NO).
 *   BSNetPerf <tag> <seconds>                   the server measures its ticks for that long and writes the result: the
 *                                               busy part of each tick, the time from one tick's start to the next, and
 *                                               the engine's garbage collections in that time (gc, gc_worst_ms).
 *   BSNetPlace <x> <y> <z> <yaw>                the server puts this client's hero there (a client that moved its own
 *                                               hero so far would be set back: that is the check).
 *   BSNetPlaceOther <x> <y> <z> <yaw>           the server puts the other player's hero there: one client's script sets
 *                                               the scene for both.
 *   BSNetGroundPast <tag> <up cm> <0|1>         the server's move check is asked for ground for this client's hero inside
 *                                               the other hero's body, so high over where he stands (found or not).
 *   BSNetThrow <cm> [yaw] [up]                  the server throws this client's hero as a blow's knockback throws a
 *                                               body, landing about so far off (up: its speed up in cm/s, in place of
 *                                               the knockback's own; UBSHeroMovementComponent::HandlePendingLaunch).
 *   BSNetUndying <1 or 0>                       this client's hero never loses his last point of health on the server:
 *                                               a fall of 25 metres kills, and the tests of a long fall need him alive.
 *   BSNetShot <name>                            every client takes a picture now, Saved/Tests/<name>_<its hero>.png:
 *                                               the same moment through both players' cameras.
 *   BSNetSlomo <rate> [force [unguarded]]      the server's world slower (a film taken frame by frame); never faster:
 *                                               force sets it as it is, up to 4, and the server's clock guard holds it
 *                                               back to 1 before the clock moves; force unguarded: not for a second,
 *                                               and the server's clock is void from then on (it answers no ask).
 *   BSNetJoinChecks <ms>                        the server lets this client's hero's moves pass unchecked, its own run
 *                                               of them standing, until they add up to so many ms, and checks them
 *                                               together (0: one by one, as the engine does).
 *   BSNetWatch <0|1|2> [distance height yaw]    this client's camera on the other player's hero.
 *   BSNetWatchOther <0|1|2> [distance height yaw]  the other client's camera on this client's hero: the acting
 *                                               client's script directs both views of a scene.
 *   BSNetOther <a test word>                    the other client runs it on its own console: the acting client's
 *                                               script checks what the other window shows (BSUIExpect plate.Saelis shown).
 *   BSNetUnit <tag> <name> [key=value ...]      the same for one unit of the fight (stage 3): every machine writes its
 *                                               line for the unit of that name (spaces as _) nearest its player's hero:
 *                                               health, level, dead, combat, target, cast, lives, a creature's state.
 *   BSNetSpawn <creature kind> [forward right]  the server makes one creature of that kind near this client's hero.
 *   BSNetHurt <self|other|name> <amount>        the server hurts that unit, as a blow from nobody (death, standing up).
 *   BSNetSkillNear <slot> <name> <cm> <s> [theirs]  the server uses that slot for this client's hero the moment a
 *                                               living unit of that name (theirs: another hero's own) stands within that
 *                                               reach of him (counted as his key's request is), or gives up after so many
 *                                               seconds or when his hero changes (net.test_skill_near_used/refused/
 *                                               gave_up_<hero>). A BSNetStartTogether after it waits until it is over,
 *                                               within its deadline. One at a time, slot 1 to 10: a second word while
 *                                               one waits, or another slot, is refused (refused_word_<hero>).
 *   BSNetAsk <kind> <times> [numbers ...]       this client sends a request of that kind so many times, with those
 *                                               whole numbers (a cheater's: a slot it has not got, a kind nobody knows,
 *                                               a flood), and the server must refuse what is wrong.
 *   BSNetAim point <forward> <right> [up] | swing | ahead | unit <name> | none | slope [reach]
 *                                               mixed aiming's aim of this machine's hero's next use of a skill
 *                                               (BSCombatUse), set by hand: a run without a window has no pointer, and a
 *                                               cheater sends what he likes (a circle 200 m away, a free swing for a
 *                                               skill that has none). In single player it sets the same aim.
 *                                               slope: the server tries its ground search for a circle on sloping
 *                                               land near this hero (TryAimOnSlope).
 *   BSNetRun mark | check <tag> [gain_over=<cm> keys_ms_over=<ms> ...]
 *                                               this client measures its own hero's run: from the mark, how long his
 *                                               keys asked him to move and how far that could carry him at most; the
 *                                               check holds how far he is from the mark against it (gain: how much
 *                                               further he is than his keys alone could have carried him).
 *   BSNetStall <seconds> [show|begin <dash>]   this client's game stands still for so long, as a machine that hangs
 *                                               (show: a tenth of a second after that dash of its hero begins to be
 *                                               shown; begin: right after reading the server's clock for its beginning).
 *   BSNetDropRule                               the server judges the drop's rule at its edges, with a fixed time
 *                                               between checks (net.drop_rule_checked=12, net.drop_rule_wrong=0).
 *   BSNetClockTest hold | replay | read | newcomer   this client keeps the server's word that its clock is void
 *                                               back until its hero's next dash begins to be shown; takes the last
 *                                               answer of the server's clock again; says whether it can read that
 *                                               clock now; or forgets all it heard of that clock, as a client that
 *                                               joins now, and the server forgets it told this player.
 *   BSNetRequests <tag> [taken_over=0 ...]      the server's count of the players' requests since it began: taken,
 *                                               dropped (more than a player may send) and unknown (no such kind).
 *   BSNetCheat speed <times> | step <cm> | up <cm> | wall [reach] | through | putback <tag> [cm] | stay | afloat | off
 *                                               this client cheats, to prove the server's check: its hero runs that
 *                                               many times too fast, is set forward or up, or through the nearest
 *                                               wall (wall finds one and asks the server for the place in front of
 *                                               it; through steps behind it). putback is this client's own check
 *                                               that its hero is again where he stood before the step. stay: it
 *                                               takes no place the server sends. afloat: it takes them again, and
 *                                               reports every move as a swimmer's, where he stands.
 *   BSNetGlideEnd <tag> <end word> <cm>         this client's own hero's last glide ended so (wall, landed, ...), where
 *                                               it ended within so many cm across of the middle of this machine's test
 *                                               block (BSNetBlock ... both): the glide met that block and nothing else.
 *   BSNetStartTogether <players>                a meeting point: the script holds here until the server has that many
 *                                               players' scripts at the same meeting (each script counts its meetings
 *                                               from 1); the server's deadline (240 s from the first) fails it for all.
 *   BSNetStartTogether <players> from <n>       the same, and this one is the script's meeting n: for a client that joins
 *                                               late, when the others have met without him already.
 *
 * The words that go to the server, or come from it, work only where the process was started with -BSNetTests
 * (Tools/Online/run_online.ps1 gives it to all three): a server without it hears none of them.
 *
 * Read in the logs: the BSNetSee lines (Tools/Online/net_see.py compares the three machines'), BSNetExpect, BSNetGuard
 * and BSNetPerf. Development builds only: a shipping build has none of them.
 */
struct FBSNetTools
{
	/** This process was started for tests (the switch -BSNetTests, and not a shipping build): a server hears the
	 *  tests' words only then, and a client takes pictures and runs test words at a server's request only then. */
	static bool TestsAllowed();
	/** This run's line is clean or evenly delayed: no packet is lost on purpose, and none delayed more than another
	 *  (a check a test marks _clean is judged only then). */
	static bool IsLineClean();
	/** This run's line has no delay at all, nor loss: clean and not even evenly delayed (a count BSNetSent's check marks
	 *  _nodelay is judged only then: one that a delay of any kind may change, as the joins of moves a client makes; one it
	 *  marks _delayed is judged on every other line: one that is chance here, as the moves played again). */
	static bool IsLineUndelayed();
	/** A test's word for a part of a text, added to Text: t:<words> (_ for a space), tn:<count> (so many letters a),
	 *  tc:<code>[x<count>] (a character by its code, so many times). False if Word is none of them. */
	static bool AddTestText(const FString& Word, FString& Text);

	/** This machine's line for each player's hero, and its check of the expectations. With bWrite false nothing is
	 *  written: only whether every expectation holds here now. */
	static bool See(const UWorld* World, const FString& TagAndExpectations, bool bWrite = true, const TCHAR* Prefix = TEXT("BSNetSee"), int32 ZoneLinesAtWord = -1);

	/** The server's: one line for each player's hero of what its movement check took and refused. */
	static void Guard(const UWorld* World, const FString& Tag, TArray<FString>& OutLines);

	/** BSNetUnit: this machine's line of the unit of that name nearest Eye ("<tag> <name> key=value ..."); with
	 *  bChosen, of Chosen only (the one the server chose: every machine writes of the same unit, and one that does not
	 *  have it writes NO, never of a namesake). With bWrite false nothing is written: only whether every expectation
	 *  holds here now. */
	static bool Unit(const UWorld* World, const FString& TagNameAndExpectations, const FVector& Eye, bool bWrite = true, const AActor* Chosen = nullptr, bool bChosen = false);

	/** The unit of that name (a word, spaces as _) nearest Eye, within 200 m; none if there is none. */
	static AActor* NearestUnit(const UWorld* World, const FString& Name, const FVector& Eye);

	/** A client's line of a BSNetSee (bUnit false) or a BSNetUnit the server asked for. The server's word can arrive
	 *  ahead of the state it wrote its own line from (a reliable call leaves before the frame's state), so the client
	 *  writes once its copy shows what the script expects, or once UBSNetSettings::SeeSettleSeconds have passed, and
	 *  says how long it waited (BSNetShown: how long this client took to show what the server had). */
	static void WriteWhenShown(UWorld* World, bool bUnit, const FString& Args, const AActor* Chosen = nullptr, bool bChosenSent = false, const TCHAR* Prefix = TEXT("BSNetSee"));

	/** On a joined client running a test script: the script's lines from SeeHoldGap seconds on wait until every client
	 *  the server asked has written the snapshot this one asked for under Tag (the server says so:
	 *  NoteSnapshotsWritten), or SeeHoldMost seconds have passed; then the check is a NO and the script goes on. */
	static void HoldScriptFor(UWorld* World, const FString& Tag);

	/** BSNetSeeWait <tag>: the script's lines from this one on wait until every client has written the snapshot this
	 *  client asked for under Tag. For a step that changes what the snapshot looks at and comes sooner than SeeHoldGap
	 *  after it: under delay a packet sent again can bring the server's word a second or more late, after such a step.
	 *  The wait ends a second after the snapshot's own hold would give up, so that hold gives up first and writes the
	 *  NO. A tag this client's script never asked for, or no script here, is a NO (an error line). */
	static void WaitForSnapshot(UWorld* World, const FString& Tag);
	static void NoteSnapshotsWritten(UWorld* World, const FString& Tag);

	/** The other client's word being run now on this client (UBSNetPlayerComponent::ClientRun): a check that waits for
	 *  what it looks at (the chat's JudgeInTime) counts itself open in it, and the word's verdict is told back to the
	 *  client that sent it when the run is over and no check of it is open (Done). Null outside such a run. */
	struct FRemoteWord
	{
		int32 Open = 0;
		bool bRunEnded = false;
		TFunction<void()> Done;
		void EndIfJudged() { if (bRunEnded && Open == 0 && Done) { TFunction<void()> Call = MoveTemp(Done); Done = nullptr; Call(); } }
	};
	static TSharedPtr<FRemoteWord> RemoteWord;
	/** The words this client's script sent the other client (BSNetOther) that it has not said it judged yet. */
	static int32 OtherWordsOpen;
	/** The snapshot lines this client waits to write (WriteWhenShown), each by its number (ShownAsked counts them from
	 *  1): a picture asked meanwhile waits for those that were open when it was asked (UBSNetPlayerComponent::
	 *  ClientShot), never for a later one. */
	static int32 ShownAsked;
	static TSet<int32> ShownOpen;
	/** Whether a snapshot line numbered Upto or lower is still to be written here. */
	static bool IsShownOpenUpTo(int32 Upto);
	/** BSNetSkillReady on a client: the number of its last ask whether the server has a skill ready, the number of the
	 *  last answer heard to it, and whether that answer said ready. */
	static int32 SkillReadyAsked;
	static int32 SkillReadyHeard;
	static bool bSkillReadyAnswer;
	/** The server's (BSNetSkillReady): answer Asker's ask Number when its hero's skill in Slot is ready by the server's
	 *  own timers (its cooldown and the pause after any skill both over), at once if it is, or no later than
	 *  SkillReadyMost seconds after the ask (then not ready). A test's next use of a skill waits for the server's clock,
	 *  not the script's: the world's clock falls behind the real one at each frame that stands still longer than the
	 *  engine lets a frame count, and a script's 20 s can then be less than the server's. */
	static void AnswerSkillReady(UWorld* World, UBSNetPlayerComponent* Asker, int32 Number, int32 Slot);
	static constexpr float SkillReadyMost = 30.f;
	/** BSNetStartTogether on a client: the world its meetings are counted in (a new world counts from 1 again), the
	 *  number of its script's current meeting there (counted from 1 in the script's own order, so the two scripts of a
	 *  test meet at the same numbers), and the server's answer to that meeting alone: 0 none yet, 1 go on, -1 the
	 *  meeting failed. */
	static TWeakObjectPtr<UWorld> TogetherWorld;
	static int32 TogetherAsked;
	static int32 TogetherAnswer;
	/** The server's (BSNetStartTogether): Asker's script has come to the line of its meeting Meeting. The meeting's
	 *  first asker sets how many players' scripts it waits for. Once that many are there, every one of them is told to
	 *  go on (ClientStartTogether, with the meeting's number); if a script asks for another number there, or if
	 *  TogetherMost seconds pass by the server's real clock first, every one of them is told the meeting failed, and
	 *  the server writes a NO: one outcome for all. Two game windows start one after another and load at their own
	 *  pace (on a busy machine the second joined 32 s after the first, run p78w), so each script's own clock alone
	 *  cannot keep one client's part after the other's. */
	static void JoinTogether(UBSNetPlayerComponent* Asker, int32 Players, int32 Meeting);
	/** The server's: Asker's script gave up waiting at its meeting Meeting (it heard no answer at all), and no longer
	 *  counts there. */
	static void LeaveTogether(UBSNetPlayerComponent* Asker, int32 Meeting);
	/** The server's: every meeting that all its players have come to goes on, unless one of them still has a use of
	 *  BSNetSkillNear pending (then it goes on when that use is over: UBSNetPlayerComponent::EndNear calls this). */
	static void RecheckTogether();
	/** A test script whose meeting failed, was never answered or was asked wrongly goes on at its quit line: nothing
	 *  after the meeting runs (the run has failed already, by the meeting's NO). A script with no quit line is held
	 *  for good, with an error: none of its later lines runs. */
	static void QuitScript(UWorld* World, const FString& Why);
	/** A client's script waits so much longer than the server's deadline for the answer before it gives up alone. */
	static constexpr float TogetherAnswerSlack = 60.f;
	static constexpr float TogetherMost = 240.f;
	/** A snapshot line waits at most so long by the real clock, whatever the world's clock does (WriteWhenShown). */
	static constexpr double ShownMostRealSeconds = 20.0;
	static constexpr int32 TogetherMostPlayers = 8;
	static constexpr float SeeHoldGap = 1.9f;
	static constexpr float SeeHoldMost = 8.f;

	/** The server's: measure the world's ticks for Seconds, then write the line and send it to the client that asked. */
	static void StartPerf(UWorld* World, const FString& Tag, float Seconds, UBSNetPlayerComponent* Asker);

	/** "server", "client:<its own hero's name>" or "single". */
	static FString Side(const UWorld* World);

	/** Tests (BSNetAim slope), the server: the ground search for a circle's middle (UBSNetCombatSubsystem::FindAimGround)
	 *  tried on sloping land near Asker: the nearest place within Reach where the land alone slopes 20 to 45 degrees,
	 *  and six places sent for it there, from half a centimetre over the surface to 2 cm under it along the slope's own
	 *  normal. Counted: combat.aim_slope_tried, combat.aim_slope_found (ground found within 5 cm of the place on the
	 *  slope), combat.aim_slope_old_rule_refused (the rule before 5 Dec 2026, which left the land straight up, would
	 *  have begun its search inside the slope: no place), combat.aim_slope_none (no such slope in reach). */
	static void TryAimOnSlope(const UWorld* World, const AActor* Asker, float Reach);

	/** Tests (BSNetBlock; on a client UBSNetPlayerComponent::ClientTestBlock): a solid block of this machine's own, a test's rock, roof or wall, with its
	 *  middle, its turn and its half size; bInstanced: an instance of an instanced mesh (the engine's cube) instead of a
	 *  box. One at a time on a machine: a new one, or bOff, takes the last away. Says what it made, or an empty line.
	 *  Name: the block's name, the same on every machine that has it (BSNetTestBlock_<n>, chosen by the server), so
	 *  that the server can name it to the clients as a hero's floor (it is net-addressable by that name). */
	static FString PutTestBlock(UWorld* World, const FVector& Center, const FRotator& Rotation, const FVector& Extent, bool bInstanced, bool bOff, const FString& Name = FString(), bool bGhost = false);
	/** The test block this machine has now (PutTestBlock), and its middle (BSNetGlideEnd measures from it). */
	static TWeakObjectPtr<AActor> TestBlockHere;
	static FVector TestBlockCenter;
	/** Whether a name is a test block's, as the server makes them: "BSNetTestBlock_" and one to nine of the digits 0 to 9,
	 *  nothing before, between or after (no sign, no point, no digit of another script). A client makes a block under
	 *  no other name (UBSNetPlayerComponent::ClientTestBlock; tried by BSNetBlock names). */
	static bool IsTestBlockName(const FString& Name);
};
