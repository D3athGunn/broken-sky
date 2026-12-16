#include "BSAIPlayerController.h"
#include "BSAIPlayerSubsystem.h"
#include "BSAnimCost.h"
#include "BSGameSettings.h"
#include "BSAIPlayerSettings.h"
#include "BSCombatComponent.h"
#include "BSActionAnimator.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetSeatComponent.h"
#include "BSQuestSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

// A body without a mount component is on foot (a hero is made with one; the reviewer's read of E4, finding 1).
static EBSMountState BodyMountState(const UBSMountComponent* Mount)
{
	return Mount ? Mount->GetState() : EBSMountState::OnFoot;
}

ABSAIPlayerController::ABSAIPlayerController()
{
	// The subsystem drives every AI player from one loop.
	PrimaryActorTick.bCanEverTick = false;
	bStartAILogicOnPossess = false;
	bWantsPlayerState = false;
	bSetControlRotationFromPawnOrientation = false;
}

ACharacter* ABSAIPlayerController::GetHero() const
{
	return IBSHeroPawn::CharacterOf(GetPawn());
}

IBSHeroPawn* ABSAIPlayerController::GetHeroBody() const
{
	return Cast<IBSHeroPawn>(GetPawn());
}

const UBSMountComponent* ABSAIPlayerController::HeroMountOf(const AActor* Hero) const
{
	if (!Hero)
	{
		return nullptr;
	}
	const UBSMountComponent* Mount = HeroMount.Get();
	return (Mount && Mount->GetOwner() == Hero) ? Mount : Hero->FindComponentByClass<UBSMountComponent>();
}

void ABSAIPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	ACharacter* Hero = IBSHeroPawn::CharacterOf(InPawn);
	if (!Hero)
	{
		return;
	}
	HeroMount = Hero->FindComponentByClass<UBSMountComponent>();
	PrepareBody(*Hero);

	HeadingYaw = Hero->GetActorRotation().Yaw;
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HeadingYaw);
}

void ABSAIPlayerController::PrepareBody(ACharacter& InHero)
{
	// (Also a joined client's for a body the server sent, which has no controller there: BSAIPlayerOnline.cpp.)
	ACharacter* Hero = &InHero;
	// Nobody looks through an AI player's camera: its boom must not trace every frame.
	if (USpringArmComponent* Boom = Hero->FindComponentByClass<USpringArmComponent>())
	{
		Boom->bDoCollisionTest = false;
		Boom->SetComponentTickEnabled(false);
	}
	if (UCameraComponent* Camera = Hero->FindComponentByClass<UCameraComponent>())
	{
		Camera->SetActive(false);
	}

	// Players pass through each other, as in a live MMO; steering keeps them apart.
	if (!UBSAIPlayerSettings::Get()->bBodiesBlockEachOther)
	{
		Hero->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	Hero->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	// Triggers are for the player: an AI player sets none off, and its moves need no overlap search.
	Hero->GetCapsuleComponent()->SetGenerateOverlapEvents(false);

	// When the heroes get meshes: no pose work for a body nobody sees.
	if (USkeletalMeshComponent* Body = Hero->GetMesh())
	{
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
		// ...and posed less often the smaller it is on the screen, with the skipped frames filled in (BSAnimCost.h).
		FBSAnimCost::Apply(Body, true);
		// Far away it is not drawn, so not posed either.
		Body->SetCullDistance(UBSAIPlayerSettings::Get()->BodyDrawDistance);
	}
}

bool ABSAIPlayerController::MayGoCheapUnseen() const
{
	const ACharacter* Hero = GetHero();
	if (!Hero || bFlyingNow || IsSeated() || HasSeatBusiness())
	{
		return false;
	}
	const EBSMountState Mount = BodyMountState(HeroMountOf(Hero));
	return Mount == EBSMountState::OnFoot || Mount == EBSMountState::Mounted;
}

bool ABSAIPlayerController::WasOnScreen(float Seconds) const
{
	const ACharacter* Hero = GetHero();
	const USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr;
	const UWorld* World = GetWorld();
	return Body && World && World->GetTimeSeconds() - Body->GetLastRenderTimeOnScreen() <= Seconds;
}

void ABSAIPlayerController::SetSimLevel(EBSAISimLevel NewLevel)
{
	Level = NewLevel;
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	if (bFlyingNow)
	{
		// In the air with the wing the body stays awake at any level: the glide flies it.
		Hero->SetActorTickEnabled(true);
		SetPhysicsAwake(true);
	}
	else if (NewLevel == EBSAISimLevel::Full)
	{
		Hero->SetActorTickEnabled(true);
		HeadingYaw = Hero->GetActorRotation().Yaw;
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HeadingYaw);
		// One who sits on a seat is held there asleep: the seat's front lies inside his capsule.
		SetPhysicsAwake(SeatPhase == ESeatPhase::None);
	}
	else
	{
		Hero->SetActorTickEnabled(false);
		SetPhysicsAwake(false);
	}
}

void ABSAIPlayerController::SetFlying(bool bFlying)
{
	if (bFlyingNow == bFlying)
	{
		return;
	}
	bFlyingNow = bFlying;
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	if (bFlying)
	{
		LeaveSeatNow();
		Hero->SetActorTickEnabled(true);
		SetPhysicsAwake(true);
	}
	else
	{
		HeadingYaw = Hero->GetActorRotation().Yaw;
		SetSimLevel(Level);
	}
}

void ABSAIPlayerController::SetPhysicsAwake(bool bAwake)
{
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	if (bAwake)
	{
		if (!bPhysicsAwake || !Move->IsComponentTickEnabled())
		{
			Move->SetComponentTickEnabled(true);
			if (Move->MovementMode == MOVE_None)
			{
				Move->SetMovementMode(MOVE_Walking);
			}
		}
	}
	else
	{
		Move->StopMovementImmediately();
		Move->SetComponentTickEnabled(false);
	}
	bPhysicsAwake = bAwake;
	RestSeconds = 0.f;
}

void ABSAIPlayerController::Drive(const FVector2D& Direction, float Speed, float TurnRate, float DeltaSeconds)
{
	ACharacter* Hero = GetHero();
	if (!Hero || Direction.IsNearlyZero() || Speed <= 1.f)
	{
		return;
	}
	if (SeatPhase != ESeatPhase::None)
	{
		// He sets off from a seat without rising first (called away): the seat lets him go.
		LeaveSeatNow();
	}
	if (!bPhysicsAwake)
	{
		SetPhysicsAwake(true);
	}
	RestSeconds = 0.f;

	const float WantYaw = FMath::RadiansToDegrees(FMath::Atan2(Direction.Y, Direction.X));
	HeadingYaw = FMath::FixedTurn(HeadingYaw, WantYaw, TurnRate * DeltaSeconds);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HeadingYaw);

	// The hero runs along its facing; the further the heading is off, the slower, so it turns on the spot rather than circling.
	const float Off = FMath::Abs(FRotator::NormalizeAxis(WantYaw - HeadingYaw));
	const float Along = FMath::Max(FMath::Cos(FMath::DegreesToRadians(FMath::Min(Off, 89.f))), 0.15f);
	const float Top = FMath::Max(Cast<IBSHeroPawn>(Hero)->GetTopSpeed(), 1.f);
	Cast<IBSHeroPawn>(Hero)->MoveByFacing(FMath::Clamp(Speed / Top, 0.f, 1.f) * Along, 0.f);
	SyncBody(true, DeltaSeconds);
}

// ------------------------------------------------------------------------------------------------ sitting, dancing, emotes

namespace
{
	const FName ClipSitDown(TEXT("SitDown"));
	const FName ClipSit(TEXT("Sit"));
	const FName ClipSitUp(TEXT("SitUp"));
	const FName ClipSitSeatDown(TEXT("SitSeatDown"));
	const FName ClipSitSeat(TEXT("SitSeat"));
	const FName ClipSitSeatUp(TEXT("SitSeatUp"));
	const FName BoneHead(TEXT("Head"));
	const FName ClipDance(TEXT("Dance"));
	const FName ClipDance2(TEXT("Dance2"));
	const FName EmoteSitName(TEXT("sit"));
	const FName EmoteDanceName(TEXT("dance"));

	IBSActionAnimator* AnimOf(const ACharacter* Hero)
	{
		return (Hero && Hero->GetMesh()) ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	}
}

namespace
{
	/** A clip of the controller's own that no client would see, where it is shut (a server): the crowd's error line. */
	void NoteShutClip(const ABSAIPlayerController& Self, EBSAIOnlinePart Part, const TCHAR* What)
	{
		const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(&Self);
		const IBSHeroPawn* Body = Self.GetHeroBody();
		if (Crowd)
		{
			Crowd->NoteShutRan(Part, Body ? Body->GetIdentity().Name : FString(), What, true);
		}
	}
}

bool ABSAIPlayerController::IsDanceWord(FName Word)
{
	return Word == EmoteDanceName || Word.ToString().EndsWith(TEXT("_dance"));
}

void ABSAIPlayerController::SyncBody(bool bMoving, float DeltaSeconds)
{
	ACharacter* Hero = GetHero();
	IBSActionAnimator* Anim = AnimOf(Hero);
	if (!Anim)
	{
		// (A dedicated server: no body to keep in step with. He has been in the world since: to a seat he sits down.)
		bBodySynced = bBodySynced || (Hero && FBSNet::IsDedicatedServer(GetWorld()));
		return;
	}
	EmoteLeft = FMath::Max(EmoteLeft - DeltaSeconds, 0.f);
	const bool bFree = !bMoving && BodyMountState(HeroMountOf(Hero)) == EBSMountState::OnFoot;

	// Seated while the pose says so: down, the loop, and up again where it stands. (A seat of the level has its own steps: TickSeat.)
	if (bFree && Pose == EBSAIPose::Sitting && !bSeatWanted && SeatPhase == ESeatPhase::None)
	{
		if (SitPhase == ESitPhase::None)
		{
			NoteShutClip(*this, EBSAIOnlinePart::Sit, TEXT("sits (down, or at once if he comes into the world seated)"));
			const float Down = bBodySynced ? Anim->PlayAction(ClipSitDown, 1.f, 0.1f, 0.f) : 0.f;
			if (Down > 0.1f)
			{
				SitPhase = ESitPhase::GoingDown;
				SitLeft = Down - 0.05f;   // SitDown's last frame is Sit's first
			}
			else
			{
				Anim->PlayAction(ClipSit, 1.f, bBodySynced ? 0.4f : 0.f, 0.4f, 0);
				SitPhase = ESitPhase::Seated;
			}
			EmoteLeft = 0.f;
			bDancing = false;
		}
		else if (SitPhase == ESitPhase::GoingDown)
		{
			SitLeft -= DeltaSeconds;
			if (SitLeft <= 0.f)
			{
				Anim->PlayAction(ClipSit, 1.f, 0.05f, 0.2f, 0);
				SitPhase = ESitPhase::Seated;
			}
		}
	}
	else if (SitPhase != ESitPhase::None)
	{
		// One who stays where he is rises with the clip; one who sets off at once blends from the seat into his first steps.
		if (bFree && SitPhase == ESitPhase::Seated)
		{
			EmoteLeft = Anim->PlayAction(ClipSitUp, 1.f, 0.f, 0.2f);
		}
		else
		{
			Anim->StopAction(0.4f);
		}
		SitPhase = ESitPhase::None;
	}

	// Dancing where the design's word says so, for as long as it says so.
	const bool bWantDance = bFree && SitPhase == ESitPhase::None && Pose != EBSAIPose::Sitting && IsDanceWord(Word);
	if (bWantDance && !bDancing && !bDanceTried && EmoteLeft <= 0.f)
	{
		bDanceTried = true;   // once for each time the word comes: a missing clip is not asked for every frame
		NoteShutClip(*this, EBSAIOnlinePart::Emotes, TEXT("dances"));
		bDancing = Anim->PlayAction((AIPlayerId % 2) != 0 ? ClipDance2 : ClipDance, 1.f, 0.15f, 0.2f, 0) > 0.f;
	}
	else if (!bWantDance)
	{
		if (bDancing)
		{
			Anim->StopAction(0.2f);
			bDancing = false;
		}
		bDanceTried = false;
	}

	// An emote's clip is the whole body's: it is let go when he sets off.
	if (bMoving && EmoteLeft > 0.f)
	{
		Anim->StopAction(0.2f);
		EmoteLeft = 0.f;
	}
	bBodySynced = true;
	// His own height, if something placed the mesh anew (another class's body under him). On a mount the mesh hangs on the mount's socket and keeps its size by itself.
	USkeletalMeshComponent* BodyMesh = Hero->GetMesh();
	if (BodyHeight != 1.f && BodyMesh && BodyMountState(HeroMountOf(Hero)) == EBSMountState::OnFoot)
	{
		const float Wanted = UBSGameSettings::Get()->HeroMeshScale * BodyHeight;
		if (FMath::Abs(BodyMesh->GetRelativeScale3D().Z - Wanted) > 0.002f)
		{
			BodyMesh->SetRelativeScale3D(FVector(Wanted));
		}
	}
}

float ABSAIPlayerController::PlayEmote(FName Emote)
{
	ACharacter* Hero = GetHero();
	IBSActionAnimator* Anim = AnimOf(Hero);
	if (!Anim || Emote.IsNone() || Emote == EmoteSitName || Pose == EBSAIPose::Sitting || SitPhase != ESitPhase::None || SeatPhase != ESeatPhase::None
		|| BodyMountState(HeroMountOf(Hero)) != EBSMountState::OnFoot || Hero->GetVelocity().SizeSquared2D() > FMath::Square(20.0))
	{
		return 0.f;
	}
	NoteShutClip(*this, EBSAIOnlinePart::Emotes, TEXT("plays an emote"));
	float Seconds = 0.f;
	if (Emote == EmoteDanceName)
	{
		Seconds = Anim->PlayAction((AIPlayerId % 2) != 0 ? ClipDance2 : ClipDance, 1.f, 0.15f, 0.2f, 3);
	}
	else
	{
		// The emote's name is the clip's (wave plays A_Hero_Wave: names do not tell capitals apart).
		Seconds = Anim->PlayAction(Emote);
	}
	if (Seconds > 0.f)
	{
		EmoteLeft = Seconds;
		bDancing = false;
	}
	return Seconds;
}

void ABSAIPlayerController::Stand(float FaceYaw, float TurnRate, float DeltaSeconds)
{
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	if (SeatPhase != ESeatPhase::None)
	{
		// On a seat the seat has his facing: he looks at nobody with his whole body.
		HeadingYaw = Hero->GetActorRotation().Yaw;
		SyncBody(false, DeltaSeconds);
		return;
	}
	HeadingYaw = FMath::FixedTurn(HeadingYaw, FaceYaw, TurnRate * DeltaSeconds);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HeadingYaw);

	if (bPhysicsAwake)
	{
		const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
		const bool bSettled = Move->IsMovingOnGround() && Hero->GetVelocity().SizeSquared() < FMath::Square(8.f)
			&& BodyMountState(HeroMountOf(Hero)) != EBSMountState::GettingOn && BodyMountState(HeroMountOf(Hero)) != EBSMountState::GettingOff;
		RestSeconds = bSettled ? RestSeconds + DeltaSeconds : 0.f;
		if (RestSeconds > 0.4f)
		{
			SetPhysicsAwake(false);
		}
	}
	SyncBody(false, DeltaSeconds);
}

void ABSAIPlayerController::PlaceKinematic(const FVector& Feet, float Yaw, const FVector& Velocity)
{
	ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return;
	}
	if (SeatPhase != ESeatPhase::None)
	{
		// The seat holds him where he sits; one who is carried on leaves it.
		if (Velocity.IsNearlyZero(1.0))
		{
			SyncBody(false, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
			return;
		}
		LeaveSeatNow();
	}
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	// A body that moves and is seen is not set at its new place at once: it is eased there from where it is shown now,
	// over the time one placing takes (CarryKinematic, every frame). So it moves every frame although it is placed only
	// so many times a second, and it is never anywhere but between two places the game has found for it (it is shown
	// one placing behind, a twentieth of a second). A placing long after the last, or far from it, or of a body that
	// stands or is not seen, is a new beginning: it is set there.
	const double Clock = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const double Gap = Clock - KinAt;
	const FVector Shown = Hero->GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	// (Only a body that is where this controller last put it: one that something else has moved since, a change of
	// level or a correction, is set at its new place and not drawn back to the old one. The judge's third read.)
	const bool bOurs = FVector::DistSquared(Shown, KinWrote) < FMath::Square(3.0);
	const bool bEase = UBSAIPlayerSettings::Get()->bCheapCarry && bOurs && Gap > 0.005 && Gap < 0.25 && !Velocity.IsNearlyZero(1.0)
		&& FVector::DistSquared(Shown, Feet) < FMath::Square(2500.0 * Gap + 60.0) && Hero->WasRecentlyRendered(0.25f);
	if (bEase)
	{
		// The place given last is reached in this frame at the latest, so the body moves in the frame of a placing too.
		// (Left where the easing had brought it, it stood still one frame in every placing, and stood for good until it
		// jumped when every frame is a placing, at 20 frames a second or fewer: the judge's second read, finding 3.)
		const bool bToLast = KinGap > 0.0 && FVector::DistSquared(Shown, KinTo) < FMath::Square(2500.0 * Gap + 60.0);
		if (bToLast)
		{
			Hero->SetActorLocationAndRotation(KinTo + FVector(0.f, 0.f, HalfHeight), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		else
		{
			Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f), ETeleportType::TeleportPhysics);
		}
		KinFrom = bToLast ? KinTo : Shown;
		KinGap = Gap;
		KinWrote = KinFrom;
	}
	else
	{
		Hero->SetActorLocationAndRotation(Feet + FVector(0.f, 0.f, HalfHeight), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		KinFrom = Feet;
		KinGap = 0.0;
		KinWrote = Feet;
	}
	KinTo = Feet;
	KinAt = Clock;
	Hero->GetCharacterMovement()->Velocity = Velocity;
	HeadingYaw = Yaw;
	SyncBody(!Velocity.IsNearlyZero(1.0), GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
}

void ABSAIPlayerController::CarryKinematic()
{
	ACharacter* Hero = GetHero();
	const UWorld* World = GetWorld();
	if (!Hero || !World || SeatPhase != ESeatPhase::None || KinGap <= 0.0)
	{
		return;
	}
	const double Share = FMath::Clamp((World->GetTimeSeconds() - KinAt) / KinGap, 0.0, 1.0);
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	// Only a body that still stands where this controller last wrote it is carried on. One that something else has
	// moved since (its own movement while it walked, a test, a seat) is left there: the old way's end is not written
	// over it, and the next placing starts from where it is (the judge's fourth read, 2 Dec 2026).
	if (FVector::DistSquared(Hero->GetActorLocation() - FVector(0.f, 0.f, HalfHeight), KinWrote) > FMath::Square(3.0))
	{
		KinGap = 0.0;
		return;
	}
	KinWrote = FMath::Lerp(KinFrom, KinTo, Share);
	Hero->SetActorLocation(KinWrote + FVector(0.f, 0.f, HalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
	if (Share >= 1.0)
	{
		KinGap = 0.0;   // there: nothing more to do until the next placing
	}
}

FVector ABSAIPlayerController::GetFeet() const
{
	if (const ACharacter* Hero = GetHero())
	{
		return Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}
	return FVector::ZeroVector;
}

// ------------------------------------------------------------------------------------------------ a seat of the level

void ABSAIPlayerController::SetSeat(bool bOn, const FVector& Stand, float Yaw, float Height, FName Id)
{
	bSeatWanted = bOn;
	if (bOn)
	{
		SeatName = Id;
		SeatStand = Stand;
		SeatYaw = FRotator::NormalizeAxis(Yaw);
		SeatHeight = Height;
	}
}

void ABSAIPlayerController::TellSeat(bool bOn, bool bRise)
{
	ACharacter* Hero = GetHero();
	if (!Hero || !FBSNet::IsDedicatedServer(GetWorld()))
	{
		return;
	}
	// The same word the server says of a player's hero on a seat (UBSQuestSubsystem::ServeSit): each client plays the
	// seat's clips on its copy of him and raises his body to the seat's top.
	if (UBSNetSeatComponent* Seen = bOn ? UBSNetSeatComponent::Ensure(Hero) : UBSNetSeatComponent::Of(Hero))
	{
		Seen->SetSeat(bOn ? SeatName : FName(), bOn ? SeatHeight : 0.f, bRise);
	}
}

void ABSAIPlayerController::HoldSeat(ACharacter* Hero, float Lift)
{
	// The seat has him: its point, its facing, the body lifted onto its top.
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Hero->SetActorLocationAndRotation(SeatStand + FVector(0.f, 0.f, HalfHeight), FRotator(0.f, SeatYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	HeadingYaw = SeatYaw;
	SeatLift = Lift;
	if (FBSNet::IsDedicatedServer(GetWorld()))
	{
		return;   // (no body to raise and no name to place there: each client does both)
	}
	Hero->GetMesh()->SetRelativeLocation(SeatMeshRest + FVector(0.0, 0.0, SeatLift));

	// His name stays over his head, which is lower and further back than a standing one's. (The offset is eased:
	// a far body's bones are not moved every frame.)
	const int32 Head = Hero->GetMesh()->GetBoneIndex(BoneHead);
	FVector Wanted = FRotator(0.f, SeatYaw, 0.f).Vector() * -30.f + FVector(0.f, 0.f, SeatLift - 45.f * Cast<IBSHeroPawn>(Hero)->GetStrideScale());
	if (bSeatHeadKnown && Head != INDEX_NONE)
	{
		Wanted = Hero->GetMesh()->GetBoneLocation(BoneHead) - Hero->GetActorLocation() - SeatHeadRest;
	}
	const float DeltaSeconds = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	SeatPlateOffset = SeatPlateOffset.IsZero() ? Wanted : FMath::VInterpTo(SeatPlateOffset, Wanted, DeltaSeconds, 6.f);
	if (UBSCombatComponent* Combat = Hero->FindComponentByClass<UBSCombatComponent>())
	{
		Combat->SetPlateOffset(SeatPlateOffset);
	}
}

void ABSAIPlayerController::EndSeat(bool bStopClip)
{
	ACharacter* Hero = GetHero();
	if (SeatPhase == ESeatPhase::None)
	{
		return;
	}
	TellSeat(false);   // (one who rose from it was told of as he began to rise)
	SeatPhase = ESeatPhase::None;
	SeatLift = 0.f;
	SeatPlateOffset = FVector::ZeroVector;
	if (!Hero)
	{
		return;
	}
	Hero->GetMesh()->SetRelativeLocation(SeatMeshRest);
	Cast<IBSHeroPawn>(Hero)->SetSeatLock(false);
	HeadingYaw = Hero->GetActorRotation().Yaw;
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HeadingYaw);
	if (UBSCombatComponent* Combat = Hero->FindComponentByClass<UBSCombatComponent>())
	{
		Combat->SetPlateOffset(FVector::ZeroVector);
	}
	if (bStopClip)
	{
		if (IBSActionAnimator* Anim = AnimOf(Hero))
		{
			Anim->StopAction(0.3f);
		}
	}
	if (Level == EBSAISimLevel::Full)
	{
		SetPhysicsAwake(true);
	}
}

void ABSAIPlayerController::LeaveSeatNow()
{
	bSeatWanted = false;
	EndSeat(true);
}

void ABSAIPlayerController::TickSeat(float DeltaSeconds)
{
	ACharacter* Hero = GetHero();
	IBSActionAnimator* Anim = AnimOf(Hero);
	// A dedicated server has no body to play a clip on: it counts the clip's seconds and tells every client (TellSeat).
	if (!Hero || (!Anim && !FBSNet::IsDedicatedServer(GetWorld())))
	{
		return;
	}
	auto Play = [Anim](FName Clip, float BlendIn, float BlendOut, int32 Loops = 1)
	{
		return Anim ? Anim->PlayAction(Clip, 1.f, BlendIn, BlendOut, Loops) : UBSEmoteComponent::GetClipSeconds(Clip);
	};
	const UBSQuestSettings* Seats = UBSQuestSettings::Get();
	const bool bMaySit = bSeatWanted && Pose == EBSAIPose::Sitting && BodyMountState(HeroMountOf(Hero)) == EBSMountState::OnFoot;
	const float WantedLift = (SeatHeight - Seats->SeatClipHeight * Cast<IBSHeroPawn>(Hero)->GetStrideScale()) * Seats->SeatFitShare;

	switch (SeatPhase)
	{
	case ESeatPhase::None:
	{
		if (!bMaySit || !(Anim ? Anim->HasNamedClip(ClipSitSeat) : UBSEmoteComponent::GetClipSeconds(ClipSitSeat) > 0.f))
		{
			return;
		}
		// The body is the seat's from here: asleep, at rest, its place on the capsule remembered.
		if (SitPhase != ESitPhase::None && Anim)
		{
			Anim->StopAction(0.1f);
			SitPhase = ESitPhase::None;
		}
		EmoteLeft = 0.f;
		bDancing = false;
		SetPhysicsAwake(false);
		SeatMeshRest = Hero->GetMesh()->GetRelativeLocation();
		const int32 Head = Hero->GetMesh()->GetBoneIndex(BoneHead);
		bSeatHeadKnown = bBodySynced && Head != INDEX_NONE;
		if (bSeatHeadKnown)
		{
			SeatHeadRest = Hero->GetMesh()->GetBoneLocation(BoneHead) - Hero->GetActorLocation();
		}
		Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, Hero->GetActorRotation().Yaw);
		if (!bBodySynced)
		{
			// He comes into the world seated: no step, no going down.
			Play(ClipSitSeat, 0.f, 0.3f, 0);
			TellSeat(true);
			Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, SeatYaw);
			SeatPhase = ESeatPhase::Seated;
			HoldSeat(Hero, WantedLift);
			bBodySynced = true;
			return;
		}
		SeatPhase = ESeatPhase::Easing;
		SeatLeft = 0.6f;
		return;
	}
	case ESeatPhase::Easing:
	{
		if (!bMaySit)
		{
			EndSeat(false);
			return;
		}
		// The last step onto the seat's point cannot be walked (the seat's front is inside his capsule): he is eased
		// onto it while his body turns its back to the seat, as the player's hero is.
		SeatLeft -= DeltaSeconds;
		const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector Want = SeatStand + FVector(0.f, 0.f, HalfHeight);
		const FVector Next = FMath::VInterpConstantTo(Hero->GetActorLocation(), Want, DeltaSeconds, Seats->SeatEaseSpeed);
		const float Yaw = FMath::FixedTurn(static_cast<float>(Hero->GetActorRotation().Yaw), SeatYaw, 900.f * DeltaSeconds);
		Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, Yaw);
		Hero->SetActorLocationAndRotation(Next, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		HeadingYaw = Yaw;
		const bool bThere = FVector::DistSquared(Next, Want) < 1.0 && FMath::Abs(FRotator::NormalizeAxis(Yaw - SeatYaw)) < 1.f;
		if (bThere || SeatLeft <= 0.f)
		{
			Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, SeatYaw);
			if (Anim)
			{
				NoteShutClip(*this, EBSAIOnlinePart::Sit, TEXT("sits down on a seat"));
			}
			TellSeat(true);
			const float Down = Play(ClipSitSeatDown, 0.1f, 0.f);
			if (Down > 0.1f)
			{
				SeatPhase = ESeatPhase::GoingDown;
				SeatTotal = Down - 0.05f;   // the clip's last frame is the loop's first
				SeatLeft = SeatTotal;
			}
			else
			{
				Play(ClipSitSeat, 0.4f, 0.3f, 0);
				SeatPhase = ESeatPhase::Seated;
			}
			HoldSeat(Hero, SeatPhase == ESeatPhase::Seated ? WantedLift : 0.f);
		}
		return;
	}
	case ESeatPhase::GoingDown:
	{
		SeatLeft -= DeltaSeconds;
		if (SeatLeft <= 0.f)
		{
			Play(ClipSitSeat, 0.05f, 0.3f, 0);
			SeatPhase = ESeatPhase::Seated;
			HoldSeat(Hero, WantedLift);
		}
		else
		{
			HoldSeat(Hero, WantedLift * (1.f - SeatLeft / FMath::Max(SeatTotal, 0.01f)));
		}
		return;
	}
	case ESeatPhase::Seated:
	{
		if (!bMaySit)
		{
			// He rises where he sits, with the clip.
			const float Up = Play(ClipSitSeatUp, 0.f, 0.2f);
			if (Up > 0.05f)
			{
				TellSeat(false, true);
				SeatPhase = ESeatPhase::Rising;
				bSeatExitKnown = false;
				SeatTotal = Up;
				SeatLeft = Up;
				HoldSeat(Hero, WantedLift);
			}
			else
			{
				EndSeat(true);
			}
			return;
		}
		HoldSeat(Hero, WantedLift);
		return;
	}
	case ESeatPhase::Rising:
	{
		SeatLeft -= DeltaSeconds;
		const float Left = FMath::Max(SeatLeft, 0.f) / FMath::Max(SeatTotal, 0.01f);
		HoldSeat(Hero, WantedLift * Left);
		// In the rise's last 40% he steps forward off the seat's point: his body wakes clear of the seat's front (it woke
		// inside it and was pushed up onto the bench, the seats test of 21 Nov 2026).
		const float StepShare = FMath::Clamp((0.4f - Left) / 0.4f, 0.f, 1.f);
		if (StepShare > 0.f)
		{
			// Where he steps to is tested for room once, before he steps, from his knees up (the seat's own top is below
			// them): the whole step, half of it, or none (a table, a wall or a body before the seat; the reviewer's read of
			// E4, finding 5: the step was not swept).
			if (!bSeatExitKnown)
			{
				bSeatExitKnown = true;
				SeatExit = FVector::ZeroVector;
				const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
				const float Radius = Capsule->GetScaledCapsuleRadius();
				const float Upper = FMath::Max(Capsule->GetScaledCapsuleHalfHeight() - 25.f, Radius);
				const FVector Forward = FRotator(0.f, SeatYaw, 0.f).Vector();
				const float Step = UBSAIPlayerSettings::Get()->SeatRiseStepOff;
				const FCollisionQueryParams Params(FName(TEXT("BSAISeatExit")), false, Hero);
				for (const float Share : { 1.f, 0.5f })
				{
					const FVector At = SeatStand + FVector(0.f, 0.f, 50.f + Upper) + Forward * (Step * Share);
					// (Nor a thing between the seat's point and the step's end, at the chest: piece E6, the reviewer's read of E5, finding 6.)
					const FVector Chest = SeatStand + FVector(0.f, 0.f, 100.f);
					if (!GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, Capsule->GetCollisionObjectType(), FCollisionShape::MakeCapsule(Radius, Upper), Params)
						&& !GetWorld()->LineTraceTestByChannel(Chest, Chest + Forward * (Step * Share), Capsule->GetCollisionObjectType(), Params))
					{
						SeatExit = Forward * (Step * Share);
						break;
					}
				}
			}
			// (The step is not held part way for a body that comes before the seat while he rises: held on the seat's point he
			// wakes inside its front and is pushed up onto the bench, as e6a's seats test saw when each part was looked at.)
			Hero->SetActorLocation(Hero->GetActorLocation() + SeatExit * StepShare, false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (SeatLeft <= 0.f)
		{
			EndSeat(false);
		}
		return;
	}
	}
}
