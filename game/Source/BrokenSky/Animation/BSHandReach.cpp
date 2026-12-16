// The hands at work (AN, lane light, 14 Dec 2026): a hand's grasp brought to the thing it takes. See BSHandReach.h.

#include "BSHandReach.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"

// (Named apart from Mounts/BSRiderFit.cpp's own helpers, with which a unity build may join this file.)
namespace BSHandReachLocal
{
	const TCHAR* const ReachSides[2] = { TEXT("Left"), TEXT("Right") };
	const TCHAR* const GraspBones[3] = { TEXT("HandIndex2"), TEXT("HandMiddle2"), TEXT("HandThumb3") };
	/** The fingers whose tips are looked at: the tip is as far past the last joint as TipShare of the way from the joint before. */
	const TCHAR* const TipBones[3][2] = { { TEXT("HandIndex2"), TEXT("HandIndex3") }, { TEXT("HandMiddle2"), TEXT("HandMiddle3") }, { TEXT("HandThumb2"), TEXT("HandThumb3") } };
	constexpr double TipShare = 0.9;
	/** A fingertip's middle is never nearer the ground than this. */
	constexpr double FloorClear = 1.5;
	/** An arm is never straighter than this share of its length, nor a leg. */
	constexpr double ArmMost = 0.985;
	constexpr double LegMost = 0.995;
	/** What the body gives when the arm is too short: the back's bend, degrees, and the pelvis's way, centimetres. */
	constexpr double BackMost = 24.0;
	constexpr double PelvisMost = 24.0;
	/** The head's own turn to the thing, degrees, over what the clip looks: the neck has a third of it. */
	constexpr double LookMost = 32.0;

	FTransform InMesh(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Result = Pose[Bone];
		for (FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			Result = Result * Pose[Parent];
		}
		return Result;
	}

	FCompactPoseBoneIndex BoneOf(const FCompactPose& Pose, const TCHAR* Side, const TCHAR* Name)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(*FString::Printf(TEXT("%s%s"), Side, Name)));
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	/** A bone turned about its own place by a turn in the mesh's space. */
	void TurnBone(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& Turn)
	{
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone);
		const FQuat ParentTurn = Parent.IsValid() ? InMesh(Pose, Parent).GetRotation() : FQuat::Identity;
		Pose[Bone].SetRotation((ParentTurn.Inverse() * Turn * ParentTurn * Pose[Bone].GetRotation()).GetNormalized());
	}

	/** An arm or a leg whose end goes to a place: the middle joint opens or closes about its own hinge, then the whole
	 *  limb swings the short way there, so a small move is a small turn and a nearly straight limb does not flip. The
	 *  end bone keeps the turn it had. */
	void BringEnd(FCompactPose& Pose, FCompactPoseBoneIndex Upper, FCompactPoseBoneIndex Lower, FCompactPoseBoneIndex End, const FVector& To, const FQuat& EndTurn, double Most)
	{
		const FVector Root = InMesh(Pose, Upper).GetLocation();
		const FVector Joint = InMesh(Pose, Lower).GetLocation();
		const FVector Tip = InMesh(Pose, End).GetLocation();
		const FVector A = Joint - Root;
		const FVector B = Tip - Joint;
		const double LengthA = A.Size();
		const double LengthB = B.Size();
		if (LengthA < 1.0 || LengthB < 1.0 || FVector::DistSquared(To, Root) < 1.0)
		{
			return;
		}
		const double Distance = FMath::Clamp(FVector::Dist(To, Root), FMath::Abs(LengthA - LengthB) + 0.5, (LengthA + LengthB) * Most);
		FVector Hinge = FVector::CrossProduct(A / LengthA, B / LengthB);
		if (Hinge.SizeSquared() > 0.0025)
		{
			Hinge.Normalize();
			const double Now = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(A, B), Hinge), FVector::DotProduct(A, B));
			const double Wanted = FMath::Acos(FMath::Clamp((Distance * Distance - LengthA * LengthA - LengthB * LengthB) / (2.0 * LengthA * LengthB), -1.0, 1.0));
			TurnBone(Pose, Lower, FQuat(Hinge, Wanted - Now));
		}
		const FVector NewTip = InMesh(Pose, End).GetLocation();
		TurnBone(Pose, Upper, FQuat::FindBetweenVectors(NewTip - Root, To - Root));
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(End);
		Pose[End].SetRotation((InMesh(Pose, Parent).GetRotation().Inverse() * EndTurn).GetNormalized());
	}
}

float FBSHandReachAsk::ShareAt(float Seconds) const
{
	const float In = Before > 0.f ? FMath::Clamp((Seconds - (Contact - Before)) / Before, 0.f, 1.f) : (Seconds >= Contact ? 1.f : 0.f);
	const float Out = After > 0.f ? FMath::Clamp((Contact + Hold + After - Seconds) / After, 0.f, 1.f) : (Seconds <= Contact + Hold ? 1.f : 0.f);
	return FMath::SmoothStep(0.f, 1.f, FMath::Min(In, Out));
}

float FBSHandReachAsk::LookShareAt(float Seconds) const
{
	const float In = FMath::Clamp((Seconds - (Contact - Before - 0.06f)) / FMath::Max(Before - 0.04f, 0.1f), 0.f, 1.f);
	const float Out = FMath::Clamp((Contact + Hold + After + 0.04f - Seconds) / FMath::Max(After, 0.1f), 0.f, 1.f);
	return bLook ? FMath::SmoothStep(0.f, 1.f, FMath::Min(In, Out)) : 0.f;
}

namespace BSHandReachLocal
{
	/** A bone's turn in the mesh's space as the body was made (he faces the mesh's Y there). */
	FQuat MadeTurn(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		FTransform Result = Bones.GetRefPoseTransform(Bone);
		for (FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			Result = Result * Bones.GetRefPoseTransform(Parent);
		}
		return Result.GetRotation();
	}

	/** His head turned the rest of the way to a place: the neck first, then the head. */
	void Look(FCompactPose& Pose, const FVector& At, double Share)
	{
		const FCompactPoseBoneIndex Head = BoneOf(Pose, TEXT(""), TEXT("Head"));
		const FCompactPoseBoneIndex Neck = BoneOf(Pose, TEXT(""), TEXT("Neck"));
		if (!Head.IsValid())
		{
			return;
		}
		const FQuat Made = MadeTurn(Pose, Head).Inverse();
		double Left = LookMost * Share;
		for (const FCompactPoseBoneIndex Bone : { Neck, Head })
		{
			if (!Bone.IsValid())
			{
				continue;
			}
			const FTransform Now = InMesh(Pose, Head);
			const FVector Ahead = (Now.GetRotation() * Made).RotateVector(FVector::YAxisVector);
			const FVector Eyes = Now.GetLocation() + (Now.GetRotation() * Made).RotateVector(FVector(0.0, 8.0, 9.0));
			FVector Axis;
			double Angle = 0.0;
			FQuat::FindBetweenVectors(Ahead, At - Eyes).ToAxisAndAngle(Axis, Angle);
			const double Wanted = FMath::RadiansToDegrees(Angle) * Share * (Bone == Neck ? 0.35 : 1.0);
			const double Turn = FMath::Min(Wanted, Bone == Neck ? Left * 0.35 : Left);
			if (Turn > 0.05)
			{
				TurnBone(Pose, Bone, FQuat(Axis, FMath::DegreesToRadians(Turn)));
				Left -= Turn;
			}
		}
	}
}

void FBSHandReach::Apply(FCompactPose& Pose, const FBSHandReachPose& Reach)
{
	using namespace BSHandReachLocal;
	struct FArm
	{
		FCompactPoseBoneIndex Upper = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex Lower = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex Hand = FCompactPoseBoneIndex(INDEX_NONE);
		FQuat HandTurn = FQuat::Identity;
		FVector Wrist = FVector::ZeroVector;
		double Length = 0.0;
		bool bOn = false;
	};
	// The balls of his feet first: a clip's foot roll, made on the reference body, took a War Pig's 4 cm under the ground he
	// stood on. Such a foot is raised with its knee, keeping its turn. (The boots stay there: the pelvis's way below keeps
	// them where they are now.)
	for (int32 Side = 0; Side < 2 && Reach.Feet > 0.f; ++Side)
	{
		const FCompactPoseBoneIndex Upper = Reach.bToe[Side] ? BoneOf(Pose, ReachSides[Side], TEXT("UpLeg")) : FCompactPoseBoneIndex(INDEX_NONE);
		const FCompactPoseBoneIndex Lower = BoneOf(Pose, ReachSides[Side], TEXT("Leg"));
		const FCompactPoseBoneIndex Foot = BoneOf(Pose, ReachSides[Side], TEXT("Foot"));
		const FCompactPoseBoneIndex Toe = BoneOf(Pose, ReachSides[Side], TEXT("ToeBase"));
		if (Upper.IsValid() && Lower.IsValid() && Foot.IsValid() && Toe.IsValid())
		{
			const double Under = (Reach.ToeFloor[Side] - InMesh(Pose, Toe).GetLocation().Z) * Reach.Feet;
			if (Under > 0.0)
			{
				const FTransform Now = InMesh(Pose, Foot);
				BringEnd(Pose, Upper, Lower, Foot, Now.GetLocation() + FVector(0.0, 0.0, Under), Now.GetRotation(), LegMost);
			}
		}
	}

	FArm Arms[2];
	bool bAny = false;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Reach.Share[Side] <= 0.f && !Reach.bFloor)
		{
			continue;
		}
		FArm& Arm = Arms[Side];
		Arm.Upper = BoneOf(Pose, ReachSides[Side], TEXT("Arm"));
		Arm.Lower = BoneOf(Pose, ReachSides[Side], TEXT("ForeArm"));
		Arm.Hand = BoneOf(Pose, ReachSides[Side], TEXT("Hand"));
		if (!Arm.Upper.IsValid() || !Arm.Lower.IsValid() || !Arm.Hand.IsValid())
		{
			continue;
		}
		const FTransform Hand = InMesh(Pose, Arm.Hand);
		FVector Grasp = FVector::ZeroVector;
		int32 Found = 0;
		for (const TCHAR* Name : GraspBones)
		{
			const FCompactPoseBoneIndex Finger = BoneOf(Pose, ReachSides[Side], Name);
			if (Finger.IsValid())
			{
				Grasp += InMesh(Pose, Finger).GetLocation();
				++Found;
			}
		}
		Grasp = Found > 0 ? Grasp / Found : Hand.GetLocation();
		// The wrist goes as far as the grasp is to go: the hand itself keeps its turn and its fingers.
		Arm.HandTurn = Hand.GetRotation();
		Arm.Wrist = Hand.GetLocation() + (Reach.Grip[Side] - Grasp) * Reach.Share[Side];
		double Lift = 0.0;
		if (Reach.bFloor)
		{
			// (A War Pig's long hands would go into the earth where the others' are over it.)
			for (const auto& Tip : TipBones)
			{
				const FCompactPoseBoneIndex Before = BoneOf(Pose, ReachSides[Side], Tip[0]);
				const FCompactPoseBoneIndex Last = BoneOf(Pose, ReachSides[Side], Tip[1]);
				if (Before.IsValid() && Last.IsValid())
				{
					const double Joint = InMesh(Pose, Last).GetLocation().Z;
					const double End = Joint + (Joint - InMesh(Pose, Before).GetLocation().Z) * TipShare;
					Lift = FMath::Max(Lift, FloorClear - (FMath::Min(Joint, End) + Arm.Wrist.Z - Hand.GetLocation().Z));
				}
			}
			Arm.Wrist.Z += Lift;
		}
		if (Reach.Share[Side] <= 0.f && Lift <= 0.0)
		{
			continue;
		}
		Arm.Length = Pose[Arm.Lower].GetTranslation().Size() + Pose[Arm.Hand].GetTranslation().Size();
		Arm.bOn = true;
		bAny = true;
	}
	if (!bAny)
	{
		if (Reach.Look > 0.f)
		{
			Look(Pose, Reach.LookAt, Reach.Look);
		}
		return;
	}

	// How far the worst of the arms is short of its place, and the way its shoulder would have to go.
	const auto Short = [&Pose, &Arms](FVector& OutWay) -> double
	{
		double Worst = 0.0;
		for (const FArm& Arm : Arms)
		{
			if (Arm.bOn)
			{
				const FVector To = Arm.Wrist - InMesh(Pose, Arm.Upper).GetLocation();
				const double Over = To.Size() - Arm.Length * ArmMost;
				if (Over > Worst)
				{
					Worst = Over;
					OutWay = To.GetSafeNormal();
				}
			}
		}
		return Worst;
	};
	const FCompactPoseBoneIndex Hips = BoneOf(Pose, TEXT(""), TEXT("Hips"));
	FVector Way = FVector::ZeroVector;
	if (Hips.IsValid() && Short(Way) > 0.0)
	{
		struct FLeg
		{
			FCompactPoseBoneIndex Upper = FCompactPoseBoneIndex(INDEX_NONE);
			FCompactPoseBoneIndex Lower = FCompactPoseBoneIndex(INDEX_NONE);
			FCompactPoseBoneIndex Foot = FCompactPoseBoneIndex(INDEX_NONE);
			FTransform Stands;
		};
		FLeg Legs[2];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Legs[Side].Upper = BoneOf(Pose, ReachSides[Side], TEXT("UpLeg"));
			Legs[Side].Lower = BoneOf(Pose, ReachSides[Side], TEXT("Leg"));
			Legs[Side].Foot = BoneOf(Pose, ReachSides[Side], TEXT("Foot"));
			if (Legs[Side].Foot.IsValid())
			{
				Legs[Side].Stands = InMesh(Pose, Legs[Side].Foot);
			}
		}

		// The back first: two of its joints share the bend that brings the shoulder the missing way.
		double Bent = 0.0;
		for (const TCHAR* Name : { TEXT("Spine"), TEXT("Spine1") })
		{
			const FCompactPoseBoneIndex Joint = BoneOf(Pose, TEXT(""), Name);
			const double Missing = Short(Way);
			if (!Joint.IsValid() || Missing <= 0.0)
			{
				continue;
			}
			const FVector At = InMesh(Pose, Joint).GetLocation();
			const FArm& Arm = Arms[Arms[1].bOn ? 1 : 0];
			const FVector Lever = InMesh(Pose, Arm.Upper).GetLocation() - At;
			const FVector Axis = FVector::CrossProduct(Lever, Way);
			const double Size = Axis.Size();                   // the lever's length across the way
			if (Size < 4.0)
			{
				continue;
			}
			const double Wanted = FMath::RadiansToDegrees(FMath::Atan2(Missing, Size)) * (Bent > 0.0 ? 1.0 : 0.6);
			const double Degrees = FMath::Min(Wanted, BackMost * 0.5);
			TurnBone(Pose, Joint, FQuat(Axis / Size, FMath::DegreesToRadians(Degrees)));
			Bent += Degrees;
		}

		// Then the pelvis, as far as the legs let it; the boots stay where they stood.
		const double Missing = Short(Way);
		if (Missing > 0.0)
		{
			FVector Move = Way * FMath::Min(Missing * 1.15, PelvisMost);
			for (const FLeg& Leg : Legs)
			{
				if (!Leg.Upper.IsValid() || !Leg.Lower.IsValid() || !Leg.Foot.IsValid())
				{
					continue;
				}
				// No further from a boot than its leg is long.
				const double Length = (Pose[Leg.Lower].GetTranslation().Size() + Pose[Leg.Foot].GetTranslation().Size()) * LegMost;
				const FVector Top = InMesh(Pose, Leg.Upper).GetLocation() + Move;
				const FVector Out = Top - Leg.Stands.GetLocation();
				const double Over = Out.Size() - Length;
				if (Over > 0.0)
				{
					Move -= Out.GetSafeNormal() * Over;
				}
			}
			const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Hips);
			const FTransform ParentNow = Parent.IsValid() ? InMesh(Pose, Parent) : FTransform::Identity;
			Pose[Hips].AddToTranslation(ParentNow.InverseTransformVector(Move));
			for (const FLeg& Leg : Legs)
			{
				if (Leg.Upper.IsValid() && Leg.Lower.IsValid() && Leg.Foot.IsValid())
				{
					BringEnd(Pose, Leg.Upper, Leg.Lower, Leg.Foot, Leg.Stands.GetLocation(), Leg.Stands.GetRotation(), LegMost);
				}
			}
		}
	}
	for (const FArm& Arm : Arms)
	{
		if (Arm.bOn)
		{
			BringEnd(Pose, Arm.Upper, Arm.Lower, Arm.Hand, Arm.Wrist, Arm.HandTurn, ArmMost);
		}
	}
	if (Reach.Look > 0.f)
	{
		Look(Pose, Reach.LookAt, Reach.Look);
	}
}

bool FBSHandReach::GetGrasp(const USkeletalMeshComponent* Mesh, int32 Side, FVector& Out)
{
	if (!Mesh || Side < 0 || Side > 1)
	{
		return false;
	}
	FVector Sum = FVector::ZeroVector;
	for (const TCHAR* Name : BSHandReachLocal::GraspBones)
	{
		const FName Bone(*FString::Printf(TEXT("%s%s"), BSHandReachLocal::ReachSides[Side], Name));
		if (Mesh->GetBoneIndex(Bone) == INDEX_NONE)
		{
			return false;
		}
		Sum += Mesh->GetBoneLocation(Bone);
	}
	Out = Sum / 3.0;
	return true;
}

double FBSHandReach::GetLowest(const USkeletalMeshComponent* Mesh, int32 Side)
{
	double Lowest = 1.e3;
	for (const auto& Tip : BSHandReachLocal::TipBones)
	{
		const FName Before(*FString::Printf(TEXT("%s%s"), BSHandReachLocal::ReachSides[Side], Tip[0]));
		const FName Last(*FString::Printf(TEXT("%s%s"), BSHandReachLocal::ReachSides[Side], Tip[1]));
		if (Mesh && Mesh->GetBoneIndex(Before) != INDEX_NONE && Mesh->GetBoneIndex(Last) != INDEX_NONE)
		{
			const double Joint = Mesh->GetBoneLocation(Last).Z - Mesh->GetComponentLocation().Z;
			const double End = Joint + (Mesh->GetBoneLocation(Last).Z - Mesh->GetBoneLocation(Before).Z) * BSHandReachLocal::TipShare;
			Lowest = FMath::Min(Lowest, FMath::Min(Joint, End));
		}
	}
	return Lowest;
}
