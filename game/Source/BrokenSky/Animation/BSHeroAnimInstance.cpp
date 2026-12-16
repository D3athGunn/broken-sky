#include "BSHeroAnimInstance.h"
#include "BSHeroStride.h"
#include "BSCombatComponent.h"
#include "BSGaitPose.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "BSDeathFix.h"
#include "BSGameSettings.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/Skeleton.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimNodeBase.h"
#include "BonePose.h"

void UBSHeroAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	// The upper-body slot in a group of its own, told to the skeleton every time: the asset need not be touched.
	if (USkeleton* Skeleton = CurrentSkeleton)
	{
		Skeleton->RegisterSlotNode(UpperBodySlot);
		if (Skeleton->GetSlotGroupName(UpperBodySlot) != UpperBodyGroup)
		{
			Skeleton->SetSlotGroupName(UpperBodySlot, UpperBodyGroup);
		}
	}
}

// pig-fall-002: the before of the tests (the arms as the shared death clip has them, whatever the hero holds).
static TAutoConsoleVariable<int32> CVarBSOldWayDeathFix(TEXT("bs.OldWay.DeathFix"), 0,
	TEXT("1: a dead hero's arms move as the shared death clip has them, whatever he holds (BSDeathFix.h not laid on), as before pig-fall-002. Tests only."), ECVF_Cheat);

/** The hero's step on the graph's pose (FBSPoseStep): the death fix's turns and lift (BSDeathFix.h), then the fit to the
 *  ground. */
struct FBSHeroPoseStep : public FBSGroundStep
{
	FBSHeroStridePose Stride;
	FBSHeroStrideBones StrideBones;
	float CutAt = -1.f;
	TArray<TPair<FName, FQuat>, TInlineAllocator<8>> DeathTurns;
	float DeathLiftCm = 0.f;

	virtual void PreEvaluate(UAnimInstance* Instance) override
	{
		FBSGroundStep::PreEvaluate(Instance);
		const UBSHeroAnimInstance* Hero = Cast<UBSHeroAnimInstance>(Instance);   // Cast kept: the instance's own pose step reads its state
		DeathTurns.Reset();
		DeathLiftCm = 0.f;
		Stride = {};
		CutAt = Hero && !Hero->bDead ? Hero->FlurryAt : -1.f;
		if (Hero)
		{
			if (Hero->BodyGait && Hero->WalkWeight + Hero->RunWeight > .001f)
			{
				// The legs may keep stepping under an upper-body action. Never turn its arms,
				// or add a step over a landing, stop, mount, swim or glide.
				const float GroundShare = (1.f - Hero->AirAlpha) * (1.f - Hero->RideAlpha) * (1.f - Hero->SwimAlpha)
					* (1.f - Hero->GlideAlpha) * (1.f - Hero->DeadAlpha) * BSGaitPose::FreeSlot(*Hero, Hero->OneShotSlot);
				const float FreeArms = (1.f - Hero->UpperAlpha) * (1.f - Hero->StaffHoldAlpha) * (1.f - Hero->WadeAlpha);
				Stride = Hero->BodyGait->Sample(Hero->Phase, Hero->WalkWeight * GroundShare, Hero->RunWeight * GroundShare, FreeArms);
			}
			// after the frame's update (the montage moved on, UpdateDeathFix ran with this frame's body): the fix for the
			// pose about to be made, at the clip's second it shows
			Hero->GetDeathFixAhead(0.f, DeathTurns, DeathLiftCm);
		}
	}

	virtual void Evaluate(FPoseContext& Output, const FTransform& ComponentToWorld) override
	{
		Stride.Apply(Output.Pose, StrideBones);
		if (CutAt > .37f && CutAt < 2.16f)
		{
			// The channel already leads with a step. Alternate the two arms through its held section, then
			// give the clip its own recovery. Positive Y in the mesh is negative Y in the source action.
			using namespace BSGaitPose;
			const float Weight = FMath::Min3(1.f, (CutAt - .37f) / .18f, (2.16f - CutAt) / .23f);
			const float Phase = (CutAt - .65f) * 4.f * UE_PI;
			const float Across = FMath::Sin(Phase);
			const float Lift = FMath::Cos(Phase) * 17.f;
			const auto Rotate = [Weight](FVector Axis, float Degrees)
			{
				return FQuat(Axis, FMath::DegreesToRadians(Degrees * Weight));
			};
			FCompactPose& Pose = Output.Pose;
			Turn(Pose, Index(Pose, TEXT("Spine")), Rotate(FVector::UpVector, -12.f * Across));
			Turn(Pose, Index(Pose, TEXT("RightArm")), Rotate(FVector::ForwardVector, Lift) * Rotate(FVector::UpVector, 19.f - 22.f * Across));
			Turn(Pose, Index(Pose, TEXT("LeftArm")), Rotate(FVector::ForwardVector, -Lift) * Rotate(FVector::UpVector, -19.f - 22.f * Across));
		}
		if (DeathTurns.Num())
		{
			// each turn laid after the bone's own, in its own axes, as the fix was measured (q' = q * turn)
			const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
			for (const TPair<FName, FQuat>& Turn : DeathTurns)
			{
				const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Turn.Key);
				const FCompactPoseBoneIndex Bone = Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
				if (Bone.IsValid())
				{
					FTransform& Local = Output.Pose[Bone];
					Local.SetRotation((Local.GetRotation() * Turn.Value).GetNormalized());
				}
			}
		}
		if (DeathLiftCm > 0.001f)
		{
			// the body lifted: the Hips moved along the world's up, brought into the mesh's space through the component (its
			// turn and its scale) and into the Hips' parent's space through the bones above it
			const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
			const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(TEXT("Hips"));
			const FCompactPoseBoneIndex Hips = Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
			if (Hips.IsValid())
			{
				FTransform Above = FTransform::Identity;
				for (FCompactPoseBoneIndex Parent = Output.Pose.GetParentBoneIndex(Hips); Parent.IsValid(); Parent = Output.Pose.GetParentBoneIndex(Parent))
				{
					Above = Above * Output.Pose[Parent];
				}
				const FVector UpInMesh = ComponentToWorld.InverseTransformVector(FVector(0.0, 0.0, DeathLiftCm));
				Output.Pose[Hips].AddToTranslation(Above.InverseTransformVector(UpInMesh));
			}
		}
		FBSGroundStep::Evaluate(Output, ComponentToWorld);
	}
};

TSharedPtr<FBSPoseStep> UBSHeroAnimInstance::MakePoseStep()
{
	return MakeShared<FBSHeroPoseStep>();
}

void UBSHeroAnimInstance::UpdateDeathFix(const IBSHeroPawn* Body, float DeltaSeconds)
{
	DeathTurns.Reset();
	DeathLiftCm = 0.f;
	if (!bDeathFixLive)
	{
		DeathFixShare = 0.f;
		bDeathClipRuns = false;
		return;
	}
	// its share: the death poses' in what shows (his death clip on the slot, blending in and out, and the graph's hold).
	// GetInstanceForMontage, not GetActiveInstanceForMontage: a stopped montage leaves the active list as its blend out
	// begins, and the fix would go at once while the clip still shows (a hero stood up before the clip's end).
	const FAnimMontageInstance* Death = DeathMontage.IsValid() ? GetInstanceForMontage(DeathMontage.Get()) : nullptr;
	const float OnSlot = Death ? FMath::Clamp(Death->GetWeight(), 0.f, 1.f) : 0.f;
	DeathFixShare = 1.f - (1.f - FMath::Clamp(DeadAlpha, 0.f, 1.f)) * (1.f - OnSlot);
	if (!bDead && DeathFixShare <= 0.001f)
	{
		// up again and the death shows no more
		bDeathFixLive = false;
		bDeathClipRuns = false;
		DeathFixShare = 0.f;
		DeathFixSets[0] = DeathFixSets[1] = DeathFixSets[2] = nullptr;
		return;
	}
	// The clip's second the pose is at: the montage's own place while it is on the slot (it runs on through its blend out
	// when he is stood up early, and it is stopped 0.25 s before the clip's end, where the graph's hold of the last frame
	// comes in over it: DeadAlpha); the clip's end when the montage is gone and only the hold shows.
	const float ClipAt = Death ? FMath::Clamp(Death->GetPosition(), 0.f, DeathClipSeconds) : DeathClipSeconds;
	DeathFixSeconds = FMath::Lerp(ClipAt, DeathClipSeconds, FMath::Clamp(DeadAlpha, 0.f, 1.f));
	bDeathClipRuns = Death && Death->IsPlaying();
	DeathFixCheckLeft -= DeltaSeconds;
	if (!Body)
	{
		// no body to ask: nothing is laid on (and nothing of a body he had before), at once
		DeathFixCheckLeft = 0.f;
		DeathFixRace = NAME_None;
		DeathFixSets[0] = DeathFixSets[1] = DeathFixSets[2] = nullptr;
	}
	else if (DeathFixCheckLeft <= 0.f || Body->GetIdentity().RaceId != DeathFixRace || Body->GetIdentity().bFemale != bDeathFixFemale)
	{
		// what he holds: the sockets of the pieces he has drawn (every machine dresses him alike, so all choose alike).
		// Asked every 0.25 s, and at once when his race or sex is another than the sets were chosen for.
		DeathFixCheckLeft = 0.25f;
		DeathFixRace = Body->GetIdentity().RaceId;
		bDeathFixFemale = Body->GetIdentity().bFemale;
		TArray<FBSCarriedPiece> Pieces;
		Body->GetCarriedGear(Pieces);
		TArray<FName> Drawn;
		for (const FBSCarriedPiece& Piece : Pieces)
		{
			if (Piece.bDrawn && Piece.Mesh)
			{
				Drawn.Add(Piece.Socket);
			}
		}
		const FBSHeroIdentity& Who = Body->GetIdentity();
		DeathFixSets[0] = BSDeathFix::Find(EBSDeathFixPart::Left, Who.RaceId, Who.bFemale, Drawn);
		DeathFixSets[1] = BSDeathFix::Find(EBSDeathFixPart::Right, Who.RaceId, Who.bFemale, Drawn);
		DeathFixSets[2] = BSDeathFix::Find(EBSDeathFixPart::Body, Who.RaceId, Who.bFemale, Drawn);
	}
	// the turns and the lift at the second the pose is at now (DescribeDeathFix; the step asks for its own, a frame on)
	GetDeathFixAhead(0.f, DeathTurns, DeathLiftCm);
}

void UBSHeroAnimInstance::GetDeathFixAhead(float Ahead, TArray<TPair<FName, FQuat>, TInlineAllocator<8>>& OutTurns, float& OutLiftCm) const
{
	OutTurns.Reset();
	OutLiftCm = 0.f;
	if (!bDeathFixLive || DeathFixShare <= 0.f || CVarBSOldWayDeathFix.GetValueOnGameThread() != 0)
	{
		return;
	}
	const float Time = bDeathClipRuns ? FMath::Min(DeathFixSeconds + FMath::Max(Ahead, 0.f), DeathClipSeconds) : DeathFixSeconds;
	for (const FBSDeathFixSet* Set : DeathFixSets)
	{
		if (Set)
		{
			for (const FBSDeathFixBone& Bone : Set->Bones)
			{
				OutTurns.Add(TPair<FName, FQuat>(Bone.Bone, FQuat::Slerp(FQuat::Identity, Bone.TurnAt(Time), DeathFixShare).GetNormalized()));
			}
			OutLiftCm += Set->LiftAt(Time) * DeathFixShare;
		}
	}
}

FString UBSHeroAnimInstance::DescribeDeathFix() const
{
	auto Named = [](const FBSDeathFixSet* Set) { return Set ? Set->Name.ToString() : FString(TEXT("none")); };
	// what is laid on, not only what is chosen: the lift and the largest of the bones' turns as worked out for this frame
	double Largest = 0.0;
	int32 Large = 0;
	for (const TPair<FName, FQuat>& Turn : DeathTurns)
	{
		const double Degrees = FMath::RadiansToDegrees(Turn.Value.AngularDistance(FQuat::Identity));   // either sign alike
		Largest = FMath::Max(Largest, Degrees);
		Large += Degrees >= 10.0 ? 1 : 0;
	}
	return FString::Printf(TEXT("%s,%s,%s share %.3f at %.3f s lift %.2f cm, %d turns to %.1f degrees (%d of 10 or more)%s"), *Named(DeathFixSets[0]), *Named(DeathFixSets[1]),
		*Named(DeathFixSets[2]), DeathFixShare, DeathFixSeconds, DeathLiftCm, DeathTurns.Num(), Largest, Large,
		CVarBSOldWayDeathFix.GetValueOnGameThread() != 0 ? TEXT(" (bs.OldWay.DeathFix 1: not laid on)") : TEXT(""));
}

// design point 16 (armour-001, answer B): a worn cloak's cloth lies over a blade carried at the hip, and the blade does
// not move. 0 leaves the capsule out (the before of the test armour_hip_cloak).
static TAutoConsoleVariable<int32> CVarSwayHipBlades(TEXT("bs.SwayHipBlades"), 1,
	TEXT("1: on modular bodies a blade stowed at the hip is a capsule the cloak's sway keeps off (the cloth lies over it); 0: not"));

static constexpr float HipBladeRadiusCm = 3.f;   // a blade and its scabbard's half width, with a little air

void UBSHeroAnimInstance::GatherSwayCapsules(TArray<FBSSwayWorldCapsule, TInlineAllocator<2>>& Out) const
{
	// A blade at the hip (Gear_HipL, Gear_HipR): a capsule along it, from its grip to its point (a held piece's length
	// is its +Z), so the cloak's hem is pushed out and hangs over it.
	const USkeletalMeshComponent* BodyMesh = GetOwningComponent();
	if (BodyMesh && CVarSwayHipBlades.GetValueOnAnyThread() != 0)
	{
		static const FString Hip(TEXT("Gear_Hip"));
		for (const USceneComponent* Child : BodyMesh->GetAttachChildren())
		{
			const UStaticMeshComponent* Piece = Cast<UStaticMeshComponent>(Child);
			const UStaticMesh* Shape = (Piece && Piece->IsVisible()) ? Piece->GetStaticMesh() : nullptr;
			if (!Shape || !Piece->GetAttachSocketName().ToString().StartsWith(Hip))
			{
				continue;
			}
			const FBox Box = Shape->GetBoundingBox();
			const FTransform& Place = Piece->GetComponentTransform();
			FBSSwayWorldCapsule Blade;
			Blade.A = Place.TransformPosition(FVector(0.0, 0.0, Box.Min.Z));
			Blade.B = Place.TransformPosition(FVector(0.0, 0.0, Box.Max.Z));
			Blade.Radius = HipBladeRadiusCm * static_cast<float>(Place.GetMaximumAxisScale());
			Out.Add(Blade);
		}
	}
	if (!bOnMount)
	{
		return;
	}
	const UBSMountComponent* Mount = PartsOf.IsValid() ? HeroMount.Get() : nullptr;
	const USkeletalMeshComponent* Under = Mount ? Mount->GetMountMesh() : nullptr;
	const IBSActionAnimator* Body = Under ? Cast<IBSActionAnimator>(Under->GetAnimInstance()) : nullptr;
	const FBSSwayProfile* Data = Body ? Body->GetSwayProfileData() : nullptr;
	if (Data && Data->bHasRiderBack)
	{
		// where the mount's last finished pose has its back (a frame old at most: the rider hangs on that pose too)
		FBSSwayWorldCapsule Back;
		Back.A = Under->GetSocketLocation(Data->RiderBack.From);
		Back.B = Under->GetSocketLocation(Data->RiderBack.To);
		const float Size = static_cast<float>(Under->GetComponentScale().GetAbsMax());
		Back.Radius = Data->RiderBack.RadiusCm * Size;
		Back.A.Z -= Data->RiderBack.DropCm * Size;
		Back.B.Z -= Data->RiderBack.DropCm * Size;
		Out.Add(Back);
	}
}

void UBSHeroAnimInstance::UpdateBrace(const ACharacter& Hero)
{
	// Stand Fast and Firm Stance use the same breathing loop, frames 8 through 38 at 30 fps.
	// The guard state is authoritative in solo play and replicated for a joined hero.
	constexpr float HoldStart = 8.f / 30.f;
	constexpr float HoldEnd = 38.f / 30.f;
	const UBSCombatComponent* Unit = Hero.FindComponentByClass<UBSCombatComponent>();
	const bool bHolding = Unit && Unit->IsGuarding() && !bDead;
	// A newly relevant hero may have the guard flag before (or without) the clip.
	// A Skirmisher's Slip Step talent can give the same flag without a brace, so
	// only the Firm Stance cue can request one on that class.
	if (!bBraceRequested && (!bHolding || Unit->GetClassId() == TEXT("cl_skirmisher")))
	{
		return;
	}
	UAnimMontage* Action = Brace.Get();
	const bool bPlaying = Action && Montage_IsPlaying(Action);
	if (!bHolding)
	{
		// A preview plays once. A network guard can still arrive during that play.
		if (!bBraceHeld && bPlaying && !bDead)
		{
			return;
		}
		if (bBraceHeld && bPlaying && !bDead)
		{
			Montage_SetPosition(Action, HoldEnd);
			if (Action->IsValidSlot(UpperBodySlot))
			{
				UpperTimeLeft = Action->GetPlayLength() - HoldEnd;
			}
		}
		bBraceRequested = bBraceHeld = false;
		Brace.Reset();
		return;
	}
	bBraceRequested = true;
	bBraceHeld = true;
	const bool bUseUpper = bUpperBodyLayer && (bOnMount || bInAir || GroundSpeed > UpperBodyMinSpeed);
	if (!bPlaying || bUseUpper != Action->IsValidSlot(UpperBodySlot))
	{
		// A new attack owns its slot until it finishes. Stand again if its guard is still live.
		if (bGettingOn || bGettingOff || SwimAlpha > .1f)
		{
			return;
		}
		for (const FAnimMontageInstance* Other : MontageInstances)
		{
			if (Other && Other->IsActive() && Other->Montage != Action)
			{
				return;
			}
		}
		const float Position = bPlaying ? Montage_GetPosition(Action) : HoldStart;
		if (bPlaying)
		{
			Montage_Stop(.1f, Action);
		}
		if (PlayAction(TEXT("StandFast"), 1.f, .1f, .12f) > 0.f)
		{
			Montage_SetPosition(Brace.Get(), Position);
			if (bUseUpper)
			{
				UpperTimeLeft = Brace->GetPlayLength() - Position;
			}
		}
		return;
	}
	const float At = Montage_GetPosition(Action);
	if (At >= HoldEnd)
	{
		const float Next = HoldStart + FMath::Fmod(At - HoldEnd, HoldEnd - HoldStart);
		Montage_SetPosition(Action, Next);
		if (bUseUpper)
		{
			UpperTimeLeft = Action->GetPlayLength() - Next;
		}
	}
}

void UBSHeroAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (UAnimMontage* Action = Flurry.Get(); Action && Montage_IsPlaying(Action))
	{
		// Use the actual channel and its effective lead-in and duration. The last beat trails into recovery.
		APawn* BodyOwner = TryGetPawnOwner();
		const UBSCombatComponent* Unit = BodyOwner ? BodyOwner->FindComponentByClass<UBSCombatComponent>() : nullptr;
		const float Cutting = Unit ? Unit->FlurryClock() : -1.f;
		FlurryAt = Cutting >= 0.f ? Cutting : FlurryAt >= 1.8f ? FlurryAt + DeltaSeconds : -1.f;
	}
	else
	{
		FlurryAt = -1.f;
	}
	if (UAnimMontage* Action = Preparing.Get())
	{
		if (!Montage_IsPlaying(Action))
		{
			Preparing.Reset();
		}
		else if (Montage_GetPosition(Action) >= SnapAt)
		{
			// Account for the fraction of a frame past the change of speed.
			const float Over = Montage_GetPosition(Action) - SnapAt;
			const float Rate = Montage_GetPlayRate(Action);
			const float Position = SnapAt + Over / FMath::Max(Rate, .05f);
			Montage_SetPosition(Action, Position);
			Montage_SetPlayRate(Action, 1.f);
			if (Action->IsValidSlot(UpperBodySlot))
			{
				UpperTimeLeft = FMath::Max(Action->GetPlayLength() - Position, 0.f);
			}
			Preparing.Reset();
		}
	}

	APawn* Owner = TryGetPawnOwner();
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Owner);
	const ACharacter* Hero = Body ? Cast<ACharacter>(Owner) : nullptr;
	if (!Hero)
	{
		return;
	}
	if (PartsOf.Get() != Owner)
	{
		PartsOf = Owner;
		HeroMount = Hero->FindComponentByClass<UBSMountComponent>();
		HeroGlide = Hero->FindComponentByClass<UBSGlideComponent>();
		HeroSwim = Hero->FindComponentByClass<UBSSwimComponent>();
	}

	// ---- Measure ----
	const FVector Velocity = Hero->GetVelocity();
	const FRotator Facing(0.f, Hero->GetActorRotation().Yaw, 0.f);
	const FVector Local = Facing.UnrotateVector(FVector(Velocity.X, Velocity.Y, 0.f));

	GroundSpeed = Velocity.Size2D();
	ForwardSpeed = Local.X;
	RightSpeed = Local.Y;
	bMoving = GroundSpeed > 8.f;
	MoveDirection = bMoving ? FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) : 0.f;
	SpeedShare = FMath::Clamp(GroundSpeed / FMath::Max(Body->GetTopSpeed(), 1.f), 0.f, 1.f);

	const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	bInAir = Move && Move->IsFalling();
	VerticalSpeed = Velocity.Z;

	// A ground action (Gather, the hands' work) never holds him: it is let go as soon as he moves, leaves the ground or
	// gets on a mount (anim-001). What is left of the step he came with, in its first moment, is no move of his.
	if (!GroundActionPlaying.IsNone())
	{
		if (!IsActionPlaying(GroundActionPlaying))
		{
			GroundActionPlaying = NAME_None;
		}
		else if ((GroundActionSeconds += DeltaSeconds, GroundSpeed > GroundActionStopSpeed && GroundActionSeconds > GroundActionGrace) || bInAir || SwimAlpha > 0.f || RidesNow())
		{
			GroundActionPlaying = NAME_None;
			StopAction(GroundActionStopBlend);
		}
	}

	TurnRate = Body->GetTurnRate();
	const float WantedLean = FMath::Clamp(TurnRate / 180.f, -1.f, 1.f) * SpeedShare * MaxLean;
	Lean = FMath::FInterpTo(Lean, WantedLean, DeltaSeconds, 6.f);
	RunTurnLeftAlpha = FMath::Clamp(-Lean / FMath::Max(MaxLean, 1.f), 0.f, 1.f);
	RunTurnRightAlpha = FMath::Clamp(Lean / FMath::Max(MaxLean, 1.f), 0.f, 1.f);

	if (const UBSMountComponent* Mount = HeroMount.Get())
	{
		const EBSMountState State = Mount->GetState();
		bOnMount = State != EBSMountState::OnFoot;
		bGettingOn = State == EBSMountState::GettingOn;
		bGettingOff = State == EBSMountState::GettingOff;
		SeatAlpha = Mount->GetSeatAlpha();
		RiderFit = Mount->GetRiderFitPose();
		if (bOnMount)
		{
			// The riding set of this mount (its row's RideSet); none, or a name the Blueprint does not know, rides the
			// shared set. It stays as it is on foot: nothing of the seat shows there.
			RideSet = static_cast<float>(RideSetNames.IndexOfByKey(Mount->GetSpec().RideSet) + 1);
		}
	}

	// ---- Ground weights: how much of each pose, by speed and by direction ----
	const float Moving = FMath::Clamp(GroundSpeed / FMath::Max(WalkClipSpeed * 0.6f, 1.f), 0.f, 1.f);
	const float Running = FMath::Clamp((GroundSpeed - WalkToRunStart) / FMath::Max(RunFullSpeed - WalkToRunStart, 1.f), 0.f, 1.f);

	// Direction: shares of forward, back, left and right; they add up to 1.
	const float Along = bMoving ? Local.X / GroundSpeed : 1.f;
	const float Across = bMoving ? Local.Y / GroundSpeed : 0.f;
	const float Sum = FMath::Max(FMath::Abs(Along) + FMath::Abs(Across), KINDA_SMALL_NUMBER);
	const float ForwardShare = FMath::Max(Along, 0.f) / Sum;
	const float BackShare = FMath::Max(-Along, 0.f) / Sum;
	const float LeftShare = FMath::Max(-Across, 0.f) / Sum;
	const float RightShare = FMath::Max(Across, 0.f) / Sum;

	const float WantedIdle = 1.f - Moving;
	const float WantedWalk = Moving * ForwardShare * (1.f - Running);
	const float WantedRun = Moving * ForwardShare * Running;
	const float WantedBack = Moving * BackShare;
	const float WantedLeft = Moving * LeftShare;
	const float WantedRight = Moving * RightShare;

	// Starting from standing: enter the stride where its boots are nearest to the idle's (each gait says where),
	// and let it take over fast. The capsule reaches full speed in a quarter of a second; a stride that fades in
	// slower than that is half idle while the ground already runs under it, and that is the slide.
	const bool bStarting = WantedIdle < IdleWeight - 0.02f;
	if (bMoving && IdleWeight > 0.95f && !bInAir && !bOnMount)
	{
		Phase = FMath::Abs(Along) >= FMath::Abs(Across)
			? (Along >= 0.f ? StartPhaseForward : StartPhaseBack)
			: (Across < 0.f ? StartPhaseLeft : StartPhaseRight);
	}
	const float Ease = bStarting ? WeightEaseStart : WeightEase;

	IdleWeight = FMath::FInterpTo(IdleWeight, WantedIdle, DeltaSeconds, Ease);
	WalkWeight = FMath::FInterpTo(WalkWeight, WantedWalk, DeltaSeconds, Ease);
	RunWeight = FMath::FInterpTo(RunWeight, WantedRun, DeltaSeconds, Ease);
	BackWeight = FMath::FInterpTo(BackWeight, WantedBack, DeltaSeconds, Ease);
	StrafeLeftWeight = FMath::FInterpTo(StrafeLeftWeight, WantedLeft, DeltaSeconds, Ease);
	StrafeRightWeight = FMath::FInterpTo(StrafeRightWeight, WantedRight, DeltaSeconds, Ease);

	// Turning on the spot: the turn clips take the idle's place by the turn rate, and are read by the angle turned.
	const float Turning = (bInAir || bOnMount) ? 0.f
		: (1.f - Moving) * FMath::Clamp((FMath::Abs(TurnRate) - TurnStartRate) / FMath::Max(TurnFullRate - TurnStartRate, 1.f), 0.f, 1.f);
	BlendTurnLeft = FMath::FInterpTo(BlendTurnLeft, TurnRate < 0.f ? Turning : 0.f, DeltaSeconds, WeightEase);
	BlendTurnRight = FMath::FInterpTo(BlendTurnRight, TurnRate > 0.f ? Turning : 0.f, DeltaSeconds, WeightEase);
	TurnPhase = FMath::Frac(TurnPhase + FMath::Abs(TurnRate) * DeltaSeconds / FMath::Max(TurnClipDegrees, 1.f));
	TurnTime = TurnPhase * TurnClipSeconds;

	const float Total = IdleWeight + WalkWeight + RunWeight + BackWeight + StrafeLeftWeight + StrafeRightWeight;
	if (Total > KINDA_SMALL_NUMBER)
	{
		IdleWeight /= Total;
		WalkWeight /= Total;
		RunWeight /= Total;
		BackWeight /= Total;
		StrafeLeftWeight /= Total;
		StrafeRightWeight /= Total;
	}

	// The same weights as a chain of two-way blends (see the header).
	auto Share = [](float Weight, float SumSoFar) { return SumSoFar > KINDA_SMALL_NUMBER ? Weight / SumSoFar : 0.f; };
	float Running1 = IdleWeight + WalkWeight;
	BlendWalk = Share(WalkWeight, Running1);
	Running1 += RunWeight;
	BlendRun = Share(RunWeight, Running1);
	Running1 += BackWeight;
	BlendBack = Share(BackWeight, Running1);
	Running1 += StrafeLeftWeight;
	BlendStrafeLeft = Share(StrafeLeftWeight, Running1);
	Running1 += StrafeRightWeight;
	BlendStrafeRight = Share(StrafeRightWeight, Running1);

	// ---- The stride: one phase for all locomotion clips, advanced by the ground covered ----
	// A body with other legs than the clips were made on covers that much more or less ground a stride.
	const float BodyStride = Body->GetStrideScale();
	const USkeletalMeshComponent* Mesh = GetOwningComponent();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const FName MeshName = Asset ? Asset->GetFName() : NAME_None;
	if (StrideMesh != MeshName)
	{
		StrideMesh = MeshName;
		BodyGait = FBSHeroStride::Find(MeshName);
	}
	const float WalkStride = WalkClipSpeed * WalkClipSeconds * BodyStride * (BodyGait ? BodyGait->Walk.Distance : 1.f);
	const float RunStride = RunClipSpeed * RunClipSeconds * BodyStride * (BodyGait ? BodyGait->Run.Distance : 1.f);
	const float BackStride = BackClipSpeed * BackClipSeconds * BodyStride;
	const float StrafeStride = StrafeClipSpeed * StrafeClipSeconds * BodyStride;
	const float MovingWeight = WalkWeight + RunWeight + BackWeight + StrafeLeftWeight + StrafeRightWeight;
	float Stride = WalkStride;
	if (MovingWeight > KINDA_SMALL_NUMBER)
	{
		Stride = (WalkWeight * WalkStride + RunWeight * RunStride + BackWeight * BackStride
			+ (StrafeLeftWeight + StrafeRightWeight) * StrafeStride) / MovingWeight;
	}
	if (!bOnMount && !bInAir)
	{
		// on a told flight of stairs the ground fit shortens the step to a tread's going: the clips are read faster by as much
		Phase = FMath::Frac(Phase + GroundSpeed * DeltaSeconds / FMath::Max(Stride * TakeGroundStride(Stride), 1.f));
	}
	WalkTime = Phase * WalkClipSeconds;
	RunTime = Phase * RunClipSeconds;
	BackTime = Phase * BackClipSeconds;
	StrafeTime = Phase * StrafeClipSeconds;
#if !BS_PUBLIC_BUILD
	static const bool bCheckStride = FParse::Param(FCommandLine::Get(), TEXT("BSCheckStride"));
	if (bCheckStride && Owner->IsLocallyControlled() && !bOnMount && !bInAir && WalkWeight + RunWeight > .95f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSStride mesh=%s fit=%s stride=%.2f phase=%.4f walk=%.3f run=%.3f"),
			*MeshName.ToString(), BodyGait ? *BodyGait->Mesh.ToString() : TEXT("none"), Stride, Phase, WalkWeight, RunWeight);
	}
#endif

	// ---- Air and riding ----
	AirAlpha = FMath::FInterpTo(AirAlpha, (bInAir && !bOnMount) ? 1.f : 0.f, DeltaSeconds, 12.f);
	// While he gets on and off the one-shot clip shows him; under it he is seated, so its blends meet the seat.
	RideAlpha = bOnMount ? 1.f : 0.f;

	// ---- A staff in the hand is carried upright: the graph lays A_Hero_StaffHold over the right arm by this ----
	StaffHoldCheckLeft -= DeltaSeconds;
	if (StaffHoldCheckLeft <= 0.f)
	{
		StaffHoldCheckLeft = 0.15f;
		FBSCarriedPiece Piece;
		bStaffInHand = !StaffHoldSocket.IsNone() && Body->GetCarriedPiece(EBSGearSlot::MainHand, Piece)
			&& Piece.bDrawn && Piece.Socket == StaffHoldSocket;
	}
	StaffHoldAlpha = FMath::FInterpTo(StaffHoldAlpha, (bStaffInHand && !bOnMount && !bDead) ? 1.f : 0.f, DeltaSeconds, StaffHoldEase);
	if (bOnMount)
	{
		// The rider moves in step with the mount: its gallop loop is read at the mount's own stride phase.
		FBSAnimGait MountGait;
		const FBSAnimGait* MountAnim = nullptr;
		if (const UBSMountComponent* Mount = HeroMount.Get())
		{
			if (const USkeletalMeshComponent* MountMesh = Mount->GetMountMesh())
			{
				const IBSActionAnimator* Under = Cast<IBSActionAnimator>(MountMesh->GetAnimInstance());
				MountAnim = (Under && Under->GetGait(MountGait) && MountGait.bMount) ? &MountGait : nullptr;
			}
		}
		const float Strides = static_cast<float>(FMath::Max(RideStridesPerClip, 1));
		float WantedGallop = SpeedShare;
		if (MountAnim)
		{
			const float Step = LastMountPhase < 0.f ? 0.f : FMath::Frac(MountAnim->Phase - LastMountPhase + 1.f);
			// A step of nearly a whole stride is the phase standing still or easing back, not a stride.
			RideCycle = FMath::Frac(RideCycle + (Step < 0.5f ? Step : 0.f) / Strides);
			LastMountPhase = MountAnim->Phase;
			WantedGallop = FMath::Clamp(MountAnim->GallopWeight + 0.5f * MountAnim->TrotWeight + 0.2f * MountAnim->WalkWeight, 0.f, 1.f);

			// The rider's poses follow the mount's gaits (the mount's weights are eased already).
			const float Walking = MountAnim->WalkWeight + MountAnim->BackWeight;
			auto RideShare = [](float Weight, float SumSoFar) { return SumSoFar > KINDA_SMALL_NUMBER ? Weight / SumSoFar : 0.f; };
			float RideSum = MountAnim->IdleWeight + Walking;
			RideBlendWalk = RideShare(Walking, RideSum);
			RideSum += MountAnim->TrotWeight;
			RideBlendTrot = RideShare(MountAnim->TrotWeight, RideSum);
			RideSum += MountAnim->GallopWeight;
			RideBlendGallop = RideShare(MountAnim->GallopWeight, RideSum);
			RideWalkTime = MountAnim->Phase * RideWalkClipSeconds;
			RideTrotTime = MountAnim->Phase * RideTrotClipSeconds;
			RideAirAlpha = MountAnim->AirAlpha;
			RideAirTime = MountAnim->AirTime / FMath::Max(MountAnim->AirClipSeconds, KINDA_SMALL_NUMBER) * RideJumpClipSeconds;
		}
		else
		{
			RideCycle = FMath::Frac(RideCycle + GroundSpeed * DeltaSeconds / FMath::Max(RideStrideLength * Strides, 1.f));
			// No animated mount to follow: the old two-pose blend still drives the seat.
			RideBlendWalk = 0.f;
			RideBlendTrot = 0.f;
			RideBlendGallop = WantedGallop;
			RideAirAlpha = 0.f;
		}
		RideTime = RideCycle * RideClipSeconds;
		RideGallopAlpha = FMath::FInterpTo(RideGallopAlpha, WantedGallop, DeltaSeconds, 5.f);
	}
	else
	{
		LastMountPhase = -1.f;
		RideGallopAlpha = FMath::FInterpTo(RideGallopAlpha, 0.f, DeltaSeconds, 5.f);
		RideBlendWalk = RideBlendTrot = RideBlendGallop = 0.f;
		RideAirAlpha = 0.f;
	}

	// ---- Gliding: the pose's weight, the place in its loop, the bank, the dive and the flare ----
	const UBSGlideComponent* Glide = HeroGlide.Get();
	const bool bGliding = Glide && Glide->IsGliding();
	GlideAlpha = FMath::FInterpConstantTo(GlideAlpha, bGliding ? 1.f : 0.f, DeltaSeconds,
		1.f / FMath::Max(bGliding ? GlideBlendIn : GlideBlendOut, KINDA_SMALL_NUMBER));
	if (bGliding)
	{
		GlideTime = FMath::Fmod(GlideTime + DeltaSeconds, FMath::Max(GlideClipSeconds, 0.01f));
		GlideBankLeftAlpha = FMath::Clamp(-Glide->GetBankShare(), 0.f, 1.f);
		GlideBankRightAlpha = FMath::Clamp(Glide->GetBankShare(), 0.f, 1.f);
		GlideDiveAlpha = Glide->GetDiveShare();
		GlideFlareAlpha = Glide->GetFlareShare();
		if (!bWasGliding)
		{
			GlideTime = 0.f;
			PlayOneShot(GlideOpenClip, 0.f, 0.05f, 0.15f);
		}
	}

	// ---- Swimming: the swim's weight, the places in its loops, the stroke, the backing and the lean ----
	const UBSSwimComponent* Swim = HeroSwim.Get();
	const bool bSwimming = Swim && Swim->IsSwimming();
	const float SwimIn = (Swim && Swim->CameOutOfTheAir()) ? SwimBlendInFromAir : SwimBlendIn;
	SwimAlpha = FMath::FInterpConstantTo(SwimAlpha, bSwimming ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(bSwimming ? SwimIn : SwimBlendOut, KINDA_SMALL_NUMBER));
	WadeAlpha = FMath::FInterpTo(WadeAlpha, Swim ? Swim->GetWadeShare() : 0.f, DeltaSeconds, 6.f);
	if (bSwimming)
	{
		SwimIdleTime = FMath::Fmod(SwimIdleTime + DeltaSeconds, FMath::Max(SwimIdleClipSeconds, 0.01f));
		SwimTime = FMath::Clamp(Swim->GetStrokeTime(), 0.f, FMath::Max(SwimClipSeconds, 0.01f));
		SwimBackTime = FMath::Clamp(Swim->GetBackTime(), 0.f, FMath::Max(SwimBackClipSeconds, 0.01f));
	}
	SwimStrokeAlpha = FMath::FInterpTo(SwimStrokeAlpha, bSwimming ? FMath::Clamp(ForwardSpeed / FMath::Max(SwimStrokeFullSpeed, 1.f), 0.f, 1.f) : 0.f, DeltaSeconds, 5.f);
	SwimBackAlpha = FMath::FInterpTo(SwimBackAlpha, bSwimming ? FMath::Clamp(-ForwardSpeed / FMath::Max(SwimBackFullSpeed, 1.f), 0.f, 1.f) : 0.f, DeltaSeconds, 5.f);
	SwimLeanLeftAlpha = FMath::FInterpTo(SwimLeanLeftAlpha, bSwimming ? FMath::Clamp(-RightSpeed / FMath::Max(SwimLeanFullSpeed, 1.f), 0.f, 1.f) : 0.f, DeltaSeconds, 5.f);
	SwimLeanRightAlpha = FMath::FInterpTo(SwimLeanRightAlpha, bSwimming ? FMath::Clamp(RightSpeed / FMath::Max(SwimLeanFullSpeed, 1.f), 0.f, 1.f) : 0.f, DeltaSeconds, 5.f);

	// ---- One-shots: the jump's push and landing, getting on and off ----
	if (!bOnMount)
	{
		if (bInAir && !bWasInAir && VerticalSpeed > 100.f)
		{
			PlayOneShot(JumpStartClip, JumpPushStart, 0.04f, 0.14f, 1.2f, -1.f, TEXT("JumpStart"));
		}
		else if (!bInAir && bWasInAir)
		{
			// Landing at a run: the whole landing would hold him in its crouch while the capsule runs on.
			const bool bLandsMoving = GroundSpeed > LandMovingSpeed;
			if (bWasGliding && GlideLandClip)
			{
				// Out of a glide: its own landing, from the frame its boots touch (the capsule stands already); the
				// swing of the legs before it is the blend out of the flare.
				PlayOneShot(GlideLandClip, GlideLandTouch, 0.08f, bLandsMoving ? LandMovingBlendOut : 0.25f, 1.f, bLandsMoving ? GlideLandMovingSeconds : -1.f);
			}
			else
			{
				PlayOneShot(JumpLandClip, JumpLandStart, 0.05f, bLandsMoving ? LandMovingBlendOut : 0.25f, 1.f,
					bLandsMoving ? LandMovingSeconds : -1.f, TEXT("JumpLand"));
			}
		}
	}
	bWasGliding = bGliding;
	// Getting on and off are the riding set's own where it has them (a boar is lower and wider than a horse).
	const int32 SetIndex = FMath::RoundToInt32(RideSet) - 1;
	// Another player whom nobody saw has had no update (FBSAnimCost::SaveOnOthersHero). Coming into view while he gets on or
	// off, he takes the clip where his mount has him by now; from its start he would climb on beside a mount that runs off.
	const double WorldNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	float Into = 0.f;
	if (const UBSMountComponent* Mount = HeroMount.Get(); Mount && (UpdatedAt < 0.0 || WorldNow - UpdatedAt > 0.25) && FBSNet::IsOthersHeroOnClient(TryGetPawnOwner()))
	{
		// (What he did when he was last seen says nothing about now: he may be getting on for the second time.)
		bWasGettingOn = bWasGettingOff = false;
		Into = bGettingOn ? SeatAlpha * Mount->GetSpec().MountSeconds : bGettingOff ? (1.f - SeatAlpha) * Mount->GetSpec().DismountSeconds : 0.f;
	}
	UpdatedAt = WorldNow;
	if (bGettingOn && !bWasGettingOn)
	{
		UAnimSequenceBase* Clip = RideSetMountUpClips.IsValidIndex(SetIndex) && RideSetMountUpClips[SetIndex] ? RideSetMountUpClips[SetIndex].Get() : MountUpClip.Get();
		// No blend-in: its first frame is him standing on the ground beside the mount.
		PlayOneShot(Clip, Into, 0.f, 0.15f, 1.f, -1.f, TEXT("MountUp"));
	}
	if (bGettingOff && !bWasGettingOff)
	{
		UAnimSequenceBase* Clip = RideSetDismountClips.IsValidIndex(SetIndex) && RideSetDismountClips[SetIndex] ? RideSetDismountClips[SetIndex].Get() : DismountClip.Get();
		PlayOneShot(Clip, Into, 0.08f, 0.15f, 1.f, -1.f, TEXT("Dismount"));
	}

	// ---- The stop: when the push ends at a run, the stop clip of the boot that is down takes the stride's place ----
	const bool bPushing = Move && !Move->GetCurrentAcceleration().IsNearlyZero();
	StopSecondsLeft = (bInAir || bOnMount) ? 0.f : FMath::Max(StopSecondsLeft - DeltaSeconds, 0.f);
	if (bWasPushing && !bPushing && !bInAir && !bOnMount && ForwardSpeed > StopMinSpeed)
	{
		// Which clip begins nearer to where the stride is now (phases wrap round).
		const float ToLeft = FMath::Abs(FMath::Frac(Phase - RunStopLeftPhase + 1.5f) - 0.5f);
		const float ToRight = FMath::Abs(FMath::Frac(Phase - RunStopRightPhase + 1.5f) - 0.5f);
		UAnimSequenceBase* Clip = ToLeft <= ToRight ? RunStopLeftClip.Get() : RunStopRightClip.Get();
		if (Clip)
		{
			PlayOneShot(Clip, 0.f, 0.06f, 0.15f);
			StopSecondsLeft = Clip->GetPlayLength();
		}
	}
	else if (bPushing && StopSecondsLeft > 0.f)
	{
		// He sets off again before the stop is over.
		StopSlotAnimation(0.1f, OneShotSlot);
		StopSecondsLeft = 0.f;
	}
	bWasPushing = bPushing;

	// ---- Dead: when the death has played, the corpse holds its last frame ----
	if (bDead && bDeathPlays)
	{
		DeadSeconds += DeltaSeconds;
		const float HoldFrom = FMath::Max(DeathClipSeconds - 0.25f, 0.1f);
		DeadAlpha = FMath::Max(DeadAlpha, FMath::Clamp((DeadSeconds - HoldFrom) / 0.1f, 0.f, 1.f));
		if (!bDeathHeld && DeadSeconds >= HoldFrom)
		{
			// The clip stops where he lies, as it did before the graph could hold him; the graph's own hold
			// (DeadAlpha) keeps him down when something clears the slot.
			Montage_Pause(nullptr);
			bDeathHeld = true;
		}
	}
	else
	{
		DeadAlpha = FMath::FInterpTo(DeadAlpha, 0.f, DeltaSeconds, 6.f);
	}
	DeathTime = DeathClipSeconds;
	UpdateDeathFix(Body, DeltaSeconds);
	UpdateBrace(*Hero);

	// ---- From the spine up: the layer's weight follows the action on the upper-body slot ----
	{
		const float Wanted = UpperTimeLeft > UpperBlendOut + 0.03f ? 1.f : 0.f;
		const float Seconds = Wanted > UpperAlpha ? UpperBlendIn : UpperBlendOut;
		UpperAlpha = Seconds > KINDA_SMALL_NUMBER ? FMath::FInterpConstantTo(UpperAlpha, Wanted, DeltaSeconds, 1.f / Seconds) : Wanted;
		const UAnimMontage* Draw = BowDraw.Get();
		if (!bDrawStopped || !Draw || !Draw->IsValidSlot(UpperBodySlot) || !Montage_IsActive(Draw))
		{
			UpperTimeLeft = FMath::Max(UpperTimeLeft - DeltaSeconds, 0.f);
		}
		if (bUpperStopPending && UpperAlpha <= 0.f)
		{
			StopSlotAnimation(0.f, UpperBodySlot);
			bUpperStopPending = false;
		}
	}

	bWasInAir = bInAir;
	bWasGettingOn = bGettingOn;
	bWasGettingOff = bGettingOff;
}

UAnimSequenceBase* UBSHeroAnimInstance::FindNamedClip(FName ClipName)
{
	if (ClipName.IsNone())
	{
		return nullptr;
	}
	if (const TObjectPtr<UAnimSequenceBase>* Known = NamedClips.Find(ClipName))
	{
		return *Known;
	}
	// Not in the map: its asset by name, looked for once (a miss is remembered too).
	const FString Asset = NamedClipPrefix + ClipName.ToString();
	const FString Path = NamedClipFolder / Asset + TEXT(".") + Asset;
	UAnimSequenceBase* Clip = Cast<UAnimSequenceBase>(StaticLoadObject(UAnimSequenceBase::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	NamedClips.Add(ClipName, Clip);
	return Clip;
}

bool UBSHeroAnimInstance::IsActionPlaying(FName ClipName) const
{
	const UAnimSequenceBase* Clip = NamedClips.FindRef(ClipName).Get();
	if (!Clip)
	{
		return false;
	}
	// The draw is arms only and plays from the spine up; a blow that stands plays on the whole body's slot and does
	// not put the draw off its own, so anything else on that slot also means the action is over.
	UAnimMontage* OnWholeBody = nullptr;
	return IsPlayingSlotAnimation(Clip, OneShotSlot, OnWholeBody) || (OnWholeBody == nullptr && IsPlayingSlotAnimation(Clip, UpperBodySlot));
}

float UBSHeroAnimInstance::GetActionTime(FName ClipName, float* OutWeight) const
{
	const UAnimSequenceBase* Clip = NamedClips.FindRef(ClipName).Get();
	float Time = -1.f;
	float Most = 0.f;
	// (In the order they began: the last of them is the one that was asked for last. The first may still fade, and show more.)
	for (const FAnimMontageInstance* Each : MontageInstances)
	{
		const UAnimMontage* Montage = Each ? Each->Montage.Get() : nullptr;
		if (!Clip || !Montage || Montage->SlotAnimTracks.IsEmpty() || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty()
			|| Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() != Clip)
		{
			continue;
		}
		Most = Each->GetWeight();
		Time = Each->GetPosition();
	}
	if (OutWeight)
	{
		*OutWeight = Most;
	}
	return Time;
}

void UBSHeroAnimInstance::SetHandReach(const FBSHandReachAsk* Ask)
{
	HandReach = Ask ? *Ask : FBSHandReachAsk();
}

void UBSHeroAnimInstance::StopHands(FName ClipName, float BlendOut)
{
	const UAnimSequenceBase* Clip = NamedClips.FindRef(ClipName).Get();
	for (FAnimMontageInstance* Each : MontageInstances)
	{
		const UAnimMontage* Montage = Each ? Each->Montage.Get() : nullptr;
		if (Clip && Montage && !Montage->SlotAnimTracks.IsEmpty() && !Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty()
			&& Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference() == Clip)
		{
			Each->Stop(FAlphaBlend(BlendOut));
		}
	}
}

bool UBSHeroAnimInstance::GetHandReachPose(FBSHandReachPose& Out) const
{
	Out = FBSHandReachPose();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	if (HandReach.Clip.IsNone() || !Mesh)
	{
		return false;
	}
	float Weight = 0.f;
	const float Time = GetActionTime(HandReach.Clip, &Weight);
	if (Time < 0.f || Weight <= 0.f)
	{
		return false;
	}
	const float Share = HandReach.ShareAt(Time) * FMath::Clamp(Weight, 0.f, 1.f);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (HandReach.bHand[Side] && Share > 0.f)
		{
			Out.Share[Side] = Share;
			Out.Grip[Side] = Mesh->GetComponentTransform().InverseTransformPosition(HandReach.Grip[Side]);
		}
	}
	Out.Look = HandReach.LookShareAt(Time) * FMath::Clamp(Weight, 0.f, 1.f);
	Out.LookAt = Mesh->GetComponentTransform().InverseTransformPosition(HandReach.LookAt);
	Out.bFloor = Weight > 0.2f;
	// The balls of his feet: held over the ground's plane where each toe is now (the pose a frame ago: this runs on the game
	// thread, before the frame's pose is made), in full from a third of the clip's weight on (a toe the blended pose takes
	// 4 cm under is raised 4 cm), and less as he leaves the place where he stood.
	const AActor* Him = GetOwningActor();
	const float Stay = Him ? FMath::Clamp(1.f - static_cast<float>(FVector::Dist2D(Him->GetActorLocation(), HandReach.FeetAt)) / 40.f, 0.f, 1.f) : 1.f;
	Out.Feet = FMath::Min(1.f, 3.f * FMath::Clamp(Weight, 0.f, 1.f)) * Stay;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		Out.bToe[Side] = HandReach.bToe[Side];
		if (!HandReach.bToe[Side])
		{
			continue;
		}
		const FVector& On = HandReach.ToeFloor[Side];
		const FVector& Up = HandReach.ToeUp[Side];
		const FVector Toe = Mesh->GetBoneLocation(Side ? FName(TEXT("RightToeBase")) : FName(TEXT("LeftToeBase")));
		const double Rise = Up.Z > 0.5 ? FMath::Clamp(-(Up.X * (Toe.X - On.X) + Up.Y * (Toe.Y - On.Y)) / Up.Z, -8.0, 8.0) : 0.0;
		Out.ToeFloor[Side] = static_cast<float>(Mesh->GetComponentTransform().InverseTransformPosition(FVector(Toe.X, Toe.Y, On.Z + Rise)).Z);
	}
	return Out.IsActive();
}

bool UBSHeroAnimInstance::GetGait(FBSAnimGait& Out) const
{
	Out = FBSAnimGait();
	Out.Phase = Phase;
	Out.IdleWeight = IdleWeight;
	Out.WalkWeight = WalkWeight;
	Out.RunWeight = RunWeight;
	Out.BackWeight = BackWeight;
	Out.AirAlpha = AirAlpha;
	return true;
}

bool UBSHeroAnimInstance::GetMoveClips(FBSMoveClips& Out) const
{
	Out.bGlideLayer = bGlideLayer;
	Out.bGlideOpenClip = GlideOpenClip != nullptr;
	Out.bGlideLandClip = GlideLandClip != nullptr;
	Out.GlideOpenSwitch = GlideOpenSwitch;
	Out.GlideLandTouch = GlideLandTouch;
	Out.GlideLandFold = GlideLandFold;
	Out.bSwimLayer = bSwimLayer;
	Out.SwimClipSeconds = SwimClipSeconds;
	Out.SwimClipSpeed = SwimClipSpeed;
	Out.SwimBackClipSeconds = SwimBackClipSeconds;
	Out.SwimBackClipSpeed = SwimBackClipSpeed;
	Out.SwimStrokeTime = SwimStrokeTime;
	return true;
}

bool UBSHeroAnimInstance::HasNamedClip(FName ClipName)
{
	if (ClipName.IsNone())
	{
		return false;
	}
	FindNamedClip(FName(*(ClipName.ToString() + TEXT("Upper"))));
	return FindNamedClip(ClipName) != nullptr;
}

bool UBSHeroAnimInstance::RidesNow() const
{
	const UBSMountComponent* Mount = HeroMount.Get();
	return Mount ? Mount->GetState() != EBSMountState::OnFoot : bOnMount;
}

float UBSHeroAnimInstance::PlayAction(FName ClipName, float PlayRate, float BlendIn, float BlendOut, int32 Loops)
{
	if (ClipName.IsNone())
	{
		return 0.f;
	}
	// (Not bOnMount: a hero who rode past, got off unseen and sat down on a bench had the seat's clips on his upper body
	// only, and would have come back into view sitting on standing legs; piece N, 13 Dec 2026.)
	const bool bRides = RidesNow();
	const bool bGroundAction = GroundActions.Contains(ClipName);
	if (bGroundAction && (bRides || bInAir || SwimAlpha > 0.f))
	{
		return 0.f;
	}
	// In the saddle only from the spine up: a graph without the upper-body layer would play it on the whole body and
	// stand him up out of the riding pose, so there it plays nothing.
	if (bRides && !bUpperBodyLayer)
	{
		return 0.f;
	}
	// From the spine up while the legs are busy, if the graph has the layer and there is such a clip.
	const bool bLegsBusy = bUpperBodyLayer && (bInAir || GroundSpeed > UpperBodyMinSpeed);
	// A draw or a stow is arms only: its own clip goes on the upper-body slot whatever the legs do.
	const bool bArmsOnly = bUpperBodyLayer && ArmsOnlyActions.Contains(ClipName);
	// In the saddle every action is from the spine up (anim-001): the whole-body slot would stand him up out of the
	// riding pose, which the graph lays under the slots. A clip with no upper-body cut of its own (Hit) plays its
	// chest, head and arms only: a flinch, the legs and the pelvis staying seated.
	const bool bSeated = bUpperBodyLayer && bRides;
	UAnimSequenceBase* Clip = bArmsOnly ? FindNamedClip(ClipName)
		: ((bLegsBusy || bSeated) ? FindNamedClip(FName(*(ClipName.ToString() + TEXT("Upper")))) : nullptr);
	if (!Clip && bSeated)
	{
		Clip = FindNamedClip(ClipName);
	}
	const FName Slot = Clip ? UpperBodySlot : OneShotSlot;
	if (!Clip)
	{
		Clip = FindNamedClip(ClipName);
	}
	if (!Clip)
	{
		return 0.f;
	}
	PlayRate = FMath::Max(PlayRate, 0.05f);
	// Loops: how many times the clip plays; 0 or less keeps a looping clip (Sit, Dance) going until StopAction or the
	// next action (ten thousand rounds: hours). The seconds returned are one round of the clip.
	const int32 Rounds = Loops <= 0 ? 10000 : Loops;
	UAnimMontage* Action = nullptr;
	// The rate received with the clip is the ratio of its hit marker to the cast time, also online.
	// Keep the last 170 ms of the strike and all of the recovery at their authored speed.
	const float Marker = ClipName == TEXT("Attack2H") ? .5333f : ClipName == TEXT("Cast") ? .7f : 0.f;
	const bool bWind = Marker > 0.f && PlayRate < .999f && Rounds == 1;
	const float Duration = bWind ? Marker / PlayRate : 0.f;
	if (bWind)
	{
		PlayRate = (Marker - .17f) / (Duration - .17f);
	}
	Montage_Resume(nullptr);
	if (Slot == UpperBodySlot)
	{
		// The layer's weight does the blending (UpperAlpha): the slot's own blend would mix in its empty source,
		// the reference pose, so the clip goes onto the slot at once and comes off it at its end.
		Action = PlaySlotAnimationAsDynamicMontage(Clip, Slot, 0.f, 0.f, PlayRate, Rounds, -1.f, 0.f);
		if (!Action)
		{
			return 0.f;
		}
		UpperTimeLeft = Clip->GetPlayLength() / PlayRate * Rounds;
		UpperBlendIn = BlendIn;
		UpperBlendOut = BlendOut;
		bUpperStopPending = false;
	}
	else
	{
		Action = PlaySlotAnimationAsDynamicMontage(Clip, Slot, BlendIn, BlendOut, PlayRate, Rounds, -1.f, 0.f);
		if (!Action)
		{
			return 0.f;
		}
		if (UpperTimeLeft > 0.f)
		{
			// A whole-body action over one that still plays from the spine up (a swing that begins mid-draw): the
			// layer lets go as fast as the new action comes in, or the older one would hide it.
			UpperBlendOut = FMath::Min(UpperBlendOut, BlendIn);
			UpperTimeLeft = FMath::Min(UpperTimeLeft, UpperBlendOut + 0.03f);
			bUpperStopPending = true;
		}
	}
	FollowShot(ClipName, Action);
	if (bWind)
	{
		Preparing = Action;
		SnapAt = Marker - .17f;
	}
	if (ClipName == TEXT("ShootHeld"))
	{
		BowDraw = Action;
		DrawRate = PlayRate;
		bDrawStopped = false;
	}
	if (ClipName == TEXT("Channel"))
	{
		Flurry = Action;
		FlurryAt = -1.f;
	}
	if (ClipName == TEXT("StandFast"))
	{
		Brace = Action;
		bBraceRequested = true;
	}
	// Known only now that it plays: an action that does not start leaves the one before it (and its Gather) as it was.
	// One on the whole body's slot takes the Gather's place there; one from the spine up (a draw) plays over it, and
	// the Gather is still let go when he moves.
	if (bGroundAction)
	{
		GroundActionPlaying = ClipName;
		GroundActionSeconds = 0.f;
	}
	else if (Slot == OneShotSlot)
	{
		GroundActionPlaying = NAME_None;
	}
	return bWind ? Duration + Clip->GetPlayLength() - Marker : Clip->GetPlayLength() / PlayRate;
}

void UBSHeroAnimInstance::PauseDraw(bool bPause, float Share)
{
	bDrawStopped = bPause;
	if (UAnimMontage* Action = BowDraw.Get(); Action && Montage_IsActive(Action))
	{
		// Freeze this draw at zero speed. Resuming other slots cannot unfreeze it.
		const float Position = 1.5f * FMath::Clamp(Share, 0.f, 1.f);
		Montage_SetPosition(Action, Position);
		Montage_SetPlayRate(Action, bPause ? 0.f : DrawRate);
		if (Action->IsValidSlot(UpperBodySlot))
		{
			UpperTimeLeft = (Action->GetPlayLength() - Position) / FMath::Max(.05f, DrawRate);
		}
	}
}

void UBSHeroAnimInstance::StopAction(float BlendOut)
{
	ClearArrow();
	Montage_Resume(nullptr);
	StopSlotAnimation(BlendOut, OneShotSlot);
	if (UpperTimeLeft > 0.f)
	{
		// The layer eases away first; the clip leaves the slot when nothing of it shows any more.
		UpperBlendOut = BlendOut;
		UpperTimeLeft = FMath::Min(UpperTimeLeft, BlendOut + 0.03f);
		bUpperStopPending = true;
	}
}

bool UBSHeroAnimInstance::SetDead(bool bNowDead)
{
	if (bNowDead == bDead)
	{
		return bDeathPlays;
	}
	bDead = bNowDead;
	DeadSeconds = 0.f;
	bDeathHeld = false;
	if (!bDead)
	{
		// Alive again: whatever was held is let go, and the graph's hold eases away (DeadAlpha).
		const bool bWasShown = bDeathPlays;
		bDeathPlays = false;
		Montage_Resume(nullptr);
		Montage_Stop(0.2f);
		return bWasShown;
	}
	DeadAlpha = 0.f;
	UAnimSequenceBase* Clip = FindNamedClip(TEXT("Death"));
	bDeathPlays = Clip != nullptr;
	if (Clip)
	{
		DeathClipSeconds = Clip->GetPlayLength();
		UpperTimeLeft = FMath::Min(UpperTimeLeft, UpperBlendOut + 0.03f);
		bUpperStopPending = true;
		DeathMontage = PlaySlotAnimationAsDynamicMontage(Clip, OneShotSlot, 0.08f, 0.15f, 1.f, 1, -1.f, 0.f);
		// the arms as what he holds needs them (pig-fall-002): the sets are chosen on the next update
		bDeathFixLive = true;
		bDeathClipRuns = false;
		DeathFixCheckLeft = 0.f;
		DeathFixSeconds = 0.f;
	}
	return bDeathPlays;
}

void UBSHeroAnimInstance::PlayOneShot(UAnimSequenceBase* Clip, float StartAt, float BlendIn, float BlendOut, float PlayRate, float PlayFor,
	const TCHAR* What)
{
	if (Clip)
	{
		// The montage starts to blend out this long before the clip's end; negative lets the blend end with the clip.
		const float BlendOutBeforeEnd = PlayFor >= 0.f ? FMath::Max(Clip->GetPlayLength() - StartAt - PlayFor, 0.f) : -1.f;
		PlaySlotAnimationAsDynamicMontage(Clip, OneShotSlot, BlendIn, BlendOut, PlayRate, 1, BlendOutBeforeEnd, StartAt);
	}
	else if (What)
	{
		// Once for each class and clip: a crowd of heroes would otherwise fill the log.
		static TSet<FString> Told;
		const FString Key = GetClass()->GetName() + TEXT(".") + What;
		if (!Told.Contains(Key))
		{
			Told.Add(Key);
			UE_LOG(LogBrokenSky, Error, TEXT("%s: the one-shot clip %s is not set in the defaults of the animation Blueprint; run its builder (Tools/Hero/build_hero_abp.py --no-import)"),
				*GetClass()->GetName(), What);
		}
	}
}

FString UBSHeroAnimInstance::Describe() const
{
	auto Name = [](const UObject* Object) { return Object ? Object->GetName() : FString(TEXT("none")); };
	const UAnimMontage* Montage = GetCurrentActiveMontage();
	return FString::Printf(TEXT("class=%s jump_start=%s jump_land=%s mount_up=%s dismount=%s playing=%s at=%.3f ride_alpha=%.2f air_alpha=%.2f glide_alpha=%.2f glide_layer=%d swim_alpha=%.2f stroke=%.2f back=%.2f wade=%.2f swim_layer=%d"),
		*GetClass()->GetName(), *Name(JumpStartClip), *Name(JumpLandClip), *Name(MountUpClip), *Name(DismountClip),
		*Name(Montage), Montage ? Montage_GetPosition(Montage) : 0.f, RideAlpha, AirAlpha, GlideAlpha, bGlideLayer ? 1 : 0,
		SwimAlpha, SwimStrokeAlpha, SwimBackAlpha, WadeAlpha, bSwimLayer ? 1 : 0);
}
