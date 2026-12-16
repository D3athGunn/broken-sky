#pragma once

#include "CoreMinimal.h"

struct FCompactPose;

/** What a hero's hands are to reach while one of his clips plays (UBSHandWorkSubsystem gives it, IBSActionAnimator
 *  takes it): where, and when on the clip's own clock. */
struct FBSHandReachAsk
{
	FName Clip;
	/** Left, right: the hand that reaches, and the place its grasp is to come to, in the world. */
	bool bHand[2] = { false, false };
	FVector Grip[2] = { FVector::ZeroVector, FVector::ZeroVector };
	/** ...and what he looks at meanwhile (the thing). */
	bool bLook = false;
	FVector LookAt = FVector::ZeroVector;
	/** The second of the clip at which the hand is on the thing. */
	float Contact = 0.f;
	/** The hand leaves the clip's way over Before seconds, stays on the thing for Hold and is back on its way After later. */
	float Before = 0.3f;
	float Hold = 0.07f;
	float After = 0.28f;
	/** Left, right: the lowest the ball of that foot (its toe joint) may come, in the world: the ground under it as the clip
	 *  began (a plane, through ToeFloor with ToeUp for its up: a foot the clip sets down a little elsewhere is held over
	 *  the ground there), and the joint's height over the ground as the body stands, less a centimetre. Its boots stay
	 *  where they stand. */
	bool bToe[2] = { false, false };
	FVector ToeFloor[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector ToeUp[2] = { FVector::UpVector, FVector::UpVector };
	/** Where he stood as the clip began: the floor is under his feet there, and lets go of them as he leaves (a clip cut
	 *  short as he walks on, still blending out). */
	FVector FeetAt = FVector::ZeroVector;

	/** The share of the way to the place at this second of the clip, 0 to 1. */
	float ShareAt(float Seconds) const;
	/** The same for the head: it is there earlier than the hand, and leaves later. */
	float LookShareAt(float Seconds) const;
};

/** The same for one frame's pose, in the mesh's own space. */
struct FBSHandReachPose
{
	float Share[2] = { 0.f, 0.f };
	FVector Grip[2] = { FVector::ZeroVector, FVector::ZeroVector };
	float Look = 0.f;
	FVector LookAt = FVector::ZeroVector;
	/** The clip plays: no hand of his goes under the ground he stands on (the mesh's own floor), whatever his arms' length. */
	bool bFloor = false;
	/** The lowest each toe joint may come (the mesh's own height), and how much of that is held (the clip's weight, full
	 *  from a third of it on, and less as he leaves the place where he stood). */
	float Feet = 0.f;
	bool bToe[2] = { false, false };
	float ToeFloor[2] = { 0.f, 0.f };

	bool IsActive() const { return bFloor || Share[0] > 0.f || Share[1] > 0.f || Look > 0.f || (Feet > 0.f && (bToe[0] || bToe[1])); }
};

/**
 * The pose pass of the hero's hands at work (AN, 14 Dec 2026): after the graph, the hand's grasp (the mean of the
 * index finger, the middle finger and the thumb) is brought to the thing's real place, whatever the body's size, the
 * slope and the thing's height. The arm alone does it while it is long enough; past that the back bends and then the
 * pelvis follows, the boots staying where they stand; the ball of a foot that a clip's foot roll would take under the
 * ground it stood on is raised with its knee (15 Dec 2026). His head turns the last of the way to the thing: the clips look to
 * where it is on the reference body.
 */
struct BROKENSKY_API FBSHandReach
{
	static void Apply(FCompactPose& Pose, const FBSHandReachPose& Reach);

	/** A hand's grasp on this mesh as it is posed now, in the world; false for a body without those fingers. */
	static bool GetGrasp(const class USkeletalMeshComponent* Mesh, int32 Side, FVector& Out);

	/** The height of the lowest of this hand's fingertips over the mesh's floor, as it is posed now. */
	static double GetLowest(const class USkeletalMeshComponent* Mesh, int32 Side);
};
