#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"

// Belongs to the pose worker. A foot on the ground keeps the spot it reached at touchdown.
struct FBSMountedSupport
{
	struct FToe
	{
		FVector World = FVector::ZeroVector;
		FVector Previous = FVector::ZeroVector;
		FVector Carry = FVector::ZeroVector;
		float Release = 0.f;
		bool bDown = false;
	};
	FToe Toes[4];
	FVector Direction = FVector::ZeroVector;
	uint16 Serial = 0;
	bool bActive = false;
};

// All distances are in the source mesh's centimetres. Front and hind centres are the toes on
// the standing rig. This is used only on a ridden mount. Free creatures keep their own mix.
struct FBSMountedGait
{
	struct FShape
	{
		FName Id;
		float Cycle, Front, Hind, FrontZ, HindZ;
		FVector3f Give; // pelvis travel needed to keep both links within reach at walk, trot and gallop
		float DiagonalGive = 3.5f;
	};

	const FShape* Shape = nullptr;
	FVector Travel = FVector::ZeroVector; // forward, right and turn speed at the end of the body, normalised
	float Side = 0.f;
	float Reach = 1.f;
	float Give = 0.f;
	float Weight = 0.f;
	float Fade = 1.f;
	float Phase = 0.f;
	float Duty = .52f;
	float SideCm = 0.f;
	float LiftCm = 0.f;
	uint16 Serial = 0;
	FName TriedId;
	bool bBound = false;
	int32 Pelvis = INDEX_NONE;
	int32 Foot[4] = {};
	int32 Toe[4] = {};

	bool Bind(FName Id, const FBoneContainer& Bones);
	float Measure(float Forward, float Right, float YawSpeed, float Dt);
	void Apply(FCompactPose& Pose, const FTransform& ToWorld, FBSMountedSupport& Support) const;
};
