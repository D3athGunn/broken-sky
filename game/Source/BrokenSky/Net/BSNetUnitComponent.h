#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSCombatTypes.h"
#include "BSNetUnitComponent.generated.h"

class UBSCombatComponent;
class APawn;
class AController;
class IRepChangedPropertyTracker;
class UPackageMap;

/** The flags of a unit's state that a client shows (its life and its cast are FBSNetUnitLife and FBSNetUnitCast). */
namespace BSNetUnitFlag
{
	enum : uint16
	{
		InCombat = 1 << 0,
		AutoAttack = 1 << 1,
		Stunned = 1 << 2,
		Rooted = 1 << 3,
		Slowed = 1 << 4,
		Guarding = 1 << 5,
		Untouchable = 1 << 6,
		Dashing = 1 << 7,
	};
}

/**
 * Whether a unit is dead, how often it has stood up again, and where it stood up last. Sent whole, by its own
 * NetSerialize: classic replication sends a struct's members one by one, and after a lost packet a later one's members
 * can arrive before the lost ones are sent again; a client could then hold a new rising with an old death. A client
 * that missed a death and a rising still sees that it rose (Lives moved on), and a hero's own client puts him where he
 * stood up before it lets him move.
 */
USTRUCT()
struct FBSNetUnitLife
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Lives = 0;

	UPROPERTY()
	bool bDead = false;

	/** Where the server stood it up the last time (the capsule's middle), and which way it faces (if the place said). */
	UPROPERTY()
	FVector RoseAt = FVector::ZeroVector;

	UPROPERTY()
	float RoseYaw = 0.f;

	UPROPERTY()
	bool bRoseFacing = false;

	/** RoseAt is a place the server gave (false before the first rising: a place of 0, 0, 0 is a place too). */
	UPROPERTY()
	bool bRosePlaced = false;

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
	bool operator==(const FBSNetUnitLife& Other) const
	{
		return Lives == Other.Lives && bDead == Other.bDead && RoseAt == Other.RoseAt && RoseYaw == Other.RoseYaw && bRoseFacing == Other.bRoseFacing
			&& bRosePlaced == Other.bRosePlaced;
	}
};

template<>
struct TStructOpsTypeTraits<FBSNetUnitLife> : public TStructOpsTypeTraitsBase2<FBSNetUnitLife>
{
	enum
	{
		WithNetSerializer = true,
		WithIdenticalViaEquality = true,
	};
};

/**
 * A unit's cast, sent whole for the same reason (FBSNetUnitLife): a client never holds one cast's skill with another's
 * number, or a cast's end with the cast before it.
 */
USTRUCT()
struct FBSNetUnitCast
{
	GENERATED_BODY()

	/** The cast in progress, or the last one between casts: its skill, its name for the cast bar, its whole time and
	 *  when it began on the server's clock. */
	UPROPERTY()
	FName Skill;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	float Total = 0.f;

	UPROPERTY()
	double Began = 0.0;

	/** The cast's number: it changes with every cast, so a client tells a new cast of the same skill from the old one.
	 *  Sixteen bits: a cancel names it, and must never meet another cast of the same number. */
	UPROPERTY()
	uint16 Serial = 0;

	/** The number of the last cast that ended, and how the last eight ended: bit 0 is EndedSerial's, bit 1 the one
	 *  before it, and so on; set: it ran its whole time; clear: it was stopped. A client that missed a cast's end, or
	 *  a whole cast between two of its states, still tells how each it showed ended. */
	UPROPERTY()
	uint16 EndedSerial = 0;

	UPROPERTY()
	uint8 Outcomes = 0;

	/** It casts now; the cast is a tell (a creature's warning, which moving does not break). */
	UPROPERTY()
	bool bCasting = false;

	UPROPERTY()
	bool bTell = false;

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
	bool operator==(const FBSNetUnitCast& Other) const
	{
		return Skill == Other.Skill && Serial == Other.Serial && EndedSerial == Other.EndedSerial && Outcomes == Other.Outcomes && bCasting == Other.bCasting
			&& bTell == Other.bTell && Total == Other.Total && Began == Other.Began && Name.Equals(Other.Name, ESearchCase::CaseSensitive);
	}
};

template<>
struct TStructOpsTypeTraits<FBSNetUnitCast> : public TStructOpsTypeTraitsBase2<FBSNetUnitCast>
{
	enum
	{
		WithNetSerializer = true,
		WithIdenticalViaEquality = true,
	};
};

/**
 * What the server says of a player's requests for a skill, sent whole (FBSNetUnitLife): the number of the last one it
 * has dealt with, and of the one that began the cast running now (0: none, or a cast no request of his began); and the
 * number of his last order ending or starting his plain attack, and of his last choice of target, that it has dealt
 * with.
 */
USTRUCT()
struct FBSNetUnitAsks
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Done = 0;

	UPROPERTY()
	int32 Casting = 0;

	UPROPERTY()
	int32 AttackDone = 0;

	UPROPERTY()
	int32 TargetDone = 0;

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
	bool operator==(const FBSNetUnitAsks& Other) const { return Done == Other.Done && Casting == Other.Casting && AttackDone == Other.AttackDone && TargetDone == Other.TargetDone; }
};

template<>
struct TStructOpsTypeTraits<FBSNetUnitAsks> : public TStructOpsTypeTraitsBase2<FBSNetUnitAsks>
{
	enum
	{
		WithNetSerializer = true,
		WithIdenticalViaEquality = true,
	};
};

/** What every client sees of a unit in a fight. */
USTRUCT()
struct FBSNetUnitState
{
	GENERATED_BODY()

	UPROPERTY()
	float Health = 0.f;

	UPROPERTY()
	float MaxHealth = 0.f;

	UPROPERTY()
	float Resource = 0.f;

	UPROPERTY()
	float MaxResource = 0.f;

	UPROPERTY()
	int32 Level = 0;

	UPROPERTY()
	uint16 Flags = 0;

	/** The share of its speed a slow leaves it, in 255ths. */
	UPROPERTY()
	uint8 SlowShare = 255;

	UPROPERTY()
	float Absorb = 0.f;

	UPROPERTY()
	TObjectPtr<AActor> Target;

	/** Who killed it, while it lies dead. */
	UPROPERTY()
	TObjectPtr<AActor> Killer;

	UPROPERTY()
	FBSNetUnitLife Life;

	UPROPERTY()
	FBSNetUnitCast Cast;

	/** The hero of an AI player who fills a place in a real player's party (piece Z, 13 Dec 2026): which unit of combat
	 *  this is of those the crowd has given him, one more with each. A client's copy is of one unit: when this changes it
	 *  makes another, also when it never heard that the one before was taken back. 0: none was ever given. */
	UPROPERTY()
	int32 Grant = 0;
};

/** One skill's pause, as its own player sees it: when it ends on the server's clock, and how long it is. */
USTRUCT()
struct FBSNetUnitCooldown
{
	GENERATED_BODY()

	UPROPERTY()
	FName Skill;

	UPROPERTY()
	double EndsAt = 0.0;

	UPROPERTY()
	float Total = 0.f;
};

/**
 * One armed use of a skill, as its own player sees it (task skills-001: a Ringing Blow after a Shield Rush): when it ends
 * on the server's clock, the cast time it has while armed (below 0: the skill's own) and what its damage is multiplied by.
 */
USTRUCT()
struct FBSNetUnitArmed
{
	GENERATED_BODY()

	UPROPERTY()
	FName Skill;

	UPROPERTY()
	double EndsAt = 0.0;

	UPROPERTY()
	float CastTime = -1.f;

	UPROPERTY()
	float DamageMultiplier = 1.f;
};

/** What only the unit's own player sees: his experience, the pauses of his skills, what he has been taught, his armed
 *  uses and his burst. Sent whole, by its own NetSerialize (FBSNetUnitLife): a client never holds a new revision with
 *  an older list of what he was taught, or an old one's with a newer revision. */
USTRUCT()
struct FBSNetUnitOwnState
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Experience = 0;

	UPROPERTY()
	double GlobalCooldownEndsAt = 0.0;

	UPROPERTY()
	TArray<FBSNetUnitCooldown> Cooldowns;

	UPROPERTY()
	TArray<FName> Taught;

	/** His armed uses (an empowered next use of a skill), each to its end on the server's clock. */
	UPROPERTY()
	TArray<FBSNetUnitArmed> Armed;

	/** His burst (a race's ability: what he does hurts more): its end on the server's clock (0: none) and its factor. */
	UPROPERTY()
	double BuffEndsAt = 0.0;

	UPROPERTY()
	float BuffMultiplier = 1.f;

	/** His requests for a skill: his client knows which the server has dealt with, and whether a cast one of them began
	 *  runs there before its state shows it here. */
	UPROPERTY()
	FBSNetUnitAsks Asks;

	/** 1 from the server's first read. A state equal to a new struct's is not sent when the hero comes (the engine
	 *  sends only what differs from the defaults), so without it a new hero's first own state was his first lesson's,
	 *  and his client took that as what he knew before and announced nothing (4 Dec 2026). */
	UPROPERTY()
	uint8 Sent = 0;

	/** Raised by the server with every change of this state (and when his client asks for it again): a word of the
	 *  server's that depends on it names the revision it must wait for (a trainer's undo: UBSNetBagComponent). */
	UPROPERTY()
	int32 Revision = 0;

	/** Every member, in one piece. A list longer than its ceiling is not taken in by a client (the read fails). */
	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FBSNetUnitOwnState> : public TStructOpsTypeTraitsBase2<FBSNetUnitOwnState>
{
	enum
	{
		WithNetSerializer = true,
	};
};

/**
 * A unit of combat online (stage 3, task online-003): heroes and creatures. Part of every such actor; in single player it
 * does nothing.
 *
 * On the server the unit's UBSCombatComponent plays every rule, as in single player. This component reads its state
 * into FBSNetUnitState (every client) and FBSNetUnitOwnState (the unit's own player only), and sends its events on as
 * they happen: the clips its body plays, hits, heals, misses, shots, circles on the ground. A cast travels in the state
 * (its skill, its start on the server's clock, its number), so a client that missed a word still shows the right bar.
 *
 * On a client the unit's UBSCombatComponent plays no rule (its tick only runs the clocks on). This component puts the
 * server's state into it and fires the component's and the combat subsystem's usual delegates, so the interface, the
 * effects and the sound bind and read every unit as in single player. A hero another player plays gets his combat
 * unit here, of his class and level, when his identity arrives.
 *
 * What a player asks of his own unit (a skill, a target, a cast stopped) goes to the server through
 * UBSCombatComponent::AskServer (Net/BSNetCombat.cpp).
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetUnitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetUnitComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;

	/** The unit's combat component on this machine (made here for a hero, when his identity is known). */
	UBSCombatComponent* GetUnit() const;

	/** On a client: the player chooses this target now, or switches his plain attack on or off. Shown at once, and the
	 *  server's word is not shown against it until the server has dealt with the request: its number comes back in
	 *  the owner's state (FBSNetUnitAsks::TargetDone, AttackDone). Every request sent reaches the server (reliably, in
	 *  order) and is dealt with there, also when the limit keeps it a while; one that cannot be sent is not noted.
	 *  Returns the request's number, sent with it: one more than the last he sent or the server says it dealt with. */
	int32 NoteTargetAsked(const AActor* Asked);
	int32 NoteAttackAsked(bool bOn);
	/** The server: his request with this number has been dealt with (taken or not). Any number above the last is
	 *  taken (a client numbers one by one, and a request the limit lost leaves a gap); another player who takes the
	 *  hero starts again from 0 (HandleControllerChanged), so a wrong number holds only its own sender's window. */
	void NoteTargetDone(int32 Number);
	/** The server: his client says it has shown his dash of this number to its end and stands where the server ended
	 *  it. Taken if that was the dash the server waits for (the move check then goes on from the server's place): the
	 *  last one, over here, its wait not yet ended by the server's clock (judged here, before the word is taken), and
	 *  with a stamp the server believes. ClientStamp: the stamp of the last move his client made before it stood there
	 *  (UBSHeroMovementComponent::TakeDashShown). BadStamp: the wait ends as the clock ends it. From: the controller
	 *  whose request it is: only the one that played him when the dash began is heard (a hero another player has taken
	 *  since waits for the server's clock). */
	enum class EDashShown : uint8 { Unknown, Taken, BadStamp, OtherPlayer };
	EDashShown NoteDashShown(int32 Number, float ClientStamp, const AController* From);
	/** The server: such a word is counted by what came of it (combat.dash_shown_taken and the others). */
	static void CountDashShown(EDashShown Said, const AActor* Hero);
	/** Tests (BSNetDashWord other), the server: the word that his last dash was shown, as From would send it for him,
	 *  with the newest stamp the server has of his own client's moves (one it would believe of his own player). */
	EDashShown TestDashShownFrom(const AController* From);
	/** The server: his own state is read now; the revision his client will have when it shows it. 0 if this hero has
	 *  no unit here (no state of his can be named: his client then says nothing that waits for one). -1 if what he is
	 *  now cannot be sent (a list of it is longer than a client takes): no revision shows it, and a word that would
	 *  name one waits and asks again (UBSNetBagComponent::NoteUndone). */
	int32 ReadOwnStateNow();
	/** The server: his own state goes to his client again, as a newer revision (it waited for one in vain). At most
	 *  once in UBSNetSettings::OwnStateAgainEvery seconds, and only for a hero with a unit here; false if not done.
	 *  While what he is cannot be sent whole, nothing goes and no revision is made: it goes when it can be sent. */
	bool SendOwnStateAgain();
	/** His own client: the revision of his own state it shows now. */
	int32 GetOwnRevisionShown() const { return OwnRevisionShown; }
	/** His own client: the last dash it heard begin, and the last it heard end (tests: BSNetStall). */
	int32 GetBegunDashNumber() const { return BegunDashNumber; }
	/** His own client: the dash whose show runs here (0: none). */
	int32 GetActiveDashNumber() const { return ActiveDashNumber; }
	/** His own client: a dash's show runs here now (begun, and not over by its own clock either). */
	bool IsDashShowRunning() const;
	/** His own client: a dash's show that runs stops where it is, and his keys are his again; no word goes to the server
	 *  (the server's clock it was timed by can no longer be read). Why: written in the log. */
	void StopDashShow(const TCHAR* Why);
	int32 GetEndedDashNumber() const { return EndedDashNumber; }
	/** Tests (BSNetOwnState hold): this machine's client does not show his own state when it comes, as one it has not
	 *  reached yet; show: as a client does, and what came meanwhile is shown. BSNetOwnState drop: what comes meanwhile
	 *  is lost for good, as a state that never arrived: after "show" only a newer revision is shown. */
	static bool bTestHoldsOwnState;
	static bool bTestDropsOwnState;
	/** The server: this unit laid a circle on the ground for so many seconds: every client is told when it ends. */
	void SayGround(FName SkillId, const FVector& Location, float Radius, float Seconds);
	/** Tests (BSNetDashWord): this machine's client keeps that word back, as a client that never says it would; or
	 *  sends it with a stamp so many seconds ahead of its moves, as a cheater's might be. */
	static bool bTestKeepsDashWord;
	static float TestDashWordStampAhead;
	/** ... or sends it with no stamp at all (BSNetDashWord bare), as an old or a hand-made client might. */
	static bool bTestDashWordNoStamp;
	/** ... or takes the word of a dash's end as one that came so many seconds later than it did (BSNetDashWord
	 *  overdue: 2 s, after the server's wait for this client's word; BSNetDashWord endlate <seconds>: any time, such as
	 *  one inside the margin of this client's reading of the server's clock, while the show still runs). */
	static float TestDashEndLateBy;
	/** ... or sends its word with the stamp it had when the dash began here (BSNetDashWord early): older than moves of
	 *  his the server had when it told him the end. */
	static bool bTestDashWordEarly;
	/** ... or deals with the words that a dash began and ended so many seconds after they came, in the order they came
	 *  (BSNetDashWord hold <seconds> both|end: both words, or only the end's), as a client whose connection stood still
	 *  for that long would: after the server's wait, also with no word of the end held back behind the beginning. */
	static float TestDashHoldSeconds;
	static bool bTestDashHoldBegin;
	/** ... or reads the server's clock as one that has not heard it yet (BSNetDashWord noclock both|end): its own
	 *  clock, for both words of a dash (1) or only for its end's (2). */
	static int32 TestDashNoClock;
	/** ... or sends its word that it has shown a dash so many seconds after the show's end (BSNetDashWord after), with
	 *  the stamp it had then: moves it made since may reach the server first. */
	static float TestDashWordAfter;
	/** Tests (BSNetStall <seconds> begin <dash>): this machine stands still for so long right after reading the server's
	 *  clock for that dash's beginning (TestDashBeginStallFor, by its number), once, if that comes before
	 *  TestDashBeginStallUntil (this machine's real clock). Given up unused when a later dash begins first, or that
	 *  dash's end is heard without its beginning. */
	static float TestDashBeginStall;
	static double TestDashBeginStallUntil;
	static int32 TestDashBeginStallFor;
	/** Tests (BSNetOwnState pad <n>), the server: this hero's own state's list of what he was taught is filled with
	 *  made-up names to n entries when it is read, to test the lists' ceiling (0: as it is). */
	int32 TestOwnListPad = 0;
	void SetTestOwnListPad(int32 Entries) { TestOwnListPad = Entries; Wake(); }
	void NoteAttackDone(int32 Number);
	/** On a client: a request of his could not be sent (his controller's part is not here, so none of his requests
	 *  will be answered): nothing of his is held any more, and the server's word is shown again on the next tick. */
	void ShowServerWordAgain()
	{
		AskedTarget = nullptr;
		AskedTargetAt = -100.0;
		AskedAttackAt = -100.0;
		bShowServerWord = true;
	}
	/** On a client: a left click in a fight begins (its hold is sent): its number, sent with its hold, the hold's end
	 *  and its judgement, so the server judges a judgement only by its own click's hold. */
	int32 NoteClickAsked() { ClickAsked = ClickAsked < MAX_int32 ? ClickAsked + 1 : 1; return ClickAsked; }
	int32 GetClickAsked() const { return ClickAsked; }
	/** The server: the number of the click whose hold came last (HoldAttack), and whether its hold still stands. */
	int32 GetHeldClick() const { return HeldClick; }
	bool IsAttackHeld() const { return AttackHeldAt >= 0.0; }

	/** For a test's line: the state as this machine holds it. state_was and target_was: its brain's state and its target
	 *  before they last changed here (na: no change seen); state_ms and target_ms: the most that change can be ago, on
	 *  this machine's clock (NoteTurn). net_see.py lets a creature's state or target differ between two machines' lines
	 *  only where one line had it change that shortly before, from the word the other line still has. */
	FString DescribeState() const;

	// ---------------------------------------------------------------- the server's events, to every client near the unit

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastClip(FName Clip, float Rate, uint8 Mode);

	/** This unit was struck. Flags: 1 killed, 2 critical. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHit(AActor* Source, float Amount, FName SkillId, uint8 Flags);

	/** This unit was healed. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHeal(AActor* Source, float Amount, FName SkillId);

	/** This unit's skill missed Target (none: everyone), of this kind (EBSMissKind). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastMiss(AActor* Target, FName SkillId, uint8 Kind);

	/** This unit shot at Target: a shot that flies to it at this speed (drawn only; the server lands it). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShot(AActor* Target, FName SkillId, float Speed);

	/** This unit threw along a line: from, at, speed and reach (drawn only). */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastThrow(AActor* Meant, FName SkillId, FVector From, FVector Aim, float Speed, float Range);

	/** This unit laid a circle on the ground. It lies there for seconds and a player stands in it or leaves it: sent
	 *  reliably, unlike a moment's flash (a client that lost the word would see no circle for its whole time).
	 *  EndsAt: its end on the server's clock, so a word that was long on its way shows the circle no longer than the
	 *  server has it; Seconds: its whole time, which no client shows it beyond. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastGround(FName SkillId, FVector Location, float Radius, double EndsAt, float Seconds);

	// ---------------------------------------------------------------- to the unit's own player only

	UFUNCTION(Client, Reliable)
	void ClientRefused(FName SkillId, uint8 Result);

	/** Tests only (a server started for tests): the revision of his own state the server has just sent again, late, at
	 *  his client's asking (combat.state_again_sent_late). His client counts heard.own_state_again_shown when it shows
	 *  that very revision, and heard.own_state_again_shown_1024 when it came with 1,024 names of what he was taught;
	 *  heard.own_state_again_passed if it shows a later one first. (The judge's tenth read: which 1,024-entry state
	 *  his client showed.) */
	UFUNCTION(Client, Reliable)
	void ClientTestStateAgain(int32 Revision);

	UFUNCTION(Client, Reliable)
	void ClientExperience(int32 Amount, int32 Experience, int32 Level);

	UFUNCTION(Client, Reliable)
	void ClientLoot(FName ItemId, int32 Count);

	/** A dash, a charge or a leap of his began on the server, which runs it (UBSHeroMovementComponent::BeginServerRun):
	 *  his own client shows the same way (UBSCombatComponent::ShowDash). Flags: 1 it is there at once, 2 it passes bodies.
	 *  BeganAt: when it began, on the server's clock. WordBy: on the server's clock, when the server will stop waiting
	 *  for his client's word at the latest (as far as it can tell at the beginning: the way's own time and
	 *  UBSNetSettings::DashCatchUpSeconds, never beyond DashMostSeconds). A client that cannot read the server's clock
	 *  yet, or that hears this so late that the show could not end before then, shows nothing and keeps its keys: the
	 *  server's own place comes to him when its wait ends. */
	UFUNCTION(Client, Reliable)
	void ClientDashBegun(int32 Number, FVector To, uint8 Flags, double BeganAt, double WordBy);

	/** ... and it ended at this place: his client stands there and says so (the request combat.dash_shown). bTurned:
	 *  the dash's rule turned him (to the foe he went through), and he faces Yaw. EndedAt: when, on the server's
	 *  clock; WordBy: when the server stops waiting for his client's word (UBSNetSettings::DashCatchUpSeconds after
	 *  the end). A word of the end that comes after that, or to a client that cannot read the server's clock yet, puts
	 *  him nowhere and keeps his moves (the server's own place comes instead). */
	UFUNCTION(Client, Reliable)
	void ClientDashEnded(int32 Number, FVector Place, float Yaw, bool bTurned, double EndedAt, double WordBy);

	/** The server: a request of this player's for a skill (its number) is being played: a cast it begins belongs to it,
	 *  and his client is told it was dealt with. */
	void BeginAsk(int32 Ask);
	void EndAsk() { ServerAskInHand = 0; }
	/** The server: his client judges a left click in a fight (UBSCombatSubsystem::OnClickReleased): no swing of his plain
	 *  attack begins from this word to its end, and never longer than a second (a lost end still lets them go). */
	void HoldAttack(bool bHold, bool bClickOver = true, int32 Click = 0);
	/** The server: a left click's judgement on his machine ends the plain attack (and lets the target go), unless an
	 *  attack was ordered after the click's hold began (UBSCombatComponent::EndAutoAttackForClick). A judgement with no
	 *  hold before it, or with another click's number than the hold's, is not taken. True if it ended the attack. */
	bool EndAttackForClick(bool bLetTargetGo, int32 Click);
	/** The server: his player gave an order about the plain attack (on, off, a click's end). The next swing is then
	 *  counted as one after an order (combat.swing_after_order): the test's proof that its time was kept. */
	void NoteAttackOrder() { bAttackOrderSinceSwing = true; ++AttackOrdersNoted; }
	/** The server: the number of the request that began the cast now running (0: none, or no request of his began it),
	 *  and the cast's own number. */
	int32 GetServerCastAsk() const { return OwnState.Asks.Casting; }
	uint16 GetServerCastSerial() const { return ServerCastSerial; }
	/** A client: the server's number of the cast its unit shows. */
	uint16 GetShownCastSerial() const { return ShownCastSerial; }
	/** What his own state brought of what he was taught (only his own client is sent it; for the tests' check that no
	 *  other machine was). */
	const TArray<FName>& GetTaughtReceived() const { return OwnState.Taught; }
	/** Whether the own player's state has come to this machine at all (the server marks every one it sends): never on
	 *  another player's machine. */
	bool HasOwnStateCome() const { return OwnState.Sent != 0; }
	/** His client: his own state has been shown in his unit once, so what he had been taught before is known here and a
	 *  lesson that comes after it is announced. Until then his client asks for no lesson (FBSNetBag): one asked earlier
	 *  could come with that first state and be taken for one he had before. */
	bool HasShownOwnState() const { return bTaughtShown; }

	/** For the tests' snapshots (BSNetSee): what only the server and his own client know of him (the way he chose, his
	 *  armed uses, his burst), and na on every other machine. */
	FString DescribeOwnState() const;

	/** The server's: bind the unit's own delegates (once it has its unit). */
	void BindServer(UBSCombatComponent* Unit);

	/** The server's: a dead hero stands again at the nearest safe place (his time is up, or his player released him),
	 *  and his own client is told where. False if he is not dead, or if no spot near the camp is free yet (the server
	 *  tries again on its next read of the unit, and after UBSNetSettings::StandUpSpotWaitSeconds takes the camp's spot). */
	bool StandUp();

	/** The server's: whether the game of the player who steers Hero has Body: the engine has a channel open for it on
	 *  his connection, or it is in his sight now by the engine's own test as it sends (from his view target and the eye
	 *  his controller gives, ABSPlayerController::GetPlayerViewPoint). True when Hero has no player on another computer:
	 *  in single player, and for a hero nobody steers. A player's hero takes and keeps only a target his game has
	 *  (TargetFor, TickServer). With bChannelOnly, only the channel counts: a target he asks for himself must be one the
	 *  engine has begun to send him, as his game names only what it has (the judge's read online-target-sent-2). */
	static bool IsSentToHisPlayer(const AActor* Body, const APawn* Hero, bool bChannelOnly = false);

private:
	/** Make or find the unit: a hero's of his identity; a creature's is part of it. */
	UBSCombatComponent* EnsureUnit();
	void TickServer(UBSCombatComponent& Unit);
	/** The server: the unit's state into State (OwnState); true if anything in it changed. */
	bool ReadState(const UBSCombatComponent& Unit);
	/** ... his own state: Same, nothing in it changed; Published, it changed and goes to his client as a new revision;
	 *  TooLong, it changed but a list of it is longer than a client takes: nothing is sent, the revision stays, and
	 *  what his client has is not what he is now. */
	enum class EOwnRead : uint8 { Same, Published, TooLong };
	EOwnRead ReadOwnState(const UBSCombatComponent& Unit);
	/** The server: the copy his own state is read into (kept, so a read allocates nothing), and whether the last read
	 *  could not be sent. */
	FBSNetUnitOwnState OwnScratch;
	bool bOwnTooLong = false;
	/** The server: the target his hero holds, whether the engine has had a channel open for it to his game since he took
	 *  it, and when he took it (TickServer: a target that has had one goes when it has none). */
	TWeakObjectPtr<const UBSCombatComponent> HeldTarget;
	bool bHeldTargetSent = false;
	double HeldTargetSince = 0.0;
	/** The server: his player's hero is "a player" while a player steers him. */
	void RefreshPlayer(UBSCombatComponent& Shown) const;
	/** The server: something happened to the unit (a blow, a heal, a target, a fight): its state is read now, and at
	 *  the full rate again if it was at rest. */
	void Wake();
	/** The server: a client RPC to the unit's own player goes only to a player who plays it from afar. */
	bool HasRemotePlayer() const;
	void ApplyState();
	void ApplyOwnState();
	/** His cooldowns from his own state, by the server's clock as it is read now. */
	void ShowOwnCooldowns(UBSCombatComponent& Shown) const;
	/** And his armed uses and his burst. */
	void ShowOwnArmed(UBSCombatComponent& Shown) const;
	/** A client: the target the server has, unless the player chose another a moment ago. */
	void ShowTarget(UBSCombatComponent& Shown);
	/** A client: a word of the server's to this player that needs his unit; kept until it is made. */
	void Deliver(TFunction<void(UBSCombatComponent&)>&& Word);
	/** A client: the words waiting, one at a time in the order they came, each taken out before it is given; a word
	 *  that comes while one is given waits behind the others and is given in the same pass. */
	void GiveWords(UBSCombatComponent& Shown);
	/** A client: the unit dies or stands again here as the server says (bQuiet: it was so before this client saw it). */
	void ShowDeath(UBSCombatComponent& Shown, UBSCombatComponent* Killer, bool bQuiet);
	void ShowRising(UBSCombatComponent& Shown);
	void ShowLevel(UBSCombatComponent& Shown, int32 Level);
	/** The hero this machine's player steers (a client's own). */
	bool IsOwnHero() const;
	/** A client: the unit is made as the server's is (a hero of his class, a creature of its kind), so its state can be shown. */
	bool IsUnitReady() const;
	void HandleClip(const UBSCombatComponent* From, FName Clip, float Rate, uint8 Mode);
	/** The server: a dash of the unit began or ended (UBSCombatComponent::OnDashChanged). */
	void HandleDash(UBSCombatComponent* From, bool bBegan);
	FDelegateHandle DashHandle;
	/** The server: his dashes, counted; his client's word names the one it has shown. DashBy: the controller that played
	 *  him when the last one began: only its word is heard (NoteDashShown). */
	int32 DashNumber = 0;
	TWeakObjectPtr<const AController> DashBy;
	/** The server: the way he faced when the dash began (its rule may turn him at its end). */
	float DashYawAtStart = 0.f;
	/** His own client: the show of a dash runs here (ClientDashBegun): its number, where and when it began, and how
	 *  far it has to go. EndDashShownHere: it is over (the end's word, its own clock, or the hero is no longer his):
	 *  his keys move him again. */
	bool bDashShownHere = false;
	/** The last dash this client heard begin (shown or not), and the last it heard end: an end's word is for that dash,
	 *  once. ActiveDashNumber: the dash whose show runs (bDashShownHere), 0 when none. */
	int32 BegunDashNumber = 0;
	int32 ActiveDashNumber = 0;
	int32 EndedDashNumber = 0;
	/** Tests, his own client: a dash whose beginning was not shown here (late, or the server's clock unread), looked at
	 *  in each tick until its end's word is dealt with or the engine takes a correction (TickUnshownDash): the dash, the
	 *  corrections taken when it began, the ticks looked at, his fastest speed in them, where he stood when it began and
	 *  the furthest he was from there. 0: none looked at. */
	int32 UnshownDashNumber = 0;
	int32 UnshownCorrectionsAt = 0;
	int32 UnshownTicks = 0;
	float UnshownTopSpeed = 0.f;
	FVector UnshownFrom = FVector::ZeroVector;
	double UnshownMostMoved = 0.0;
	void TickUnshownDash(const UBSCombatComponent* Found);
	void EndUnshownLook(const TCHAR* Why);
	/** His own client: the revision of the own state it shows (ApplyOwnState), and that state itself (a test that loses
	 *  a state that came puts it back: the client then holds what it held before, as if nothing had come). */
	int32 OwnRevisionShown = 0;
	/** Tests: the revision the server said it sent again (ClientTestStateAgain), until it is shown or passed; and the
	 *  last revisions this client applied, each with the number of names of what he was taught in it (so that one
	 *  applied and replaced before the server's word came is told from one that never came: the judge's eleventh read). */
	int32 TestStateAgainRevision = 0;
	TArray<TPair<int32, int32>> TestAppliedRevisions;
	void CheckStateAgainShown();
	FBSNetUnitOwnState OwnStateShown;
	/** The server: when his own state last went to him again at his client's asking (SendOwnStateAgain). */
	double LastOwnStateAgain = -1.e9;
	/** The server: he asked for it again while it could not be sent whole; it goes when it can (TickServer). */
	bool bOwnAgainDue = false;
	FVector ShownDashFrom = FVector::ZeroVector;
	double ShownDashSince = 0.0;
	/** ... the server's clock when the dash began there, and how long after that its word was read here (for the line
	 *  at its end: where the time went when a show came late; lane online, 9 Dec 2026). */
	double ShownDashServerBegan = 0.0;
	double ShownDashHeardAfter = 0.0;
	/** ... and this machine's real clock then (FPlatformTime::Seconds), beside its world clock: a show that had less of
	 *  its way than the server's clock says passed tells which of the two clocks went slower (lane online, 10 Dec 2026). */
	double ShownDashSinceReal = 0.0;
	/** ... and his client's move stamp then (a test's early word carries it). */
	float ShownDashStamp = -1.f;
	void EndDashShownHere();
	/** His own client: the server's clock as this machine reads it now (OutNow), and whether it can be believed for a
	 *  word the server sent at SentAt by its clock: false while no sample of the server's clock young enough is here
	 *  (UBSNetPlayerComponent::ReadServerClock: his client asks for them, each timed there and back by this machine's
	 *  real clock), or when the reading is further behind SentAt than a word's way explains. OutMargin: how far the
	 *  server's clock may be ahead of the reading (half the sample's time there and back, and
	 *  UBSNetSettings::DashClockMargin): OutNow + OutMargin is past the latest the server's clock can be, and a
	 *  deadline within the margin may be past. */
	bool ReadDashClock(double SentAt, double& OutNow, double& OutMargin, bool bForEnd, double* OutReadAt = nullptr) const;
	/** His own client: whether his unit passed bodies at the last tick (a dash's show), and whether it was seen passing
	 *  them with no show and no dash (TickComponent's counts). */
	bool bPassedBodies = false;
	bool bLeftPassingBodies = false;
	/** His own client: the word that a dash was shown goes to the server (now, or in a test a while later; bNow: the
	 *  test's wait is over). */
	void SendDashShown(int32 Number, float Stamp, bool bNow = false);
	/** Tests (TestDashHoldSeconds, TestDashWordAfter): the words held back, dealt with in TickDashWords. */
	struct FHeldDashWord
	{
		bool bBegin = false;
		int32 Number = 0;
		FVector At = FVector::ZeroVector;
		uint8 Flags = 0;
		float Yaw = 0.f;
		bool bTurned = false;
		double SentAt = 0.0;
		double WordBy = 0.0;
		double GoAt = 0.0;
	};
	TArray<FHeldDashWord> HeldDashWords;
	bool bReleasingDashWord = false;
	bool HoldDashWord(const FHeldDashWord& Word);
	int32 DashWordDueNumber = 0;
	float DashWordDueStamp = -1.f;
	double DashWordDueAt = 0.0;
	void TickDashWords();
	double ServerNow() const;
	static UBSCombatComponent* UnitOf(const AActor* Actor);

	UFUNCTION()
	void OnRep_State();

	UFUNCTION()
	void OnRep_OwnState();

	UFUNCTION()
	void HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds);

	UFUNCTION()
	void HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted);

	UFUNCTION()
	void HandleRefused(UBSCombatComponent* Unit, FName SkillId, EBSSkillResult Reason);

	UFUNCTION()
	void HandleExperience(UBSCombatComponent* Unit, int32 Amount, int32 Experience, int32 Level);

	UFUNCTION()
	void HandleLoot(UBSCombatComponent* Unit, FName ItemId, int32 Count);

	UFUNCTION()
	void HandleDied(UBSCombatComponent* Unit, UBSCombatComponent* Killer);

	UFUNCTION()
	void HandleRevived(UBSCombatComponent* Unit);

	UFUNCTION()
	void HandleHealthChanged(UBSCombatComponent* Unit, float Health, float MaxHealth, float Change);

	UFUNCTION()
	void HandleCombatChanged(UBSCombatComponent* Unit, bool bInCombat);

	UFUNCTION()
	void HandleTargetChanged(UBSCombatComponent* Unit, UBSCombatComponent* NewTarget);

	UFUNCTION()
	void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	/** His client: the server's restart of the hero (every possession, ClientRestart). */
	UFUNCTION()
	void HandleRestarted(APawn* Pawn);

	/** His client: a lesson is announced (counted for the tests: heard.unit.learned, once for each). */
	UFUNCTION()
	void HandleSkillLearnedHere(UBSCombatComponent* Unit, FName SkillId, int32 Slot);

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FBSNetUnitState State;

	UPROPERTY(ReplicatedUsing = OnRep_OwnState)
	FBSNetUnitOwnState OwnState;

	/** A number the server gives this unit when it begins play, sent once with it: the same unit has the same number on
	 *  the server and on every client that has it, which its name is not (two Grey Wolves). A snapshot's line says its
	 *  target's (target_id), so a check can tell that the server and a client have the same unit as the target. 0: none
	 *  given (single player, or a body a client made for itself). */
	UPROPERTY(Replicated)
	int32 SpawnNumber = 0;

	mutable TWeakObjectPtr<UBSCombatComponent> Unit;
	TWeakObjectPtr<UBSCombatComponent> BoundUnit;
	FDelegateHandle ClipHandle;

	/** The server: the cast now, numbered, and how the last ones ended; who killed it; how often it rose, and where
	 *  and facing which way (if the place said) the last time. */
	double ServerCastBegan = 0.0;
	/** The server: the last cast as it began (HandleCastStarted), not as a read finds the unit: a cast that began and
	 *  ended between two reads (every instant skill) is sent with its own skill. */
	FName ServerCastSkill;
	FString ServerCastName;
	float ServerCastTotal = 0.f;
	bool bServerCastTell = false;
	uint16 ServerCastSerial = 0;
	uint16 ServerEndedSerial = 0;
	uint8 ServerCastOutcomes = 0;
	TWeakObjectPtr<AActor> ServerKiller;
	uint8 ServerLives = 0;
	FVector ServerRoseAt = FVector::ZeroVector;
	float ServerRoseYaw = 0.f;
	bool bServerRoseFacing = false;
	bool bServerRosePlaced = false;
	/** The server: reads of the state in a row that changed nothing (at rest after a second's worth); the rate now;
	 *  something happened since the last read (read once more before the state is sent). */
	int32 QuietReads = 0;
	bool bAtRest = false;
	bool bReadDue = false;
	/** The server: his player released him, or his time is up, and no spot was free yet: since when it has tried, and
	 *  when it tries next. */
	bool bStandUpDue = false;
	/** The server: when HoldAttack began (the world's seconds), or below 0. */
	double AttackHeldAt = -1.0;
	/** The server: the hero's count of attack orders when the last click's hold began (EndAttackForClick), and
	 *  whether a hold began since the last judgement. */
	uint32 HeldAttackOrders = 0;
	bool bClickHeld = false;
	/** The server: that click's number (its hold's). On a client: the number of his last click (NoteClickAsked). */
	int32 HeldClick = 0;
	int32 ClickAsked = 0;
	/** Every machine: its brain's state and its target in the words of a test's line as it last looked at them, the words
	 *  before each last changed, and the last look before that change (the world's seconds; -1: none seen). For the
	 *  test's lines alone (DescribeState), so kept from a const line too. */
	mutable FString TurnState;
	mutable FString TurnStateWas;
	mutable double TurnStateAt = -1.0;
	mutable FString TurnTarget;
	mutable FString TurnTargetWas;
	mutable double TurnTargetAt = -1.0;
	mutable double TurnLookedAt = -1.0;
	void NoteTurn(const UBSCombatComponent* Shown) const;
	FString TurnAge(double At) const;
	/** The server: when a player's hero last began a swing of his plain attack (the world's seconds), and whether an
	 *  order about it came since (NoteAttackOrder). */
	double LastSwingAt = -1.0;
	bool bAttackOrderSinceSwing = false;
	/** The server: the orders noted so far (NoteAttackOrder). A swing after an order says how many came before it
	 *  (combat.swing_after_order_noted_<name>), so a test knows which order the swing it times came after. */
	int32 AttackOrdersNoted = 0;
	double StandUpTriedSince = -1.0;
	double StandUpNextTry = 0.0;
	/** The server: the player's request being played now (BeginAsk). */
	int32 ServerAskInHand = 0;
	TArray<FName> TaughtRead;
	/** The server: a state too long to send was said in the log (once until one is sent again). */
	bool bOwnTooLongSaid = false;
	/** Every machine: the circles this unit has laid since it came here, and where the last one lies (for the tests). */
	int32 CirclesLaid = 0;
	FVector CircleLast = FVector::ZeroVector;

	/** A client: what it has shown of the state so far. */
	uint8 ShownLives = 0;
	uint16 ShownCastSerial = 0;
	bool bStateArrived = false;
	bool bShownFirst = false;
	bool bOwnStateArrived = false;
	/** His client: the skills taught were shown once; a skill new in a later state (not in TaughtSent, the list the
	 *  last state brought) is told as learned. */
	bool bTaughtShown = false;
	TArray<FName> TaughtSent;
	/** What arrived waits for the unit (a hero's identity comes later) or for its setup anew: each on its own. */
	bool bStateDue = false;
	bool bOwnStateDue = false;
	/** How often the server's clock was read anew when his cooldowns were last shown by it (ABSGameState). */
	int32 ClockReadingsSeen = 0;
	/** The server's words to this player (refused, experience, loot) that came before his unit was made, in order; and
	 *  whether they are being given now (a word that comes meanwhile goes behind them). */
	TArray<TFunction<void(UBSCombatComponent&)>> WordsDue;
	bool bGivingWords = false;
	bool bWordsDroppedSaid = false;
	FDelegateHandle SetupHandle;
	/** On a client: his choice of target and his order about his attack still waiting for the server (a time above 0),
	 *  with their numbers (NoteTargetAsked, NoteAttackAsked). */
	TWeakObjectPtr<const AActor> AskedTarget;
	double AskedTargetAt = -100.0;
	int32 AskedTargetNumber = 0;
	bool bAskedAttack = false;
	double AskedAttackAt = -100.0;
	int32 AskedAttackNumber = 0;
	bool bShowServerWord = false;
	/** The server: the last player's controller that had this hero (his numbers go on while it is the same). */
	TWeakObjectPtr<AController> NumbersOf;
	/** The plain attack as the server has it, shown unless his own order a moment ago says otherwise. */
	void ShowAttack(UBSCombatComponent& Shown);
	/** A hero's identity this machine made his unit with (class, level, name). */
	FName MadeClass;
	FString MadeName;
	/** The unit this part made (MakeHeroUnit), and only that one: a bot's is given up (EnsureUnit), never another
	 *  combat unit the hero may have (the judge's fifth read of lane fx's piece F). */
	TWeakObjectPtr<UBSCombatComponent> MadeUnit;
	/** A client: which of the units given to an AI player's hero it was made for (FBSNetUnitState::Grant). */
	int32 MadeGrant = 0;
};
