#include "BSMountAnimInstance.h"
#include "BSGaitPose.h"
#include "BrokenSky.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

/**
 * The mount's step between the graph and the sway: the ground's fit, then a bone pinned in the mesh's space (PinBone).
 * The pin is laid on the finished pose, so it holds whatever the clips, their blends and the fit make of the bone's
 * parents (a sword keyed through the arm that threw it shakes between the arm's keys; pinned, it lies).
 */
struct FBSMountStep : public FBSGroundStep
{
	FBSMountedGait Ridden;
	FBSMountedSupport Support;
	FName PinBone;
	FTransform PinInMesh = FTransform::Identity;
	float PinWeight = 0.f;

	// ---- The feet that hold the floor (IBSActionAnimator::SetStandingFeet). The clips of the demon stand differently
	// from each other, by 10 to 27 cm a foot, so every blend between two of them carried his standing feet over the
	// floor (his Awakening into his stance, his stance into his walk's start, his stop into his stance). A foot whose
	// toe joint is at its standing height stands: while the body stands or walks (bHoldFeet) its toe is kept at the
	// world's place where it stood, the leg bent to it, until its clip lifts it; in the air it comes back to its
	// clip's own place within a few frames. Under a one-shot clip (an attack, the stomp) nothing is held: a standing
	// foot keeps the offset it has and moves exactly as its clip moves it, so the clip plays as it was made, from where
	// the feet stood.
	struct FFoot
	{
		FName Bones[4];                              // the upper and the lower bone, the ankle, the toe joint
		bool bHeld = false;                          // its toe is kept where it stood
		bool bBarred = false;                        // let go because the leg would not reach: not held until it is back at its clip's place
		FVector2D HeldAt = FVector2D::ZeroVector;    // the world's place of its toe while held
		FVector2D Off = FVector2D::ZeroVector;       // where its toe is shown, from where its clip has it (the world's cm)
	};
	TArray<FFoot, TInlineAllocator<2>> Feet;
	float ToeRest = 0.f;
	bool bHoldFeet = false;
	float FeetSeconds = 0.f;
	float FeetMostOff = 0.f;   // the last pose's: the furthest a foot was shown from its clip's place
	int32 FeetLetGo = 0;       // how often a held foot was let go because its leg would not reach
	/** A toe joint this far over its standing height still stands; a held foot is let go when its leg would have to
	 *  reach further than this (a turn on the spot); a foot in the air comes back to its clip with this time constant. */
	static constexpr float FeetStandsCm = 1.5f;
	static constexpr float FeetReachCm = 40.f;
	static constexpr float FeetLetGoSeconds = 0.05f;

	/** A bone's place in the mesh's space as this pose has it, from the root down (none: the mesh's own). */
	static FTransform InMesh(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<32>> Chain;
		for (FCompactPoseBoneIndex Each = Bone; Each.GetInt() != INDEX_NONE; Each = Pose.GetParentBoneIndex(Each))
		{
			Chain.Add(Each);
		}
		FTransform Out = FTransform::Identity;
		for (int32 Index = Chain.Num() - 1; Index >= 0; --Index)
		{
			Out = Pose[Chain[Index]] * Out;
		}
		return Out;
	}

	void HoldFeet(FPoseContext& Output, const FTransform& ComponentToWorld)
	{
		const float Seconds = FeetSeconds;
		FeetSeconds = 0.f;
		if (Feet.IsEmpty())
		{
			return;
		}
		FCompactPose& Pose = Output.Pose;
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const float Size = FMath::Max(static_cast<float>(ComponentToWorld.GetScale3D().Z), 0.01f);
		const float Left = FMath::Exp(-Seconds / FeetLetGoSeconds);
		float MostOff = 0.f;
		for (FFoot& Foot : Feet)
		{
			FCompactPoseBoneIndex Index[4] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
			bool bAll = true;
			for (int32 Each = 0; Each < 4; ++Each)
			{
				const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Foot.Bones[Each]);
				Index[Each] = MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
				bAll &= Index[Each].GetInt() != INDEX_NONE;
			}
			if (!bAll)
			{
				continue;
			}
			const FTransform Above = InMesh(Pose, Pose.GetParentBoneIndex(Index[0]));
			FTransform Upper = Pose[Index[0]] * Above;
			FTransform Lower = Pose[Index[1]] * Upper;
			const FTransform Ankle = Pose[Index[2]] * Lower;
			const FVector Toe = (Pose[Index[3]] * Ankle).GetTranslation();
			const FVector ToeInWorld = ComponentToWorld.TransformPosition(Toe);
			const FVector2D ClipAt(ToeInWorld.X, ToeInWorld.Y);
			const bool bStands = Toe.Z <= ToeRest + FeetStandsCm;
			if (bStands && bHoldFeet && !Foot.bBarred)
			{
				if (!Foot.bHeld)
				{
					Foot.bHeld = true;
					Foot.HeldAt = ClipAt + Foot.Off;   // where it is shown now: nothing jumps
				}
				Foot.Off = Foot.HeldAt - ClipAt;
				if (Foot.Off.SizeSquared() > FMath::Square(FeetReachCm * Size))
				{
					Foot.bHeld = false;
					Foot.bBarred = true;
					++FeetLetGo;
				}
			}
			else
			{
				Foot.bHeld = false;
				if (!bStands || Foot.bBarred)
				{
					Foot.Off *= Left;
					if (Foot.Off.SizeSquared() < 0.01)
					{
						Foot.Off = FVector2D::ZeroVector;
						Foot.bBarred = false;
					}
				}
			}
			MostOff = FMath::Max(MostOff, static_cast<float>(Foot.Off.Size()));
			if (Foot.Off.SizeSquared() < 0.0025)
			{
				continue;
			}
			// The ankle goes as far over the floor as the toe, at the clip's own height and turn.
			const FVector Shift = ComponentToWorld.InverseTransformVector(FVector(Foot.Off.X, Foot.Off.Y, 0.0));
			FVector End = Ankle.GetTranslation();
			const FVector Target = End + FVector(Shift.X, Shift.Y, 0.0);
			BSTwoBoneReach(Upper, Lower, End, Target, FVector::RightVector);   // (a mesh faces its own +Y: a straight leg bends forward)
			Pose[Index[0]] = Upper.GetRelativeTransform(Above);
			Pose[Index[0]].NormalizeRotation();
			Pose[Index[1]] = Lower.GetRelativeTransform(Upper);
			Pose[Index[1]].NormalizeRotation();
			const FTransform Moved(Ankle.GetRotation(), End, Ankle.GetScale3D());
			Pose[Index[2]] = Moved.GetRelativeTransform(Lower);
			Pose[Index[2]].NormalizeRotation();
		}
		FeetMostOff = MostOff;
	}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FBSGroundStep::PreUpdate(Instance, DeltaSeconds);
		if (const UBSMountAnimInstance* Owner = Cast<UBSMountAnimInstance>(Instance))   // Cast kept: the instance's own pose step (a friend) reads its private state
		{
			Owner->FeetHeldOffCm = FeetMostOff;
			Owner->FeetLetGoCount = FeetLetGo;
			PinBone = Owner->PinnedBone;
			PinInMesh = Owner->PinnedInMesh;
			PinWeight = Owner->PinnedWeight;
			// (Another list of bones, any of them: the feet are made anew, and nothing held or shifted is kept.)
			const int32 Legs = Owner->FeetBones.Num() / 4;
			bool bSameFeet = Feet.Num() == Legs;
			for (int32 Leg = 0; Leg < Legs && bSameFeet; ++Leg)
			{
				for (int32 Bone = 0; Bone < 4 && bSameFeet; ++Bone)
				{
					bSameFeet = Feet[Leg].Bones[Bone] == Owner->FeetBones[Leg * 4 + Bone];
				}
			}
			if (!bSameFeet)
			{
				Feet.Reset();
				for (int32 Leg = 0; Leg < Legs; ++Leg)
				{
					FFoot& Foot = Feet.AddDefaulted_GetRef();
					for (int32 Bone = 0; Bone < 4; ++Bone)
					{
						Foot.Bones[Bone] = Owner->FeetBones[Leg * 4 + Bone];
					}
				}
			}
			ToeRest = Owner->FeetToeRestCm;
			// (A one-shot clip plays as it was made: an attack, the stomp, the Awakening. One that is blending out is over,
			// and a paused one, his kneel, still plays. The held gait's own start and stop are the walk.)
			const UAnimMontage* Montage = Owner->GetCurrentActiveMontage();
			const bool bClip = Montage && Montage != Owner->GaitMontage.Get() && !Owner->Montage_GetIsStopped(Montage);
			bHoldFeet = Owner->bFeetWanted && !Owner->bDead && !bClip;
			FeetSeconds += DeltaSeconds;
		}
	}

	virtual void PreEvaluate(UAnimInstance* Instance) override
	{
		FBSGroundStep::PreEvaluate(Instance);
		// This step is constructed only by UBSMountAnimInstance::MakePoseStep.
		const auto& Source = *static_cast<const UBSMountAnimInstance*>(Instance);
		Ridden = Source.RiddenStep;
		if (Ridden.Shape)
		{
			Ridden.Fade = (1.f - Source.AirAlpha) * (1.f - Source.DeadAlpha) * BSGaitPose::FreeSlot(Source, Source.OneShotSlot);
		}
	}

	virtual void Evaluate(FPoseContext& Output, const FTransform& ComponentToWorld) override
	{
		Ridden.Apply(Output.Pose, ComponentToWorld, Support);
		FBSGroundStep::Evaluate(Output, ComponentToWorld);
		HoldFeet(Output, ComponentToWorld);
		if (PinWeight <= 0.f || PinBone.IsNone())
		{
			return;
		}
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(PinBone);
		const FCompactPoseBoneIndex Bone = MeshIndex != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex)) : FCompactPoseBoneIndex(INDEX_NONE);
		if (Bone.GetInt() == INDEX_NONE)
		{
			return;
		}
		// Its parents' place in the mesh's space as this pose has them, from the root down.
		const FTransform Parent = InMesh(Output.Pose, Output.Pose.GetParentBoneIndex(Bone));
		const FTransform Held = PinInMesh.GetRelativeTransform(Parent);
		if (PinWeight >= 1.f)
		{
			Output.Pose[Bone] = Held;
		}
		else
		{
			FTransform Mixed;
			Mixed.Blend(Output.Pose[Bone], Held, PinWeight);
			Output.Pose[Bone] = Mixed;
		}
		Output.Pose[Bone].NormalizeRotation();
	}
};

TSharedPtr<FBSPoseStep> UBSMountAnimInstance::MakePoseStep()
{
	return MakeShared<FBSMountStep>();
}

void UBSMountAnimInstance::PinBone(FName Bone, const FTransform& InMesh, float Weight)
{
	PinnedBone = Bone;
	PinnedInMesh = InMesh;
	PinnedWeight = FMath::Clamp(Weight, 0.f, 1.f);
}

void UBSMountAnimInstance::HoldGait(FName Clip, float Seconds, float WalkPhase, float BlendIn, float BlendOut)
{
	GaitClip = Clip;
	GaitSeconds = Seconds;
	GaitPhase = WalkPhase;
	GaitBlendIn = BlendIn;
	GaitBlendOut = BlendOut;
}

int32 UBSMountAnimInstance::UpdateHeldGait(float DeltaSeconds)
{
	UAnimMontage* Montage = GaitMontage.Get();
	const bool bPlays = Montage && Montage_IsActive(Montage);
	if (bDead || GaitClip.IsNone())
	{
		// The walk itself, or standing: the start's or the stop's clip gives way.
		if (bPlays)
		{
			Montage_Stop(GaitBlendOut, Montage);
		}
		GaitMontage.Reset();
		GaitShownClip = NAME_None;
		return (!bDead && GaitPhase >= 0.f) ? 2 : 0;
	}
	if (GaitShownClip != GaitClip || !bPlays)
	{
		// A new piece: its clip on the slot, held (its time is given every frame; it neither runs nor ends by itself).
		const TObjectPtr<UAnimSequenceBase>* Clip = NamedClips.Find(GaitClip);
		Montage = (Clip && *Clip) ? PlaySlotAnimationAsDynamicMontage(*Clip, OneShotSlot, GaitBlendIn, GaitBlendOut, 1.f, 1, -1.f, FMath::Max(GaitSeconds, 0.f)) : nullptr;
		if (!Montage)
		{
			GaitMontage.Reset();
			GaitShownClip = NAME_None;
			return GaitPhase >= 0.f ? 2 : 0;
		}
		Montage_Pause(Montage);
		GaitMontage = Montage;
		GaitShownClip = GaitClip;
		GaitClipAge = 0.f;
	}
	GaitClipAge += DeltaSeconds;
	Montage_SetPosition(Montage, FMath::Clamp(GaitSeconds, 0.f, FMath::Max(Montage->GetPlayLength() - 0.001f, 0.f)));
	// Under it: a start comes out of standing and gives way to the walk's first frame; a stop comes out of the walk and
	// gives way to standing. The change is made once the clip has the whole body (its blend in is over).
	const bool bIn = GaitClipAge <= GaitBlendIn + 0.05f;
	if (GaitPhase >= 0.f)
	{
		return bIn ? 1 : 2;
	}
	return bIn ? 0 : 1;
}

float UBSMountAnimInstance::GetClipTime(FName Name) const
{
	const TObjectPtr<UAnimSequenceBase>* Clip = NamedClips.Find(Name);
	const UAnimMontage* Montage = GetCurrentActiveMontage();
	if (!Clip || !*Clip || !Montage || Montage->GetFirstAnimReference() != *Clip)
	{
		return -1.f;
	}
	return Montage_GetPosition(Montage);
}

bool UBSMountAnimInstance::BringClipTo(FName Name, float Seconds)
{
	const TObjectPtr<UAnimSequenceBase>* Clip = NamedClips.Find(Name);
	const UAnimMontage* Montage = GetCurrentActiveMontage();
	if (!Clip || !*Clip || !Montage || Montage->GetFirstAnimReference() != *Clip)
	{
		return false;
	}
	// (Only forwards, and not for less than a millisecond: a clip that is there already is left alone.)
	const float To = FMath::Min(Seconds, Montage->GetPlayLength());
	if (Montage_GetPosition(Montage) < To - 0.001f)
	{
		Montage_SetPosition(Montage, To);
	}
	return true;
}

void UBSMountAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const ACharacter* Body = Cast<ACharacter>(GetOwningActor());     // the hero who rides it, or a creature
	if (!Body)
	{
		return;
	}
	const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(const_cast<ACharacter*>(Body));
	if (PartsOf.Get() != Body)
	{
		PartsOf = Body;
		RiderMount = Hero ? Body->FindComponentByClass<UBSMountComponent>() : nullptr;
	}
	const UCharacterMovementComponent* Move = Body->GetCharacterMovement();
	// A mesh at 0.95 takes strides 0.95 as long: speeds are compared and the stride advanced in the clips' own size.
	const USkeletalMeshComponent* Component = GetOwningComponent();
	const float Scale = Component ? FMath::Max(static_cast<float>(Component->GetComponentScale().Z), 0.01f) : 1.f;

	// ---- Measure ----
	const FVector Velocity = Body->GetVelocity();
	const float Yaw = static_cast<float>(Body->GetActorRotation().Yaw);
	const FRotator Facing(0.f, Yaw, 0.f);

	GroundSpeed = static_cast<float>(Velocity.Size2D()) / Scale;
	ForwardSpeed = static_cast<float>(Facing.UnrotateVector(FVector(Velocity.X, Velocity.Y, 0.f)).X) / Scale;
	bMoving = GroundSpeed > 8.f;
	const float TopSpeed = Hero ? Hero->GetTopSpeed() : (Move ? Move->MaxWalkSpeed : 1.f);
	SpeedShare = FMath::Clamp(GroundSpeed * Scale / FMath::Max(TopSpeed, 1.f), 0.f, 1.f);

	bInAir = Move && Move->IsFalling();
	VerticalSpeed = Velocity.Z;

	if (Hero)
	{
		TurnRate = Hero->GetTurnRate();
	}
	else
	{
		// A creature has no turn rate of its own to ask for: it is read off its facing.
		TurnRate = (bYawKnown && DeltaSeconds > KINDA_SMALL_NUMBER) ? FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / DeltaSeconds : 0.f;
	}
	// Use the yaw actually covered, also on a remote pawn. Ignore a discontinuous teleport.
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(LastYaw, Yaw);
	const float MeasuredTurn = bYawKnown && FMath::Abs(DeltaYaw) < 90.f && DeltaSeconds > KINDA_SMALL_NUMBER
		? DeltaYaw / DeltaSeconds : 0.f;
	LastYaw = Yaw;
	bYawKnown = true;
	TurnBend = FMath::FInterpTo(TurnBend, FMath::Clamp(TurnRate / FMath::Max(FullBendTurnRate, 1.f) + LookBend, -1.f, 1.f), DeltaSeconds, 5.f);
	BendLeft = FMath::Max(-TurnBend, 0.f);
	BendRight = FMath::Max(TurnBend, 0.f);

	const UBSMountComponent* Mount = Hero ? RiderMount.Get() : nullptr;
	bRidden = Mount && Mount->IsMounted();

	// ---- Gait weights by speed ----
	float StepSpeed = GroundSpeed;
	if (bRidden)
	{
		if (RiddenStep.Bind(Mount->GetSpec().Id, GetRequiredBones()))
		{
			StepSpeed = RiddenStep.Measure(ForwardSpeed, Facing.UnrotateVector(Velocity).Y / Scale, MeasuredTurn, DeltaSeconds);
		}
	}
	else
	{
		RiddenStep = {};
	}
	const float Moving = FMath::Clamp(StepSpeed / FMath::Max(WalkClipSpeed * 0.5f, 1.f), 0.f, 1.f);
	const float Trotting = FMath::SmoothStep(WalkToTrotStart, FMath::Max(TrotFullSpeed, WalkToTrotStart + 1.f), StepSpeed);
	const float Galloping = FMath::SmoothStep(TrotToGallopStart, FMath::Max(GallopFullSpeed, TrotToGallopStart + 1.f), StepSpeed);
	const bool bBacking = ForwardSpeed < -10.f && (!RiddenStep.Shape || ForwardSpeed < -.2f * StepSpeed);

	const float WantedIdle = 1.f - Moving;
	const float WantedBack = bBacking ? Moving : 0.f;
	const float Forward = bBacking ? 0.f : Moving;
	const float WantedWalk = Forward * (1.f - Trotting);
	const float WantedTrot = Forward * Trotting * (1.f - Galloping);
	const float WantedGallop = Forward * Trotting * Galloping;

	const float Ease = RiddenStep.Shape ? 14.f : WeightEase;
	IdleWeight = FMath::FInterpTo(IdleWeight, WantedIdle, DeltaSeconds, Ease);
	WalkWeight = FMath::FInterpTo(WalkWeight, WantedWalk, DeltaSeconds, Ease);
	TrotWeight = FMath::FInterpTo(TrotWeight, WantedTrot, DeltaSeconds, Ease);
	GallopWeight = FMath::FInterpTo(GallopWeight, WantedGallop, DeltaSeconds, Ease);
	BackWeight = FMath::FInterpTo(BackWeight, WantedBack, DeltaSeconds, Ease);

	const float Total = IdleWeight + WalkWeight + TrotWeight + GallopWeight + BackWeight;
	if (Total > KINDA_SMALL_NUMBER)
	{
		IdleWeight /= Total;
		WalkWeight /= Total;
		TrotWeight /= Total;
		GallopWeight /= Total;
		BackWeight /= Total;
	}
	// A walk whose start and stop are clips of their own (HoldGait): the legs are where the body's mover says, not where
	// the speed would put them.
	const int32 HeldGait = (GaitClip.IsNone() && GaitPhase < 0.f && !GaitMontage.IsValid()) ? 0 : UpdateHeldGait(DeltaSeconds);
	if (HeldGait != 0)
	{
		IdleWeight = HeldGait == 1 ? 1.f : 0.f;
		WalkWeight = HeldGait == 2 ? 1.f : 0.f;
		TrotWeight = GallopWeight = BackWeight = 0.f;
	}

	auto Share = [](float Weight, float SumSoFar) { return SumSoFar > KINDA_SMALL_NUMBER ? Weight / SumSoFar : 0.f; };
	// Keep the rider's moving weights. Replace only the mount's forward stroke with the side step.
	const float Clip = 1.f - RiddenStep.Side;
	float Sum = IdleWeight + (1.f - IdleWeight) * RiddenStep.Side + WalkWeight * Clip;
	BlendWalk = Share(WalkWeight * Clip, Sum);
	Sum += TrotWeight * Clip;
	BlendTrot = Share(TrotWeight * Clip, Sum);
	Sum += GallopWeight * Clip;
	BlendGallop = Share(GallopWeight * Clip, Sum);
	Sum += BackWeight * Clip;
	BlendBack = Share(BackWeight * Clip, Sum);

	// ---- The stride: one phase for all gaits, advanced by the ground covered ----
	const float MovingWeight = WalkWeight + TrotWeight + GallopWeight + BackWeight;
	float Stride = WalkClipSpeed * WalkClipSeconds;
	if (MovingWeight > KINDA_SMALL_NUMBER)
	{
		Stride = (WalkWeight * WalkClipSpeed * WalkClipSeconds + TrotWeight * TrotClipSpeed * TrotClipSeconds
			+ GallopWeight * GallopClipSpeed * GallopClipSeconds + BackWeight * BackClipSpeed * BackClipSeconds) / MovingWeight;
	}
	if (RiddenStep.Shape)
	{
		RiddenStep.Weight = MovingWeight;
		const FVector3f& Give = RiddenStep.Shape->Give;
		RiddenStep.Give = (WalkWeight * Give.X + TrotWeight * Give.Y + GallopWeight * Give.Z) / FMath::Max(MovingWeight, .001f);
		RiddenStep.Reach = 1.f + (.04f * WalkWeight + .065f * TrotWeight + .11f * GallopWeight) / FMath::Max(MovingWeight, .001f);
		// The blend with idle shortens both the authored stroke and the lateral one.
		Stride = FMath::Lerp(Stride * RiddenStep.Reach, RiddenStep.SideCm, RiddenStep.Side) * FMath::Max(.05f, MovingWeight);
	}
	if (!bInAir)
	{
		// Standing with a gait still fading out: the legs finish the stride instead of freezing in it.
		const bool bStepping = RiddenStep.Shape ? StepSpeed > 1.f : bMoving;
		const float Settle = bStepping ? 0.f : 1.4f * MovingWeight;
		Phase = FMath::Frac(Phase + StepSpeed * DeltaSeconds / FMath::Max(Stride, 1.f) + Settle * DeltaSeconds);
	}
	if (HeldGait != 0 && GaitPhase >= 0.f)
	{
		Phase = FMath::Frac(GaitPhase);
	}
	RiddenStep.Phase = Phase;
#if !BS_PUBLIC_BUILD
	static const bool bCheckStride = FParse::Param(FCommandLine::Get(), TEXT("BSCheckStride"));
	if (bCheckStride && RiddenStep.Shape && Body->IsLocallyControlled() && StepSpeed > 8.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSRidden id=%s stride=%.2f phase=%.4f side=%.3f right=%.3f turn=%.3f speed=%.1f"),
			*RiddenStep.Shape->Id.ToString(), Stride, Phase, RiddenStep.Side, RiddenStep.Travel.Y, RiddenStep.Travel.Z, StepSpeed);
	}
#endif
	WalkTime = Phase * WalkClipSeconds;
	TrotTime = Phase * TrotClipSeconds;
	GallopTime = Phase * GallopClipSeconds;
	BackTime = Phase * BackClipSeconds;

	AirAlpha = FMath::FInterpTo(AirAlpha, bInAir ? 1.f : 0.f, DeltaSeconds, 12.f);
	if (bInAir && Move)
	{
		// 1 just off the ground, 0 at the top, -1 coming down as fast as it went up. On the ground the last
		// value stays while AirAlpha fades.
		const float Rise = FMath::Clamp(VerticalSpeed / FMath::Max(Move->JumpZVelocity, 1.f), -1.f, 1.f);
		AirTime = (1.f - Rise) * 0.5f * AirClipSeconds;
	}

	// ---- A creature's stance and death ----
	GrazeAlpha = FMath::FInterpTo(GrazeAlpha, (Stance == TEXT("Graze") && !bMoving && !bDead) ? 1.f : 0.f, DeltaSeconds, 3.f);
	AlertAlpha = FMath::FInterpTo(AlertAlpha, (Stance == TEXT("Alert") && !bMoving && !bDead) ? 1.f : 0.f, DeltaSeconds, 6.f);
	ChargeAlpha = FMath::FInterpTo(ChargeAlpha, (Stance == TEXT("Charge") && !bDead) ? 1.f : 0.f, DeltaSeconds, 10.f);
	DeadAlpha = FMath::FInterpTo(DeadAlpha, bDead ? 1.f : 0.f, DeltaSeconds, 20.f);
	if (bDead)
	{
		DeathTime = FMath::Min(DeathTime + DeltaSeconds, FMath::Max(DeathClipSeconds - 0.001f, 0.f));
	}

	// ---- One-shots: arriving (under a rider only), the jump's push and landing ----
	if (!bAppeared)
	{
		bAppeared = true;
		if (Hero)
		{
			PlayOneShot(AppearClip, 0.f, 0.f, 0.2f);
		}
	}
	if (bInAir && !bWasInAir && VerticalSpeed > 100.f)
	{
		PlayOneShot(JumpStartClip, JumpPushStart, 0.05f, 0.15f, 1.2f);
	}
	else if (!bInAir && bWasInAir)
	{
		// Landing at speed: only the touch and the first give show, then the gait has the legs again.
		const bool bLandsMoving = GroundSpeed > 150.f;
		PlayOneShot(JumpLandClip, JumpLandStart, 0.05f, bLandsMoving ? 0.2f : 0.25f, 1.f, bLandsMoving ? 0.12f : -1.f);
	}
	bWasInAir = bInAir;
}

bool UBSMountAnimInstance::GetGait(FBSAnimGait& Out) const
{
	Out = FBSAnimGait();
	Out.bMount = true;
	Out.Phase = Phase;
	Out.IdleWeight = IdleWeight;
	Out.WalkWeight = WalkWeight;
	Out.TrotWeight = TrotWeight;
	Out.GallopWeight = GallopWeight;
	Out.BackWeight = BackWeight;
	Out.AirAlpha = AirAlpha;
	Out.AirTime = AirTime;
	Out.AirClipSeconds = AirClipSeconds;
	Out.GallopClipSeconds = GallopClipSeconds;
	Out.GallopClipSpeed = GallopClipSpeed;
	return true;
}

FString UBSMountAnimInstance::DescribeClips() const
{
	return FString::Printf(TEXT(" (%d clips by name, death %s)"), NamedClips.Num(), DeathClipSeconds > 0.f ? TEXT("held") : TEXT("laid down by hand"));
}

bool UBSMountAnimInstance::HasClip(FName Name) const
{
	const TObjectPtr<UAnimSequenceBase>* Clip = NamedClips.Find(Name);
	return Clip && *Clip;
}

bool UBSMountAnimInstance::PlayClip(FName Name, float BlendIn, float BlendOut, float PlayFor, float PlayRate)
{
	const TObjectPtr<UAnimSequenceBase>* Clip = NamedClips.Find(Name);
	if (!Clip || !*Clip || bDead)
	{
		return false;
	}
	if (PlayFor < 0.f && GroundSpeed > RunningClipSpeed)
	{
		PlayFor = RunningClipSeconds;
	}
	PlayRate = FMath::Max(PlayRate, 0.05f);
	// (PlayFor is in seconds as they pass; the one-shot counts in the clip's own.)
	PlayOneShot(*Clip, 0.f, BlendIn, BlendOut, PlayRate, PlayFor >= 0.f ? PlayFor * PlayRate : PlayFor);
	return true;
}

void UBSMountAnimInstance::StopClip(float BlendOut)
{
	if (!bDead)
	{
		StopSlotAnimation(FMath::Max(BlendOut, 0.f), OneShotSlot);
	}
}

bool UBSMountAnimInstance::SetDead(bool bNowDead)
{
	if (bNowDead && !bDead)
	{
		DeathTime = 0.f;
		StopSlotAnimation(0.1f, OneShotSlot);
	}
	bDead = bNowDead;
	return DeathClipSeconds > 0.f;
}

void UBSMountAnimInstance::PlayOneShot(UAnimSequenceBase* Clip, float StartAt, float BlendIn, float BlendOut, float PlayRate, float PlayFor)
{
	if (Clip)
	{
		// The montage starts to blend out this long before the clip's end; negative lets the blend end with the clip.
		const float BlendOutBeforeEnd = PlayFor >= 0.f ? FMath::Max(Clip->GetPlayLength() - StartAt - PlayFor, 0.f) : -1.f;
		PlaySlotAnimationAsDynamicMontage(Clip, OneShotSlot, BlendIn, BlendOut, PlayRate, 1, BlendOutBeforeEnd, StartAt);
	}
}
