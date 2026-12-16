#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BSPlayerKeys.generated.h"

struct FBSPlayCamera;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBSPlayerKeys : public UInterface
{
	GENERATED_BODY()
};

/**
 * What the tests, the cheats, the mouse's watch and the photo camera ask of the player's own controller
 * (ABSPlayerController): its play camera, its turn and follow rates, a test drive, a running test script, the full
 * tick while paused. Reached with Cast<IBSPlayerKeys>(PlayerController), so none of them needs the controller's class.
 */
class BROKENSKY_API IBSPlayerKeys
{
	GENERATED_BODY()

public:
	/** What the mouse does to the camera and to the hero (BSPlayCamera.h). */
	virtual FBSPlayCamera& GetPlayCamera() = 0;
	virtual const FBSPlayCamera& GetPlayCamera() const = 0;

	/** Degrees a second the hero turns with A and D. */
	virtual float GetKeyTurnRate() const = 0;

	/** Degrees a second the camera comes back behind a hero who moves; 0 never does. */
	virtual float GetCameraFollowRate() const = 0;
	virtual void SetCameraFollowRate(float Rate) = 0;

	/** The camera's hold is over without a release from the hand (FBSPlayCamera::CancelHold). */
	virtual void CancelCameraHold() = 0;

	/** Degrees the camera turns for one count of the mouse (FBSPlayCamera::DegreesACount). */
	virtual float GetCameraDegreesACount() const = 0;

	/** A test's drag: the mouse goes on until it has turned the camera by these degrees, yaw and pitch. */
	virtual void BeginCameraTestDrag(const FVector2f& Degrees, float Seconds) = 0;

	/** Degrees a second the hero's facing comes to the camera's heading under the right button now. */
	virtual float GetSteerRate() const = 0;

	/** Test drive: hold an intent for a time without touching the keys. Forward, right and turn in -1..1. */
	virtual void BSDrive(float Forward, float Right, float Turn, float Seconds) = 0;

	/** A running test script's wait is over: its clock jumps to Lead seconds before its next line. */
	virtual float SkipTestWait(float Lead = 1.f) = 0;

	/** A running test script goes on at its next line that begins with Prefix; false if there is none. */
	virtual bool SkipTestTo(const FString& Prefix, float Lead = 1.f) = 0;

	/** A running test script's lines due Gap seconds or more from now wait until Done says yes, or Most seconds have
	 *  passed (then OnGiveUp is called): what a line now asked for is taken before a later line changes it. What is a
	 *  word for the log. */
	virtual void HoldTestUntil(TFunction<bool()> Done, float Gap, float Most, const FString& What, TFunction<void()> OnGiveUp = nullptr) = 0;

	/** The whole tick goes on while the game is paused (the photo camera's still time). */
	virtual void SetFullTickWhenPaused(bool bOn) = 0;
	virtual bool GetFullTickWhenPaused() const = 0;
};
