#include "BSGroundFitAnimInstance.h"
#include "BSGaitPose.h"
#include "BSGroundFitCheats.h"
#include "BSGroundClimb.h"
#include "BrokenSky.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void UBSGroundFitAnimInstance::ReactToContact(const FVector& Away, float Strength, bool bLethal)
{
	if (const UWorld* World = GetWorld())
	{
		ContactFrom = ContactNow;
		ContactWay = Away * FMath::Clamp(Strength, 0.f, 1.f);
		ContactStart = World->GetTimeSeconds();
		ContactSeconds = bLethal ? .54f : .24f + .24f * Strength;
	}
}

void FBSGroundStep::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	GroundSeconds += DeltaSeconds;
	if (UBSGroundFitAnimInstance* Owner = Cast<UBSGroundFitAnimInstance>(Instance))   // Cast kept: the instance's own pose step (a friend) writes its private state
	{
		Owner->BuildGroundInput(*this, DeltaSeconds);
		Contact = FVector::ZeroVector;
		if (Owner->ContactSeconds > 0.f && Owner->GetWorld())
		{
			const float Phase = (Owner->GetWorld()->GetTimeSeconds() - Owner->ContactStart) / Owner->ContactSeconds;
			if (Phase < 0.f || Phase >= 1.f)
			{
				Owner->ContactSeconds = 0.f;
			}
			else
			{
				const float Wave = Phase < .18f ? FMath::Sin(UE_HALF_PI * Phase / .18f)
					: .5f + .5f * FMath::Cos(UE_PI * (Phase - .18f) / .82f);
				Contact = Phase < .18f ? FMath::Lerp(Owner->ContactFrom, Owner->ContactWay, Wave) : Owner->ContactWay * Wave;
			}
		}
		Owner->ContactNow = Contact;
	}
}

void FBSGroundStep::StepLine()
{
	const int32 Asked = Line.Step(LineFrame, *Ground.GetProfile(), GroundSettings, Ground.Legs, GroundInput);
	if (bLineCompared && Asked > 0 && !IsInGameThread())   // (only frames in which another thread really asked)
	{
		FBSGroundLine::Compare(LineFrame.BodyId, CheckLine, CheckInput, Line, GroundInput);
	}
	bLinePending = false;
}

void FBSGroundStep::Evaluate(FPoseContext& Output, const FTransform& ComponentToWorld)
{
	if (bLinePending && bGroundActive)
	{
		StepLine();
	}
	// Mesh space, after the underlying montage and before ground fit. Bend above the legs so even
	// a flinch during a cast or while riding keeps the supports and never cancels the current action.
	if (!Contact.IsNearlyZero(.001))
	{
		using namespace BSGaitPose;
		FCompactPose& Pose = Output.Pose;
		if (ContactSerial != Pose.GetBoneContainer().GetSerialNumber())
		{
			ContactSerial = Pose.GetBoneContainer().GetSerialNumber();
			Bend = Index(Pose, TEXT("Neck1"));
			bLongNeck = Bend.IsValid();
			if (!Bend.IsValid()) { Bend = Index(Pose, TEXT("Spine")); }
			if (!Bend.IsValid()) { Bend = Index(Pose, TEXT("Core")); }
			Follow = Index(Pose, bLongNeck ? TEXT("Head") : TEXT("Neck"));
			if (!Bend.IsValid()) { Bend = Index(Pose, TEXT("Head")); }
		}
		const FVector Local = ComponentToWorld.InverseTransformVectorNoScale(Contact);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Local).GetSafeNormal();
		if (!Axis.IsNearlyZero())
		{
			const float Angle = FMath::DegreesToRadians((bLongNeck ? 17.f : 12.f) * static_cast<float>(Local.Size()));
			Turn(Pose, Bend, FQuat(Axis, Angle));
			Turn(Pose, Follow, FQuat(Axis, .35f * Angle));
		}
	}
	// a body that is not fitted now costs nothing here; a rider is leant by his mount's pitch though his feet are left alone
	if (bGroundActive && (GroundInput.Weight > 0.f || GroundInput.bWatched || GroundInput.RiderNormal.Z < 0.99995 || GroundInput.BackCm > 0.01f))
	{
		Ground.Evaluate(Output.Pose, ComponentToWorld, GroundSeconds, GroundInput, GroundSettings);
		GroundSeconds = 0.f;
		GroundInput.bReset = false;
	}
	else
	{
		Ground.LiftCm = 0.f;   // this pose is the clips' own
	}
}

void FBSGroundStep::PostEvaluate(UAnimInstance* Instance)
{
	if (UBSGroundFitAnimInstance* Owner = Cast<UBSGroundFitAnimInstance>(Instance))   // Cast kept: the instance's own pose step (a friend) writes its private state
	{
		if (bGroundActive)
		{
			Owner->GroundTold = Line.Told;
			Owner->LegStates = Ground.Legs;
			Owner->GroundLegsBound = Ground.GetBoundLegs();
			Owner->DropCm = Ground.DropCm;
			// (as the pose that was made has it: a frame whose pose is not made keeps the last one's)
			Owner->LiftCm = Ground.LiftCm;
			Owner->BodyPitchDeg = Ground.BodyPitchDeg;
			Owner->BodyRollDeg = Ground.BodyRollDeg;
		}
	}
}

TSharedPtr<FBSPoseStep> UBSGroundFitAnimInstance::MakePoseStep()
{
	return MakeShared<FBSGroundStep>();
}

float UBSGroundFitAnimInstance::NoseBackWanted(const ACharacter* Body, const USkeletalMeshComponent* Mesh, const FBSGroundProfile& Spec, float Applied, FString* OutWhat)
{
	const UWorld* World = Body ? Body->GetWorld() : nullptr;
	const UCapsuleComponent* Capsule = Body ? Body->GetCapsuleComponent() : nullptr;
	if (!World || !Capsule || !Mesh)
	{
		return 0.f;
	}
	const FVector Forward = Body->GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Middle = Capsule->GetComponentLocation();
	const FTransform& ToWorld = Mesh->GetComponentTransform();
	const double Floor = ToWorld.GetLocation().Z;
	const double Scale = FMath::Max(ToWorld.GetScale3D().Z, 0.01);
	const double Side = Capsule->GetScaledCapsuleRadius();

	// the foremost bone of each band of height (25 cm): a neck and a head are three or four sweeps, not twenty
	const int32 Bands = 12;
	double Ahead[Bands];
	double High[Bands];
	int32 Which[Bands];
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		Ahead[Band] = -1.0e9;
		High[Band] = 0.0;
		Which[Band] = INDEX_NONE;
	}
	const TArray<FTransform>& Bones = Mesh->GetComponentSpaceTransforms();
	for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		const FVector At = ToWorld.TransformPosition(Bones[Bone].GetTranslation());
		const double Up = At.Z - Floor;
		const double Reach = (At.X - Middle.X) * Forward.X + (At.Y - Middle.Y) * Forward.Y + Applied;
		if (Up < Spec.NoseFromCm * Scale || Reach <= Side * 0.8)
		{
			continue;
		}
		const int32 Band = FMath::Clamp(static_cast<int32>((Up - Spec.NoseFromCm * Scale) / 25.0), 0, Bands - 1);
		if (Reach > Ahead[Band])
		{
			Ahead[Band] = Reach;
			High[Band] = At.Z;
			Which[Band] = Bone;
		}
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGroundNose), false);
	Params.AddIgnoredActor(Body);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const float BallCm = 8.f;
	const FCollisionShape Ball = FCollisionShape::MakeSphere(BallCm);
	double Want = 0.0;
	double WorstReach = 0.0;
	double WorstWall = 0.0;
	int32 WorstBone = INDEX_NONE;
	double FarReach = 0.0;
	int32 FarBone = INDEX_NONE;
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		if (Which[Band] == INDEX_NONE)
		{
			continue;
		}
		const double Reach = Ahead[Band] + Spec.NoseSkinCm * Scale;
		if (Reach > FarReach)
		{
			FarReach = Reach;
			FarBone = Which[Band];
		}
		// from the capsule's own axis at the bone's height, level, to where the bone's skin ends
		const FVector From(Middle.X, Middle.Y, High[Band]);
		const FVector To = From + Forward * FMath::Max(Reach - BallCm, 1.0);
		FHitResult Hit;
		if (World->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Solid, Ball, Params) && !Hit.bStartPenetrating)
		{
			// the ball's middle stood its own radius before the wall
			const double Wall = Hit.Distance + BallCm;
			if (Reach - Wall > Want)
			{
				Want = Reach - Wall;
				WorstReach = Reach;
				WorstWall = Wall;
				WorstBone = Which[Band];
			}
		}
	}
	if (OutWhat)
	{
		if (WorstBone != INDEX_NONE)
		{
			*OutWhat = FString::Printf(TEXT("the bone %s with its skin reaches %.0f cm ahead of the capsule's middle as the clips have it (the capsule's side at %.0f), a wall stands %.0f cm ahead at its height"),
				*Mesh->GetBoneName(WorstBone).ToString(), WorstReach, Side, WorstWall);
		}
		else
		{
			*OutWhat = FString::Printf(TEXT("no wall within the body's reach (its foremost bone %s with its skin reaches %.0f cm ahead of the capsule's middle, the capsule's side at %.0f)"),
				FarBone != INDEX_NONE ? *Mesh->GetBoneName(FarBone).ToString() : TEXT("none"), FarReach, Side);
		}
	}
	return static_cast<float>(Want);
}

void UBSGroundFitAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	ContactSeconds = 0.f;
	ContactNow = ContactFrom = FVector::ZeroVector;
	GroundGeneration = -1;
	bGroundTickOrdered = false;
	GroundWeight = 0.f;
	FeetWeight = 0.f;
	UBSGroundFitCheats::RegisterWithCheatManagers(GetWorld());
}

void UBSGroundFitAnimInstance::TakeGroundProfile()
{
	FBSGroundLibrary& Library = FBSGroundLibrary::Get();
	GroundGeneration = Library.GetGeneration();
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	GroundProfile = Library.FindProfile(Asset ? Asset->GetFName() : NAME_None, CurrentSkeleton ? CurrentSkeleton->GetFName() : NAME_None);
	bGroundProfileNew = true;
	LegStates.Reset();
	if (FBSGroundLibrary::bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Ground fit: mesh=%s skeleton=%s profile=%s"), *GetNameSafe(Asset), *GetNameSafe(CurrentSkeleton),
			GroundProfile.IsValid() ? *GroundProfile->Name.ToString() : TEXT("none"));
	}
}

namespace
{
	/** A spring about nought that may swing past: Hz swings a second, Damping 1 comes back without swinging past. */
	void BSGroundSwing(float& Value, float& Speed, float Hz, float Damping, float Dt)
	{
		const float W = 2.f * UE_PI * FMath::Max(Hz, 0.05f);
		const float Z = FMath::Clamp(Damping, 0.05f, 0.98f);
		const float A = W * FMath::Sqrt(1.f - Z * Z);
		const float E = FMath::Exp(-Z * W * Dt);
		const float C = FMath::Cos(A * Dt);
		const float S = FMath::Sin(A * Dt);
		const float X = (Value * (C + Z * W / A * S) + Speed * (S / A)) * E;
		Speed = (Speed * (C - Z * W / A * S) - Value * (W * W / A * S)) * E;
		Value = X;
	}

	float BSGroundTowards(float Value, float Target, float Step)
	{
		return Value < Target ? FMath::Min(Value + Step, Target) : FMath::Max(Value - Step, Target);
	}
}

namespace
{
	/**
	 * A told flight's foot, looked at once: from the lowest step up, is the floor (the simple collision, what a capsule
	 * walks on) higher than the tread just inside its nosing? Such a tread lies under the floor and is no tread. The
	 * flight's collision ramp runs through the nosings or under them, so over an open tread the answer is no.
	 */
	void BSGroundLookAtFoot(const UWorld* World, FBSGroundStair& Stair, const FVector& Near, const AActor* Ignored)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGroundStairFoot), false);
		Params.AddIgnoredActor(Ignored);
		const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		// across the flight where the body is (inside the flight's width)
		const double Across = FMath::Clamp((Near.Y - Stair.Head.Y) * Stair.Down.X - (Near.X - Stair.Head.X) * Stair.Down.Y, -(Stair.HalfWidthCm - 30.0), Stair.HalfWidthCm - 30.0);
		int32 Open = Stair.Steps;
		double Floor = 0.0;
		for (int32 Number = Stair.Steps; Number >= 1 && Number > Stair.Steps - 24; --Number)
		{
			const double Along = Stair.NoseOutCm + Number * Stair.GoingCm - 4.0;
			const double Tread = Stair.Head.Z - Number * Stair.RiseCm;
			const FVector At(Stair.Head.X + Stair.Down.X * Along - Stair.Down.Y * Across, Stair.Head.Y + Stair.Down.Y * Along + Stair.Down.X * Across, Tread);
			FHitResult Hit;
			if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0.0, 0.0, 250.0), At - FVector(0.0, 0.0, 60.0), Solid, Params) || Hit.bStartPenetrating || Hit.ImpactPoint.Z <= Tread + 6.0)
			{
				break;
			}
			Floor = Hit.ImpactPoint.Z;
			Open = Number - 1;
		}
		Stair.OpenSteps = Open;
		if (Open < Stair.Steps)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Ground fit: the flight %s: its lowest %d steps lie under the floor at its foot (the floor %.0f cm over step %d's tread); feet stand on the floor there"),
				*Stair.Name.ToString(), Stair.Steps - Open, Floor - (Stair.Head.Z - (Open + 1) * Stair.RiseCm), Open + 1);
		}
	}
}

namespace
{
	/**
	 * The capsule's floor is the ground under a body only where it was found. The movement component finds
	 * the floor when it ticks; a body that is placed and not walked (an AI player far from the player, whose movement
	 * does not tick) keeps the floor of the place where it last walked. The far fit took that old face for the ground
	 * under the body and carried it on to where the body was now, with no limit: a rider who had come down a hill was
	 * drawn metres in the air between the far fit's reach and the place where his movement ticked again, and one who
	 * had gone up was drawn in the ground (ai-001, 2 Dec 2026: the riders in the air; the capsule and the name plate
	 * were on the ground all the time).
	 */
	bool BSGroundFloorIsUnder(const UCharacterMovementComponent* Move, const UCapsuleComponent* Capsule)
	{
		if (!Move || !Capsule || !Move->CurrentFloor.IsWalkableFloor())
		{
			return false;
		}
		if (FBSGroundLibrary::FloorAsItWas())
		{
			return true;
		}
		// The floor is found by a sweep straight down from the capsule's place, so the hit's Location is the place the
		// capsule had then. It is the body's own while the capsule still stands there: at most the way it goes in a
		// twentieth of a second from it (one who is moved between a tick of his movement and his pose), with the floor's
		// face a step at most from his feet, and a face the far fit can take. (The judge's third read: a floor only
		// near the body let a placed body 20 cm across a step keep the upper tread.)
		const FHitResult& Floor = Move->CurrentFloor.HitResult;
		if (Floor.ImpactNormal.Z <= 0.5)
		{
			return false;
		}
		const FVector At = Capsule->GetComponentLocation();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const double Bottom = At.Z - Capsule->GetScaledCapsuleHalfHeight();
		const double Slack = 5.0 + 0.05 * Move->Velocity.Size2D();
		return FVector::DistSquared2D(Floor.Location, At) <= FMath::Square(Slack) && FMath::Abs(Floor.ImpactPoint.Z - Bottom) <= Radius + Move->MaxStepHeight + 10.0;
	}
}

void UBSGroundFitAnimInstance::BuildGroundInput(FBSGroundStep& Proxy, float DeltaSeconds)
{
	if (Proxy.bLinePending)
	{
		// The last update made no pose (nobody saw the body): its ground is asked for now, so no frame is left out.
		if (Proxy.LineFrame.World == GetWorld())
		{
			Proxy.StepLine();
			GroundTold = Proxy.Line.Told;
		}
		Proxy.bLinePending = false;
	}
	FBSGroundLibrary& Library = FBSGroundLibrary::Get();
	if (GroundGeneration != Library.GetGeneration())
	{
		TakeGroundProfile();
	}
	if (bGroundProfileNew)
	{
		Proxy.Ground.SetProfile(GroundProfile);
		bGroundProfileNew = false;
		Proxy.Line.Forget();
	}
	Proxy.bGroundActive = bGroundFit && GroundProfile.IsValid();
	if (!Proxy.bGroundActive)
	{
		GroundWeight = 0.f;
		return;
	}
	Proxy.GroundSettings = Library.GetSettings();
	const FBSGroundSettings& Settings = Proxy.GroundSettings;
	const FBSGroundProfile& Spec = *GroundProfile;
	FBSGroundInput& Input = Proxy.GroundInput;
	Input.bWatched = FBSGroundLibrary::bWatch;
	Input.Mode = FBSGroundLibrary::Mode;
	Input.bOnGround = false;

	USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const ACharacter* Body = Cast<ACharacter>(GetOwningActor());
	const UCharacterMovementComponent* Move = Body ? Body->GetCharacterMovement() : nullptr;
	const UCapsuleComponent* Capsule = Body ? Body->GetCapsuleComponent() : nullptr;

	// A rider: the back of the mount he sits (his own feet are in the stirrups, not on the ground).
	Input.RiderNormal = FVector::UpVector;
	if (Mesh && Spec.RiderUprightShare > 0.f)
	{
		if (const USkeletalMeshComponent* Under = Cast<USkeletalMeshComponent>(Mesh->GetAttachParent()))
		{
			if (const IBSActionAnimator* Mount = Cast<IBSActionAnimator>(Under->GetAnimInstance()))
			{
				Input.RiderNormal = Mount->GetBodyGroundNormal();
			}
		}
	}

	// ---- Who is fitted now.
	bool bWanted = FBSGroundLibrary::Mode != 0 && Mesh && Move && Capsule && GroundFitWanted()
		&& Mesh->GetAttachParent() == Capsule
		&& FMath::Abs(Mesh->GetRelativeLocation().Z + Capsule->GetUnscaledCapsuleHalfHeight()) <= Settings.RestToleranceCm
		&& (Move->MovementMode == MOVE_Walking || Move->MovementMode == MOVE_NavWalking)
		&& Move->CurrentFloor.IsWalkableFloor();
	const bool bPlayers = Body && Body->IsPlayerControlled();
	Input.bOnGround = Mesh && Move && Capsule && Mesh->GetAttachParent() == Capsule
		&& FMath::Abs(Mesh->GetRelativeLocation().Z + Capsule->GetUnscaledCapsuleHalfHeight()) <= Settings.RestToleranceCm
		&& (Move->MovementMode == MOVE_Walking || Move->MovementMode == MOVE_NavWalking) && Move->CurrentFloor.IsWalkableFloor();
	// ---- A wall ahead of a body longer than its capsule: the player's own mount, whether the fit is on or not (in a
	// jump at a wall too). Back quickly, forward slowly: a head that nods at the wall does not push the body to and fro.
	{
		float BackWanted = 0.f;
		if (bPlayers && Mesh && Capsule && Spec.NoseBackMaxCm > 0.f && Settings.NoseScale > 0.f && FBSGroundLibrary::Mode != 0 && Mesh->GetAttachParent() == Capsule)
		{
			BackWanted = FMath::Min(NoseBackWanted(Body, Mesh, Spec, BackCm) * Settings.NoseScale, Spec.NoseBackMaxCm * static_cast<float>(Mesh->GetComponentScale().Z));
		}
		const float BackSeconds = BackWanted > BackCm ? Settings.NoseBackSeconds : Settings.NoseForthSeconds;
		BackCm = BackSeconds <= KINDA_SMALL_NUMBER ? BackWanted : BackWanted + (BackCm - BackWanted) * FMath::Exp(-FMath::Min(DeltaSeconds, Settings.MaxStepSeconds) / BackSeconds);
		if (BackWanted <= 0.f && BackCm < 0.05f)
		{
			BackCm = 0.f;
		}
		Input.BackCm = BackCm;
		Input.BackWay = Body ? Body->GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector) : FVector::ForwardVector;
	}

	float FeetTarget = 1.f;
	if (bWanted && !bPlayers)
	{
		// everybody else: near the camera and in view; a mount or a creature a little farther with its body's pitch alone
		const UWorld* World = GetWorld();
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const double Distance = (Controller && Controller->PlayerCameraManager) ? FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), Mesh->GetComponentLocation()) : 0.0;
		if (!Mesh->WasRecentlyRendered(0.3f) || Distance > Settings.OthersFarWithinCm)
		{
			bWanted = false;
		}
		else if (Distance > Settings.OthersWithinCm || !FBSGroundLibrary::OthersTurn(static_cast<float>(Distance), FeetWeight > 0.f, Settings.OthersMost))
		{
			// too far, or the frame's budget of fitted feet is taken by nearer bodies
			FeetTarget = 0.f;
			// (the far fit has no trace of its own: it believes the capsule's floor, and only one that lies under the body)
			bWanted = Spec.bFarPitch && Spec.PitchShare > 0.f && BSGroundFloorIsUnder(Move, Capsule);
		}
	}

	// ---- A landing's weight: how fast the body came down, and the sink that leaves (the second piece of D029).
	if (Move && Move->IsFalling())
	{
		// the speed at the touch, which is the fall's last one and not its greatest: a hero who falls fast, opens his wing
		// and touches at the wing's own sink lands lightly
		FallSpeed = static_cast<float>(-Move->Velocity.Z);
		bWasFalling = true;
		SinkCm = 0.f;
		SinkRate = 0.f;
	}
	else
	{
		if (bWasFalling && bWanted && Spec.LandCmPer100 > 0.f)
		{
			// the depth wanted, as the speed that gives it to this spring
			const float Depth = Settings.LandScale * FMath::Min(Spec.LandCmPer100 * FMath::Max(FallSpeed - Spec.LandFreeSpeed * Settings.LandFreeScale, 0.f) / 100.f, Spec.LandMaxCm);
			const float Z = FMath::Clamp(Settings.LandDamping, 0.05f, 0.98f);
			const float Root = FMath::Sqrt(1.f - Z * Z);
			const float W = 2.f * UE_PI * FMath::Max(Settings.LandHz, 0.05f);
			SinkRate = Depth * W / FMath::Exp(-Z / Root * FMath::Atan(Root / Z));
			// the fit is half there at the touch, so the legs give from the first frame
			GroundWeight = FMath::Max(GroundWeight, 0.5f);
		}
		bWasFalling = false;
		FallSpeed = 0.f;
		if (SinkCm != 0.f || SinkRate != 0.f)
		{
			BSGroundSwing(SinkCm, SinkRate, Settings.LandHz, Settings.LandDamping, FMath::Min(DeltaSeconds, Settings.MaxStepSeconds));
			if (FMath::Abs(SinkCm) < 0.02f && FMath::Abs(SinkRate) < 0.5f)
			{
				SinkCm = 0.f;
				SinkRate = 0.f;
			}
		}
	}
	Input.SinkCm = FMath::Max(SinkCm, -2.f);

	const bool bWasOff = GroundWeight <= 0.f;
	const float Step = DeltaSeconds / FMath::Max(Settings.FadeSeconds, 0.01f);
	GroundWeight = BSGroundTowards(GroundWeight, bWanted ? 1.f : 0.f, Step);
	FeetWeight = (bWasOff || !bWanted) ? (bWanted ? FeetTarget : FeetWeight) : BSGroundTowards(FeetWeight, FeetTarget, Step);
	Input.Weight = GroundWeight * GroundWeight * (3.f - 2.f * GroundWeight);
	Input.FeetWeight = FeetWeight * FeetWeight * (3.f - 2.f * FeetWeight);
	if (GroundWeight <= 0.f || !Mesh || !Body)
	{
		Input.Weight = 0.f;
		Proxy.Line.LetGo(DeltaSeconds);
		GroundTold = Proxy.Line.Told;
		Input.StrideShare = 1.f;
		Input.bStair = false;
		return;
	}

	// A mount's mesh is made at run time and hangs on the capsule: its pose must be made after the capsule has moved,
	// or the ground asked for here lies a frame's travel behind the body that is drawn.
	if (!bGroundTickOrdered)
	{
		bGroundTickOrdered = true;
		if (Mesh != Body->GetMesh() && Body->GetCharacterMovement())
		{
			Mesh->AddTickPrerequisiteComponent(Body->GetCharacterMovement());
		}
	}

	// ---- What the asking needs of this frame, as plain numbers (BSGroundLine.h).
	const UWorld* World = GetWorld();
	FBSGroundFrame& Frame = Proxy.LineFrame;
	Frame.World = World;
	Frame.BodyId = Body->GetUniqueID();
	Frame.ToWorld = Mesh->GetComponentTransform();
	Frame.Forward = Body->GetActorForwardVector().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	Frame.Velocity = Body->GetVelocity();
	Frame.Yaw = static_cast<float>(Body->GetActorRotation().Yaw);
	Frame.Seconds = DeltaSeconds;
	Frame.bFeet = FeetWeight > 0.f;
	Frame.RigIds.Reset();
	if (Frame.bFeet)
	{
		for (const TWeakObjectPtr<AActor>& Rig : FBSGroundLibrary::SimpleOnlyActors)
		{
			if (Rig.IsValid())
			{
				Frame.RigIds.Add(Rig->GetUniqueID());
			}
		}
	}
	Frame.bWanted = bWanted;
	Frame.bWasOff = bWasOff;
	Frame.bTurn = bPlayers || Settings.OthersEveryFrames <= 1 || ((GFrameCounter + GetUniqueID()) % static_cast<uint64>(Settings.OthersEveryFrames)) == 0;
	Frame.bFloor = !Frame.bFeet && BSGroundFloorIsUnder(Move, Capsule);
	Frame.bFloorHeld = !FBSGroundLibrary::FloorAsItWas();
	if (Frame.bFloor)
	{
		Frame.FloorPoint = Move->CurrentFloor.HitResult.ImpactPoint;
		Frame.FloorNormal = Move->CurrentFloor.HitResult.ImpactNormal;
	}
	const UBSGroundClimbSettings* Climb = UBSGroundClimbSettings::Get();
	Frame.bSlowerOnClimb = Climb->bSlowerOnClimb;
	Frame.ClimbLoss = Mesh != Body->GetMesh() ? Climb->LossMounted : Climb->LossOnFoot;
	Frame.ClimbFreeDeg = Climb->FreeSlopeDeg;
	Frame.ClimbFullDeg = Climb->FullSlopeDeg;
	Frame.ClimbEaseSeconds = Climb->EaseSeconds;
	Frame.StrideCm = GroundStrideCm;
	Frame.Stairs = Library.Stairs.Num() > 0 ? &Library : nullptr;

	// Who asks. On a client every body but the player's own (heroes, mounts, creatures, people): the thread that makes its pose, right before the fit
	// (FBSGroundStep::Evaluate), with the same numbers. That thread may ask the world's collision: the world takes a read
	// lock for each line, and a mesh that goes away, or is updated again, first waits for its pose. Nobody on the game
	// thread reads this body's ground between its update and its pose: a hero another machine moves takes his speed from
	// there and not from his climb, and a rider's mesh, which reads his mount's, hangs on the mount's and ticks after its pose. Everybody else asks here and now, and so does
	// whoever is at a told flight: the flights are the game thread's, and the stride on one is read by this frame's update.
	const int32 OnWorker = FBSGroundLine::OnWorker();
	bool bAway = OnWorker != 0 && World && World->GetNetMode() == NM_Client && !Body->IsLocallyControlled() && GroundTold.StrideShare == 1.f;

	// A told flight whose foot nobody has looked at yet: once, when a fitted body is within fifteen metres of it.
	const FVector Origin = Frame.ToWorld.GetLocation();
	if (Frame.Stairs && (bAway || Frame.bFeet))
	{
		// (farther than any line of this body goes: half its length, its side or a foot's place, the way a foot goes in a
		// frame, 80 cm at most, and its look ahead, 30 cm)
		const double Reach = (400.0 + Spec.SpanCm + Spec.HalfWidthCm) * FMath::Max(Frame.ToWorld.GetScale3D().Z, 1.0);
		for (FBSGroundStair& Stair : Library.Stairs)
		{
			bAway = bAway && !Stair.IsNear(Origin, Reach);
			const double Along = (Origin.X - Stair.Head.X) * Stair.Down.X + (Origin.Y - Stair.Head.Y) * Stair.Down.Y;
			if (Frame.bFeet && Stair.OpenSteps < 0 && Stair.IsNear(Origin, 1500.0) && FMath::Abs(Along - Stair.Steps * Stair.GoingCm) < 1500.0)
			{
				BSGroundLookAtFoot(World, Stair, Origin, Body);
			}
		}
	}

	if (bAway)
	{
		Frame.Stairs = nullptr;
		Proxy.bLinePending = true;
		Proxy.bLineCompared = OnWorker == 2;
		if (Proxy.bLineCompared)
		{
			Proxy.CheckLine = Proxy.Line;
			Proxy.CheckInput = Input;
			Proxy.CheckLine.Step(Frame, Spec, Settings, Proxy.Ground.Legs, Proxy.CheckInput);
		}
		return;
	}
	Proxy.Line.Step(Frame, Spec, Settings, Proxy.Ground.Legs, Input);
	GroundTold = Proxy.Line.Told;
	if (OnWorker == 2 && Input.bStair)
	{
		FBSGroundLine::CountOnStair(Frame.BodyId);
	}
}

FVector UBSGroundFitAnimInstance::GetGroundNormal() const
{
	return GroundWeight > 0.f ? (FVector::UpVector - GroundTold.Forward * GroundTold.PlaneA - GroundTold.Right * GroundTold.PlaneB).GetSafeNormal() : FVector::UpVector;
}

FVector UBSGroundFitAnimInstance::GetBodyNormal() const
{
	const double A = FMath::Tan(FMath::DegreesToRadians(BodyPitchDeg));
	const double B = FMath::Tan(FMath::DegreesToRadians(BodyRollDeg));
	return GroundWeight > 0.f ? (FVector::UpVector - GroundTold.Forward * A - GroundTold.Right * B).GetSafeNormal() : FVector::UpVector;
}

float UBSGroundFitAnimInstance::ClimbSpeedShareOf(const ACharacter* Body)
{
	const USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
	if (!Mesh)
	{
		return 1.f;
	}
	// a rider's capsule is carried by the mount his mesh hangs on
	if (const USkeletalMeshComponent* Under = Cast<USkeletalMeshComponent>(Mesh->GetAttachParent()))
	{
		Mesh = Under;
	}
	const IBSActionAnimator* Fit = Cast<IBSActionAnimator>(Mesh->GetAnimInstance());
	return Fit ? Fit->GetClimbSpeedShare() : 1.f;
}

float UBSGroundFitAnimInstance::BodyLiftCmOf(const ACharacter* Body)
{
	const USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
	if (!Mesh)
	{
		return 0.f;
	}
	// a rider is drawn where the mount his mesh hangs on is drawn
	if (const USkeletalMeshComponent* Under = Cast<USkeletalMeshComponent>(Mesh->GetAttachParent()))
	{
		Mesh = Under;
	}
	const UBSGroundFitAnimInstance* Fit = Cast<UBSGroundFitAnimInstance>(Mesh->GetAnimInstance());   // Cast kept: the fit's own class, read by the fit's own function
	return Fit ? Fit->GetBodyLiftCm() : 0.f;
}

FVector UBSGroundFitAnimInstance::GetBodyGroundNormal() const
{
	const double A = FMath::Tan(FMath::DegreesToRadians(BodyPitchDeg));
	return GroundWeight > 0.f ? (FVector::UpVector - GroundTold.Forward * A - GroundTold.Right * GroundTold.BodyB).GetSafeNormal() : FVector::UpVector;
}

FString UBSGroundFitAnimInstance::DescribeGround() const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	FString Feet;
	for (int32 Index = 0; Index < LegStates.Num(); ++Index)
	{
		const FBSGroundLegState& Leg = LegStates[Index];
		const FName Name = GroundProfile.IsValid() && GroundProfile->Legs.IsValidIndex(Index) ? GroundProfile->Legs[Index].Name : NAME_None;
		Feet += FString::Printf(TEXT(" %s[%s clip_z=%.1f sole=%.1f off=%.1f wanted=%.1f ask_gap=%.1f short=%.1f %s]"), *Name.ToString(), Leg.bKnown ? TEXT("found") : TEXT("NOT FOUND"),
			Leg.ClipContact.Z, Leg.SoleCm, Leg.OffCm, Leg.WantedCm, Leg.AskGapCm, Leg.ShortCm, Leg.bPlanted ? TEXT("planted") : TEXT("lifted"));
	}
	return FString::Printf(TEXT("mesh=%s profile=%s legs=%d weight=%.2f feet=%.2f mode=%d ground_pitch=%.1f ground_roll=%.1f height=%.1f body_pitch=%.1f body_roll=%.1f drop=%.1f lean=%.1f sink=%.1f climb_share=%.3f stride_share=%.3f%s"),
		*GetNameSafe(Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr), GroundProfile.IsValid() ? *GroundProfile->Name.ToString() : TEXT("none"), GroundLegsBound,
		GroundWeight, FeetWeight, FBSGroundLibrary::Mode, GetGroundPitchDeg(), GetGroundRollDeg(), GroundTold.PlaneC, BodyPitchDeg, BodyRollDeg, DropCm, GroundTold.LeanDeg, SinkCm, GroundTold.ClimbShare, GroundTold.StrideShare, *Feet);
}
