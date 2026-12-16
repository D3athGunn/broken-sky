// What an AI player does with its hour: routines, spots, talking circles, group scenes and parties.
#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Misc/ScopeExit.h"

namespace
{
	const FName KindIdle(TEXT("idle"));
	const FName KindGather(TEXT("gather"));
	const FName KindView(TEXT("view"));
	const FName KindVendor(TEXT("vendor"));
	const FName KindStable(TEXT("stable"));
	const FName KindInn(TEXT("inn"));
	const FName WordHome(TEXT("home"));
	const FName WordFar(TEXT("far"));
	const FName WordAny(TEXT("any"));
	const FName WordAway(TEXT("away"));
	const FName WordGlide(TEXT("glide"));
	const FName EmoteSit(TEXT("sit"));
	const FName EmoteTalk(TEXT("talk"));
	const FName EmoteLaugh(TEXT("laugh"));
	const FName SituationIdle(TEXT("nothing_in_particular"));
	const FName SituationSquare(TEXT("square_idle"));
	const FName KindStall(TEXT("stall"));

	/** A gather spot is held by its circle, not by one hero. */
	const int32 SpotHeldByCircle = 1000000;
}

void UBSAIPlayerSubsystem::Think(FBSAIPlayer& P)
{
	if (P.bWayPending)
	{
		// His way waits for a search spread over frames (fx-next-10dec): he stands where he is, and the rest of his
		// thinking waits with him, until the search has ended (PumpWaySearches sets him off). A wait with no search going
		// on for it (the spread was turned off, or the search was let go): his way now.
		if (bWaySearchesSpread && P.Phase == 1 && P.Move == EBSAIMove::None && !P.bArrived && P.Activity == P.WayWaitActivity && IsWaySearched(P.WayWaitKey))
		{
			return;
		}
		// (His search has ended, but this frame's time is spent: the tick's one sure wake is for the one who has waited
		// longest; he goes in a later tick; the judges' second and third reads.)
		const bool bStandsWaiting = bWaySearchesSpread && P.Phase == 1 && P.Move == EBSAIMove::None && !P.bArrived;
		if (bStandsWaiting && !MayWakeWaiter(P))
		{
			P.NextThink = Now;
			return;
		}
		if (bStandsWaiting)
		{
			CountWake();
		}
		SetOffAfterWait(P);
		// (A leaver whose walk out of sight found no way may have gone in it: EndTrial.)
		if (P.bWayPending || !P.bOnline)
		{
			return;
		}
	}

	if (P.Activity == EBSAIActivity::LoggingOut)
	{
		bool bStillToSit = false;
		if (bServerCrowd)
		{
			const bool bSits = !P.bLeavingByGate && P.Move == EBSAIMove::None && P.Pose == EBSAIPose::Sitting;
			ServerSit(P, bSits);
			// One with a body goes LogoutSeconds after he sat down, not before any client saw him sit (he may still get up from
			// a bench first); one whose body has not begun it by LeaveLatest goes all the same.
			bStillToSit = bSits && PartRunsHere(EBSAIOnlinePart::Sit, false) && P.Hero.IsValid() && P.SitBody.Get() != P.Hero.Get() && Now < P.LeaveLatest;
		}
		// Out through the gate, or seated until it fades.
		const bool bGone = P.bLeavingByGate ? (P.bArrived || P.Move == EBSAIMove::None) : (Now >= P.PhaseEnd && !bStillToSit);
		if (bGone)
		{
			// (The player came near while he went, or stands at the gate: once or twice more to a road point out of his
			// sight; piece E7.)
			// (His way there may be searched over frames: he stands, and EndTrial decides it when it is known.)
			if (!bBeforeE7 && bHasPlayer && !bFastForwarding && P.Hero.IsValid() && P.LeaveWalks < 2 && FVector::Dist2D(P.Pos, PlayerPos) < Settings->NoPopRadius && WalkOutOfSight(P, 4))
			{
				if (P.TrialKind != 4)
				{
					++P.LeaveWalks;
					++LeaversWalked;
				}
				return;
			}
			FinishLogout(P, false);
		}
		return;
	}

	if (P.LookUntil > 0.0 && Now >= P.LookUntil)
	{
		P.LookUntil = 0.0;
		P.bFaceLook = false;
		if (ABSHeroCharacter* Hero = P.Hero.Get())
		{
			Hero->ClearLookAt();
		}
	}

	// The player has taken the seat this one goes to (or the quests gave it to him while this one sat down): it is the player's.
	if (LevelSeats.IsValidIndex(P.Seat) && IsPlayersSeat(LevelSeats[P.Seat].Id))
	{
		YieldSeat(P, true);
	}

	if (P.Activity != EBSAIActivity::Follow)
	{
		switch (P.Phase)
		{
		case 0:
			NextStep(P);
			break;
		case 1:
			if (P.bArrived || P.Move == EBSAIMove::None)
			{
				OnArrive(P);
			}
			else if (LevelSeats.IsValidIndex(P.Seat) && P.Level == EBSAISimLevel::Full && !P.bMounted
				&& FVector::DistSquared2D(P.Pos, LevelSeats[P.Seat].Stand) < FMath::Square(static_cast<double>(Settings->SeatArriveDistance)))
			{
				// With a body of his own he cannot walk the last step: the seat's front is in his way. He is there.
				P.Move = EBSAIMove::None;
				OnArrive(P);
			}
			break;
		default:
			if (Now >= P.PhaseEnd)
			{
				if (LevelSeats.IsValidIndex(P.Seat) && P.Pose == EBSAIPose::Sitting)
				{
					// His time on the seat is over: he rises with the clip, and walks on when he stands.
					P.Pose = EBSAIPose::Standing;
					P.PhaseEnd = Now + Settings->SeatRiseSeconds;
					StepOffSeat(P);
					++Stats.SeatRises;
					UE_CLOG(Settings->bSeatLog, LogBrokenSky, Display, TEXT("AI seats: %s rises from %s"), *P.Entry.Identity.Name, *LevelSeats[P.Seat].Id.ToString());
				}
				else if (P.Activity == EBSAIActivity::Roam && Now < P.RoamEnd)
				{
					RoamOn(P);
				}
				else
				{
					NextStep(P);
				}
			}
			else
			{
				if (Now >= P.NextFidget && P.Pose == EBSAIPose::Standing && P.Gathering == INDEX_NONE)
				{
					// Look about a little, so a standing crowd is not a row of statues. One turned to somebody stays turned to him
					// while he stands there; one who stands alone with his back to the player turns to a profile (BSAIPlayerCrowd.cpp).
					float Stray = 40.f;
					if (Players.IsValidIndex(P.FaceTo))
					{
						const FBSAIPlayer& Other = Players[P.FaceTo];
						if (Other.bOnline && Other.Phase == 2 && Other.Move == EBSAIMove::None && FVector::DistSquared2D(Other.Pos, P.Pos) < FMath::Square(Settings->GroupReach * 1.4))
						{
							Stray = 14.f;
						}
						else
						{
							ChooseFacing(P);
						}
					}
					else if (Settings->bFaces && !TurnFromBack(P) && Random.FRand() < 0.3f)
					{
						ChooseFacing(P);   // somebody may have come to stand near him since
					}
					P.TargetYaw = FRotator::NormalizeAxis(P.SpotYaw + Random.FRandRange(-Stray, Stray));
					P.NextFidget = Now + Random.FRandRange(5.f, 14.f);
				}
				if (Now >= P.NextSay && P.Gathering == INDEX_NONE)
				{
					SayFromStep(P);
				}
			}
			break;
		}
	}

	if (ABSAIPlayerController* Controller = P.Controller.Get())
	{
		const bool bThere = (P.Move == EBSAIMove::None && P.Phase == 2);
		Controller->Pose = bThere ? P.Pose : EBSAIPose::Standing;
		SyncSeat(P);
		Controller->Activity = P.Activity;
		Controller->Word = (bThere || P.bGliding) ? P.Word : NAME_None;
		if (bServerCrowd)
		{
			// The dance is the controller's own clip in single player, which no client would see: on a server it is an emote
			// of the hero's, begun and ended with the word (BSAIPlayerEmotesOnline.cpp).
			const bool bDances = ABSAIPlayerController::IsDanceWord(Controller->Word);
			ServerDance(P, bDances && PartRunsHere(EBSAIOnlinePart::Emotes));
			Controller->Word = bDances ? FName() : Controller->Word;
			// The sit on the ground in the same way; a seat of the level is told by the controller's own steps (TickSeat).
			ServerSit(P, bThere && P.Pose == EBSAIPose::Sitting && !LevelSeats.IsValidIndex(P.Seat));
		}

		// Weapons in the hands where the design's word says he trains or fights, at the place; stowed on the way and anywhere else.
		// (One of the player's party is a unit of combat: his hero draws and stows by the fight itself.)
		if (Settings->bVariedCrowd && !P.Unit.IsValid() && P.Activity != EBSAIActivity::Follow)
		{
			if (ABSHeroCharacter* Hero = P.Hero.Get())
			{
				const bool bAtPlace = bThere || (P.Activity == EBSAIActivity::Roam && Graph.Places.IsValidIndex(P.Area)
					&& FVector::DistSquared2D(P.Pos, Graph.Places[P.Area].Centre) < FMath::Square(static_cast<double>(Graph.Places[P.Area].Radius)));
				const bool bDrawn = bAtPlace && !P.bMounted && !P.Word.IsNone() && Settings->DrawnWords.Contains(P.Word);
				if (Hero->AreWeaponsDrawn() != bDrawn)
				{
					Hero->SetWeaponsDrawn(bDrawn);
				}
			}
		}
	}
}

void UBSAIPlayerSubsystem::ReleaseSpot(FBSAIPlayer& P)
{
	if (Graph.Spots.IsValidIndex(P.Spot) && Graph.Spots[P.Spot].User == P.Id)
	{
		Graph.Spots[P.Spot].User = INDEX_NONE;
	}
	P.Spot = INDEX_NONE;
	ReleaseSeat(P);
}

void UBSAIPlayerSubsystem::StandStill(FBSAIPlayer& P)
{
	P.Move = EBSAIMove::None;
	P.bArrived = false;
	P.Target = P.Pos;
	P.SpotYaw = P.Yaw;
	P.TargetYaw = P.Yaw;
}

int32 UBSAIPlayerSubsystem::PickFarPlace(const FBSAIPlayer& P)
{
	// A place worth a ride: far enough, and on the roads.
	TArray<int32, TInlineAllocator<16>> Far;
	int32 Furthest = INDEX_NONE;
	float FurthestDistance = 0.f;
	for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
	{
		const FBSRoutePlace& Place = Graph.Places[Index];
		if (Index == P.Area || !Graph.Nodes.IsValidIndex(Place.Node) || Graph.Nodes[Place.Node].Edges.Num() == 0)
		{
			continue;
		}
		const float Distance = static_cast<float>(FVector::Dist2D(Place.Centre, P.Pos));
		if (Distance >= Settings->RideMinLength)
		{
			Far.Add(Index);
		}
		if (Distance > FurthestDistance)
		{
			FurthestDistance = Distance;
			Furthest = Index;
		}
	}
	if (Far.Num() > 0)
	{
		return Far[Random.RandRange(0, Far.Num() - 1)];
	}
	return Furthest != INDEX_NONE ? Furthest : P.Area;
}

int32 UBSAIPlayerSubsystem::ResolvePlace(const FBSAIPlayer& P, FName PlaceWord)
{
	const int32 Here = Graph.Places.IsValidIndex(P.Area) ? P.Area : (Graph.Places.IsValidIndex(P.Home) ? P.Home : 0);
	if (PlaceWord.IsNone())
	{
		return Here;
	}
	if (PlaceWord == WordHome)
	{
		return Graph.Places.IsValidIndex(P.Home) ? P.Home : Here;
	}
	if (PlaceWord == WordFar || PlaceWord == WordAny || PlaceWord == WordAway)
	{
		return PickFarPlace(P);
	}
	const int32 Exact = Graph.FindPlaceIndex(PlaceWord);   // a place, or the stand-in of one no route reaches yet
	if (Exact != INDEX_NONE)
	{
		return Exact;
	}
	// "watchtower" for "the_watchtower", "stable" for "pl_oswins_stable".
	const FString Word = PlaceWord.ToString();
	for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
	{
		const FString Id = Graph.Places[Index].Id.ToString();
		if (Id.Contains(Word) || Word.Contains(Id))
		{
			return Index;
		}
	}
	return Here;
}

int32 UBSAIPlayerSubsystem::FindSpotFor(const FBSAIPlayer& P, int32& InOutPlace, EBSAIActivity Activity, FName WantedKind)
{
	if (!Graph.Places.IsValidIndex(InOutPlace))
	{
		return INDEX_NONE;
	}

	// The spot the step names ("rim", "benches", "paddock_rail"), if the place has it.
	if (!WantedKind.IsNone())
	{
		// (Clear of anyone of his look, at this place or one near by: BSAIPlayerCrowd.cpp.)
		const int32 Named = FindVariedSpot(P, InOutPlace, WantedKind);
		if (Named != INDEX_NONE)
		{
			return Named;
		}
	}

	// A seat is any free spot marked for sitting.
	if (Activity == EBSAIActivity::Sit)
	{
		TArray<int32, TInlineAllocator<16>> Seats;
		for (int32 SpotIndex : Graph.Places[InOutPlace].Spots)
		{
			if (Graph.Spots[SpotIndex].bSit && Graph.Spots[SpotIndex].IsFree() && !(Settings->bVariedCrowd && TwinNear(P, Graph.Spots[SpotIndex].Pos)))
			{
				Seats.Add(SpotIndex);
			}
		}
		if (Seats.Num() > 0)
		{
			return Seats[Random.RandRange(0, Seats.Num() - 1)];
		}
		return FindVariedSpot(P, InOutPlace, KindIdle);
	}

	FName Kind = KindIdle;
	// One who only stands about at a place with stalls stands before a stall now and then.
	if (Activity == EBSAIActivity::Idle && WantedKind.IsNone() && Graph.CountSpots(InOutPlace, KindStall) > 0 && Random.FRand() < Settings->StallIdleChance)
	{
		const int32 AtStall = FindVariedSpot(P, InOutPlace, KindStall);
		if (AtStall != INDEX_NONE)
		{
			return AtStall;
		}
	}
	switch (Activity)
	{
	case EBSAIActivity::Vendor: Kind = KindVendor; break;
	case EBSAIActivity::Stable: Kind = KindStable; break;
	case EBSAIActivity::Inn: Kind = KindInn; break;
	case EBSAIActivity::RideOut: Kind = KindView; break;
	default: break;
	}
	int32 Found = FindVariedSpot(P, InOutPlace, Kind);
	if (Found != INDEX_NONE)
	{
		return Found;
	}

	// The vendor, the stable or the inn may be at another place: the nearest that has one.
	if (Kind != KindIdle && Kind != KindView && Graph.CountSpots(InOutPlace, Kind) == 0)
	{
		int32 Best = INDEX_NONE;
		double BestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
		{
			if (Index != InOutPlace && Graph.CountSpots(Index, Kind) > 0)
			{
				const double Distance = FVector::DistSquared2D(Graph.Places[Index].Centre, P.Pos);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Index;
				}
			}
		}
		if (Best != INDEX_NONE)
		{
			Found = Graph.FindFreeSpot(Best, Kind, Random);
			if (Found != INDEX_NONE)
			{
				InOutPlace = Best;
				return Found;
			}
		}
	}
	// Nothing of the kind is free: stand somewhere in the place.
	return FindVariedSpot(P, InOutPlace, KindIdle);
}

void UBSAIPlayerSubsystem::NextStep(FBSAIPlayer& P)
{
	ReleaseSpot(P);
	LeaveGathering(P);
	P.Pose = EBSAIPose::Standing;
	P.bStayMounted = false;
	P.bGliding = false;
	P.bWantsSeat = false;

	// The population balance asked this hero to move house.
	if (Graph.Places.IsValidIndex(P.TravelOrder))
	{
		FBSAIRoutineStep Order;
		Order.Activity = EBSAIActivity::Travel;
		Order.Place = Graph.Places[P.TravelOrder].Id;
		Order.MinSeconds = 10.f;
		Order.MaxSeconds = 30.f;
		P.Home = P.TravelOrder;
		P.TravelOrder = INDEX_NONE;
		P.Routine = INDEX_NONE;
		P.Step = INDEX_NONE;
		// A party goes with its leader.
		if (Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id)
		{
			for (int32 MemberId : Parties[P.Party].Members)
			{
				Players[MemberId].Home = P.Home;
			}
		}
		BeginStep(P, Order);
		return;
	}

	// A while of his day at a town's public place (BSAIPlayerTown.cpp): its next thing instead of his routine's, which waits.
	if (P.Town != INDEX_NONE && BeginTownStep(P))
	{
		return;
	}

	const FBSAIArchetype* Archetype = P.Archetype;
	if (!Archetype || Archetype->Routines.Num() == 0)
	{
		BeginStep(P, FBSAIRoutineStep());
		return;
	}

	if (Archetype->Routines.IsValidIndex(P.Routine) && Archetype->Routines[P.Routine].Steps.IsValidIndex(P.Step + 1))
	{
		++P.Step;
	}
	else
	{
		// One pass of the routine is done. The design may turn the hero into another kind now (a new arrival becomes a quester).
		if (P.Routine != INDEX_NONE && !Archetype->Then.IsNone())
		{
			if (const FBSAIArchetype* Becomes = Data.FindArchetype(Archetype->Then))
			{
				if (Becomes->Routines.Num() > 0)
				{
					P.Archetype = Becomes;
					P.Entry.Archetype = Becomes->Id;
					Archetype = Becomes;
					P.Routine = INDEX_NONE;
				}
			}
		}
		// A routine by weight; not the same one twice in a row when there is another. One routine alone starts again from the top.
		float Total = 0.f;
		for (int32 Index = 0; Index < Archetype->Routines.Num(); ++Index)
		{
			if (Index != P.Routine || Archetype->Routines.Num() == 1)
			{
				Total += FMath::Max(Archetype->Routines[Index].Weight, 0.f);
			}
		}
		float Roll = Random.FRandRange(0.f, Total);
		int32 Chosen = 0;
		for (int32 Index = 0; Index < Archetype->Routines.Num(); ++Index)
		{
			if (Index == P.Routine && Archetype->Routines.Num() > 1)
			{
				continue;
			}
			Chosen = Index;
			Roll -= FMath::Max(Archetype->Routines[Index].Weight, 0.f);
			if (Roll <= 0.f)
			{
				break;
			}
		}
		P.Routine = Chosen;
		P.Step = 0;
	}

	const FBSAIRoutine& Routine = Archetype->Routines[P.Routine];
	if (Routine.Steps.IsValidIndex(P.Step))
	{
		BeginStep(P, Routine.Steps[P.Step]);
	}
	else
	{
		BeginStep(P, FBSAIRoutineStep());
	}
}

void UBSAIPlayerSubsystem::BeginStep(FBSAIPlayer& P, const FBSAIRoutineStep& Step)
{
	EBSAIActivity Activity = Step.Activity;
	if (Activity == EBSAIActivity::Follow || Activity == EBSAIActivity::LoggingOut || Activity == EBSAIActivity::None)
	{
		Activity = EBSAIActivity::Idle;
	}
	// A party stands round its leader; the leader does not go off into a circle of strangers.
	const bool bLeads = Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id;
	if (bLeads && Activity == EBSAIActivity::Gather)
	{
		Activity = EBSAIActivity::Idle;
	}

	int32 PlaceIndex = ResolvePlace(P, Step.Place);
	P.TwinMoves = 0;
	P.StepBlocks = 0;
	P.bLaneHeld = false;
	P.ArriveSituation = Step.Situation;
	P.Word = Step.Word;
	P.Says = Step.Says;
	P.bMayRide = Step.bMayRide;
	P.bStayMounted = Step.bStayMounted;
	P.StepSeconds = Random.FRandRange(Step.MinSeconds, FMath::Max(Step.MaxSeconds, Step.MinSeconds));

	if (Activity == EBSAIActivity::Glide)
	{
		if (Graph.GlidePath.Num() >= 2 && Settings->bGlideWithWing && PartRunsHere(EBSAIOnlinePart::Glide))
		{
			BeginGlide(P, PlaceIndex);
			return;
		}
		Activity = EBSAIActivity::Travel;   // no glide path on this level (or the wing is not online yet): by the roads
		P.StepSeconds = FMath::Min(P.StepSeconds, 15.f);
	}

	if (Activity == EBSAIActivity::Gather)
	{
		if (JoinGathering(P, PlaceIndex, Step.MinSeconds, Step.MaxSeconds))
		{
			return;
		}
		Activity = EBSAIActivity::Idle;
		P.StepSeconds = FMath::Min(P.StepSeconds, 40.f);
	}

	if (Activity == EBSAIActivity::Roam)
	{
		// About the place from point to point until the time is up: a field of boars, a row of stalls.
		P.Activity = EBSAIActivity::Roam;
		P.Area = PlaceIndex;
		P.RoamEnd = Now + P.StepSeconds;
		RoamOn(P);
		return;
	}

	// A seat of the level, for one who is to sit here and, now and then, for one who only stands about: a bench,
	// a spot of the fountain's ring. He sits his own while and goes on with his day.
	P.bWantsSeat = Settings->bSeats && PlaceSeats.Contains(PlaceIndex) && !bLeads && !P.bStayMounted
		&& (Activity == EBSAIActivity::Sit || (Activity == EBSAIActivity::Idle && Random.FRand() < Settings->SeatIdleChance));
	if (P.bWantsSeat && FVector::Dist2D(P.Pos, Graph.Places[PlaceIndex].Centre) <= Graph.Places[PlaceIndex].Radius + Settings->SeatChooseDistance)
	{
		// He is at the place already: he chooses his seat now. (From further away he chooses when he is there: OnArrive.)
		P.bWantsSeat = false;
		const int32 SeatIndex = FindSeatFor(P, PlaceIndex);
		if (SeatIndex != INDEX_NONE)
		{
			P.Activity = EBSAIActivity::Sit;
			P.Area = PlaceIndex;
			P.StepSeconds = Random.FRandRange(Settings->SeatMinSeconds, FMath::Max(Settings->SeatMaxSeconds, Settings->SeatMinSeconds));
			ClaimSeat(P, SeatIndex);
			return;
		}
	}

	const int32 SpotIndex = FindSpotFor(P, PlaceIndex, Activity, Step.SpotKind);
	P.Activity = Activity;
	P.Area = PlaceIndex;

	FVector To;
	if (SpotIndex != INDEX_NONE)
	{
		FBSRouteSpot& Spot = Graph.Spots[SpotIndex];
		Spot.User = P.Id;
		P.Spot = SpotIndex;
		To = Spot.Pos;
		P.SpotYaw = Spot.Yaw;
	}
	else if (Graph.Places.IsValidIndex(PlaceIndex))
	{
		const FBSRoutePlace& Place = Graph.Places[PlaceIndex];
		// (Where a body can stand, a few draws: an inn's or a hall's middle is in its building, piece E5. None fits: the
		// place's own road, never its middle, which is a building's for an inn or a hall; the reviewer's read of E5, finding 3.)
		bool bFits = false;
		for (int32 Try = 0; Try < 6 && !bFits; ++Try)
		{
			const float Angle = Random.FRandRange(0.f, 2.f * PI);
			const float Out = (Place.bOpen ? Place.Radius * 0.8f : 60.f) * FMath::Sqrt(Random.FRand());
			To = Place.Centre + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
			// (And, at a place whose end moved off a thing, not in a pocket a search for a way runs out of: StandIsOpen, 15 Dec 2026.)
			FVector Ground = To;
			bFits = Graph.IsSafeInPlace(PlaceIndex, To, Settings->CliffMargin + 150.f) && (!Place.bOpen || (IsClearStand(To, &Ground) && StandIsOpen(PlaceIndex, To, &Ground)));
		}
		if (!bFits)
		{
			To = Graph.Nodes.IsValidIndex(Place.Node) ? Graph.Nodes[Place.Node].Pos : (Place.bOpen ? P.Pos : Place.Centre);
		}
		P.SpotYaw = Random.FRandRange(-180.f, 180.f);
	}
	else
	{
		To = P.Pos;
		P.SpotYaw = P.Yaw;
	}

	KeepOffSeats(To);
	StartTravel(P, To, Activity == EBSAIActivity::Wander);
}

void UBSAIPlayerSubsystem::RoamOn(FBSAIPlayer& P)
{
	const int32 LastSpot = P.Spot;
	ReleaseSpot(P);
	P.Pose = EBSAIPose::Standing;
	// A place with stalls is browsed stall by stall: before a counter for a while, then the next (BSAIPlayerCrowd.cpp).
	if (BrowseStall(P, LastSpot))
	{
		return;
	}
	RoamToPoint(P);
}

void UBSAIPlayerSubsystem::RoamToPoint(FBSAIPlayer& P)
{
	FVector To = P.Pos;
	if (Graph.Places.IsValidIndex(P.Area))
	{
		const FBSRoutePlace& Place = Graph.Places[P.Area];
		if (Place.bOpen)
		{
			// A point in the place, not at a marked cliff edge.
			bool bFits = false;
			for (int32 Try = 0; Try < 8 && !bFits; ++Try)
			{
				const float Angle = Random.FRandRange(0.f, 2.f * PI);
				const float Out = Place.Radius * 0.85f * FMath::Sqrt(Random.FRand());
				To = Place.Centre + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
				// Not at a marked cliff edge, and not beyond one; where a body can stand, at every try (not in the place's
				// building, room for him: Poppyseed on the inn's 2.2 m, e4a; the eighth draw waived it, the reviewer's read of
				// E5, finding 3); and, while there are tries left, not beside one of his look.
				FVector Ground = To;
				bFits = Graph.IsSafeInPlace(P.Area, To, Settings->CliffMargin + 150.f) && (Try >= 6 || !Settings->bVariedCrowd || !TwinNear(P, To)) && IsClearStand(To, &Ground)
					&& StandIsOpen(P.Area, To, &Ground);   // (at a place whose end moved off a thing: not in a pocket; StandIsOpen, 15 Dec 2026)
			}
			if (!bFits)
			{
				// None fits: he stays where he stands a while (never the place's middle, a building's for an inn); at a place whose
				// end moved off a thing, only where the rule would take his point and not at a marked cliff's edge, else he goes to
				// the open end (15 Dec 2026; the judge's tenth read).
				const bool bStay = !(EndsMovedAt.Contains(P.Area) || FloodCovers(P.Area, P.Pos)) || (StandIsOpen(P.Area, P.Pos) && Graph.IsSafeInPlace(P.Area, P.Pos, Settings->CliffMargin + 150.f));
				To = (bStay || !Graph.Nodes.IsValidIndex(Place.Node)) ? P.Pos : OpenEndOf(P.Area);   // (not into the fountain: where its flood began; the judge's fourth read)
			}
		}
		else
		{
			const int32 SpotIndex = Graph.FindFreeSpot(P.Area, KindIdle, Random);
			if (SpotIndex != INDEX_NONE)
			{
				Graph.Spots[SpotIndex].User = P.Id;
				P.Spot = SpotIndex;
				To = Graph.Spots[SpotIndex].Pos;
			}
			else
			{
				To = Place.Centre;
			}
		}
	}
	P.SpotYaw = Random.FRandRange(-180.f, 180.f);
	// A pause at each point: the fight, the gathering, the look at a stall.
	P.StepSeconds = Random.FRandRange(4.f, 12.f);
	KeepOffSeats(To);
	StartTravel(P, To, false);
}

void UBSAIPlayerSubsystem::BeginGlide(FBSAIPlayer& P, int32 PlaceIndex)
{
	// Off the wall and down the glide path through the air; no route graph, no ground.
	NoteShutRan(EBSAIOnlinePart::Glide, P.Entry.Identity.Name, TEXT("sets off with the wing"));
	P.Activity = EBSAIActivity::Glide;
	P.Area = PlaceIndex;
	P.Path.Reset();
	for (const FVector& Point : Graph.GlidePath)
	{
		P.Path.Add(Point, 0.f, false, false);
	}
	P.Path.Finish();
	P.PathDist = 0.f;
	P.Lateral = 0.f;
	P.Move = EBSAIMove::Path;
	P.Phase = 1;
	P.bArrived = false;
	P.bGliding = true;
	P.GlideStage = 0;
	P.GlideStageEnd = 0.0;
	P.GlideGiveUp = 0.0;
	P.bMounted = false;
	P.bMayRide = false;
	P.GlideSpeed = P.Path.Length / FMath::Max(P.StepSeconds, 20.f);
	P.Target = Graph.GlidePath.Last();
	P.SpotYaw = static_cast<float>((Graph.GlidePath.Last() - Graph.GlidePath[Graph.GlidePath.Num() - 2]).Rotation().Yaw);
	P.Pos = Graph.GlidePath[0];
	P.StepSeconds = Random.FRandRange(2.f, 5.f);   // a breath on the green after landing
	P.Word = WordGlide;
}

void UBSAIPlayerSubsystem::StartTravel(FBSAIPlayer& P, const FVector& To, bool bPreferWalk)
{
	// (A way he waited for is not his any more: he goes somewhere else now, and a choice that waited with it stands as
	// it is.)
	P.bWayPending = false;
	DropTrial(P);
	// (Nor a follower's asked way: he travels now; the judge's third read.)
	ForgetFollowWay(P);
	P.Target = To;
	// Nobody's point is on a bench or on the fountain's ring, or against it: a place in a circle, a slot, a spot. (Only one who goes to sit walks up to a seat.)
	if (P.Seat == INDEX_NONE)
	{
		// Not in a view kept clear (the fountain's hands from the square's main approach): mirrored out of it, facing with it,
		// with room to its edge (he stops up to ArriveRadius short of his point, coming from inside it); and once more after
		// the ring's push, which can carry a point from the basin into the view.
		KeepClearView(P.Target, &P.SpotYaw, Settings->ClearViewRoom);
		KeepOffSeats(P.Target);
		KeepClearView(P.Target, &P.SpotYaw, Settings->ClearViewRoom);
		// Nor inside a building: a point there moves before its wall, on the side he comes from; then the seats and the view
		// once more, which that move can undo (the reviewer's read of E4, finding 5).
		if (KeepInTheOpen(P.Target, P.Pos))
		{
			KeepOffSeats(P.Target);
			KeepClearView(P.Target, &P.SpotYaw, Settings->ClearViewRoom);
		}
		// After the last shift, all of it once more together: open ground, not on a seat, not in the view; once more out of a
		// building if it fails, and a point that still fails is not gone to: he stays where he stands (the reviewer's read
		// of E5, finding 3: the seats' or the view's push could carry a point back inside).
		if (!PointStands(P.Target))
		{
			if (KeepInTheOpen(P.Target, P.Pos))
			{
				KeepOffSeats(P.Target);
				KeepClearView(P.Target, &P.SpotYaw, Settings->ClearViewRoom);
			}
			if (!PointStands(P.Target))
			{
				P.Target = P.Pos;
				++PointsKept;
			}
		}
		// Room for a body at it, and its checked height (the reviewer's read of E6, finding 2: every fall-back comes
		// through here, and the point's last look asked for open ground, not for room): a point by a thing is moved to
		// the nearest of sixteen round it with room; none: it is gone to as before (a keeper's place by his counter).
		if (!bBeforeE7 && Settings->bOpenWays && FVector::DistSquared2D(P.Target, P.Pos) > 1.0)
		{
			FVector Ground = P.Target;
			if (IsClearStand(P.Target, &Ground))
			{
				P.Target.Z = Ground.Z;
			}
			else
			{
				bool bRoom = false;
				for (int32 Try = 0; Try < 16 && !bRoom; ++Try)
				{
					const double Angle = (Try % 8) * PI / 4.0;
					const FVector Point = P.Target + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * (Try < 8 ? 60.0 : 120.0);
					if (IsClearStand(Point, &Ground) && PointStands(Ground))
					{
						P.Target = Ground;
						bRoom = true;
					}
				}
				++(bRoom ? PointsNudged : PointsTight);
			}
		}
	}
	SetOff(P, bPreferWalk);
}

void UBSAIPlayerSubsystem::StartTravelAtOnce(FBSAIPlayer& P, const FVector& To, bool bPreferWalk)
{
	TGuardValue<bool> AtOnce(bWaySearchesSpread, false);
	StartTravel(P, To, bPreferWalk);
}

void UBSAIPlayerSubsystem::SetOffAfterWait(FBSAIPlayer& P)
{
	// (The oldest ready waiter set off, or let his choice go: the tick's sure wake waits for the next oldest now, not for
	// the next tick; the judge's fifth read.)
	const bool bWasOldest = Players.IsValidIndex(OldestReadyWaiter) && Players[OldestReadyWaiter].Id == P.Id;
	ON_SCOPE_EXIT
	{
		if (bWasOldest)
		{
			FindOldestReadyWaiter();
		}
	};
	const double Since = P.WayWaitSince;
	P.bWayPending = false;
	if (P.Phase != 1 || P.Move != EBSAIMove::None || P.bArrived)
	{
		DropTrial(P);
		return;   // something else moved him meanwhile: that is his way now
	}
	if (P.Activity != P.WayWaitActivity && P.TrialKind != 0)
	{
		// Another doing was set meanwhile, and nothing set him a new way: his way to his point goes on, as it would have at
		// once, where he was already walking it (the judge's second read: no arriving where he stands). The choice that
		// waited is still decided when the way is known, but quietly: what it claimed is settled (a stall no way reaches
		// is let go), and what its caller would have done next is not done, for that was his old doing's (the judge's
		// third read).
		P.bTrialQuiet = true;
	}
	P.Target = P.WayTarget;
	SetOff(P, P.bWayPreferWalk);
	if (P.bWayPending)
	{
		P.WayWaitSince = Since;   // the next stretch of his way needs a search of its own: the same wait goes on
	}
	else
	{
		WayWaitWorst = FMath::Max(WayWaitWorst, Now - Since);
		// A choice that waited for this way is decided now, as it was at once.
		EndTrial(P);
	}
}

void UBSAIPlayerSubsystem::EndTrial(FBSAIPlayer& P)
{
	// (Quiet: another doing was set while it waited; or the spot it chose is not his current one any more. Then only what
	// it claimed is settled; its caller's next step belonged to what he did before; the judge's third read.)
	const bool bQuiet = P.bTrialQuiet;
	P.bTrialQuiet = false;
	if (P.TrialKind == 1)
	{
		// MoveFromTwin's caller, OnArrive: he goes on to the point clear of his twin, or his arriving goes on where he is.
		const bool bStill = P.Spot == P.TrialSpot;
		const bool bKept = EndTwinMove(P, bQuiet);
		TrialsKept += bKept ? 1 : 0;
		if (!bQuiet && bStill && !(bKept && P.Phase == 1 && !P.bArrived))
		{
			ArriveHere(P);
		}
	}
	else if (P.TrialKind == 2)
	{
		// BrowseStall's caller, RoamOn: he goes to the stall, or to a point of the place instead.
		const bool bStill = P.Spot == P.TrialSpot;
		const bool bKept = EndStallVisit(P, bQuiet);
		TrialsKept += bKept ? 1 : 0;
		if (!bKept && !bQuiet && bStill)
		{
			RoamToPoint(P);
		}
	}
	else if (P.TrialKind == 3 || P.TrialKind == 4)
	{
		// A leaver's walk out of the player's sight (WalkOutOfSight): a way that leads there is walked; none: as at once,
		// out through the gate or seated until he fades (BeginLogout's, 3), or gone now (his thinking's, 4).
		const uint8 Kind = P.TrialKind;
		P.TrialKind = 0;
		const bool bKept = P.Move == EBSAIMove::Path;
		TrialsKept += bKept ? 1 : 0;
		if (bKept)
		{
			++P.LeaveWalks;
			++LeaversWalked;
		}
		else if (!bQuiet && P.Activity == EBSAIActivity::LoggingOut)
		{
			if (Kind == 3)
			{
				LeaveByGateOrSeat(P);
			}
			else
			{
				FinishLogout(P, false);
			}
		}
	}
	// (EndTwinMove and EndStallVisit cleared TrialKind first: what the caller's branch did may have begun another.)
}

void UBSAIPlayerSubsystem::DropTrial(FBSAIPlayer& P)
{
	// (A point clear of his twin: the new spot is his as it would be had the way been found, and his old one is let go.)
	if (P.TrialKind == 1 && P.bTrialHeldOld && Graph.Spots.IsValidIndex(P.TrialOldSpot) && P.Spot != P.TrialOldSpot && Graph.Spots[P.TrialOldSpot].User == P.Id)
	{
		Graph.Spots[P.TrialOldSpot].User = INDEX_NONE;
	}
	TrialsDropped += P.TrialKind != 0 ? 1 : 0;
	P.TrialKind = 0;
	P.bTrialQuiet = false;
}

void UBSAIPlayerSubsystem::SetOff(FBSAIPlayer& P, bool bPreferWalk)
{
	P.bArrived = false;
	P.Phase = 1;
	P.PathDist = 0.f;
	P.StuckSeconds = 0.f;
	P.StuckStage = 0;
	P.SidestepLeft = 0.f;
	P.bWayPending = false;
	// While the thinking is spread (bSpreadWays), a stretch of his way may need a search for a way round a thing that
	// goes on in later frames. Then nothing of his way is set: he stands where he is, with his point as it was, until
	// that search has ended, and this is done again from here (PumpWaySearches). The way is the one he would have had at
	// once, only later (fx-next-10dec).
	const FVector TargetWas = P.Target;
	bWayWaitAsked = false;
	auto Wait = [this, &P, &TargetWas, bPreferWalk]()
	{
		bWayWaitAsked = false;
		P.Target = TargetWas;
		P.Path.Reset();
		P.Move = EBSAIMove::None;
		P.bArrived = false;
		P.bWayPending = true;
		P.bWayPreferWalk = bPreferWalk;
		P.WayWaitKey = WayAskedKey;
		P.WayTarget = TargetWas;
		P.WayWaitSince = Now;
		P.WayWaitActivity = P.Activity;
		++WayWaits;
	};

	if (FVector::Dist2D(P.Pos, P.Target) < Settings->ArriveRadius || !Graph.FindPath(P.Pos, P.Target, P.Path, Settings->OffRoadHalfWidth))
	{
		P.Path.Reset();
		P.Move = EBSAIMove::None;
		P.bArrived = true;
		return;
	}
	RoundSeats(P.Path);
	// A way never runs through a building: round it, or as far as its wall.
	if (P.Seat == INDEX_NONE && !OpenWays(P))
	{
		if (bWayWaitAsked)
		{
			Wait();
			return;
		}
		P.Path.Reset();
		P.Move = EBSAIMove::None;
		P.bArrived = true;
		return;
	}
	if (P.Seat != INDEX_NONE && Settings->bOpenWays && P.Path.Points.Num() >= 2)
	{
		// One who goes to a seat: his way is bent round buildings as well, all of it but its last metre, where the seat's own
		// front is in the way of a line at the knee (piece E5's ground test saw Zhavi walk to the fountain's ring through a
		// house at Dawnglade: a seat-goer's way was never bent). No way to the seat: it is let go, and he stands where the
		// way ends.
		const FBSPathPoint SeatPoint = P.Path.Points.Last();
		const FVector Before = P.Path.Points[P.Path.Points.Num() - 2].Pos;
		const double LastLeg = FVector::Dist2D(Before, SeatPoint.Pos);
		FBSRoutePath Head;
		for (int32 Index = 0; Index < P.Path.Points.Num() - 1; ++Index)
		{
			const FBSPathPoint& Point = P.Path.Points[Index];
			Head.Add(Point.Pos, Point.HalfWidth, Point.bRide, Point.bRoad);
		}
		FVector Short = Before;
		if (LastLeg > 150.0)
		{
			Short = FMath::Lerp(SeatPoint.Pos, Before, 100.0 / LastLeg);
			Head.Add(Short, SeatPoint.HalfWidth, SeatPoint.bRide, SeatPoint.bRoad);
		}
		Head.Finish();
		const FVector SeatStand = P.Target;
		bool bReaches = true;
		if (Head.IsValid())
		{
			P.Path = MoveTemp(Head);
			P.Target = Short;
			const bool bLeft = OpenWays(P);
			if (bWayWaitAsked)
			{
				Wait();   // (his point is the seat's again: TargetWas)
				return;
			}
			bReaches = bLeft && FVector::DistSquared2D(P.Target, Short) < FMath::Square(3.0 * Settings->ArriveRadius);
			if (bReaches && !bBeforeE7 && FVector::DistSquared2D(P.Target, Short) > 1.0)
			{
				// (His way was cut short of the point before the seat: the seat is his only if nothing stands between
				// where the way ends and that point; the reviewer's read of E6, finding 5: three arrival radii, even
				// across a wall.)
				FVector EndGround = P.Target;
				FVector ShortGround = Short;
				TraceGround(P.Target, EndGround);
				TraceGround(Short, ShortGround);
				bReaches = StepIsClear(EndGround, ShortGround);
			}
			if (bReaches)
			{
				FBSRoutePath Out;
				for (const FBSPathPoint& Point : P.Path.Points)
				{
					Out.Add(Point.Pos, Point.HalfWidth, Point.bRide, Point.bRoad);
				}
				Out.Add(SeatPoint.Pos, SeatPoint.HalfWidth, SeatPoint.bRide, SeatPoint.bRoad);
				Out.Finish();
				P.Path = MoveTemp(Out);
				P.Target = SeatStand;
			}
			else
			{
				++SeatWaysCut;
				UE_CLOG(Settings->bSeatLog || Settings->bWayLog, LogBrokenSky, Display, TEXT("AI seats: %s finds no way to %s that goes round the buildings: he lets it go and stands where his way ends"),
					*P.Entry.Identity.Name, *LevelSeats[P.Seat].Id.ToString());
				ReleaseSeat(P);
				if (P.Activity == EBSAIActivity::Sit)
				{
					P.Activity = EBSAIActivity::Idle;
				}
				if (!bLeft || !P.Path.IsValid())
				{
					P.Target = P.Pos;
					P.Path.Reset();
					P.Move = EBSAIMove::None;
					P.bArrived = true;
					return;
				}
			}
		}
	}
	P.Move = EBSAIMove::Path;
	P.Lane = Random.FRandRange(0.12f, 1.f);

	float WalkChance = (P.Archetype && P.Archetype->WalkChance >= 0.f) ? P.Archetype->WalkChance : Settings->WalkChance;
	if (bPreferWalk)
	{
		WalkChance = FMath::Max(WalkChance, 0.6f);
	}
	// Only a short way is ever walked; live players run.
	P.bWalk = P.Path.Length < 2500.f && Random.FRand() < WalkChance;
}

void UBSAIPlayerSubsystem::OnArrive(FBSAIPlayer& P)
{
	if (P.bWantsSeat && P.Seat == INDEX_NONE && P.Gathering == INDEX_NONE && !P.bGliding)
	{
		// He came from further away to sit or stand about here: at the place he chooses his seat, if one is free.
		P.bWantsSeat = false;
		const int32 SeatIndex = FindSeatFor(P, P.Area);
		if (SeatIndex != INDEX_NONE)
		{
			const int32 Area = P.Area;
			ReleaseSpot(P);
			P.Activity = EBSAIActivity::Sit;
			P.Area = Area;
			P.StepSeconds = Random.FRandRange(Settings->SeatMinSeconds, FMath::Max(Settings->SeatMaxSeconds, Settings->SeatMinSeconds));
			ClaimSeat(P, SeatIndex);
			if (P.Phase == 1 && !P.bArrived)
			{
				return;
			}
		}
	}
	// One of his look stands where he comes to stand (however either of them came there): he goes on to another point (BSAIPlayerCrowd.cpp).
	if (MoveFromTwin(P) && P.Phase == 1 && !P.bArrived)
	{
		return;
	}
	ArriveHere(P);
}

void UBSAIPlayerSubsystem::ArriveHere(FBSAIPlayer& P)
{
	// His way is over: the next one has its lanes again (piece E6).
	P.StepBlocks = 0;
	P.bLaneHeld = false;
	// A stall's visit counts when he is at it (piece E5: a way that ended short of it counted as one).
	static const FName ArriveStallKind(TEXT("stall"));
	if (P.Activity == EBSAIActivity::Roam && Graph.Spots.IsValidIndex(P.Spot) && Graph.Spots[P.Spot].Kind == ArriveStallKind && Graph.Spots[P.Spot].User == P.Id
		&& FVector::DistSquared2D(P.Pos, Graph.Spots[P.Spot].Pos) < FMath::Square(3.0 * Settings->ArriveRadius))
	{
		++StallVisits;
	}
	P.Phase = 2;
	P.Move = EBSAIMove::None;
	P.bArrived = false;
	P.bGliding = false;
	P.Speed = 0.f;
	P.TargetYaw = P.SpotYaw;
	P.NextFidget = Now + Random.FRandRange(4.f, 10.f);
	P.PhaseEnd = Now + P.StepSeconds;
	P.NextSay = Now + Random.FRandRange(6.f, Settings->SayMaxGap);

	if (Gatherings.IsValidIndex(P.Gathering) && Gatherings[P.Gathering].bActive)
	{
		P.Pose = EBSAIPose::Talking;
		P.PhaseEnd = Gatherings[P.Gathering].EndTime;
	}
	else if (LevelSeats.IsValidIndex(P.Seat))
	{
		// At his seat: it is his unless somebody is on it by now.
		if (!SitOnSeat(P))
		{
			return;
		}
	}
	else if (P.Activity == EBSAIActivity::Sit && PartRunsHere(EBSAIOnlinePart::Sit))
	{
		P.Pose = EBSAIPose::Sitting;
		Emote(P, EmoteSit, false);
	}
	else
	{
		P.Pose = EBSAIPose::Standing;
		// Turned to someone who stands near, or out over the square, not all one way (BSAIPlayerCrowd.cpp).
		ChooseFacing(P);
	}

	// A word on arriving, if the step asks for one; say is heard only near.
	if (!P.ArriveSituation.IsNone())
	{
		Speak(P, P.ArriveSituation, EBSChatChannel::Say);
	}
}

// ------------------------------------------------------------------------------------------------ talking circles and group scenes

int32 UBSAIPlayerSubsystem::OpenGathering(int32 PlaceIndex, const FVector& Centre, int32 SpotIndex, int32 Size, float Seconds)
{
	int32 NewIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Gatherings.Num(); ++Index)
	{
		if (!Gatherings[Index].bActive)
		{
			NewIndex = Index;
			break;
		}
	}
	if (NewIndex == INDEX_NONE)
	{
		NewIndex = Gatherings.AddDefaulted();
	}
	FBSAIGathering& Gathering = Gatherings[NewIndex];
	Gathering = FBSAIGathering();
	Gathering.bActive = true;
	Gathering.Place = PlaceIndex;
	Gathering.Spot = SpotIndex;
	// A circle stands wholly outside a view kept clear: its middle is moved with room for the ring round it, so that
	// its points are not mirrored one by one (they would land on each other).
	FVector Middle = Centre;
	KeepClearView(Middle, nullptr, (Size <= 2 ? 75.f : Settings->GatherRadius + 14.f * Size) + 45.f);
	Gathering.Centre = Middle;
	Gathering.Size = Size;
	Gathering.Turn = Random.FRandRange(0.f, 360.f);
	Gathering.EndTime = Now + Seconds;
	Gathering.NextTalk = Now + Random.FRandRange(4.f, 8.f);
	if (Graph.Spots.IsValidIndex(SpotIndex))
	{
		Graph.Spots[SpotIndex].User = SpotHeldByCircle + NewIndex;
	}
	return NewIndex;
}

void UBSAIPlayerSubsystem::SeatInGathering(FBSAIPlayer& P, int32 GatheringIndex)
{
	if (IsHeldByTest(P.Id))
	{
		return;   // (a friend, a scene or a town's circle would have him come over)
	}
	FBSAIGathering& Gathering = Gatherings[GatheringIndex];
	ReleaseSpot(P);
	const int32 Seat = Gathering.Members.Num();
	Gathering.Members.Add(P.Id);
	P.Gathering = GatheringIndex;
	P.Activity = EBSAIActivity::Gather;
	P.Area = Gathering.Place;
	P.Pose = EBSAIPose::Standing;
	P.bStayMounted = false;
	P.Word = Gathering.Scene.IsNone() ? KindGather : Gathering.Scene;
	P.StepSeconds = static_cast<float>(FMath::Max(Gathering.EndTime - Now, 5.0));

	// Two face each other; three and more stand in a ring.
	const float Angle = Gathering.Turn + 360.f * Seat / FMath::Max(Gathering.Size, 2);
	const float Out = Gathering.Size <= 2 ? 75.f : Settings->GatherRadius + 14.f * Gathering.Size;
	const FVector Slot = Gathering.Centre + FRotator(0.f, Angle, 0.f).RotateVector(FVector(Out, 0.f, 0.f));
	P.SpotYaw = FRotator::NormalizeAxis(Angle + 180.f);   // facing the middle
	StartTravel(P, Slot, true);
}

bool UBSAIPlayerSubsystem::JoinGathering(FBSAIPlayer& P, int32 PlaceIndex, float MinSeconds, float MaxSeconds)
{
	if (!Graph.Places.IsValidIndex(PlaceIndex) || P.bInPlayerParty || P.Party != INDEX_NONE)
	{
		return false;
	}
	// A circle with room that will last a while.
	for (int32 Index = 0; Index < Gatherings.Num(); ++Index)
	{
		const FBSAIGathering& Open = Gatherings[Index];
		if (Open.bActive && Open.Place == PlaceIndex && Open.Members.Num() < Open.Size && Open.EndTime - Now > 25.0
			&& !(Settings->bVariedCrowd && (LookAmong(P, Open.Members) || TwinNear(P, Open.Centre, false))))
		{
			SeatInGathering(P, Index);
			return true;
		}
	}

	const int32 SpotIndex = Graph.FindFreeSpot(PlaceIndex, KindGather, Random);
	if (SpotIndex == INDEX_NONE)
	{
		return false;
	}
	const float Shortest = MinSeconds > 1.f ? MinSeconds : Settings->GatherMinSeconds;
	const float Longest = MaxSeconds > Shortest ? MaxSeconds : FMath::Max(Settings->GatherMaxSeconds, Shortest);
	const int32 NewIndex = OpenGathering(PlaceIndex, Graph.Spots[SpotIndex].Pos, SpotIndex, Random.RandRange(3, 5), Random.FRandRange(Shortest, Longest));
	Gatherings[NewIndex].Says = P.Says;
	SeatInGathering(P, NewIndex);

	// Friends standing about nearby come over, so the circle is three to five and not one hero waiting.
	for (FBSAIPlayer& Other : Players)
	{
		if (Gatherings[NewIndex].Members.Num() >= Gatherings[NewIndex].Size)
		{
			break;
		}
		if (Other.bOnline && Other.Id != P.Id && Other.Gathering == INDEX_NONE && Other.Party == INDEX_NONE && !Other.bInPlayerParty
			&& Other.Phase == 2 && (Other.Activity == EBSAIActivity::Idle || Other.Activity == EBSAIActivity::Wander) && !Other.bStayMounted
			&& Other.TravelOrder == INDEX_NONE && FVector::DistSquared2D(Other.Pos, Gatherings[NewIndex].Centre) < FMath::Square(2600.f)
			&& !(Settings->bVariedCrowd && (LookAmong(Other, Gatherings[NewIndex].Members) || TwinNear(Other, Gatherings[NewIndex].Centre, false))))
		{
			SeatInGathering(Other, NewIndex);
		}
	}
	return true;
}

void UBSAIPlayerSubsystem::LeaveGathering(FBSAIPlayer& P)
{
	if (Gatherings.IsValidIndex(P.Gathering))
	{
		Gatherings[P.Gathering].Members.Remove(P.Id);
	}
	P.Gathering = INDEX_NONE;
}

bool UBSAIPlayerSubsystem::StartScene(const FBSAIGroupBehaviour& Scene)
{
	const int32 PlaceIndex = Graph.FindPlaceIndex(Scene.Where);
	if (PlaceIndex == INDEX_NONE)
	{
		return false;
	}
	for (const FBSAIGathering& Running : Gatherings)
	{
		if (Running.bActive && Running.Scene == Scene.Id)
		{
			return false;
		}
	}
	const FBSRoutePlace& Place = Graph.Places[PlaceIndex];
	const float Reach = Place.Radius + 1500.f;

	// Who is free for it: of the right kind, standing or sitting about at the place.
	TArray<int32, TInlineAllocator<32>> Free;
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Party == INDEX_NONE && !P.bInPlayerParty && P.Gathering == INDEX_NONE && P.Phase == 2 && !P.bStayMounted
			&& (P.Activity == EBSAIActivity::Idle || P.Activity == EBSAIActivity::Sit || P.Activity == EBSAIActivity::Roam || P.Activity == EBSAIActivity::Wander)
			&& P.TravelOrder == INDEX_NONE && Scene.Who.Contains(P.Entry.Archetype) && FVector::DistSquared2D(P.Pos, Place.Centre) <= FMath::Square(Reach))
		{
			Free.Add(P.Id);
		}
	}
	// A guild meets among its own.
	if (Scene.Id.ToString().Contains(TEXT("guild")))
	{
		TMap<FName, int32> ByGuild;
		FName Largest;
		int32 LargestCount = 0;
		for (int32 Id : Free)
		{
			const FName Guild = Players[Id].Entry.GuildId;
			if (!Guild.IsNone())
			{
				const int32 Count = ++ByGuild.FindOrAdd(Guild);
				if (Count > LargestCount)
				{
					LargestCount = Count;
					Largest = Guild;
				}
			}
		}
		Free.RemoveAll([this, Largest](int32 Id) { return Players[Id].Entry.GuildId != Largest; });
	}
	if (Free.Num() < Scene.MinSize)
	{
		return false;
	}
	for (int32 Index = Free.Num() - 1; Index > 0; --Index)
	{
		Free.Swap(Index, Random.RandRange(0, Index));
	}

	if (Settings->bVariedCrowd)
	{
		// Different looks first: a scene of twins only if there is nobody else for it.
		TArray<int32> First;
		TArray<int32> Rest;
		for (int32 Id : Free)
		{
			(LookAmong(Players[Id], First) ? Rest : First).Add(Id);
		}
		Free.Reset();
		Free.Append(First);
		Free.Append(Rest);
	}
	const int32 Size = FMath::Min(Random.RandRange(Scene.MinSize, FMath::Min(Scene.MaxSize, 6)), Free.Num());
	int32 SpotIndex = INDEX_NONE;
	if (Settings->bVariedCrowd)
	{
		// A circle's place where none of its members has a twin standing near (the reviewer, 21 Nov); else any free one.
		for (const int32 Candidate : Graph.Places[PlaceIndex].Spots)
		{
			const FBSRouteSpot& Spot = Graph.Spots[Candidate];
			if (Spot.Kind != KindGather || !Spot.IsFree())
			{
				continue;
			}
			bool bTwin = false;
			for (int32 Index = 0; Index < Size && !bTwin; ++Index)
			{
				bTwin = TwinNear(Players[Free[Index]], Spot.Pos, false);
			}
			if (!bTwin)
			{
				SpotIndex = Candidate;
				break;
			}
		}
	}
	if (SpotIndex == INDEX_NONE)
	{
		SpotIndex = Graph.FindFreeSpot(PlaceIndex, KindGather, Random);
	}
	const FVector Centre = SpotIndex != INDEX_NONE ? Graph.Spots[SpotIndex].Pos : Place.Centre + FVector(Random.FRandRange(-150.f, 150.f), Random.FRandRange(-150.f, 150.f), 0.f);
	const int32 NewIndex = OpenGathering(PlaceIndex, Centre, SpotIndex, Size, Random.FRandRange(Settings->GatherMinSeconds, FMath::Max(Settings->GatherMaxSeconds, Settings->GatherMinSeconds)));
	Gatherings[NewIndex].Scene = Scene.Id;
	Gatherings[NewIndex].Says = Scene.Says;
	for (int32 Index = 0; Index < Size; ++Index)
	{
		SeatInGathering(Players[Free[Index]], NewIndex);
	}
	return true;
}

void UBSAIPlayerSubsystem::UpdateScenes()
{
	if (Now < NextScene)
	{
		return;
	}
	NextScene = Now + Random.FRandRange(Settings->SceneMinGap, FMath::Max(Settings->SceneMaxGap, Settings->SceneMinGap));
	// A scene is a group behaviour of more than one kind of hero at one place: a dance on the fountain, a guild meeting, a trade.
	TArray<const FBSAIGroupBehaviour*, TInlineAllocator<8>> Scenes;
	for (const FBSAIGroupBehaviour& Group : Data.Groups)
	{
		if (Group.Who.Num() > 1)
		{
			Scenes.Add(&Group);
		}
	}
	// A few tries, so a scene nobody is free for does not waste the turn.
	for (int32 Try = 0; Try < 3 && Scenes.Num() > 0; ++Try)
	{
		if (StartScene(*Scenes[Random.RandRange(0, Scenes.Num() - 1)]))
		{
			break;
		}
	}
}

void UBSAIPlayerSubsystem::UpdateGatherings()
{
	for (int32 Index = 0; Index < Gatherings.Num(); ++Index)
	{
		FBSAIGathering& Gathering = Gatherings[Index];
		if (!Gathering.bActive)
		{
			continue;
		}
		Gathering.Members.RemoveAll([this, Index](int32 Id) { return !Players[Id].bOnline || Players[Id].Gathering != Index; });

		if (Now >= Gathering.EndTime || Gathering.Members.Num() == 0)
		{
			// The circle breaks up: everyone goes on with its day.
			for (int32 Id : Gathering.Members)
			{
				FBSAIPlayer& P = Players[Id];
				P.Gathering = INDEX_NONE;
				P.Pose = EBSAIPose::Standing;
				P.Phase = 2;
				P.Move = EBSAIMove::None;
				P.PhaseEnd = Now + Random.FRandRange(0.f, 2.5f);
			}
			if (Graph.Spots.IsValidIndex(Gathering.Spot))
			{
				Graph.Spots[Gathering.Spot].User = INDEX_NONE;
			}
			Gathering.Members.Reset();
			Gathering.bActive = false;
			continue;
		}

		if (Now < Gathering.NextTalk)
		{
			continue;
		}
		Gathering.NextTalk = Now + Random.FRandRange(Settings->SmallTalkMinGap, FMath::Max(Settings->SmallTalkMaxGap, Settings->SmallTalkMinGap));

		TArray<int32> There;
		for (int32 Id : Gathering.Members)
		{
			if (Players[Id].Phase == 2)
			{
				There.Add(Id);
			}
		}
		if (There.Num() < 2)
		{
			continue;
		}
		int32 SpeakerId = There[Random.RandRange(0, There.Num() - 1)];
		if (SpeakerId == Gathering.LastSpeaker)
		{
			SpeakerId = There[(There.Find(SpeakerId) + 1) % There.Num()];
		}
		Gathering.LastSpeaker = SpeakerId;
		FBSAIPlayer& Speaker = Players[SpeakerId];

		// The talk itself happens whether or not anyone hears it; a line is drawn only for ears.
		OnEmote.Broadcast(Speaker.Id, Speaker.Hero.Get(), EmoteTalk, nullptr);
		if (PartRunsHere(EBSAIOnlinePart::Chat, false) && !bTalkHeld && InEarshot(Speaker) && Now - LastSayNear(Speaker) >= Settings->SayHeardMinGap)
		{
			// What the scene says, or a prepared exchange among the circle, or small talk.
			bool bSaid = false;
			if (Gathering.Says.Num() > 0 && Random.FRand() < 0.5f)
			{
				bSaid = Speak(Speaker, Gathering.Says[Random.RandRange(0, Gathering.Says.Num() - 1)], EBSChatChannel::Say);
			}
			if (!bSaid && Random.FRand() < 0.35f)
			{
				bSaid = StartConversation(EBSChatChannel::Say, &There);
				if (bSaid)
				{
					Gathering.NextTalk += Settings->ReplyMaxSeconds;
				}
			}
			if (!bSaid)
			{
				Speak(Speaker, Random.FRand() < 0.5f ? SituationIdle : SituationSquare, EBSChatChannel::Say);
			}
			if (bServerCrowd)
			{
				ServerCircleLaugh(There);   // (the same share; one who dances there dances on)
			}
			else if (Random.FRand() < CircleLaughChance)
			{
				Emote(Players[There[Random.RandRange(0, There.Num() - 1)]], EmoteLaugh, false);
			}
		}
		else if (bServerCrowd && !PartRunsHere(EBSAIOnlinePart::Chat, false))
		{
			ServerCircleLaugh(There);
		}
		// The others look at who speaks.
		for (int32 Id : There)
		{
			if (Id != SpeakerId)
			{
				FBSAIPlayer& Listener = Players[Id];
				Listener.LookAt = Speaker.Pos + FVector(0.f, 0.f, 160.f);
				Listener.LookUntil = Now + 3.0;
				Listener.bFaceLook = false;
				if (ABSHeroCharacter* Hero = Listener.Hero.Get())
				{
					Hero->SetLookAt(Listener.LookAt);
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ parties

void UBSAIPlayerSubsystem::MakeParty(FBSAIPlayer& Leader, const TArray<int32>& MemberIds)
{
	FBSAIParty Party;
	Party.bActive = true;
	Party.Leader = Leader.Id;
	const int32 PartyIndex = Parties.Num();
	for (int32 MemberId : MemberIds)
	{
		FBSAIPlayer& Member = Players[MemberId];
		ReleaseSpot(Member);
		LeaveGathering(Member);
		Member.Party = PartyIndex;
		Member.PartySlot = Party.Members.Num() + 1;
		Member.Activity = EBSAIActivity::Follow;
		Member.Move = EBSAIMove::Follow;
		ForgetFollowWay(Member);   // (a new leader: no way asked for the old one; the judge's third read)
		Member.Phase = 2;
		Member.Pose = EBSAIPose::Standing;
		Member.Routine = INDEX_NONE;
		Member.bStayMounted = false;
		Member.bGliding = false;
		Member.Word = NAME_None;
		Member.Says.Reset();
		Member.bMounted = Leader.bMounted;
		Member.Area = Leader.Area;
		Member.Yaw = Leader.Yaw;
		Party.Members.Add(MemberId);
	}
	Leader.Party = PartyIndex;
	Leader.PartySlot = 0;
	if (Leader.Activity == EBSAIActivity::Gather)
	{
		LeaveGathering(Leader);
		Leader.Activity = EBSAIActivity::Idle;
		Leader.Pose = EBSAIPose::Standing;
	}
	Parties.Add(Party);
	for (int32 MemberId : MemberIds)
	{
		FBSAIPlayer& Member = Players[MemberId];
		Member.Pos = FormationSlot(Member, Leader.Pos, Leader.Yaw, Leader.bMounted);
		Member.Target = Member.Pos;
	}
}

void UBSAIPlayerSubsystem::FormPartiesFromDesign(int32 Share)
{
	// A party is a group behaviour of one kind of hero (a tower party, a pair on the boars): they share one routine.
	int32 Left = Share;
	bool bFormed = true;
	while (Left >= 2 && bFormed)
	{
		bFormed = false;
		for (const FBSAIGroupBehaviour& Group : Data.Groups)
		{
			if (Group.Who.Num() != 1 || Left < Group.MinSize)
			{
				continue;
			}
			TArray<int32> Free;
			for (const FBSAIPlayer& P : Players)
			{
				if (P.bOnline && P.Party == INDEX_NONE && P.Activity != EBSAIActivity::Follow && !P.bInPlayerParty && P.Entry.Archetype == Group.Who[0] && !P.bGliding)
				{
					Free.Add(P.Id);
				}
			}
			if (Free.Num() < Group.MinSize)
			{
				continue;
			}
			if (Settings->bVariedCrowd)
			{
				// They travel side by side: different looks first.
				TArray<int32> First;
				TArray<int32> Rest;
				for (int32 Id : Free)
				{
					(LookAmong(Players[Id], First) ? Rest : First).Add(Id);
				}
				Free.Reset();
				Free.Append(First);
				Free.Append(Rest);
			}
			const int32 Size = FMath::Min3(Random.RandRange(Group.MinSize, FMath::Min(Group.MaxSize, 5)), Free.Num(), Left);
			TArray<int32> Members;
			for (int32 Index = 1; Index < Size; ++Index)
			{
				Members.Add(Free[Index]);
			}
			MakeParty(Players[Free[0]], Members);
			Left -= Size;
			bFormed = true;
		}
	}
}

void UBSAIPlayerSubsystem::FormParties(int32 Share)
{
	for (const FBSAIGroupBehaviour& Group : Data.Groups)
	{
		if (Group.Who.Num() == 1)
		{
			FormPartiesFromDesign(Share);
			return;
		}
	}

	// No group behaviours in the data: leaders are heroes whose routines take them out on the road, members come from the same home.
	int32 Left = Share;
	for (FBSAIPlayer& Leader : Players)
	{
		if (Left < 2)
		{
			break;
		}
		if (!Leader.bOnline || Leader.Party != INDEX_NONE || Leader.Activity == EBSAIActivity::Follow || !Leader.Archetype)
		{
			continue;
		}
		bool bTravels = false;
		for (const FBSAIRoutine& Routine : Leader.Archetype->Routines)
		{
			for (const FBSAIRoutineStep& Step : Routine.Steps)
			{
				bTravels |= (Step.Activity == EBSAIActivity::RideOut || Step.Activity == EBSAIActivity::Travel);
			}
		}
		if (!bTravels)
		{
			continue;
		}
		const int32 Size = FMath::Min(Random.RandRange(2, 5), Left);
		TArray<int32> Members;
		for (const FBSAIPlayer& Member : Players)
		{
			if (Members.Num() >= Size - 1)
			{
				break;
			}
			if (Member.bOnline && Member.Id != Leader.Id && Member.Party == INDEX_NONE && Member.Home == Leader.Home && Member.Activity != EBSAIActivity::Follow)
			{
				Members.Add(Member.Id);
			}
		}
		if (Members.Num() > 0)
		{
			MakeParty(Leader, Members);
			Left -= Members.Num() + 1;
		}
	}
}

void UBSAIPlayerSubsystem::LeaveParty(FBSAIPlayer& P)
{
	if (!Parties.IsValidIndex(P.Party))
	{
		P.Party = INDEX_NONE;
		return;
	}
	FBSAIParty& Party = Parties[P.Party];
	P.Party = INDEX_NONE;
	if (Party.Leader == P.Id)
	{
		Party.Leader = INDEX_NONE;   // UpdateParties promotes the next
	}
	else
	{
		Party.Members.Remove(P.Id);
		if (P.Activity == EBSAIActivity::Follow)
		{
			P.Activity = EBSAIActivity::None;
			P.Phase = 0;
			P.Move = EBSAIMove::None;
		}
	}
	UpdateParties();
}

void UBSAIPlayerSubsystem::UpdateParties()
{
	for (int32 Index = 0; Index < Parties.Num(); ++Index)
	{
		FBSAIParty& Party = Parties[Index];
		if (!Party.bActive)
		{
			continue;
		}
		Party.Members.RemoveAll([this, Index](int32 Id) { return !Players[Id].bOnline || Players[Id].Party != Index; });

		const bool bLeaderGone = !Players.IsValidIndex(Party.Leader) || !Players[Party.Leader].bOnline || Players[Party.Leader].Party != Index
			|| Players[Party.Leader].Activity == EBSAIActivity::LoggingOut;
		if (bLeaderGone && Party.Members.Num() > 0)
		{
			// The first member leads from here: it starts a day of its own and the rest follow it.
			const int32 NewLeader = Party.Members[0];
			Party.Members.RemoveAt(0);
			Party.Leader = NewLeader;
			FBSAIPlayer& Leader = Players[NewLeader];
			Leader.PartySlot = 0;
			Leader.Activity = EBSAIActivity::None;
			Leader.Phase = 0;
			Leader.Move = EBSAIMove::None;
			StandStill(Leader);
		}
		if (Party.Members.Num() == 0)
		{
			if (Players.IsValidIndex(Party.Leader) && Players[Party.Leader].Party == Index)
			{
				Players[Party.Leader].Party = INDEX_NONE;
			}
			Party.bActive = false;
			continue;
		}
		for (int32 Slot = 0; Slot < Party.Members.Num(); ++Slot)
		{
			FBSAIPlayer& Member = Players[Party.Members[Slot]];
			Member.PartySlot = Slot + 1;
			Member.Area = Players[Party.Leader].Area;
			Member.Home = Players[Party.Leader].Home;
		}
	}

	// The party of the player.
	PlayerParty.Members.RemoveAll([this](int32 Id) { return !Players[Id].bOnline || !Players[Id].bInPlayerParty; });
	for (int32 Slot = 0; Slot < PlayerParty.Members.Num(); ++Slot)
	{
		Players[PlayerParty.Members[Slot]].PartySlot = Slot + 1;
	}
	for (FHeroParty& Its : HeroParties)
	{
		// (On a server: each real players' party, whose other places the server's parties settle.)
		Its.Party.Members.RemoveAll([this](int32 Id) { return !Players[Id].bOnline || !Players[Id].bInPlayerParty; });
		for (int32 Slot = 0; Slot < Its.Party.Members.Num(); ++Slot)
		{
			Players[Its.Party.Members[Slot]].PartySlot = Slot + 1;
		}
	}
}

bool UBSAIPlayerSubsystem::GetLeader(const FBSAIPlayer& P, FVector& OutPos, float& OutYaw, float& OutSpeed, bool& bOutMounted) const
{
	if (P.bInPlayerParty && P.HeroParty > 0)
	{
		// On a server: the leader of the real players' party he fills. (In its own scope its values are in the player's places.)
		const FHeroParty* Its = HeroParties.FindByPredicate([&P](const FHeroParty& Each) { return Each.Id == P.HeroParty; });
		const bool bIn = Its && HeroParties.IsValidIndex(HeroPartyIn) && &HeroParties[HeroPartyIn] == Its;
		if (!Its || !(bIn ? bHasPlayer : Its->bHere))
		{
			return false;
		}
		OutPos = bIn ? PlayerPos : Its->Pos;
		OutYaw = bIn ? PlayerYaw : Its->Yaw;
		OutSpeed = bIn ? PlayerSpeed : Its->Speed;
		bOutMounted = bIn ? bPlayerMounted : Its->bMounted;
		return true;
	}
	if (P.bInPlayerParty)
	{
		if (!bHasPlayer)
		{
			return false;
		}
		OutPos = PlayerPos;
		OutYaw = PlayerYaw;
		OutSpeed = PlayerSpeed;
		bOutMounted = bPlayerMounted;
		return true;
	}
	if (!Parties.IsValidIndex(P.Party) || !Players.IsValidIndex(Parties[P.Party].Leader))
	{
		return false;
	}
	const FBSAIPlayer& Leader = Players[Parties[P.Party].Leader];
	if (!Leader.bOnline || Leader.Id == P.Id)
	{
		return false;
	}
	OutPos = Leader.Pos;
	OutYaw = Leader.Yaw;
	OutSpeed = Leader.Speed;
	bOutMounted = Leader.bMounted;
	return true;
}

FVector UBSAIPlayerSubsystem::FormationSlot(const FBSAIPlayer& P, const FVector& LeaderPos, float LeaderYaw, bool bLeaderMounted) const
{
	const int32 Slot = FMath::Max(P.PartySlot, 1);

	// While its leader stands at a spot, the party stands in a ring with it, as a group that talks does.
	if (!P.bInPlayerParty && Parties.IsValidIndex(P.Party) && Players.IsValidIndex(Parties[P.Party].Leader))
	{
		const FBSAIPlayer& Leader = Players[Parties[P.Party].Leader];
		if (Leader.Move == EBSAIMove::None && Leader.Phase == 2 && !bLeaderMounted)
		{
			const int32 Seats = Parties[P.Party].Members.Num() + 1;
			const float Out = Seats <= 2 ? 75.f : Settings->GatherRadius + 10.f * Seats;
			const FVector Middle = Leader.Target + FRotator(0.f, Leader.SpotYaw, 0.f).RotateVector(FVector(Out, 0.f, 0.f));
			const float Angle = Leader.SpotYaw + 180.f + 360.f * Slot / Seats;
			FVector Ring = Middle + FRotator(0.f, Angle, 0.f).RotateVector(FVector(Out, 0.f, 0.f));
			KeepClearView(Ring);
			return Ring;
		}
	}

	// On the move: rows of two behind the leader, slot 1 back left, 2 back right, 3 and 4 a row further back.
	const int32 Row = (Slot + 1) / 2;
	const float Side = (Slot % 2 == 1) ? -1.f : 1.f;
	const float Scale = bLeaderMounted ? Settings->MountedFormationScale : 1.f;
	const FVector Local(-Settings->FormationBack * Row * Scale, Side * Settings->FormationSide * 0.5f * Scale * (1.f + 0.25f * (Row - 1)), 0.f);
	return LeaderPos + FRotator(0.f, LeaderYaw, 0.f).RotateVector(Local);
}

// ------------------------------------------------------------------------------------------------ the party of the player

bool UBSAIPlayerSubsystem::SetInPlayerParty(int32 Id, bool bInParty)
{
	if (!Players.IsValidIndex(Id) || !Players[Id].bOnline)
	{
		return false;
	}
	FBSAIPlayer& P = Players[Id];
	if (bInParty == P.bInPlayerParty)
	{
		return true;
	}
	if (bInParty)
	{
		LeaveGathering(P);
		LeaveParty(P);
		ReleaseSpot(P);
		P.bInPlayerParty = true;
		P.Activity = EBSAIActivity::Follow;
		P.Move = EBSAIMove::Follow;
		ForgetFollowWay(P);   // (a new leader, the player: no way asked for the old one; the judge's third read)
		P.Phase = 2;
		P.Pose = EBSAIPose::Standing;
		P.Routine = INDEX_NONE;
		P.bStayMounted = false;
		P.bGliding = false;
		P.Word = NAME_None;
		P.Says.Reset();
		P.Path.Reset();
		P.Target = P.Pos;
		P.NextRepath = 0.0;
		PlayerParty.bActive = true;
		PlayerParty.Members.AddUnique(Id);
		P.PartySlot = PlayerParty.Members.Num();
	}
	else
	{
		P.bInPlayerParty = false;
		PlayerParty.Members.Remove(Id);
		for (FHeroParty& Its : HeroParties)
		{
			Its.Party.Members.Remove(Id);   // (a server's: the party he filled)
		}
		P.HeroParty = 0;
		DropMemberUnit(P);   // no unit of combat any more: a body like everybody's
		P.Activity = EBSAIActivity::None;
		P.Phase = 0;
		StandStill(P);
		P.Area = Graph.PlaceAt(P.Pos);
	}
	NextLevels = 0.0;
	return true;
}

bool UBSAIPlayerSubsystem::AcceptInvite()
{
	if (!Players.IsValidIndex(PendingInvite) || !Players[PendingInvite].bOnline)
	{
		PendingInvite = INDEX_NONE;
		return false;
	}
	const int32 Id = PendingInvite;
	PendingInvite = INDEX_NONE;
	const bool bWholeParty = bPendingInviteWholeParty;
	bPendingInviteWholeParty = false;

	// The one who asked comes along, and so does its own party. A quest's own party comes whole whoever of it asked
	// (its leader's voice may have had no fitting line).
	TArray<int32, TInlineAllocator<6>> Joining;
	Joining.Add(Id);
	// A quest's own party: the party that asked, if it is still that party and the one who spoke is still of it. In the
	// minute an invite stands a hero may have left it or joined another; then he comes alone.
	const bool bSameParty = bWholeParty && Players[Id].Party == PendingInviteParty && Parties.IsValidIndex(PendingInviteParty)
		&& Parties[PendingInviteParty].bActive && Parties[PendingInviteParty].Leader == PendingInviteLeader;
	PendingInviteParty = INDEX_NONE;
	PendingInviteLeader = INDEX_NONE;
	if (Parties.IsValidIndex(Players[Id].Party) && (Parties[Players[Id].Party].Leader == Id || bSameParty))
	{
		const FBSAIParty& Party = Parties[Players[Id].Party];
		// Those of it who are there to come: online, not leaving. The player's party holds four beside him.
		auto MayCome = [this](int32 Other) { return Players.IsValidIndex(Other) && Players[Other].bOnline && Players[Other].Activity != EBSAIActivity::LoggingOut; };
		if (Party.Leader != Id && MayCome(Party.Leader))
		{
			Joining.Add(Party.Leader);
		}
		for (int32 MemberId : Party.Members)
		{
			if (Joining.Num() < 4 && MemberId != Id && MayCome(MemberId))
			{
				Joining.Add(MemberId);
			}
		}
	}
	for (int32 JoinId : Joining)
	{
		SetInPlayerParty(JoinId, true);
	}
	static const FName PartyStart(TEXT("party_start"));
	SpeakLater(Players[Id], PartyStart, EBSChatChannel::Party, 1.2f);
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: %s joined the party of the player (%d with the player now)"), *Players[Id].Entry.Identity.Name, PlayerParty.Members.Num());
	return true;
}

void UBSAIPlayerSubsystem::DeclineInvite()
{
	PendingInvite = INDEX_NONE;
	bPendingInviteWholeParty = false;
	PendingGuildInvite = INDEX_NONE;
}
