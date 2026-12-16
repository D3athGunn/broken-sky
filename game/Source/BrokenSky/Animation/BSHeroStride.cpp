#include "BSHeroStride.h"
#include "BSGaitPose.h"

const FBSHeroStride* FBSHeroStride::Find(FName MeshName)
{
	// Only the twelve measured bodies. Townspeople and other rigs keep their own stride.
	static const FBSHeroStride Bodies[] = {
#include "BSHeroStride.inl"
	};
	for (const FBSHeroStride& Body : Bodies)
	{
		if (Body.Mesh == MeshName)
		{
			return &Body;
		}
	}
	return nullptr;
}

FBSHeroStridePose FBSHeroStride::Sample(float Phase, float WalkShare, float RunShare, float FreeArms) const
{
	FBSHeroStridePose Out;
	Out.Weight = WalkShare + RunShare;
	Out.Upper = FreeArms;
	auto Add = [&](const auto& Gait, float Share)
	{
		if (Share <= .0001f)
		{
			return;
		}
		const int32 Count = Gait.NumKeys;
		const float Frame = (Phase - FMath::FloorToFloat(Phase)) * Count;
		const int32 First = FMath::FloorToInt(Frame);
		const FKey& A = Gait.Keys[First % Count];
		const FKey& B = Gait.Keys[(First + 1) % Count];
		auto Mix = [Share, Frame, First](int8 From, int8 To)
		{
			return Share * FMath::Lerp(float(From), float(To), Frame - First) / 8.f;
		};
		Out.Left += FVector(0., Mix(A.LeftY, B.LeftY), Mix(A.LeftZ, B.LeftZ));
		Out.Right += FVector(0., Mix(A.RightY, B.RightY), Mix(A.RightZ, B.RightZ));
		Out.Drop += Mix(A.Drop, B.Drop);
		Out.Lean += Share * Gait.Lean;
		Out.Yaw += 2.f * Mix(A.Turn, B.Turn);
	};
	Add(Walk, WalkShare);
	Add(Run, RunShare);
	// The largest extra reach belongs to the short legs. Soften the walk's straight
	// elbow and open the run's tight fold most on those broad bodies.
	Out.Elbow = (5.f + 10.f * ShortLegs) * RunShare - (3.f + 3.f * ShortLegs) * WalkShare;
	return Out;
}

void FBSHeroStrideBones::Cache(const FCompactPose& Pose)
{
	using namespace BSGaitPose;
	if (!bCached || Pose.GetBoneContainer().GetSerialNumber() != Serial)
	{
		Serial = Pose.GetBoneContainer().GetSerialNumber();
		bCached = true;
		Hips = Index(Pose, TEXT("Hips"));
		LeftFoot = Index(Pose, TEXT("LeftFoot"));
		RightFoot = Index(Pose, TEXT("RightFoot"));
		Spine = Index(Pose, TEXT("Spine"));
		Neck = Index(Pose, TEXT("Neck"));
		ArmL = Index(Pose, TEXT("LeftArm"));
		ArmR = Index(Pose, TEXT("RightArm"));
		ForeL = Index(Pose, TEXT("LeftForeArm"));
		ForeR = Index(Pose, TEXT("RightForeArm"));
	}
}

void FBSHeroStridePose::Apply(FCompactPose& Pose, FBSHeroStrideBones& Bones) const
{
	using namespace BSGaitPose;
	if (Weight < .001f)
	{
		return;
	}
	Bones.Cache(Pose);
	if (Bones.Hips.IsValid() && Bones.LeftFoot.IsValid() && Bones.RightFoot.IsValid())
	{
		// The pelvis gives to the reach of the leg. Keep each boot at its own target.
		const FVector Down(0., 0., -Drop);
		Shift(Pose, Bones.Hips, Down);
		Step(Pose, Bones.LeftFoot, Left - Down, FVector::RightVector);
		Step(Pose, Bones.RightFoot, Right - Down, FVector::RightVector);
	}
	if (Upper * Weight < .001f)
	{
		return;
	}
	auto Pitch = [this](float Angle) { return FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Angle * Upper)); };
	Turn(Pose, Bones.Spine, Pitch(-Lean) * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw * Upper)));
	Turn(Pose, Bones.Neck, Pitch(.6f * Lean));
	// Let the shoulders carry the hands without swinging them back with the chest.
	const FQuat Drive = Pitch(Lean + .6f * Elbow);
	Turn(Pose, Bones.ArmL, Drive);
	Turn(Pose, Bones.ArmR, Drive);
	Turn(Pose, Bones.ForeL, Pitch(-Elbow));
	Turn(Pose, Bones.ForeR, Pitch(-Elbow));
}
