#pragma once

#include "CoreMinimal.h"
#include "BonePose.h"

struct FBSHeroStrideBones
{
	uint16 Serial = 0;
	bool bCached = false;
	FCompactPoseBoneIndex Hips{INDEX_NONE}, LeftFoot{INDEX_NONE}, RightFoot{INDEX_NONE};
	FCompactPoseBoneIndex Spine{INDEX_NONE}, Neck{INDEX_NONE};
	FCompactPoseBoneIndex ArmL{INDEX_NONE}, ArmR{INDEX_NONE}, ForeL{INDEX_NONE}, ForeR{INDEX_NONE};

	void Cache(const FCompactPose& Pose);
};

// The corrections in one frame. The worker gets the values, never the component or the hero.
struct FBSHeroStridePose
{
	float Weight = 0.f;
	float Upper = 0.f;
	float Lean = 0.f;
	float Yaw = 0.f;
	float Elbow = 0.f;
	float Drop = 0.f;
	FVector Left = FVector::ZeroVector;
	FVector Right = FVector::ZeroVector;

	void Apply(FCompactPose& Pose, FBSHeroStrideBones& Bones) const;
};

struct FBSHeroStride
{
	struct FKey
	{
		int8 Turn, LeftY, LeftZ, RightY, RightZ, Drop;
	};

	template<int32 Count>
	struct FCycle
	{
		static constexpr int32 NumKeys = Count;
		float Distance;
		float Lean;
		FKey Keys[Count];
	};

	FName Mesh;
	float ShortLegs;
	FCycle<34> Walk;
	FCycle<17> Run;

	static const FBSHeroStride* Find(FName MeshName);
	FBSHeroStridePose Sample(float Phase, float WalkShare, float RunShare, float FreeArms) const;
};
