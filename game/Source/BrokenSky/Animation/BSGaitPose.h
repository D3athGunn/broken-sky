#pragma once

#include "BSGroundFit.h"
#include "BonePose.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"

// Small edits over a sampled gait, before the existing ground fit. In mesh space X is left,
// Y is forward and Z is up. Nothing here moves the root or reads an actor on the animation worker.
namespace BSGaitPose
{
	inline FCompactPoseBoneIndex Index(const FCompactPose& Pose, FName Name)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	}

	inline FTransform InMesh(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Result = FTransform::Identity;
		for (; Bone.IsValid(); Bone = Pose.GetParentBoneIndex(Bone))
		{
			Result = Result * Pose[Bone];
		}
		return Result;
	}

	// Read the current slot on the game thread, including a stopped montage fading out.
	// The slot node's buffered weight can still belong to the previous evaluation.
	inline float FreeSlot(const UAnimInstance& Instance, FName Slot, const UAnimMontage* But = nullptr)
	{
		float Share = 1.f;
		for (const FAnimMontageInstance* Playing : Instance.MontageInstances)
		{
			if (Playing && Playing->Montage && Playing->Montage != But && Playing->Montage->IsValidSlot(Slot))
			{
				Share -= Playing->GetWeight();
			}
		}
		return FMath::Clamp(Share, 0.f, 1.f);
	}

	inline void Turn(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& Rotation)
	{
		if (Bone.IsValid())
		{
			const FQuat Parent = InMesh(Pose, Pose.GetParentBoneIndex(Bone)).GetRotation();
			Pose[Bone].SetRotation((Parent.Inverse() * Rotation * Parent * Pose[Bone].GetRotation()).GetNormalized());
		}
	}

	inline void Shift(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FVector& Delta)
	{
		Pose[Bone].AddToTranslation(InMesh(Pose, Pose.GetParentBoneIndex(Bone)).InverseTransformVector(Delta));
	}

	// Only rotate the two links. The ankle keeps its original orientation, even at the limit of reach.
	inline void Step(FCompactPose& Pose, FCompactPoseBoneIndex Ankle, const FVector& ShiftCm, const FVector& Bend, bool bSwingPlane = false)
	{
		if (!Ankle.IsValid() || ShiftCm.IsNearlyZero(.001))
		{
			return;
		}
		const FCompactPoseBoneIndex Knee = Pose.GetParentBoneIndex(Ankle);
		const FCompactPoseBoneIndex Hip = Knee.IsValid() ? Pose.GetParentBoneIndex(Knee) : FCompactPoseBoneIndex(INDEX_NONE);
		if (!Hip.IsValid())
		{
			return;
		}
		const FTransform Parent = InMesh(Pose, Pose.GetParentBoneIndex(Hip));
		FTransform Upper = Pose[Hip] * Parent;
		FTransform Lower = Pose[Knee] * Upper;
		const FTransform Foot = Pose[Ankle] * Lower;
		FVector End = Foot.GetTranslation();
		const FVector Target = End + ShiftCm;
		if (bSwingPlane)
		{
			// Carry the knee's plane along with a step out to the side. Projecting the old knee
			// straight onto the new axis makes an almost straight leg buckle towards its neighbour.
			const FVector Start = Upper.GetTranslation();
			const FQuat Swing = FQuat::FindBetweenVectors(End - Start, Target - Start);
			Lower.SetTranslation(Start + Swing.RotateVector(Lower.GetTranslation() - Start));
			Upper.SetRotation(Swing * Upper.GetRotation());
			Lower.SetRotation(Swing * Lower.GetRotation());
			End = Start + Swing.RotateVector(End - Start);
		}
		BSTwoBoneReach(Upper, Lower, End, Target, Bend);
		Pose[Hip].SetRotation((Parent.GetRotation().Inverse() * Upper.GetRotation()).GetNormalized());
		Pose[Knee].SetRotation((Upper.GetRotation().Inverse() * Lower.GetRotation()).GetNormalized());
		Pose[Ankle].SetRotation((Lower.GetRotation().Inverse() * Foot.GetRotation()).GetNormalized());
	}
}
