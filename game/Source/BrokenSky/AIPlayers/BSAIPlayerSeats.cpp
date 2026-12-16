// AI players on the level's seats: the benches and the fountain's ring of Dawnglade, read from the quests' table of
// seats (Content/BrokenSky/Data/seats.json through UBSQuestSubsystem). One who is to sit at a place with seats, and
// now and then one who only stands about there, takes a free seat, sits down with the clips the player's hero sits
// with, stays his own while and goes on with his day. Never a chair of the design (the Sixth Chair is its quest's),
// never the spot the player is on or walks to, never two on one spot, never more than a share of the seats at once.
// The things with seats are discs on the ground that nobody stands on, idles at or walks across.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSNetSeatComponent.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"

namespace
{
	const FName EmoteSitWord(TEXT("sit"));

	double Dist2(const FVector2D& A, const FVector2D& B)
	{
		return FVector2D::Distance(A, B);
	}

	FVector2D Flat2(const FVector& V)
	{
		return FVector2D(V.X, V.Y);
	}

	/**
	 * The way round the things with seats from From to To: the points to walk through between the two (none if the
	 * straight line keeps off every thing). Discs are the things with the room kept round them.
	 */
	struct FSeatRound
	{
		FVector2D Centre;
		double Radius;
	};

	void SeatDetour(const TArray<FSeatRound, TInlineAllocator<16>>& Discs, const FVector& From, const FVector& To, TArray<FVector, TInlineAllocator<24>>& OutWay)
	{
		const FVector2D A = Flat2(From);
		const FVector2D B = Flat2(To);
		const FVector2D AB = B - A;
		const double LengthSquared = AB.SizeSquared();
		if (LengthSquared <= 1.0)
		{
			return;
		}
		struct FHit
		{
			double T;
			int32 Disc;
		};
		TArray<FHit, TInlineAllocator<8>> Hits;
		for (int32 Index = 0; Index < Discs.Num(); ++Index)
		{
			// Where the line comes nearest to the thing. At an end of the stretch he walks away from it, or straight
			// to a seat of it from its front: no way round is needed. (A hand's breadth inside the room does not count:
			// the way round is made of straight pieces.)
			const double T = FVector2D::DotProduct(Discs[Index].Centre - A, AB) / LengthSquared;
			if (T <= 0.0 || T >= 1.0 || Dist2(A + AB * T, Discs[Index].Centre) >= Discs[Index].Radius - 20.0)
			{
				continue;
			}
			Hits.Add({ T, Index });
		}
		Hits.Sort([](const FHit& L, const FHit& R) { return L.T < R.T; });
		FVector2D Cur = A;
		for (const FHit& Hit : Hits)
		{
			const FVector2D C = Discs[Hit.Disc].Centre;
			const double R = Discs[Hit.Disc].Radius;
			// Round it on the side the line already passes its middle.
			const double Cross = AB.X * (C.Y - A.Y) - AB.Y * (C.X - A.X);
			const double Side = Cross > 0.0 ? 1.0 : -1.0;
			const double FromDistance = Dist2(Cur, C);
			const double ToDistance = Dist2(B, C);
			const double FromAngle = FMath::Atan2(Cur.Y - C.Y, Cur.X - C.X);
			const double ToAngle = FMath::Atan2(B.Y - C.Y, B.X - C.X);
			// From outside: along the tangent. From inside (he rises from a seat, he goes to one): straight out, straight in.
			const double Start = FromAngle + Side * (FromDistance > R ? FMath::Acos(R / FromDistance) : 0.0);
			const double End = ToAngle - Side * (ToDistance > R ? FMath::Acos(R / ToDistance) : 0.0);
			double Sweep = FMath::Fmod(Side * (End - Start), 2.0 * UE_DOUBLE_PI);
			if (Sweep < 0.0)
			{
				Sweep += 2.0 * UE_DOUBLE_PI;
			}
			if (Sweep > 1.5 * UE_DOUBLE_PI)
			{
				Sweep = 0.0;   // the two tangents cross: one point is the way round
			}
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Sweep / FMath::DegreesToRadians(20.0)));
			const double Z = FMath::Lerp(From.Z, To.Z, Hit.T);
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const double Angle = Start + Side * Sweep * Step / Steps;
				Cur = C + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R;
				OutWay.Add(FVector(Cur.X, Cur.Y, Z));
			}
		}
	}
}

bool UBSAIPlayerSubsystem::IsPlayersSeat(FName SeatId) const
{
	return !SeatId.IsNone() && (bServerCrowd ? ServerPlayerSeats.Contains(SeatId) : SeatId == PlayerSeat);
}

void UBSAIPlayerSubsystem::ReadPlayersSeats()
{
	ServerPlayerSeats.Reset();
	if (!bServerCrowd)
	{
		return;
	}
	// (What the server itself set each player's hero on, in the moment it took his request: UBSQuestSubsystem::ServeSit.)
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const UBSNetSeatComponent* Seen = It->IsValid() ? UBSNetSeatComponent::Of((*It)->GetPawn()) : nullptr;
		if (Seen && !Seen->GetSeat().IsNone())
		{
			ServerPlayerSeats.Add(Seen->GetSeat());
		}
	}
}

double UBSAIPlayerSubsystem::PlayerSquared2D(const FVector& Point) const
{
	if (bServerCrowd)
	{
		return FMath::Square(static_cast<double>(DistanceToWatcher(Point)));
	}
	const ACharacter* Player = PlayerHero.Get();
	return Player ? FVector::DistSquared2D(Player->GetActorLocation(), Point) : TNumericLimits<double>::Max();
}

void UBSAIPlayerSubsystem::RoundSeats(FBSRoutePath& Path) const
{
	if (SeatDiscs.Num() == 0 || Path.Points.Num() < 2)
	{
		return;
	}
	TArray<FSeatRound, TInlineAllocator<16>> Discs;
	for (const FBSAISeatDisc& Disc : SeatDiscs)
	{
		Discs.Add({ Disc.Centre, static_cast<double>(Disc.Radius + Settings->SeatKeepOff) });
	}
	// A point of a road that lies in a thing's room (the lanes of the square meet at the fountain) is left out; the
	// path's own ends stay (he stands where he stands, and a seat's point is at its thing).
	TArray<FBSPathPoint> Old;
	bool bChanged = false;
	for (int32 Index = 0; Index < Path.Points.Num(); ++Index)
	{
		bool bInside = false;
		if (Index > 0 && Index < Path.Points.Num() - 1)
		{
			for (const FSeatRound& Disc : Discs)
			{
				if (Dist2(Flat2(Path.Points[Index].Pos), Disc.Centre) < Disc.Radius - 20.0)
				{
					bInside = true;
					break;
				}
			}
		}
		if (bInside)
		{
			bChanged = true;
		}
		else
		{
			Old.Add(Path.Points[Index]);
		}
	}
	FBSRoutePath Out;
	Out.Add(Old[0].Pos, Old[0].HalfWidth, Old[0].bRide, Old[0].bRoad);
	TArray<FVector, TInlineAllocator<24>> Way;
	for (int32 Index = 1; Index < Old.Num(); ++Index)
	{
		Way.Reset();
		SeatDetour(Discs, Old[Index - 1].Pos, Old[Index].Pos, Way);
		for (const FVector& Point : Way)
		{
			Out.Add(Point, Old[Index - 1].HalfWidth, Old[Index - 1].bRide, Old[Index - 1].bRoad);
			bChanged = true;
		}
		Out.Add(Old[Index].Pos, Old[Index].HalfWidth, Old[Index].bRide, Old[Index].bRoad);
	}
	if (bChanged)
	{
		Out.Finish();
		Path = MoveTemp(Out);
	}
}

void UBSAIPlayerSubsystem::ReadSeats()
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Quests)
	{
		return;
	}
	const TArray<FBSQuestSeat>& Rows = Quests->GetSeats();
	// A chair of the design has its place only once the quests have found its ground.
	int32 Known = 0;
	for (const FBSQuestSeat& Row : Rows)
	{
		Known += (Row.Thing == INDEX_NONE || Row.bGrounded) ? 1 : 0;
	}
	if (Rows.Num() == SeatRowsRead && Known == SeatRowsKnown)
	{
		return;
	}
	if (Rows.Num() == 0 && LevelSeats.Num() == 0)
	{
		return;   // the quests have not read their seats yet: asked again next frame
	}
	SeatRowsRead = Rows.Num();
	SeatRowsKnown = Known;

	// Who holds what goes over to the new table by the seats' ids.
	TMap<FName, int32> Held;
	TMap<FName, FVector> Grounded;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		if (Seat.User != INDEX_NONE)
		{
			Held.Add(Seat.Id, Seat.User);
		}
		if (Seat.bGrounded)
		{
			Grounded.Add(Seat.Id, Seat.Stand);
		}
	}
	for (FBSAIPlayer& P : Players)
	{
		P.Seat = INDEX_NONE;
	}
	LevelSeats.Reset();
	SeatDiscs.Reset();
	PlaceSeats.Reset();

	int32 Open = 0;
	FString Kept;
	FString KeptForView;
	for (const FBSQuestSeat& Row : Rows)
	{
		if (Row.Thing != INDEX_NONE && !Row.bGrounded)
		{
			continue;
		}
		FBSAISeat Seat;
		Seat.Id = Row.Id;
		Seat.On = Row.On;
		Seat.Stand = Row.Stand;
		Seat.Middle = Row.Middle;
		Seat.Yaw = Row.Yaw;
		Seat.Height = Row.SeatHeight;
		Seat.bGrounded = Row.bGrounded;
		// A chair of the design is its quest's: it stays free for the player.
		Seat.bOpen = (Row.Thing == INDEX_NONE);
		if (const FVector* Was = Grounded.Find(Seat.Id); Was && !Seat.bGrounded)
		{
			Seat.Stand.Z = Was->Z;
			Seat.bGrounded = true;
		}
		// A seat in a view kept clear (the fountain's ring towards the square's main approach) is the player's alone too.
		Seat.bInView = IsInClearView(Seat.Stand);
		if (const int32* User = Held.Find(Seat.Id); User && Players.IsValidIndex(*User) && Seat.MayTake())
		{
			Seat.User = *User;
			Players[*User].Seat = LevelSeats.Num();
		}
		Open += Seat.MayTake() ? 1 : 0;
		if (!Seat.bOpen)
		{
			Kept += (Kept.IsEmpty() ? TEXT("") : TEXT(", ")) + Seat.Id.ToString();
		}
		else if (Seat.bInView)
		{
			KeptForView += (KeptForView.IsEmpty() ? TEXT("") : TEXT(", ")) + Seat.Id.ToString();
		}
		// Its thing, as a disc.
		int32 DiscIndex = SeatDiscs.IndexOfByPredicate([&Seat](const FBSAISeatDisc& Disc) { return Disc.On == Seat.On; });
		if (DiscIndex == INDEX_NONE)
		{
			DiscIndex = SeatDiscs.AddDefaulted();
			SeatDiscs[DiscIndex].On = Seat.On;
			SeatDiscs[DiscIndex].Height = Seat.Height;
		}
		Seat.Disc = DiscIndex;
		LevelSeats.Add(Seat);
	}
	for (int32 DiscIndex = 0; DiscIndex < SeatDiscs.Num(); ++DiscIndex)
	{
		FBSAISeatDisc& Disc = SeatDiscs[DiscIndex];
		FVector2D Sum = FVector2D::ZeroVector;
		int32 Count = 0;
		for (const FBSAISeat& Seat : LevelSeats)
		{
			if (Seat.Disc == DiscIndex)
			{
				Sum += Flat2(Seat.Middle);
				++Count;
			}
		}
		Disc.Centre = Sum / FMath::Max(Count, 1);
		float Reach = 0.f;
		for (const FBSAISeat& Seat : LevelSeats)
		{
			if (Seat.Disc == DiscIndex)
			{
				Reach = FMath::Max(Reach, static_cast<float>(Dist2(Flat2(Seat.Middle), Disc.Centre)));
				if (Seat.bGrounded)
				{
					Disc.GroundZ = static_cast<float>(Seat.Stand.Z);
					Disc.bGroundKnown = true;
				}
			}
		}
		Disc.Radius = Reach + Settings->SeatTopReach;
	}

	// Which seats a place has: those within reach of its edge.
	FString ByPlace;
	for (int32 PlaceIndex = 0; PlaceIndex < Graph.Places.Num(); ++PlaceIndex)
	{
		const FBSRoutePlace& Place = Graph.Places[PlaceIndex];
		TArray<int32> Near;
		for (int32 SeatIndex = 0; SeatIndex < LevelSeats.Num(); ++SeatIndex)
		{
			if (LevelSeats[SeatIndex].MayTake() && FVector::Dist2D(LevelSeats[SeatIndex].Stand, Place.Centre) <= Place.Radius + Settings->SeatPlaceReach)
			{
				Near.Add(SeatIndex);
			}
		}
		if (Near.Num() > 0)
		{
			ByPlace += FString::Printf(TEXT("%s%d at %s"), ByPlace.IsEmpty() ? TEXT("") : TEXT(", "), Near.Num(), *Place.Id.ToString());
			PlaceSeats.Add(PlaceIndex, MoveTemp(Near));
		}
	}

	// The spots laid out from the design's words that lie on a thing's top or against it move off it.
	int32 Moved = 0;
	int32 ViewMoved = 0;
	for (FBSRouteSpot& Spot : Graph.Spots)
	{
		const bool bOut = KeepClearView(Spot.Pos, &Spot.Yaw);
		ViewMoved += bOut ? 1 : 0;
		Moved += (KeepOffSeats(Spot.Pos) || bOut) ? 1 : 0;
	}

	// And whoever stands on one now, or is on his way to a point of one, has his point moved off it.
	for (FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Seat == INDEX_NONE && !P.bGliding && P.Activity != EBSAIActivity::Follow)
		{
			// (Out of a view kept clear too: one who stood in it when the level's seats were read walks out of it, and
			// one with no body that walks is put outside it.)
			if (KeepClearView(P.Target, &P.SpotYaw))
			{
				P.TargetYaw = P.SpotYaw;
				if (P.Move == EBSAIMove::None && P.Phase == 2 && P.Level != EBSAISimLevel::Full)
				{
					FVector Ground = P.Target;
					TraceGroundNear(P.Target, static_cast<float>(P.Pos.Z), Ground);
					P.Pos = Ground;
					P.Target = Ground;
					if (ABSAIPlayerController* Controller = P.Controller.Get())
					{
						Controller->PlaceKinematic(Ground, P.SpotYaw, FVector::ZeroVector);
					}
				}
			}
			KeepOffSeats(P.Target);
		}
	}

	UE_LOG(LogBrokenSky, Display, TEXT("AI seats: %d seats of the level on %d things; an AI player may take %d of them (%s), never more than %d at once and never more than %.0f%% of one thing's spots; kept for its quest: %s; kept free for a clear view: %s; %d spots to stand at moved off the things' tops or out of a view kept clear (%d out of a view)"),
		LevelSeats.Num(), SeatDiscs.Num(), Open, ByPlace.IsEmpty() ? TEXT("no place of the routes is near them") : *ByPlace,
		FMath::FloorToInt32(Open * Settings->SeatShare), Settings->SeatShare * 100.f, Kept.IsEmpty() ? TEXT("none") : *Kept, KeptForView.IsEmpty() ? TEXT("none") : *KeptForView, Moved, ViewMoved);
}

bool UBSAIPlayerSubsystem::KeepOffSeats(FVector& InOutPoint) const
{
	bool bMoved = false;
	for (const FBSAISeatDisc& Disc : SeatDiscs)
	{
		const double Keep = Disc.Radius + Settings->SeatKeepOff;
		const FVector2D Off = Flat2(InOutPoint) - Disc.Centre;
		const double Distance = Off.Size();
		if (Distance < Keep)
		{
			const FVector2D Out = Distance > 1.0 ? Off / Distance : FVector2D(1.0, 0.0);
			InOutPoint.X = Disc.Centre.X + Out.X * (Keep + 5.0);
			InOutPoint.Y = Disc.Centre.Y + Out.Y * (Keep + 5.0);
			bMoved = true;
		}
	}
	return bMoved;
}

namespace
{
	/**
	 * True if Point lies in the view's wedge, widened by Room cm to each side and at its far end (what stands round
	 * the point is kept out too). Out: the wedge's point, how far Point is from it and at what yaw, how far that is
	 * off the wedge's middle line, and the half angle that held.
	 */
	bool InView(const FBSRouteGraph& Graph, const FBSAIClearView& View, const FVector& Point, float Room, FVector2D& OutApex, double& OutDistance, float& OutYaw, float& OutDelta, float& OutHalf)
	{
		const int32 PlaceIndex = Graph.FindPlaceIndex(View.Place);
		OutHalf = FMath::Min(View.HalfAngle, 80.f);
		if (!Graph.Places.IsValidIndex(PlaceIndex) || OutHalf <= 0.f)
		{
			return false;
		}
		OutApex = Flat2(Graph.Places[PlaceIndex].Centre);
		const FVector2D Off = Flat2(Point) - OutApex;
		OutDistance = Off.Size();
		if (OutDistance < 1.0 || OutDistance > View.Reach + Room)
		{
			return false;
		}
		if (Room > 0.f)
		{
			OutHalf = FMath::Min(OutHalf + static_cast<float>(FMath::RadiansToDegrees(FMath::Asin(FMath::Min(static_cast<double>(Room) / OutDistance, 1.0)))), 85.f);
		}
		OutYaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Off.Y, Off.X)));
		OutDelta = FRotator::NormalizeAxis(OutYaw - View.Bearing);
		return FMath::Abs(OutDelta) < OutHalf;
	}
}

bool UBSAIPlayerSubsystem::IsInClearView(const FVector& Point) const
{
	for (const FBSAIClearView& View : Settings->ClearViews)
	{
		FVector2D Apex;
		double Distance = 0.0;
		float PointYaw = 0.f;
		float Delta = 0.f;
		float Half = 0.f;
		if (InView(Graph, View, Point, 0.f, Apex, Distance, PointYaw, Delta, Half))
		{
			return true;
		}
	}
	return false;
}

void UBSAIPlayerSubsystem::ExpectClearView()
{
	int32 Standing = 0;
	int32 Passing = 0;
	int32 Beside = 0;
	FString Who;
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.bInPlayerParty)
		{
			continue;   // (the player's own party stands where he leads it)
		}
		const ABSAIPlayerController* Controller = P.Controller.Get();
		const bool bSits = LevelSeats.IsValidIndex(P.Seat) && Controller && Controller->IsOnSeat();
		const bool bStands = bSits || (P.Move == EBSAIMove::None && P.Phase == 2) || (P.Move == EBSAIMove::Follow && P.Speed < 20.f);
		bool bIn = false;
		for (const FBSAIClearView& View : Settings->ClearViews)
		{
			FVector2D Apex;
			double Distance = 0.0;
			float PointYaw = 0.f;
			float Delta = 0.f;
			float Half = 0.f;
			if (InView(Graph, View, P.Pos, 0.f, Apex, Distance, PointYaw, Delta, Half))
			{
				bIn = true;
				if (bStands)
				{
					// (Why: what he does, and where his point is: in the view too, or outside it and he stopped short of it.)
					Who += FString::Printf(TEXT("%s%s %s %.0f cm from the middle of %s, %.0f degrees off the view's middle line%s (%s; %.0f cm from his point, which is %s)"),
						Who.IsEmpty() ? TEXT("") : TEXT("; "), *P.Entry.Identity.Name, bSits ? TEXT("sits") : TEXT("stands"), Distance, *View.Place.ToString(), Delta,
						P.HasBody() ? TEXT("") : TEXT(" (no body)"), *DoingText(P), FVector::Dist2D(P.Pos, P.Target), IsInClearView(P.Target) ? TEXT("in the view too") : TEXT("outside it"));
				}
			}
			else if (bStands && Distance >= 1.0 && Distance <= View.Reach)
			{
				++Beside;
			}
		}
		Standing += (bIn && bStands) ? 1 : 0;
		Passing += (bIn && !bStands) ? 1 : 0;
	}
	FString Views;
	for (const FBSAIClearView& View : Settings->ClearViews)
	{
		Views += FString::Printf(TEXT("%s%s, %.0f degrees to each side of yaw %.0f, %.0f cm out"), Views.IsEmpty() ? TEXT("") : TEXT("; "), *View.Place.ToString(), View.HalfAngle, View.Bearing, View.Reach);
	}
	FString KeptSeats;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		if (Seat.bInView)
		{
			KeptSeats += (KeptSeats.IsEmpty() ? TEXT("") : TEXT(", ")) + Seat.Id.ToString();
		}
	}
	if (Standing == 0 && Settings->ClearViews.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectClearView: yes, 0 AI players stand or sit inside a view kept clear (%s); %d stand or sit within its reach beside it, %d walk through it now; its seats no AI player takes: %s"),
			*Views, Beside, Passing, KeptSeats.IsEmpty() ? TEXT("none") : *KeptSeats);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectClearView: NO, %d AI players stand or sit inside a view kept clear (%s): %s; %d stand or sit within its reach beside it, %d walk through it now"),
			Standing, Views.IsEmpty() ? TEXT("the settings name none") : *Views, Who.IsEmpty() ? TEXT("nobody") : *Who, Beside, Passing);
	}
}

bool UBSAIPlayerSubsystem::KeepClearView(FVector& InOutPoint, float* InOutYaw, float Room) const
{
	bool bMoved = false;
	for (const FBSAIClearView& View : Settings->ClearViews)
	{
		FVector2D Apex;
		double Distance = 0.0;
		float PointYaw = 0.f;
		float Delta = 0.f;
		float Half = 0.f;
		if (!InView(Graph, View, InOutPoint, Room, Apex, Distance, PointYaw, Delta, Half))
		{
			continue;
		}
		// Mirrored over the nearer side at the same distance: the points of a row or a circle keep their room between them.
		const float Edge = View.Bearing + (Delta >= 0.f ? Half : -Half);
		const double Turned = FMath::DegreesToRadians(static_cast<double>(2.f * Edge - PointYaw));
		InOutPoint.X = Apex.X + FMath::Cos(Turned) * Distance;
		InOutPoint.Y = Apex.Y + FMath::Sin(Turned) * Distance;
		if (InOutYaw)
		{
			*InOutYaw = FRotator::NormalizeAxis(2.f * Edge - *InOutYaw);
		}
		bMoved = true;
	}
	return bMoved;
}

int32 UBSAIPlayerSubsystem::FindSeatFor(const FBSAIPlayer& P, int32 PlaceIndex)
{
	if (!Settings->bSeats)
	{
		return INDEX_NONE;
	}
	const TArray<int32>* Near = PlaceSeats.Find(PlaceIndex);
	if (!Near)
	{
		return INDEX_NONE;
	}
	// Never more than a share of the seats at once, and of one thing's spots: the player always finds one, on every bench.
	int32 Open = 0;
	int32 Taken = 0;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		Open += Seat.MayTake() ? 1 : 0;
		Taken += (Seat.MayTake() && Seat.User != INDEX_NONE && !Seat.bByHand) ? 1 : 0;
	}
	if (Taken >= FMath::FloorToInt32(Open * Settings->SeatShare))
	{
		return INDEX_NONE;
	}
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	TArray<int32, TInlineAllocator<32>> Free;
	for (const int32 SeatIndex : *Near)
	{
		const FBSAISeat& Seat = LevelSeats[SeatIndex];
		if (Seat.User != INDEX_NONE || IsPlayersSeat(Seat.Id))
		{
			continue;
		}
		int32 OfThing = 0;
		int32 TakenOfThing = 0;
		for (const FBSAISeat& Other : LevelSeats)
		{
			if (Other.Disc == Seat.Disc)
			{
				++OfThing;
				TakenOfThing += (Other.User != INDEX_NONE && !Other.bByHand) ? 1 : 0;
			}
		}
		if (TakenOfThing >= (OfThing <= 1 ? 1 : FMath::FloorToInt32(OfThing * Settings->SeatShare)))
		{
			continue;
		}
		Free.Add(SeatIndex);
	}
	// One at random that nobody stands on (the player, a villager, another AI player).
	while (Free.Num() > 0)
	{
		const int32 Pick = Random.RandRange(0, Free.Num() - 1);
		const int32 SeatIndex = Free[Pick];
		Free.RemoveAtSwap(Pick);
		FBSAISeat& Seat = LevelSeats[SeatIndex];
		// Not beside one of his own look (BSAIPlayerCrowd.cpp): another seat, or he stands.
		bool bBlocked = Settings->bVariedCrowd && TwinNear(P, Seat.Stand);
		const double Block = FMath::Square(static_cast<double>(Settings->SeatBlockedRadius));
		for (const FBSAIPlayer& Other : Players)
		{
			if (Other.bOnline && Other.Id != P.Id && FVector::DistSquared2D(Other.Pos, Seat.Stand) < Block)
			{
				bBlocked = true;
				break;
			}
		}
		const double FromPlayer = PlayerSquared2D(Seat.Stand);
		// (The quests' look below leaves out the one hero of single player. On a server a player who stands there is seen here.)
		bBlocked = bBlocked || (bServerCrowd && FromPlayer < Block);
		if (!bBlocked && Quests && FromPlayer < FMath::Square(static_cast<double>(Settings->CheapRadius)))
		{
			// Near the player the quests know who stands where (their villagers too).
			FVector Stand;
			float Yaw = 0.f;
			if (Quests->GetSeatPoint(Seat.Id, Stand, Yaw))
			{
				Seat.Stand = Stand;
				Seat.bGrounded = true;
				bBlocked = FVector::DistSquared2D(P.Pos, Seat.Stand) >= Block && Quests->IsSeatTaken(Seat.Id);
			}
		}
		if (!bBlocked)
		{
			return SeatIndex;
		}
	}
	return INDEX_NONE;
}

void UBSAIPlayerSubsystem::ClaimSeat(FBSAIPlayer& P, int32 SeatIndex)
{
	FBSAISeat& Seat = LevelSeats[SeatIndex];
	NoteShutRan(EBSAIOnlinePart::Sit, P.Entry.Identity.Name, TEXT("takes a seat"));
	Seat.User = P.Id;
	P.Seat = SeatIndex;
	P.SpotYaw = Seat.Yaw;
	if (!Seat.bGrounded && Graph.Places.IsValidIndex(P.Area))
	{
		Seat.Stand.Z = Graph.Places[P.Area].Centre.Z;   // a first guess; the ground is found when he is there
	}
	++Stats.SeatWalks;
	UE_CLOG(Settings->bSeatLog, LogBrokenSky, Display, TEXT("AI seats: %s goes to sit on %s, %.1f m away, for %.0f s"), *P.Entry.Identity.Name, *Seat.Id.ToString(),
		FVector::Dist2D(P.Pos, Seat.Stand) / 100.0, P.StepSeconds);
	StartTravel(P, Seat.Stand, true);
}

void UBSAIPlayerSubsystem::StepOffSeat(FBSAIPlayer& P)
{
	// A body steps forward off the seat as it rises (TickSeat). One with no body would keep the seat's point, which is inside
	// the bench: a body made for him in that moment finds the bench's top as its ground and stands on it.
	if (P.HasBody() || P.bGliding || !LevelSeats.IsValidIndex(P.Seat))
	{
		return;
	}
	const FVector Stand = LevelSeats[P.Seat].Stand;
	const double Near = FMath::Square(static_cast<double>(Settings->SeatArriveDistance));
	if (FVector::DistSquared2D(P.Pos, Stand) >= Near)
	{
		return;
	}
	if (KeepOffSeats(P.Pos))
	{
		UE_CLOG(Settings->bSeatLog, LogBrokenSky, Display, TEXT("AI seats: %s (no body) stands beside %s now"), *P.Entry.Identity.Name, *LevelSeats[P.Seat].Id.ToString());
	}
	if (FVector::DistSquared2D(P.Target, Stand) < Near)
	{
		P.Target = P.Pos;   // (where he stands is taken from it while he waits; clear of the seat already or not)
	}
}

void UBSAIPlayerSubsystem::ReleaseSeat(FBSAIPlayer& P)
{
	StepOffSeat(P);
	if (LevelSeats.IsValidIndex(P.Seat) && LevelSeats[P.Seat].User == P.Id)
	{
		LevelSeats[P.Seat].User = INDEX_NONE;
		LevelSeats[P.Seat].bByHand = false;
	}
	P.Seat = INDEX_NONE;
	if (ABSAIPlayerController* Controller = P.Controller.Get())
	{
		Controller->SetSeat(false);
	}
}

bool UBSAIPlayerSubsystem::SitOnSeat(FBSAIPlayer& P)
{
	ReadPlayersSeats();   // (a player may have been set on it since the seats' own tick)
	FBSAISeat& Seat = LevelSeats[P.Seat];
	if (IsPlayersSeat(Seat.Id))
	{
		YieldSeat(P, true);
		return false;
	}
	// Somebody stands on its point by now.
	const double Block = FMath::Square(static_cast<double>(Settings->SeatBlockedRadius));
	const double FromPlayer = PlayerSquared2D(Seat.Stand);
	bool bBlocked = FromPlayer < Block;
	for (const FBSAIPlayer& Other : Players)
	{
		if (Other.bOnline && Other.Id != P.Id && FVector::DistSquared2D(Other.Pos, Seat.Stand) < Block)
		{
			bBlocked = true;
			break;
		}
	}
	if (bBlocked)
	{
		YieldSeat(P, false);
		return false;
	}
	// The ground at the seat: the quests' own where the player is near (his hero sits on the same point), a look down otherwise.
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	FVector Stand;
	float Yaw = 0.f;
	if (Quests && FromPlayer < FMath::Square(static_cast<double>(Settings->CheapRadius)) && Quests->GetSeatPoint(Seat.Id, Stand, Yaw))
	{
		Seat.Stand = Stand;
		Seat.bGrounded = true;
	}
	else if (!Seat.bGrounded)
	{
		FVector Ground;
		if (TraceGroundNear(Seat.Stand, static_cast<float>(P.HasBody() ? P.Pos.Z : Seat.Stand.Z), Ground))
		{
			Seat.Stand.Z = Ground.Z;
		}
	}
	if (SeatDiscs.IsValidIndex(Seat.Disc) && Seat.bGrounded)
	{
		SeatDiscs[Seat.Disc].GroundZ = static_cast<float>(Seat.Stand.Z);
		SeatDiscs[Seat.Disc].bGroundKnown = true;
	}
	P.Target = Seat.Stand;
	P.SpotYaw = Seat.Yaw;
	P.TargetYaw = Seat.Yaw;
	if (!P.HasBody())
	{
		P.Pos = Seat.Stand;
		P.Yaw = Seat.Yaw;
	}
	P.Pose = EBSAIPose::Sitting;
	Emote(P, EmoteSitWord, false);
	++Stats.SeatSits;
	UE_CLOG(Settings->bSeatLog, LogBrokenSky, Display, TEXT("AI seats: %s sits down on %s for %.0f s (x=%.0f y=%.0f z=%.0f, facing %.0f)"), *P.Entry.Identity.Name, *Seat.Id.ToString(), P.StepSeconds,
		Seat.Stand.X, Seat.Stand.Y, Seat.Stand.Z, Seat.Yaw);
	return true;
}

void UBSAIPlayerSubsystem::YieldSeat(FBSAIPlayer& P, bool bToPlayer)
{
	const FName SeatId = LevelSeats.IsValidIndex(P.Seat) ? LevelSeats[P.Seat].Id : FName();
	++(bToPlayer ? Stats.SeatYieldsToPlayer : Stats.SeatYieldsBlocked);
	if (bToPlayer && P.Id == SitTestId)
	{
		SitTestGaveUp = SeatId;   // (what the online test asks about: this one, this seat)
	}
	UE_CLOG(Settings->bSeatLog, LogBrokenSky, Display, TEXT("AI seats: %s gives up %s (%s) and does something else"), *P.Entry.Identity.Name, *SeatId.ToString(),
		bToPlayer ? TEXT("the player has taken it") : TEXT("somebody stands on its point"));
	// On with his day: the next step of his routine (it lets the seat go).
	NextStep(P);
}

void UBSAIPlayerSubsystem::SyncSeat(FBSAIPlayer& P)
{
	ABSAIPlayerController* Controller = P.Controller.Get();
	if (!Controller)
	{
		return;
	}
	if (LevelSeats.IsValidIndex(P.Seat) && P.Move == EBSAIMove::None && P.Phase == 2)
	{
		const FBSAISeat& Seat = LevelSeats[P.Seat];
		Controller->SetSeat(true, Seat.Stand, Seat.Yaw, Seat.Height, Seat.Id);
	}
	else
	{
		Controller->SetSeat(false);
	}
}

void UBSAIPlayerSubsystem::UpdateSeats(float DeltaTime)
{
	if (!PartRunsHere(EBSAIOnlinePart::Sit, false))
	{
		return;   // (shut on a server by its setting, bSitOnServer: no seat is read, so nobody is given one)
	}
	if (bServerCrowd)
	{
		static const FName SeatClips[] = { TEXT("SitSeatDown"), TEXT("SitSeat"), TEXT("SitSeatUp") };
		for (const FName& Clip : SeatClips)
		{
			if (UBSEmoteComponent::GetClipSeconds(Clip) <= 0.f)
			{
				return;   // (the hero's clips say no seconds of it, and a server has only those to go by: no seats either)
			}
		}
	}
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (Now >= NextSeatsRead || LevelSeats.Num() == 0)
	{
		NextSeatsRead = Now + 2.0;
		// A chair of the design has no place until the quests have found its ground. With the player among the
		// level's seats the ground is there: ask for it, so that the chair is kept free from the first minute.
		bool bAmongSeats = false;
		for (const FBSAISeat& Seat : LevelSeats)
		{
			if (PlayerSquared2D(Seat.Stand) < FMath::Square(static_cast<double>(Settings->CheapRadius)))
			{
				bAmongSeats = true;
				break;
			}
		}
		if (Quests && bAmongSeats)
		{
			TArray<FName, TInlineAllocator<4>> Ask;
			for (const FBSQuestSeat& Row : Quests->GetSeats())
			{
				if (Row.Thing != INDEX_NONE && !Row.bGrounded && !Row.bNoGround)
				{
					Ask.Add(Row.Id);
				}
			}
			for (const FName Id : Ask)
			{
				FVector Stand;
				float Yaw = 0.f;
				Quests->GetSeatPoint(Id, Stand, Yaw);
			}
		}
		ReadSeats();
	}
	PlayerSeat = (Quests && !bServerCrowd) ? Quests->GetPlayerSeat() : FName();
	ReadPlayersSeats();

	// Every frame: the bodies that step onto a seat, go down, sit and rise.
	for (FBSAIPlayer& P : Players)
	{
		if (ABSAIPlayerController* Controller = P.Controller.Get(); Controller && Controller->HasSeatBusiness())
		{
			// On a server a player may have been set on the seat while this one took his last step onto it: given up before
			// any client is told that he sits there. (From that word on it is the player who is refused: ServeSit.)
			if (bServerCrowd && LevelSeats.IsValidIndex(P.Seat) && IsPlayersSeat(LevelSeats[P.Seat].Id))
			{
				YieldSeat(P, true);
			}
			Controller->TickSeat(DeltaTime);
		}
	}

	if (Now < NextSeatsWatch || LevelSeats.Num() == 0)
	{
		return;
	}
	NextSeatsWatch = Now + 0.25;

	// The ground at the things near the player, for the look at who stands on a top.
	if (Quests)
	{
		for (FBSAISeat& Seat : LevelSeats)
		{
			if (!Seat.bGrounded && PlayerSquared2D(Seat.Stand) < FMath::Square(static_cast<double>(Settings->FullRadius)))
			{
				FVector Stand;
				float Yaw = 0.f;
				if (Quests->GetSeatPoint(Seat.Id, Stand, Yaw))
				{
					Seat.Stand = Stand;
					Seat.bGrounded = true;
					if (SeatDiscs.IsValidIndex(Seat.Disc))
					{
						SeatDiscs[Seat.Disc].GroundZ = static_cast<float>(Stand.Z);
						SeatDiscs[Seat.Disc].bGroundKnown = true;
					}
				}
			}
		}
	}

	// What a test asks about, counted four times a second.
	++Stats.SeatSamples;
	int32 Taken = 0;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		Taken += (Seat.User != INDEX_NONE && !Seat.bByHand) ? 1 : 0;
	}
	int32 Seated = 0;
	// The spot the player sits on or walks to (on a server: each player's).
	TArray<TPair<FName, FVector>, TInlineAllocator<8>> PlayerStands;
	auto AddPlayerStand = [this, Quests, &PlayerStands](FName SeatId)
	{
		const FBSAISeat* Seat = LevelSeats.FindByPredicate([SeatId](const FBSAISeat& S) { return S.Id == SeatId; });
		FVector Stand = Seat ? Seat->Stand : FVector::ZeroVector;
		float Yaw = 0.f;
		if (Seat || (Quests && Quests->GetSeatPoint(SeatId, Stand, Yaw)))
		{
			PlayerStands.Emplace(SeatId, Stand);
		}
	};
	if (!PlayerSeat.IsNone())
	{
		AddPlayerStand(PlayerSeat);
	}
	for (const FName SeatId : ServerPlayerSeats)
	{
		AddPlayerStand(SeatId);
	}
	const double Block = FMath::Square(static_cast<double>(Settings->SeatBlockedRadius));
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline)
		{
			continue;
		}
		const ABSAIPlayerController* Controller = P.Controller.Get();
		if (LevelSeats.IsValidIndex(P.Seat))
		{
			// Two never have one spot, and none has a kept one.
			Stats.SeatSharedSamples += LevelSeats[P.Seat].User != P.Id ? 1 : 0;
			Stats.SeatKeptSamples += LevelSeats[P.Seat].bOpen ? 0 : 1;
		}
		if (!Controller)
		{
			continue;
		}
		const bool bOnSeat = Controller->IsOnSeat();
		Seated += Controller->IsSeatedOnSeat() ? 1 : 0;
		if (bOnSeat)
		{
			for (const FBSAIPlayer& Other : Players)
			{
				const ABSAIPlayerController* OtherController = Other.bOnline && Other.Id > P.Id ? Other.Controller.Get() : nullptr;
				if (OtherController && OtherController->IsOnSeat() && FVector::DistSquared2D(Other.Pos, P.Pos) < FMath::Square(40.0))
				{
					++Stats.SeatSharedSamples;
					UE_CLOG(Settings->bSeatLog, LogBrokenSky, Warning, TEXT("AI seats: %s (%s, %s) and %s (%s, %s) are %.0f cm apart"),
						*P.Entry.Identity.Name, LevelSeats.IsValidIndex(P.Seat) ? *LevelSeats[P.Seat].Id.ToString() : TEXT("no seat"), Controller->IsSeatedOnSeat() ? TEXT("seated") : TEXT("sitting down or getting up"),
						*Other.Entry.Identity.Name, LevelSeats.IsValidIndex(Other.Seat) ? *LevelSeats[Other.Seat].Id.ToString() : TEXT("no seat"), OtherController->IsSeatedOnSeat() ? TEXT("seated") : TEXT("sitting down or getting up"),
						FVector::Dist2D(P.Pos, Other.Pos));
				}
			}
		}
		// At a kept seat's point (the chair would read as taken), or at the spot the player is on or walks to.
		for (const FBSAISeat& Seat : LevelSeats)
		{
			if (!Seat.bOpen && FVector::DistSquared2D(P.Pos, Seat.Stand) < Block && FMath::Abs(P.Pos.Z - Seat.Stand.Z) < 250.0)
			{
				++Stats.SeatKeptSamples;
				UE_CLOG((bServerCrowd || Settings->bSeatLog) && Stats.SeatKeptSamples <= 40, LogBrokenSky, Display, TEXT("AI seats%s: %s is at the kept seat %s: %s"), bServerCrowd ? TEXT(" (server)") : TEXT(""), *P.Entry.Identity.Name, *Seat.Id.ToString(),
					P.Move != EBSAIMove::None && !bOnSeat ? TEXT("on his way past it") : TEXT("he stays there"));
			}
		}
		for (const TPair<FName, FVector>& Theirs : PlayerStands)
		{
			if (FVector::DistSquared2D(P.Pos, Theirs.Value) < Block && FMath::Abs(P.Pos.Z - Theirs.Value.Z) < 250.0 && (bOnSeat || (P.Move == EBSAIMove::None && P.Phase == 2)))
			{
				// (One who came for it and gave it up walks off within a second or two: he is not counted while he walks.)
				++Stats.SeatPlayerSamples;
				UE_CLOG(Settings->bSeatLog, LogBrokenSky, Warning, TEXT("AI seats: %s is at the player's seat %s (%s)"), *P.Entry.Identity.Name, *Theirs.Key.ToString(), bOnSeat ? TEXT("on it") : TEXT("he stands there"));
			}
		}
		// On a thing's top: over it and up on it; or inside a ring of seats (the fountain's basin).
		if (!bOnSeat)
		{
			for (const FBSAISeatDisc& Disc : SeatDiscs)
			{
				const double Distance = Dist2(Flat2(P.Pos), Disc.Centre);
				if (Disc.bGroundKnown && Distance < Disc.Radius + 20.0 && P.Pos.Z > Disc.GroundZ + 0.5 * Disc.Height && P.Pos.Z < Disc.GroundZ + 400.0)
				{
					++Stats.SeatOnTopSamples;
					UE_CLOG(Settings->bSeatLog, LogBrokenSky, Warning, TEXT("AI seats: %s stands on %s (%.0f cm from its middle, %.0f cm over the ground there)"), *P.Entry.Identity.Name, *Disc.On.ToString(), Distance, P.Pos.Z - Disc.GroundZ);
				}
			}
		}
	}
	Stats.SeatMaxTaken = FMath::Max(Stats.SeatMaxTaken, Taken);
	Stats.SeatMaxSeated = FMath::Max(Stats.SeatMaxSeated, Seated);
}

void UBSAIPlayerSubsystem::LogSeats(bool bReset)
{
	int32 Open = 0;
	int32 Taken = 0;
	int32 Seated = 0;
	int32 Walking = 0;
	int32 ByHand = 0;
	FString Who;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		Open += Seat.MayTake() ? 1 : 0;
		if (Seat.User != INDEX_NONE && Players.IsValidIndex(Seat.User))
		{
			++Taken;
			ByHand += Seat.bByHand ? 1 : 0;
			const FBSAIPlayer& P = Players[Seat.User];
			const ABSAIPlayerController* Controller = P.Controller.Get();
			const bool bSeated = Controller ? Controller->IsSeatedOnSeat() : (P.Phase == 2 && P.Pose == EBSAIPose::Sitting);
			Seated += bSeated ? 1 : 0;
			Walking += P.Phase == 1 ? 1 : 0;
			Who += FString::Printf(TEXT("%s%s %s %s%s"), Who.IsEmpty() ? TEXT("") : TEXT("; "), *Seat.Id.ToString(), *P.Entry.Identity.Name,
				P.Phase == 1 ? TEXT("on his way") : (bSeated ? TEXT("seated") : TEXT("at it")), Controller ? TEXT("") : TEXT(" (no body)"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISeats: %d seats, %d an AI player may take (never more than %d at once by themselves); now %d taken (%d of them sent by a test's hand): %d seated, %d on their way; the player's seat: %s"),
		LevelSeats.Num(), Open, FMath::FloorToInt32(Open * Settings->SeatShare), Taken, ByHand, Seated, Walking, PlayerSeat.IsNone() ? TEXT("none") : *PlayerSeat.ToString());
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISeats who: %s"), Who.IsEmpty() ? TEXT("nobody") : *Who);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISeats since the last reset (%d looks, four a second): at most %d taken and %d seated at once; %d set off for a seat, %d sat down, %d rose; %d gave a seat up to the player, %d found somebody on it; looks with a body on a thing's top %d, with two on one spot %d, with an AI player at a kept seat %d, with one at the player's seat %d"),
		Stats.SeatSamples, Stats.SeatMaxTaken, Stats.SeatMaxSeated, Stats.SeatWalks, Stats.SeatSits, Stats.SeatRises, Stats.SeatYieldsToPlayer, Stats.SeatYieldsBlocked,
		Stats.SeatOnTopSamples, Stats.SeatSharedSamples, Stats.SeatKeptSamples, Stats.SeatPlayerSamples);
	if (bReset)
	{
		Stats.SeatSamples = Stats.SeatMaxTaken = Stats.SeatMaxSeated = Stats.SeatWalks = Stats.SeatSits = Stats.SeatRises = 0;
		Stats.SeatYieldsToPlayer = Stats.SeatYieldsBlocked = Stats.SeatOnTopSamples = Stats.SeatSharedSamples = Stats.SeatKeptSamples = Stats.SeatPlayerSamples = 0;
	}
}

void UBSAIPlayerSubsystem::ExpectSeats(int32 AtLeast)
{
	int32 Open = 0;
	int32 Seated = 0;
	for (const FBSAISeat& Seat : LevelSeats)
	{
		Open += Seat.MayTake() ? 1 : 0;
	}
	for (const FBSAIPlayer& P : Players)
	{
		const ABSAIPlayerController* Controller = P.bOnline ? P.Controller.Get() : nullptr;
		Seated += (Controller && Controller->IsSeatedOnSeat()) ? 1 : 0;
	}
	const int32 Most = FMath::FloorToInt32(Open * Settings->SeatShare);
	auto Line = [](bool bYes, const FString& Text)
	{
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectSeats: yes, %s"), *Text);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectSeats: NO, %s"), *Text);
		}
	};
	Line(LevelSeats.Num() > 0 && Open > 0, FString::Printf(TEXT("%d seats were read from the game's data, %d of them for AI players"), LevelSeats.Num(), Open));
	Line(Seated >= AtLeast, FString::Printf(TEXT("%d AI players sit on a seat now with the seat clips (%d asked for)"), Seated, AtLeast));
	Line(Stats.SeatMaxTaken <= Most, FString::Printf(TEXT("at most %d of the %d seats were taken by AI players by themselves at once (%d may be)"), Stats.SeatMaxTaken, Open, Most));
	Line(Stats.SeatKeptSamples == 0, FString::Printf(TEXT("%d looks found an AI player on or at a kept seat (the Sixth Chair)"), Stats.SeatKeptSamples));
	Line(Stats.SeatOnTopSamples == 0, FString::Printf(TEXT("%d looks found a body standing on a bench or on the ring"), Stats.SeatOnTopSamples));
	Line(Stats.SeatSharedSamples == 0, FString::Printf(TEXT("%d looks found two on one spot"), Stats.SeatSharedSamples));
	Line(Stats.SeatPlayerSamples == 0, FString::Printf(TEXT("%d looks found an AI player at the spot the player sits on or walks to (%s)"), Stats.SeatPlayerSamples, PlayerSeat.IsNone() ? TEXT("he has none now") : *PlayerSeat.ToString()));
}

bool UBSAIPlayerSubsystem::MatchesBody(const FBSAIPlayer& P, const FString& BodyWord) const
{
	// "orc_male", "human_female", "draconid": the race as the roster names it, and the sex if the word ends with it.
	FString Word = BodyWord.ToLower();
	if (Word.IsEmpty() || Word == TEXT("any"))
	{
		return true;
	}
	if (Word.RemoveFromEnd(TEXT("_female")))
	{
		if (!P.Entry.Identity.bFemale)
		{
			return false;
		}
	}
	else if (Word.RemoveFromEnd(TEXT("_male")))
	{
		if (P.Entry.Identity.bFemale)
		{
			return false;
		}
	}
	const FString Race = P.Entry.Identity.RaceId.ToString().ToLower().Replace(TEXT(" "), TEXT("")).Replace(TEXT("_"), TEXT(""));
	return Word.IsEmpty() || Race.Contains(Word.Replace(TEXT("_"), TEXT("")));
}

bool UBSAIPlayerSubsystem::SendToSeat(FName SeatId, const FString& BodyWord, FString* OutName, FName* OutSeat, const APawn* Asker, double LeastAway, int32 OnlyId)
{
	const APawn* Player = Asker ? Asker : PlayerHero.Get();
	if (!Player || LevelSeats.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAISendToSeat: NO, this level has no seats (or no player)"));
		return false;
	}
	static const FName WordPlayer(TEXT("player"));
	if (SeatId == WordPlayer)
	{
		if (PlayerSeat.IsNone())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAISendToSeat player: NO, the player is on no seat and walks to none"));
			return false;
		}
		SeatId = PlayerSeat;
	}
	int32 SeatIndex = INDEX_NONE;
	if (SeatId.IsNone())
	{
		// The free one nearest the player.
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < LevelSeats.Num(); ++Index)
		{
			const double Distance = FVector::DistSquared2D(LevelSeats[Index].Stand, Player->GetActorLocation());
			if (LevelSeats[Index].MayTake() && LevelSeats[Index].User == INDEX_NONE && !IsPlayersSeat(LevelSeats[Index].Id) && Distance < Best)
			{
				Best = Distance;
				SeatIndex = Index;
			}
		}
	}
	else
	{
		SeatIndex = LevelSeats.IndexOfByPredicate([SeatId](const FBSAISeat& Seat) { return Seat.Id == SeatId; });
	}
	if (!LevelSeats.IsValidIndex(SeatIndex))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAISendToSeat: NO, there is no seat %s here (or none is free)"), *SeatId.ToString());
		return false;
	}
	const FBSAISeat& Seat = LevelSeats[SeatIndex];
	// A seat no AI player may have is refused, and that is the answer a test wants to see.
	if (!Seat.bOpen)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISendToSeat: refused, %s is kept for its quest: no AI player takes it"), *Seat.Id.ToString());
		return false;
	}
	if (Seat.bInView)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISendToSeat: refused, %s lies in a view kept clear: no AI player takes it"), *Seat.Id.ToString());
		return false;
	}
	if (IsPlayersSeat(Seat.Id))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISendToSeat: refused, %s is the player's: he sits on it or walks to it"), *Seat.Id.ToString());
		return false;
	}
	if (Seat.User != INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAISendToSeat: refused, %s has %s already: two never take one spot"), *Seat.Id.ToString(), *Players[Seat.User].Entry.Identity.Name);
		return false;
	}
	// Whoever of that body stands about on foot nearest to it.
	FBSAIPlayer* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || !P.HasBody() || P.bInPlayerParty || P.Party != INDEX_NONE || P.bGliding || P.bMounted || P.Seat != INDEX_NONE
			|| P.Activity == EBSAIActivity::Follow || P.Activity == EBSAIActivity::LoggingOut || !MatchesBody(P, BodyWord) || (OnlyId != INDEX_NONE && P.Id != OnlyId))
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(P.Pos, Seat.Stand);
		if (Distance < BestDistance && Distance > FMath::Square(LeastAway))
		{
			BestDistance = Distance;
			Best = &P;
		}
	}
	bool bBrought = false;
	if (!Best)
	{
		// Nobody of that body stands about near: a test's hand brings one who is somewhere else in the zone to a
		// few steps before the seat (TEST ONLY: nobody is moved like this in play).
		for (FBSAIPlayer& P : Players)
		{
			if (P.bOnline && !P.bInPlayerParty && P.Party == INDEX_NONE && !P.bGliding && P.Seat == INDEX_NONE
				&& P.Activity != EBSAIActivity::Follow && P.Activity != EBSAIActivity::LoggingOut && MatchesBody(P, BodyWord) && (OnlyId == INDEX_NONE || P.Id == OnlyId))
			{
				Best = &P;
				break;
			}
		}
		if (!Best)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAISendToSeat: NO, no AI player%s%s is in the zone and free to sit"), BodyWord.IsEmpty() ? TEXT("") : TEXT(" of the body "), *BodyWord);
			return false;
		}
		ReleaseSpot(*Best);
		LeaveGathering(*Best);
		Best->Pos = Seat.Stand + FRotator(0.f, Seat.Yaw, 0.f).Vector() * 700.f;
		KeepOffSeats(Best->Pos);
		Best->Yaw = Seat.Yaw + 180.f;
		Best->bMounted = false;
		Best->bHasGroundZ = false;
		Best->Move = EBSAIMove::None;
		if (ABSAIPlayerController* Controller = Best->Controller.Get())
		{
			if (ABSHeroCharacter* Hero = Best->Hero.Get())
			{
				if (UBSMountComponent* HeldMount = Hero->GetMountComponent()) { HeldMount->DismountAtOnce(); }
			}
			FVector Ground = Best->Pos;
			TraceGround(Best->Pos, Ground);
			Best->Pos = Ground;
			Controller->PlaceKinematic(Best->Pos, Best->Yaw, FVector::ZeroVector);
		}
		BestDistance = FVector::DistSquared2D(Best->Pos, Seat.Stand);
		bBrought = true;
	}
	FBSAIPlayer& P = *Best;
	ReleaseSpot(P);
	LeaveGathering(P);
	P.Pose = EBSAIPose::Standing;
	P.bStayMounted = false;
	P.Activity = EBSAIActivity::Sit;
	P.Word = NAME_None;
	P.ArriveSituation = NAME_None;
	P.Area = Graph.PlaceAt(Seat.Stand);
	// A test wants to look at him: he stays the longest an AI player stays.
	P.StepSeconds = FMath::Max(Settings->SeatMaxSeconds, Settings->SeatMinSeconds);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAISendToSeat: %s (%s %s) goes to sit on %s, %.1f m away, for %.0f s%s"), *P.Entry.Identity.Name, *P.Entry.Identity.RaceId.ToString(),
		P.Entry.Identity.bFemale ? TEXT("female") : TEXT("male"), *Seat.Id.ToString(), FMath::Sqrt(BestDistance) / 100.0, P.StepSeconds,
		bBrought ? TEXT(" (TEST ONLY: nobody of that body stood about near, so he was brought here from elsewhere in the zone)") : TEXT(""));
	if (OutName)
	{
		*OutName = P.Entry.Identity.Name;
	}
	if (OutSeat)
	{
		*OutSeat = Seat.Id;
	}
	ClaimSeat(P, SeatIndex);
	LevelSeats[SeatIndex].bByHand = true;
	return true;
}

bool UBSAIPlayerSubsystem::FindNearestOnSeat(const FString& BodyWord, FVector& OutFeet, float& OutYaw, FString& OutName, FName& OutSeat) const
{
	const ACharacter* Player = PlayerHero.Get();
	double Best = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSAIPlayerController* Controller = P.bOnline ? P.Controller.Get() : nullptr;
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!Player || !Controller || !Hero || !Controller->IsSeatedOnSeat() || !LevelSeats.IsValidIndex(P.Seat) || !MatchesBody(P, BodyWord))
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(Hero->GetActorLocation(), Player->GetActorLocation());
		if (Distance < Best)
		{
			Best = Distance;
			OutFeet = Controller->GetFeet();
			OutYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
			OutName = FString::Printf(TEXT("%s (%s %s, lifted %.1f cm)"), *P.Entry.Identity.Name, *P.Entry.Identity.RaceId.ToString(), P.Entry.Identity.bFemale ? TEXT("female") : TEXT("male"), Controller->GetSeatLift());
			OutSeat = LevelSeats[P.Seat].Id;
			bFound = true;
		}
	}
	return bFound;
}

bool UBSAIPlayerSubsystem::GetSeatStand(FName SeatId, FVector& OutStand, float& OutYaw) const
{
	const FBSAISeat* Seat = LevelSeats.FindByPredicate([SeatId](const FBSAISeat& S) { return S.Id == SeatId; });
	if (!Seat)
	{
		return false;
	}
	OutStand = Seat->Stand;
	OutYaw = Seat->Yaw;
	return true;
}

FName UBSAIPlayerSubsystem::FindSeatNobodyHas(FName On) const
{
	const double Block = FMath::Square(static_cast<double>(Settings->SeatBlockedRadius) + 20.0);
	for (const FBSAISeat& Seat : LevelSeats)
	{
		if ((On.IsNone() || Seat.On == On) && Seat.bOpen && Seat.User == INDEX_NONE && !IsPlayersSeat(Seat.Id))
		{
			// Nobody stands at its point either.
			bool bBlocked = false;
			for (const FBSAIPlayer& P : Players)
			{
				if (P.bOnline && FVector::DistSquared2D(P.Pos, Seat.Stand) < Block)
				{
					bBlocked = true;
					break;
				}
			}
			if (!bBlocked)
			{
				return Seat.Id;
			}
		}
	}
	return FName();
}

FName UBSAIPlayerSubsystem::GetSeatOf(const FString& Name) const
{
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Entry.Identity.Name == Name)
		{
			return LevelSeats.IsValidIndex(P.Seat) ? LevelSeats[P.Seat].Id : FName();
		}
	}
	return FName();
}

bool UBSAIPlayerSubsystem::FindWalkerToSeat(FString& OutName, FName& OutSeat) const
{
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Phase == 1 && LevelSeats.IsValidIndex(P.Seat) && P.HasBody())
		{
			OutName = P.Entry.Identity.Name;
			OutSeat = LevelSeats[P.Seat].Id;
			return true;
		}
	}
	return false;
}
