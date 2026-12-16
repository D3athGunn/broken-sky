#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSHandReach.h"
#include "BSHandWork.generated.h"

class ACharacter;
class UBSCombatComponent;
class USkeletalMeshComponent;

/** One of the clips of the hands' work: where it brings the hands on the reference body (Content/BrokenSky/Data/hand_work.json). */
struct FBSHandClip
{
	FName Clip;
	/** Left, right: the hand takes part, and its grasp at the contact: forward, to his right, up (centimetres). */
	bool bHand[2] = { false, false };
	FVector At[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** The middle of the hands that take part. */
	FVector Middle = FVector::ZeroVector;
	/** Half the way between the two hands across him (0 for one hand). */
	double Half = 0.0;
};

/** How a thing, an animal or a kind of place is taken (a row of hand_work.json, whose "about" says what each word means). */
struct FBSHandRow
{
	FName Id;
	FName Clip;
	double Up = 0.0;
	/** As high as the clip has it on his own body, held between these two. */
	bool bOwn = false;
	double OwnLow = 0.0;
	double OwnHigh = 0.0;
	double Edge = 0.0;
	FVector2D Box = FVector2D::ZeroVector;
	/** X, Y, the grip's height; W its edge. */
	TArray<FVector4d> Points;
	TArray<FVector2D> Line;
	TArray<FName> Bones;
	bool bTrace = false;
	/** Half the way between two hands; under zero: as the clip has it. */
	double Half = -1.0;
	/** He stays where he stands and his hand goes as far as the clip has it, towards the place. */
	bool bStay = false;
};

/** Where the thing is that the hands go to. */
struct FBSHandPlace
{
	/** Its foot and how it is turned (no scale: the rows' numbers are the thing's as it stands). */
	FTransform Foot;
	/** An animal's body, for a row with bones. */
	TWeakObjectPtr<const USkeletalMeshComponent> Body;

	FBSHandPlace() = default;
	explicit FBSHandPlace(const FVector& At, float Yaw = 0.f) : Foot(FRotator(0.f, Yaw, 0.f), At) {}
};

/** How the hands' work ended. */
enum class EBSHandEnd : uint8
{
	None,
	/** The clip played to its end. */
	Done,
	/** He moved, turned or jumped. */
	Moved,
	/** He was hit. */
	Hit,
	/** Something else has his body now: a cast, a blow, a mount, the water, his death. */
	Taken,
	/** Another thing was asked of him. */
	Again
};

/** A clip of the hands' work as the server sends it to every other player's machine. */
USTRUCT()
struct FBSNetHandsState
{
	GENERATED_BODY()

	/** None: it was ended before its time. */
	UPROPERTY()
	FName Clip;

	UPROPERTY()
	FVector_NetQuantize10 Left = FVector::ZeroVector;

	UPROPERTY()
	FVector_NetQuantize10 Right = FVector::ZeroVector;

	/** When he began, on the server's clock: a player who comes to see him later is not shown what is long over. */
	UPROPERTY()
	float At = 0.f;

	/** Counts up with every clip and every end. */
	UPROPERTY()
	uint8 Serial = 0;
};

/**
 * Online: the hands' work of a hero, seen by every other player. The server puts it on the hero when his client asks
 * ("hands.work"), and every other client plays the clip on its copy of him. His own client is not sent it. Made on the
 * server the first time, as a part of his hero; single player has none. (The seats go the same way: Quests/BSNetSeatComponent.h.)
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetHandsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetHandsComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The server: this hero's, made the first time it is asked for. */
	static UBSNetHandsComponent* Ensure(AActor* Hero);

	void Set(FName Clip, const FVector& Left, const FVector& Right);
	const FBSNetHandsState& GetState() const { return State; }

	/** The server: when his last one was taken (the world's seconds). */
	double TakenAt = -1.e9;

private:
	UFUNCTION()
	void OnRep_State();

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FBSNetHandsState State;
};

/**
 * The hero's hands at work in the world.
 *
 * The rules stay at the press, whoever's they are: the count, the item, the window, the server's word. Only what is SEEN
 * waits for the hand: the mushroom stands until his hand is on it. So nothing is later than it was, and a clip that is cut
 * short, or never plays, changes nothing but the look.
 *
 * His own hero (a local player's, in single player and on a joined client):
 *  - Arm before the use: is there a row, and can he do it now (on his feet, alive, not seated, not casting)? It asks while
 *    the thing still stands. Go after the use counted, or Disarm.
 *  - Too far from the thing for his arm, he takes a step up to it, at once; the clip begins as he comes to a stand.
 *  - Any key that moves or turns him, a jump, a hit, a cast or a blow ends it at once, with a short blend. What waited
 *    for the hand happens then.
 *  - On a mount, in a glide, in the water, or running with the key held: no clip, all as it was before.
 *  - Drawn weapons are put away for it (they would go through the thing and his knees) and taken out again if the fight
 *    still goes on.
 *
 * Another player's hero: his client asks the server as the clip begins, and every other machine plays it
 * (UBSNetHandsComponent), with the hands brought to the same places.
 */
UCLASS()
class BROKENSKY_API UBSHandWorkSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSHandWorkSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	static const FBSHandRow* FindRow(FName Row);
	static const FBSHandClip* FindClip(FName Clip);
	static const TMap<FName, FBSHandRow>& GetRows();

	// ---- His own hero

	/** Before the use: can this row's clip be played now? Nothing is seen yet. */
	bool Arm(ACharacter* Hero, FName Row, const FBSHandPlace& Place);
	bool IsArmed() const { return bArmed; }
	/** The use did not count. */
	void Disarm();
	/** The use counted: he begins. AtHand runs once: as the hand is on the thing, or when the clip is cut before that. */
	void Go(TFunction<void()> AtHand = nullptr);
	/** Both at once, for a place whose use cannot fail any more. */
	static bool Do(ACharacter* Hero, FName Row, const FBSHandPlace& Place);

	/** As this hero's hand is on what he reaches for now; at once if his hands are doing nothing (or his hand has been
	 *  there). For what is only seen or heard: a glow, a sound. His own hero or another's. */
	static void AtContact(const UObject* WorldContext, const AActor* Hero, TFunction<void()> What);

	/** He works now: on his way to the thing, or the clip plays. */
	bool IsWorking() const { return Own.Phase != EPhase::None; }
	/** His own hero's hand is on its way to this row's thing (pressed again, it is not begun again). */
	bool IsOnWayTo(FName Row) const { return IsWorking() && !Own.bContact && Own.Row == Row; }
	/** End his own hero's now (something else is to have his body). */
	void Cancel(EBSHandEnd Why = EBSHandEnd::Taken);

	// ---- The network

	/** A client: the server's word of another player's hero. */
	void ShowOthers(ACharacter* Hero, const FBSNetHandsState& State);

	// ---- For tests

	/** What the last work of a hero on this machine was like. */
	struct FReport
	{
		FString Hero;
		FName Row;
		FName Clip;
		EBSHandEnd End = EBSHandEnd::None;
		bool bPlayed = false;
		bool bContact = false;
		/** His bones were posed anew for the frames at the contact (drawn, or BSHandWorkPose 1): else nothing is known of
		 *  where his hands were. Frames: the frames measured, each posed anew; Stale: those that were not, and were not
		 *  measured (they would be of the pose a frame before, or of before the clip). */
		bool bPosed = false;
		int32 Frames = 0;
		int32 Stale = 0;
		/** Seconds from the press to the contact and to the end, and what of it was his step. */
		double ContactAfter = 0.0;
		double EndAfter = 0.0;
		double StepSeconds = 0.0;
		double StepCm = 0.0;
		/** How far each hand's grasp was from its place at the contact (under zero: that hand takes no part), and the
		 *  place's height over his soles. */
		double Off[2] = { -1.0, -1.0 };
		double GripUp = 0.0;
		/** The thing is this much farther than his arms go from where he stood (something was in the way of his step): his
		 *  hands go towards it as far as they can. */
		double ShortCm = 0.0;
		/** The farthest the boot that stands moved over the ground in the last fifth of a second to the contact. */
		double Slide = 0.0;
		/** The lowest fingertip's height over the ground he stands on while the clip played. */
		double LowestFinger = 1.e3;
		/** The lowest a knee came over the ground under it while the clip played: its joint less an eighth of his shin, the
		 *  knee's front (a knee that rests on the ground comes to about 0), and the lowest toe's joint over the ground under it. */
		double LowestKnee = 1.e3;
		double LowestToe = 1.e3;
		/** Which were measured at least once: 1 the left knee, 2 the right, 4 the left toe, 8 the right. */
		uint8 Sampled = 0;
#if !UE_BUILD_SHIPPING
		/** For the tests only (not in a public build). The farther required hand's distance on the measured frame nearest
		 *  the contact on the clip's own time (its Off are kept; a hand not found there counts 1000); on how many measured
		 *  frames a knee or a toe was not (no ground found under it, or no such bone). */
		double OffBoth = -1.0;
		int32 Unmeasured = 0;
		/** How far from the contact on the clip's own time the frame whose hands are kept was (under zero: none yet). */
		double ContactGap = -1.0;
		/** On another player's machine: the hero it was of (one who comes back is another), the number of his word that
		 *  began it and its time on the server's clock; and when
		 *  his word that it was cut short came after the clip had ended here, how long after (under zero: none came; on a
		 *  slow line it may), and how long after the word that began it the server sent it. */
		TWeakObjectPtr<const AActor> From;
		int32 Serial = 0;
		double WordAt = 0.0;
		double StopLate = -1.0;
		double CutAfter = -1.0;
#endif
		/** When it began (the press, or the word of another player's) and when it ended, on GetClock's clock. */
		double Began = 0.0;
		double At = 0.0;
	};
	const FReport* GetReport(const FString& HeroName) const;
	const FReport& GetOwnReport() const { return OwnReport; }
	/** How often his own hero began (tests: a press that plays nothing leaves it as it is). */
	int32 GetOwnCount() const { return OwnCount; }
	/** The clock FReport::At is in. */
	double GetClock() const { return Now; }
	/** The last press that armed nothing, and why. */
	const FString& GetLastRefusal() const { return LastRefusal; }
	/** Tests and films: the pose is the clip's alone, without the reach (to see what the reach does). */
	static bool bNoReach;

private:
	enum class EPhase : uint8 { None, Waiting, Stepping, Playing };

	/** A clip that plays on a hero here, his own's or another's. */
	struct FWork
	{
		TWeakObjectPtr<ACharacter> Hero;
		TWeakObjectPtr<UBSCombatComponent> Unit;
		FName Row;
		const FBSHandClip* Clip = nullptr;
		EPhase Phase = EPhase::None;
		FBSHandReachAsk Ask;
		bool bOwn = false;
		bool bContact = false;
		/** His weapons were in his hands and were put away for it. */
		bool bStowed = false;
		float LastHealth = 0.f;
		float LastWeight = 0.f;
		double ClipSeconds = 0.0;
		/** Where he stood as the clip began: put somewhere else since (the way back out of the arena), it is over. */
		FVector StoodAt = FVector::ZeroVector;
		/** The clip's clock by this machine's, in case its instance is not to be read. */
		double ClipTime = 0.0;
		double PressedAt = 0.0;
		/** How far what hangs on his back goes to its place for a run, as it was before this work (under zero: not asked yet). */
		float RunMost = -1.f;
		/** Another player's: the word of the server it came with (a word sent again is not played again). */
		int32 NetSerial = -1;
		/** One for each work: what waits for the hand may begin another in this one's place. */
		uint32 Id = 0;
		FVector Boots[2] = { FVector::ZeroVector, FVector::ZeroVector };
		bool bBoots = false;
		/** His bones' count of poses at the last measured frame (a frame measures only bones posed anew since). */
		uint32 Revision = 0;
		bool bRevision = false;
		TArray<TFunction<void()>> Waits;
		FReport Report;
	};

	bool CanBegin(const ACharacter* Hero, FString& OutWhy) const;
	/** Where the hands go for this row, as he stands now. */
	bool FindGrip(const ACharacter* Hero, const FBSHandRow& Row, const FBSHandClip& Clip, const FBSHandPlace& Place, FVector& OutGrip) const;
	/** The hands' places from the grip and the way he will face. */
	void SetHands(FBSHandReachAsk& Ask, const FBSHandClip& Clip, const FBSHandRow* Row, const FVector& At, float FaceYaw, double Scale) const;
	/** The ground under each toe as the clip begins, and the lowest its joint may come over it (FBSHandReachAsk::ToeFloor). */
	void SetFeet(FBSHandReachAsk& Ask, const ACharacter* Hero) const;
	/** A grip farther than his arms go from where he stands now is brought in to where they do. Returns by how much. */
	double HoldInReach(const ACharacter* Hero, const FBSHandRow& Row, const FBSHandClip& Clip, FVector& At) const;
	void TickOwn(float DeltaTime);
	/** From the press (or the moment the key came up): where he goes, and how he will face. False: there is no place to reach. */
	bool BeginStep(ACharacter* Hero);
	void BeginClip(FWork& Work);
	/** What hangs on his back stays on his back: its place for a run is off it, and he bends while that still eases out. */
	void HoldStowed(FWork& Work, float DeltaTime) const;
	/** While the other players' clips are gone through: what waited for their hands runs after (it may change that list). */
	bool bInOthers = false;
	TArray<TFunction<void()>> OthersWaits;
	/** One frame of a clip: the contact, the hit, the end. False when it is over. */
	bool TickClip(FWork& Work, float DeltaTime, EBSHandEnd& OutWhy);
	void Contact(FWork& Work);
	void Finish(FWork& Work, EBSHandEnd Why);
	/** For the tests (nothing in a public build): the frame's pose against the ground and, round the contact (the clip's
	 *  own time; bContactNow: the contact comes on this frame), the hands against their places. */
	void Measure(FWork& Work, double Time, bool bContactNow);
	void Serve(APawn* Pawn, const struct FBSNetArgs& Args);

	FWork Own;
	TArray<FWork> Others;

	bool bArmed = false;
	TWeakObjectPtr<ACharacter> ArmedHero;
	FName ArmedRow;
	FBSHandPlace ArmedPlace;
	TArray<TFunction<void()>> ArmedWaits;

	/** His way to the thing: the grip, how he faces it, how far from it he is to stand, and since when he steps. */
	FVector Grip = FVector::ZeroVector;
	FVector StepFrom = FVector::ZeroVector;
	float Yaw = 0.f;
	double Wanted = 0.0;
	double StepSince = 0.0;
	double Stall = 0.0;
	bool bBack = false;
	bool bLocked = false;

	uint32 NextId = 0;
	double Now = 0.0;
	TArray<FReport> Reports;
	FReport OwnReport;
	int32 OwnCount = 0;
	FString LastRefusal;
};
