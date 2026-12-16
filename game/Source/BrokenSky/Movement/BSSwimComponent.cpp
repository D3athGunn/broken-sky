#include "BSSwimComponent.h"
#include "AnimationRuntime.h"
#include "BSAudioSubsystem.h"
#include "BSGlideComponent.h"
#include "BSActionAnimator.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMoveSettings.h"
#include "BSMoveSubsystem.h"
#include "BSNet.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PhysicsVolume.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
	/** The hero's glide and swim clips, as his animation has them (false: no hero's animation on that body). */
	bool SwimClipsOf(const ACharacter* Hero, FBSMoveClips& Out)
	{
		const IBSActionAnimator* Mixer = (Hero && Hero->GetMesh()) ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
		return Mixer && Mixer->GetMoveClips(Out);
	}
}

UBSSwimComponent::UBSSwimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

ACharacter* UBSSwimComponent::GetHero() const
{
	return IBSHeroPawn::CharacterOf(GetOwner());
}

IBSHeroPawn* UBSSwimComponent::GetHeroBody() const
{
	return Cast<IBSHeroPawn>(GetOwner());
}

UBSMountComponent* UBSSwimComponent::GetOwnMount() const
{
	if (!OwnMount.IsValid() && GetOwner())
	{
		OwnMount = GetOwner()->FindComponentByClass<UBSMountComponent>();
	}
	return OwnMount.Get();
}

UBSGlideComponent* UBSSwimComponent::GetOwnGlide() const
{
	if (!OwnGlide.IsValid() && GetOwner())
	{
		OwnGlide = GetOwner()->FindComponentByClass<UBSGlideComponent>();
	}
	return OwnGlide.Get();
}

UCameraComponent* UBSSwimComponent::GetOwnCamera() const
{
	if (!OwnCamera.IsValid() && GetOwner())
	{
		OwnCamera = GetOwner()->FindComponentByClass<UCameraComponent>();
	}
	return OwnCamera.Get();
}

USpringArmComponent* UBSSwimComponent::GetOwnBoom() const
{
	if (!OwnBoom.IsValid() && GetOwner())
	{
		OwnBoom = GetOwner()->FindComponentByClass<USpringArmComponent>();
	}
	return OwnBoom.Get();
}

void UBSSwimComponent::BeginPlay()
{
	Super::BeginPlay();
	if (ACharacter* Hero = GetHero())
	{
		// The swim writes what the movement of the same frame then moves him by.
		Hero->GetCharacterMovement()->AddTickPrerequisiteComponent(this);
	}
}

float UBSSwimComponent::GetSwimLine() const
{
	const ACharacter* Hero = GetHero();
	const USkeletalMesh* Mesh = Hero ? Hero->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	if (LineMesh.Get() != Mesh)
	{
		LineMesh = Mesh;
		SwimLine = DefaultSwimLine;
		HeadHeight = 0.f;
		if (Mesh)
		{
			const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
			const int32 Head = Bones.FindBoneIndex(HeadBone);
			if (Head != INDEX_NONE)
			{
				HeadHeight = static_cast<float>(FAnimationRuntime::GetComponentSpaceTransformRefPose(Bones, Head).GetLocation().Z * Hero->GetMesh()->GetRelativeScale3D().Z);
				if (HeadHeight > 1.f)
				{
					SwimLine = HeadHeight * SwimLineShare;
				}
			}
		}
		SwimLine = FMath::Clamp(SwimLine, MinSwimLine, FMath::Max(MaxSwimLine, MinSwimLine));
	}
	return SwimLine;
}

float UBSSwimComponent::GetWadeShare() const
{
	if (bSwimming)
	{
		return 1.f;
	}
	const float Line = GetSwimLine();
	return Line > WadeFromDepth ? FMath::Clamp((WaterDepth - WadeFromDepth) / (Line - WadeFromDepth), 0.f, 1.f) : 0.f;
}

float UBSSwimComponent::GetWadeSpeedShare() const
{
	if (bSwimming || WaterDepth <= 0.f)
	{
		return 1.f;
	}
	const ACharacter* Hero = GetHero();
	if (Hero && GetOwnMount()->HasMount())
	{
		const float Share = MountSwimDepth > MountWadeFromDepth ? FMath::Clamp((WaterDepth - MountWadeFromDepth) / (MountSwimDepth - MountWadeFromDepth), 0.f, 1.f) : 0.f;
		return FMath::Lerp(1.f, MountSlowestShare, Share);
	}
	return FMath::Lerp(1.f, WadeSlowestShare, GetWadeShare());
}

float UBSSwimComponent::GetSwimSpeedFor(float Forward, float Right) const
{
	if (Forward < 0.f)
	{
		return SwimBackSpeed;
	}
	return (Forward == 0.f && Right != 0.f) ? SwimSideSpeed : SwimSpeed;
}

bool UBSSwimComponent::GetWaterUnder(float& OutSurfaceZ) const
{
	OutSurfaceZ = Sample.SurfaceZ;
	return bSampleWater;
}

bool UBSSwimComponent::HasSwimClips() const
{
	FBSMoveClips Mixer;
	return SwimClipsOf(GetHero(), Mixer) && Mixer.bSwimLayer;
}

void UBSSwimComponent::Emit(EBSWaterEvent Kind, float Strength, const TCHAR* Why)
{
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	const FVector At = Hero->GetActorLocation();
	FBSWaterReport Report;
	Report.Hero = Hero;
	Report.Kind = Kind;
	Report.Location = FVector(At.X, At.Y, Sample.SurfaceZ);
	Report.Strength = FMath::Clamp(Strength, 0.f, 1.f);
	Report.Depth = FMath::Max(Sample.SurfaceZ - static_cast<float>(At.Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), 0.f);
	Report.Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	Report.Water = Sample.Water;

	const UBSMoveSettings* Settings = UBSMoveSettings::Get();
	FName Sound;
	if (Kind == EBSWaterEvent::Enter || Kind == EBSWaterEvent::MountLeft)
	{
		Sound = (Report.Strength >= Settings->BigSplashStrength && !Settings->WaterEnterBigSound.IsNone()) ? Settings->WaterEnterBigSound : Settings->WaterEnterSound;
	}
	else if (Kind == EBSWaterEvent::Leave)
	{
		Sound = Settings->WaterLeaveSound;
	}
	else if (Kind == EBSWaterEvent::Stroke)
	{
		Sound = Settings->SwimStrokeSound;
	}
	if (UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this); Audio && !Sound.IsNone())
	{
		Audio->PlayEventAt(Sound, Report.Location);
	}
	OnWaterEvent.Broadcast(Report);
	if (UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this))
	{
		World->NotifyWater(Report, Why);
	}
}

void UBSSwimComponent::BeginSwim(EBSSwimEntry How)
{
	ACharacter* Hero = GetHero();
	if (!Hero || bSwimming)
	{
		return;
	}
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	bSwimming = true;
	Entry = How;
	BoomSide = 0;
	LastLipDistance = -1.f;
	LastEnd = EBSSwimEnd::None;
	SwimSeconds = SwumLength = DriftLength = DeepestPlunge = 0.f;
	StrokeTime = BackTime = 0.f;
	StartLocation = LastLocation = Hero->GetActorLocation();

	// The water takes his fall: what is left of it carries him under his float line, and the float brings him up.
	FVector Velocity = Move->Velocity;
	PlungeSpeed = Move->IsFalling() ? FMath::Clamp(static_cast<float>(Velocity.Z), -MaxPlungeSpeed, 0.f) : 0.f;
	Velocity.Z = 0.0;
	Velocity = Velocity.GetClampedToMaxSize(1.4 * SwimSpeed);

	SavedMaxAcceleration = Move->MaxAcceleration;
	SavedBrakingFlying = Move->BrakingDecelerationFlying;
	SavedMaxFlySpeed = Move->MaxFlySpeed;
	Move->SetMovementMode(MOVE_Flying);
	Move->Velocity = Velocity;
	Move->MaxAcceleration = SwimAcceleration;
	Move->BrakingDecelerationFlying = SwimBraking;
	Move->MaxFlySpeed = SwimSpeed;

	GetHeroBody()->SetCameraStretch(1.f, CameraRise, 0.f);
	// A swimmer does not fight: what he held goes back to its place.
	if (GetHeroBody()->AreWeaponsDrawn())
	{
		GetHeroBody()->SetWeaponsDrawn(false);
	}
	Emit(EBSWaterEvent::SwimBegan, 0.f, EntryWord(How));
}

void UBSSwimComponent::EndSwim(EBSSwimEnd Why, bool bSetMode)
{
	ACharacter* Hero = GetHero();
	if (!Hero || !bSwimming)
	{
		return;
	}
	bSwimming = false;
	bHeld = false;
	LastEnd = Why;
	PlungeSpeed = 0.f;
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	Move->MaxAcceleration = SavedMaxAcceleration;
	Move->BrakingDecelerationFlying = SavedBrakingFlying;
	Move->MaxFlySpeed = SavedMaxFlySpeed;
	if (bSetMode && Move->MovementMode == MOVE_Flying)
	{
		Move->SetMovementMode(Why == EBSSwimEnd::Stood ? MOVE_Walking : MOVE_Falling);
	}
	GetHeroBody()->ClearCameraStretch();
	// The stand-in's lie is gone with the swim, at once: whoever takes his body next finds it as it stands.
	if (bMeshTilted)
	{
		bMeshTilted = false;
		BodyPitch = 0.f;
		if (!GetOwnMount()->HasMount())
		{
			Hero->GetMesh()->SetRelativeLocationAndRotation(RestMeshLocation, RestMeshRotation);
		}
	}
	Emit(EBSWaterEvent::SwimEnded, 0.f, EndWord(Why));
	if (Hero->IsPlayerControlled())
	{
		const FVector At = Hero->GetActorLocation();
		UE_LOG(LogBrokenSky, Display, TEXT("Swim ended: %s %s at x=%.0f y=%.0f z=%.0f | went afloat (%s) at x=%.0f y=%.0f | %.1f s, %.1f m through the water, %.1f m of it the current's, deepest %.0f cm under the float line"),
			*GetHeroBody()->GetIdentity().Name, EndWord(Why), At.X, At.Y, At.Z, EntryWord(Entry), StartLocation.X, StartLocation.Y,
			SwimSeconds, SwumLength / 100.f, DriftLength / 100.f, DeepestPlunge);
	}
}

void UBSSwimComponent::ThrowOverLip()
{
	ACharacter* Hero = GetHero();
	const UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	FVector Pool;
	if (!Hero || !World || !World->GetFallPool(Pool))
	{
		return;
	}
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const FVector At = Hero->GetActorLocation();
	const double Drop = At.Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Pool.Z;
	const double Gravity = FMath::Abs(static_cast<double>(Move->GetGravityZ()));
	if (Drop < 1000.0 || Gravity < KINDA_SMALL_NUMBER)
	{
		return;
	}
	// How long the fall to the pool's level takes: free fall up to the air's top speed, then at it. The way over the
	// ground in that time is the way to the pool, so he comes down in its middle, wherever on the lip he went over.
	const APhysicsVolume* Air = Hero->GetPhysicsVolume();
	const double Terminal = FMath::Max(static_cast<double>(Air ? Air->TerminalVelocity : 4000.f), 100.0);
	const double FreeDrop = Terminal * Terminal / (2.0 * Gravity);
	const double Seconds = Drop <= FreeDrop ? FMath::Sqrt(2.0 * Drop / Gravity) : Terminal / Gravity + (Drop - FreeDrop) / Terminal;
	const FVector2D Way(Pool.X - At.X, Pool.Y - At.Y);
	Move->Velocity = FVector(Way.X / Seconds, Way.Y / Seconds, 0.0);
	if (Move->MovementMode != MOVE_Falling)
	{
		Move->SetMovementMode(MOVE_Falling);
	}
	if (Hero->IsPlayerControlled())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Swim: %s went over the lip at x=%.0f y=%.0f: thrown out at %.0f cm/s towards the pool at x=%.0f y=%.0f, %.0f m down, about %.1f s"),
			*GetHeroBody()->GetIdentity().Name, At.X, At.Y, Move->Velocity.Size2D(), Pool.X, Pool.Y, Drop / 100.0, Seconds);
	}
}

void UBSSwimComponent::TickSwim(float DeltaTime, float Depth)
{
	ACharacter* Hero = GetHero();
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
	const FVector At = Hero->GetActorLocation();
	const float Line = GetSwimLine();
	SwimSeconds += DeltaTime;
	// How far he went since the last frame: swimming and the current take him a few centimetres; BoomJumpCm or more is
	// a teleport (the boom's side is decided again after one).
	const float Moved = static_cast<float>(FVector::Dist2D(At, LastLocation));
	SwumLength += Moved;
	LastLocation = At;

	// The bed came up under him: he stands and wades on.
	if (Depth < Line - StandBand)
	{
		FFindFloorResult Floor;
		Move->ComputeFloorDist(At, 4.f, 4.f, Floor, Capsule->GetScaledCapsuleRadius());
		if (Floor.IsWalkableFloor())
		{
			if (Floor.GetDistanceToFloor() > 0.5f)
			{
				Hero->AddActorWorldOffset(FVector(0.0, 0.0, -Floor.GetDistanceToFloor() + 0.5), true);
			}
			EndSwim(EBSSwimEnd::Stood);
			return;
		}
	}

	// ---- The float: over his line he sinks to it, under it the water lifts him ----
	// In steps of a thirtieth of a second at most: a long frame must not throw him about.
	float Over = Line - Depth;   // above 0: his feet are higher than the float holds them
	DeepestPlunge = FMath::Max(DeepestPlunge, -Over);
	float Rise = 0.f;
	for (float Left = FMath::Min(DeltaTime, 0.5f); Left > KINDA_SMALL_NUMBER;)
	{
		const float Step = FMath::Min(Left, 1.f / 30.f);
		Left -= Step;
		const float Pull = Over > 0.f
			? -SinkPull * FMath::Min(Over / 10.f, 1.f) - SinkDrag * PlungeSpeed
			: FloatSpring * (-Over) - FloatDamping * PlungeSpeed;
		PlungeSpeed = FMath::Clamp(PlungeSpeed + Pull * Step, -MaxPlungeSpeed, MaxPlungeSpeed);
		Rise += PlungeSpeed * Step;
		Over += PlungeSpeed * Step;
	}
	FHitResult Hit;
	Hero->AddActorWorldOffset(FVector(0.0, 0.0, Rise), true, &Hit);
	if (Hit.bBlockingHit)
	{
		PlungeSpeed = 0.f;
	}

	// ---- Over the ground the engine's flight moves him by the keys; here: no speed up or down of its own, and his
	// way turns to where the keys point as the ground's friction turns it on foot ----
	FVector Velocity = Move->Velocity;
	Velocity.Z = 0.0;
	const FVector Push = Move->GetCurrentAcceleration().GetSafeNormal2D();
	if (!Push.IsNearlyZero())
	{
		Velocity -= (Velocity - Push * Velocity.Size()) * FMath::Min(DeltaTime * SwimFriction, 1.f);
	}

	// ---- The current, and the lip of a fall ----
	// light-005: the current pulls towards the lip and grows to LipPullScale times the stream's own on the
	// way there. Above the boom's line (LipHoldDistance above the lip) nobody swims or drifts past it: the boom stops
	// him. Whoever is below the line (he went afloat there, from the bank) is not carried back up through the boom
	// any more: the current takes him to the lip and over it, and he falls into the pool at the fall's foot (the game
	// has no harm from a fall; the pool is deep water).
	const FVector Flow(Sample.Flow.X, Sample.Flow.Y, 0.0);
	float Current = Sample.CurrentSpeed;
	LastLipDistance = Sample.DistanceToLip;
	if (Sample.DistanceToLip >= 0.f)
	{
		const float Lip = Sample.DistanceToLip;
		Current *= FMath::Lerp(1.f, FMath::Max(LipPullScale, 1.f), 1.f - FMath::SmoothStep(0.f, FMath::Max(LipWarnDistance, 1.f), Lip));
		if (Lip < LipWarnDistance && !bWarned)
		{
			bWarned = true;
			Emit(EBSWaterEvent::LipWarning, 0.f);
			if (Hero->IsPlayerControlled())
			{
				if (UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
				{
					Interface->ShowError(UBSMoveSettings::Get()->LipWarningText);
				}
			}
		}
		else if (Lip > LipWarnDistance + 1000.f)
		{
			bWarned = false;
		}
		// Nobody swims or drifts past the line, at any frame rate. Room: how far down he may still go. When this
		// frame could take him past it, his speed downstream is cut to what brings him onto the line and no further,
		// and what the keys ask of this frame loses its part downstream (whoever steers him has ticked: see the
		// tick's order). One who is beyond the line (he went afloat there) is carried back up to it.
		const float Room = Lip - LipHoldDistance;
		// Held at the boom: above its line, or on it within LipHoldBand (a frame's rounding, one who swam onto it). The
		// side is decided once (BoomSide): one held above it whom a push or a correction puts further past the line
		// stays held and is put back onto it, and is never taken for one who went afloat below it.
		if (BoomSide == 0 || Moved > BoomJumpCm)
		{
			BoomSide = Room >= -LipHoldBand ? 1 : -1;
		}
		const bool bAboveBoom = BoomSide > 0;
		const float MaxDown = bAboveBoom ? FMath::Max(Room, 0.f) / FMath::Max(DeltaTime, KINDA_SMALL_NUMBER) : TNumericLimits<float>::Max();
		const double Down = FVector::DotProduct(Velocity, Flow);
		if (bAboveBoom && Down + SwimAcceleration * DeltaTime > MaxDown)
		{
			if (Down > MaxDown)
			{
				Velocity -= Flow * (Down - MaxDown);
			}
			FVector Asked = Hero->ConsumeMovementInputVector();
			const double AskedDown = FVector::DotProduct(Asked, Flow);
			if (AskedDown > 0.0)
			{
				Asked -= Flow * AskedDown;
			}
			if (!Asked.IsNearlyZero())
			{
				Hero->AddMovementInput(Asked);
			}
		}
		Current = FMath::Min(Current, MaxDown);
		if (bAboveBoom && Room < 0.f)
		{
			Hero->AddActorWorldOffset(-Flow * FMath::Min(-Room, LipPushSpeed * DeltaTime), true);
		}
		if (bAboveBoom && Room < 5.f)
		{
			if (!bHeld)
			{
				bHeld = true;
				Emit(EBSWaterEvent::LipHeld, 0.f);
			}
		}
		else if (Room > 500.f || !bAboveBoom)
		{
			bHeld = false;
		}
	}
	else
	{
		bHeld = false;
		BoomSide = 0;
	}
	Move->Velocity = Velocity;
	if (Current > 0.f)
	{
		Hero->AddActorWorldOffset(Flow * (Current * DeltaTime), true);
		DriftLength += Current * DeltaTime;
	}
	TickStroke(DeltaTime);
}

void UBSSwimComponent::TickStroke(float DeltaTime)
{
	// ---- The stroke's place in its loop, by the water covered; an event at each pull ----
	ACharacter* Hero = GetHero();
	FVector Velocity = Hero->GetCharacterMovement()->Velocity;
	Velocity.Z = 0.0;
	FBSMoveClips Clips;
	const FBSMoveClips* Mixer = SwimClipsOf(Hero, Clips) ? &Clips : nullptr;
	const bool bClips = Mixer && Mixer->bSwimLayer;
	const float Along = static_cast<float>(FVector::DotProduct(Velocity, Hero->GetActorForwardVector()));
	if (Along > 40.f)
	{
		const float Seconds = FMath::Max(bClips ? Mixer->SwimClipSeconds : StandInStrokeSeconds, 0.1f);
		const float PullAt = FMath::Clamp(bClips ? Mixer->SwimStrokeTime : StandInStrokeAt, 0.f, Seconds - 0.01f);
		const float Rate = FMath::Max(Along / FMath::Max(bClips ? Mixer->SwimClipSpeed : SwimSpeed, 1.f), 0.5f);
		const float Old = StrokeTime;
		StrokeTime += DeltaTime * Rate;
		const bool bWrapped = StrokeTime >= Seconds;
		if (bWrapped)
		{
			StrokeTime = FMath::Fmod(StrokeTime, Seconds);
		}
		if ((Old < PullAt && (StrokeTime >= PullAt || bWrapped)) || (bWrapped && StrokeTime >= PullAt))
		{
			Emit(EBSWaterEvent::Stroke, FMath::Clamp(Along / FMath::Max(SwimSpeed, 1.f), 0.4f, 1.f));
		}
	}
	else if (Along < -40.f)
	{
		const float Seconds = FMath::Max(bClips ? Mixer->SwimBackClipSeconds : StandInStrokeSeconds, 0.1f);
		const float Rate = FMath::Max(-Along / FMath::Max(bClips ? Mixer->SwimBackClipSpeed : SwimBackSpeed, 1.f), 0.5f);
		BackTime = FMath::Fmod(BackTime + DeltaTime * Rate, Seconds);
	}
}

void UBSSwimComponent::TickStandIn(float DeltaTime)
{
	ACharacter* Hero = GetHero();
	if (!bSwimming || HasSwimClips() || GetOwnMount()->HasMount() || GetOwnGlide()->IsBodyTilted())
	{
		if (bMeshTilted && bSwimming)
		{
			// The clips came in, or the glide's own tilt is still easing out: stand him as he was.
			bMeshTilted = false;
			BodyPitch = 0.f;
			Hero->GetMesh()->SetRelativeLocationAndRotation(RestMeshLocation, RestMeshRotation);
		}
		return;
	}
	USkeletalMeshComponent* Body = Hero->GetMesh();
	if (!bMeshTilted)
	{
		RestMeshLocation = Body->GetRelativeLocation();
		RestMeshRotation = Body->GetRelativeRotation().Quaternion();
		bMeshTilted = true;
		BodyPitch = 0.f;
	}
	// Until the animation has a stroke: the stride laid forward at the surface, about a point of his chest.
	const float Along = static_cast<float>(FVector::DotProduct(Hero->GetVelocity(), Hero->GetActorForwardVector()));
	BodyPitch = FMath::FInterpTo(BodyPitch, -StandInBodyPitch * FMath::Clamp(Along / StandInFullSpeed, 0.f, 1.f), DeltaTime, 5.f);
	const FVector Pivot(0.0, 0.0, GetSwimLine() - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 10.0);
	const FQuat Tilt = FRotator(BodyPitch, 0.f, 0.f).Quaternion();
	Body->SetRelativeLocationAndRotation(Pivot + Tilt.RotateVector(RestMeshLocation - Pivot), Tilt * RestMeshRotation);
}

void UBSSwimComponent::TickCamera(float DeltaTime)
{
	ACharacter* Hero = GetHero();
	APlayerController* Player = Cast<APlayerController>(Hero->GetController());
	UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	APlayerCameraManager* Manager = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Manager || !World)
	{
		return;
	}
	if (!bPitchSaved)
	{
		OwnPitchMax = Manager->ViewPitchMax;
		CameraLimit = OwnPitchMax;
		bPitchSaved = true;
	}
	// While the camera's own place is over water, the look is held where the camera would come within
	// CameraClearance of the surface, as a floor holds it.
	float Limit = OwnPitchMax;
	CameraOver = 0.f;
	const FVector Camera = GetOwnCamera()->GetComponentLocation();
	const FVector Pivot = GetOwnBoom()->GetComponentLocation();
	FBSWaterSample At;
	if (World->WaterAt(Camera, At, CameraHint))
	{
		double Ground = 0.0;
		if (World->GroundUnder(Camera.X, Camera.Y, At.SurfaceZ + 2.0, UBSMoveSettings::Get()->MaxWaterDepth, Ground) && Ground < At.SurfaceZ - 1.0)
		{
			CameraOver = static_cast<float>(Camera.Z) - At.SurfaceZ;
			const float Arm = FMath::Max(static_cast<float>(FVector::Dist(Pivot, Camera)), 50.f);
			const float Sine = (static_cast<float>(Pivot.Z) - (At.SurfaceZ + CameraClearance)) / Arm;
			Limit = FMath::Min(Limit, FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Sine, -0.5f, 1.f))));
		}
	}
	CameraHint = At.Hint;
	if (Limit >= CameraLimit)
	{
		CameraLimit = Limit;
	}
	else
	{
		// Brought up gently from where he looks now, not snapped.
		const float Now = FRotator::NormalizeAxis(Player->GetControlRotation().Pitch);
		CameraLimit = FMath::Max(FMath::FInterpTo(FMath::Min(CameraLimit, FMath::Max(Now, Limit)), Limit, DeltaTime, CameraPitchEase), Limit);
	}
	Manager->ViewPitchMax = CameraLimit;
}

void UBSSwimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ACharacter* Hero = GetHero();
	UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	if (!Hero || !World)
	{
		return;
	}
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	// A hero whose physics sleep (carried along a path far from the player) is nobody's swimmer.
	if (Move->MovementMode == MOVE_None || !Move->IsComponentTickEnabled())
	{
		return;
	}
	// Online, a hero another machine moves: his own client floats him. Here the water is only read.
	if (FBSNet::IsNetDriven(Hero))
	{
		TickNetDriven(DeltaTime);
		return;
	}
	// Something else took his body while he swam (a revival, a teleport's own mode): the swim is over.
	if (bSwimming && Move->MovementMode != MOVE_Flying)
	{
		EndSwim(EBSSwimEnd::Moved, false);
	}
	// After whoever steers him: what the keys or a brain ask of this frame is there when the swim looks at it.
	if (AController* Steers = Hero->GetController(); Steers != TickAfter.Get())
	{
		if (AController* Old = TickAfter.Get())
		{
			PrimaryComponentTick.RemovePrerequisite(Old, Old->PrimaryActorTick);
		}
		if (Steers)
		{
			PrimaryComponentTick.AddPrerequisite(Steers, Steers->PrimaryActorTick);
		}
		TickAfter = Steers;
	}
	const bool bPlayer = Hero->IsPlayerControlled();
	if (bPlayer)
	{
		TickCamera(DeltaTime);
	}

	// Far from every water a hero looks seldom; the player's own hero and anyone in or near water, every frame.
	CheckLeft -= DeltaTime;
	if (!bSwimming && !bInWater && !bPlayer && CheckLeft > 0.f)
	{
		return;
	}
	const UBSMoveSettings* Settings = UBSMoveSettings::Get();
	UBSMountComponent* Mount = GetOwnMount();
	FVector At = Hero->GetActorLocation();
	bSampleWater = World->WaterAt(At, Sample, Sample.Hint);
	CheckLeft = bSampleWater ? 0.f : FMath::Clamp((Sample.DistanceToWater - 300.f) / 2600.f, 0.f, 2.f);
	float Feet = static_cast<float>(At.Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	float Depth = bSampleWater ? Sample.SurfaceZ - Feet : 0.f;
	// Out of the air he is in the water the frame his fall would take him into it: a long frame at a fall's speed
	// must not put him on the bed before anybody saw him wet. Far under a water's level (at a cliff's foot beside a
	// lip) is not in it. One who went afloat a frame's fall over the surface stays the water's while he comes down
	// to it; one who is taken higher than that (a teleport) is not.
	const float Ahead = Move->IsFalling() ? FMath::Max(static_cast<float>(-Move->Velocity.Z), 0.f) * DeltaTime : 0.f;
	const float StillOver = FMath::Max(MaxPlungeSpeed * DeltaTime + 20.f, 150.f);
	bool bWet = bSampleWater && (bSwimming ? Depth > -StillOver : (Depth + Ahead > 0.f && Depth <= Settings->MaxWaterDepth + 100.f));

	// ---- A rider: the mount wades as far as its legs go; deeper, it leaves him ----
	if (bWet && Mount->IsMounted() && Depth >= MountSwimDepth)
	{
		WaterDepth = Depth;
		Mount->DismountAtOnce();
		Emit(EBSWaterEvent::MountLeft, 0.8f);
		NextEntry = EBSSwimEntry::MountLeft;
		At = Hero->GetActorLocation();
		Feet = static_cast<float>(At.Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Depth = Sample.SurfaceZ - Feet;
		bWet = Depth > 0.f;
	}

	// ---- In and out of the water ----
	const bool bNowIn = bSwimming || (bWet && Depth + Ahead > (bInWater ? 2.f : 6.f));
	if (bNowIn != bInWater)
	{
		bInWater = bNowIn;
		if (bNowIn)
		{
			const bool bFromAir = Move->IsFalling();
			const float Strength = bFromAir
				? FMath::Clamp(static_cast<float>(-Move->Velocity.Z) / 1500.f, 0.2f, 1.f)
				: 0.15f + 0.15f * FMath::Clamp(static_cast<float>(Move->Velocity.Size2D()) / 600.f, 0.f, 1.f);
			WaterDepth = FMath::Max(Depth, 0.f);
			Emit(EBSWaterEvent::Enter, Strength, bFromAir ? TEXT("out of the air") : TEXT("waded in"));
			RippleLeft = RippleMovingSeconds;
		}
		else
		{
			Emit(EBSWaterEvent::Leave, 0.3f);
			NextEntry = EBSSwimEntry::None;
		}
	}
	WaterDepth = bNowIn ? FMath::Max(Depth, 0.f) : 0.f;

	// ---- Afloat, or about to be ----
	if (bSwimming)
	{
		if (!bWet)
		{
			const bool bOverLip = LastLipDistance >= 0.f && LastLipDistance <= LipOverBand;
			EndSwim(EBSSwimEnd::NoWater);
			if (bOverLip)
			{
				ThrowOverLip();
			}
		}
		else
		{
			TickSwim(DeltaTime, Depth);
		}
	}
	else if (bNowIn && !Mount->HasMount())
	{
		const float Line = GetSwimLine();
		if (Move->IsFalling())
		{
			UBSGlideComponent* Glide = GetOwnGlide();
			const bool bGliding = Glide->IsGliding();
			if (Depth + Ahead >= (bGliding ? GlideEnterDepth : EnterKneeDepth))
			{
				// Is the water deep enough to swim where he comes down: the bed under his feet.
				float BedDepth = Settings->MaxWaterDepth;
				FHitResult Hit;
				const FVector From(At.X, At.Y, Feet);
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSSwimBed), false, Hero);
				if (GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0.0, 0.0, Ahead + Line + 50.0), ECC_Pawn, Params))
				{
					BedDepth = Depth + Hit.Distance;
				}
				if (BedDepth >= Line - StandBand)
				{
					if (bGliding)
					{
						Glide->EndInWater();
					}
					BeginSwim(bGliding ? EBSSwimEntry::Glided : (NextEntry == EBSSwimEntry::MountLeft ? EBSSwimEntry::MountLeft : EBSSwimEntry::Fell));
				}
			}
		}
		else if (Move->IsMovingOnGround() && Depth >= Line)
		{
			BeginSwim(NextEntry == EBSSwimEntry::MountLeft ? EBSSwimEntry::MountLeft : EBSSwimEntry::Waded);
		}
	}
	if (bSwimming)
	{
		WaterDepth = FMath::Max(Sample.SurfaceZ - (static_cast<float>(Hero->GetActorLocation().Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), 0.f);
	}
	TickStandIn(DeltaTime);

	// ---- Rings on the water where he is ----
	if (bInWater)
	{
		RippleLeft -= DeltaTime;
		if (RippleLeft <= 0.f)
		{
			const float Speed = static_cast<float>(Hero->GetVelocity().Size2D());
			const bool bMoving = Speed > 30.f;
			RippleLeft = bMoving ? RippleMovingSeconds : RippleRestSeconds;
			Emit(EBSWaterEvent::Ripple, bMoving ? FMath::Clamp(Speed / FMath::Max(SwimSpeed, 1.f), 0.15f, 1.f) : 0.1f);
		}
		if (bLogSwim && bPlayer)
		{
			LogLeft -= DeltaTime;
			if (LogLeft <= 0.f)
			{
				LogLeft = 0.5f;
				UE_LOG(LogBrokenSky, Display, TEXT("Swim log: %s"), *Describe());
			}
		}
	}
}

void UBSSwimComponent::TickNetDriven(float DeltaTime)
{
	ACharacter* Hero = GetHero();
	UBSMoveSubsystem* World = UBSMoveSubsystem::Get(this);
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	// A dedicated server shows nobody: no splash, no rings, no stroke. It keeps only whether he is afloat.
	const bool bShown = !IsRunningDedicatedServer();
	const bool bAfloat = Move->MovementMode == MOVE_Flying;

	// The water where he is, as it is read for a hero who moves himself (the wade's depth, in and out).
	// (On a player's machine one who is far from every water is looked at seldom, as in single player; never more than a
	// quarter of a second late, since he may be put anywhere. Until then he is as dry as he was.)
	const FVector At = Hero->GetActorLocation();
	CheckLeft -= DeltaTime;
	if (!bShown || bAfloat || bSwimming || bInWater || CheckLeft <= 0.f)
	{
		bSampleWater = World->WaterAt(At, Sample, Sample.Hint);
		CheckLeft = bSampleWater ? 0.f : FMath::Clamp((Sample.DistanceToWater - 300.f) / 2600.f, 0.f, 0.25f);
	}
	const float Feet = static_cast<float>(At.Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Depth = bSampleWater ? Sample.SurfaceZ - Feet : 0.f;
	const bool bNowIn = bAfloat || (bSampleWater && Depth > (bInWater ? 2.f : 6.f) && Depth <= UBSMoveSettings::Get()->MaxWaterDepth + 100.f);
	if (bNowIn != bInWater)
	{
		bInWater = bNowIn;
		WaterDepth = bNowIn ? FMath::Max(Depth, 0.f) : 0.f;
		if (bShown)
		{
			if (bNowIn)
			{
				const float Strength = bNetWasFalling
					? FMath::Clamp(static_cast<float>(-Move->Velocity.Z) / 1500.f, 0.2f, 1.f)
					: 0.15f + 0.15f * FMath::Clamp(static_cast<float>(Move->Velocity.Size2D()) / 600.f, 0.f, 1.f);
				Emit(EBSWaterEvent::Enter, Strength, bNetWasFalling ? TEXT("out of the air") : TEXT("waded in"));
				RippleLeft = RippleMovingSeconds;
			}
			else
			{
				Emit(EBSWaterEvent::Leave, 0.3f);
			}
		}
	}
	WaterDepth = bNowIn ? FMath::Max(Depth, 0.f) : 0.f;

	// Afloat, or on his feet again: as the network has his way of moving.
	if (bAfloat != bSwimming)
	{
		bSwimming = bAfloat;
		bHeld = false;
		if (bAfloat)
		{
			Entry = bNetWasFalling ? EBSSwimEntry::Fell : EBSSwimEntry::Waded;
			LastEnd = EBSSwimEnd::None;
			SwimSeconds = SwumLength = DriftLength = DeepestPlunge = 0.f;
			StrokeTime = BackTime = 0.f;
			StartLocation = LastLocation = At;
			if (bShown)
			{
				Emit(EBSWaterEvent::SwimBegan, 0.f, EntryWord(Entry));
			}
		}
		else
		{
			LastEnd = Move->IsMovingOnGround() ? EBSSwimEnd::Stood : EBSSwimEnd::Moved;
			if (bMeshTilted)
			{
				bMeshTilted = false;
				BodyPitch = 0.f;
				if (!GetOwnMount()->HasMount())
				{
					Hero->GetMesh()->SetRelativeLocationAndRotation(RestMeshLocation, RestMeshRotation);
				}
			}
			if (bShown)
			{
				Emit(EBSWaterEvent::SwimEnded, 0.f, EndWord(LastEnd));
			}
		}
	}
	bNetWasFalling = Move->IsFalling();
	if (!bShown)
	{
		return;
	}
	if (bSwimming)
	{
		SwimSeconds += DeltaTime;
		TickStroke(DeltaTime);
	}
	TickStandIn(DeltaTime);
	if (bInWater)
	{
		RippleLeft -= DeltaTime;
		if (RippleLeft <= 0.f)
		{
			const float Speed = static_cast<float>(Hero->GetVelocity().Size2D());
			const bool bMoving = Speed > 30.f;
			RippleLeft = bMoving ? RippleMovingSeconds : RippleRestSeconds;
			Emit(EBSWaterEvent::Ripple, bMoving ? FMath::Clamp(Speed / FMath::Max(SwimSpeed, 1.f), 0.15f, 1.f) : 0.1f);
		}
	}
}

const TCHAR* UBSSwimComponent::EntryWord(EBSSwimEntry Entry)
{
	switch (Entry)
	{
	case EBSSwimEntry::Waded: return TEXT("waded");
	case EBSSwimEntry::Fell: return TEXT("fell");
	case EBSSwimEntry::Glided: return TEXT("glided");
	case EBSSwimEntry::MountLeft: return TEXT("mount");
	default: return TEXT("none");
	}
}

const TCHAR* UBSSwimComponent::EndWord(EBSSwimEnd End)
{
	switch (End)
	{
	case EBSSwimEnd::Stood: return TEXT("stood");
	case EBSSwimEnd::NoWater: return TEXT("nowater");
	case EBSSwimEnd::Moved: return TEXT("moved");
	default: return TEXT("none");
	}
}

FString UBSSwimComponent::Describe() const
{
	const ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return TEXT("no hero");
	}
	const FVector At = Hero->GetActorLocation();
	const FVector Velocity = Hero->GetVelocity();
	const float Feet = static_cast<float>(At.Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Line = GetSwimLine();
	FString Out = FString::Printf(
		TEXT("swim=%d wading=%d in_water=%d water=%s depth=%.0f line=%.0f head=%.0f x=%.0f y=%.0f feet=%.0f level=%.0f speed=%.0f along=%.0f"),
		bSwimming ? 1 : 0, IsWading() ? 1 : 0, bInWater ? 1 : 0, bSampleWater ? *Sample.Water.ToString() : TEXT("none"), WaterDepth, Line, HeadHeight,
		At.X, At.Y, Feet, bSampleWater ? Sample.SurfaceZ : 0.f, Velocity.Size2D(), FVector::DotProduct(Velocity, Hero->GetActorForwardVector()));
	Out += FString::Printf(TEXT(" wade_share=%.2f speed_share=%.2f"), GetWadeShare(), GetWadeSpeedShare());
	if (bSwimming)
	{
		Out += FString::Printf(TEXT(" entry=%s under_line=%.0f seconds=%.1f swum_m=%.1f drift_m=%.1f"), EntryWord(Entry), WaterDepth - Line, SwimSeconds, SwumLength / 100.f, DriftLength / 100.f);
	}
	if (bSampleWater && Sample.DistanceToLip >= 0.f)
	{
		Out += FString::Printf(TEXT(" lip_m=%.1f held=%d warned=%d"), Sample.DistanceToLip / 100.f, bHeld ? 1 : 0, bWarned ? 1 : 0);
	}
	if (Hero->IsPlayerControlled())
	{
		Out += FString::Printf(TEXT(" camera_over=%.0f look_limit=%.1f"), CameraOver, CameraLimit);
	}
	Out += FString::Printf(TEXT(" pose=%s last_entry=%s last_end=%s"), HasSwimClips() ? TEXT("clips") : TEXT("stand-in"), EntryWord(Entry), EndWord(LastEnd));
	return Out;
}
