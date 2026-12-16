// The towns' public places (piece E3, 22 Nov 2026). Gate Court, the market row, Dawnglade's square and its inn are
// what a viewer sees first, and the design's routines left them nearly empty: half the crowd is on the roads at any
// moment, the court is one short step of two kinds (city visitors, climbers), and a seat cuts a long sit to 20 to 90
// seconds. Each place now has a least number of people in it and a mix of what they do (UBSAIPlayerSettings::
// TownPlaces). When fewer are there, the nearest AI player who is free is asked to spend a while of his day there
// (one of a town kind first); he sits, talks, stands about, crosses the place on foot or in the saddle, or brings his
// party to stand at the gate, and then goes on with his own day where he left it.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerCheats.h"
#include "BSAIPlayerSettings.h"
#include "BrokenSky.h"

namespace
{
	const FName TownSpotStall(TEXT("stall"));
	const FName TownWordBrowse(TEXT("browse_stalls"));
	const FName TownSaysSquare(TEXT("square_idle"));
	const FName TownSaysIdle(TEXT("nothing_in_particular"));

	/** A point is kept out of the fountains' basins (Gate Court's has no seats on its ring, so no seat disc keeps it). */
	void TownKeepOffBasins(const UBSAIPlayerSettings* Settings, FVector& InOutPoint, float Room)
	{
		for (const FBSAIBasin& Basin : Settings->Basins)
		{
			const FVector2D Off = FVector2D(InOutPoint) - Basin.Middle;
			const double Least = Basin.Radius + Room;
			if (Off.SizeSquared() < FMath::Square(Least))
			{
				const FVector2D Out = (Off.IsNearlyZero() ? FVector2D(1.0, 0.0) : Off.GetSafeNormal()) * Least;
				InOutPoint.X = Basin.Middle.X + Out.X;
				InOutPoint.Y = Basin.Middle.Y + Out.Y;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the places

void UBSAIPlayerSubsystem::ReadTownRows()
{
	TownRows.Reset();
	NextTown = 0.0;
	TownReleased = 0;
	TownGaveWay = 0;
	TownLetGo = 0;
	for (int32& Begun : TownStepsBegun)
	{
		Begun = 0;
	}
	FString Said;
	for (int32 RowIndex = 0; RowIndex < Settings->TownPlaces.Num(); ++RowIndex)
	{
		const FBSAITownPlace& Want = Settings->TownPlaces[RowIndex];
		const int32 PlaceIndex = Graph.FindPlaceIndex(Want.Place);
		if (PlaceIndex == INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("AI town: the routes have no place %s: it is left out"), *Want.Place.ToString());
			continue;
		}
		FBSAITownRow& Row = TownRows.AddDefaulted_GetRef();
		Row.Row = RowIndex;
		Row.Place = PlaceIndex;
		Row.Middle = Graph.Places[PlaceIndex].Centre;
		if (!Want.At.IsNearlyZero())
		{
			Row.Middle = FVector(Want.At.X, Want.At.Y, Row.Middle.Z);
		}
		Row.Radius = Want.Radius > 0.f ? Want.Radius : Graph.Places[PlaceIndex].Radius;
		for (const FName Through : Want.Through)
		{
			const int32 Other = Graph.FindPlaceIndex(Through);
			if (Other != INDEX_NONE && Other != PlaceIndex)
			{
				Row.Through.Add(Other);
			}
		}
		Row.bParty = !Want.PartyAt.IsNearlyZero();
		Row.PartyAt = FVector(Want.PartyAt.X, Want.PartyAt.Y, Row.Middle.Z);
		Row.StandShare = Want.StandShare;
		Row.TalkShare = Want.TalkShare;
		Said += FString::Printf(TEXT("%s%s %d (%d sitting, %d in talk, %d crossing, %d riding%s; %d ways across)"), Said.IsEmpty() ? TEXT("") : TEXT(", "),
			*Want.Place.ToString(), Want.Least, Want.Sitting, Want.Talking, Want.Crossing, Want.Riding, Row.bParty ? TEXT(", a party at its point") : TEXT(""), Row.Through.Num());
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI town: %s; %d public places kept peopled: %s"), Settings->bTownLife ? TEXT("ON") : TEXT("OFF"), TownRows.Num(), Said.IsEmpty() ? TEXT("none") : *Said);
}

bool UBSAIPlayerSubsystem::IsTownKind(const FBSAIPlayer& P) const
{
	return Settings->TownKinds.Contains(P.Entry.Archetype);
}

void UBSAIPlayerSubsystem::CountTown(int32 RowIndex, FBSAITownCount& Out, int32 NotId) const
{
	Out = FBSAITownCount();
	if (!TownRows.IsValidIndex(RowIndex))
	{
		return;
	}
	const FBSAITownRow& Row = TownRows[RowIndex];
	const double Reach = FMath::Square(static_cast<double>(Row.Radius));
	const double Hold = FMath::Square(static_cast<double>(FMath::Max(Row.Radius, Settings->TownHoldReach)));
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.Id == NotId || P.Activity == EBSAIActivity::LoggingOut)
		{
			continue;
		}
		const bool bAsked = (P.Town == RowIndex);
		const double Off = FVector::DistSquared2D(P.Pos, Row.Middle);
		// One asked from beyond a minute's ride holds nothing yet: the place asks one nearer meanwhile.
		Out.Staying += (bAsked && Off <= Hold && P.TownUntil > Now + 60.0) ? 1 : 0;
		Out.AskedFar += (bAsked && Off > Hold) ? 1 : 0;
		if (Off > Reach)
		{
			Out.Coming += bAsked ? 1 : 0;
			Out.Asked += bAsked ? 1 : 0;
			continue;
		}
		++Out.Inside;
		Out.Asked += bAsked ? 1 : 0;
		// A party that stands at the place's point: its leader was asked for it.
		const int32 LeaderId = Parties.IsValidIndex(P.Party) ? Parties[P.Party].Leader : INDEX_NONE;
		const bool bPartyHere = Players.IsValidIndex(LeaderId) && Players[LeaderId].Town == RowIndex && Players[LeaderId].TownDo == EBSAITownDo::Party;
		// (Crossing and riding by the speed he goes, not by what he means to do: one held by a thing or by his slot does
		// not cross; the reviewer's read of E5, finding 5.)
		const bool bGoing = P.Speed > 30.f;
		if (P.bMounted && P.Move != EBSAIMove::None && bGoing)
		{
			++Out.Riding;
		}
		else if (P.bMounted)
		{
			++Out.Standing;   // in the saddle, standing: no crossing (the reviewer's read of E4, finding 9)
		}
		else if (bPartyHere)
		{
			++Out.InParty;
		}
		else if (Gatherings.IsValidIndex(P.Gathering))
		{
			++Out.Talking;
		}
		else if (P.Pose == EBSAIPose::Sitting && P.Move == EBSAIMove::None)
		{
			++Out.Sitting;
		}
		else if ((P.Move == EBSAIMove::Path || P.Move == EBSAIMove::Follow) && bGoing)
		{
			++Out.Crossing;
		}
		else
		{
			++Out.Standing;
		}
	}
}

// ------------------------------------------------------------------------------------------------ who comes

int32 UBSAIPlayerSubsystem::FindTownComer(int32 RowIndex, bool bPartyLeader) const
{
	const FBSAITownRow& Row = TownRows[RowIndex];
	// One of his look is in it already, or asked to it.
	auto LookThere = [this, &Row, RowIndex](const FBSAIPlayer& P)
	{
		for (const FBSAIPlayer& Other : Players)
		{
			if (Other.bOnline && Other.Id != P.Id && Other.LookId == P.LookId && Other.Activity != EBSAIActivity::LoggingOut
				&& (Other.Town == RowIndex || FVector::DistSquared2D(StandPointOf(Other), Row.Middle) < FMath::Square(static_cast<double>(Row.Radius))))
			{
				return true;
			}
		}
		return false;
	};
	int32 Best = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();
	for (const FBSAIPlayer& P : Players)
	{
		// Free: online and on his own day, not leaving, not with the player, not in the air, a circle, a fight or on a seat.
		if (!P.bOnline || P.Town != INDEX_NONE || Now < P.TownRest || P.Activity == EBSAIActivity::LoggingOut || P.Activity == EBSAIActivity::Follow
			|| P.bInPlayerParty || P.bGliding || P.Gathering != INDEX_NONE || P.TravelOrder != INDEX_NONE || P.Unit.IsValid() || LevelSeats.IsValidIndex(P.Seat))
		{
			continue;
		}
		// A party comes only to stand at the party's point; nobody else in a party is asked.
		const bool bLeads = Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id && Parties[P.Party].Members.Num() > 0;
		if (bPartyLeader != bLeads || (!bLeads && P.Party != INDEX_NONE))
		{
			continue;
		}
		// Who is within a minute's ride first (the town's kinds first among them), one of a look already there after the
		// others, and one from further out only when nobody nearer is free.
		const double Distance = FVector::Dist2D(P.Pos, Row.Middle);
		double Score = Distance;
		if (!IsTownKind(P))
		{
			Score *= Settings->TownOtherKindFactor;
		}
		if (Settings->bVariedCrowd && LookThere(P))
		{
			Score += 1.0e8;
		}
		if (Distance > FMath::Max(Row.Radius, Settings->TownHoldReach))
		{
			Score += 1.0e9;
		}
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = P.Id;
		}
	}
	return Best;
}

void UBSAIPlayerSubsystem::AskToTown(FBSAIPlayer& P, int32 RowIndex, bool bAtOnce)
{
	P.Town = RowIndex;
	P.TownDo = EBSAITownDo::None;
	P.TownUntil = Now + Random.FRandRange(Settings->TownStayMinSeconds, FMath::Max(Settings->TownStayMaxSeconds, Settings->TownStayMinSeconds));
	++TownRows[RowIndex].Asked;
	if (bAtOnce)
	{
		// The first fill: there already and busy, as everyone else is. (His way is looked for at once, never over frames:
		// he is put at its end now; fx-next-10dec.)
		TGuardValue<bool> AtOnce(bWaySearchesSpread, false);
		NextStep(P);
		if (P.Move == EBSAIMove::Path && P.Path.IsValid())
		{
			P.Pos = P.Path.Points.Last().Pos;
			P.Yaw = P.SpotYaw;
			P.Move = EBSAIMove::None;
			P.bArrived = true;
			P.bMounted = false;
			OnArrive(P);
			if (!Gatherings.IsValidIndex(P.Gathering))
			{
				P.PhaseEnd = Now + P.StepSeconds * Random.FRandRange(0.15f, 1.f);   // part of his while there is done (a circle keeps its own end)
			}
		}
		if (Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id)
		{
			for (const int32 MemberId : Parties[P.Party].Members)
			{
				FBSAIPlayer& Member = Players[MemberId];
				Member.bMounted = false;
				// At his slot only where a body can stand there (no seat, no wall between, not in a building, room); else he
				// follows from where he is (the reviewer's read of E4, finding 5).
				FVector Slot = FormationSlot(Member, P.Pos, P.Yaw, false);
				KeepOffSeats(Slot);
				KeepSlotOpen(Slot, P.Pos);
				// (At the height its ground was found at: the reviewer's read of E5, finding 2.)
				FVector Ground = Slot;
				if (IsClearStand(Slot, &Ground))
				{
					Member.Pos = Ground;
					Member.Target = Ground;
				}
			}
		}
		return;
	}
	// He finishes what he does in a moment, or turns from his way now.
	if (P.Activity == EBSAIActivity::Roam)
	{
		P.RoamEnd = Now;
	}
	if (P.Phase == 2)
	{
		P.PhaseEnd = FMath::Min(P.PhaseEnd, Now + Random.FRandRange(0.5f, 3.f));
	}
	else if (P.Phase == 1)
	{
		P.Phase = 0;
	}
}

bool UBSAIPlayerSubsystem::ReleaseFarAsked(int32 RowIndex)
{
	const FBSAITownRow& Row = TownRows[RowIndex];
	FBSAIPlayer* Far = nullptr;
	double FarOff = FMath::Square(static_cast<double>(FMath::Max(Row.Radius, Settings->TownHoldReach)));
	for (FBSAIPlayer& P : Players)
	{
		const bool bLeads = Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id;
		const double Off = FVector::DistSquared2D(P.Pos, Row.Middle);
		if (P.bOnline && P.Town == RowIndex && !bLeads && Off > FarOff)
		{
			FarOff = Off;
			Far = &P;
		}
	}
	if (!Far)
	{
		return false;
	}
	// His while there is over before he came: his own day again, and he turns from his way now. (He is no longer asked
	// here at once: while he still was, the place could let the same one give way again and ask past its cap.)
	Far->TownUntil = Now;
	Far->Town = INDEX_NONE;
	Far->TownDo = EBSAITownDo::None;
	Far->TownRest = Now + Settings->TownRestSeconds;
	if (Far->Phase == 1)
	{
		Far->Phase = 0;
	}
	++TownGaveWay;
	++TownReleased;
	return true;
}

void UBSAIPlayerSubsystem::UpdateTown(bool bAtOnce)
{
	if (!Settings->bTownLife || TownRows.Num() == 0)
	{
		return;
	}
	for (int32 RowIndex = 0; RowIndex < TownRows.Num(); ++RowIndex)
	{
		FBSAITownCount Seen;
		CountTown(RowIndex, Seen);
		if (Seen.Crossing + Seen.Riding > 0)
		{
			TownRows[RowIndex].LastCrossed = Now;
		}
	}
	for (int32 RowIndex = 0; RowIndex < TownRows.Num(); ++RowIndex)
	{
		const FBSAITownRow& Row = TownRows[RowIndex];
		const FBSAITownPlace& Want = Settings->TownPlaces[Row.Row];

		// One party at a time stands at the party's point (and its members with it).
		if (Row.bParty)
		{
			bool bHasParty = false;
			for (const FBSAIPlayer& P : Players)
			{
				if (P.bOnline && P.Town == RowIndex && Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id)
				{
					bHasParty = true;
					break;
				}
			}
			if (!bHasParty)
			{
				const int32 Leader = FindTownComer(RowIndex, true);
				if (Leader != INDEX_NONE)
				{
					AskToTown(Players[Leader], RowIndex, bAtOnce);
				}
			}
		}

		// Those who cross it and ride across it spend part of their while outside: they are asked over its least. What
		// holds it: the others in it now, and those asked who stay a minute yet, in it or within a minute's ride of it
		// (counting only who is in it asked one after another, 24 for 12 at the court, e3a; counting all who were asked
		// left the court and the inn thin for minutes while they rode in from two kilometres, e3b).
		const int32 Wanted = Want.Least + Want.Crossing + Want.Riding;
		if (!bAtOnce && Want.Most > 0)
		{
			// Over its most (those on their own day come and go through it as well): one asked goes back to his day. Its own
			// first, one who stands about, then one on his way in; then one another place asked who stands about in it, and
			// only while that place keeps its least without him (the inn's front and the market row lie at the square's edge,
			// e4a; an overfull square let a neighbour's last standers go: the reviewer's read of E5, finding 5).
			FBSAITownCount Over;
			CountTown(RowIndex, Over);
			if (Over.Inside > Want.Most)
			{
				FBSAIPlayer* Goes = nullptr;
				int32 GoesRank = 3;
				for (FBSAIPlayer& P : Players)
				{
					if (!P.bOnline || !TownRows.IsValidIndex(P.Town) || P.Party != INDEX_NONE || P.Gathering != INDEX_NONE || LevelSeats.IsValidIndex(P.Seat)
						|| P.Activity == EBSAIActivity::LoggingOut || FVector::DistSquared2D(P.Pos, Row.Middle) > FMath::Square(static_cast<double>(Row.Radius)))
					{
						continue;
					}
					const bool bStands = P.TownDo == EBSAITownDo::Stand && P.Phase == 2;
					int32 Rank = 3;
					if (P.Town == RowIndex)
					{
						Rank = bStands ? 0 : ((P.Phase == 1 && P.TownDo != EBSAITownDo::Sit) ? 1 : 3);
					}
					else if (bStands && GoesRank > 2)
					{
						const FBSAITownRow& Theirs = TownRows[P.Town];
						FBSAITownCount TheirCount;
						CountTown(P.Town, TheirCount);
						const bool bInTheirs = FVector::DistSquared2D(P.Pos, Theirs.Middle) <= FMath::Square(static_cast<double>(Theirs.Radius));
						if (!bInTheirs || TheirCount.Inside - 1 >= Settings->TownPlaces[Theirs.Row].Least)
						{
							Rank = 2;
						}
					}
					if (Rank < GoesRank)
					{
						GoesRank = Rank;
						Goes = &P;
					}
				}
				if (Goes)
				{
					Goes->TownUntil = Now;
					Goes->PhaseEnd = FMath::Min(Goes->PhaseEnd, Now);
					if (Goes->Activity == EBSAIActivity::Roam)
					{
						Goes->RoamEnd = Now;
					}
					if (Goes->Phase == 1)
					{
						Goes->Phase = 0;
					}
					++TownLetGo;
				}
			}
		}
		for (int32 Guard = bAtOnce ? Wanted + 4 : 1; Guard > 0; --Guard)
		{
			FBSAITownCount Count;
			CountTown(RowIndex, Count);
			const int32 Holding = (Count.Inside - (Count.Asked - Count.Coming)) + Count.Staying;
			if (Holding >= Wanted)
			{
				break;
			}
			// Never past its most: those in it and those asked on their way to it (piece E6: the square stood at 18 to 20 of
			// its 16 while it asked more).
			if (!bAtOnce && Want.Most > 0 && Count.Inside + Count.Coming >= Want.Most)
			{
				break;
			}
			const int32 Comer = FindTownComer(RowIndex, false);
			if (Comer == INDEX_NONE)
			{
				break;
			}
			// As many asked as it may have: one asked from beyond a minute's ride gives way to one near and free now.
			if (Count.Asked >= Wanted + 2)
			{
				const bool bNear = FVector::DistSquared2D(Players[Comer].Pos, Row.Middle) <= FMath::Square(static_cast<double>(FMath::Max(Row.Radius, Settings->TownHoldReach)));
				if (!bNear || Count.AskedFar == 0 || !ReleaseFarAsked(RowIndex))
				{
					break;
				}
			}
			AskToTown(Players[Comer], RowIndex, bAtOnce);
		}
	}
}

// ------------------------------------------------------------------------------------------------ what he does there

void UBSAIPlayerSubsystem::TownTravel(FBSAIPlayer& P, int32 PlaceIndex, const FVector& To, float Yaw, EBSAIActivity Activity, float Seconds, bool bMayRide)
{
	P.Activity = Activity;
	P.Area = PlaceIndex;
	P.Word = NAME_None;
	P.ArriveSituation = NAME_None;
	P.Says = { TownSaysSquare, TownSaysIdle };
	P.bMayRide = bMayRide;
	P.bStayMounted = false;
	P.StepSeconds = Seconds;
	P.SpotYaw = Yaw;
	P.TwinMoves = 0;
	FVector Point = To;
	TownKeepOffBasins(Settings, Point, 150.f);
	KeepOffSeats(Point);
	StartTravel(P, Point, !bMayRide);
}

bool UBSAIPlayerSubsystem::BeginTownStep(FBSAIPlayer& P)
{
	const bool bLeads = Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id;
	const bool bOver = !Settings->bTownLife || !TownRows.IsValidIndex(P.Town) || Now >= P.TownUntil
		|| (P.Party != INDEX_NONE && !bLeads)
		|| (bLeads && !TownRows[P.Town].bParty);
	if (bOver)
	{
		// His while is over: his own day again, where he left it.
		P.Town = INDEX_NONE;
		P.TownDo = EBSAITownDo::None;
		P.TownRest = Now + Settings->TownRestSeconds;
		++TownReleased;
		return false;
	}

	FBSAITownRow& Row = TownRows[P.Town];
	const FBSAITownPlace& Want = Settings->TownPlaces[Row.Row];
	const int32 PlaceIndex = Row.Place;
	const uint8 Last = P.TownDo;
	const float Stay = Random.FRandRange(Settings->TownDoMinSeconds, FMath::Max(Settings->TownDoMaxSeconds, Settings->TownDoMinSeconds));
	const float Pause = Random.FRandRange(Settings->TownCrossPauseMin, FMath::Max(Settings->TownCrossPauseMax, Settings->TownCrossPauseMin));
	auto Begin = [this](uint8 Do) { ++TownStepsBegun[Do]; };
	auto FacingMiddle = [&Row](const FVector& From) { return static_cast<float>((Row.Middle - From).Rotation().Yaw); };

	// A party's leader: to the party's point, where his party stands in a ring round him; then it sets off out through
	// the first of the place's ways across (the gate) and comes back to gather again, until his while is over.
	if (bLeads)
	{
		if (Last == EBSAITownDo::Party && Row.Through.Num() > 0)
		{
			const FVector Out = TownFarPoint(P.Town, Row.Through[0]);
			P.TownDo = EBSAITownDo::Cross;
			Begin(EBSAITownDo::Cross);
			TownTravel(P, Row.Through[0], Out, FacingMiddle(Out), EBSAIActivity::Idle, Random.FRandRange(10.f, 25.f), true);
			return true;
		}
		P.TownDo = EBSAITownDo::Party;
		Begin(EBSAITownDo::Party);
		++Row.Parties;
		TownTravel(P, PlaceIndex, Row.PartyAt, FacingMiddle(Row.PartyAt), EBSAIActivity::Idle,
			Random.FRandRange(Settings->TownPartyMinSeconds, FMath::Max(Settings->TownPartyMaxSeconds, Settings->TownPartyMinSeconds)), true);
		return true;
	}

	// A point in the open middle of the place, where the picture of it is: not at its edge, not in a basin.
	auto PointIn = [this, &Row](float MinShare, float MaxShare)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Out = Row.Radius * FMath::Sqrt(Random.FRandRange(MinShare * MinShare, MaxShare * MaxShare));
		FVector Point = Row.Middle + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
		TownKeepOffBasins(Settings, Point, 260.f);
		return Point;
	};
	// A point fits where a body can stand (not in a building, room for him: e4a's inn and house) and not in the circle of a
	// larger public place (the inn's front and the market row lie at the square's edge: their people stood in its count, e4a).
	auto PointFits = [this, &Row](const FVector& Point)
	{
		for (const FBSAITownRow& Other : TownRows)
		{
			if (&Other != &Row && Other.Radius > Row.Radius && FVector::DistSquared2D(Point, Other.Middle) < FMath::Square(static_cast<double>(Other.Radius)))
			{
				return false;
			}
		}
		return IsClearStand(Point);
	};
	// The same, clear of one of his look where a few draws find such a point (e3b: the circles drew look-alikes together).
	// Nine draws; of those that fit, the first clear of his look, else the first; none fits: where he stands if that is in the
	// place and fits, else the place's middle off its basin, which his travel looks at once more (the ninth draw went
	// unchecked: the reviewer's read of E5, finding 3).
	auto PointClear = [this, &P, &Row, &PointIn, &PointFits](float MinShare, float MaxShare, bool bBodyToo)
	{
		FVector Fit = FVector::ZeroVector;
		bool bFit = false;
		for (int32 Try = 0; Try < 9; ++Try)
		{
			const FVector Point = PointIn(MinShare, MaxShare);
			if (!PointFits(Point))
			{
				continue;
			}
			if (!Settings->bVariedCrowd || !TwinNear(P, Point, bBodyToo))
			{
				return Point;
			}
			if (!bFit)
			{
				Fit = Point;
				bFit = true;
			}
		}
		if (bFit)
		{
			return Fit;
		}
		if (FVector::DistSquared2D(P.Pos, Row.Middle) < FMath::Square(static_cast<double>(Row.Radius) * MaxShare) && PointFits(P.Pos))
		{
			return P.Pos;
		}
		FVector Middle = Row.Middle;
		TownKeepOffBasins(Settings, Middle, 260.f);
		return Middle;
	};

	FBSAITownCount Count;
	CountTown(P.Town, Count, P.Id);
	// Those this place asked who cross it or ride across it now, wherever they are: one waits at its far side outside it, so
	// counted where they were every look sent another across, and its people stood outside it (piece E6: the market row 3
	// to 5 of its least 6, four of its asked on their way or across).
	// (One crosser more than it wants may be out at a far side while another crosses: with no more than it wants, the inn's
	// front went 26 to 55 s with nobody crossing it, e6a. Those on their way to a seat count as sitting: e6a's square had
	// five sitting of its three.)
	int32 CrossersAsked = 0;
	int32 RidersAsked = 0;
	int32 SittersWalking = 0;
	for (const FBSAIPlayer& Other : Players)
	{
		if (Other.bOnline && Other.Id != P.Id && Other.Town == P.Town)
		{
			CrossersAsked += Other.TownDo == EBSAITownDo::Cross ? 1 : 0;
			RidersAsked += Other.TownDo == EBSAITownDo::Ride ? 1 : 0;
			SittersWalking += (Other.TownDo == EBSAITownDo::Sit && Other.Phase == 1) ? 1 : 0;
		}
	}

	// Across the place: to the one of its far sides furthest from him, so that his way runs through it.
	auto AcrossTo = [this, &Row, &P](FVector& OutPoint) -> int32
	{
		int32 Far = INDEX_NONE;
		double FarDistance = -1.0;
		for (const int32 Other : Row.Through)
		{
			const double Distance = FVector::DistSquared2D(Graph.Places[Other].Centre, P.Pos);
			if (Distance > FarDistance)
			{
				FarDistance = Distance;
				Far = Other;
			}
		}
		if (Far == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		OutPoint = TownFarPoint(P.Town, Far);
		return Far;
	};

	// What the place lacks most.
	FVector Point;
	if (Count.Riding < Want.Riding && RidersAsked < Want.Riding && !P.MountId.IsNone())
	{
		const int32 Far = AcrossTo(Point);
		if (Far != INDEX_NONE)
		{
			P.TownDo = EBSAITownDo::Ride;
			Begin(EBSAITownDo::Ride);
			TownTravel(P, Far, Point, FacingMiddle(Point), EBSAIActivity::Idle, Pause, true);
			P.bStayMounted = true;   // in the saddle while he waits at the far side; then back across
			return true;
		}
	}
	FBSAIRoutineStep Step;
	Step.Place = Graph.Places[PlaceIndex].Id;
	Step.MinSeconds = Stay;
	Step.MaxSeconds = Stay;
	Step.Says = { TownSaysSquare, TownSaysIdle };
	Step.bMayRide = true;
	if (Count.Sitting + SittersWalking < Want.Sitting && Last != EBSAITownDo::Sit && FindSeatFor(P, PlaceIndex) != INDEX_NONE)
	{
		Step.Activity = EBSAIActivity::Sit;
		P.TownDo = EBSAITownDo::Sit;
		Begin(EBSAITownDo::Sit);
		BeginStep(P, Step);
		return true;
	}
	// Talk: a circle of the place with room, else a new one in its open middle, and those asked who stand about near
	// come over. One who just talked may start the next when nobody talks there now (a circle's end left none).
	if (Count.Talking < Want.Talking && (Last != EBSAITownDo::Talk || Count.Talking < 2) && P.Party == INDEX_NONE)
	{
		int32 Circle = INDEX_NONE;
		for (int32 Index = 0; Index < Gatherings.Num() && Circle == INDEX_NONE; ++Index)
		{
			const FBSAIGathering& Open = Gatherings[Index];
			if (Open.bActive && Open.Place == PlaceIndex && Open.Members.Num() < Open.Size && Open.EndTime - Now > 25.0
				&& FVector::DistSquared2D(Open.Centre, Row.Middle) <= FMath::Square(static_cast<double>(Row.Radius))
				&& !(Settings->bVariedCrowd && (LookAmong(P, Open.Members) || TwinNear(P, Open.Centre, false))))
			{
				Circle = Index;
			}
		}
		if (Circle == INDEX_NONE)
		{
			Circle = OpenGathering(PlaceIndex, PointClear(0.2f, FMath::Max(Row.TalkShare, 0.25f), false), INDEX_NONE, Random.RandRange(3, 4), Stay + Random.FRandRange(20.f, 60.f));
			Gatherings[Circle].Says = Step.Says;
		}
		SeatInGathering(P, Circle);
		for (FBSAIPlayer& Other : Players)
		{
			if (Gatherings[Circle].Members.Num() >= Gatherings[Circle].Size)
			{
				break;
			}
			if (Other.bOnline && Other.Town == P.Town && Other.Id != P.Id && Other.TownDo == EBSAITownDo::Stand && Other.Phase == 2 && Other.Gathering == INDEX_NONE
				&& Other.Party == INDEX_NONE && !Other.bMounted && !LevelSeats.IsValidIndex(Other.Seat) && FVector::DistSquared2D(Other.Pos, Gatherings[Circle].Centre) < FMath::Square(3000.0)
				&& !(Settings->bVariedCrowd && (LookAmong(Other, Gatherings[Circle].Members) || TwinNear(Other, Gatherings[Circle].Centre, false))))
			{
				ReleaseSpot(Other);
				SeatInGathering(Other, Circle);
				Other.TownDo = EBSAITownDo::Talk;
			}
		}
		P.TownDo = EBSAITownDo::Talk;
		Begin(EBSAITownDo::Talk);
		return true;
	}
	if (Count.Crossing < Want.Crossing && CrossersAsked <= Want.Crossing && Last != EBSAITownDo::Cross)
	{
		const int32 Far = AcrossTo(Point);
		if (Far != INDEX_NONE)
		{
			P.TownDo = EBSAITownDo::Cross;
			Begin(EBSAITownDo::Cross);
			TownTravel(P, Far, Point, FacingMiddle(Point), EBSAIActivity::Idle, Pause, false);
			return true;
		}
	}
	// Standing about: before a stall now and then where the place has stalls, else at a point in its open middle.
	P.TownDo = EBSAITownDo::Stand;
	Begin(EBSAITownDo::Stand);
	if (Graph.CountSpots(PlaceIndex, TownSpotStall) > 0 && Random.FRand() < 0.5f)
	{
		Step.Activity = EBSAIActivity::Roam;
		Step.Word = TownWordBrowse;
		BeginStep(P, Step);
		return true;
	}
	const FVector StandAt = PointClear(0.1f, FMath::Max(Row.StandShare, 0.15f), true);
	TownTravel(P, PlaceIndex, StandAt, FacingMiddle(StandAt), EBSAIActivity::Idle, Stay, false);
	return true;
}

FVector UBSAIPlayerSubsystem::TownFarPoint(int32 RowIndex, int32 PlaceIndex)
{
	const FBSAITownRow& Row = TownRows[RowIndex];
	const FBSRoutePlace& Place = Graph.Places[PlaceIndex];
	// The routes' place's middle is a building's for an inn, a hall, a tea house or a workshop (the graph calls them open):
	// one of the public places is crossed to at its own middle (the inn's front is outside its door), any other at a
	// point near its middle moved out before its wall on the side of the place he crosses (the reviewer's read of E4,
	// finding 4; e4a: two inside the tea house's house at pl_blue_roof).
	FVector Middle = Place.Centre;
	float Room = Place.bOpen ? FMath::Min(Place.Radius * 0.4f, 600.f) : 60.f;
	for (const FBSAITownRow& Other : TownRows)
	{
		if (Other.Place == PlaceIndex)
		{
			Middle = Other.Middle;
			Room = FMath::Min(Other.Radius * 0.3f, 600.f);
			break;
		}
	}
	FVector Point = Middle;
	bool bFits = false;
	for (int32 Try = 0; Try < 6 && !bFits; ++Try)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Out = Room * FMath::Sqrt(Random.FRand());
		Point = Middle + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
		TownKeepOffBasins(Settings, Point, 150.f);
		KeepInTheOpen(Point, Row.Middle);
		bFits = IsClearStand(Point);
	}
	// None fits: the far place's own road (the sixth rejected point was gone to: the reviewer's read of E5, finding 3).
	if (!bFits && Graph.Nodes.IsValidIndex(Place.Node))
	{
		Point = Graph.Nodes[Place.Node].Pos;
	}
	return Point;
}

// ------------------------------------------------------------------------------------------------ the test's lines

int32 UBSAIPlayerSubsystem::LogTown(bool bExpect, const FString& Label)
{
	if (TownRows.Num() == 0)
	{
		if (bExpect)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectTown %s: NO, no public places (the routes have none of TownPlaces, or the crowd has not begun)"), *Label);
			return 1;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAITown %s: no public places (the routes have none of TownPlaces, or the crowd has not begun)"), *Label);
		return 0;
	}
	int32 Failed = 0;
	for (int32 RowIndex = 0; RowIndex < TownRows.Num(); ++RowIndex)
	{
		const FBSAITownRow& Row = TownRows[RowIndex];
		const FBSAITownPlace& Want = Settings->TownPlaces[Row.Row];
		FBSAITownCount Count;
		CountTown(RowIndex, Count);

		// Who is there, and what each does now.
		FString Who;
		const double Reach = FMath::Square(static_cast<double>(Row.Radius));
		for (const FBSAIPlayer& P : Players)
		{
			if (!P.bOnline || P.Activity == EBSAIActivity::LoggingOut || FVector::DistSquared2D(P.Pos, Row.Middle) > Reach)
			{
				continue;
			}
			const TCHAR* Doing = P.bMounted ? (P.Move == EBSAIMove::None ? TEXT("in the saddle") : TEXT("rides"))
				: (P.Activity == EBSAIActivity::Follow ? TEXT("in a party")
				: (Gatherings.IsValidIndex(P.Gathering) ? TEXT("talks")
				: (P.Pose == EBSAIPose::Sitting && P.Move == EBSAIMove::None ? (LevelSeats.IsValidIndex(P.Seat) ? TEXT("sits on a seat") : TEXT("sits"))
				: (P.Move != EBSAIMove::None ? TEXT("walks") : TEXT("stands")))));
			Who += FString::Printf(TEXT("%s%s %s%s"), Who.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, Doing, P.Town == RowIndex ? TEXT(" (asked)") : TEXT(""));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAITown %s at %s: %d in it (least %d, most %d): sitting %d, in talk %d, standing %d, crossing on foot %d, riding %d, a party at its point %d | asked by the town: %d in it, %d on their way or across (%d beyond a minute's ride) | since the start: %d asked, %d parties, %d went back to their day (%d asked from far gave way to one nearer, %d let go over a most) | who: %s"),
			*Label, *Want.Place.ToString(), Count.Inside, Want.Least, Want.Most, Count.Sitting, Count.Talking, Count.Standing, Count.Crossing, Count.Riding, Count.InParty,
			Count.Asked - Count.Coming, Count.Coming, Count.AskedFar, Row.Asked, Row.Parties, TownReleased, TownGaveWay, TownLetGo, Who.IsEmpty() ? TEXT("nobody") : *Who);

		if (bExpect)
		{
			// A handful at any moment: its least less one (one may just have stepped out), and of what it is to have, someone doing it.
			TArray<FString> Short;
			if (Count.Inside < Want.Least - 1)
			{
				Short.Add(FString::Printf(TEXT("only %d in it, its least is %d"), Count.Inside, Want.Least));
			}
			if (Want.Sitting > 0 && Count.Sitting == 0)
			{
				Short.Add(TEXT("nobody sits"));
			}
			// (Each thing it is to have, by itself: a party at its point is no talk, a parked mount no crossing; the reviewer's read of E4, finding 9.)
			if (Want.Talking > 0 && Count.Talking < 2)
			{
				Short.Add(TEXT("nobody stands in talk"));
			}
			const double SinceCrossed = Now - Row.LastCrossed;
			if (Want.Crossing + Want.Riding > 0 && Count.Crossing + Count.Riding == 0 && SinceCrossed > Settings->TownCrossedWithin)
			{
				Short.Add(SinceCrossed > 1.0e8 ? FString(TEXT("nobody crosses it (nobody crossed it yet)")) : FString::Printf(TEXT("nobody crosses it (the last %.0f s ago)"), SinceCrossed));
			}
			if (Want.Most > 0 && Count.Inside > Want.Most)
			{
				Short.Add(FString::Printf(TEXT("%d in it, more than its most of %d"), Count.Inside, Want.Most));
			}
			if (Short.Num() == 0)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectTown %s at %s: yes, %d in it (least %d, most %d), %d sitting, %d in talk, %d crossing or riding, %d in a party"), *Label, *Want.Place.ToString(), Count.Inside, Want.Least, Want.Most, Count.Sitting, Count.Talking, Count.Crossing + Count.Riding, Count.InParty);
			}
			else
			{
				++Failed;
				UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectTown %s at %s: NO, %s"), *Label, *Want.Place.ToString(), *FString::Join(Short, TEXT("; ")));
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAITown %s since the start: steps begun %d to sit, %d to talk, %d to stand about, %d to cross, %d to ride across, %d to lead a party to its point; %d went back to their day"),
		*Label, TownStepsBegun[EBSAITownDo::Sit], TownStepsBegun[EBSAITownDo::Talk], TownStepsBegun[EBSAITownDo::Stand], TownStepsBegun[EBSAITownDo::Cross],
		TownStepsBegun[EBSAITownDo::Ride], TownStepsBegun[EBSAITownDo::Party], TownReleased);
	return Failed;
}

void UBSAIPlayerSubsystem::RestartTown(bool bOn)
{
	UBSAIPlayerSettings* Mutable = GetMutableDefault<UBSAIPlayerSettings>();
	Mutable->bTownLife = bOn;
	const bool bZone = bZoneGraph;
	// The same dice for both crowds: what differs is the towns' life alone.
	Random.Initialize(20261122);
	StartPopulationOn(-1, bZone);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAITownLife %d: the crowd anew, %s"), bOn ? 1 : 0,
		bOn ? TEXT("with the towns' public places kept peopled") : TEXT("as before (who is where is the design's routines alone)"));
}

// ------------------------------------------------------------------------------------------------ the test commands

void UBSAIPlayerCheats::BSAITown(const FString& Label)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogTown(false, Label);
	}
}

void UBSAIPlayerCheats::BSAIExpectTown(const FString& Label)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->LogTown(true, Label);
	}
}

void UBSAIPlayerCheats::BSAITownLife(int32 On)
{
	if (UBSAIPlayerSubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->RestartTown(On != 0);
	}
}
