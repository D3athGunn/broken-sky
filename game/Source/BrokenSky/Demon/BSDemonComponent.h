#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSDemonComponent.generated.h"

/**
 * One hero's part of the secret demon (UBSDemonSubsystem keeps the rules): the stones he has pressed, whether he has
 * had the reward or is owed its choice, whether he stands in the arena by right, and his trip. The subsystem puts one
 * on every player's hero where the rules run (single player, the server) and on the player's own hero on a joined
 * client, where it holds what the server said, for the interface and the look.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSDemonComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSDemonComponent();

	/** The five stones, a bit each in demon.json's order: set when he pressed it (its runes are dark for him). */
	uint8 Stones = 0;
	/** He has had the demon's reward (once per hero): the pentagram is quiet for him. */
	bool bRewarded = false;
	/** The demon fell with him in the arena and he has not chosen yet: the choice's window is his until he does. */
	bool bOwed = false;
	/** He stands in the arena by right (he came through the pentagram). One found there without it is put back at the
	 *  pentagram (a save read there, a fall, a server joined with an old place). */
	bool bInArena = false;

	/** A trip of his under way (to the arena or back), its number, and where to. */
	bool bTripping = false;
	int32 TripSerial = 0;
	bool bTripToArena = false;
	double TripSince = 0.0;

	/** Counted up at each change: the interface and the look show each once. */
	int32 Serial = 0;
	/** The last refusal, counted (the red line). */
	int32 RefusalSerial = 0;
	uint8 LastRefusal = 0;

	/** For the log and the tests. */
	int32 Presses = 0;
	int32 Arrivals = 0;
	int32 Returns = 0;
	FName LastStone;
	FName LastReward;

	static constexpr uint8 AllStones = 0x1F;
	bool HasAllStones() const { return (Stones & AllStones) == AllStones; }
	int32 CountStones() const { return FMath::CountBits(static_cast<uint32>(Stones & AllStones)); }
};
