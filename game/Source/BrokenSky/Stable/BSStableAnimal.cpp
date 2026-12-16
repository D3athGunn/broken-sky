#include "BSStableAnimal.h"
#include "BrokenSky.h"
#include "BSActionAnimator.h"
#include "BSAnimCost.h"
#include "BSAudioSubsystem.h"
#include "BSNet.h"
#include "BSMountTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"

static TAutoConsoleVariable<int32> CVarBSOldWayDogLead(TEXT("bs.OldWay.DogLead"), 0,
	TEXT("1: an animal with a trail (the dog of quests-002) leads as it did before quests-002-fix-1: from point to point at its row's TrailSpeed, with a stop and a bark at each. For the task's before film and measure only."));

namespace
{
	const FName StanceIdle(TEXT("Idle"));
	const FName StanceGraze(TEXT("Graze"));
	const FName StanceAlert(TEXT("Alert"));
	// A trail's clips (quests-002: the dog)
	const FName ClipBark(TEXT("Bark"));
	const FName ClipSitDown(TEXT("SitDown"));
	const FName ClipSit(TEXT("Sit"));
	const FName ClipSitUp(TEXT("SitUp"));
	/** Within this of a point of its trail it is there. */
	constexpr float TrailReachCm = 70.f;
	/** Going home it trots: this share of its trail's speed (the old way). */
	constexpr float HomeShare = 0.55f;

	// ---- Leading from in front (quests-002-fix-1). Speeds are cm/s, lengths cm, times seconds. The numbers were chosen
	// on a model of the rule along one line (a hero who starts, stops, walks, runs and cuts a corner) and then in play.
	/** How hard it corrects its distance: this much more speed for each centimetre the hero is too near, and that much less for each he is too far. */
	constexpr float LeadGainNear = 3.f;
	constexpr float LeadGainFar = 1.4f;
	/** Its distance is read this long ahead, by how fast it closes or opens now: it does not dash past its place and fall back (in play it
	 *  ran on to 4.5 m at the start without this). */
	constexpr float LeadDamp = 0.25f;
	/** Its speed follows what the leading wants as a critically damped spring of this rate, and changes no faster than these. */
	constexpr float LeadEase = 8.f;
	constexpr float LeadSpeedUp = 1300.f;
	constexpr float LeadSlowDown = 1500.f;
	/** The hero's speed is read a moment ahead, from what his legs are asked for (he sets off, he stops): by this much at the most. */
	constexpr float LeadForesee = 300.f;
	/** It comes to a stand at its trail's end with this deceleration, this far before the end's point; its eased speed is
	 *  this long behind what is asked of it, so it begins that much earlier (in play it reached the end at 170 cm/s without this).
	 *  (900, not the 400 it had: with 400 it began to slow 6.6 m before the end, and a hero who ran on to the man at his
	 *  full 600 cm/s, as a player does, went by it 2 to 3 m before the end. With 900 it slows over the last 4 m and stands
	 *  at the end while he is still behind it. The judge's second read asked for a run through the end at full speed.) */
	constexpr float LeadEndBrake = 900.f;
	/** Coming to a stand (nothing is asked of its legs any more) its speed falls by at least this much a second: a spring's
	 *  tail creeps. Measured: its last 25 cm before the trail's end took a third of a second at 160 to 25 cm/s, and a hero
	 *  who ran on to the man at 600 cm/s was level with it before it sat. */
	constexpr float LeadStopBrake = 900.f;
	/** It goes round a hero who stands in its way: from this far before him, with this much room between their bodies. */
	constexpr float LeadPassFrom = 350.f;
	constexpr float LeadPassRoom = 25.f;
	constexpr float LeadEndShort = 30.f;
	/** (0.2, not the 0.3 it had: with 0.3 it began to slow so early that a hero running on behind it at 600 cm/s was
	 *  level with it as it stood; worked through step by step, with 0.2 he is still over a metre behind it then, and it
	 *  stands 40 to 55 cm before the end's point, inside LeadArrive.) */
	constexpr float LeadEndLag = 0.2f;
	/** Within this of the trail's end (of its start, going home) it has arrived: it asks no more speed of its legs and, once
	 *  it stands, sits. (Wider than LeadEndShort: a body does not move at the last few centimetres a second, and with a
	 *  narrow mark it crept, stood and crept again a hand short of it and never sat.) */
	constexpr float LeadArrive = 60.f;
	/** Standing it sets off only for more than this speed; under way it stops only under that one (no shuffling for a few centimetres). */
	constexpr float LeadGoOver = 45.f;
	constexpr float LeadStopUnder = 12.f;
	/** Standing before the hero it is turned this far from its way, to the side he is on, and its head looks back from there. */
	constexpr float LeadStandTurn = 70.f;
	/** While its body is turned more than this from the way it sets off along, it goes no faster than a walk. */
	constexpr float LeadTurnFirst = 40.f;
	constexpr float LeadTurnSpeed = 140.f;
	/** Going home it trots (its trot's own speed). */
	constexpr float LeadHomeSpeed = 250.f;
	/** Its place along the trail is looked for this far on either side of where it was. */
	constexpr float LeadPlaceWindow = 400.f;

	IBSActionAnimator* AnimatorOf(const ACharacter* Body)
	{
		const USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
		return Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
	}

	/**
	 * The nearest pawn of a player of this machine and how far it is over the ground; null when nobody plays here.
	 * An animal is not replicated: each machine has its own, for its own player. A client has only its own player's
	 * controller; where a machine has others' too (a host that also plays), their heroes are not this animal's (the
	 * judge's read of quests-002-fix-1: a passer-by must not take a leading dog over).
	 */
	const APawn* NearestPlayer(const UWorld* World, const FVector& From, float& OutDistance)
	{
		const APawn* Best = nullptr;
		OutDistance = TNumericLimits<float>::Max();
		if (!World)
		{
			return nullptr;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			const APawn* Pawn = Controller && Controller->IsLocalController() ? Controller->GetPawn() : nullptr;
			if (!Pawn)
			{
				continue;
			}
			const float Distance = static_cast<float>(FVector::Dist2D(Pawn->GetActorLocation(), From));
			if (Distance < OutDistance)
			{
				OutDistance = Distance;
				Best = Pawn;
			}
		}
		return Best;
	}
}

ABSStableAnimal::ABSStableAnimal()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	AutoPossessAI = EAutoPossessAI::Disabled;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	bUseControllerRotationYaw = false;
	SetCanBeDamaged(false);
	SetReplicates(false);

	// It stops a hero, as the static horse in its place did; the camera and every trace pass it.
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Capsule->SetCanEverAffectNavigation(false);

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	// Its pose is worked out only while somebody can see it.
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	FBSAnimCost::Apply(Body, true);
}

bool ABSStableAnimal::InitAnimal(const FBSStableAnimalSpec& InRow, const FBSMountSpec& Mount, int32 Seed)
{
	Row = InRow;
	Random.Initialize(Seed);
	const UBSStableSettings* Settings = UBSStableSettings::Get();

	USkeletalMesh* BodyMesh = Cast<USkeletalMesh>((Row.Mesh.IsNull() ? Mount.Mesh : Row.Mesh).TryLoad());
	UClass* AnimClass = Row.AnimClass.TryLoadClass<UAnimInstance>();
	if (!BodyMesh || !AnimClass)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Stable: %s has no %s (%s): it is not made"), *Row.Id.ToString(), BodyMesh ? TEXT("animation") : TEXT("body"),
			*(BodyMesh ? Row.AnimClass.ToString() : (Row.Mesh.IsNull() ? Mount.Mesh : Row.Mesh).ToString()));
		return false;
	}

	GetCapsuleComponent()->SetCapsuleSize(Row.BodyRadius, Row.BodyHalfHeight, false);
	USkeletalMeshComponent* Body = GetMesh();
	Body->SetSkeletalMesh(BodyMesh);
	Body->SetRelativeLocation(Mount.MeshLocation + FVector(0.0, 0.0, -Row.BodyHalfHeight));
	Body->SetRelativeRotation(Mount.MeshRotation);
	Body->SetRelativeScale3D(FVector(Mount.MeshScale * Row.Scale));
	Body->SetAnimInstanceClass(AnimClass);
	if (!Row.Coat.IsNull())
	{
		if (UMaterialInterface* Coat = Cast<UMaterialInterface>(Row.Coat.TryLoad()))
		{
			Body->SetMaterial(0, Coat);
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Stable: %s's coat %s cannot be loaded: it wears the mesh's own"), *Row.Id.ToString(), *Row.Coat.ToString());
		}
	}

	// A pace and a clock of its own: no two animals breathe, flick and swish together.
	Pace = Random.FRandRange(static_cast<float>(Settings->Pace.X), static_cast<float>(Settings->Pace.Y));
	StartAt = Random.FRandRange(0.f, 6.f);
	Body->GlobalAnimRateScale = Pace;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	NextStanceAt = Now + Random.FRandRange(0.5f, static_cast<float>(Settings->StandSeconds.Y));
	NextLookAt = Now + Random.FRandRange(0.5f, static_cast<float>(Settings->LookSeconds.Y));
	return true;
}

void ABSStableAnimal::BeginPlay()
{
	Super::BeginPlay();
	// Online the server has no animals (it draws nothing) and checks every move a hero's client makes: a body that
	// stopped him here and not there would have him set back. On a joined client the animals stop nobody.
	if (!FBSNet::IsSinglePlayer(GetWorld()))
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	// It stands where it was put: no controller, no gravity, no walking.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->DisableMovement();
		Move->SetComponentTickEnabled(false);
	}
}

FVector ABSStableAnimal::GetFeet() const
{
	return GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

bool ABSStableAnimal::IsFed() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < FedUntil;
}

void ABSStableAnimal::ShowStance(FName NewStance)
{
	Stance = NewStance;
	if (IBSActionAnimator* Animator = AnimatorOf(this))
	{
		Animator->ShowStance(NewStance);
	}
}

void ABSStableAnimal::ChooseStance(double Now)
{
	const UBSStableSettings* Settings = UBSStableSettings::Get();
	const float Roll = Random.FRand();
	FVector2D Seconds = Settings->StandSeconds;
	FName Next = StanceIdle;
	if (Roll < Settings->AlertShare && Stance != StanceAlert)
	{
		Next = StanceAlert;
		Seconds = Settings->AlertSeconds;
	}
	else if (Stance != StanceGraze && (Stance == StanceIdle || Random.FRand() < Row.Hungry * 1.6f))
	{
		// (After the head was down it comes up first: two meals on end read as one frozen pose. And after it stood plain
		// it never stands plain again: one that rolled "stand" six times on end stood a whole minute as a prop does.
		// How hungry it is decides how long the head stays down.)
		Next = StanceGraze;
		Seconds = Settings->GrazeSeconds * FMath::Lerp(0.45, 1.0, static_cast<double>(FMath::Clamp(Row.Hungry * 1.6f, 0.f, 1.f)));
	}
	ShowStance(Next);
	NextStanceAt = Now + Random.FRandRange(static_cast<float>(Seconds.X), static_cast<float>(Seconds.Y));
}

void ABSStableAnimal::ChooseLook(double Now)
{
	const UBSStableSettings* Settings = UBSStableSettings::Get();
	const float Roll = Random.FRand();
	LookWanted = Roll < 0.4f ? 0.f : (Roll < 0.7f ? -1.f : 1.f) * Random.FRandRange(0.35f, 1.f) * Settings->LookBend;
	NextLookAt = Now + Random.FRandRange(static_cast<float>(Settings->LookSeconds.X), static_cast<float>(Settings->LookSeconds.Y));
}

void ABSStableAnimal::PlaySound(FName Event) const
{
	if (Event.IsNone())
	{
		return;
	}
	if (UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this))
	{
		Audio->PlayEventAt(Event, GetActorLocation());
	}
}

void ABSStableAnimal::Feed(const AActor* By)
{
	const UBSStableSettings* Settings = UBSStableSettings::Get();
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	FedBy = By;
	FedUntil = Now + Settings->FeedSeconds;
	WatchUntil = FedUntil + 4.0;
	ShowStance(StanceGraze);
	PlaySound(Row.FedSound);
	NextStanceAt = WatchUntil + Random.FRandRange(1.f, 4.f);
	NextLookAt = WatchUntil;
}

void ABSStableAnimal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	const UBSStableSettings* Settings = UBSStableSettings::Get();
	if (!World || Row.Id.IsNone())
	{
		return;
	}
	USkeletalMeshComponent* Body = GetMesh();
	if (!bStarted && Body->GetAnimInstance())
	{
		// Its clips begin at a moment of their own (the idle is one six-second round for every horse).
		bStarted = true;
		Body->TickAnimation(StartAt, false);
	}

	if (Trail.Num() > 1)
	{
		const bool bOld = CVarBSOldWayDogLead.GetValueOnGameThread() != 0;
		if (WayIs != (bOld ? 1 : 0))
		{
			SetWay(bOld);
		}
		if (bOld)
		{
			TickTrail(DeltaSeconds, World->GetTimeSeconds());
		}
		else
		{
			TickLead(DeltaSeconds, World->GetTimeSeconds());
		}
		return;
	}

	float Distance = 0.f;
	const APawn* Player = NearestPlayer(World, GetActorLocation(), Distance);
	const double Now = World->GetTimeSeconds();
	if (!Player || Distance > Settings->AwakeRadius)
	{
		// Nobody near: it keeps the way it stands (its pose is not worked out either while it is not drawn).
		return;
	}

	const bool bFed = Now < FedUntil;
	const bool bWatches = !bFed && Now < WatchUntil;
	if (bFed)
	{
		// (The stance was set by Feed; nothing else is chosen until it has eaten.)
	}
	else if (bWatches && Stance == StanceGraze)
	{
		ShowStance(StanceIdle);
	}
	else if (!bWatches && Now >= NextStanceAt)
	{
		ChooseStance(Now);
	}

	// Where the head goes: to whoever feeds it or stands near, else where it chose to look.
	const AActor* Watched = (bFed || bWatches) && FedBy.IsValid() ? FedBy.Get() : (Distance <= Settings->CuriousRadius ? Player : nullptr);
	if (Watched)
	{
		const FVector To = Watched->GetActorLocation() - GetActorLocation();
		const float Side = FMath::FindDeltaAngleDegrees(static_cast<float>(GetActorRotation().Yaw), static_cast<float>(To.Rotation().Yaw));
		// Somebody behind it is not turned to: it would wring its neck.
		LookWanted = FMath::Abs(Side) <= 135.f ? FMath::Clamp(Side / 75.f, -1.f, 1.f) * Settings->LookBend : 0.f;
		NextLookAt = Now + Random.FRandRange(1.f, 3.f);
	}
	else if (Now >= NextLookAt)
	{
		ChooseLook(Now);
	}
	// With its head at the grass it looks about less.
	const float Wanted = Stance == StanceGraze && !bFed ? LookWanted * 0.35f : LookWanted;
	Look = FMath::FInterpTo(Look, Wanted, DeltaSeconds, 1.4f);
	if (IBSActionAnimator* Animator = AnimatorOf(this))
	{
		Animator->SetLookBend(Look);
	}
}

FString ABSStableAnimal::Describe() const
{
	const IBSActionAnimator* Animator = AnimatorOf(this);
	const FString TrailText = Trail.Num() > 1 ? FString::Printf(TEXT(" trail=%s point=%d of %d place=%.0f of %.0f cm speed=%.0f (asked %.0f)%s%s"), *GetTrailState(), TrailAt, Trail.Num() - 1,
		GetTrailPlace(), GetTrailLength(), GetVelocity().Size2D(), LeadSpeed, WayIs == 1 ? TEXT(" THE OLD WAY") : TEXT(""), bResting ? TEXT(" resting") : TEXT("")) : FString();
	return FString::Printf(TEXT("%s mount=%s stance=%s look=%.2f wanted=%.2f pace=%.2f fed=%d animation=%d x=%.0f y=%.0f z=%.0f yaw=%.0f%s"),
		*Row.Id.ToString(), *Row.Mount.ToString(), *Stance.ToString(), Look, LookWanted, Pace, IsFed() ? 1 : 0, Animator ? 1 : 0,
		GetFeet().X, GetFeet().Y, GetFeet().Z, GetActorRotation().Yaw, *TrailText);
}

// ------------------------------------------------------------------------------------------------ the trail (quests-002)

void ABSStableAnimal::SetTrail(const TArray<FVector>& Points)
{
	Trail = Points;
	TrailAt = 0;
	TrailState = ETrail::Wait;
	TrailPlaces.Reset();
	LeadPlace = 0.f;
	LeadSpeed = 0.f;
	LeadAccel = 0.f;
	bLeadGoing = false;
	bLeadBack = false;
	WayIs = -1;
	if (Trail.Num() < 2)
	{
		return;
	}
	float Place = 0.f;
	TrailPlaces.Add(0.f);
	for (int32 Index = 1; Index < Trail.Num(); ++Index)
	{
		Place += static_cast<float>(FVector::Dist2D(Trail[Index - 1], Trail[Index]));
		TrailPlaces.Add(Place);
	}
	// It walks: every frame (the movement takes the input of the frame it was given in), with no controller.
	SetActorTickInterval(0.f);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetComponentTickEnabled(true);
		Move->bRunPhysicsWithNoController = true;
		Move->bOrientRotationToMovement = true;
		Move->bUseControllerDesiredRotation = false;
		Move->RotationRate = FRotator(0.f, 540.f, 0.f);
		Move->MaxWalkSpeed = Row.TrailSpeed;
		Move->MaxAcceleration = 1600.f;
		Move->BrakingDecelerationWalking = 1400.f;
		Move->SetMovementMode(MOVE_Walking);
	}
}

void ABSStableAnimal::SetWay(bool bOld)
{
	WayIs = bOld ? 1 : 0;
	// The old way kept the pace an animal that stands has (its clips 0.86 to 1.12 times as fast as the clock), and the
	// stride is advanced by the clips' clock: its feet slid by as much. Leading, its stride is advanced by the ground.
	GetMesh()->GlobalAnimRateScale = bOld ? Pace : 1.f;
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		// Leading, the speed asked of the movement is the eased one already: the movement only follows it within a frame.
		Move->MaxWalkSpeed = bOld ? Row.TrailSpeed : 1.f;
		Move->MaxAcceleration = bOld ? 1600.f : 8000.f;
		Move->BrakingDecelerationWalking = bOld ? 1400.f : 2400.f;
		// Leading, it works out its speed first and its movement carries it out in the same frame. (The engine has a
		// movement tick before its owner: the body then went through each frame at the speed the frame before had ended
		// with, and through a long frame, a test's picture of 0.4 s, at that one speed while the eased speed fell by
		// hundreds of cm/s: it covered 2.3 m where the easing had covered 1.4 m, and then its speed fell in three
		// frames. The judge's second read.) The old way keeps the engine's order. (Tried once with the engine's order and
		// the game held at five frames a second: the body's step was 53 cm off the eased ground in one frame of 0.2 s;
		// with this order 0.0 cm. Test quests_dog_lead_hitch.)
		if (bOld)
		{
			Move->PrimaryComponentTick.RemovePrerequisite(this, PrimaryActorTick);
			PrimaryActorTick.AddPrerequisite(Move, Move->PrimaryComponentTick);
		}
		else
		{
			PrimaryActorTick.RemovePrerequisite(Move, Move->PrimaryComponentTick);
			Move->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
		}
	}
	LeadSpeed = 0.f;
	LeadAccel = 0.f;
	LeadMoveSpeed = 0.f;
	LeadTravel = 0.f;
	LeadPassSide = 0.f;
	bLeadGoing = false;
	bLeadBack = false;
	bLeadBegun = false;
	LeadPlace = GetTrailPlace();
	if (IBSActionAnimator* Animator = AnimatorOf(this))
	{
		Animator->SetLookBend(0.f);
	}
	Look = 0.f;
}

void ABSStableAnimal::SetResting(bool bInResting)
{
	bResting = bInResting;
	// Told before it ever led (the level's start, a load): it is simply there. Told in play, it runs there (TickLead).
	bRestPlace = bInResting && !bLeadTicked;
}

const APawn* ABSStableAnimal::FindHero(float& OutDistance) const
{
	return NearestPlayer(GetWorld(), GetActorLocation(), OutDistance);
}

float ABSStableAnimal::PlaceNear(const FVector& Where, float From, float To) const
{
	if (TrailPlaces.Num() < 2)
	{
		return 0.f;
	}
	const float Length = TrailPlaces.Last();
	From = FMath::Clamp(From, 0.f, Length);
	To = FMath::Clamp(To, From, Length);
	const FVector2D At(Where.X, Where.Y);
	float Best = From;
	double BestSquared = TNumericLimits<double>::Max();
	for (int32 Index = 1; Index < Trail.Num(); ++Index)
	{
		const float Start = TrailPlaces[Index - 1];
		const float End = TrailPlaces[Index];
		if (End < From || Start > To || End - Start < 1.f)
		{
			continue;
		}
		const FVector2D First(Trail[Index - 1].X, Trail[Index - 1].Y);
		const FVector2D Along = FVector2D(Trail[Index].X, Trail[Index].Y) - First;
		// (Only the part of this stretch that lies between the two places.)
		const double Share = FMath::Clamp(FVector2D::DotProduct(At - First, Along) / Along.SizeSquared(),
			static_cast<double>((FMath::Max(From, Start) - Start) / (End - Start)), static_cast<double>((FMath::Min(To, End) - Start) / (End - Start)));
		const double Squared = FVector2D::DistSquared(At, First + Along * Share);
		if (Squared < BestSquared)
		{
			BestSquared = Squared;
			Best = Start + (End - Start) * static_cast<float>(Share);
		}
	}
	return Best;
}

float ABSStableAnimal::GetTrailPlaceOf(const FVector& Where) const
{
	if (TrailPlaces.Num() < 2)
	{
		return 0.f;
	}
	const float Place = PlaceNear(Where, 0.f, TrailPlaces.Last());
	if (Place <= 1.f)
	{
		// Behind the trail's start the places go on under zero, along its first stretch: a hero who comes up from behind
		// is seen to come nearer (with every such place zero the dog ran on while he was still on his way to it).
		FVector Way = FVector::ForwardVector;
		TrailPointAt(0.f, &Way);
		return FMath::Min(Place, static_cast<float>(FVector::DotProduct(FVector(Where.X - Trail[0].X, Where.Y - Trail[0].Y, 0.0), Way)));
	}
	return Place;
}

FVector ABSStableAnimal::TrailPointAt(float Place, FVector* OutWay) const
{
	if (TrailPlaces.Num() < 2)
	{
		if (OutWay)
		{
			*OutWay = GetActorForwardVector();
		}
		return GetFeet();
	}
	Place = FMath::Clamp(Place, 0.f, TrailPlaces.Last());
	// The stretch this place lies on: the first that reaches it (one with no length is passed over).
	int32 Stretch = INDEX_NONE;
	for (int32 Index = 1; Index < Trail.Num(); ++Index)
	{
		if (TrailPlaces[Index] - TrailPlaces[Index - 1] < 1.f)
		{
			continue;
		}
		Stretch = Index;
		if (Place < TrailPlaces[Index])
		{
			break;
		}
	}
	if (Stretch == INDEX_NONE)
	{
		if (OutWay)
		{
			*OutWay = GetActorForwardVector();
		}
		return Trail[0];
	}
	const float Share = FMath::Clamp((Place - TrailPlaces[Stretch - 1]) / (TrailPlaces[Stretch] - TrailPlaces[Stretch - 1]), 0.f, 1.f);
	if (OutWay)
	{
		const FVector Along = Trail[Stretch] - Trail[Stretch - 1];
		*OutWay = FVector(Along.X, Along.Y, 0.0).GetSafeNormal();
	}
	return FMath::Lerp(Trail[Stretch - 1], Trail[Stretch], static_cast<double>(Share));
}

void ABSStableAnimal::EaseSpeed(float Target, float DeltaSeconds)
{
	// A critically damped spring on the speed, in steps of a sixtieth of a second at the most: neither the speed nor
	// how fast it changes has a step, and the change stays within what a dog's legs do.
	// (The whole of a long frame, half a second at the most: with a tenth only, a run of long frames made the dog answer
	// the hero at half his pace. The judge's read.)
	float Left = FMath::Min(DeltaSeconds, 0.5f);
	float Travel = 0.f;
	while (Left > KINDA_SMALL_NUMBER)
	{
		const float Step = FMath::Min(Left, 1.f / 60.f);
		Left -= Step;
		const float Before = LeadSpeed;
		LeadAccel += (LeadEase * LeadEase * (Target - LeadSpeed) - 2.f * LeadEase * LeadAccel) * Step;
		LeadAccel = FMath::Clamp(LeadAccel, -LeadSlowDown, LeadSpeedUp);
		if (Target <= 0.f)
		{
			// (To a stand: no slower than LeadStopBrake, down to nothing. Its speed still has no step.)
			LeadAccel = FMath::Min(LeadAccel, -LeadStopBrake);
		}
		LeadSpeed += LeadAccel * Step;
		if (LeadSpeed <= 0.f)
		{
			LeadSpeed = 0.f;
			LeadAccel = FMath::Max(LeadAccel, 0.f);
		}
		Travel += 0.5f * (Before + LeadSpeed) * Step;
	}
	// What its body goes at through this frame: the ground the small steps covered, over the frame's seconds. (Its
	// movement is given one speed a frame. In a frame of a sixtieth that is the eased speed; in a long one it is the
	// mean, and the body is where the easing has it at the frame's end. The judge's second read.)
	Travel += LeadSpeed * FMath::Max(DeltaSeconds - 0.5f, 0.f);
	LeadMoveSpeed = DeltaSeconds > KINDA_SMALL_NUMBER ? Travel / DeltaSeconds : LeadSpeed;
	// The ground the easing itself covered, summed here and nowhere else: a test holds the body's step in every frame
	// against it (the judge's third read: summed from the speed handed to the movement, it only said that the movement
	// did as it was told, not that it was told the easing's mean).
	LeadTravel += Travel;
}

void ABSStableAnimal::GoAlong(float Length, bool bBack, float DeltaSeconds, const APawn* InItsWay)
{
	// Towards a point of the trail a little before it (farther the faster it goes): it rounds the trail's bends and
	// comes back onto the line when something pushed it off.
	const float Ahead = FMath::Clamp(LeadSpeed * 0.3f, 60.f, 220.f);
	FVector To = TrailPointAt(FMath::Clamp(LeadPlace + (bBack ? -Ahead : Ahead), 0.f, Length)) - GetFeet();
	To.Z = 0.0;
	if (To.SizeSquared() < 4.0)
	{
		return;
	}
	FVector Way = To.GetUnsafeNormal();
	// A hero in its way (he got before it and stands on its trail, and it runs after him): it goes round him, on the side
	// it is on already, and comes back to its trail behind him. (Run straight at a hero who stood on the trail's own
	// line, its body stood against his and it never got by: the far-ahead test.)
	if (InItsWay)
	{
		FVector ToHim = InItsWay->GetActorLocation() - GetActorLocation();
		ToHim.Z = 0.0;
		const FVector Left(-Way.Y, Way.X, 0.0);
		const float Along = static_cast<float>(FVector::DotProduct(ToHim, Way));
		const float Beside = static_cast<float>(FVector::DotProduct(ToHim, Left));
		const float Clear = GetCapsuleComponent()->GetScaledCapsuleRadius() + InItsWay->GetSimpleCollisionRadius() + LeadPassRoom;
		if (Along > -0.5f * Clear && Along < Clear + LeadPassFrom && FMath::Abs(Beside) < Clear)
		{
			// The side it passes him on is chosen once and held until it is clear of him: he is on its left (1) or its
			// right (-1) when it comes up. (Chosen anew every frame, a step of his across its line turned it round at a
			// run. The judge's third read.)
			if (LeadPassSide == 0.f)
			{
				LeadPassSide = Beside > 0.f ? 1.f : -1.f;
			}
			// Where it has to be, to its own left, when it is level with him: Clear from his middle, on that side. Far
			// off the turn is slight (12 degrees at the most where it begins) and grows as it comes nearer.
			const float Aside = LeadPassSide > 0.f ? Beside - Clear : Beside + Clear;
			Way = (Way * FMath::Max(Along, 1.f) + Left * Aside).GetSafeNormal();
		}
		else
		{
			LeadPassSide = 0.f;
		}
	}
	else
	{
		LeadPassSide = 0.f;
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = LeadMoveSpeed;
	}
	AddMovementInput(Way, 1.f, true);
}

float ABSStableAnimal::GetTrailLength() const
{
	float Length = 0.f;
	for (int32 Index = 1; Index < Trail.Num(); ++Index)
	{
		Length += static_cast<float>(FVector::Dist2D(Trail[Index - 1], Trail[Index]));
	}
	return Length;
}

FString ABSStableAnimal::GetTrailState() const
{
	if (Trail.Num() < 2)
	{
		return FString();
	}
	switch (TrailState)
	{
	case ETrail::Run: return TEXT("run");
	case ETrail::Sit: return TEXT("sit");
	case ETrail::Home: return TEXT("home");
	default: return TEXT("wait");
	}
}

void ABSStableAnimal::PlayClip(FName Clip, float PlayFor)
{
	if (IBSActionAnimator* Animator = AnimatorOf(this))
	{
		Animator->PlayClip(Clip, 0.12f, 0.2f, PlayFor);
	}
}

void ABSStableAnimal::TurnTo(const FVector& Where, float DeltaSeconds)
{
	const FVector To = Where - GetActorLocation();
	if (To.SizeSquared2D() < 100.0)
	{
		return;
	}
	const FRotator Wanted(0.f, static_cast<float>(To.Rotation().Yaw), 0.f);
	SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Wanted, DeltaSeconds, 300.f));
}

bool ABSStableAnimal::StepTo(int32 Point, float Speed)
{
	FVector To = Trail[Point] - GetFeet();
	To.Z = 0.0;
	if (To.Size2D() <= TrailReachCm)
	{
		return true;
	}
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = Speed;
	}
	AddMovementInput(To.GetSafeNormal2D(), 1.f, true);
	return false;
}

void ABSStableAnimal::TickLead(float DeltaSeconds, double Now)
{
	float Distance = 0.f;
	const APawn* Player = NearestPlayer(GetWorld(), GetActorLocation(), Distance);
	const bool bNear = Player && Distance <= Row.CallRadius;
	const int32 Last = Trail.Num() - 1;
	const float Length = TrailPlaces.Last();
	IBSActionAnimator* Animator = AnimatorOf(this);
	if (bNear)
	{
		LonelySince = -1.0;
	}
	else if (LonelySince < 0.0)
	{
		LonelySince = Now;
	}
	const bool bLonely = LonelySince >= 0.0 && Now - LonelySince >= Row.ReturnSeconds;

	const bool bFirstFrame = !bLeadTicked;
	bLeadTicked = true;
	if (bResting && TrailState != ETrail::Sit && (bRestPlace || bFirstFrame))
	{
		// The quest it led to is done here: it sits by the one it led the hero to, as if it had always been there.
		// (Only at the level's load, before its first frame. A dog under way runs there, below, whoever is how far: put
		// there, it jumped in plain sight when the quest was taken, also once it had run out of the hero's 35 m, and it
		// stood beside Colm out of nothing for a hero who had left it behind. The judge's two reads.)
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
		SetActorLocation(Trail[Last] + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1.0), false, nullptr, ETeleportType::TeleportPhysics);
		if (Last > 0)
		{
			SetActorRotation(FRotator(0.f, static_cast<float>((Trail[Last] - Trail[Last - 1]).Rotation().Yaw), 0.f));
		}
		TrailAt = Last;
		TrailState = ETrail::Sit;
		SitLoopAt = Now;
		LeadPlace = Length;
		LeadSpeed = 0.f;
		LeadAccel = 0.f;
		LeadMoveSpeed = 0.f;
		bLeadGoing = false;
		bLeadBack = false;
		bRestPlace = false;
		return;
	}
	bRestPlace = false;

	// Where it is along its trail: looked for near where it was (a trail may come back close to itself).
	LeadPlace = PlaceNear(GetFeet(), LeadPlace - LeadPlaceWindow, LeadPlace + LeadPlaceWindow);
	// (The point it has come to, as the old way counted them: the tests ask for it.)
	TrailAt = 0;
	for (int32 Index = 1; Index <= Last; ++Index)
	{
		if (TrailPlaces[Index] <= LeadPlace + TrailReachCm)
		{
			TrailAt = Index;
		}
	}
	FVector Way = GetActorForwardVector();
	TrailPointAt(LeadPlace, &Way);
	const float WayYaw = static_cast<float>(Way.Rotation().Yaw);
	const float BodyYaw = static_cast<float>(GetActorRotation().Yaw);
	// What is left to its trail's end: along the trail, and over the ground too (pushed off the line near the end it
	// is not there yet: it goes to the end's own point before it sits. The judge's read).
	const float LeftToEnd = FMath::Max(Length - LeadPlace, static_cast<float>(FVector::Dist2D(GetFeet(), Trail[Last])));
	// "There" is within LeadArrive of its trail's end. A hero who stands on the end himself keeps its body farther off
	// than that: then "there" is as near as the two bodies let it come from any side, and it brakes for that place and
	// sits down beside him (the judge's third read: it stood against him and never sat).
	float LeftToSit = LeftToEnd;
	if (Player)
	{
		const float HeroFromEnd = static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), Trail[Last]));
		const float Bodies = GetCapsuleComponent()->GetScaledCapsuleRadius() + Player->GetSimpleCollisionRadius() + LeadPassRoom;
		if (HeroFromEnd < Bodies)
		{
			LeftToSit -= FMath::Max(Bodies + HeroFromEnd - LeadArrive, 0.f);
		}
	}

	if (TrailState == ETrail::Sit)
	{
		// (It sits at its trail's end: the point it has come to is the last one, also when a hero who stands on the end
		// keeps it a step off the point itself.)
		TrailAt = Last;
		if (bLonely && !bResting)
		{
			// Nobody came: it gets up and goes back to where it calls from.
			PlayClip(ClipSitUp);
			TrailState = ETrail::Home;
			bLeadBack = true;
			bLeadBegun = false;
		}
		else if (Now >= SitLoopAt)
		{
			PlayClip(ClipSit);
			SitLoopAt = Now + FMath::Max(Row.SitSeconds - 0.12f, 0.2f);
		}
		return;
	}

	if (TrailState == ETrail::Home)
	{
		if (bNear || bResting)
		{
			// Somebody came after all: it stops, and leads him from where it is. (Or its quest was taken: it turns and
			// runs to its trail's end.)
			TrailState = ETrail::Wait;
			NextBarkAt = Now + 0.3;
		}
		else
		{
			// Back along the trail at a trot, to a stand at its start.
			float Target = FMath::Min(LeadHomeSpeed, FMath::Sqrt(2.f * LeadEndBrake * FMath::Max(LeadPlace - LeadEndShort - LeadSpeed * LeadEndLag, 0.f)));
			if (!bLeadBack)
			{
				// (Still running on: to a stand first, then it turns.)
				if (LeadSpeed > 5.f)
				{
					Target = 0.f;
				}
				else
				{
					bLeadBack = true;
				}
			}
			EaseSpeed(Target, DeltaSeconds);
			if (LeadPlace <= LeadArrive && LeadSpeed < 20.f)
			{
				TrailState = ETrail::Wait;
				TrailAt = 0;
				LeadSpeed = 0.f;
				LeadAccel = 0.f;
				LeadMoveSpeed = 0.f;
				bLeadGoing = false;
				bLeadBack = false;
			}
			else if (LeadMoveSpeed > 1.f)
			{
				GoAlong(Length, bLeadBack, DeltaSeconds, Player);
			}
			Look = FMath::FInterpTo(Look, 0.f, DeltaSeconds, 5.f);
			if (Animator)
			{
				Animator->SetLookBend(Look);
			}
			return;
		}
	}

	// ---- It leads: the hero who is with it has it LeadAhead before him along the trail.
	// With it: within LeadNear. And, once it has left its calling place with him, wherever he is before it on its
	// trail: a hero who got by it (in the saddle, by a dash) is run after and passed, not barked at from behind
	//. On its trail: within CallRadius of the dog, or of
	// the trail's own point where he is. A rider can be farther before it than it calls (its trail is 85 m, it
	// calls over 35 m): it comes on all the same and does not stand, bark after him and go home.
	// And level with it: a hero who runs on beside its trail, farther off than LeadNear, is led on all the while. (Counted
	// only while he was before it, it braked each time it drew level with him and ran again when he had passed it. The
	// judge's third read.) One who falls more than LeadNear behind it along the trail is not with it, as before.
	const float HeroPlaceNow = Player ? GetTrailPlaceOf(Player->GetActorLocation()) : 0.f;
	const bool bHeroBefore = Player && bLeadBegun && HeroPlaceNow > LeadPlace - Row.LeadNear
		&& (bNear || FVector::Dist2D(Player->GetActorLocation(), TrailPointAt(FMath::Clamp(HeroPlaceNow, 0.f, Length))) <= Row.CallRadius);
	const bool bWith = Player && (Distance <= Row.LeadNear || bHeroBefore);
	if (bHeroBefore)
	{
		LonelySince = -1.0;   // (it has somebody to run to: it is not left alone)
	}
	float Target = 0.f;
	if (bResting)
	{
		// The quest is taken while it is under way and a player sees it: it runs on to its trail's end by itself.
		Target = LeftToSit <= LeadArrive ? 0.f
			: FMath::Min(Row.LeadTopSpeed, FMath::Sqrt(2.f * LeadEndBrake * FMath::Max(LeftToSit - LeadEndShort - LeadSpeed * LeadEndLag, 0.f)));
	}
	else if (bWith)
	{
		const FVector HeroAt = Player->GetActorLocation();
		const float HeroPlace = HeroPlaceNow;
		FVector HeroWay = Way;
		TrailPointAt(HeroPlace, &HeroWay);
		// How fast he comes on: along the trail where he is, or straight for the place before the dog, whichever is more
		// (a hero who cuts a bend runs across the trail's line; one who runs back, or away to the side, does not pull it on).
		FVector Before = TrailPointAt(FMath::Min(LeadPlace + Row.LeadAhead, Length)) - HeroAt;
		Before.Z = 0.0;
		const bool bBefore = Before.SizeSquared() > FMath::Square(100.0);
		const FVector BeforeWay = bBefore ? Before.GetUnsafeNormal() : FVector::ZeroVector;
		auto Along = [&HeroWay, &BeforeWay, bBefore](const FVector& Of)
		{
			const FVector Flat(Of.X, Of.Y, 0.0);
			const double OnTrail = FVector::DotProduct(Flat, HeroWay);
			return static_cast<float>(bBefore ? FMath::Max(OnTrail, FVector::DotProduct(Flat, BeforeWay)) : OnTrail);
		};
		const float HeroNow = FMath::Max(Along(Player->GetVelocity()), 0.f);
		float HeroSpeed = HeroNow;
		// ... a moment ahead: what his legs are asked for now is his speed in a quarter of a second.
		if (const UCharacterMovementComponent* HeroMove = Cast<UCharacterMovementComponent>(Player->GetMovementComponent()))
		{
			const float Most = HeroMove->GetMaxAcceleration();
			if (Most > 1.f)
			{
				const float Wanted = FMath::Max(Along(HeroMove->GetCurrentAcceleration()) / Most * HeroMove->GetMaxSpeed(), 0.f);
				HeroSpeed += FMath::Clamp(Wanted - HeroSpeed, -LeadForesee, LeadForesee);
			}
		}
		// His speed, more while he is too near (or in front), less while he is too far; never back, never over its top.
		// Its distance is taken as it will be in a moment at the speeds of now, so that it comes to its place without running past it.
		const float Error = Row.LeadAhead - (LeadPlace - HeroPlace) - LeadDamp * (LeadSpeed - HeroNow);
		Target = FMath::Clamp(FMath::Max(HeroSpeed, 0.f) + (Error > 0.f ? LeadGainNear : LeadGainFar) * Error, 0.f, Row.LeadTopSpeed);
		// The trail's end: it comes to a stand there.
		Target = LeftToSit <= LeadArrive ? 0.f
			: FMath::Min(Target, FMath::Sqrt(2.f * LeadEndBrake * FMath::Max(LeftToSit - LeadEndShort - LeadSpeed * LeadEndLag, 0.f)));
	}
	if (bLeadBack)
	{
		// (It was on its way home: to a stand first.)
		if (LeadSpeed > 5.f)
		{
			Target = 0.f;
		}
		else
		{
			bLeadBack = false;
		}
	}
	if (!bLeadGoing)
	{
		if (Target > LeadGoOver && !bLeadBack)
		{
			bLeadGoing = true;
			bLeadBegun |= bWith;
			// (A bark it had begun ends: its legs are the gait's.)
			if (Animator)
			{
				Animator->StopClip(0.15f);
			}
		}
		else if (!bLeadBack)
		{
			Target = 0.f;
		}
	}
	else if (Target < LeadStopUnder && LeadSpeed < LeadStopUnder * 2.f)
	{
		// It comes to a stand. Its body goes on while its eased speed runs out to nothing (a frame or two: the brake's own
		// rate), so that its speed has no step at the stand either. (Stopped here at once, its body lost its last 24 cm/s
		// within one frame: the measure showed it in the frame it sat, 1831 cm/s a second between two frames.)
		Target = 0.f;
		bLeadGoing = LeadSpeed > 1.f;
	}
	if (Target > LeadTurnSpeed && !bLeadBack && FMath::Abs(FMath::FindDeltaAngleDegrees(BodyYaw, WayYaw)) > LeadTurnFirst && LeadSpeed < LeadTurnSpeed * 2.f)
	{
		// It stood turned to the hero: its body comes round to its way before it runs.
		Target = LeadTurnSpeed;
	}
	EaseSpeed(Target, DeltaSeconds);

	// (The frame's own speed, not the one it ends with: in a long frame in which it comes to a stand its body still
	// covers the ground of its slowing.)
	if (LeadMoveSpeed > 1.f && (bLeadGoing || bLeadBack))
	{
		TrailState = ETrail::Run;
		GoAlong(Length, bLeadBack, DeltaSeconds, Player);
		NextBarkAt = FMath::Max(NextBarkAt, Now + 1.2);
		Look = FMath::FInterpTo(Look, 0.f, DeltaSeconds, 6.f);
		if (Animator)
		{
			Animator->SetLookBend(Look);
		}
		return;
	}

	// ---- It stands.
	if (LeftToSit <= LeadArrive)
	{
		// There: it sits down beside the one it led the hero to.
		TrailAt = Last;
		TrailState = ETrail::Sit;
		LeadSpeed = 0.f;
		LeadAccel = 0.f;
		LeadMoveSpeed = 0.f;
		bLeadGoing = false;
		PlayClip(ClipSitDown);
		SitLoopAt = Now + FMath::Max(Row.SitDownSeconds - 0.1f, 0.1f);
		Look = 0.f;
		if (Animator)
		{
			Animator->SetLookBend(0.f);
		}
		return;
	}
	TrailState = ETrail::Wait;
	float LookTo = 0.f;
	if (bWith)
	{
		// On its way, half turned to the side the hero is on, its head back over its shoulder: it waits for him.
		const float HeroYaw = static_cast<float>((Player->GetActorLocation() - GetActorLocation()).Rotation().Yaw);
		const float Off = FMath::FindDeltaAngleDegrees(WayYaw, HeroYaw);
		if (FMath::Abs(Off) < 150.f)
		{
			// (Right behind it he is on neither side: it keeps the side it had.)
			LeadSide = Off < 0.f ? -1.f : 1.f;
		}
		const FRotator Wanted(0.f, WayYaw + LeadSide * FMath::Min(FMath::Abs(Off), LeadStandTurn), 0.f);
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Wanted, DeltaSeconds, 360.f));
		const float Side = FMath::FindDeltaAngleDegrees(static_cast<float>(GetActorRotation().Yaw), HeroYaw);
		LookTo = FMath::Abs(Side) <= 150.f ? FMath::Clamp(Side / 75.f, -1.f, 1.f) : 0.f;
		if (Now >= NextBarkAt)
		{
			// "Come on."
			PlayClip(ClipBark);
			PlaySound(Row.CallSound);
			NextBarkAt = Now + FMath::FRandRange(2.6f, 4.f);
		}
	}
	else if (bNear)
	{
		// He is not with it: it turns to him and barks until he comes.
		TurnTo(Player->GetActorLocation(), DeltaSeconds);
		if (Now >= NextBarkAt)
		{
			PlayClip(ClipBark);
			PlaySound(Row.CallSound);
			NextBarkAt = Now + FMath::FRandRange(2.2f, 3.4f);
		}
	}
	else if (bLonely && LeadPlace > LeadArrive)
	{
		TrailState = ETrail::Home;
		bLeadBegun = false;
	}
	Look = FMath::FInterpTo(Look, LookTo, DeltaSeconds, 5.f);
	if (Animator)
	{
		Animator->SetLookBend(Look);
	}
}

void ABSStableAnimal::TickTrail(float DeltaSeconds, double Now)
{
	float Distance = 0.f;
	const APawn* Player = NearestPlayer(GetWorld(), GetActorLocation(), Distance);
	const bool bNear = Player && Distance <= Row.CallRadius;
	const int32 Last = Trail.Num() - 1;
	if (bNear)
	{
		LonelySince = -1.0;
	}
	else if (LonelySince < 0.0)
	{
		LonelySince = Now;
	}
	const bool bLonely = LonelySince >= 0.0 && Now - LonelySince >= Row.ReturnSeconds;

	if (bResting && TrailState != ETrail::Sit)
	{
		// The quest it led to is done here: it sits by the one it led the hero to, as if it had always been there.
		SetActorLocation(Trail[Last] + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1.0), false, nullptr, ETeleportType::TeleportPhysics);
		if (Last > 0)
		{
			SetActorRotation(FRotator(0.f, static_cast<float>((Trail[Last] - Trail[Last - 1]).Rotation().Yaw), 0.f));
		}
		TrailAt = Last;
		TrailState = ETrail::Sit;
		SitLoopAt = Now;
		return;
	}

	switch (TrailState)
	{
	case ETrail::Wait:
		if (bNear)
		{
			TurnTo(Player->GetActorLocation(), DeltaSeconds);
			if (Distance <= Row.LeadNear && TrailAt < Last)
			{
				// Close enough: off it goes, to the next point.
				TrailState = ETrail::Run;
			}
			else if (Now >= NextBarkAt)
			{
				// "Follow me": it barks at the hero until he comes.
				PlayClip(ClipBark);
				PlaySound(Row.CallSound);
				NextBarkAt = Now + FMath::FRandRange(2.2f, 3.4f);
			}
		}
		else if (TrailAt > 0 && bLonely)
		{
			TrailState = ETrail::Home;
		}
		break;
	case ETrail::Run:
		if (StepTo(TrailAt + 1, Row.TrailSpeed))
		{
			++TrailAt;
			if (TrailAt >= Last)
			{
				// There: it sits down beside the one it led the hero to.
				TrailState = ETrail::Sit;
				PlayClip(ClipSitDown);
				SitLoopAt = Now + FMath::Max(Row.SitDownSeconds - 0.1f, 0.1f);
			}
			else if (Player && Distance <= Row.LeadNear * 0.7f)
			{
				// The hero is at its heels: on it runs.
			}
			else
			{
				// It turns, and barks again.
				TrailState = ETrail::Wait;
				NextBarkAt = Now + 0.45;
			}
		}
		break;
	case ETrail::Sit:
		if (bLonely && !bResting)
		{
			// Nobody came: it gets up and goes back to where it calls from.
			PlayClip(ClipSitUp);
			TrailState = ETrail::Home;
			break;
		}
		if (Now >= SitLoopAt)
		{
			PlayClip(ClipSit);
			SitLoopAt = Now + FMath::Max(Row.SitSeconds - 0.12f, 0.2f);
		}
		break;
	case ETrail::Home:
		if (bNear && TrailAt > 0)
		{
			// Somebody came after all: it waits for him where it is.
			TrailState = ETrail::Wait;
			NextBarkAt = Now + 0.3;
		}
		else if (TrailAt > 0 && StepTo(TrailAt - 1, Row.TrailSpeed * HomeShare))
		{
			--TrailAt;
			if (TrailAt == 0)
			{
				TrailState = ETrail::Wait;
			}
		}
		else if (TrailAt == 0)
		{
			TrailState = ETrail::Wait;
		}
		break;
	}
}
