#include "BSMountedGait.h"
#include "BSGaitPose.h"

bool FBSMountedGait::Bind(FName Id, const FBoneContainer& Bones)
{
	if (!TriedId.IsNone() && TriedId == Id && Serial == Bones.GetSerialNumber() && Bones.IsValid())
	{
		return bBound;
	}
	*this = {};
	if (!Bones.IsValid())
	{
		return false;
	}
	TriedId = Id;
	Serial = Bones.GetSerialNumber();
	static const FShape Shapes[] = {
		{TEXT("RidingHorse"), 153, 61, -62, 7, 17, {.8f, 1.2f, 5.f}},
		{TEXT("WhiteStag"), 152, 65, -68, 6, 12, {1.f, 1.3f, 4.8f}},
		{TEXT("WarBoar"), 111, 58, -62, 5, 11, {.5f, 1.f, 2.4f}},
		{TEXT("Wyrmling"), 121, 80, -58, 4, 12, {1.5f, 2.8f, 6.2f}, 7.5f},
		{TEXT("DuskLizard"), 121, 80, -58, 4, 12, {1.5f, 2.8f, 6.2f}, 7.5f},
		{TEXT("RiftStrider"), 142, 58, -62, 7, 17, {.7f, 1.5f, 3.5f}}
	};
	const FShape* Found = nullptr;
	for (const FShape& Candidate : Shapes)
	{
		if (Id == Candidate.Id)
		{
			Found = &Candidate;
			break;
		}
	}
	if (!Found)
	{
		return false;
	}
	// A reduced LOD needs a complete set of chains before we can take away the authored steps.
	auto Find = [&](FName Name)
	{
		const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	};
	const FCompactPoseBoneIndex Root = Find(TEXT("Hips"));
	if (!Root.IsValid())
	{
		return false;
	}
	Pelvis = Root.GetInt();
	static const FName Feet[] = {TEXT("LeftFrontFoot"), TEXT("RightFrontFoot"), TEXT("LeftHindFoot"), TEXT("RightHindFoot")};
	static const FName Toes[] = {TEXT("LeftFrontToeBase"), TEXT("RightFrontToeBase"), TEXT("LeftHindToeBase"), TEXT("RightHindToeBase")};
	for (int32 Leg = 0; Leg < 4; ++Leg)
	{
		const auto Ankle = Find(Feet[Leg]);
		const auto Tip = Find(Toes[Leg]);
		if (!Ankle.IsValid() || !Tip.IsValid() || Bones.GetParentBoneIndex(Tip) != Ankle)
		{
			return false;
		}
		const auto Knee = Bones.GetParentBoneIndex(Ankle);
		if (!Knee.IsValid() || !Bones.GetParentBoneIndex(Knee).IsValid())
		{
			return false;
		}
		Foot[Leg] = Ankle.GetInt();
		Toe[Leg] = Tip.GetInt();
	}
	Shape = Found;
	bBound = true;
	return true;
}

float FBSMountedGait::Measure(float Forward, float Right, float YawSpeed, float Dt)
{
	// Even with the saddle stationary, the front and hind feet trace arcs in opposite directions.
	const float Radius = .5f * (Shape->Front - Shape->Hind);
	const float Pivot = Radius * FMath::DegreesToRadians(YawSpeed);
	const FVector Motion(Forward, Right, Pivot);
	const float Speed = Motion.Size();
	if (Speed > 1.f)
	{
		// Reverse at the same instant as the capsule. Ease only the share of the two gaits.
		Travel = Motion / Speed;
		const float Alpha = Weight < .05f ? 1.f : 1.f - FMath::Exp(-18.f * Dt);
		const float Across = FMath::Sqrt(Right * Right + Pivot * Pivot) / Speed;
		Side = FMath::Lerp(Side, FMath::SmoothStep(.50f, .94f, Across), Alpha);
	}
	// Walk across with overlapping supports. At a trot, lengthen the step and let both pairs fly.
	const float Pace = FMath::SmoothStep(70.f, 300.f, Speed);
	Duty = FMath::Lerp(.52f, .265f, Pace);
	SideCm = Shape->Cycle * FMath::Lerp(.29f, 1.f, Pace);
	LiftCm = FMath::Lerp(8.f, 18.f, Pace);
	return Speed;
}

void FBSMountedGait::Apply(FCompactPose& Pose, const FTransform& ToWorld, FBSMountedSupport& Support) const
{
	if (!bBound || Weight * Fade < .001f || Serial != Pose.GetBoneContainer().GetSerialNumber())
	{
		Support.bActive = false;
		return;
	}
	using namespace BSGaitPose;
	float StepCm[2] = {};
	float Height[2] = {};
	float Swing[2] = {};
	const bool bAcross = Side > .94f;
	const bool bFollow = Side > .02f && Fade > .95f && Weight > (bAcross ? .06f : .2f);
	const bool bContinue = bFollow && Support.bActive && Support.Serial == Serial;
	const bool bReverse = bContinue && FVector::DotProduct(Travel, Support.Direction) < 0.;
	Support.bActive = bFollow;
	Support.Serial = Serial;
	Support.Direction = Travel;
	float Down = Give;
	if (Side > .001f)
	{
		Down = FMath::Lerp(Give, 5.5f + 1.8f * FMath::Cos(4.f * PI * (Phase - .5f * Duty)), Side);
		Down += Shape->DiagonalGive * 4.f * Side * (1.f - Side);
		for (int32 Pair = 0; Pair < 2; ++Pair)
		{
			// At constant speed the negative slope cancels the root travel during stance.
			const float T = FMath::Frac(Phase + .5f * Pair);
			const float S = FMath::Max(0.f, (T - Duty) / (1.f - Duty));
			Swing[Pair] = S;
			StepCm[Pair] = SideCm * (.5f * Duty - T + S * S * (3.f - 2.f * S));
			Height[Pair] = LiftCm * FMath::Square(FMath::Sin(PI * S));
		}
	}
	const FVector Drop(0, 0, -Weight * Fade * Down);
	Shift(Pose, FCompactPoseBoneIndex(Pelvis), Drop);
	const double Yaw = Travel.Z / (.5 * (Shape->Front - Shape->Hind));
	for (int32 Leg = 0; Leg < 4; ++Leg)
	{
		const bool bFront = Leg < 2;
		const FVector Point = InMesh(Pose, FCompactPoseBoneIndex(Toe[Leg])).GetTranslation() - Drop;
		// v + omega cross r at the individual foot. Mesh X points to the left.
		const double Left = -Travel.Y - Yaw * Point.Y;
		const double Forward = Travel.X + Yaw * Point.X;
		FVector Delta = FVector::ZeroVector;
		if (Side < .999f)
		{
			// The sampled stroke already contains the graph's blend back to the standing pose.
			// Only limit it near idle, so that the small idle movement never becomes a step.
			const float Limit = 95.f * (1.f - Side) * Weight;
			const float Stroke = FMath::Clamp(static_cast<float>(Point.Y) - (bFront ? Shape->Front : Shape->Hind), -Limit, Limit);
			const float Lift = Point.Z - (bFront ? Shape->FrontZ : Shape->HindZ);
			const float Sign = Travel.X < 0. ? -1.f : 1.f;
			Delta = FVector(Left * Stroke * Reach * Sign, (Forward * Sign * Reach - 1.) * Stroke,
				.08f * FMath::Clamp(Lift, 0.f, 45.f * Weight * (1.f - Side)));
		}
		if (Side > .001f)
		{
			const int32 Pair = (Leg == 0 || Leg == 3) ? 1 : 0;
			const double Lead = (Leg % 2 == 0 ? Left : -Left);
			// Leave a wider base at a walk so the gathering foot can reverse beside the planted one.
			const float Base = (Leg % 2 == 0 ? 4.5f : -4.5f) * (18.f - LiftCm) / 10.f;
			Delta += Weight * Side * FVector(Left * StepCm[Pair] + Base, 7. * Lead + (bFront ? -4. : 4.) + Forward * StepCm[Pair], Height[Pair]);
			if (bFollow)
			{
				// Use the displayed mesh transform. On a pivot the world spot traces an arc in
				// the mesh. On a reversal keep the old lead until the foot has lifted.
				auto& Contact = Support.Toes[Leg];
				const float S = Swing[Pair];
				const FVector Wanted = Point + Delta;
				// On a diagonal the walking clip and the lateral pair can lift at different times.
				// Use the height of their combined pose, with a shorter hold than on a pure strafe.
				const float RestZ = bFront ? Shape->FrontZ : Shape->HindZ;
				const bool bDown = bAcross ? S <= 0.f : Wanted.Z <= RestZ + 1.25f * Weight;
				if (!bContinue)
				{
					Contact = {};
				}
				if (bDown)
				{
					if (!Contact.bDown)
					{
						Contact.World = ToWorld.TransformPosition(Wanted);
					}
					Contact.Carry = ToWorld.InverseTransformPosition(Contact.World) - Wanted;
					Contact.Release = 0.f;
				}
				else if (bReverse)
				{
					Contact.Carry = Contact.Previous - Wanted;
					Contact.Release = bAcross ? S : Phase;
				}
				else if (!bAcross && Contact.bDown)
				{
					Contact.Release = Phase;
				}
				// Bound any abrupt proxy correction. Vertical contact belongs to the terrain fit.
				Contact.Carry.Z = 0.;
				const float Free = bDown ? 0.f : (bAcross ? FMath::SmoothStep(Contact.Release, 1.f, S)
					: FMath::SmoothStep(0.f, .21f, FMath::Frac(1.f + Phase - Contact.Release)));
				Delta += Contact.Carry.GetClampedToMaxSize(bAcross ? 30. : 8. * Weight) * (1.f - Free);
				if (Free >= 1.f)
				{
					Contact.Carry = FVector::ZeroVector;
				}
				Contact.Previous = Point + Delta;
				Contact.bDown = bDown;
			}
		}
		Step(Pose, FCompactPoseBoneIndex(Foot[Leg]), Fade * Delta - Drop, FVector::RightVector, true);
	}
}
