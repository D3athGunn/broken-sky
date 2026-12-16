#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSNetSeatComponent.generated.h"

class ACharacter;

/** The seat a hero sits on, as the server sends it to every other player's machine (online-i). */
USTRUCT()
struct FBSNetSeatState
{
	GENERATED_BODY()

	/** The seat the server set him on (ServeSit); none: on his feet. */
	UPROPERTY()
	FName Seat;

	/** The seat's height, in cm. Each machine raises his body by what its own copy of him needs to sit on the seat's top,
	 *  as his own client does (the seat clips are made for one height of seat and one length of leg: UpdateSeat). */
	UPROPERTY()
	float Height = 0.f;

	/** For an end: he rises from it, as his own client shows him (a key of his, or a fight that gets him up), so the others
	 *  see him rise (SitSeatUp). Taken off it by anything that has his body or moved him (a death, a mount, a push), what
	 *  took him plays instead (RisesFromSeat, Quests/BSQuestSeats.cpp). */
	UPROPERTY()
	bool bRise = false;

	/** Counts up with every change: a stand and a sit that reach a machine as one word are a new sit there. */
	UPROPERTY()
	uint8 Serial = 0;
};

/** How a machine began and ended showing a hero's seat (tests: BSSeatExpectSeen). */
UENUM()
enum class EBSSeatShownWay : uint8
{
	None,
	/** Begun with the clip of sitting down (seen as he sat). */
	Down,
	/** Begun seated at once (he sat before this machine saw him: a player who joins late, or comes near again). */
	Loop,
	/** Ended with the clip of getting up. */
	Rise,
	/** Ended at once (taken off it, or no clip to rise with). */
	Stop
};

/**
 * Online (piece I, lane light): the seat a hero sits on, seen by every other player. The server puts it on the hero when
 * it sets him on a seat (ServeSit) and takes it off when he leaves it (ServeStand, WatchSeat); every other client plays
 * the seat's clips on its copy of him and lifts his body to the seat's top, as single player does for its own hero
 * (Quests/BSQuestSeats.cpp). His own client is not sent it: it sits him down itself. Made on the server the first
 * time he sits, as a part of his hero; single player has none.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetSeatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetSeatComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The server: this hero's, made the first time it is asked for. */
	static UBSNetSeatComponent* Ensure(AActor* Hero);

	/** This hero's, if he has one. */
	static UBSNetSeatComponent* Of(const AActor* Hero);

	/** The server: he is set on this seat, of this height (Seat none: he is off it; bRise: he rises from it). */
	void SetSeat(FName Seat, float Height, bool bRise);

	/** The seat the server says he sits on (none: on his feet). */
	FName GetSeat() const { return State.Seat; }

	/** What this machine shows of him: the seat he is seen sitting on (none while he stands, sits down or gets up), how
	 *  far this component raises his body now, where his body rests when no seat raises it (relative to his capsule),
	 *  and how this machine began and ended its showing of his last seat. */
	FName GetShownSeat() const;
	float GetShownLift() const { return AppliedLift; }
	FVector GetRestOffset() const;
	EBSSeatShownWay GetBegunWith() const { return BegunWith; }
	EBSSeatShownWay GetEndedWith() const { return EndedWith; }
	/** What it shows now, in words (the log, and the tests: waiting, sitting down, seated, getting up, on his feet). */
	const TCHAR* ShownWord() const;

private:
	UFUNCTION()
	void OnRep_State();

	ACharacter* GetHero() const;
	void BeginShown(bool bLate);
	void Show(float Lift);
	/** His body was put back at its rest on his capsule by somebody else while the seat had it raised: his own body came
	 *  after his seat (who he is, after the hero: ABSHeroCharacter::ApplySettingsMesh). The seat's share is counted as off
	 *  his body then, to be put on again. */
	void HearBodyPlaced();
	/** His body or its animation is another than at the last look: no clip of the seat plays on it, and the loop is asked
	 *  for again. */
	void HearBodyChanged();
	void EndShown(EBSSeatShownWay Way);
	/** Off the seat: his body back at its rest, now, or on the first frame it is on his own capsule again (a mount took
	 *  it while it was raised). */
	void SettleAtRest();

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FBSNetSeatState State;

	/** Waiting: he sits by the server's word, but this machine sees his body taken (still on his horse): shown once it is
	 *  free. */
	enum class EShown : uint8 { None, Waiting, GoingDown, Seated, Rising };
	EShown Shown = EShown::None;
	/** The serial of the sit this machine shows. */
	int32 ShownSerial = INDEX_NONE;
	/** The clip of sitting down or getting up: its seconds left, and all of them. */
	float Left = 0.f;
	float Total = 0.f;
	/** How often the clip of sitting down was asked for again in this sit (TickComponent, GoingDown). */
	int32 DownAgain = 0;
	/** The lift he is seated with; while he rises, the one he began to rise from. */
	float SeatedLift = 0.f;
	/** What this component has put on his body now, and on his body's rest on the capsule (the movement's smoothing goes to
	 *  it). The two differ only while a mount holds a body it took raised. */
	float AppliedLift = 0.f;
	float BaseLift = 0.f;
	/** Waiting: whether he is shown seated at once then, or sitting down. */
	bool bWaitLate = false;
	/** bs.OldWay.SeatsSeen took the showing away. */
	bool bOldWayHolds = false;
	/** The seat's loop has been seen playing on his body since he sat (until then it is asked for every frame the body
	 *  can play it: a body that came without its clips; never again after, so nothing that replaces it is fought). */
	bool bLoopStarted = false;
	/** The body and the animation the last look found (HearBodyChanged). */
	TWeakObjectPtr<const UObject> LastBody;
	TWeakObjectPtr<const UObject> LastAnim;
	EBSSeatShownWay BegunWith = EBSSeatShownWay::None;
	EBSSeatShownWay EndedWith = EBSSeatShownWay::None;
};
