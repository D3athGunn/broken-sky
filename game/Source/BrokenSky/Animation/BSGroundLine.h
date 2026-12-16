#pragma once

#include "CoreMinimal.h"
#include "BSGroundFit.h"

class ACharacter;
class USkeletalMeshComponent;

/**
 * What the game thread knows of a body in the frame its ground is asked for: plain numbers, so that the asking
 * (FBSGroundLine::Step) may run on the thread that makes the body's pose as well as on the game thread.
 */
struct FBSGroundFrame
{
	const UWorld* World = nullptr;

	/** The actor no line may hit (his own), and the test rigs the feet's lines go through. */
	uint32 BodyId = 0;
	TArray<uint32, TInlineAllocator<2>> RigIds;

	FTransform ToWorld = FTransform::Identity;
	FVector Forward = FVector::ForwardVector;
	FVector Velocity = FVector::ZeroVector;
	float Yaw = 0.f;
	float Seconds = 0.f;

	/** The feet are fitted too, not the body's pitch alone; the body is to be fitted; it was not a frame ago. */
	bool bFeet = false;
	bool bWanted = false;
	bool bWasOff = false;

	/** This frame is the body's turn to ask (FBSGroundSettings::OthersEveryFrames). */
	bool bTurn = true;

	/** The far fit: the floor the capsule found, if it lies under the body. */
	bool bFloor = false;
	bool bFloorHeld = true;
	FVector FloorPoint = FVector::ZeroVector;
	FVector FloorNormal = FVector::UpVector;

	/** Slower on a climb (UBSGroundClimbSettings), with the loss this body has (on foot, or a mount's). */
	bool bSlowerOnClimb = false;
	float ClimbLoss = 0.f;
	float ClimbFreeDeg = 0.f;
	float ClimbFullDeg = 0.f;
	float ClimbEaseSeconds = 0.f;

	/** The clips' stride as their reader last told it (UBSGroundFitAnimInstance::TakeGroundStride). */
	float StrideCm = 0.f;

	/** The told flights of stairs. The game thread alone may read them: null where the step runs elsewhere, which only
	 *  a body with no flight near it does (BSGroundStairNear). */
	const FBSGroundLibrary* Stairs = nullptr;
};

/** What of a body's ground others read, on the game thread: a copy made once the step has run. */
struct FBSGroundTold
{
	/** The body's line on the ground, eased: the rise ahead, the rise to the right, the height over the origin. */
	float PlaneA = 0.f;
	float PlaneB = 0.f;
	float PlaneC = 0.f;

	FVector Forward = FVector::ForwardVector;
	FVector Right = FVector::RightVector;

	/** What the body took of the ground's roll (a rise per centimetre to the right), without the lean. */
	float BodyB = 0.f;

	/** The lean into a turn, degrees, eased. */
	float LeanDeg = 0.f;

	/** Slower on a climb: the share of the level speed kept, eased; and the share of the clips' stride on a told flight. */
	float ClimbShare = 1.f;
	float StrideShare = 1.f;
};

/**
 * The ground under one body: where it was asked for, what was found, and the easing after it. One Step a frame, by one
 * thread at a time: on the game thread before the frame's update, or, for bodies other machines move, on the thread
 * that makes the pose (piece QQ, 14 Dec 2026: 31 other heroes asked some 220 lines a frame on a client's game thread).
 * The two ways give the same numbers in the same frame.
 */
struct FBSGroundLine
{
	FBSGroundTold Told;

	/** Nothing is fitted: the next ground is taken afresh. */
	void LetGo(float Seconds);

	/** A new profile, or the body's animation begins anew. */
	void Forget();

	/** Asks for the ground if it is time to, eases the line, and writes what the solver needs into Input. Legs: the
	 *  body's legs in the last pose made. Returns how many lines were asked. */
	int32 Step(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, TConstArrayView<FBSGroundLegState> Legs, FBSGroundInput& Input);

	/** Do others' bodies on a client ask on their pose's own thread (bs.GroundOnWorker)? 0 no, 1 yes, 2 both ways, compared. */
	static int32 OnWorker();

	/** bs.GroundOnWorker 2, of one body since it was last taken: the frames in which another thread asked its ground and
	 *  both ways' results were compared; those that differed in any number; the largest difference (centimetres and
	 *  degrees as they are, shares and slopes times a hundred); and the frames it was at a told flight, where the game
	 *  thread asks. */
	struct FTally
	{
		int64 Frames = 0;
		int64 Differed = 0;
		int64 OnStair = 0;
		double Most = 0.0;
	};

	/** The two ways' results of one frame side by side, every number and what is kept for the next frame, to the last digit. */
	static void Compare(uint32 BodyId, const FBSGroundLine& One, const FBSGroundInput& OneInput, const FBSGroundLine& Other, const FBSGroundInput& OtherInput);
	static void CountOnStair(uint32 BodyId);

	/** Every body's tally by the actor's id; the count begins anew. */
	static TMap<uint32, FTally> TakeTally();

	/** The cost since the last BSGroundCost on other threads than the game's: lines and their time, bodies asked for, and
	 *  far bodies that took their capsule's floor. */
	static TAtomic<int64> WorkerTraces;
	static TAtomic<int64> WorkerCycles;
	static TAtomic<int64> WorkerBodies;
	static TAtomic<int64> WorkerFar;

private:
	TArray<FBSGroundHit, TInlineAllocator<8>> Hits;

	/** The mesh's place in the world when the last pose was made, and the one before it. */
	FTransform PoseXf[2];
	bool bPoseXfKnown = false;
	bool bPlaneKnown = false;
	bool bFeetAsked = false;

	/** The body's line on the ground as last asked for, and the speeds of the eased one (Told). */
	float RawA = 0.f;
	float RawB = 0.f;
	float RawC = 0.f;
	float SpeedA = 0.f;
	float SpeedB = 0.f;

	/** The ground's height under the body in the world, eased, with its speed, and the height last asked for. Kept in the
	 *  world so that a capsule that pops up a step does not pop the body, and eased against the ground's own speed so
	 *  that a body going up a slope does not lag into it. */
	double WorldC = 0.0;
	double LastGround = 0.0;
	float RateC = 0.f;

	FVector LastOrigin = FVector::ZeroVector;
	FVector AskedOrigin = FVector::ZeroVector;
	float AskedYaw = 0.f;

	/** Where the clips had each foot (the mesh's space) when the ground was last asked for: a standing body is asked
	 *  again once a foot is half a centimetre from there over the ground (GROUND7). */
	TArray<FVector, TInlineAllocator<FBSGroundSolver::MaxLegs>> AskedContacts;

	/** The lean's speed; the facing a frame ago. */
	float LeanRate = 0.f;
	float LeanYaw = 0.f;
	bool bLeanYawKnown = false;

	void AskBodyLine(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, const FVector& Right, float Scale, int32& Traces);
	void AskFeet(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, TConstArrayView<FBSGroundLegState> Legs, const FVector& Right, float Scale, const FBSGroundInput& Last, bool bFresh, int32& Traces);
	void TakeFloor(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, const FVector& Right);
};
