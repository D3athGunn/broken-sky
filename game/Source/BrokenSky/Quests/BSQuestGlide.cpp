// The quests' side of gliding (agents/reports/MOVE.md, "For quests and sound"): the glider lent for the trainer's
// lesson and given at its end, the practice glide, the jump from the Leap and the landing at home.
//
// What counts is read from the design's data, by kind:
//   a "glide" objective with a place (First Wind: Fledgling Green) he comes down from the air onto the ground inside the
//                                                                  ring of light its mark draws there (PracticeRingGrace
//                                                                  past its edge): wing open, closed or never opened, from
//                                                                  PracticeLandDrop or higher; walking in does not count
//                                                                  (firstwind-001, 9 Dec 2026)
//   an objective whose object is of the kind "jump" (the Leap)     the wing opens within GlideJumpRadius of its mark
//   a "glide" objective whose object is of the kind "land"         he stands on the ground within GlideLandRadius of
//                                                                  the ring: flown there, or walked the rest
// A quest that unlocks gliding at its end lends the glider from the step that holds its first glide objective.

#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMoveSubsystem.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSText.h"
#include "BSLoadingSubsystem.h"
#include "BSHeroMovementComponent.h"
#include "BSCombatComponent.h"
#include "BSNetRequests.h"
#include "BSNet.h"
#include "BSSwimComponent.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "BSKeyMap.h"

namespace
{
	const FName GlideType(TEXT("glide"));
	const FName GlideKindObject(TEXT("object"));
	const FName GlideKindJump(TEXT("jump"));
	const FName GlideKindLand(TEXT("land"));

	ACharacter* GlideHero(const UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	bool OnTheGround(const ACharacter* Hero)
	{
		const UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
		const UCharacterMovementComponent* Movement = Hero ? Hero->GetCharacterMovement() : nullptr;
		return Hero && !(Glide && Glide->IsGliding()) && !(Movement && Movement->IsFalling());
	}
}

// ------------------------------------------------------------------------------------------------ places

double UBSQuestSubsystem::DistanceToDesign(const FVector2D& DesignPoint, const FVector& LevelPoint) const
{
	const UBSNpcSubsystem* People = GetPeople();
	if (!People)
	{
		return 1.e12;
	}
	// A test level holds the zone squeezed: distances are measured in the design's own centimetres.
	const FVector2D Middle = People->DesignToLevel(DesignPoint);
	const double Scale = FVector2D::Distance(People->DesignToLevel(DesignPoint + FVector2D(1000.0, 0.0)), Middle) / 1000.0;
	return FVector2D::Distance(FVector2D(LevelPoint.X, LevelPoint.Y), Middle) / FMath::Max(Scale, 0.0001);
}

bool UBSQuestSubsystem::InPlace(FName PlaceId, const FVector& LevelPoint, float Slack, double* OutDistance) const
{
	const UBSNpcSubsystem* People = GetPeople();
	const FBSNpcPlace* Place = People ? People->GetData().Places.Find(PlaceId) : nullptr;
	if (!Place)
	{
		return false;
	}
	const double Distance = DistanceToDesign(Place->Pos, LevelPoint);
	if (OutDistance)
	{
		*OutDistance = Distance;
	}
	return Distance <= static_cast<double>(Place->Radius + Slack);
}

bool UBSQuestSubsystem::InPracticeRing(const FBSQuestObjectiveSpec& Objective, const FVector& LevelPoint, double& OutDistance, double& OutReach) const
{
	OutDistance = 1.e12;
	OutReach = 0.0;
	const UBSNpcSubsystem* People = GetPeople();
	if (!People || !Settings)
	{
		return false;
	}
	// The ring of light the player sees: the objective's mark with a middle and a ring (BSQuestThings.cpp,
	// MakeLandingRing), drawn RingRadius out in the level's centimetres, its tube half as thick again.
	for (const FBSQuestMark& Mark : Settings->Marks)
	{
		if (Mark.Object != Objective.TargetId || !Mark.bMiddle || Mark.Ring <= 0 || Mark.RingRadius <= 0.f)
		{
			continue;
		}
		FVector2D At = Mark.At;
		if (!Mark.Place.IsNone())
		{
			const FBSNpcPlace* Place = People->GetData().Places.Find(Mark.Place);
			if (!Place)
			{
				continue;
			}
			At = Place->Pos;
		}
		const FVector2D Middle = People->DesignToLevel(At);
		OutDistance = FVector2D::Distance(FVector2D(LevelPoint.X, LevelPoint.Y), Middle);
		OutReach = Mark.RingRadius + Settings->LandingRing.Tube * 0.5f + Settings->PracticeRingGrace;
		return OutDistance <= OutReach;
	}
	// No ring of light for it: the objective's place, its circle and the same grace.
	const FBSNpcPlace* Place = People->GetData().Places.Find(Objective.Where);
	if (!Place)
	{
		return false;
	}
	OutReach = Place->Radius + Settings->PracticeRingGrace;
	return InPlace(Objective.Where, LevelPoint, Settings->PracticeRingGrace, &OutDistance);
}

bool UBSQuestSubsystem::OnPracticeWall(const FVector& LevelPoint, double* OutDistance, FName* OutPlace) const
{
	if (!Settings)
	{
		return false;
	}
	for (const FName& From : Settings->PracticeFromPlaces)
	{
		double Distance = 0.0;
		if (InPlace(From, LevelPoint, Settings->PracticeFromSlack, &Distance))
		{
			if (OutDistance)
			{
				*OutDistance = Distance;
			}
			if (OutPlace)
			{
				*OutPlace = From;
			}
			return true;
		}
	}
	return false;
}

void UBSQuestSubsystem::FindGlideObjectives(int32 Kind, TArray<TPair<FName, const FBSQuestObjectiveSpec*>>& Out) const
{
	Out.Reset();
	const UBSQuestSession* Session = GetSession();
	if (!Session || !EnsureData())
	{
		return;
	}
	for (const FName& QuestId : Session->AcceptOrder)
	{
		const FBSQuestSpec* Quest = Data.Find(QuestId);
		const FBSQuestProgress* Progress = Session->Progress.Find(QuestId);
		if (!Quest || !Progress)
		{
			continue;
		}
		TArray<const FBSQuestObjectiveSpec*> Open;
		GetOpenObjectives(*Quest, *Progress, Open);
		for (const FBSQuestObjectiveSpec* Objective : Open)
		{
			const FBSQuestObjectSpec* Object = Objective->TargetKind == GlideKindObject ? Data.Objects.Find(Objective->TargetId) : nullptr;
			const bool bJump = Object && Object->Kind == GlideKindJump && Object->Points.Num() > 0;
			const bool bLand = Objective->Type == GlideType && Object && Object->Kind == GlideKindLand && Object->Points.Num() > 0;
			const bool bPractice = Objective->Type == GlideType && !bLand && !bJump && !Objective->Where.IsNone();
			if ((Kind == 0 && bPractice) || (Kind == 1 && bJump) || (Kind == 2 && bLand))
			{
				Out.Emplace(QuestId, Objective);
			}
		}
	}
}

FString UBSQuestSubsystem::ObjectiveText(const FBSQuestObjectiveSpec& Objective, int32 Count) const
{
	// The design: "A player who lands short walks or rides the rest: the objective then reads 'Reach Dawnglade'."
	if (bLandedShort && Objective.Type == GlideType && Count < Objective.Count)
	{
		const FBSQuestObjectSpec* Object = Objective.TargetKind == GlideKindObject ? Data.Objects.Find(Objective.TargetId) : nullptr;
		if (Object && Object->Kind == GlideKindLand)
		{
			return Settings ? Settings->LandedShortText : FString(BSLOC("Reach Dawnglade"));
		}
	}
	return TrackerText(Objective, Count);
}

// ------------------------------------------------------------------------------------------------ the glider, lent and given

int32 UBSQuestSubsystem::GliderDue() const
{
	const UBSQuestSession* Session = GetSession();
	if (!Session || !Settings || !EnsureData())
	{
		return 0;
	}
	if (Session->Unlocks.Contains(Settings->GliderUnlock))
	{
		return 2;
	}
	// Lent: a quest of the log that gives gliding at its end has come to its first glide.
	for (const FName& QuestId : Session->AcceptOrder)
	{
		const FBSQuestSpec* Quest = Data.Find(QuestId);
		const FBSQuestProgress* Progress = Session->Progress.Find(QuestId);
		if (!Quest || !Progress || !Quest->Unlocks.Contains(Settings->GliderUnlock))
		{
			continue;
		}
		for (int32 Step = 0; Step < Quest->Steps.Num(); ++Step)
		{
			if (Quest->Steps[Step].Objectives.ContainsByPredicate([](const FBSQuestObjectiveSpec& Objective) { return Objective.Type == GlideType; }))
			{
				if (Progress->Step >= Step)
				{
					return 1;
				}
				break;
			}
		}
	}
	return 0;
}

void UBSQuestSubsystem::UpdateGlide()
{
	if (!bGlideBound)
	{
		if (UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this))
		{
			bGlideBound = true;
			Move->OnGlideBegan.AddUObject(this, &UBSQuestSubsystem::HandleGlideBegan);
			Move->OnGlideEnded.AddUObject(this, &UBSQuestSubsystem::HandleGlideEnded);
		}
	}
	// The practice landing is watched every frame: where he stands again, not where he is a fifth of a second later.
	if (bPracticeOpen)
	{
		TrackPracticeFall();
	}
	if (Now < NextGlide)
	{
		return;
	}
	NextGlide = Now + 0.2;
	ACharacter* Hero = GlideHero(GetWorld());
	UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
	if (!Glide || !GetSession() || !EnsureData())
	{
		return;
	}
	if (GliderHero.Get() != Hero)
	{
		// Another body (a new level, a hero made anew): what it was told is not known.
		GliderHero = Hero;
		GliderTold = -1;
		bGliderGiven = false;
	}

	// The glider: his when a quest unlocked gliding, lent while the lesson runs, else not the quests' to give.
	const int32 Due = GliderDue();
	if (Due != GliderTold)
	{
		const bool bSilent = GliderTold < 0;
		if (Due > 0 && !Glide->HasGlider())
		{
			Glide->SetHasGlider(true);
			bGliderGiven = true;
		}
		else if (Due == 0 && bGliderGiven && Glide->HasGlider())
		{
			// A lesson given up, or another hero: what the quests gave they take back. A glider he has from elsewhere stays.
			Glide->SetHasGlider(false);
			bGliderGiven = false;
		}
		Note(FString::Printf(TEXT("the glider: %s (the hero %s one%s)"), Due == 2 ? TEXT("his, gliding is unlocked") : (Due == 1 ? TEXT("lent for the lesson") : TEXT("none from the quests")),
			Glide->HasGlider() ? TEXT("has") : TEXT("has not"), bSilent ? TEXT("; set without a word, as the log has it") : TEXT("")));
		if (!bSilent)
		{
			if (Due == 1)
			{
				Post(BSFMT("You are lent a glider for the lesson. In the air, press {Key} to open the wing; {Key} again closes it.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::Jump)));
			}
			else if (Due == 2)
			{
				Post(BSFMT("The glider is yours. Jump from anything high and press {Key} in the air to open the wing.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::Jump)));
			}
			else if (GliderTold == 1)
			{
				Post(BSLOC("You hand the borrowed glider back."));
			}
		}
		GliderTold = Due;
	}

	// Online the server sees his glides and counts them (WatchGlide); his client only lends the glider, above.
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Open;
		FindGlideObjectives(2, Open);
		bLandedShort &= Open.Num() > 0;
		return;
	}

	// The practice landing: watched every frame from now on while its objective is open (TrackPracticeFall).
	{
		TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Practice;
		FindGlideObjectives(0, Practice);
		const bool bOpen = Practice.Num() > 0;
		if (bOpen != bPracticeOpen)
		{
			bPracticeOpen = bOpen;
			bPracticeAirborne = false;
			if (!bOpen)
			{
				bPracticeInAir = false;
			}
			else
			{
				TrackPracticeFall();   // in the air already: from here
			}
		}
	}

	// The landing at home: on the ground near the ring, flown there or walked the rest.
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Landings;
	FindGlideObjectives(2, Landings);
	// A fall into the rift on the way home: the river runs a hundred metres under the Leap and the Landing Green cannot
	// be reached from there. He is set back on the Leap (until 30 Nov 2026 he was told to walk the rest). It holds from
	// the jump on: one who steps off the Leap and never opens the wing is down there before the jump is counted.
	if (bRiftReturning && Now - RiftReturnAsked < 20.0)
	{
		return;   // the screen covers the move (a move that never came is given up after a while)
	}
	bRiftReturning = false;
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Jumps;
	if (Landings.Num() == 0)
	{
		FindGlideObjectives(1, Jumps);
	}
	const UBSMoveSubsystem* Move = (Landings.Num() > 0 || Jumps.Num() > 0) ? UBSMoveSubsystem::Get(this) : nullptr;
	if (Move)
	{
		const bool bDown = OnTheGround(Hero) || Hero->FindComponentByClass<UBSSwimComponent>()->IsSwimming();
		if (bDown && Move->IsInRift(Hero->GetActorLocation(), Settings->RiftFloorReach))
		{
			ReturnToLeap(Hero);
			return;
		}
	}
	if (Landings.Num() == 0)
	{
		bLandedShort = false;
		return;
	}
	if (!OnTheGround(Hero))
	{
		return;
	}
	for (const TPair<FName, const FBSQuestObjectiveSpec*>& Landing : Landings)
	{
		const FBSQuestObjectSpec* Object = Data.Objects.Find(Landing.Value->TargetId);
		const double Distance = Object ? DistanceToDesign(Object->Points[0], Hero->GetActorLocation()) : 1.e12;
		if (Distance <= Settings->GlideLandRadius)
		{
			Note(FString::Printf(TEXT("%s %s: on the ground %.0f m from %s (within %.0f m counts)"), *Landing.Key.ToString(), *Landing.Value->Id.ToString(), Distance / 100.0,
				*Object->Name, Settings->GlideLandRadius / 100.f));
			bLandedShort = false;
			Advance(Landing.Key, Landing.Value->Id, Landing.Value->Count);
		}
		else if (!bLandedShort)
		{
			bLandedShort = true;
			Note(FString::Printf(TEXT("%s %s: on the ground %.0f m from %s: short of it, the rest is walked or ridden"), *Landing.Key.ToString(), *Landing.Value->Id.ToString(),
				Distance / 100.0, *Object->Name));
			Post(BSLOC("The Landing Green is still ahead. Walk or ride the rest of the way to Dawnglade."));
			OnQuestLogChanged.Broadcast();
		}
	}
}

void UBSQuestSubsystem::ReturnToLeap(ACharacter* Hero)
{
	bRiftReturning = true;
	RiftReturnAsked = Now;
	const FVector At = Hero->GetActorLocation();
	Note(FString::Printf(TEXT("the glide home: the hero is down in the rift at x=%.0f y=%.0f z=%.0f: back to the Leap"), At.X, At.Y, At.Z));
	Post(Settings->RiftReturnText);
	Toast(Settings->RiftReturnHead, Settings->RiftReturnLine);
	TWeakObjectPtr<UBSQuestSubsystem> Self(this);
	TWeakObjectPtr<ACharacter> Who(Hero);
	auto Move = [Self, Who]()
	{
		if (UBSQuestSubsystem* Quests = Self.Get())
		{
			Quests->PutOnLeap(Who.Get());
		}
	};
	// The loading screen covers the jump where a person plays; a test has none and is moved at once.
	if (!UBSLoadingSubsystem::CoverThen(this, TEXT("a fall into the rift: back to the Leap"), Move))
	{
		Move();
	}
}

void UBSQuestSubsystem::PutOnLeap(ACharacter* Hero)
{
	bRiftReturning = false;
	bLandedShort = false;
	const UBSNpcSubsystem* People = GetPeople();
	if (!Hero || !People || Hero != GlideHero(GetWorld()))
	{
		return;   // the screen came late: another body is the player's now
	}
	// ...or the glide home was given up meanwhile: nobody is moved for a quest that is not in the log.
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Open;
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Jumps;
	FindGlideObjectives(2, Open);
	FindGlideObjectives(1, Jumps);
	if (Open.Num() == 0 && Jumps.Num() == 0)
	{
		Note(TEXT("the glide home: no longer in the log; the hero stays where he is"));
		return;
	}
	if (UBSGlideComponent* Glide = Hero->FindComponentByClass<UBSGlideComponent>(); Glide && Glide->IsGliding())
	{
		Glide->EndGlide();
	}
	const FVector2D Level = People->DesignToLevel(FVector2D(Settings->RiftReturnPoint.X, Settings->RiftReturnPoint.Y));
	const float Floor = static_cast<float>(Settings->RiftReturnPoint.Z);
	FVector Ground(Level.X, Level.Y, Floor);
	if (!People->FindGroundAt(Level, Ground, &Floor))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: no ground found at the Leap (x=%.0f y=%.0f near z=%.0f): the hero is put at the design's height"), Level.X, Level.Y, Floor);
	}
	UCharacterMovementComponent* Movement = Hero->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Hero->SetActorLocation(Ground + FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Settings->RiftReturnYaw);
	Hero->SetActorRotation(FRotator(0.f, Settings->RiftReturnYaw, 0.f));
	if (AController* Controller = Hero->GetController())
	{
		Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Settings->RiftReturnYaw, 0.f));
	}
	if (Movement->MovementMode != MOVE_Walking)
	{
		Movement->SetMovementMode(MOVE_Falling);   // the few centimetres down onto the stone
	}
	Note(FString::Printf(TEXT("the glide home: the hero stands on the Leap again at x=%.0f y=%.0f z=%.0f"), Ground.X, Ground.Y, Ground.Z));
}

// ------------------------------------------------------------------------------------------------ what the glide tells

void UBSQuestSubsystem::HandleGlideBegan(ACharacter* Hero, const FVector& Location, FName PlaceId)
{
	if (!Hero || Hero != GlideHero(GetWorld()) || !Settings || !Settings->bEnabled || FBSNet::IsJoinedClient(GetWorld()))
	{
		return;
	}
	// The jump from a mark: the wing opened within reach of it.
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Jumps;
	FindGlideObjectives(1, Jumps);
	for (const TPair<FName, const FBSQuestObjectiveSpec*>& Jump : Jumps)
	{
		const FBSQuestObjectSpec* Object = Data.Objects.Find(Jump.Value->TargetId);
		const double Distance = Object ? DistanceToDesign(Object->Points[0], Location) : 1.e12;
		if (Distance <= Settings->GlideJumpRadius)
		{
			Note(FString::Printf(TEXT("%s %s: the wing opened %.1f m from %s (within %.0f m counts)"), *Jump.Key.ToString(), *Jump.Value->Id.ToString(), Distance / 100.0, *Object->Name,
				Settings->GlideJumpRadius / 100.f));
			Advance(Jump.Key, Jump.Value->Id, Jump.Value->Count);
		}
		else
		{
			Note(FString::Printf(TEXT("%s %s: the wing opened %.0f m from %s: too far to count"), *Jump.Key.ToString(), *Jump.Value->Id.ToString(), Distance / 100.0,
				Object ? *Object->Name : TEXT("its mark")));
		}
	}
	// The practice glide: one begun on the wall is told where it came down if that is outside the ring. Where it began
	// does not decide the count: a landing from the air inside the ring counts (TrackPracticeFall).
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Practice;
	FindGlideObjectives(0, Practice);
	if (Practice.Num() > 0 && !bPracticeInAir)
	{
		double Distance = 0.0;
		FName From;
		if (OnPracticeWall(Location, &Distance, &From))
		{
			bPracticeInAir = true;
			Note(FString::Printf(TEXT("the practice glide begins: the wing opened %.1f m from the middle of %s"), Distance / 100.0, *From.ToString()));
		}
		else
		{
			Note(FString::Printf(TEXT("a glide began at %s, not on the wall (a landing from it inside the ring counts all the same)"),
				PlaceId.IsNone() ? TEXT("no place of the design") : *PlaceId.ToString()));
		}
	}
}

void UBSQuestSubsystem::HandleGlideEnded(const FBSGlideReport& Report)
{
	if (!Report.Hero || Report.Hero != GlideHero(GetWorld()) || !Settings || !Settings->bEnabled || FBSNet::IsJoinedClient(GetWorld()))
	{
		return;
	}
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Practice;
	FindGlideObjectives(0, Practice);
	if (Practice.Num() == 0)
	{
		bPracticeInAir = false;
		return;
	}
	// Only told: the landing is counted when he stands on the ground (TrackPracticeFall), whatever ended the glide.
	bPracticeWingLanded = Report.Reason == EBSGlideEnd::Landed;
	const FVector At = Report.EndLocation;
	Note(FString::Printf(TEXT("the practice glide's wing is shut (%s) at x=%.0f y=%.0f z=%.0f after %.1f s and %.1f m of height"), UBSGlideComponent::EndWord(Report.Reason),
		At.X, At.Y, At.Z, Report.Seconds, Report.Drop / 100.f));
}

void UBSQuestSubsystem::TrackPracticeFall()
{
	ACharacter* Hero = GlideHero(GetWorld());
	const UCharacterMovementComponent* Movement = Hero ? Hero->GetCharacterMovement() : nullptr;
	if (!Movement || !Settings)
	{
		bPracticeAirborne = false;
		return;
	}
	if (PracticeHero.Get() != Hero)
	{
		PracticeHero = Hero;   // another body: what the last one did in the air is not his
		PracticeGlide = Hero->FindComponentByClass<UBSGlideComponent>();
		bPracticeAirborne = false;
		bPracticeInAir = false;
	}
	const UBSGlideComponent* Glide = PracticeGlide.Get();
	const FVector At = Hero->GetActorLocation();
	// A move of fifty metres in one frame is no flight (a teleport, a respawn): nothing of the way before it counts.
	const bool bMoved = bPracticeAirborne && FVector::Dist(At, PracticeLast) > 5000.0;
	if (Movement->IsFalling() || (Glide && Glide->IsGliding()))
	{
		if (!bPracticeAirborne || bMoved)
		{
			bPracticeAirborne = true;
			bPracticeWingLanded = false;
			PracticeAirTop = At.Z;
			PracticeTakeOff = At;
			if (bMoved)
			{
				bPracticeInAir = false;
			}
		}
		PracticeAirTop = FMath::Max(PracticeAirTop, At.Z);
		PracticeLast = At;
		return;
	}
	if (!bPracticeAirborne)
	{
		return;   // on the ground and was: walking, standing, swimming
	}
	bPracticeAirborne = false;
	if (bMoved)
	{
		bPracticeInAir = false;
		return;   // put down somewhere else (a teleport, a respawn): no landing
	}
	PracticeCameDown(Hero, At, PracticeAirTop - At.Z, Movement->IsMovingOnGround());
}

void UBSQuestSubsystem::PracticeCameDown(ACharacter* Hero, const FVector& At, double Drop, bool bOnGround)
{
	// Told of a landing outside: a practice glide begun on the wall, or a fall or jump from the wall.
	const bool bFromTheWall = bPracticeInAir || OnPracticeWall(PracticeTakeOff);
	bPracticeInAir = false;
	if (Drop < Settings->PracticeLandDrop)
	{
		return;   // a hop, a step down: he did not come down from the air
	}
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Practice;
	FindGlideObjectives(0, Practice);
	// Nothing in the game hurts a fall today; a hero who dies as he comes down has not landed.
	const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
	const bool bDead = Unit && Unit->IsDead();
	const TCHAR* How = bPracticeWingLanded ? TEXT("with the wing open") : TEXT("with no wing open");
	for (const TPair<FName, const FBSQuestObjectiveSpec*>& One : Practice)
	{
		double Distance = 0.0;
		double Reach = 0.0;
		const bool bInside = InPracticeRing(*One.Value, At, Distance, Reach);
		FVector Middle;
		FString PlaceName = One.Value->Where.ToString();
		if (const UBSNpcSubsystem* People = GetPeople())
		{
			People->GetPlaceLocation(One.Value->Where, Middle, PlaceName);
		}
		const FString Where = FString::Printf(TEXT("%s %s: down %s at x=%.0f y=%.0f z=%.0f from %.1f m up, %.1f m from the middle of the ring in %s (%.1f m counts)"),
			*One.Key.ToString(), *One.Value->Id.ToString(), How, At.X, At.Y, At.Z, Drop / 100.0, Distance / 100.0, *PlaceName, Reach / 100.0);
		if (bInside && bOnGround && !bDead)
		{
			Note(Where + TEXT(": counted"));
			Advance(One.Key, One.Value->Id, One.Value->Count);
		}
		else if (bInside)
		{
			Note(Where + (bDead ? TEXT(": he is dead; not counted") : TEXT(": not on the ground (water); not counted")));
		}
		else
		{
			Note(Where + TEXT(": outside it; not counted"));
			if (bFromTheWall && !bDead)
			{
				Post(BSFMT("You came down outside {Place}. Climb back to the Leap and try again.", { TEXT("Place"), PlaceName }));
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ online: the server's

void UBSQuestSubsystem::WatchPracticeFall(UBSQuestServed& For, ACharacter& Hero, const UCharacterMovementComponent& Movement, const UBSGlideComponent& Glide)
{
	// Online, firstwind-001's practice landing (single player's TrackPracticeFall and PracticeCameDown) for one served
	// hero, every tick: he comes down from the air onto the ground inside the ring of light (InPracticeRing), wing open,
	// closed or never opened, from PracticeLandDrop or higher; walking in does not count, nor a body put down elsewhere.
	FBSQuestKinds& Kinds = For.Kinds;
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Practice;
	FindGlideObjectives(0, Practice);
	if (Practice.Num() == 0)
	{
		Kinds.bPracticeAirborne = false;
		Kinds.PracticeQuest = NAME_None;
		return;
	}
	const FVector At = Hero.GetActorLocation();
	// A move of fifty metres in one tick is no flight (a teleport, a respawn): nothing of the way before it counts.
	const bool bMoved = Kinds.bPracticeAirborne && FVector::Dist(At, Kinds.PracticeLast) > 5000.0;
	if (Movement.IsFalling() || Glide.IsGliding())
	{
		if (!Kinds.bPracticeAirborne || bMoved)
		{
			Kinds.bPracticeAirborne = true;
			Kinds.bPracticeWingLanded = false;
			Kinds.PracticeAirTop = At.Z;
			Kinds.PracticeTakeOff = At;
			if (bMoved)
			{
				Kinds.PracticeQuest = NAME_None;
			}
		}
		Kinds.PracticeAirTop = FMath::Max(Kinds.PracticeAirTop, At.Z);
		Kinds.PracticeLast = At;
		return;
	}
	if (!Kinds.bPracticeAirborne)
	{
		return;   // on the ground and was: walking, standing, swimming
	}
	Kinds.bPracticeAirborne = false;
	const bool bFromTheWall = !Kinds.PracticeQuest.IsNone() || OnPracticeWall(Kinds.PracticeTakeOff);
	Kinds.PracticeQuest = NAME_None;
	const double Drop = Kinds.PracticeAirTop - At.Z;
	if (bMoved)
	{
		return;   // put down somewhere else
	}
	if (Drop < Settings->PracticeLandDrop)
	{
		// A hop, a step down, or a fall too short to count. One of a metre or more that ends on the ground inside the ring is
		// counted for the tests (the judge's second read, 9 Dec: that the server saw it, and did not count it).
		for (const TPair<FName, const FBSQuestObjectiveSpec*>& One : Practice)
		{
			double Distance = 0.0;
			double Reach = 0.0;
			if (Drop >= 100.0 && Movement.IsMovingOnGround() && InPracticeRing(*One.Value, At, Distance, Reach))
			{
				Note(FString::Printf(TEXT("online: %s %s: down inside the ring from %.1f m, under the %.1f m that counts"), *GetNameSafe(&Hero), *One.Key.ToString(), Drop / 100.0, Settings->PracticeLandDrop / 100.0));
				FBSNetRequests::CountFor(TEXT("quest.glide_practice_low"), &Hero);
				break;
			}
		}
		return;
	}
	const bool bOnGround = Movement.IsMovingOnGround();
	const TCHAR* How = Kinds.bPracticeWingLanded ? TEXT("with the wing open") : TEXT("with no wing open");
	for (const TPair<FName, const FBSQuestObjectiveSpec*>& One : Practice)
	{
		double Distance = 0.0;
		double Reach = 0.0;
		const bool bInside = InPracticeRing(*One.Value, At, Distance, Reach);
		const FString Where = FString::Printf(TEXT("online: %s %s %s: down %s at x=%.0f y=%.0f z=%.0f from %.1f m up, %.1f m from the middle of the ring (%.1f m counts)"),
			*GetNameSafe(&Hero), *One.Key.ToString(), *One.Value->Id.ToString(), How, At.X, At.Y, At.Z, Drop / 100.0, Distance / 100.0, Reach / 100.0);
		if (bInside && bOnGround)
		{
			Note(Where + TEXT(": counted"));
			Advance(One.Key, One.Value->Id, One.Value->Count);
			FBSNetRequests::CountFor(TEXT("quest.glide_practice"), &Hero);
		}
		else if (bInside)
		{
			Note(Where + TEXT(": not on the ground (water); not counted"));
			FBSNetRequests::CountFor(TEXT("quest.glide_practice_not"), &Hero);
		}
		else
		{
			Note(Where + TEXT(": outside it; not counted"));
			FBSNetRequests::CountFor(TEXT("quest.glide_practice_not"), &Hero);
			if (bFromTheWall)
			{
				Tell(EBSQuestWord::Said, TEXT("glide.outside"), One.Value->Where);
			}
		}
	}
}

void UBSQuestSubsystem::WatchGlide(UBSQuestServed& For)
{
	// Online (online-a-001): the server counts a served hero's glides from what it sees of him (called with Served set
	// to him): the wing opened and closed as his client told it, with the reason (UBSGlideComponent::SetGlideFromNet),
	// where, and his feet. The rules are single player's above: the jump within GlideJumpRadius of the Leap's mark, the
	// practice landing from the air inside First Wind's ring (WatchPracticeFall, firstwind-001's rule), the landing at
	// home within GlideLandRadius of the ring (flown there or walked the rest), and a hero down in the rift set back on
	// the Leap.
	FBSQuestKinds& Kinds = For.Kinds;
	ACharacter* Hero = IBSHeroPawn::CharacterOf(For.Hero.Get());
	const UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
	const UCharacterMovementComponent* Movement = Hero ? Hero->GetCharacterMovement() : nullptr;
	if (!IsKindOpen(TEXT("glide")) || !Glide || !Movement || !Settings || !Settings->bEnabled || !For.Unit.IsValid() || For.Unit->IsDead())
	{
		Kinds.bWasGliding = false;
		Kinds.PracticeQuest = NAME_None;
		Kinds.bPracticeAirborne = false;   // (a hero who dies as he comes down has not landed)
		return;
	}
	const FVector At = Hero->GetActorLocation();
	const bool bGliding = Glide->IsGliding();
	const bool bStands = !bGliding && Movement->IsMovingOnGround();
	const bool bSwims = Movement->MovementMode == MOVE_Flying;   // (online the swim is the engine's flight)
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Open;
	const bool bBegan = bGliding && !Kinds.bWasGliding;
	if (bBegan)
	{
		Kinds.bWasGliding = true;
		Kinds.GlideFrom = At;
		FindGlideObjectives(1, Open);
		for (const TPair<FName, const FBSQuestObjectiveSpec*>& Jump : Open)
		{
			const FBSQuestObjectSpec* Object = Data.Objects.Find(Jump.Value->TargetId);
			const double Distance = Object && Object->Points.Num() > 0 ? DistanceToDesign(Object->Points[0], At) : 1.e12;
			Note(FString::Printf(TEXT("online: %s %s %s: the wing opened %.1f m from its mark (%s)"), *GetNameSafe(Hero), *Jump.Key.ToString(), *Jump.Value->Id.ToString(), Distance / 100.0,
				Distance <= Settings->GlideJumpRadius ? TEXT("counted") : TEXT("too far to count")));
			if (Distance <= Settings->GlideJumpRadius)
			{
				Advance(Jump.Key, Jump.Value->Id, Jump.Value->Count);
			}
			FBSNetRequests::CountFor(Distance <= Settings->GlideJumpRadius ? TEXT("quest.glide_jump") : TEXT("quest.glide_jump_far"), Hero);
		}
		// The practice glide: one begun on the wall is told where it came down if that is outside the ring. Where it began
		// does not decide the count (WatchPracticeFall).
		FindGlideObjectives(0, Open);
		double Distance = 0.0;
		FName From;
		if (Open.Num() > 0 && Kinds.PracticeQuest.IsNone() && OnPracticeWall(At, &Distance, &From))
		{
			Kinds.PracticeQuest = Open[0].Key;   // (in the air on the practice glide, from the wall)
			Note(FString::Printf(TEXT("online: %s begins the practice glide %.1f m from the middle of %s"), *GetNameSafe(Hero), Distance / 100.0, *From.ToString()));
		}
	}
	else if (!bGliding && Kinds.bWasGliding)
	{
		Kinds.bWasGliding = false;
		Kinds.GlideEndedAt = Now;
		// Only noted: the practice landing is counted when he stands again (WatchPracticeFall), whatever ended the glide.
		Kinds.bPracticeWingLanded = Glide->GetLastReport().Reason == EBSGlideEnd::Landed;
	}
	WatchPracticeFall(For, *Hero, *Movement, *Glide);
	if (bBegan)
	{
		return;
	}
	// Down in the rift on the way home (from the jump on): back on the Leap's stone, set there by the server.
	TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Landings;
	FindGlideObjectives(2, Landings);
	FindGlideObjectives(1, Open);
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	if ((Landings.Num() > 0 || Open.Num() > 0) && Move && (bStands || bSwims) && Now >= Kinds.RiftReturnAt && Move->IsInRift(At, Settings->RiftFloorReach))
	{
		Kinds.RiftReturnAt = Now + 3.0;   // (one move, and the moment it takes to be seen there)
		Kinds.bLandedShort = false;
		const UBSNpcSubsystem* People = GetPeople();
		UBSHeroMovementComponent* Mover = Hero->FindComponentByClass<UBSHeroMovementComponent>();
		if (People && Mover && FBSNet::IsServerCopyOfRemote(Hero))
		{
			const FVector2D Level = People->DesignToLevel(FVector2D(Settings->RiftReturnPoint.X, Settings->RiftReturnPoint.Y));
			const float Floor = static_cast<float>(Settings->RiftReturnPoint.Z);
			FVector Ground(Level.X, Level.Y, Floor);
			People->FindGroundAt(Level, Ground, &Floor);
			Mover->ServerPlace(Ground + FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0), Settings->RiftReturnYaw);
			// (Set down by the server: nothing of the way before it is a fall of his; the judge's first read, 9 Dec.)
			Kinds.bPracticeAirborne = false;
			Kinds.PracticeQuest = NAME_None;
			Note(FString::Printf(TEXT("online: %s is down in the rift at x=%.0f y=%.0f z=%.0f: the server sets him on the Leap again"), *GetNameSafe(Hero), At.X, At.Y, At.Z));
			Tell(EBSQuestWord::Said, TEXT("glide.rift"));
			FBSNetRequests::CountFor(TEXT("quest.glide_rift"), Hero);
		}
		return;
	}
	if (Landings.Num() == 0)
	{
		Kinds.bLandedShort = false;
		return;
	}
	if (!bStands)
	{
		return;
	}
	for (const TPair<FName, const FBSQuestObjectiveSpec*>& Landing : Landings)
	{
		const FBSQuestObjectSpec* Object = Data.Objects.Find(Landing.Value->TargetId);
		const double Distance = Object ? DistanceToDesign(Object->Points[0], At) : 1.e12;
		if (Distance <= Settings->GlideLandRadius)
		{
			Note(FString::Printf(TEXT("online: %s %s %s: on the ground %.0f m from its ring: counted"), *GetNameSafe(Hero), *Landing.Key.ToString(), *Landing.Value->Id.ToString(), Distance / 100.0));
			Kinds.bLandedShort = false;
			Advance(Landing.Key, Landing.Value->Id, Landing.Value->Count);
			FBSNetRequests::CountFor(TEXT("quest.glide_landing"), Hero);
		}
		else if (!Kinds.bLandedShort && Now - Kinds.GlideEndedAt < 2.0)
		{
			// (Said once, as he comes down from a glide short of it; walking there afterwards counts all the same.)
			Kinds.bLandedShort = true;
			Tell(EBSQuestWord::Said, TEXT("glide.short"));
		}
	}
}

// ------------------------------------------------------------------------------------------------ for tests

void UBSQuestSubsystem::LogGlide() const
{
	const ACharacter* Hero = GlideHero(GetWorld());
	const UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
	if (!Hero || !Glide || !Settings || !EnsureData())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestGlide: no hero with a wing, or no quest data"));
		return;
	}
	const int32 Due = GliderDue();
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGlide: by the quests the glider is %s; the hero %s one (%s by the quests); gliding %d, on the ground %d; a practice glide in the air %d; landed short %d; bound to the glide's events %d"),
		Due == 2 ? TEXT("his") : (Due == 1 ? TEXT("lent") : TEXT("not due")), Glide->HasGlider() ? TEXT("has") : TEXT("has not"), bGliderGiven ? TEXT("given") : TEXT("not given"),
		Glide->IsGliding() ? 1 : 0, OnTheGround(Hero) ? 1 : 0, bPracticeInAir ? 1 : 0, bLandedShort ? 1 : 0, bGlideBound ? 1 : 0);
	const FVector At = Hero->GetActorLocation();
	for (const FName& From : Settings->PracticeFromPlaces)
	{
		double Distance = 0.0;
		const bool bIn = InPlace(From, At, Settings->PracticeFromSlack, &Distance);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGlide   a practice glide may begin in %s: the hero is %.1f m from its middle (%s)"), *From.ToString(), Distance / 100.0, bIn ? TEXT("inside") : TEXT("outside"));
	}
	for (int32 Kind = 0; Kind < 3; ++Kind)
	{
		TArray<TPair<FName, const FBSQuestObjectiveSpec*>> Open;
		FindGlideObjectives(Kind, Open);
		for (const TPair<FName, const FBSQuestObjectiveSpec*>& One : Open)
		{
			const FBSQuestObjectSpec* Object = Data.Objects.Find(One.Value->TargetId);
			double Distance = 0.0;
			double Reach = 0.0;
			if (Kind == 0)
			{
				InPracticeRing(*One.Value, At, Distance, Reach);
			}
			else
			{
				Distance = Object ? DistanceToDesign(Object->Points[0], At) : 0.0;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGlide   open: %s %s, %s; the hero is %.1f m from %s%s"), *One.Key.ToString(), *One.Value->Id.ToString(),
				Kind == 0 ? TEXT("a coming down from the air inside the ring") : (Kind == 1 ? TEXT("the wing opened near the mark") : TEXT("on the ground near the ring")),
				Distance / 100.0, Kind == 0 ? *One.Value->Where.ToString() : (Object ? *Object->Name : TEXT("?")),
				Kind == 0 ? *FString::Printf(TEXT(" (%.1f m counts; in the air %d, %.1f m over where he left the ground)"), Reach / 100.0, bPracticeAirborne ? 1 : 0,
					bPracticeAirborne ? (PracticeAirTop - PracticeTakeOff.Z) / 100.0 : 0.0) : TEXT(""));
		}
	}
}
