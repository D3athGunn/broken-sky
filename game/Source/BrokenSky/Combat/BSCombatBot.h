#pragma once

#include "CoreMinimal.h"

class UBSCombatComponent;
class UBSCombatSubsystem;

/**
 * A test's player: it fights the way a person would with the keys, so that a test can say whether a hero of a
 * class and a level gets through a camp. It takes the nearest creature of a kind as its target (or whichever
 * creature is already at it), walks into its first skill's range, uses what is ready from the last slot down,
 * heals itself when hurt, steps sideways out of a rush when the tell is half over, and between fights stands
 * until its health is back. It stops at its goal of kills, or when the hero dies, and says which in the log:
 * a death is an error line, so the test fails. Started by the test command BSCombatBot; nothing in play uses it.
 */
struct FBSCombatBot
{
	bool bOn = false;
	FName Kind;
	int32 Goal = 0;
	int32 KillsAtStart = 0;
	float Elapsed = 0.f;
	float ThinkLeft = 0.f;
	/** With nothing at it and its health under this share of the whole it rests, until it is back at RestToShare. */
	float RestShare = 0.6f;
	float RestToShare = 0.9f;
	/** Under this share of its health it uses a heal if it has one. */
	float HealShare = 0.6f;
	bool bResting = false;
	float DodgeLeft = 0.f;
	float DodgeSide = 1.f;
	int32 Dodges = 0;
	float LowestShare = 1.f;
	float RestSeconds = 0.f;
	int32 Rests = 0;
	/** The game ends two seconds after it has stopped (a test need not wait its longest time out). */
	bool bQuitWhenDone = false;
	/** A test that means its hero to die (a whole ground pulled at once): his death is then no error line. */
	bool bMayDie = false;
	/** Above 0: a fight that takes longer than this is given up, with an error line. */
	float TimeLimit = 0.f;
	/** He stands this long before he begins. */
	float StartWait = 0.f;
	/**
	 * His ground: where he stood when something began to fight him. He steps out of what a creature shows, and
	 * comes back when that has taken him more than AnchorLeash cm from it: a fight that wanders pulls the next pair.
	 */
	FVector Anchor = FVector::ZeroVector;
	bool bHasAnchor = false;
	float AnchorLeash = 500.f;
	/** The way he last stepped out of something: he keeps to that side until he is out of it. */
	FVector DodgeWay = FVector::ZeroVector;
	float QuitLeft = -1.f;

	void Start(UBSCombatSubsystem& Combat, FName InKind, int32 InGoal);
	void Tick(UBSCombatSubsystem& Combat, float DeltaSeconds);

private:
	void Stop(UBSCombatSubsystem& Combat, const UBSCombatComponent* Player, bool bDied);
};

/**
 * The same fight by one class after another (BSCombatSeries): for each class the zone's camps are made anew, the
 * hero is put at the same place as that class at one level with all his health, and the test's player is to kill
 * Goal of a kind. Each class ends in the test player's own line; the series ends in one line that names who died.
 */
struct FBSBotSeries
{
	bool bOn = false;
	TArray<FName> Classes;
	int32 Index = -1;
	int32 Level = 1;
	FName Kind;
	int32 Goal = 6;
	float RestShare = 0.6f;
	FVector2D Start = FVector2D::ZeroVector;
	bool bQuitWhenDone = false;
	float WaitLeft = 0.f;
	int32 KillsAtStart = 0;
	FString Died;
	int32 Done = 0;

	void Tick(UBSCombatSubsystem& Combat, float DeltaSeconds);
};
