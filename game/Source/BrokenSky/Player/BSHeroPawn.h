#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GameFramework/Character.h"
#include "BSTypes.h"
#include "BSHeroPawn.generated.h"

struct FBSClassGear;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBSHeroPawn : public UInterface
{
	GENERATED_BODY()
};

/**
 * What the other systems and the hero's own components ask of a hero's body (ABSHeroCharacter, and so the AI players'
 * bodies and the people's): its facing, its speed and stride, the seat, the camera's stretch, where the head looks, who
 * it is, and what it carries. Engine questions (where it is, its mesh, its movement) go to it as an ACharacter, and its
 * mount, glide, swim, worn and combat parts as components; this is the rest. Reached with Cast<IBSHeroPawn>(Actor).
 */
class BROKENSKY_API IBSHeroPawn
{
	GENERATED_BODY()

public:
	/** The actor as a hero's body: the character, if it has this interface; null for anything else (no hero). */
	static ACharacter* CharacterOf(AActor* Actor)
	{
		return Cast<IBSHeroPawn>(Actor) ? Cast<ACharacter>(Actor) : nullptr;
	}
	static const ACharacter* CharacterOf(const AActor* Actor)
	{
		return CharacterOf(const_cast<AActor*>(Actor));
	}

	/** A hero's name (its identity's), for the log; empty for an actor that is no hero. */
	static FString NameOf(const AActor* Actor)
	{
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(const_cast<AActor*>(Actor));
		return Body ? Body->GetIdentity().Name : FString();
	}

	// ---- Facing and moving

	/** The yaw the hero should face (and claim the steering by facing). */
	virtual void SetFacingYaw(float Yaw) = 0;
	virtual float GetFacingYaw() const = 0;

	/** Set the facing without claiming the steering (what turns a hero nobody steers by facing: the glide). */
	virtual void SyncFacingYaw(float Yaw) = 0;

	/** Move relative to the hero's own facing: forward and right in -1..1. */
	virtual void MoveByFacing(float Forward, float Right) = 0;

	/** What the keys asked of the legs in the last frame, forward and right, each -1 to 1. */
	virtual FVector2D GetMoveIntent() const = 0;

	/** Share of the on-foot key turn rate: 1 on foot, less on a mount. */
	virtual float GetTurnRateShare() const = 0;

	/** Top speed right now: on foot or on the mount. */
	virtual float GetTopSpeed() const = 0;

	/** Run speed on foot (the dev panel's speed changes it). */
	virtual float GetRunSpeed() const = 0;
	virtual void SetRunSpeed(float Speed) = 0;

	/** A factor on the run on foot from what he wears (the inventory sets it; 1: nothing worn changes it). A mount's and the swim's speeds are their own. */
	virtual float GetGearSpeedScale() const = 0;
	virtual void SetGearSpeedScale(float Scale) = 0;

	/** A factor on the mount's top speed from what he wears (an accessory's "mounted speed", acc-001; 1: none). */
	virtual float GetGearMountSpeedScale() const = 0;
	virtual void SetGearMountSpeedScale(float Scale) = 0;

	/** Degrees a second the facing changed over the last frame, right positive. */
	virtual float GetTurnRate() const = 0;

	/** This body's stride against the shared clips'. */
	virtual float GetStrideScale() const = 0;

	/** Seated: the body keeps this yaw whatever the keys and the mouse ask, and the keys do not move it. */
	virtual void SetSeatLock(bool bLocked, float Yaw = 0.f) = 0;
	virtual bool IsSeatLocked() const = 0;

	/** Called by the mount component after the hero's body changed (got on or off). */
	virtual void OnMountChanged() = 0;

	// ---- The camera

	/** Mouse wheel: positive zooms in. */
	virtual void AddZoom(float Notches) = 0;

	/** A wider view for a way of moving (the glide); ClearCameraStretch gives the usual view back. */
	virtual void SetCameraStretch(float DistanceScale, float PivotRise, float FieldOfView) = 0;
	virtual void ClearCameraStretch() = 0;

	/** The action combat's camera over his right shoulder: how far behind, how far right, how far up, and how wide
	 *  (degrees). A view of 0 gives the usual camera back. */
	virtual void SetShoulderCamera(const FVector& BehindRightUp, float View) = 0;
	/** He rides, glides or swims: his legs are not his own, and neither are his hands. */
	virtual bool IsOffHisFeet() const = 0;

	/** The farthest the camera's boom may go out (the worn gear's effects widen it). */
	virtual float GetMaxCameraDistance() const = 0;
	virtual void SetMaxCameraDistance(float Distance) = 0;

	// ---- The head

	/** A point the head should look at (a greeting, a talk); the body does not turn by it. */
	virtual void SetLookAt(const FVector& WorldPoint) = 0;
	virtual void ClearLookAt() = 0;

	// ---- Who it is

	/** Who this hero is: name, guild, race, class, level. */
	virtual const FBSHeroIdentity& GetIdentity() const = 0;

	/** The identity to change in place (a test's class, the level the name plate shows): the body stays as it is. */
	virtual FBSHeroIdentity& EditIdentity() = 0;

	/** Change who this hero is: a new race or sex also changes the body. */
	virtual void SetIdentity(const FBSHeroIdentity& NewIdentity) = 0;

	// ---- What it carries

	/** Weapons in the hands (true) or put away. */
	virtual void SetWeaponsDrawn(bool bDrawn) = 0;
	virtual bool AreWeaponsDrawn() const = 0;
	/** The weapon stays in his hands after the fight too, until he rides, swims, glides or needs them for something else. */
	virtual void KeepWeaponsOut(bool bKeep) = 0;

	/** Carry the gear row of this id instead of the class's own; None: the class's again. */
	virtual void SetGearId(FName Id) = 0;

	/** The gear row in use: his class's id, or the one given with SetGearId; None: he has no class yet. */
	virtual FName GetGearId() const = 0;

	/** For the log: the gear row in use and each piece with its socket. */
	virtual FString DescribeGear() const = 0;

	/**
	 * For the tests: how the main piece last changed socket. The first word: keyed (it went the draw's or the stow's own
	 * keys, near them on this body), short (keys, but too far off them: the short carry), plain (a clip with no keys),
	 * cut (the clip was gone before its switch) or now (no clip); then the clip, then degrees and cm off.
	 */
	virtual FString GetLastGearTake() const = 0;

	/** For the tests (pig-fall-001): the turn the piece in his right hand has in the grip now (OutNow, against where it
	 *  would sit unturned) and his body's whole turn (OutWhole, FBSHeroBody::FallGrip; identity when the body has none).
	 *  False when no visible piece is on his right hand's socket. */
	virtual bool GetGearFallTurn(FQuat& OutNow, FQuat& OutWhole) const = 0;

	/** For the tests (pig-fall-003), the pieces that leave his hands in the death fall. Value "held": none is off his
	 *  hands, each shown piece on its socket; "lying <n>": n pieces at rest flat on the ground beside him (none in the
	 *  ground, none floating, each clear of his body's joints). OutIs: what was found, with his body's span. */
	virtual bool ExpectGearDrop(const FString& Value, FString& OutIs) const = 0;

	/** What he carries now: one entry for each slot that holds something. */
	virtual void GetCarriedGear(TArray<FBSCarriedPiece>& OutPieces) const = 0;

	/** The piece in one slot; false if he carries nothing there. */
	virtual bool GetCarriedPiece(EBSGearSlot Slot, FBSCarriedPiece& OutPiece) const = 0;

	/** Carry these pieces in place of his class's row (what the inventory says is in his hands). */
	virtual void SetGearPieces(const FBSClassGear& Pieces) = 0;

	/**
	 * Dress him from a list of item ids by place (index = EBSEquipSlot; none where nothing shows): the weapons on his
	 * hands' sockets (+WeaponLooks=, the class's rows) and the worn looks on his body. The gear lane's shape for online
	 * (wiki tech-online): where the world's rules run, UBSInventoryComponent::GetShownList makes the list from a bag;
	 * every other machine dresses the hero from it with this.
	 */
	virtual void ShowGearList(const TArray<FName>& Ids) = 0;

	/** How far of the way to its run socket a stowed piece goes at a full run, 0 to 1. */
	virtual void SetGearRunMost(float Most) = 0;
	virtual float GetGearRunMost() const = 0;
};
