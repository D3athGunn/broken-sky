#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BSCombatTypes.h"
#include "BSCombatBrain.h"
#include "BSCreature.generated.h"

class IBSActionAnimator;
class UBSCombatComponent;
class UBSNetUnitComponent;
class UStaticMeshComponent;
struct FBSCreatureLook;

/** How a creature that was told to follow a unit stands with it. */
UENUM(BlueprintType)
enum class EBSFollowWay : uint8
{
	/** It comes after its leader, or stands beside him. */
	With,
	/** Its leader rides: it eats where it stands until he is on foot again. */
	WaitsForRider,
	/** Its leader is further ahead than it will go: it eats where it stands until he comes back for it. */
	Lost
};

/** One of a creature's abilities as this body plays it: the settings' row, the design's name and tell, its body's clip. */
struct FBSCreatureAbility
{
	FBSCreatureAbilityRow Row;
	FString Name;
	/** How long it shows what is coming (the clip's go_s where its body has the clip, else the design's tell_s). */
	float TellSeconds = 0.8f;
	/** From the tell's end to the blow (the clip's hit time less its go_s). */
	float HitDelay = 0.1f;
	/** The clip in its body's animation, by the clip's own name, and its length; none: its stance shows the tell. */
	FName Clip;
	float ClipSeconds = 0.f;
	/** A clip with no go_s of its own (a person's swing, a shot) is begun this long after the tell began, so that its blow's moment is the ability's; under zero: with the tell. */
	float ClipDelay = -1.f;
	float CooldownLeft = 0.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSCreatureStateChanged, ABSCreature*, Creature, EBSCreatureState, NewState);

/** Online (stage 3): what a client must know to make the server's creature its own way: its kind, home and coat. */
USTRUCT()
struct FBSCreatureNetKind
{
	GENERATED_BODY()

	UPROPERTY()
	FName Kind;

	UPROPERTY()
	FVector_NetQuantize Home = FVector::ZeroVector;

	UPROPERTY()
	float HomeRadius = 0.f;

	/** The coat of its look the server's body wears, counted from 1; 0: none (the mesh's own, tinted). */
	UPROPERTY()
	uint8 Coat = 0;

	/** Its level, where its camp has one of its own (a pack of the far meadows, a quest's ambush); 0: the kind's. */
	UPROPERTY()
	uint8 Level = 0;
};

/** Online (stage 3): what the server's creature does now, for a client's body to show (its stance, an ability's phase). */
USTRUCT()
struct FBSCreatureNetShow
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 State = 0;

	UPROPERTY()
	FName Stance;

	UPROPERTY()
	uint8 RushPhase = 0;

	UPROPERTY()
	uint8 AbilityPhase = 0;

	UPROPERTY()
	FName Ability;

	/** How many times it has howled (wolf-001), so a client hears each howl once. */
	UPROPERTY()
	uint8 Howls = 0;

	/** How many blows each of its abilities has landed (TickAbility), in the order of its kind's abilities (counts that
	 *  wrap), so a client shows each blow once: an ability whose blow fells its target is over on the server's next
	 *  frame, and a client may never see its phase after the blow. One ability's count is never taken for another's,
	 *  also when blows of two abilities come in one word. */
	UPROPERTY()
	TArray<uint8> Blows;

	/** A walk with a start and a stop of its own (the demon's): the piece it is in (EBSGaitPiece), a number that goes
	 *  up with every new piece (never 0 once it has walked), whether a stop was entered at its second step, and where
	 *  the body stood when the piece began (a client counts its ground from there). */
	UPROPERTY()
	uint8 Gait = 0;

	UPROPERTY()
	uint8 GaitSerial = 0;

	UPROPERTY()
	uint8 GaitShort = 0;

	UPROPERTY()
	FVector_NetQuantize GaitAt = FVector::ZeroVector;

	/** Not 0: no hero is near and it only walks, a step every so many hundredths of a second (TickWalksOnly, online piece OO).
	 *  A client eases it over such a step, and waits that long for the next word (HoldWithoutWord). */
	UPROPERTY()
	uint8 WalksOnly = 0;
};

/** The pieces of a walk that starts and stops with clips of its own (FBSGaitFacts). */
enum class EBSGaitPiece : uint8
{
	Still,
	Start,
	Walk,
	Stop
};

/**
 * A body whose walk has a start and a stop of its own (the demon's WalkStart and WalkStop, demon-001-fix-1): the two
 * clips, how far over the ground the body comes by each of their frames (mount_clips.json, "ground_cm"), and the walk
 * between them. All lengths are in the clips' own size (a scaled mesh walks that much further).
 */
struct FBSGaitFacts
{
	bool bHas = false;
	FName StartClip;
	FName StopClip;
	TArray<float> StartCm;
	TArray<float> StopCm;
	/** Beside them: how far to its right the body has gone by each frame (empty: straight on). */
	TArray<float> StartSide;
	TArray<float> StopSide;
	float Fps = 30.f;
	/** The feet that hold the floor while it stands and walks: four bones a leg, and the toe joint's standing height. */
	TArray<FName> Feet;
	float ToeRestCm = 0.f;
	/** The walk: the ground of one stride (two steps) and its speed. The left foot lands at the stride's start, the right at its middle. */
	float StrideCm = 0.f;
	float WalkSpeed = 0.f;
	/** Where the walk meets the stop's clip, as ground from the clip's start: when the left foot lands (the whole stop,
	 *  "long_s") and when the right foot lands (its second step alone, "short_s"). */
	float StopLongCm = 0.f;
	float StopShortCm = 0.f;

	float StartLength() const { return StartCm.Num() ? StartCm.Last() : 0.f; }
	float StopLength() const { return StopCm.Num() ? StopCm.Last() : 0.f; }
	/** The clip's own seconds at which the body has come this far, and how fast it goes there (cm a second). */
	static float SecondsAt(const TArray<float>& Way, float Fps, float Cm);
	static float SpeedAt(const TArray<float>& Way, float Fps, float Cm);
	/** How far to its right the body goes for each cm forward where it has come this far. */
	static float SideSlopeAt(const TArray<float>& Way, const TArray<float>& Side, float Cm);
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSCreatureFollowChanged, ABSCreature*, Creature, EBSFollowWay, Way);

/** What a test's watch counts of bodies sharing a place (BSCombatApartWatch, BSCombatApart). */
struct FBSApartStats
{
	bool bOn = false;
	/** A creature and a hero or an AI player: the deepest overlap seen, in cm, and between whom. */
	float Deepest = 0.f;
	FString DeepestWho;
	/** ...and the seconds they overlapped deeper than the settings' ApartCountDepth, summed over the pairs. */
	double DeepSeconds = 0.0;
	/** The same between two creatures. */
	float DeepestBeasts = 0.f;
	double DeepSecondsBeasts = 0.0;
	/** Seconds creatures had another body beside them, summed over the creatures. */
	double Seconds = 0.0;

	void Reset()
	{
		Deepest = 0.f;
		DeepestWho.Reset();
		DeepSeconds = 0.0;
		DeepestBeasts = 0.f;
		DeepSecondsBeasts = 0.0;
		Seconds = 0.0;
	}
};

/**
 * A creature of the zone: a body, a combat component and a small brain. It stands or strolls at its camp,
 * notices heroes by its radius and their level, chases and attacks, turns back at its leash and resets, dies
 * and lies there. What it is comes from design/creatures.json; how it looks until it has a mesh of its own
 * comes from a row in Config/DefaultGame.ini (UBSCombatSettings::CreatureLooks), a plain box with a nose if
 * there is no row. No NavMesh: it turns to where it wants to be and walks the way it faces.
 *
 * A body on a mount's skeleton is animated by UBSMountAnimInstance, which measures the creature's motion by
 * itself. The creature tells it a stance (GetStance: "Graze" at rest, "Alert" watching or warning, "Idle"
 * otherwise); the combat component tells it the flinch and the death.
 */
UCLASS()
class BROKENSKY_API ABSCreature : public ACharacter, public IBSCombatBrain
{
	GENERATED_BODY()

public:
	ABSCreature();

	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;

	/**
	 * Online, on the server: it is this hero's own (an animal his quest has him find and lead, the pack that comes out
	 * for it). Only his client is ever sent it, from before it is first sent, and only he and what else is his alone
	 * meet it: other heroes and the world's own creatures neither strike it, notice it nor stop for it (combat's
	 * SetOnlyFor), and it stops nobody. Player: the player it is for, named by what made it (his quest book's), not
	 * whoever has that hero at this moment. bLed: it goes with him, or was brought home by him (his client is told).
	 */
	void SetQuestHero(APawn* Hero, AController* Player, bool bLed);
	const APawn* GetQuestHero() const { return QuestHero; }
	/** It was made one hero's own, whether he is still there or not. */
	bool IsQuestOwned() const { return bQuestOwned; }
	/** How many of those who harmed it are gone and still on its list (a long run's count, online piece V). It sweeps them
	 *  when it next looks for a foe, and when it is home again. */
	int32 CountHarmOfGone() const;
	/** It goes with that hero, or was brought home by him. */
	bool IsQuestLed() const { return bQuestLed; }

	/** Make it a creature of this kind that lives at Home and strolls within HomeRadius of it. Call right after spawning. */
	void InitCreature(const FBSCreatureSpec& Spec, const FVector& Home, float HomeRadius);

	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual UBSCombatComponent* GetCombat() const override { return Combat; }

	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual EBSCreatureState GetState() const override { return State; }

	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual FName GetCreatureId() const override { return Spec.Id; }

	/** Where it lives: the point it strolls round and runs back to. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual FVector GetHome() const override { return HomePoint; }

	/** While it fights: None, or where it is in its rush. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual EBSRushPhase GetRushPhase() const override { return RushPhase; }

	/** While it fights: None, or where it is in an ability that is no rush (Tell; Rush from the tell's end to the blow; Recover). */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual EBSRushPhase GetAbilityPhase() const override { return AbilityPhase; }
	virtual uint8 GetAbilityBlows(FName AbilityId) const override;

	/** The ability it shows or does now (a rush too), as the design names it; none when it does none. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual FName GetAbilityId() const override;

	/**
	 * Whoever plays for a hero asks this of every creature near him: true while Unit should move out of what this
	 * creature shows or does, and OutWay is the way to go (a unit vector on the ground): sideways out of a rush's
	 * or an ember's line, straight away from a tail's arc or a ring. It is the design's "answer" for each ability.
	 * bOutEitherSide: he stands on the line itself, so the other side (the opposite of OutWay) is as good.
	 */
	virtual bool GetDodge(const UBSCombatComponent* Unit, FVector& OutWay, bool* bOutEitherSide = nullptr) const override;

	/**
	 * In a fight and keeping a few steps off: another bites its hero already. It either waits its turn and does
	 * nothing, or is the one that engages him from there with a spit or a rush (IsEngaging).
	 */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual bool IsWaiting() const override { return State == EBSCreatureState::Fight && !bBites; }

	/** In a fight and one of the few that may do its hero harm now (biting, or from its distance). */
	UFUNCTION(BlueprintPure, Category = "Creature")
	virtual bool IsEngaging() const override { return State == EBSCreatureState::Fight && bEngages; }

	/** The other of its pair (the design's group "pairs"); set by the camp when both have bodies. */
	void SetMate(ABSCreature* InMate) { Mate = InMate; }

	/**
	 * A kind that howls (the design's "howls", wolf-001) howls after Delay seconds, if it is still at peace then: it
	 * stops where it is, lifts its head and howls for its clip's length. Its camp asks, while the sun stands low.
	 */
	void AskHowl(float Delay);

	/** It howls now (its clip is playing), and how many times it has howled since it was made: the sound hears each. */
	bool IsHowling() const { return HowlLeft > 0.f; }
	uint8 GetHowlCount() const { return HowlCount; }

	/** It fights this unit from now on, whatever it was doing (a test gathers a whole ground on one hero). */
	void EngageNow(UBSCombatComponent* Target)
	{
		if (!(State == EBSCreatureState::Fight && Foe.Get() == Target))
		{
			Engage(Target);
		}
	}

	/**
	 * Whom it turns on when its foe has fallen and nobody else has struck it or stands in its sight: asked of the script
	 * that made it (the demon's arena holds heroes further off than he would notice by himself). Unset, or nobody: it
	 * goes home. Where the rules run.
	 */
	TFunction<UBSCombatComponent*()> NextFoeOfScript;

	/** A test's own limit on how many fight one hero at once; under zero: the settings' MaxEngagers. */
	static int32 MaxEngagersOverride;

	/**
	 * Held by a script (demon-001: the demon kneels until his intro is over): while held it neither thinks, moves,
	 * strolls nor begins a fight, and its body shows what the script plays. Let go, it goes on from where it stands
	 * (UBSDemonSubsystem turns it on the heroes then). Where the rules run.
	 */
	void SetScriptHeld(bool bHeld);
	bool IsScriptHeld() const { return bScriptHeld; }
	/** Kinds held by their script from the moment they are made (InitCreature), until it lets them go. */
	static TSet<FName> KindsHeldAtBirth;

	/**
	 * Walk after this unit from now on: at its own walk (or Speed cm/s), up to NearDistance cm of it; where the unit
	 * rides, or is more than FarDistance ahead, it stops and eats until the unit comes back. Where it is becomes
	 * its home. False if it cannot follow now (dead, fighting, running home).
	 */
	UFUNCTION(BlueprintCallable, Category = "Creature")
	bool FollowUnit(UBSCombatComponent* Leader, float NearDistance = 250.f, float FarDistance = 4000.f, float Speed = 0.f);

	/** It follows nobody and lives where it stands. */
	UFUNCTION(BlueprintCallable, Category = "Creature")
	void StopFollowing();

	/** The unit it was told to follow, or null. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	UBSCombatComponent* GetFollowed() const { return Followed.Get(); }

	/** While it follows a unit: with it, waiting because it rides, or lost behind it. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	EBSFollowWay GetFollowWay() const { return FollowWay; }

	/** A follower stopped (its leader rides, or it is lost) or came again. The screen is told by UBSCreatureSubsystem::NoteFollower. */
	UPROPERTY(BlueprintAssignable, Category = "Creature")
	FBSCreatureFollowChanged OnFollowChanged;

	/** True if another body may push it aside now: alive, awake, not running home, not in the line of its rush. */
	virtual bool CanBePushed() const override;

	/** The gap to the nearest body beside it at its last tick (under zero: they overlap), and whose it is; 1e9 and null if none is near. */
	float GetNearestGap() const { return NearestGap; }
	const ACharacter* GetNearestBody() const { return NearestBody.Get(); }

	/** What a test's watch has counted. */
	static FBSApartStats Apart;

	/** The cost measures of UBSCombatSettings ("Creatures|Cost") on or off for every creature, for a test that compares. */
	static bool bSaving;

	/** Its body as the measures say now (called when a test switches them). */
	void ApplySaving();

	/** True while its movement is switched off: it stands and nobody is near. */
	bool IsStandingStill() const { return bStandsStill; }

	/** The server's word, also on a client: no hero is near and it only walks (online piece OO). */
	bool IsWalkingOnly() const { return NetShow.WalksOnly != 0; }

	/** Its tier (UBSCombatSettings::AwakeRadius): 0 awake, 1 slow (seen, nobody near), 2 asleep. */
	int32 GetTier() const { return static_cast<int32>(Tier); }

	/**
	 * The creatures' subsystem's look, with where the living heroes stand (null: not known, stay awake). Sets the tier
	 * from them, its state and whether it was drawn lately. A server draws nothing: there it is seen when one of Eyes is
	 * near enough (the players' heroes, no AI player's; UBSCombatSettings::ServerSeenRadius).
	 */
	void UpdateTier(const TArray<FVector>* Heroes, TArrayView<const FVector> Eyes);

	/** Seconds the creatures' brains have run and how many ticks that was, since the last status line (BSCreatures prints and clears them). */
	static double BrainSeconds;
	static int64 BrainTicks;
	/** The same for those that only walk on a server (TickWalksOnly, its step with it): bs.CreatureCost prints and clears them. */
	static double StepSeconds;
	static int64 StepTicks;

	/** "Graze", "Alert" or "Idle": what its body shows while it stands. */
	UFUNCTION(BlueprintPure, Category = "Creature")
	FName GetStance() const { return Stance; }

	/** The camp it belongs to: where it runs when struck is the far side of this. Call after InitCreature. */
	void SetCamp(const FVector& Centre, float Radius);

	/** True if it could run now: alive, at peace, with a body that is not held. */
	bool CanRun() const;

	/**
	 * Gallop to the far side of its camp, away from Threat, and live there. Place is its own spot beside the
	 * others of its herd, as an offset from where the herd goes. With a StopDistance it runs straight away from
	 * the threat instead, until it is that far from it (a timid creature). False if it cannot run now.
	 */
	bool RunFrom(const FVector& Threat, const FVector& Place = FVector::ZeroVector, float StopDistance = 0.f);

	/** Gallop through these points in turn and live at the last one. False if it cannot run now. */
	bool RunAlong(const TArray<FVector>& Points);

	/** On a run away from something that struck it or its herd. */
	bool IsFleeing() const { return State == EBSCreatureState::Run && bFleeing; }

	/** For the log: what its body is made of and what animates it. */
	FString DescribeBody() const;

	UPROPERTY(BlueprintAssignable, Category = "Creature")
	FBSCreatureStateChanged OnStateChanged;

	static const TCHAR* StateWord(EBSCreatureState InState);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature")
	TObjectPtr<UBSCombatComponent> Combat;

	/** The plain body until the kind has a mesh: a box with a nose that shows where it faces. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature|Stand-in")
	TObjectPtr<UStaticMeshComponent> StandInBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature|Stand-in")
	TObjectPtr<UStaticMeshComponent> StandInNose;

	/** Online: its combat as the clients see it (UBSNetUnitComponent). Does nothing in single player. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Creature")
	TObjectPtr<UBSNetUnitComponent> NetUnit;

private:
	// ---- online (stage 3): the server's creature, shown by a client
	UPROPERTY(ReplicatedUsing = OnRep_NetKind)
	FBSCreatureNetKind NetKind;
	UPROPERTY(ReplicatedUsing = OnRep_QuestHero)
	TObjectPtr<APawn> QuestHero;
	UPROPERTY(Replicated)
	bool bQuestLed = false;
	/** On the server: it was given a hero (SetQuestHero). With him gone it is sent to nobody. */
	bool bQuestOwned = false;
	/** On the server: the player whose hero that was when it was given him. Only his connection is ever sent it: no
	 *  watcher of his hero, and nobody who has that body after him. */
	TWeakObjectPtr<AController> QuestPlayer;
	UFUNCTION()
	void OnRep_QuestHero();
	UPROPERTY(ReplicatedUsing = OnRep_NetShow)
	FBSCreatureNetShow NetShow;
	UFUNCTION()
	void OnRep_NetKind();
	UFUNCTION()
	void OnRep_NetShow();
	/** On a client: when the server last said where it is and how it goes. One that only walks says so at every step. */
	virtual void PostNetReceiveVelocity(const FVector& NewVelocity) override;
	double WordAt = 0.0;
	/** On a client: one that only walks, and whose next word is overdue, is carried on no further (WalkWordGrace). */
	void HoldWithoutWord();
	/** An ability's clip: played here, and on a dedicated server sent to the clients' bodies too. At the rate its body's
	 *  clips give it (ClipRates), which every machine reads from the same file. */
	bool PlayBeastClip(IBSActionAnimator* Beast, FName Clip, float BlendIn, float BlendOut, float PlayFor);
	/** Clips its body plays faster than they were made (mount_clips.json, "rate"). */
	TMap<FName, float> ClipRates;
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastBeastClip(FName Clip, float BlendIn, float BlendOut, float PlayFor);
	/** The coat its look gave it (an index into the look's coats), or none: the server's choice, which a client wears too. */
	int32 CoatPick = INDEX_NONE;

	/** A client: its kind came before the game's data could make it (OnRep_NetKind is tried again in Tick, at this time). */
	bool bNetKindDue = false;
	bool bNetKindDueSaid = false;
	double NetKindTryAt = 0.0;
	void HandleProvoked(UBSCombatComponent* By);

	UFUNCTION()
	void HandleDied(UBSCombatComponent* Unit, UBSCombatComponent* Killer);

	// ---- whom it fights (several heroes at it: the player and the AI players of his party)
	/** A blow took health from it: who has done how much to it in this fight. */
	UFUNCTION()
	void HandleHarm(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled);
	/**
	 * Whom it should fight now: a hero of its foe's side who guards near it draws it; else its foe, until another has
	 * done clearly more to it (the settings' FoeSwitchFactor and FoeSwitchMargin). With bFoeGone its foe has fallen or
	 * left: whoever has done most to it of those who still stand, else a hero within its sight. Null: nobody.
	 */
	UBSCombatComponent* PickFoe(bool bFoeGone);
	/** It turns on another in the middle of its fight; its turn at him is counted anew (each hero has his own one that bites). */
	void TurnOn(UBSCombatComponent* NewFoe, const TCHAR* Why);
	TMap<TWeakObjectPtr<UBSCombatComponent>, float> Harm;
	float FoeLookLeft = 0.f;

	void ApplyLook(const FBSCreatureLook* Look);
	/** The ground its body covers, from its mesh's box (or the row's own numbers), told to its unit. */
	void MeasureBody(const FBSCreatureLook* Look);
	/** What it does: all of Tick but the bodies beside it. */
	void TickBrain(float DeltaSeconds);
	/**
	 * Where its middle should be to bite its target from Stand cm: on the ring round the target, at its own bearing,
	 * or beside the others of its kind that are at the same target already or nearer to it (bOutShifted).
	 */
	FVector FoeSpot(const UBSCombatComponent* Target, float Stand, bool& bOutShifted) const;
	/** The characters within Beyond cm of its body, into NearBodies and NearUnits. */
	void LookForBodies(float Beyond);
	/** The bodies beside it: it gives way to one that is too near, so that no two share a place. */
	void TickApart(float DeltaSeconds);
	/** At its death: where its body must lie so that no living hero stands in it (the settings' DeadClearGap), and
	 *  the short slide there. */
	void BeginFallClear(const UBSCombatComponent* Killer);
	void TickFallClear(float DeltaSeconds);
	FVector FallClearFrom = FVector::ZeroVector;
	FVector FallClearTo = FVector::ZeroVector;
	float FallClearLeft = 0.f;
	float FallClearSeconds = 0.25f;

	/** A dead body on a slope: its mesh turned to the ground under it (the settings' DeadTiltMostDeg), on every
	 *  machine. The ground is asked for at its death and again when it moves; restored if it rises. */
	void TickLieOnGround(float DeltaSeconds);
	FTransform LieMeshRelative = FTransform::Identity;
	float LieFor = -1.f;
	bool bLieFound = false;
	bool bLieToldSettled = false;
	float LieRetryLeft = 0.f;
	FVector LieTracedAt = FVector::ZeroVector;
	FQuat LieTilt = FQuat::Identity;
	double LieMiddle = 0.0;

	/** What it holds, between blows and after a shot (the gear lane's: FBSCreatureHeld's bRest and AwayAfterShot). */
	void TickHeld(float DeltaSeconds);
	/** A shot left: a bolt on the crossbow is not seen until AwayAfterShot later (the next one is laid in). */
	void HeldShotLeaves();
	void SetState(EBSCreatureState NewState);
	void SetStance(FName NewStance);
	/** The run is over (or given up): it lives where it stands. */
	void Settle();
	/** It begins to show one of its abilities at Target. False if it cannot now. */
	bool BeginAbility(int32 Index, UBSCombatComponent* Target);
	/** The rush it has just made, once more (Grandmother Tusk's second). */
	bool BeginRushTell(UBSCombatComponent* Target);
	void TickRush(UBSCombatComponent* Target, float DeltaSeconds);
	/** Out of the rush, whatever part of it this was. */
	void EndRush();
	/** An ability that is no rush: the tell, the blow, the moment after. */
	void TickAbility(UBSCombatComponent* Target, float DeltaSeconds);
	void StrikeAbility(const FBSCreatureAbility& Ability, UBSCombatComponent* Target);
	void EndAbility();
	/** A call (the foreman's): those of the row's kinds that live near come and fight Target; the first of them strike beside the caller. */
	void CallCrew(const FBSCreatureAbility& Ability, UBSCombatComponent* Target);
	/**
	 * A kind that strikes from afar keeps off: it stays at its own distance when it is not its turn, and between its
	 * shots it backs away from a target that has come near, as far as it has room. True if this used the tick.
	 */
	bool TickKeepOff(UBSCombatComponent* Target, float TargetDistance, float DeltaSeconds);
	/** How many others fight Target and are at it (not waiting). */
	int32 CountEngagers(const UBSCombatComponent* Target, bool bBitersOnly = false) const;
	bool MayEngage(const UBSCombatComponent* Target) const;
	/** One of those that engage may go in and bite: fewer bite its hero than may. */
	bool MayBite(const UBSCombatComponent* Target) const;
	/** Not its turn: it keeps a few steps from its target and faces it. */
	void TickWaiting(UBSCombatComponent* Target, float DeltaSeconds);
	/** True if the step it is about to take leads into deep water (looked at a few times a second). */
	bool IsWaterAhead(float DeltaSeconds);
	/** A kind that follows another: after the nearest of that kind, away from its fights. True if this used the tick. */
	bool TickFollowKind(float DeltaSeconds);
	void Engage(UBSCombatComponent* Target);
	void GoHome();
	/** Walk or run towards a point; true when it is there. */
	bool MoveTowards(const FVector& Point, float Speed, float StopWithin, float DeltaSeconds);
	void TurnTowards(const FVector& Point, float DeltaSeconds);
	float NoticeRadius(float Base, const UBSCombatComponent* Hero) const;
	float FeetHeight() const;

	FBSCreatureSpec Spec;
	EBSCreatureState State = EBSCreatureState::Idle;
	FVector HomePoint = FVector::ZeroVector;
	float HomeRange = 800.f;
	FVector StrollPoint = FVector::ZeroVector;
	float IdleLeft = 2.f;
	float CrowdedFor = 0.f;
	float LookLeft = 0.f;
	TWeakObjectPtr<UBSCombatComponent> Foe;

	FName Stance = TEXT("Idle");
	float TurnRate = 540.f;
	float LyingHeight = 25.f;
	FVector CampCentre = FVector::ZeroVector;
	float CampRadius = 0.f;
	TArray<FVector> RunPoints;
	int32 RunIndex = 0;
	/** A run that takes longer than this met something in its way: it stops where it is. */
	float RunLeft = 0.f;
	/** How long it has stood still on a run: held by a rock, a fence, an edge it will not run off. */
	float StalledFor = 0.f;
	float WaryLeft = 0.f;
	bool bFleeing = false;

	// ---- cost
	enum class ETier : uint8 { Awake, Slow, Asleep };
	ETier Tier = ETier::Awake;
	/** Fights, chases, warns, runs, goes home, follows, lies dead or is followed: never slowed or asleep. */
	bool IsEngaged() const;
	void ApplyTier(ETier NewTier);
	void SetStandsStill(bool bStill);
	/** Its movement ticks, or it does not: the one place that switches it. */
	void SwitchMovement();
	/**
	 * The slow tier on a server (online piece OO): a few times a second, in one tick of its own. First the step that the
	 * players' games were told of the last time and have shown since, then what it wants, and the speed of the next step:
	 * so a game that carries its copy on with the speed it was told is where the server comes to. It looks for nobody (no
	 * hero is near) and keeps no distance but its capsule's.
	 */
	void TickWalksOnly(float DeltaSeconds);
	/** Its movement for this long, in one piece on the ground. */
	void StepLegs(float DeltaSeconds);
	bool bWalksOnly = false;
	/** When it last took a step of its own (StepLegs). */
	double SteppedAt = 0.0;
	/** The speed that its next step wants (TickWalksOnly), whatever it was told that it has. */
	FVector StepWants = FVector::ZeroVector;
	/** Its movement goes on (by its component's own tick, or by TickWalksOnly). */
	bool bMoves = true;
	bool bStandsStill = false;
	float StillLookLeft = 0.f;

	// ---- its body on the ground, and those beside it
	float BodyFront = 50.f;
	float BodyBack = 50.f;
	float BodyHalfWidth = 50.f;
	TArray<TWeakObjectPtr<ACharacter>> NearBodies;
	TArray<TWeakObjectPtr<UBSCombatComponent>> NearUnits;
	float ApartLookLeft = 0.f;
	float NearestGap = 1.e9f;
	TWeakObjectPtr<const ACharacter> NearestBody;
	/** In its place at its target: it stands and strikes until the target has stepped well away. */
	bool bAtFoe = false;
	/** One of a pack that waits its turn circles its foe: which way round, and when it turns (wolf-001). */
	float CircleSign = 1.f;
	float CircleTurnLeft = 0.f;
	/** A howl asked for (seconds until it begins; under zero: none), the howl's time left, how many it has howled, its
	 *  body's howl clip and that clip's length (wolf-001). */
	float HowlDelay = -1.f;
	float HowlLeft = 0.f;
	uint8 HowlCount = 0;
	/** The blows each of its abilities has struck, in the order of Abilities (told to the clients: FBSCreatureNetShow::Blows). */
	TArray<uint8> AbilityBlows;
	FName HowlClip;
	float HowlClipSeconds = 0.f;
	/** Its body's clip for looking round where it stops (the wolf's LookRound), and its length; none: it only stands. */
	FName LookClip;
	float LookClipSeconds = 0.f;
	/** A howl asked for or going on: true if it used the tick. */
	bool TickHowl(float DeltaSeconds);
	float FoeStalledFor = 0.f;
	float HeldShortLeft = 0.f;

	// ---- a walk with a start and a stop of its own (BSCreatureGait.cpp)
	FBSGaitFacts Gait;
	EBSGaitPiece GaitPiece = EBSGaitPiece::Still;
	/** The ground covered in this piece, in the clips' size; a stop entered at its second step begins GaitFromCm into its clip. */
	float GaitCm = 0.f;
	float GaitFromCm = 0.f;
	uint8 GaitSerial = 0;
	uint8 GaitSerialShown = 0;
	/** Where the body stood when this piece began (the server's; told to the clients). */
	FVector GaitAt = FVector::ZeroVector;
	FVector GaitLast = FVector::ZeroVector;
	bool bGaitLastKnown = false;
	/** A client: the server's next piece, taken when the body drawn here has come to where the server's began it (it
	 *  is drawn a little behind the server's: until then the piece before goes on), or after GaitNextFor ran out. */
	bool bGaitNextDue = false;
	EBSGaitPiece GaitNext = EBSGaitPiece::Still;
	FVector GaitNextAt = FVector::ZeroVector;
	bool bGaitNextShort = false;
	float GaitNextFor = 0.f;
	/** Where this machine draws the body: on a client its mesh glides between the server's words of its place. */
	FVector GetShownPlace() const;
	/** This tick its brain wants to walk on, and how far it still is to where it means to stand; it faces its way; its
	 *  brain wants it to stand as soon as its walk lets it (something else is due). */
	bool bGaitWanted = false;
	float GaitLeftCm = 0.f;
	/** How far short of that place its walk may end (it stops only where a foot lands, a stride apart). */
	float GaitSlackCm = 0.f;
	bool bGaitFacing = false;
	bool bGaitStopAsked = false;
	/** After a stop: this long yet its legs settle into its stance and nothing else begins. Held up by something: for how long. */
	float GaitRestLeft = 0.f;
	float GaitStalledFor = 0.f;
	bool bGaitShown = false;
	/** The animation that has been told this body's standing feet (told again when the mesh gets another). */
	TWeakObjectPtr<UAnimInstance> GaitFeetGivenTo;
	/** True while it walks or settles from a walk: no clip of an attack or an ability begins on it. */
	bool IsGaitBusy() const { return Gait.bHas && (GaitPiece != EBSGaitPiece::Still || GaitRestLeft > 0.f); }
	/** Its brain's wish to walk to a place this tick (the fight's chase): it turns to it, and TickGait walks it. */
	void GaitTowards(const FVector& Point, float LeftCm, float SlackCm, float DeltaSeconds);
	/** Where the rules run: the pieces follow each other by the ground covered, and the body is moved at each piece's own speed. */
	void TickGait(float DeltaSeconds);
	/** Every machine with a picture: the legs where the ground covered puts them. On a client the ground is counted here. */
	void ShowGait(float DeltaSeconds);
	void SetGaitPiece(EBSGaitPiece Piece, float Cm, float FromCm);
	/** A client: the server's piece begins on the body drawn here, its ground counted from where the server's began it. */
	void TakeGaitPiece(EBSGaitPiece Piece, const FVector& At, bool bShort);
	/** Stands at once, with no stop (a death, a script's hold, the way home). */
	void EndGait();

	// ---- a script's hold (SetScriptHeld), and an attack whose clip has several blows (the demon's)
	bool bScriptHeld = false;
	/** Its attack's clip's length (0: no clip of its body's own), and how long yet it stands in that clip and begins no ability. */
	float AttackClipSeconds = 0.f;
	float AbilityWaitLeft = 0.f;

	// ---- its abilities: the one it shows or does now, and where it is in it
	TArray<FBSCreatureAbility> Abilities;
	int32 ActiveAbility = INDEX_NONE;
	EBSRushPhase AbilityPhase = EBSRushPhase::None;
	float AbilityPhaseLeft = 0.f;
	/** Since the ability began (its clip began then too): the blow lands by this clock, so it lands on the frame its clip shows it. */
	float AbilityElapsed = 0.f;
	/** A sweep: the way its nose points when the tell is over. A spit: where its target stood then. */
	float AbilityYaw = 0.f;
	FVector AbilityAim = FVector::ZeroVector;
	/** How old the fight is. */
	float FightSeconds = 0.f;
	/** Until the ability's clip is begun (a clip that ends with the blow); under zero: nothing waits. */
	float AbilityClipLeft = -1.f;
	/** One that strikes from afar: it stands this long yet for the shot it has just made; whether there is room behind it (looked at a few times a second). */
	float ShotStandLeft = 0.f;
	float BackLookLeft = 0.f;
	bool bBackRoom = false;
	bool bBacking = false;
	/** A held piece that rests between blows or leaves with a shot: the piece, its row, how far it is at rest (0 to 1). */
	struct FHeldPiece
	{
		TWeakObjectPtr<UStaticMeshComponent> Piece;
		bool bRest = false;
		FVector GripLocation = FVector::ZeroVector;
		FVector RestLocation = FVector::ZeroVector;
		FQuat GripRotation = FQuat::Identity;
		FQuat RestRotation = FQuat::Identity;
		float RestSeconds = 0.35f;
		float GripSeconds = 0.12f;
		float AwayAfterShot = 0.f;
		float Rest = 1.f;
		float AwayLeft = 0.f;
	};
	TArray<FHeldPiece> HeldPieces;

	// ---- its turn at a hero, its mate, the water
	bool bEngages = true;
	bool bBites = true;
	bool bAtWait = false;
	float EngageLookLeft = 0.f;
	TWeakObjectPtr<ABSCreature> Mate;
	bool bWaterAhead = false;
	/** It faces where it wants to go and deep water is in the way. */
	bool bHeldByWater = false;
	float WaterLookLeft = 0.f;
	float WaterHeldFor = 0.f;

	// ---- its foe in its sight (online-a-001: bCreaturesNeedSight), looked at four times a second in a fight
	bool bSeesFoe = true;
	float SightLookLeft = 0.f;
	float UnseenFor = 0.f;
	/** Its plain attack strikes from afar (a reach beyond MeleeRangeMax): it shoots and does not come up to bite. */
	bool StrikesFromAfar() const;

	// ---- the rush
	EBSRushPhase RushPhase = EBSRushPhase::None;
	float RushPhaseLeft = 0.f;
	float RushStalledFor = 0.f;
	int32 RushesLeft = 0;
	FVector RushDirection = FVector::ForwardVector;
	FVector RushStart = FVector::ZeroVector;
	TArray<TWeakObjectPtr<UBSCombatComponent>> RushStruck;

	// ---- following
	TWeakObjectPtr<UBSCombatComponent> Followed;
	float FollowNear = 250.f;
	float FollowFar = 4000.f;
	float FollowSpeed = 0.f;
	EBSFollowWay FollowWay = EBSFollowWay::With;
	TWeakObjectPtr<ABSCreature> KindLeader;
	float KindLookLeft = 0.f;
	bool bScattered = false;
	/** What a stroll walks at: its walk, or faster after the one it follows. */
	float StrollSpeed = 0.f;
	/** What it last ran from: after the run it turns to look back at it. */
	FVector ThreatPoint = FVector::ZeroVector;
	bool bLookBack = false;
	/** The stance waits for the body's animation instance, which is not there in the frame the body is made. */
	bool bStanceDue = false;
};
