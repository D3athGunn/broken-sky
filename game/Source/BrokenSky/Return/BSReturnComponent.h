#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSReturnComponent.generated.h"

/** Why a hero may not return to the village now (none: he may). */
UENUM()
enum class EBSReturnRefusal : uint8
{
	None,
	NoHero,
	Dead,
	Fight,
	Waiting,
	Cooldown
};

/** Why a hero counts as stuck, which waives the cooldown (none: he is not). */
UENUM()
enum class EBSReturnStuck : uint8
{
	None,
	Water,
	Trap,
	NoGround,
	NoRoom,
	Falling,
	UnderWorld
};

/** How the last wait ended. */
UENUM()
enum class EBSReturnEnd : uint8
{
	None,
	Arrived,
	Damage,
	Fight,
	Cast,
	Died,
	Cancelled,
	NoPlace
};

/**
 * One hero's way back to the village (UBSReturnSubsystem keeps the rules and moves this state every frame): the villages
 * he has found, the wait he is in, when the button is ready again, and what the stuck rules watch from frame to frame
 * (how long he has fallen, whether anything is under him). The subsystem puts one on every player's hero where the
 * rules run (single player, the server) and on the player's own hero on a joined client, where it holds what the
 * server said (the wait, the cooldown) for the interface.
 *
 * Times are the world's own seconds (UWorld::GetTimeSeconds) of the machine that holds the component.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSReturnComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSReturnComponent();

	// ---- the villages he has found (pl_ ids of the safe places; the subsystem's DefaultPlace always counts)
	TSet<FName> Found;

	/** A realm server: his record was read (or begun); until then nothing he passes counts. */
	bool bRead = false;
	/** A realm server: his client is told how long his button still rests, once it hears of its hero. */
	bool bTellAll = false;

	// ---- the wait
	bool bWaiting = false;
	double WaitStarted = 0.0;
	float WaitSeconds = 0.f;
	/** His health when the wait began, and in the last frame: a blow breaks the wait. */
	float LastHealth = 0.f;

	/** When the button is ready again (0: it is). */
	double CooldownUntil = 0.0;

	/** Counted up at each start, end and refusal: the interface shows each once (the bar, the red line). */
	int32 StartSerial = 0;
	int32 EndSerial = 0;
	int32 RefusalSerial = 0;
	EBSReturnEnd LastEnd = EBSReturnEnd::None;
	EBSReturnRefusal LastRefusal = EBSReturnRefusal::None;
	/** Where the last return or rescue put him (the safe place's id), and how many times he was caught under the world. */
	FName LastPlace;
	int32 Rescues = 0;

	// ---- what the stuck rules watch
	/** Seconds he has been falling without a pause (a glide does not count). */
	float FallingSeconds = 0.f;
	/** Seconds he has been falling with nothing at all under him (looked at five times a second while he falls). */
	float NothingUnderSeconds = 0.f;
	bool bNothingUnder = false;
	float SinceUnderCheck = 0.2f;
	/** After a rescue that could not move him: the world's time before which it is not tried again. */
	double NextRescueAt = 0.0;
	/** He has stood on ground since he came into the world (a fall before that is the level's start, not a trap). */
	bool bHasStood = false;
	float SinceFoundCheck = 0.f;

	// ---- a hero loaded in a known trap (UBSReturnSubsystem::WatchLoadedInTrap)
	/** He was loaded in a trap: if he is still in one after a short while (and no quest took him out, as the glide
	 *  home's own return to the Leap does), he is put at the village. */
	bool bTrapWatch = false;
	float TrapWatchSeconds = 0.f;
	FString TrapWatchWhy;

	/** The cooldown left, in seconds, on this machine's clock. */
	float GetCooldownLeft() const;
};
