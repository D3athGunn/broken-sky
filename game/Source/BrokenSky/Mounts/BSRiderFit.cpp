#include "BSRiderFit.h"
#include "BSHandReach.h"
#include "BSHeroAnimInstance.h"
#include "BSSwayAnimInstance.h"
#include "BrokenSky.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool ReadPlace(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Numbers = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(Field, Numbers) || Numbers->Num() != 3)
		{
			return false;
		}
		Out = FVector((*Numbers)[0]->AsNumber(), (*Numbers)[1]->AsNumber(), (*Numbers)[2]->AsNumber());
		return true;
	}

	TMap<FName, FBSMountFit> LoadFits()
	{
		TMap<FName, FBSMountFit> Fits;
		const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/mount_fit.json");
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Rider fit: %s is missing or not JSON; every rider sits as the clips have him."), *Path);
			return Fits;
		}
		const TSharedPtr<FJsonObject>* Mounts = nullptr;
		if (!Root->TryGetObjectField(TEXT("mounts"), Mounts))
		{
			return Fits;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Mounts)->Values)
		{
			const TSharedPtr<FJsonObject> Object = Entry.Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FBSMountFit Fit;
			Fit.bFeet = ReadPlace(Object, TEXT("foot_left"), Fit.FootLeft);
			if (!ReadPlace(Object, TEXT("tread_left"), Fit.TreadLeft))
			{
				Fit.TreadLeft = Fit.FootLeft;
			}
			Object->TryGetNumberField(TEXT("tread_half"), Fit.TreadHalf);
			Object->TryGetNumberField(TEXT("knee_out"), Fit.KneeOut);
			FString Bone;
			Fit.bReins = ReadPlace(Object, TEXT("rein_left"), Fit.ReinLeft) && Object->TryGetStringField(TEXT("rein_bone"), Bone);
			Fit.ReinBone = FName(*Bone);
			Object->TryGetNumberField(TEXT("rein_width"), Fit.ReinWidth);
			Object->TryGetNumberField(TEXT("rein_thick"), Fit.ReinThick);
			FVector Colour;
			if (ReadPlace(Object, TEXT("rein_colour"), Colour))
			{
				Fit.ReinColour = FColor(FMath::Clamp(FMath::RoundToInt32(Colour.X), 0, 255), FMath::Clamp(FMath::RoundToInt32(Colour.Y), 0, 255), FMath::Clamp(FMath::RoundToInt32(Colour.Z), 0, 255));
			}
			const bool bDown = Object->TryGetNumberField(TEXT("hip_tip_down"), Fit.HipTipDown);
			const bool bOut = Object->TryGetNumberField(TEXT("hip_tip_out"), Fit.HipTipOut);
			Object->TryGetNumberField(TEXT("hip_out"), Fit.HipOut);
			Fit.bHip = bDown && bOut;
			Fits.Add(FName(*Entry.Key), Fit);
		}
		return Fits;
	}

	FTransform ComponentSpace(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Result = Pose[Bone];
		for (FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			Result = Result * Pose[Parent];
		}
		return Result;
	}

	FCompactPoseBoneIndex FindBone(const FCompactPose& Pose, const TCHAR* Side, const TCHAR* Name)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s%s"), Side, Name)));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	/** Upper, lower and end bone of one limb, the end's child the point is given in (or the end itself), solved so that
	 *  the point comes to the target. The end bone keeps the turn the clip gives it, but for a foot that has to reach. */
	void SolveLimb(FCompactPose& Pose, const FBSRiderLimb& Limb, const FBSRiderFitPose& Fit, FCompactPoseBoneIndex Upper, FCompactPoseBoneIndex Lower,
		FCompactPoseBoneIndex End, FCompactPoseBoneIndex PointBone, float Side, bool bFoot)
	{
		if (Limb.Alpha <= 0.f || !Upper.IsValid() || !Lower.IsValid() || !End.IsValid() || !PointBone.IsValid())
		{
			return;
		}
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Upper);
		if (!Parent.IsValid())
		{
			return;
		}
		const FTransform ParentCS = ComponentSpace(Pose, Parent);
		const FTransform UpperCS = Pose[Upper] * ParentCS;
		const FTransform LowerCS = Pose[Lower] * UpperCS;
		const FTransform EndCS = Pose[End] * LowerCS;
		const FTransform PointCS = PointBone == End ? EndCS : ComponentSpace(Pose, PointBone);

		const FVector Root = UpperCS.GetLocation();
		FVector Joint = LowerCS.GetLocation();
		const FVector Tip = EndCS.GetLocation();
		const double UpperLength = FVector::Dist(Root, Joint);
		const double LowerLength = FVector::Dist(Joint, Tip);
		const double Longest = (UpperLength + LowerLength) * Fit.MaxReach;
		if (UpperLength < 1.0 || LowerLength < 1.0)
		{
			return;
		}

		// The end bone goes where its point meets the target; a foot too far from its tread points its toe down for it.
		const FVector Point = PointCS.TransformPosition(Limb.PointInEnd);
		FVector Arm = Point - Tip;                                   // from the end joint to the point, as the clip has it
		FQuat Reach = FQuat::Identity;
		FVector Wanted = Limb.Target - Arm;
		if (bFoot && FVector::Dist(Wanted, Root) > Longest && Fit.ToeReachDegrees > 0.f)
		{
			FVector Across = FVector::CrossProduct(Arm, FVector::UpVector).GetSafeNormal();
			if (!Across.IsNearlyZero())
			{
				if (FQuat(Across, FMath::DegreesToRadians(5.0)).RotateVector(Arm).Z > Arm.Z)
				{
					Across = -Across;                                // the turn that takes the toe down
				}
				for (float Degrees = 2.f; Degrees <= Fit.ToeReachDegrees + 0.01f; Degrees += 2.f)
				{
					Reach = FQuat(Across, FMath::DegreesToRadians(Degrees));
					Wanted = Limb.Target - Reach.RotateVector(Arm);
					if (FVector::Dist(Wanted, Root) <= Longest)
					{
						break;
					}
				}
			}
		}

		FVector To = Wanted - Root;
		double Distance = To.Size();
		if (Distance < 1.0)
		{
			return;
		}
		const FVector Along = To / Distance;
		Distance = FMath::Min(Distance, Longest);
		Distance = FMath::Max(Distance, FMath::Abs(UpperLength - LowerLength) + 0.5);

		// The joint bends in the plane the clip has it in, pushed out first where the barrel is wide.
		Joint += FVector(Side * Limb.JointOut, 0.0, 0.0);
		FVector Bend = (Joint - Root) - Along * FVector::DotProduct(Joint - Root, Along);
		if (!Bend.Normalize())
		{
			Bend = FVector::CrossProduct(Along, FVector(1.0, 0.0, 0.0)).GetSafeNormal();
		}
		const double Cos = FMath::Clamp((UpperLength * UpperLength + Distance * Distance - LowerLength * LowerLength) / (2.0 * UpperLength * Distance), -1.0, 1.0);
		const FVector NewJoint = Root + Along * (UpperLength * Cos) + Bend * (UpperLength * FMath::Sqrt(1.0 - Cos * Cos));
		const FVector NewTip = Root + Along * Distance;

		const FQuat TurnUpper = FQuat::FindBetweenVectors(LowerCS.GetLocation() - Root, NewJoint - Root);
		const FQuat TurnLower = FQuat::FindBetweenVectors(TurnUpper.RotateVector(Tip - LowerCS.GetLocation()), NewTip - NewJoint);
		const FQuat NewUpper = (TurnUpper * UpperCS.GetRotation()).GetNormalized();
		const FQuat NewLower = (TurnLower * TurnUpper * LowerCS.GetRotation()).GetNormalized();
		const FQuat NewEnd = (Reach * EndCS.GetRotation()).GetNormalized();

		const FQuat LocalUpper = ParentCS.GetRotation().Inverse() * NewUpper;
		const FQuat LocalLower = NewUpper.Inverse() * NewLower;
		const FQuat LocalEnd = NewLower.Inverse() * NewEnd;
		const float Alpha = FMath::Clamp(Limb.Alpha, 0.f, 1.f);
		Pose[Upper].SetRotation(FQuat::Slerp(Pose[Upper].GetRotation(), LocalUpper, Alpha).GetNormalized());
		Pose[Lower].SetRotation(FQuat::Slerp(Pose[Lower].GetRotation(), LocalLower, Alpha).GetNormalized());
		Pose[End].SetRotation(FQuat::Slerp(Pose[End].GetRotation(), LocalEnd, Alpha).GetNormalized());
	}
}

const FBSMountFit* FBSMountFit::Find(FName MountId)
{
	static const TMap<FName, FBSMountFit> Fits = LoadFits();
	return Fits.Find(MountId);
}

void FBSRiderFit::Apply(FCompactPose& Pose, const FBSRiderFitPose& Fit)
{
	static const TCHAR* Sides[2] = { TEXT("Left"), TEXT("Right") };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Side = Index == 0 ? 1.f : -1.f;
		SolveLimb(Pose, Fit.Foot[Index], Fit, FindBone(Pose, Sides[Index], TEXT("UpLeg")), FindBone(Pose, Sides[Index], TEXT("Leg")),
			FindBone(Pose, Sides[Index], TEXT("Foot")), FindBone(Pose, Sides[Index], TEXT("ToeBase")), Side, true);
	}
}

/** The hero animation instance's worker: the sway's (the graph, then cloak, hair and tail), then the rider's fit and the
 *  reach of his hands at work (AN, BSHandReach.h; never both: the hands' work is done on foot). The fit turns legs and
 *  arms only, and nothing that sways hangs from them, so the order between the two does not matter; the reach may bend
 *  the back, and the cloak goes with it. */
struct FBSHeroAnimProxy : public FBSSwayProxy
{
	FBSHeroAnimProxy() = default;
	explicit FBSHeroAnimProxy(UAnimInstance* Instance) : FBSSwayProxy(Instance) {}

	FBSRiderFitPose Fit;
	FBSHandReachPose Reach;

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
	{
		FBSSwayProxy::PreUpdate(InAnimInstance, DeltaSeconds);
		const IBSActionAnimator* Hero = Cast<IBSActionAnimator>(InAnimInstance);
		if (const FBSRiderFitPose* Pose = Hero ? Hero->GetRiderFitPose() : nullptr)
		{
			Fit = *Pose;
		}
	}

	/** After the frame's update: the clip stands where this frame shows it, and so does his body. */
	virtual void PreEvaluateAnimation(UAnimInstance* InAnimInstance) override
	{
		FBSSwayProxy::PreEvaluateAnimation(InAnimInstance);
		const IBSActionAnimator* Hero = Cast<IBSActionAnimator>(InAnimInstance);
		if (!Hero || !Hero->GetHandReachPose(Reach))
		{
			Reach = FBSHandReachPose();
		}
	}

	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override
	{
		const bool bDone = FBSSwayProxy::Evaluate_WithRoot(Output, InRootNode);
		if (InRootNode == GetRootNode() && Fit.IsActive())
		{
			FBSRiderFit::Apply(Output.Pose, Fit);
		}
		if (InRootNode == GetRootNode() && Reach.IsActive())
		{
			FBSHandReach::Apply(Output.Pose, Reach);
		}
		return bDone;
	}
};

FAnimInstanceProxy* UBSHeroAnimInstance::CreateAnimInstanceProxy()
{
	return new FBSHeroAnimProxy(this);
}
