// How AI players get along their routes: no NavMesh, a path from the route graph and simple steering on top.
#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSGameSettings.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "CoreGlobals.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

namespace
{
	FVector2D Flat(const FVector& V)
	{
		return FVector2D(V.X, V.Y);
	}

	/** The flat direction to the right of Dir. */
	FVector2D RightOf(const FVector2D& Dir)
	{
		return FVector2D(-Dir.Y, Dir.X);
	}

	FVector2D DirOfYaw(float Yaw)
	{
		const float Radians = FMath::DegreesToRadians(Yaw);
		return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
	}

	float YawOf(const FVector2D& Dir)
	{
		return FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Dir.Y, Dir.X)));
	}
}

void UBSAIPlayerSubsystem::BuildNeighbourGrid()
{
	for (int32 Index = 0; Index < GridBuckets; ++Index)
	{
		Grid[Index].Reset();
	}
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.HasBody())
		{
			Grid[GridIndex(FMath::FloorToInt32(P.Pos.X / GridCell), FMath::FloorToInt32(P.Pos.Y / GridCell))].Add(P.Id);
		}
	}
}

bool UBSAIPlayerSubsystem::WantsRide(const FBSAIPlayer& P) const
{
	if (P.MountId.IsNone() || P.Move != EBSAIMove::Path || !P.Path.IsValid() || P.bGliding)
	{
		return false;
	}
	if (!P.bMayRide && P.Path.Length <= Settings->WalkTripMaxLength)
	{
		return false;   // a walk, as the design says
	}
	// In the saddle to the end of the ridden stretch; out of it only a stretch long enough is worth mounting for.
	const float Ahead = P.Path.RideEnd(P.PathDist, 80.f) - P.PathDist;
	return Ahead > (P.bMounted ? 60.f : Settings->RideMinLength);
}

float UBSAIPlayerSubsystem::TravelSpeed(const FBSAIPlayer& P, const ABSHeroCharacter* Hero) const
{
	if (P.bMounted)
	{
		float Gallop = Settings->DefaultGallopSpeed;
		if (const FBSMountSpec* Spec = UBSGameSettings::Get()->FindMount(P.MountId))
		{
			Gallop = Spec->GallopSpeed;
		}
		// At a walk in the square and the court (BSAIPlayerCrowd.cpp).
		if (InRiderWalkPlace(P.Pos))
		{
			return FMath::Min(Gallop * Settings->RideSpeedShare, Settings->RiderWalkSpeed) * P.Pace;
		}
		return Gallop * Settings->RideSpeedShare * P.Pace;
	}
	const float Run = Hero ? Hero->RunSpeed : 600.f;
	return (P.bWalk ? Settings->WalkSpeed : Run) * P.Pace;
}

float UBSAIPlayerSubsystem::LaneOffset(const FBSAIPlayer& P, float HalfWidth, bool bRoad, float DistToEnd) const
{
	// (One whose step in his lane met a thing keeps to the line his way was looked along: piece E6.)
	if (P.bLaneHeld)
	{
		return 0.f;
	}
	// On a road everyone keeps to the right, each in its own lane; across open ground the lanes spread to both sides.
	const float Usable = HalfWidth * Settings->LaneShare;
	const float Lane = bRoad ? P.Lane * Usable : (P.Lane * 2.f - 1.f) * Usable;
	// The last steps go straight to the spot.
	return Lane * FMath::Clamp((DistToEnd - 120.f) / 400.f, 0.f, 1.f);
}

void UBSAIPlayerSubsystem::SyncMount(FBSAIPlayer& P, ABSHeroCharacter* Hero, bool bShouldRide)
{
	UBSMountComponent* Mount = Hero->GetMountComponent();
	if (!Mount)
	{
		// (A body with no mount component is on foot: the reviewer's read of E4, finding 1, and of E5, question 3.)
		P.bMounted = false;
		return;
	}
	const EBSMountState State = Mount->GetState();
	if (bShouldRide && State == EBSMountState::OnFoot && !P.MountId.IsNone())
	{
		// One a frame: the others stand a frame longer.
		if (MountBudget > 0)
		{
			NoteShutRan(EBSAIOnlinePart::Ride, P.Entry.Identity.Name, TEXT("gets on his mount"));
			// One who rides off from a bench may still be rising from it. The seat writes his body's place until he is up, and
			// would write it over the saddle's: he sat 92 cm too low in it (lane light's find, 12 Dec 2026). It lets him go first.
			if (ABSAIPlayerController* Controller = P.Controller.Get(); Controller && Controller->IsOnSeat())
			{
				Controller->LeaveSeatNow();
			}
		}
		if (MountBudget > 0 && Mount->MountById(P.MountId))
		{
			--MountBudget;
			++Stats.Mounts;
		}
	}
	else if (!bShouldRide && State == EBSMountState::Mounted)
	{
		Mount->Dismount();
		++Stats.Dismounts;
	}
	P.bMounted = Mount->HasMount();
}

bool UBSAIPlayerSubsystem::AdvanceOnPath(FBSAIPlayer& P, float DeltaTime)
{
	if (!P.Path.IsValid())
	{
		P.Move = EBSAIMove::None;
		P.bArrived = true;
		P.Speed = 0.f;
		return true;
	}
	const float Speed = P.bGliding ? P.GlideSpeed : TravelSpeed(P, P.Hero.Get());
	P.PathDist += Speed * DeltaTime;
	if (P.PathDist >= P.Path.Length - 1.f)
	{
		P.PathDist = P.Path.Length;
		P.Pos = P.Path.Points.Last().Pos;
		P.Move = EBSAIMove::None;
		P.bArrived = true;
		P.Speed = 0.f;
		P.Lateral = 0.f;
		return true;
	}
	FVector At;
	FVector Dir;
	float HalfWidth;
	bool bRide;
	P.Path.Sample(P.PathDist, At, Dir, HalfWidth, bRide);
	const float WantedLateral = P.bGliding ? 0.f : LaneOffset(P, HalfWidth, P.Path.StretchAt(P.PathDist).bRoad, P.Path.Length - P.PathDist);
	P.Lateral = FMath::FInterpConstantTo(P.Lateral, WantedLateral, DeltaTime, 220.f);
	const FVector2D Right = RightOf(Flat(Dir));
	P.Pos = At + FVector(Right.X, Right.Y, 0.0) * P.Lateral;
	P.Yaw = YawOf(Flat(Dir));
	P.Speed = Speed;
	return false;
}

void UBSAIPlayerSubsystem::MoveCheap(FBSAIPlayer& P, float DeltaTime, bool bPlaceBody)
{
	ABSHeroCharacter* Hero = bPlaceBody ? P.Hero.Get() : nullptr;
	ABSAIPlayerController* Controller = bPlaceBody ? P.Controller.Get() : nullptr;
	P.DodgeLeft = 0.f;
	bool bMoved = (DeltaTime <= 0.f);   // a first placing
	FVector Velocity = FVector::ZeroVector;
	// Where he stood, to take the step back if it meets a thing (the reviewer's read of E5, finding 1).
	const FVector Before = P.Pos;
	const bool bBeforeOnGround = P.bHasGroundZ;
	const float GroundZBefore = P.GroundZ;
	const FVector2D GroundAtBefore = P.GroundAt;
	const float PathDistBefore = P.PathDist;
	const EBSAIMove MoveBefore = P.Move;

	if (P.Move == EBSAIMove::Path)
	{
		bool bHeld = false;
		if (Hero)
		{
			SyncMount(P, Hero, WantsRide(P));
			const UBSMountComponent* HeldMount = Hero->GetMountComponent();
			const EBSMountState State = HeldMount ? HeldMount->GetState() : EBSMountState::OnFoot;
			bHeld = (State == EBSMountState::GettingOn || State == EBSMountState::GettingOff);
		}
		else
		{
			const bool bRide = WantsRide(P);
			if (bRide != P.bMounted)
			{
				P.bMounted = bRide;
				++(bRide ? Stats.Mounts : Stats.Dismounts);
			}
		}
		if (bHeld)
		{
			P.Speed = 0.f;
		}
		else
		{
			AdvanceOnPath(P, DeltaTime);
			Velocity = FVector(DirOfYaw(P.Yaw) * P.Speed, 0.0);
			bMoved = true;
		}
	}
	else if (P.Move == EBSAIMove::Follow)
	{
		FVector LeaderPos;
		float LeaderYaw;
		float LeaderSpeed;
		bool bLeaderMounted;
		if (GetLeader(P, LeaderPos, LeaderYaw, LeaderSpeed, bLeaderMounted))
		{
			const bool bRide = bLeaderMounted && !P.MountId.IsNone();
			if (Hero)
			{
				SyncMount(P, Hero, bRide);
			}
			else
			{
				P.bMounted = bRide;
			}
			FVector Slot = FormationSlot(P, LeaderPos, LeaderYaw, bLeaderMounted);
			KeepOffSeats(Slot);
			KeepSlotOpen(Slot, LeaderPos);
			const FVector2D To = Flat(Slot - P.Pos);
			const float Distance = static_cast<float>(To.Size());
			const float Top = TravelSpeed(P, Hero) / FMath::Max(Settings->RideSpeedShare, 0.1f);
			const float Reach = Top * DeltaTime;
			// (Every few seconds, also while no way was found: asked every update, it cost a search a frame; the reviewer's read of E4, finding 3.)
			// By a way when far behind, and near as well once his straight step met a thing (the reviewer's read of E5, finding 1);
			// after a few steps in a row that met one, the way to his leader himself (his slot may lie where nobody can get).
			const bool bByWay = Distance > 1800.f || P.bFollowByWay;
			// (After a dozen steps that met a thing with his slot never reached: every ten seconds; piece E7.)
			const double RepathGap = (!bBeforeE7 && P.StepBlocks >= 12) ? 10.0 : 2.5;
			if (!bByWay)
			{
				ForgetFollowWay(P);
			}
			// His asked way still searched over frames: he stands where he asked it; ended: he takes it (fx-next-10dec).
			bool bStands = bByWay && FollowWayWaits(P, RepathGap);
			if (bByWay && !bStands && Now >= P.NextRepath)
			{
				// Far behind: by the roads, as a body near the player goes, asking the way again every few seconds (straight
				// on, two of a glider party walked through the glide bastion, 21 Nov 2026).
				P.NextRepath = Now + RepathGap;
				FBSRoutePath WayWas = P.Path;
				const float DistWas = P.PathDist;
				P.PathDist = 0.f;
				Graph.FindPath(P.Pos, P.StepBlocks >= 6 ? LeaderPos : Slot, P.Path, Settings->OffRoadHalfWidth);
				RoundSeats(P.Path);
				const FVector Kept = P.Target;
				FBSRoutePath Asked = P.Path;
				bWayWaitAsked = false;
				OpenWays(P);
				if (bWayWaitAsked)
				{
					// His new way waits for a search spread over frames: he stands where he asked it until it has ended, then
					// takes it from there (fx-next-10dec; the judge's second read: from a new place every ask, a moving
					// follower could ask anew for ever).
					bWayWaitAsked = false;
					P.Path = MoveTemp(WayWas);
					P.PathDist = DistWas;
					P.FollowAskKey = WayAskedKey;
					P.FollowWay = MoveTemp(Asked);
					P.FollowAskLeader = LeaderIdOf(P);
					P.FollowAskSince = Now;
					bStands = true;
				}
				P.Target = Kept;   // (a follower's point is his slot; only his way is bent or ends at a wall)
			}
			if (bStands)
			{
				P.Speed = 0.f;
			}
			else if (bByWay && P.Path.IsValid() && P.PathDist < P.Path.Length - 1.f)
			{
				P.PathDist = FMath::Min(P.PathDist + Reach, P.Path.Length);
				FVector At;
				FVector Along;
				float HalfWidth = 0.f;
				bool bRideHere = false;
				P.Path.Sample(P.PathDist, At, Along, HalfWidth, bRideHere);
				P.Pos = At;
				P.Yaw = YawOf(Flat(Along));
				P.Speed = Top;
			}
			else if (Distance <= FMath::Max(Reach, 20.f))
			{
				P.Pos = Slot;
				P.Yaw = LeaderYaw;
				P.Speed = LeaderSpeed;
				P.bFollowByWay = false;
				// (At his slot: his count of steps that met a thing begins anew; piece E7.)
				P.StepBlocks = bBeforeE7 ? P.StepBlocks : 0;
			}
			else
			{
				// Straight to his slot, at any distance; the step is looked at below on his ground, with the change of height
				// (a thing in it: he stands and asks the way; the reviewer's reads of E4, finding 3, and of E5, finding 1).
				const FVector2D Dir = To / Distance;
				P.Pos += FVector(Dir.X, Dir.Y, 0.0) * Reach;
				P.Pos.Z = Slot.Z;
				P.Yaw = YawOf(Dir);
				P.Speed = Top;
				// (A way he asked and walked to its end: the straight step is tried again.)
				if (P.bFollowByWay && P.Path.IsValid() && P.PathDist >= P.Path.Length - 1.f)
				{
					P.bFollowByWay = false;
				}
			}
			Velocity = FVector(DirOfYaw(P.Yaw) * P.Speed, 0.0);
			bMoved = true;
		}
	}
	else
	{
		P.Speed = 0.f;
		// In the saddle only if the step keeps it there (someone away from the keyboard, mounted in the square).
		if (P.Phase == 2)
		{
			const bool bSaddle = P.bStayMounted && !P.MountId.IsNone();
			if (Hero)
			{
				SyncMount(P, Hero, bSaddle);
			}
			else
			{
				P.bMounted = bSaddle;
			}
		}
		const float FaceYaw = (Now < P.LookUntil && P.bFaceLook) ? YawOf(Flat(P.LookAt - P.Pos)) : P.TargetYaw;
		if (P.Phase == 2 && FMath::Abs(FRotator::NormalizeAxis(FaceYaw - P.Yaw)) > 1.f)
		{
			P.Yaw = FaceYaw;
			bMoved = true;
		}
		// Out of sight nobody is pushed off a spot: the hero is on it.
		if (P.Phase == 2 && P.Activity != EBSAIActivity::LoggingOut && FVector::DistSquared2D(P.Pos, P.Target) > 1.f)
		{
			P.Pos = P.Target;
			bMoved = true;
		}
	}

	if (Controller && bMoved)
	{
		// Nobody is put down on a bench or on the fountain's ring (a follower's slot, a point of a crowd).
		if (P.Seat == INDEX_NONE && !P.bGliding && KeepOffSeats(P.Pos) && P.Move == EBSAIMove::None && P.Phase == 2)
		{
			P.Target = P.Pos;
		}
		if (Settings->bCheapGroundTrace && !P.bGliding)
		{
			FVector Ground;
			// (His ground rises no faster than a hero climbs: a step and the way he has come since it was last asked.)
			const float Run = static_cast<float>(FVector2D::Distance(FVector2D(P.Pos.X, P.Pos.Y), P.GroundAt));
			const float Rise = Run < 300.f ? Settings->GroundStep + Run : 350.f;
			if (P.bHasGroundZ ? TraceGroundNear(P.Pos, P.GroundZ, Ground, Rise) : TraceGround(P.Pos, Ground))
			{
				P.Pos.Z = Ground.Z;
				P.GroundZ = static_cast<float>(Ground.Z);
				P.GroundAt = FVector2D(P.Pos.X, P.Pos.Y);
				P.bHasGroundZ = true;
			}
		}
		// The step itself, as he takes it: nothing solid at his chest from where he stood to where he comes, on his ground
		// (the reviewer's read of E5, finding 1: a leg's lane beside the line his way was looked along, a near follower's
		// straight step and the change of height were not looked at). The last metre and a half to his seat is his way in
		// past its front.
		// (Piece E7, the reviewer's read of E6, finding 3: only a step that began inside the seat's front is spared the
		// sphere, and it is looked along with a line at the chest; a step with no change of place but of height is looked
		// at; a body's first step, with no ground known before it, is looked at on the ground found now.)
		const bool bSeatFront = SeatFrontSpares(P, Before);
		const FVector StepFrom = (bBeforeOnGround || bBeforeE7) ? Before : FVector(Before.X, Before.Y, P.Pos.Z);
		const bool bStepped = bBeforeE7 ? (bBeforeOnGround && FVector::DistSquared2D(Before, P.Pos) > 1.0) : (P.bHasGroundZ && FVector::DistSquared(StepFrom, P.Pos) > 1.0);
		if (DeltaTime > 0.f && bStepped && !P.bGliding)
		{
			bool bClear = true;
			if (!bSeatFront)
			{
				bClear = StepIsClear(StepFrom, P.Pos);
			}
			else if (!bBeforeE7)
			{
				FHitResult Between;
				static const FName SeatStepTag(TEXT("BSAISeatStep"));
				const FVector Chest(0.0, 0.0, 100.0);
				bClear = !GetWorld()->LineTraceSingleByObjectType(Between, StepFrom + Chest, P.Pos + Chest, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SeatStepTag, false));
			}
			if (bClear && !bBeforeE7 && Settings->bOpenWays && !LevelSeats.IsValidIndex(P.Seat) && P.Pos.Z - StepFrom.Z > Settings->SmallTopRise && IsSmallTop(P.Pos))
			{
				// (A step up onto a small thing's top is no step: his ground may rise by a step and the way he has come
				// since it was asked, so a stable's lean-to 92 cm up was ground, and the chest's sweep rose with it over
				// the edge; e7b: Aathe at the landing green. Piece E7 (4).)
				bClear = false;
				++SmallTopSteps;
			}
			if (bClear)
			{
				// (A follower's count is set back at his slot: one clear step along a way that ends at a wall set it back
				// and he asked for that way for ever; the reviewer's read of E6, finding 6.)
				if (bBeforeE7 || P.Move != EBSAIMove::Follow)
				{
					P.StepBlocks = 0;
				}
			}
			else
			{
				P.Pos = Before;
				P.GroundZ = GroundZBefore;
				P.GroundAt = GroundAtBefore;
				P.PathDist = PathDistBefore;
				if (MoveBefore == EBSAIMove::Path && P.Move == EBSAIMove::None)
				{
					// (The step to his way's end is taken back: he is not there.)
					P.Move = EBSAIMove::Path;
					P.bArrived = false;
				}
				P.Speed = 0.f;
				Velocity = FVector::ZeroVector;
				OnStepBlocked(P);
			}
		}
		Controller->PlaceKinematic(P.Pos, P.Yaw, Velocity);
	}
}

bool UBSAIPlayerSubsystem::SeatFrontSpares(const FBSAIPlayer& P, const FVector& Before) const
{
	if (!LevelSeats.IsValidIndex(P.Seat))
	{
		return false;
	}
	const FVector& Stand = LevelSeats[P.Seat].Stand;
	if (FVector::DistSquared2D(P.Pos, Stand) >= FMath::Square(150.0))
	{
		return false;
	}
	// The last metre and a half to his seat is his way in past its front; a step that comes into it from outside is a
	// step like any other (before E7 it was spared whatever stood between).
	return bBeforeE7 || FVector::DistSquared2D(Before, Stand) < FMath::Square(150.0);
}

void UBSAIPlayerSubsystem::OnStepBlocked(FBSAIPlayer& P)
{
	++StepsBlocked;
	P.StepBlocks = static_cast<uint8>(FMath::Min<int32>(P.StepBlocks + 1, 200));
	if (P.Move == EBSAIMove::Follow)
	{
		// He stands, and asks the way to his slot at once (then every few seconds as a far follower does), near as well as far.
		// (At once only if he has not asked in the last seconds: a straight step that met a thing right after a way walked
		// to its end asked again every update; the reviewer's read of E6, finding 6.)
		if (!P.bFollowByWay)
		{
			P.bFollowByWay = true;
			P.NextRepath = bBeforeE7 ? Now : FMath::Max(P.NextRepath, Now);
		}
		return;
	}
	if (P.Move != EBSAIMove::Path || !P.Path.IsValid())
	{
		return;
	}
	// First to the line his way was looked along (his lane lay beside it); then a way asked from where he stands; at the
	// fourth thing met in a row he stands where he is.
	if (!P.bLaneHeld)
	{
		P.bLaneHeld = true;
		P.Lateral = 0.f;
		return;
	}
	if (P.StepBlocks <= 3)
	{
		++StepReplans;
		const uint8 Blocks = P.StepBlocks;
		StartTravel(P, P.Target, P.bWalk);
		P.StepBlocks = Blocks;
		P.bLaneHeld = true;
		P.Lateral = 0.f;
		return;
	}
	GiveUpWay(P);
}

void UBSAIPlayerSubsystem::GiveUpWay(FBSAIPlayer& P)
{
	++WaysGivenUp;
	NoteWorldCheckHeld(P, 2);
	UE_CLOG(Settings->bWayLog, LogBrokenSky, Display, TEXT("AI ways: %s meets a thing at x=%.0f y=%.0f with no way on from there: he stands where he is"), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y);
	if (LevelSeats.IsValidIndex(P.Seat))
	{
		ReleaseSeat(P);
	}
	ReleaseSpot(P);
	if (P.Activity == EBSAIActivity::Sit)
	{
		P.Activity = EBSAIActivity::Idle;
	}
	// One who gives up his way where another body stands steps back along the way he came (on its line: his lane was let
	// go first), if that step is clear: two who met the same thing stood in one another before the guild hall (e7b:
	// Lunaveil and Gwenna, 6 cm apart). A far body only: full bodies push each other apart. Piece E7 (4).
	if (!bBeforeE7 && Settings->bOpenWays && P.Level == EBSAISimLevel::Cheap && P.Path.IsValid() && P.PathDist > 1.f)
	{
		bool bInOther = false;
		for (const FBSAIPlayer& Other : Players)
		{
			if (&Other != &P && Other.bOnline && Other.Hero.IsValid() && FVector::DistSquared2D(Other.Pos, P.Pos) < FMath::Square(50.0))
			{
				bInOther = true;
				break;
			}
		}
		if (bInOther)
		{
			FVector Back;
			FVector Dir;
			float HalfWidth;
			bool bRide;
			P.Path.Sample(FMath::Max(0.f, P.PathDist - 90.f), Back, Dir, HalfWidth, bRide);
			FVector Ground = Back;
			if (TraceGround(Back, Ground) && StepIsClear(P.Pos, Ground))
			{
				P.Pos = Ground;
				P.GroundZ = static_cast<float>(Ground.Z);
				P.GroundAt = FVector2D(Ground.X, Ground.Y);
				P.bHasGroundZ = true;
				++GiveUpsSteppedBack;
			}
		}
	}
	P.Path.Reset();
	P.Move = EBSAIMove::None;
	P.bArrived = true;
	P.Target = P.Pos;
	P.Speed = 0.f;
}

void UBSAIPlayerSubsystem::Avoid(const FBSAIPlayer& P, const FVector2D& WantDir, FVector2D& InOutSteer, float& InOutSpeed, float Scale) const
{
	if (Scale <= 0.01f)
	{
		return;
	}
	const float Radius = P.bMounted ? Settings->MountedSeparationRadius : Settings->SeparationRadius;
	const float GiveWay = Settings->GiveWayDistance * (P.bMounted ? 1.8f : 1.f);
	const float Reach = FMath::Max(Radius, GiveWay);
	const FVector2D Here = Flat(P.Pos);
	const FVector2D Right = RightOf(WantDir);
	FVector2D Push = FVector2D::ZeroVector;
	float SpeedScale = 1.f;

	auto Consider = [&](const FVector2D& Other, const FVector2D& OtherDir, float OtherSpeed)
	{
		const FVector2D Away = Here - Other;
		const float Distance = static_cast<float>(Away.Size());
		if (Distance > Reach)
		{
			return;
		}
		if (Distance < 2.f)
		{
			Push += Right;   // on top of each other: one side is as good as the other
			return;
		}
		const FVector2D AwayDir = Away / Distance;
		if (Distance < Radius)
		{
			Push += AwayDir * FMath::Square(1.f - Distance / Radius) * 2.f;
		}
		// Giving way to whoever is ahead.
		const float Ahead = static_cast<float>(FVector2D::DotProduct(-AwayDir, WantDir));
		if (Distance < GiveWay && Ahead > 0.55f)
		{
			const float Near = 1.f - Distance / GiveWay;
			const bool bMoving = OtherSpeed > 60.f;
			if (bMoving && FVector2D::DotProduct(OtherDir, WantDir) < -0.3)
			{
				Push += Right * (0.9f * Near);   // coming towards me: both step to their right
			}
			else
			{
				// Standing or going my way: round it on the side it is not on, and no running into its back.
				const float Side = FVector2D::DotProduct(-AwayDir, Right) > 0.0 ? -1.f : 1.f;
				Push += Right * (Side * 0.8f * Near);
				if (bMoving && Distance < Radius * 0.9f)
				{
					SpeedScale = FMath::Min(SpeedScale, FMath::Clamp(OtherSpeed / FMath::Max(InOutSpeed, 1.f), 0.45f, 1.f));
				}
			}
		}
	};

	const int32 MinX = FMath::FloorToInt32((Here.X - Reach) / GridCell);
	const int32 MaxX = FMath::FloorToInt32((Here.X + Reach) / GridCell);
	const int32 MinY = FMath::FloorToInt32((Here.Y - Reach) / GridCell);
	const int32 MaxY = FMath::FloorToInt32((Here.Y + Reach) / GridCell);
	TArray<int32, TInlineAllocator<16>> Seen;
	for (int32 X = MinX; X <= MaxX; ++X)
	{
		for (int32 Y = MinY; Y <= MaxY; ++Y)
		{
			const int32 Bucket = GridIndex(X, Y);
			if (Seen.Contains(Bucket))
			{
				continue;
			}
			Seen.Add(Bucket);
			for (int32 OtherId : Grid[Bucket])
			{
				if (OtherId != P.Id)
				{
					const FBSAIPlayer& Other = Players[OtherId];
					Consider(Flat(Other.Pos), DirOfYaw(Other.Yaw), Other.Speed);
				}
			}
		}
	}
	if (bHasPlayer)
	{
		Consider(Flat(PlayerPos), PlayerDir, PlayerSpeed);
	}

	InOutSteer += Push * (Settings->SeparationWeight * Scale);
	InOutSpeed *= FMath::Lerp(1.f, SpeedScale, Scale);
}

void UBSAIPlayerSubsystem::KeepFromCliffs(const FBSAIPlayer& P, FVector2D& InOutSteer, bool bRecord)
{
	const float Margin = Settings->CliffMargin;
	if (Margin <= 0.f || Graph.Cliffs.Num() == 0)
	{
		return;
	}
	FVector2D Away;
	const float Clearance = Graph.CliffClearance(Flat(P.Pos), Away, Margin + 200.f);
	if (Clearance > 1.e8f)
	{
		return;
	}
	if (bRecord)
	{
		Stats.MinCliffClearance = FMath::Min(Stats.MinCliffClearance, Clearance);
	}
	if (Clearance >= Margin)
	{
		return;
	}
	// Nothing in the steering may point at the edge, and the nearer it is the harder the hero is turned away.
	const double Toward = FVector2D::DotProduct(InOutSteer, Away);
	if (Toward < 0.0)
	{
		InOutSteer -= Away * Toward;
	}
	InOutSteer += Away * (1.5f * (1.f - Clearance / Margin));
	if (Clearance < Margin * 0.35f)
	{
		InOutSteer = Away;
	}
}

bool UBSAIPlayerSubsystem::PutOffSmallTop(FBSAIPlayer& P, ABSHeroCharacter* Hero)
{
	// A full body on a small thing's top (a hen coop, a stall, a cart, a crate) is put off it at once, at the nearest place
	// for a body round him, lower than the top, and asks his way again from there. A coop's roof is ground a hero walks up
	// (a floor up to 50 degrees), and a stuck one jumped (e7b: Velisha and Moonless on Dawnglade's hen coop, Kuuri and
	// Ysarelle on its stall 95 cm up; E6: Raazek on Gate Court's cart). One who sits or goes to his seat is let be. Piece
	// E7 (4).
	if (bBeforeE7 || !Settings->bOpenWays || !Hero || P.Pose == EBSAIPose::Sitting || LevelSeats.IsValidIndex(P.Seat) || P.bGliding)
	{
		return false;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FString Thing;
	if (!IsSmallTop(Feet, &Thing))
	{
		return false;
	}
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const double Angle = (Try % 8) * PI / 4.0 + (Try / 8) * PI / 8.0;
		const double Reach = 120.0 + (Try / 8) * 70.0;
		const FVector Point = Feet + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Reach;
		FVector Ground = Point;
		if (!IsClearStand(Point, &Ground) || Feet.Z - Ground.Z < Settings->SmallTopRise)
		{
			continue;
		}
		if (ABSAIPlayerController* Controller = P.Controller.Get())
		{
			Controller->PlaceKinematic(Ground + FVector(0.f, 0.f, 3.f), P.Yaw, FVector::ZeroVector);
		}
		P.Pos = Ground;
		P.StuckMark = Ground;
		P.StuckSeconds = 0.f;
		P.StuckStage = 0;
		++SmallTopPutsOff;
		UE_CLOG(Settings->bWayLog || SmallTopPutsOff <= 20, LogBrokenSky, Display, TEXT("AI ways: %s stood on the top of %s at x=%.0f y=%.0f, %.0f cm over the ground beside it: put off it, %.0f cm away"),
			*P.Entry.Identity.Name, *Thing, Feet.X, Feet.Y, Feet.Z - Ground.Z, Reach);
		if (P.Move == EBSAIMove::Path && P.Path.IsValid())
		{
			StartTravel(P, P.Target, P.bWalk);
		}
		else if (P.Move == EBSAIMove::Follow)
		{
			P.bFollowByWay = true;
			P.NextRepath = FMath::Max(P.NextRepath, Now);
		}
		else
		{
			P.Target = Ground;
		}
		return true;
	}
	return false;
}

void UBSAIPlayerSubsystem::CheckStuck(FBSAIPlayer& P, ABSHeroCharacter* Hero, float WantedSpeed, float DeltaTime)
{
	if (Now < P.StuckCheck)
	{
		return;
	}
	const float Window = 0.5f;
	const float Moved = static_cast<float>(FVector::Dist2D(P.Pos, P.StuckMark));
	P.StuckMark = P.Pos;
	P.StuckCheck = Now + Window;

	if (PutOffSmallTop(P, Hero))
	{
		return;
	}

	if (Moved >= WantedSpeed * Window * Settings->StuckSpeedShare)
	{
		P.StuckSeconds = 0.f;
		P.StuckStage = 0;
		P.StuckRefused = 0;
		return;
	}
	P.StuckSeconds += Window;

	if (P.StuckStage < 1 && P.StuckSeconds >= Settings->StuckSeconds)
	{
		// Step aside and take the other side of the road.
		P.StuckStage = 1;
		if (bDebugDraw)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("AI players: %s is stuck at %.0f %.0f (doing %d, moving %d, %.0f cm from its target, wanted %.0f cm/s): stepping aside"),
				*P.Entry.Identity.Name, P.Pos.X, P.Pos.Y, static_cast<int32>(P.Activity), static_cast<int32>(P.Move), FVector::Dist2D(P.Pos, P.Target), WantedSpeed);
		}
		P.SidestepSign = Random.FRand() < 0.5f ? -1.f : 1.f;
		P.SidestepLeft = 0.7f;
		P.Lane = FMath::Clamp(1.1f - P.Lane, 0.12f, 1.f);
		++Stats.StuckSteps;
		NoteWorldCheckHeld(P, 0);
	}
	else if (P.StuckStage < 2 && P.StuckSeconds >= Settings->StuckJumpSeconds)
	{
		P.StuckStage = 2;
		P.SidestepSign = -P.SidestepSign;
		P.SidestepLeft = 0.7f;
		if (bBeforeE7 || !Settings->bOpenWays)
		{
			Hero->Jump();
			++Stats.StuckJumps;
		}
		else
		{
			// No jump: one stuck against a low thing jumped onto its top (e7b: ten jumps in the places test, two bodies on
			// the hen coop). His way is asked again from where he stands, round what holds him; the put at
			// StuckTeleportSeconds stays the last answer, so the stuck clock StartTravel sets back is kept. Piece E7 (4).
			++StuckWaysAsked;
			const float StuckWas = P.StuckSeconds;
			const float SignWas = P.SidestepSign;
			if (P.Move == EBSAIMove::Path && P.Path.IsValid())
			{
				StartTravel(P, P.Target, P.bWalk);
			}
			else if (P.Move == EBSAIMove::Follow)
			{
				P.bFollowByWay = true;
				P.NextRepath = FMath::Max(P.NextRepath, Now);
			}
			P.StuckStage = 2;
			P.StuckSeconds = StuckWas;
			P.StuckMark = P.Pos;
			P.SidestepSign = SignWas;
			P.SidestepLeft = 0.7f;
		}
	}
	else if (P.StuckSeconds >= Settings->StuckTeleportSeconds)
	{
		// The last answer: put the hero on its path a little further on (or on its place in the formation).
		FVector To = P.Pos;
		float Yaw = P.Yaw;
		const float PathDistWas = P.PathDist;
		if (P.Move == EBSAIMove::Path && P.Path.IsValid())
		{
			P.PathDist = FMath::Min(P.PathDist + Settings->StuckTeleportAhead, P.Path.Length);
			FVector Dir;
			float HalfWidth;
			bool bRide;
			P.Path.Sample(P.PathDist, To, Dir, HalfWidth, bRide);
			Yaw = YawOf(Flat(Dir));
		}
		else if (P.Move == EBSAIMove::Follow)
		{
			FVector LeaderPos;
			float LeaderYaw;
			float LeaderSpeed;
			bool bLeaderMounted;
			if (GetLeader(P, LeaderPos, LeaderYaw, LeaderSpeed, bLeaderMounted))
			{
				To = FormationSlot(P, LeaderPos, LeaderYaw, bLeaderMounted);
				Yaw = LeaderYaw;
			}
		}
		else
		{
			To = P.Target;
		}
		FVector Ground = To;
		if (bBeforeE7)
		{
			TraceGround(To, Ground);
		}
		else
		{
			// Only where a body can be: ground, not inside a building, not a small thing's top (the ground asked for under
			// the point was the cart's bed in Gate Court: any top up to GroundRise over the land is ground to TraceGround).
			// On a way up to three puts further on are tried. None: he is not put anywhere; he asks his way again from
			// where he stands, and the second time he stands where he is (piece E7).
			bool bPlace = IsPlaceForBody(To, &Ground);
			if (P.Move == EBSAIMove::Path && P.Path.IsValid())
			{
				for (int32 More = 2; More <= 4 && !bPlace; ++More)
				{
					const float Further = FMath::Min(PathDistWas + Settings->StuckTeleportAhead * More, P.Path.Length);
					FVector Dir;
					float HalfWidth;
					bool bRide;
					P.Path.Sample(Further, To, Dir, HalfWidth, bRide);
					bPlace = IsPlaceForBody(To, &Ground);
					if (bPlace)
					{
						P.PathDist = Further;
						Yaw = YawOf(Flat(Dir));
					}
				}
			}
			if (!bPlace)
			{
				++StuckPutsRefused;
				P.PathDist = PathDistWas;
				P.StuckSeconds = 0.f;
				P.StuckStage = 0;
				UE_CLOG(Settings->bWayLog, LogBrokenSky, Display, TEXT("AI ways: %s is stuck at x=%.0f y=%.0f and no place for a body lies ahead: he is not put on a thing"), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y);
				if (P.Move == EBSAIMove::Path)
				{
					if (P.StuckRefused++ == 0)
					{
						StartTravel(P, P.Target, P.bWalk);
					}
					else
					{
						P.StuckRefused = 0;
						GiveUpWay(P);
					}
				}
				else if (P.Move == EBSAIMove::None)
				{
					P.Target = P.Pos;
				}
				return;
			}
		}
		if (ABSAIPlayerController* Controller = P.Controller.Get())
		{
			Controller->PlaceKinematic(Ground + FVector(0.f, 0.f, 3.f), Yaw, FVector::ZeroVector);
		}
		P.Pos = Ground;
		P.StuckMark = Ground;
		P.StuckSeconds = 0.f;
		P.StuckStage = 0;
		++Stats.StuckTeleports;
		NoteWorldCheckHeld(P, 1);
		UE_LOG(LogBrokenSky, Verbose, TEXT("AI players: %s was stuck and was put on at %.0f %.0f"), *P.Entry.Identity.Name, Ground.X, Ground.Y);
	}
}

void UBSAIPlayerSubsystem::MoveFull(FBSAIPlayer& P, float DeltaTime)
{
	ABSHeroCharacter* Hero = P.Hero.Get();
	ABSAIPlayerController* Controller = P.Controller.Get();
	if (!Hero || !Controller)
	{
		return;
	}

	// On the glide line he flies with the wing, whatever the level.
	if (P.bGliding || Controller->IsFlying())
	{
		FlyGlide(P, DeltaTime);
		return;
	}

	// One of the player's party in a fight: his target, his skills and his steps are the fight's (BSAIPlayerFight.cpp).
	if (P.bInPlayerParty && P.Unit.IsValid())
	{
		const uint64 FightBegan = FPlatformTime::Cycles64();
		const FHeroPartyScope Scope(*this, P.HeroParty);
		const bool bFought = FightMove(P, Hero, Controller, DeltaTime);
		FightMoveMs += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - FightBegan);
		if (bFought)
		{
			return;
		}
	}

	// The body is the truth at this level.
	P.Pos = Controller->GetFeet();
	P.Yaw = Hero->GetActorRotation().Yaw;
	P.Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	UBSMountComponent* Mount = Hero->GetMountComponent();
	P.bMounted = Mount && Mount->HasMount();

	FVector2D Want = FVector2D::ZeroVector;
	float WantedSpeed = 0.f;
	float FaceYaw = P.TargetYaw;
	bool bOnPath = false;
	// How much the others push: all the way on the road, less and less on the last steps to a spot, where the
	// neighbours stand a shoulder apart and would keep the hero from ever reaching its own place.
	float AvoidScale = 1.f;

	// Following a path towards its end; used for a hero's own trip and for a follower far from its leader.
	auto AlongPath = [&](float TopSpeed)
	{
		const float Look = P.bMounted ? Settings->MountedLookAhead : Settings->LookAhead;
		P.PathDist = FMath::Max(P.PathDist, P.Path.Project(P.Pos, P.PathDist, 30.f, Look + 300.f));
		const float Remaining = P.Path.Length - P.PathDist;
		const FVector End = P.Path.Points.Last().Pos;
		const float ToEnd = static_cast<float>(FVector::Dist2D(P.Pos, End));
		const float Arrive = Settings->ArriveRadius * (P.bMounted ? 2.5f : 1.f);
		if (Remaining <= Look && ToEnd <= Arrive)
		{
			return true;
		}
		FVector Aim = End;
		if (Remaining > Look)
		{
			FVector Dir;
			float HalfWidth;
			bool bRide;
			P.Path.Sample(P.PathDist + Look, Aim, Dir, HalfWidth, bRide);
			const float Lane = LaneOffset(P, HalfWidth, P.Path.StretchAt(P.PathDist + Look).bRoad, Remaining - Look);
			P.Lateral = FMath::FInterpConstantTo(P.Lateral, Lane, DeltaTime, 220.f);
			const FVector2D Right = RightOf(Flat(Dir));
			Aim += FVector(Right.X, Right.Y, 0.0) * P.Lateral;
		}
		Want = Flat(Aim - P.Pos);
		WantedSpeed = TopSpeed;
		AvoidScale = FMath::Clamp((ToEnd - 60.f) / 260.f, 0.f, 1.f);
		if (Remaining <= Look + 150.f)
		{
			WantedSpeed = FMath::Min(WantedSpeed, FMath::Max(ToEnd * 3.f, 140.f));   // ease in to the spot
		}
		bOnPath = true;
		return false;
	};

	if (P.DodgeLeft > 0.f)
	{
		// Out of the way of the galloping player, whatever else was planned.
		P.DodgeLeft -= DeltaTime;
		Want = P.DodgeDir;
		WantedSpeed = Hero->GetTopSpeed();
	}
	else if (P.Move == EBSAIMove::Path)
	{
		if (!P.Path.IsValid())
		{
			P.Move = EBSAIMove::None;
			P.bArrived = true;
		}
		else
		{
			SyncMount(P, Hero, WantsRide(P));
			const EBSMountState State = Mount ? Mount->GetState() : EBSMountState::OnFoot;
			if (State != EBSMountState::GettingOn && State != EBSMountState::GettingOff)
			{
				if (AlongPath(TravelSpeed(P, Hero)))
				{
					P.Move = EBSAIMove::None;
					P.bArrived = true;
					P.Lateral = 0.f;
				}
			}
		}
	}
	else if (P.Move == EBSAIMove::Follow)
	{
		FVector LeaderPos;
		float LeaderYaw;
		float LeaderSpeed;
		bool bLeaderMounted;
		if (GetLeader(P, LeaderPos, LeaderYaw, LeaderSpeed, bLeaderMounted))
		{
			// In the saddle when the leader is; off it once the leader stands on its feet.
			SyncMount(P, Hero, bLeaderMounted && !P.MountId.IsNone());
			const EBSMountState State = Mount ? Mount->GetState() : EBSMountState::OnFoot;
			if (State != EBSMountState::GettingOn && State != EBSMountState::GettingOff)
			{
				// The place in the formation moves with a moving leader; a leader turning on the spot does not send its party running round it.
				FVector Slot = FormationSlot(P, LeaderPos, LeaderYaw, bLeaderMounted);
				KeepOffSeats(Slot);
				KeepSlotOpen(Slot, LeaderPos);
				const bool bRing = !P.bInPlayerParty && LeaderSpeed < 20.f && Parties.IsValidIndex(P.Party) && Players[Parties[P.Party].Leader].Phase == 2
					&& Players[Parties[P.Party].Leader].Move == EBSAIMove::None;
				if (bRing || LeaderSpeed > 40.f || FVector::DistSquared2D(P.Target, LeaderPos) > FMath::Square(650.f) || FVector::DistSquared2D(P.Target, LeaderPos) < FMath::Square(60.f))
				{
					P.Target = Slot;
				}
				else
				{
					Slot = P.Target;
				}
				const float Distance = static_cast<float>(FVector::Dist2D(P.Pos, Slot));
				float Top = Hero->GetTopSpeed();
				// In the square and the court a follower in the saddle rides at the walk his leader rides there (piece E5's crowd
				// test saw one at 524 cm/s in the court, where a walk is 280).
				if (P.bMounted && InRiderWalkPlace(P.Pos))
				{
					Top = FMath::Min(Top, Settings->RiderWalkSpeed * 1.15f * FMath::Max(P.Pace, 1.f));
				}
				if (Distance <= 1800.f)
				{
					ForgetFollowWay(P);
				}
				if (Distance > 1800.f)
				{
					// Far behind: by the roads, asking the way again every few seconds. (His asked way still searched over
					// frames: he stands where he asked it; ended: he takes it; fx-next-10dec, the judge's second read.)
					bool bStands = FollowWayWaits(P, 2.5);
					if (!bStands && Now >= P.NextRepath)
					{
						P.NextRepath = Now + 2.5;
						FBSRoutePath WayWas = P.Path;
						const float DistWas = P.PathDist;
						P.PathDist = 0.f;
						Graph.FindPath(P.Pos, Slot, P.Path, Settings->OffRoadHalfWidth);
						RoundSeats(P.Path);
						const FVector Kept = P.Target;
						FBSRoutePath Asked = P.Path;
						bWayWaitAsked = false;
						OpenWays(P);
						if (bWayWaitAsked)
						{
							// (His new way waits for a search spread over frames: he stands where he asked it until it has ended.)
							bWayWaitAsked = false;
							P.Path = MoveTemp(WayWas);
							P.PathDist = DistWas;
							P.FollowAskKey = WayAskedKey;
							P.FollowWay = MoveTemp(Asked);
							P.FollowAskLeader = LeaderIdOf(P);
							P.FollowAskSince = Now;
							bStands = true;
						}
						P.Target = Kept;   // (a follower's point is his slot; only his way is bent or ends at a wall)
					}
					if (!bStands && P.Path.IsValid())
					{
						AlongPath(Top);
					}
				}
				else if (Distance > 45.f)
				{
					AvoidScale = FMath::Clamp((Distance - 60.f) / 260.f, 0.f, 1.f);
					Want = Flat(Slot - P.Pos);
					WantedSpeed = Distance > 500.f ? Top : FMath::Clamp(LeaderSpeed + (Distance - 45.f) * 2.f, 140.f, Top);
				}
				else
				{
					// In a standing ring everyone faces the middle; on the road, the way the leader faces.
					FaceYaw = bRing ? YawOf(Flat(LeaderPos - P.Pos)) : LeaderYaw;
				}
			}
		}
	}
	else if (P.Phase == 2 && P.Move == EBSAIMove::None)
	{
		// In the saddle only if the step keeps it there.
		SyncMount(P, Hero, P.bStayMounted && !P.MountId.IsNone());
	}

	if (WantedSpeed <= 1.f && P.Move == EBSAIMove::None && P.Phase == 2 && P.DodgeLeft <= 0.f && P.Activity != EBSAIActivity::LoggingOut
		&& FVector::DistSquared2D(P.Pos, P.Target) > FMath::Square(70.f))
	{
		// Pushed off its spot (it stepped aside): back to it.
		Want = Flat(P.Target - P.Pos);
		WantedSpeed = Settings->WalkSpeed;
		AvoidScale = 0.f;
	}

	if (WantedSpeed > 1.f && !Want.IsNearlyZero())
	{
		Want.Normalize();
		FVector2D Steer = Want;
		if (P.DodgeLeft <= 0.f)
		{
			Avoid(P, Want, Steer, WantedSpeed, AvoidScale);
		}

		if (bOnPath)
		{
			// The road's edges hold, whatever pushes: where the hero is across the road decides what it may add.
			FVector Middle;
			FVector Dir;
			float HalfWidth;
			bool bRide;
			P.Path.Sample(P.PathDist, Middle, Dir, HalfWidth, bRide);
			if (P.Path.StretchAt(P.PathDist).bRoad)
			{
				const FVector2D Right = RightOf(Flat(Dir));
				const float Across = static_cast<float>(FVector2D::DotProduct(Flat(P.Pos - Middle), Right));
				const float Side = Across >= 0.f ? 1.f : -1.f;
				if (FMath::Abs(Across) > HalfWidth * 0.9f)
				{
					const double Outward = FVector2D::DotProduct(Steer, Right) * Side;
					if (Outward > 0.0)
					{
						Steer -= Right * (Side * Outward);
					}
					// Back in, the harder the further out.
					Steer -= Right * (Side * (0.6f + FMath::Max(FMath::Abs(Across) - HalfWidth, 0.f) / 80.f));
				}
				// Counted once the hero has been inside the road: joining it from the side is not leaving it.
				if (FMath::Abs(Across) <= HalfWidth)
				{
					P.bOnRoad = true;
				}
				else if (P.bOnRoad)
				{
					Stats.MaxOffRoad = FMath::Max(Stats.MaxOffRoad, FMath::Abs(Across) - HalfWidth);
				}
			}
			else
			{
				P.bOnRoad = false;
			}
		}

		if (P.SidestepLeft > 0.f)
		{
			P.SidestepLeft -= DeltaTime;
			Steer += RightOf(Want) * (P.SidestepSign * 1.4f);
		}
		KeepFromCliffs(P, Steer, true);

		if (!Steer.IsNearlyZero())
		{
			Steer.Normalize();
			Controller->Drive(Steer, WantedSpeed, P.bMounted ? Settings->MountedTurnRate : Settings->TurnRate, DeltaTime);
		}
		CheckStuck(P, Hero, WantedSpeed, DeltaTime);
	}
	else
	{
		if (Now < P.LookUntil && P.bFaceLook)
		{
			FaceYaw = YawOf(Flat(P.LookAt - P.Pos));
		}
		Controller->Stand(FaceYaw, Settings->FaceTurnRate, DeltaTime);
		// (Standing as well: one on a small thing's top is put off it, each body about twice a second; piece E7 (4).)
		if (Now >= P.NextTopLook)
		{
			// The first look waits a share of a half second by his id, so a group that stops together is not looked
			// at in one frame; then one every half second, skipped while he stands where a look found nothing in the
			// last five seconds.
			const bool bFirst = P.NextTopLook == 0.0;
			P.NextTopLook = Now + (bFirst ? 0.025 * (P.Id % 20) : 0.5);
			if (!bFirst && (FVector::DistSquared(P.Pos, P.TopClearAt) > FMath::Square(5.0) || Now >= P.TopClearUntil))
			{
				if (PutOffSmallTop(P, Hero))
				{
					return;
				}
				P.TopClearAt = P.Pos;
				P.TopClearUntil = Now + 5.0;
			}
		}
		P.StuckMark = P.Pos;
		P.StuckCheck = Now + 0.5;
		P.StuckSeconds = 0.f;
		P.StuckStage = 0;
	}
}

// ------------------------------------------------------------------------------------------------ on the glide line with a body

void UBSAIPlayerSubsystem::SteerGlide(FBSAIPlayer& P, ABSHeroCharacter* Hero)
{
	// The points of the line that still lie ahead; he comes down on the ground that is really there at its end.
	TArray<FVector> Points;
	for (int32 Index = 1; Index < P.Path.Points.Num(); ++Index)
	{
		if (P.Path.Dist[Index] > P.PathDist + 500.f)
		{
			Points.Add(P.Path.Points[Index].Pos);
		}
	}
	if (Points.Num() == 0 && P.Path.Points.Num() > 0)
	{
		Points.Add(P.Path.Points.Last().Pos);
	}
	if (Points.Num() > 0)
	{
		FVector Ground;
		if (TraceGround(Points.Last(), Ground))
		{
			Points.Last().Z = Ground.Z;
		}
		Hero->GetGlideComponent()->SteerAlong(Points);
	}
}

void UBSAIPlayerSubsystem::EndGlideHere(FBSAIPlayer& P, bool bLanded)
{
	// He is down: where he stands is where his step goes on (the brain's next look makes it so).
	++(bLanded ? Stats.GlideLanded : Stats.GlideEndedOther);
	P.GlideStage = 3;
	P.Move = EBSAIMove::None;
	P.bArrived = true;
	P.Target = P.Pos;
	P.SpotYaw = P.Yaw;
	P.Speed = 0.f;
	P.Lateral = 0.f;
}

void UBSAIPlayerSubsystem::FlyGlide(FBSAIPlayer& P, float DeltaTime)
{
	ABSHeroCharacter* Hero = P.Hero.Get();
	ABSAIPlayerController* Controller = P.Controller.Get();
	if (!Hero || !Controller)
	{
		return;
	}
	UBSGlideComponent* Glide = Hero->GetGlideComponent();
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	if (!P.bGliding)
	{
		// The step is over, or he was called away in the air: the wing closes, the body is the level's again.
		if (Glide->IsGliding())
		{
			Glide->EndGlide();
		}
		Glide->StopSteering();
		Controller->SetFlying(false);
		P.GlideStage = 0;
		return;
	}
	if (Hero->GetMountComponent() && Hero->GetMountComponent()->HasMount())
	{
		// Nobody glides in the saddle: the mount is sent away where he stands.
		Hero->GetMountComponent()->DismountAtOnce();
		P.bMounted = false;
		return;
	}
	Controller->SetFlying(true);
	Glide->SetHasGlider(true);
	const float CruiseSeconds = P.Path.Length / FMath::Max(Glide->CruiseSpeed, 100.f);

	if (P.GlideStage == 0 && Now < P.GlideStageEnd && P.PathDist < 200.f)
	{
		// He waits his turn where he stands (a test sent several at once).
		return;
	}
	if (P.GlideStage == 0)
	{
		P.GlideGiveUp = Now + CruiseSeconds * Settings->GlidePatience + 20.0;
		FVector At;
		FVector Dir;
		float HalfWidth;
		bool bRide;
		P.Path.Sample(FMath::Clamp(P.PathDist, 0.f, FMath::Max(P.Path.Length - 1.f, 0.f)), At, Dir, HalfWidth, bRide);
		const float Yaw = YawOf(Flat(Dir));
		const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (P.PathDist < 200.f)
		{
			// At the Leap's mark, on the stone. The wall has an open edge somewhere before him: he runs to it and
			// jumps, and the wing opens when the drop is under him.
			FVector Ground = At;
			TraceGroundNear(At, static_cast<float>(At.Z), Ground);
			if (!bLeapLooked)
			{
				bLeapLooked = true;
				bLeapFound = FindLeapEdge(Ground, Yaw);
			}
			if (!bLeapFound)
			{
				// No open edge was found from the mark: into the air a little down the line, where the wing opens at once.
				P.PathDist = Settings->GlideRescueRun;
				++Stats.GlideRescues;
				return;
			}
			Hero->SetActorLocationAndRotation(Ground + FVector(0.f, 0.f, HalfHeight + 2.f), FRotator(0.f, LeapYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Controller->SetHeadingYaw(LeapYaw);
			Hero->SetFacingYaw(LeapYaw);
			Move->SetMovementMode(MOVE_Walking);
			Move->Velocity = FVector::ZeroVector;
			P.bGlideJumped = false;
			P.GlideStage = 1;
			P.GlideStageEnd = Now + Settings->GlideLaunchSeconds;
			P.Pos = Ground;
			return;
		}
		else
		{
			// He comes into sight in the air on the line: the wing is open at once.
			FVector Ground;
			if (TraceGround(At, Ground) && At.Z < Ground.Z + Settings->GlideMinHeight)
			{
				At.Z = Ground.Z + Settings->GlideMinHeight;
			}
			Hero->SetActorLocationAndRotation(At + FVector(0.f, 0.f, HalfHeight), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Controller->SetHeadingYaw(Yaw);
			Hero->SetFacingYaw(Yaw);
			Move->SetMovementMode(MOVE_Falling);
			Move->Velocity = FVector(Dir.X, Dir.Y, 0.0) * Glide->CruiseSpeed - FVector(0.0, 0.0, Glide->CruiseSink);
			Glide->Launch();
			P.bGlideJumped = true;
			P.GlideStage = 1;
			P.GlideStageEnd = Now + 1.5;
			SteerGlide(P, Hero);
		}
	}
	else if (P.GlideStage == 1)
	{
		if (Glide->IsGliding())
		{
			++(P.PathDist < 1500.f ? Stats.GlideOpened : Stats.GlideOpenedInAir);
			SteerGlide(P, Hero);
			P.GlideStage = 2;
		}
		else if (Now >= P.GlideStageEnd)
		{
			if (P.GlideGiveUp > 0.0 && P.PathDist < Settings->GlideRescueRun)
			{
				// No drop came under him (a parapet, a ledge below): into the air a little down the line, where the wing opens.
				P.PathDist = Settings->GlideRescueRun;
				P.GlideStage = 0;
				++Stats.GlideRescues;
				UE_LOG(LogBrokenSky, Warning, TEXT("AI gliders: %s found no drop at the Leap within %.1f s; he is put into the air %.0f m down the line"), *P.Entry.Identity.Name, Settings->GlideLaunchSeconds, Settings->GlideRescueRun / 100.f);
			}
			else if (!Move->IsFalling())
			{
				// The wing will not open: he stands somewhere and goes on from there on foot.
				++Stats.GlideGivenUp;
				UE_LOG(LogBrokenSky, Warning, TEXT("AI gliders: %s's wing did not open; he goes on on foot from x=%.0f y=%.0f"), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y);
				P.Pos = Controller->GetFeet();
				P.Yaw = static_cast<float>(Hero->GetActorRotation().Yaw);
				EndGlideHere(P, false);
				return;
			}
		}
		else if (!P.bGlideJumped && !Move->IsFalling())
		{
			// On the stone: he runs to the open edge, and a few steps before it he jumps.
			Controller->Drive(DirOfYaw(LeapYaw), Hero->GetTopSpeed(), Settings->TurnRate, DeltaTime);
			if (P.Path.Points.Num() > 0 && FVector::Dist2D(Controller->GetFeet(), P.Path.Points[0].Pos) >= LeapRun - Settings->GlideJumpBefore)
			{
				Glide->Launch();
				SteerGlide(P, Hero);
				P.bGlideJumped = true;
				++Stats.GlideJumps;
			}
		}
		else if (P.bGlideJumped && !Move->IsFalling())
		{
			// He came down on the stone again short of the edge: on to it, the wing still waits for its drop.
			Controller->Drive(DirOfYaw(LeapYaw), Hero->GetTopSpeed(), Settings->TurnRate, DeltaTime);
		}
	}
	else if (P.GlideStage == 2)
	{
		if (!Glide->IsGliding() && !Move->IsFalling())
		{
			const bool bLanded = Glide->GetLastReport().Reason == EBSGlideEnd::Landed;
			P.Pos = Controller->GetFeet();
			P.Yaw = static_cast<float>(Hero->GetActorRotation().Yaw);
			UE_LOG(LogBrokenSky, Display, TEXT("AI gliders: %s is down at x=%.0f y=%.0f z=%.0f (%s), %.0f m from the line's end"), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y, P.Pos.Z,
				UBSGlideComponent::EndWord(Glide->GetLastReport().Reason), P.Path.Points.Num() > 0 ? FVector::Dist2D(P.Pos, P.Path.Points.Last().Pos) / 100.0 : 0.0);
			EndGlideHere(P, bLanded);
			return;
		}
		if (Now >= P.GlideGiveUp)
		{
			// Too long in the air (he circles, he hangs on something): the wing closes and he comes down where he is.
			Glide->EndGlide();
			P.GlideGiveUp = Now + 30.0;
		}
	}

	if (P.GlideStage != 3)
	{
		P.Pos = Controller->GetFeet();
		P.Yaw = static_cast<float>(Hero->GetActorRotation().Yaw);
		P.Speed = static_cast<float>(Hero->GetVelocity().Size());
		if (P.Path.IsValid())
		{
			P.PathDist = FMath::Max(P.PathDist, P.Path.Project(P.Pos, P.PathDist, 100.f, 6000.f));
		}
	}
}

bool UBSAIPlayerSubsystem::FindLeapEdge(const FVector& Mark, float LineYaw)
{
	// From the mark, to both sides of the line's direction: the nearest way a hero can run that ends at a drop.
	// A step up higher than he can take, or anything at chest height, closes a way (the wall's parapet).
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	static const FName TraceTag(TEXT("BSAILeap"));
	const FCollisionQueryParams Params(TraceTag, false);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const float Step = 40.f;
	for (float Off = 0.f; Off <= Settings->GlideEdgeAngle; Off += 5.f)
	{
		for (const float Sign : { 1.f, -1.f })
		{
			if (Off == 0.f && Sign < 0.f)
			{
				continue;
			}
			const float Yaw = LineYaw + Sign * Off;
			const FVector Dir(DirOfYaw(Yaw), 0.0);
			double Floor = Mark.Z;
			bool bOpen = true;
			for (float Run = Step; Run <= Settings->GlideEdgeReach && bOpen; Run += Step)
			{
				const FVector Here = FVector(Mark.X, Mark.Y, Floor) + Dir * Run;
				const FVector Before = FVector(Mark.X, Mark.Y, Floor) + Dir * (Run - Step);
				FHitResult Hit;
				// Nothing in his way at knee and at chest height.
				if (World->LineTraceSingleByObjectType(Hit, Before + FVector(0.0, 0.0, 50.0), Here + FVector(0.0, 0.0, 50.0), Solid, Params)
					|| World->LineTraceSingleByObjectType(Hit, Before + FVector(0.0, 0.0, 110.0), Here + FVector(0.0, 0.0, 110.0), Solid, Params))
				{
					bOpen = false;
					break;
				}
				if (!World->LineTraceSingleByObjectType(Hit, Here + FVector(0.0, 0.0, 50.0), Here - FVector(0.0, 0.0, Settings->GlideEdgeDrop), Solid, Params))
				{
					// No ground under this step: the edge. A way to it of at least a few steps, so that he runs at it.
					if (Run >= 200.f)
					{
						LeapYaw = FRotator::NormalizeAxis(Yaw);
						LeapRun = Run;
						UE_LOG(LogBrokenSky, Display, TEXT("AI gliders: the Leap's open edge is %.1f m from the mark (x=%.0f y=%.0f z=%.0f) along %.0f degrees, %.0f degrees off the glide line's own direction"),
							Run / 100.f, Mark.X, Mark.Y, Mark.Z, LeapYaw, Sign * Off);
						return true;
					}
					bOpen = false;
					break;
				}
				if (Hit.ImpactPoint.Z > Floor + 40.0 || Hit.ImpactPoint.Z < Floor - 60.0)
				{
					bOpen = false;   // a step he cannot take, or a hole that is no drop
					break;
				}
				Floor = Hit.ImpactPoint.Z;
			}
		}
	}
	UE_LOG(LogBrokenSky, Warning, TEXT("AI gliders: no open edge within %.0f m of the Leap's mark (x=%.0f y=%.0f z=%.0f), %.0f degrees to both sides of the line: gliders with a body are put into the air %.0f m down the line"),
		Settings->GlideEdgeReach / 100.f, Mark.X, Mark.Y, Mark.Z, Settings->GlideEdgeAngle, Settings->GlideRescueRun / 100.f);
	return false;
}

bool UBSAIPlayerSubsystem::GetLeapEdge(FVector& OutEdge, float& OutYaw)
{
	if (Graph.GlidePath.Num() < 2)
	{
		return false;
	}
	FVector Mark = Graph.GlidePath[0];
	TraceGroundNear(Graph.GlidePath[0], static_cast<float>(Graph.GlidePath[0].Z), Mark);
	if (!bLeapLooked)
	{
		bLeapLooked = true;
		bLeapFound = FindLeapEdge(Mark, YawOf(Flat(Graph.GlidePath[1] - Graph.GlidePath[0])));
	}
	if (!bLeapFound)
	{
		return false;
	}
	OutEdge = Mark + FVector(DirOfYaw(LeapYaw), 0.0) * LeapRun;
	OutYaw = LeapYaw;
	return true;
}

int32 UBSAIPlayerSubsystem::SendGliders(int32 Count, TArray<int32>* OutWho)
{
	if (Graph.GlidePath.Num() < 2 || !Settings->bGlideWithWing)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIGlide: NO, this level has no glide line (or the AI players are taken off it: bGlideWithWing)"));
		return 0;
	}
	// Whoever stands about on foot nearest to the Leap; they jump one after another.
	TArray<TPair<double, int32>> Order;
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && !P.bInPlayerParty && P.Party == INDEX_NONE && !P.bGliding && P.Activity != EBSAIActivity::Follow && P.Activity != EBSAIActivity::LoggingOut)
		{
			Order.Emplace(FVector::DistSquared2D(P.Pos, Graph.GlidePath[0]), P.Id);
		}
	}
	Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	int32 Sent = 0;
	FString Names;
	for (int32 Index = 0; Index < Order.Num() && Sent < Count; ++Index)
	{
		FBSAIPlayer& P = Players[Order[Index].Value];
		ReleaseSpot(P);
		LeaveGathering(P);
		P.Pose = EBSAIPose::Standing;
		P.bStayMounted = false;
		P.StepSeconds = 100.f;
		const int32 Landing = Graph.PlaceAt(Graph.GlidePath.Last());
		BeginGlide(P, Landing);
		// One after another, a few seconds apart: each waits his turn before the line.
		P.GlideStageEnd = Now + Sent * 6.0;
		Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + P.Entry.Identity.Name;
		if (OutWho)
		{
			OutWho->Add(P.Id);
		}
		++Sent;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGlide: %d AI players begin the glide home from the Leap (%s)"), Sent, *Names);
	return Sent;
}

bool UBSAIPlayerSubsystem::FindNearestGlider(FVector& OutFeet, FVector& OutVelocity, FString& OutName, FString& OutState, const ABSHeroCharacter*& OutHero) const
{
	const ACharacter* Player = PlayerHero.Get();
	double Best = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSHeroCharacter* Hero = P.bOnline && P.bGliding ? P.Hero.Get() : nullptr;
		if (!Hero || !Player)
		{
			continue;
		}
		// One who has set off (at the mark, in the air, down) before one who still waits his turn somewhere.
		const double Distance = FVector::DistSquared(Hero->GetActorLocation(), Player->GetActorLocation()) + (P.GlideStage == 0 ? 1.e12 : 0.0);
		if (Distance < Best)
		{
			Best = Distance;
			OutFeet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			OutVelocity = Hero->GetVelocity();
			OutName = P.Entry.Identity.Name;
			OutState = Hero->GetGlideComponent()->Describe();
			OutHero = Hero;
			bFound = true;
		}
	}
	return bFound;
}

bool UBSAIPlayerSubsystem::GetGlideLineGround(float Share, float Side, FVector& OutGround, float& OutYaw, float& OutLineHeight) const
{
	if (Graph.GlidePath.Num() < 2)
	{
		return false;
	}
	FBSRoutePath Line;
	for (const FVector& Point : Graph.GlidePath)
	{
		Line.Add(Point, 0.f, false, false);
	}
	Line.Finish();
	FVector At;
	FVector Dir;
	float HalfWidth;
	bool bRide;
	Line.Sample(FMath::Clamp(Share, 0.f, 1.f) * Line.Length, At, Dir, HalfWidth, bRide);
	const FVector2D Right = RightOf(Flat(Dir));
	At += FVector(Right.X, Right.Y, 0.0) * Side;
	OutYaw = YawOf(Flat(Dir));
	OutGround = At;
	TraceGround(FVector(At.X, At.Y, At.Z), OutGround);
	// From high above too: under the line the ground may be far below it.
	FVector FromAbove;
	if (TraceGround(FVector(At.X, At.Y, At.Z - 20000.0), FromAbove) && FromAbove.Z < OutGround.Z - 100.0 && OutGround.Z > At.Z - 50.0)
	{
		OutGround = FromAbove;
	}
	OutLineHeight = static_cast<float>(At.Z - OutGround.Z);
	return true;
}

void UBSAIPlayerSubsystem::LogGliders() const
{
	int32 Carried = 0;
	int32 Jumping = 0;
	int32 Flying = 0;
	int32 Down = 0;
	int32 WingOpen = 0;
	int32 Bare = 0;
	FString Who;
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || !P.bGliding)
		{
			continue;
		}
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!Hero)
		{
			++Carried;
			continue;
		}
		const UBSGlideComponent* Glide = Hero->GetGlideComponent();
		Jumping += P.GlideStage <= 1 ? 1 : 0;
		Flying += P.GlideStage == 2 ? 1 : 0;
		Down += P.GlideStage == 3 ? 1 : 0;
		WingOpen += Glide->IsWingOpen() ? 1 : 0;
		// The thing nobody is to see: a body in the air on the line with no wing over it.
		const bool bInAir = Hero->GetCharacterMovement()->IsFalling() || Hero->GetCharacterMovement()->MovementMode == MOVE_None;
		const bool bBare = P.GlideStage == 2 && bInAir && !Glide->IsWingOpen();
		Bare += bBare ? 1 : 0;
		Who += FString::Printf(TEXT("%s%s %s %.0f m along, %.0f m over the ground, wing %s"), Who.IsEmpty() ? TEXT("") : TEXT("; "), *P.Entry.Identity.Name,
			P.GlideStage <= 1 ? TEXT("jumps") : (P.GlideStage == 2 ? TEXT("flies") : TEXT("is down")), P.PathDist / 100.f, Glide->GetHeightOverGround() / 100.f,
			Glide->IsWingOpen() ? TEXT("open") : TEXT("closed"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGliders: on the glide line now %d without a body (far from the player, carried) and %d with one: %d at the jump, %d in the air, %d down; %d wings open; in the air with no wing: %d | since the last reset: %d jumped at the Leap, %d wings opened there, %d opened in the air (he came into sight), %d put into the air (no drop), %d landed, %d ended otherwise, %d given up"),
		Carried, Jumping + Flying + Down, Jumping, Flying, Down, WingOpen, Bare, Stats.GlideJumps, Stats.GlideOpened, Stats.GlideOpenedInAir, Stats.GlideRescues, Stats.GlideLanded, Stats.GlideEndedOther, Stats.GlideGivenUp);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIGliders who: %s"), Who.IsEmpty() ? TEXT("nobody with a body") : *Who);
	if (Bare > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIGliders: NO, %d AI players are in the air on the line with no wing over them"), Bare);
	}
}

bool UBSAIPlayerSubsystem::FollowWayWaits(FBSAIPlayer& P, double RepathGap)
{
	if (P.FollowAskKey == 0)
	{
		return false;
	}
	// Another leader since he asked, or a body pushed more than 2 m from where he asked, while its search goes on or once
	// it has ended: the ask is forgotten, and a new one is due at once (the judge's third read: not the old leader's way,
	// and no waiting out the old repath's gap).
	if (P.FollowAskLeader != LeaderIdOf(P) || !P.FollowWay.IsValid() || FVector::Dist2D(P.FollowWay.Points[0].Pos, P.Pos) > 200.0)
	{
		ForgetFollowWay(P);
		P.NextRepath = Now;
		return false;
	}
	if (IsWaySearched(P.FollowAskKey))
	{
		return true;
	}
	// Its search has ended: the way he asked for, from where he asked it (he stood there).
	P.FollowAskKey = 0;
	FBSRoutePath Asked = MoveTemp(P.FollowWay);
	P.FollowWay = FBSRoutePath();
	P.FollowAskLeader = INDEX_NONE;
	FBSRoutePath WayWas = P.Path;
	const float DistWas = P.PathDist;
	const FVector Kept = P.Target;
	P.Path = Asked;
	P.PathDist = 0.f;
	bWayWaitAsked = false;
	OpenWays(P);
	P.Target = Kept;   // (a follower's point is his slot; only his way is bent or ends at a wall)
	if (bWayWaitAsked)
	{
		// A later stretch of it needs a search of its own: he stands on.
		bWayWaitAsked = false;
		P.Path = MoveTemp(WayWas);
		P.PathDist = DistWas;
		P.FollowAskKey = WayAskedKey;
		P.FollowWay = MoveTemp(Asked);
		P.FollowAskLeader = LeaderIdOf(P);
		return true;
	}
	FollowWaitWorst = FMath::Max(FollowWaitWorst, Now - P.FollowAskSince);
	P.NextRepath = Now + RepathGap;
	return false;
}

void UBSAIPlayerSubsystem::ForgetFollowWay(FBSAIPlayer& P)
{
	// (An ask forgotten while its search went on still counts in the longest wait, and a new one is due at once; the judge's
	// fourth read. Only a spread search leaves an ask going on.)
	if (P.FollowAskKey != 0)
	{
		FollowWaitWorst = FMath::Max(FollowWaitWorst, Now - P.FollowAskSince);
		P.NextRepath = FMath::Min(P.NextRepath, Now);
	}
	if (P.FollowAskKey != 0 || P.FollowWay.IsValid())
	{
		P.FollowAskKey = 0;
		P.FollowWay = FBSRoutePath();
	}
	P.FollowAskLeader = INDEX_NONE;
}
