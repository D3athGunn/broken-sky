#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "BSAIPlayerTypes.h"
#include "BSAIPlayerController.generated.h"

class ACharacter;
class IBSHeroPawn;
class UBSMountComponent;

/**
 * The controller of one AI player's body. It knows how to drive one hero: run in a direction, stand and
 * face something, slide along with no physics when far away. Where the hero goes and why is decided for
 * the whole crowd in one place (BSAIPlayerSubsystem), which calls this every frame; the controller has no
 * tick of its own.
 *
 * Animation reads the hero as it reads the player's (speed, mount). What only an AI player has is here:
 * its pose while standing (sitting, talking) and what it is doing.
 */
UCLASS()
class BROKENSKY_API ABSAIPlayerController : public AAIController
{
	GENERATED_BODY()

public:
	ABSAIPlayerController();

	/** The AI player's id in the population. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Player")
	int32 AIPlayerId = -1;

	/** Standing, sitting or talking, while the hero does not move. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Player")
	EBSAIPose Pose = EBSAIPose::Standing;

	UPROPERTY(BlueprintReadOnly, Category = "AI Player")
	EBSAIActivity Activity = EBSAIActivity::None;

	UPROPERTY(BlueprintReadOnly, Category = "AI Player")
	EBSAISimLevel Level = EBSAISimLevel::Full;

	/**
	 * The design's own word for what the hero does where it stands: stand, sit, look, dance, train, sell, fight,
	 * collect, queue, glide, sit_mounted, talk_to_npc, or a group scene's id (gb_fountain_dance). None on the way.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "AI Player")
	FName Word;

	/** His height against his body's own (the population's, from his id in the roster): the mesh keeps it whatever places it anew. */
	float BodyHeight = 1.f;

	/** His body, as a character and as a hero's body (null if what he possesses is no hero). */
	ACharacter* GetHero() const;
	IBSHeroPawn* GetHeroBody() const;

	/** Full: the hero ticks and its movement component moves it. Cheap: neither; PlaceKinematic moves it. */
	void SetSimLevel(EBSAISimLevel NewLevel);

	/** Run towards Direction (flat, any length) at Speed. The heading turns at TurnRate degrees a second. */
	void Drive(const FVector2D& Direction, float Speed, float TurnRate, float DeltaSeconds);

	/** Stand and turn to FaceYaw at TurnRate degrees a second. After a moment at rest the movement component sleeps. */
	void Stand(float FaceYaw, float TurnRate, float DeltaSeconds);

	/** Put the body with its feet at Feet, facing Yaw, moving at Velocity (for the animation). No physics. */
	void PlaceKinematic(const FVector& Feet, float Yaw, const FVector& Velocity);

	/**
	 * Between two placings of a body that is placed only so many times a second (the far, cheap level): eased every
	 * frame from where it was shown to the place it was last given, while somebody sees it. Without this a far rider
	 * moved in steps of half a metre twenty times a second, and the picture's motion blur smeared each step. It is never shown anywhere but between two places the game found for it. No physics, no trace.
	 */
	void CarryKinematic();

	/** Feet on the ground point under the capsule. */
	FVector GetFeet() const;

	float GetHeadingYaw() const { return HeadingYaw; }
	void SetHeadingYaw(float Yaw) { HeadingYaw = Yaw; }

	/** True while the movement component is awake. */
	bool IsPhysicsAwake() const { return bPhysicsAwake; }

	/** Put the movement component to sleep now (a hero carried along the glide path must not fall). */
	void SleepPhysics() { if (bPhysicsAwake) { SetPhysicsAwake(false); } }

	/**
	 * Play an emote's clip on the body (wave, bow, cheer ...; "dance" is three rounds of one of the two dances).
	 * Nothing on a body that sits, rides or moves, and nothing where there is no clip of that name (talk, dodge).
	 * Returns the seconds it takes, 0 if nothing plays.
	 */
	float PlayEmote(FName Emote);

	/** True while the body is seated or on its way down, on the ground or on a seat of the level. */
	bool IsSeated() const { return SitPhase != ESitPhase::None || SeatPhase != ESeatPhase::None || bSitsOnline; }
	/** On a dedicated server, which plays no clip of sitting on his body: he sits on the ground by his hero's emote
	 *  (UBSAIPlayerSubsystem::ServerSit). Never set in single player. */
	bool bSitsOnline = false;

	// ---- a seat of the level (a bench, the fountain's ring): the clips the player's hero sits with

	/**
	 * The population's word: he is to sit on this seat (the point on the ground where the body stands and sits, the way
	 * it faces, the seat's top above that ground), or on none. He goes down once Pose says Sitting, and rises when
	 * it no longer does or the seat is taken from him.
	 */
	void SetSeat(bool bOn, const FVector& Stand = FVector::ZeroVector, float Yaw = 0.f, float Height = 0.f, FName Id = NAME_None);

	/** One frame of the seat: the last step onto its point, down, the loop, up. The population calls it every frame while HasSeatBusiness(). */
	void TickSeat(float DeltaSeconds);

	bool HasSeatBusiness() const { return bSeatWanted || SeatPhase != ESeatPhase::None; }

	/** On a seat of the level, from the last step onto it until he has risen. */
	bool IsOnSeat() const { return SeatPhase != ESeatPhase::None; }

	/** Down on the seat with the loop playing (not stepping onto it, going down or rising). */
	bool IsSeatedOnSeat() const { return SeatPhase == ESeatPhase::Seated; }

	/** How far the body is lifted now so that it sits on the seat's top (the quests' measure by stride). */
	float GetSeatLift() const { return SeatLift; }

	/** Where his head is now against where it was as he stood: his name plate goes with it. Zero off a seat. */
	const FVector& GetSeatPlateOffset() const { return SeatPlateOffset; }

	/** Off the seat at once, without the rising clip (he is moved, mounts, flies). */
	void LeaveSeatNow();

	// ---- gliding with the wing (the move lane's component flies him; this keeps his body awake for it at any level)

	/** While he flies the hero and his movement tick whatever the simulation level says; given back when he is down. */
	void SetFlying(bool bFlying);
	bool IsFlying() const { return bFlyingNow; }

	/**
	 * May his body be simulated cheap while the camera does not see it (FullUnseenRadius)? Not in the air, not on or
	 * at a seat or sitting, not getting on or off a mount: those hold their place or finish in full.
	 */
	bool MayGoCheapUnseen() const;

	/** True if his body mesh was drawn on the screen (its shadow alone does not count) within this many seconds. */
	bool WasOnScreen(float Seconds) const;

	/** What an AI player's body is set to as it is possessed: no camera at work, no blocking other heroes or setting off
	 *  triggers, posed only when drawn and less often far away. A joined client does it for the bodies the server sends. */
	static void PrepareBody(ACharacter& Hero);

	/** The design's word for dancing where it stands: "dance", or a group scene of dancing (gb_fountain_dance). */
	static bool IsDanceWord(FName Word);

protected:
	virtual void OnPossess(APawn* InPawn) override;

private:
	void SetPhysicsAwake(bool bAwake);

	/**
	 * The body's whole-body clips follow what the controller knows: seated while Pose is Sitting and it stands
	 * still on foot (down with SitDown, the loop Sit, up with SitUp), dancing while Word says so, and an emote's
	 * clip let go when it sets off. Called from Drive, Stand and PlaceKinematic, so once a frame.
	 */
	void SyncBody(bool bMoving, float DeltaSeconds);

	enum class ESitPhase : uint8 { None, GoingDown, Seated };
	ESitPhase SitPhase = ESitPhase::None;

	enum class ESeatPhase : uint8 { None, Easing, GoingDown, Seated, Rising };
	ESeatPhase SeatPhase = ESeatPhase::None;
	bool bSeatWanted = false;
	/** The seat's name in the quests' table: what a server tells the clients. */
	FName SeatName;
	FVector SeatStand = FVector::ZeroVector;
	/** Where his rise ends: the step off the seat's point, tested for room once before he steps (piece E5). */
	FVector SeatExit = FVector::ZeroVector;
	bool bSeatExitKnown = false;
	float SeatYaw = 0.f;
	float SeatHeight = 0.f;
	float SeatLeft = 0.f;
	float SeatTotal = 1.f;
	float SeatLift = 0.f;
	/** The mesh's place on the capsule before he sat, and the head's place over the capsule's middle as he stood. */
	FVector SeatMeshRest = FVector::ZeroVector;
	FVector SeatHeadRest = FVector::ZeroVector;
	bool bSeatHeadKnown = false;
	FVector SeatPlateOffset = FVector::ZeroVector;
	void EndSeat(bool bStopClip);
	/** On a dedicated server: every client is told that he is on his seat, or off it (bRise: he gets up from it), by the
	 *  hero's seat component. Nothing in single player, whose own clips show it. */
	void TellSeat(bool bOn, bool bRise = false);
	void HoldSeat(ACharacter* Hero, float Lift);

	bool bFlyingNow = false;
	float SitLeft = 0.f;
	/** Seconds an emote's or the rising clip has still to play. */
	float EmoteLeft = 0.f;
	bool bDancing = false;
	bool bDanceTried = false;
	/** False until the first frame: one who comes into the world seated is seated at once, without sitting down. */
	bool bBodySynced = false;

	float HeadingYaw = 0.f;

	/** The last kinematic placing: when; where the body was shown then and where it was given to be; the time it is eased there in (0: it is there). */
	FVector KinFrom = FVector::ZeroVector;
	FVector KinTo = FVector::ZeroVector;
	/** Where the placing or the easing last put his feet: a body found elsewhere was moved by another hand, and is placed anew. */
	FVector KinWrote = FVector(1.e9);
	double KinAt = -1.e9;
	double KinGap = 0.0;
	float RestSeconds = 0.f;
	bool bPhysicsAwake = true;

	/** The hero's mount component, found when he is possessed (asked every frame); another body's is looked up. */
	TWeakObjectPtr<UBSMountComponent> HeroMount;
	const UBSMountComponent* HeroMountOf(const AActor* Hero) const;
};
