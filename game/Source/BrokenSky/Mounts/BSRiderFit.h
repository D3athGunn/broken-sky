#pragma once

#include "CoreMinimal.h"

struct FCompactPose;

/**
 * How a rider fits one mount: Content/BrokenSky/Data/mount_fit.json, one entry per mount id of the stable.
 * Every place is in the seat's space: the rider socket's, as the hero's mesh sits on it. X to the rider's left,
 * Y forward, Z up, centimetres, the mount at rest. A left-hand place is mirrored in X for the right.
 */
struct FBSMountFit
{
	/** Where the ball of the left foot stands: on the stirrup's tread, or where a rider's foot rides on a mount whose
	 *  stirrup he cannot use. */
	bool bFeet = false;
	FVector FootLeft = FVector::ZeroVector;

	/** The middle of the left stirrup's tread itself and half the length of its bar between the iron's sides (along X),
	 *  for the check line: the sole is on the tread when it is within a centimetre and a half of that bar. */
	FVector TreadLeft = FVector::ZeroVector;
	float TreadHalf = 0.f;

	/** The knee is pushed out by this much before the leg is solved (a wide barrel). */
	float KneeOut = 0.f;

	/** Where the mesh's rein ends on the left, and the mount's bone that end moves with. From there a strap of this
	 *  width, thickness and colour runs to the rider's fist, whatever his arms' length and whatever his hands do. */
	bool bReins = false;
	FVector ReinLeft = FVector::ZeroVector;
	FName ReinBone;
	float ReinWidth = 2.4f;
	float ReinThick = 0.6f;
	FColor ReinColour = FColor(122, 57, 29);

	/** The weapon stowed at the hip while mounted: its tip points this many degrees below level, this many out from
	 *  straight back, and its grip is moved out by HipOut centimetres. */
	bool bHip = false;
	float HipTipDown = 20.f;
	float HipTipOut = 15.f;
	float HipOut = 0.f;

	/** The entry of this mount, or null. The file is read once. */
	static const FBSMountFit* Find(FName MountId);
};

/** One limb's order for the pose pass, in the hero mesh's own space. */
struct FBSRiderLimb
{
	/** 0 leaves the limb as the clip has it. */
	float Alpha = 0.f;
	/** Where the limb's point (the sole under the ball of the foot) is to be. */
	FVector Target = FVector::ZeroVector;
	/** That point in the space of the limb's point bone (the toe base). */
	FVector PointInEnd = FVector::ZeroVector;
	/** The middle joint is pushed this far along X (away from the body's middle) before the solve. */
	float JointOut = 0.f;
};

/** What the mount component hands to the hero's animation each frame. */
struct FBSRiderFitPose
{
	FBSRiderLimb Foot[2];      // left, right
	/** The limb is never straighter than this share of its length. */
	float MaxReach = 0.985f;
	/** When the tread is further than the leg, the foot may point down by up to this many degrees to meet it. */
	float ToeReachDegrees = 30.f;

	bool IsActive() const { return Foot[0].Alpha > 0.f || Foot[1].Alpha > 0.f; }
};

/** The pose pass: after the hero's graph, the legs are solved onto the stirrups. */
struct FBSRiderFit
{
	static void Apply(FCompactPose& Pose, const FBSRiderFitPose& Fit);
};
