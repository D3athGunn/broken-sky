#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSNpcCheats.generated.h"

class UBSNpcSubsystem;

/**
 * The people's test commands, on the console and in test scripts (Tools/Tests/npcs_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 * A person is named by id (npc_maera), by the id without its prefix (maera), by the start of the name, or "nearest".
 */
UCLASS()
class BROKENSKY_API UBSNpcCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** Bring people in: all, a region (dawnglade, riftway, skysteps, highcrown), a place (pl_the_yard) or one person's id. */
	UFUNCTION(Exec)
	void BSNpcStart(FName Filter = NAME_None);

	/** The same with the fit named: the design's point (centimetres of the zone) goes to a point of this level, distances times Scale. */
	UFUNCTION(Exec)
	void BSNpcStartAt(FName Filter, float DesignX, float DesignY, float LevelX, float LevelY, float Scale = 1.f);

	/** Everyone goes. */
	UFUNCTION(Exec)
	void BSNpcClear();

	/** The people's state to the log: counts, who has a body, where, which mesh, who is turned to the player. 1 lists those without a body too. */
	UFUNCTION(Exec)
	void BSNpcStatus(int32 Everyone = 0);

	/** Put the player's hero Distance cm in front of a person, facing them. */
	UFUNCTION(Exec)
	void BSNpcGoto(const FString& Who, float Distance = 300.f);

	/** Walk the player's hero to a person, stopping StopDistance cm short. The log says when he is there. */
	UFUNCTION(Exec)
	void BSNpcWalkTo(const FString& Who, float StopDistance = 250.f);

	/** Talk to a person as a right click on them would (reach is checked). */
	UFUNCTION(Exec)
	void BSNpcTalk(const FString& Who);

	/** The talk key (F): the person in the target frame, else the nearest in reach. */
	UFUNCTION(Exec)
	void BSNpcKey();

	/** A click on a person where they stand on the screen: left puts them in the target frame, right talks. */
	UFUNCTION(Exec)
	void BSNpcClick(const FString& Who, const FString& Button = TEXT("right"));

	/** End the exchange: 1 with a farewell (as walking away does), 0 without (as Escape does). */
	UFUNCTION(Exec)
	void BSNpcBye(int32 Farewell = 0);

	/** Every rider of a patrol (the road wardens): where on his way he is, which way he goes, how many ends of it he has reached. ExpectTurns over 0: an error line unless every rider has reached so many. */
	UFUNCTION(Exec)
	void BSNpcPatrols(int32 ExpectTurns = 0);

	/** A person says one of their lines now: greeting, farewell, bark, cry, trainer_other_class, ... */
	UFUNCTION(Exec)
	void BSNpcSay(const FString& Who, const FString& Kind = TEXT("bark"));

	/** (dreamer-001) A person who lies plays his clip now and then over his pose (npcs.json "now_and_then": the dreamer
	 *  waves at nothing). Expect -1: play it now; 1 or 0: an error line unless it plays now, or does not; 2: an error line
	 *  unless he has played it with his line since his body came; 3: unless he has played it when his own clock came round
	 *  since 2 was asked (since his body came, when it was not). */
	UFUNCTION(Exec)
	void BSNpcNowAndThen(const FString& Who, int32 Expect = -1);

	/** Something happened (purchase, mount_changed, glider_overhead, player_mounted_in_square, ...): whoever nearby has a line for it says it. */
	UFUNCTION(Exec)
	void BSNpcReact(FName Trigger);

	/** Two people talk to each other now: a talk's id (tk_market_scales), or "any" for one whose speakers are near. */
	UFUNCTION(Exec)
	void BSNpcTalkScene(FName TalkId = NAME_None);

	/** A told piece now (sc_sixth_chair_tale). */
	UFUNCTION(Exec)
	void BSNpcScene(FName SceneId);

	/** The world's state lines are written for: beacon_dark, beacon_lit, lamb_missing, lamb_home, player_flew_home,
	 *  hero_arrives; 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSNpcState(FName State, int32 On = 1);

	/** Write every line spoken and every exchange to the log: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSNpcLog(int32 On = 1);

	/** Give the player's hero a class (cl_knight, ...), so a trainer knows whether he is theirs. */
	UFUNCTION(Exec)
	void BSNpcClass(FName ClassId);

private:
	UBSNpcSubsystem* GetPeople() const;

	/** How often the clip had played by his own clock when BSNpcNowAndThen ... 2 was asked (-1: not asked yet): ... 3
	 *  then asks for one more since (the judge's read of 6 Dec: a count since his body came let a clock that stopped after
	 *  the barks pass). */
	int32 NowAndThenClockMark = -1;
};
