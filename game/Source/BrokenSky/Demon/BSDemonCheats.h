#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSDemonCheats.generated.h"

class APawn;
class UBSDemonSubsystem;

/**
 * The test commands of the secret demon (demon-001; Tools/Tests/demon_*.txt), on the console and in test scripts, in
 * development builds. Checks write a line that ends in PASS, or an Error line that ends in FAIL. The player's own hero
 * is the one asked.
 */
UCLASS()
class BROKENSKY_API UBSDemonCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The stones, the pentagram, the arena, his state and the fight's. */
	UFUNCTION(Exec)
	void BSDemonList();

	/**
	 * Stand somewhere of the quest, facing it: stone1 to stone5 (Metres before its face), pentagram (Metres from its
	 * middle, Turn round it), centre (in its middle), arena (where one arrives), portal (its middle), demon (Metres from
	 * him, Turn round him from his front; kept on the arena's floor: the other side, or towards the middle, when the
	 * place asked for is off it), edge (Metres from the arena's middle on the bearing Turn, facing straight out: the
	 * wall's tests). Single player (a cheat's move).
	 */
	UFUNCTION(Exec)
	void BSDemonGo(const FString& Where, float Metres = 1.8f, float Turn = 0.f);

	/** F, as the key does it (what the prompt offers). */
	UFUNCTION(Exec)
	void BSDemonUse();

	/** Press the stone (1 to 5, or its id). */
	UFUNCTION(Exec)
	void BSDemonPress(const FString& Stone);

	/** Where the rules run (on a joined client: sent to a server started for tests, demon.test): his stones (a bit
	 *  each: 31 is all five), had the reward, is owed it. */
	UFUNCTION(Exec)
	void BSDemonSet(int32 Stones = 0, int32 Rewarded = 0, int32 Owed = 0);

	/** The summoning, the way back, the reward's choice (0 the weapon, 1 the necklace), as the windows and the key do. */
	UFUNCTION(Exec)
	void BSDemonSummon();

	UFUNCTION(Exec)
	void BSDemonBack();

	UFUNCTION(Exec)
	void BSDemonChoose(int32 Choice = 0);

	/** Where the rules run (on a joined client: sent to a server started for tests): he rises now; the fight is begun
	 *  anew; his health is set to this share (0 kills him). */
	UFUNCTION(Exec)
	void BSDemonRise();

	UFUNCTION(Exec)
	void BSDemonReset();

	UFUNCTION(Exec)
	void BSDemonHealth(float Share = 0.f);

	/** Where the rules run (on a joined client: sent to the server): his blows' record is cleared (the next checks read
	 *  only what came after; a client has no record of them). */
	UFUNCTION(Exec)
	void BSDemonMark();

	/** The measure of what this machine's player sees of the fight, on (from nothing) or off: how long he kneels once
	 *  the loading screen is gone, whether he stands until his Awakening clip is over, the stomp's ring of fire against
	 *  his right foot's contact, the thrown sword's movement while it lies, his feet's slide over the floor
	 *  (UBSDemonSubsystem::FMeasure). BSDemonMeasured writes it to the log; BSDemonExpect checks it. */
	UFUNCTION(Exec)
	void BSDemonMeasure(int32 On = 1);

	UFUNCTION(Exec)
	void BSDemonMeasured();

	/** Close the question marks' window. */
	UFUNCTION(Exec)
	void BSDemonCloseRiddle();

	/** The script's later lines wait until he has come into the arena Arrivals times and back Returns times in all, no
	 *  trip of his is under way and the loading screen is gone, at most Most seconds; an Error line with FAIL when it
	 *  gives up. */
	UFUNCTION(Exec)
	void BSDemonWait(int32 Arrivals = 1, int32 Returns = 0, float Most = 40.f);

	/** The script's later lines wait until the demon begins this ability's wind-up (ab_demon_fireball, ab_demon_stomp)
	 *  on this machine, at most Most seconds; an Error line with FAIL when it gives up. Phase "after": until the wind-up
	 *  is over and the blow has come (the fireball has left his hand). Give the next line at once (0.02 s later): the
	 *  script waits only from the next line's time, so lines seconds later would run from this line's time if the
	 *  wind-up had begun by then. */
	UFUNCTION(Exec)
	void BSDemonWaitAbility(FName Ability = NAME_None, float Most = 30.f, const FString& Phase = TEXT("tell"));

	/** The script's later lines wait until this machine has the fight in that phase (absent kneeling rising fighting dying
	 *  gone: a client as the server has told it), at most Most seconds; an Error line with FAIL when it gives up. The
	 *  two clients of an online test keep in step with it. */
	UFUNCTION(Exec)
	void BSDemonWaitPhase(const FString& Phase, float Most = 60.f);

	/** For the fires' frame check (Tools/Demon/fire_drift.py): where each of the star's five points falls on this
	 *  machine's screen now, with the screen's steps of a metre east, south and up from it, and where its fire's foot
	 *  is; one line a point, tagged with the picture's name. Give it just before or after a shot. */
	UFUNCTION(Exec)
	void BSDemonTips(const FString& Shot);
	/** Shows or hides the pentagram's five fires on this machine and nothing else (their light with them), so that a
	 *  test can take the same view with and without them: Tools/Demon/fire_drift.py finds each flame in the difference.
	 *  0: the fires and the embers under them hidden; 1: both shown; 2: the fires without the embers. */
	UFUNCTION(Exec)
	void BSDemonFiresShown(int32 On);
	/** The arena floor's pentagrams with another look, to measure them in the same frames (UBSDemonSubsystem::TryFloorLook):
	 *  Look "bare" (all hidden), "try" (all at Paint and Glow), "mask" (their paint alone, pure green), "own" (back to their
	 *  own); Size "old" (as in the films of 7 Dec 18:10 UTC) or "new". */
	UFUNCTION(Exec)
	void BSDemonFloorLook(const FString& Look, const FString& Size = TEXT("new"), float Paint = 0.f, float Glow = 0.f);
	/** The arena floor's pentagrams made again, as a machine that comes to the arena later makes them. */
	UFUNCTION(Exec)
	void BSDemonFloorAgain();
	/** The ground as the world has it round (X, Y), HalfM metres each way at StepM steps, written to
	 *  Saved/Demon/ground/<Name>.json for Tools/Demon/make_demon.py's choice of the arena (UBSDemonSubsystem::SurveyGround).
	 *  Stand there a few seconds first, so that the world has streamed in. */
	UFUNCTION(Exec)
	void BSDemonSurveyGround(const FString& Name, float X, float Y, float HalfM = 40.f, float StepM = 2.f);

	/**
	 * A PASS line if it is so, else an Error line with FAIL. What:
	 *  stones (N), rewarded (0 1), owed (0 1), inarena (0 1), tripping (0 1), arrivals (N), returns (N),
	 *  phase (absent kneeling rising fighting dying gone), untouchable (0 1: the demon's), held (0 1: by the script),
	 *  demonhealth ("min,max" a share), prompt (the prompt's words, or none), refused (a word: far dead done notready
	 *  rewarded notthere busy room nothingowed none; "far,new": a refusal that came since the last refused check),
	 *  riddle (0 1), choice (0 1), omen (0 1: the red notice on the screen now), fires (N on the pentagram), ready (0 1),
	 *  runes ("i,min,max": stone i's runes, 1 to 5), placed (at least N pieces stand), grass (N boxes
	 *  keep the landscape's grass out of the pentagram's glade),
	 *  blade (0 1), hand (0 1), cracks (N at least), crackglow ("min,max"), dissolve ("min,max"), sword ("min,max"),
	 *  body (0 1: shown), portal (0 1),
	 *  blow ("skill,min,max": every blow of that skill since the mark within; at least one), blows ("skill,N": at least N),
	 *  noblow (skill: none since the mark), reach ("skill,cm": every blow of it from no further than cm),
	 *  kill (skill: exactly one blow of it since the mark struck this hero down, with damage),
	 *  item ("id,N": so many in his bag), where (arena pentagram),
	 *  arenaclear (N: at most N points of the arena's floor with something of the world over it),
	 *  onfloor (cm: the demon's feet within so many cm of the arena's floor), seated ("margin,scale": the outline in the
	 *  mesh's frame; each stone at that scale on all three axes, as the data says; the widest point of its foot on every
	 *  bearing at least margin cm under the landscape; its collision where its mesh is before its face and on its widest
	 *  side at a hero's height, answering queries and blocking heroes: demon-stones-001), stonereach ("bearing,cm": each
	 *  stone's reach on that bearing from its carved face), gap ("bearing,metres,cm": how far outside its reach a point
	 *  so far out on that bearing stands, to its nearest edge), stand ("stoneN,metres,turn,cm": he stands within cm of
	 *  the spot BSDemonGo names).
	 * Of the measure (BSDemonMeasure 1 first):
	 *  kneel ("min,max" s from the loading screen gone to his first move), heldstill (cm: his body went no further
	 *  before his Awakening clip ended, and he took no step in it), ringlag ("min,max" ms from his right foot's contact to
	 *  the stomp's ring of fire), ringframes (N: the ring within N frames of the contact, of the cracks and of the blow),
	 *  ringtoe (cm: his right toe no higher over the height it stands at when the ring begins),
	 *  ringoff (cm: the ring's middle from the ground under his right foot), contactat ("min,max" s from the wind-up to
	 *  the contact), stomplen ("min,max" s from the wind-up until he is free again), swordstill (cm: the lying sword went
	 *  no further from where it lay, until it faded), swordpath (cm: its whole way frame by frame), slide (cm: a standing
	 *  foot's slide in the worst walk measured), drawn ("cm,deg": his body drawn no further off the height and the turn
	 *  it stood at under his capsule, in any walk measured), inclip (cm: his body's way while a clip played on him whole),
	 *  stomponce (N: the newest stomp made one ring of fire, one set of cracks and one shake, and dealt N blows).
	 * Counted on this machine: stompmade (N rings of fire and N sets of cracks from all his stomps so far), flames (N:
	 *  his death's flames burn on at least N bones; 0: none burn), portalfires (N: at most N fires on the beaten arena's
	 *  small pentagram, on its points or in its middle; 0), floor (N of the floor's pentagrams shown, all seven made, each
	 *  with its own look: 7 before his fall, 0 once the floor has faded and only the way back's own decal shows in its
	 *  middle, and no way back's decal while all seven show), floorfade ("big start,big end,small start,small end": the
	 *  floor's fade at his death in seconds into it, as each of the six decals drew it, each to 0.15 s: the five small
	 *  ones' first and last start, and their first and last end; no step of any of the six over 0.05 from one frame to the
	 *  next in at least 10 frames of 0.1 s or less, and no more than 0.5 s of the fade held unseen in longer frames).
	 *  Where the rules run: dyinglength ("min,max": his last death's length by the phase's clock when the way back
	 *  opened).
	 * The arena's wall, by the watch since BSDemonWall 1 on this machine (demon-001-fix-3): wall ("min,max": how many cm
	 *  short of the wall's face the hero's capsule came at its furthest; 0 is a touch; and he was in the arena's space
	 *  in every frame), wallpress (N: at least N frames pressed on it), wallback (cm: the largest step back towards the
	 *  middle from one pressed frame to the next: rubber-banding), wallfeet ("min,max": his feet over the floor), wallair
	 *  (cm: his feet rose at least this far over the floor: a jump was made),
	 *  wallcamera ("min,max": the camera's distance from him stayed within these), walldemon and wallothers ("min,max": as wall,
	 *  for the demon's body and for the other heroes this machine has), wallnet (N: the net under the wall caught N
	 *  heroes; where the rules run), camerafree (cm: the hero's camera never came nearer the demon's body than this,
	 *  and never into him; bodies do not stop the camera).
	 * size ("scale,radius,half height": the demon's mesh's scale and his capsule as he stands).
	 */
	UFUNCTION(Exec)
	void BSDemonExpect(const FString& What, const FString& Value);

	/** The arena's wall watched on this machine (1), or the watch ended and written to the log (0); BSDemonExpect
	 *  wall... reads it, running or ended. */
	UFUNCTION(Exec)
	void BSDemonWall(int32 On = 1);

	/** Where the rules run (on a joined client: sent to a server started for tests): the wall watched there (1), every
	 *  hero's body; 0 ends it with that machine's own line: the heroes' furthest edge against the wall's face and the
	 *  net's count, PASS or FAIL. (An online test's: the server must stop a hero where his own machine does. In single
	 *  player it is the same watch as BSDemonWall's.) */
	UFUNCTION(Exec)
	void BSDemonWallServer(int32 On = 1);

	/** Where the rules run (on a joined client: sent to a server started for tests): the hero is thrown as a blow's
	 *  knockback throws a body, so many cm away from the demon (Out 1, or no demon: straight out from the arena's
	 *  middle). The demon's own blows knock nobody back; this is the wall's test of a knockback. */
	UFUNCTION(Exec)
	void BSDemonThrow(float Cm = 400.f, int32 Out = 0);

private:
	/** The hero's refusal count at the last "BSDemonExpect refused" (its ",new" asks for a refusal since). */
	int32 RefusalSerialSeen = 0;

	APawn* GetHero() const;
	UBSDemonSubsystem* GetDemon() const;
	void Verdict(const FString& Line, bool bPass) const;
};
