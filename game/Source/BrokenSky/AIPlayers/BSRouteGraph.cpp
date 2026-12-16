#include "BSRouteGraph.h"
#include "BrokenSky.h"
#include "Algo/Reverse.h"

namespace
{
	const float BigDistance = 1.e9f;

	float Dist2D(const FVector& A, const FVector& B)
	{
		return static_cast<float>(FVector::Dist2D(A, B));
	}

	/** The share of the way from A to B of the point nearest to P, flat, 0 to 1. */
	float SegmentShare2D(const FVector& A, const FVector& B, const FVector& P)
	{
		const FVector2D AB(B.X - A.X, B.Y - A.Y);
		const double LengthSquared = AB.SizeSquared();
		if (LengthSquared < 1.0)
		{
			return 0.f;
		}
		const FVector2D AP(P.X - A.X, P.Y - A.Y);
		return static_cast<float>(FMath::Clamp(FVector2D::DotProduct(AP, AB) / LengthSquared, 0.0, 1.0));
	}
}

// ------------------------------------------------------------------------------------------------ path

void FBSRoutePath::Reset()
{
	Points.Reset();
	Dist.Reset();
	Length = 0.f;
}

void FBSRoutePath::Add(const FVector& Pos, float HalfWidth, bool bRide, bool bRoad)
{
	if (Points.Num() > 0 && Dist2D(Points.Last().Pos, Pos) < 2.f)
	{
		Points.Last().HalfWidth = HalfWidth;
		Points.Last().bRide = bRide;
		Points.Last().bRoad = bRoad;
		return;
	}
	FBSPathPoint Point;
	Point.Pos = Pos;
	Point.HalfWidth = HalfWidth;
	Point.bRide = bRide;
	Point.bRoad = bRoad;
	Points.Add(Point);
}

void FBSRoutePath::Finish()
{
	Dist.SetNum(Points.Num());
	Length = 0.f;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		if (Index > 0)
		{
			Length += Dist2D(Points[Index - 1].Pos, Points[Index].Pos);
		}
		Dist[Index] = Length;
	}
}

int32 FBSRoutePath::SegmentAt(float D) const
{
	const int32 Last = Points.Num() - 2;
	if (Last <= 0 || D <= 0.f)
	{
		return 0;
	}
	// The last point whose distance is not beyond D.
	int32 Low = 0;
	int32 High = Last;
	while (Low < High)
	{
		const int32 Middle = (Low + High + 1) / 2;
		if (Dist[Middle] <= D)
		{
			Low = Middle;
		}
		else
		{
			High = Middle - 1;
		}
	}
	return Low;
}

void FBSRoutePath::Sample(float D, FVector& OutPos, FVector& OutDir, float& OutHalfWidth, bool& bOutRide) const
{
	if (Points.Num() == 0)
	{
		OutPos = FVector::ZeroVector;
		OutDir = FVector::ForwardVector;
		OutHalfWidth = 100.f;
		bOutRide = false;
		return;
	}
	if (Points.Num() == 1)
	{
		OutPos = Points[0].Pos;
		OutDir = FVector::ForwardVector;
		OutHalfWidth = Points[0].HalfWidth;
		bOutRide = false;
		return;
	}
	D = FMath::Clamp(D, 0.f, Length);
	const int32 Segment = SegmentAt(D);
	const FBSPathPoint& A = Points[Segment];
	const FBSPathPoint& B = Points[Segment + 1];
	const float Span = Dist[Segment + 1] - Dist[Segment];
	const float Share = (Span > KINDA_SMALL_NUMBER) ? (D - Dist[Segment]) / Span : 0.f;
	OutPos = FMath::Lerp(A.Pos, B.Pos, Share);
	OutDir = (B.Pos - A.Pos).GetSafeNormal2D();
	if (OutDir.IsNearlyZero())
	{
		OutDir = FVector::ForwardVector;
	}
	OutHalfWidth = A.HalfWidth;
	bOutRide = A.bRide;
}

float FBSRoutePath::Project(const FVector& Pos, float D, float Back, float Ahead) const
{
	if (Points.Num() < 2)
	{
		return 0.f;
	}
	const float From = FMath::Clamp(D - Back, 0.f, Length);
	const float To = FMath::Clamp(D + Ahead, 0.f, Length);
	const int32 First = SegmentAt(From);
	const int32 Last = SegmentAt(To);
	float Best = FMath::Clamp(D, 0.f, Length);
	float BestSquared = TNumericLimits<float>::Max();
	for (int32 Segment = First; Segment <= Last; ++Segment)
	{
		const FVector& A = Points[Segment].Pos;
		const FVector& B = Points[Segment + 1].Pos;
		const float Share = SegmentShare2D(A, B, Pos);
		const float Along = FMath::Clamp(FMath::Lerp(Dist[Segment], Dist[Segment + 1], Share), From, To);
		FVector At;
		FVector Dir;
		float HalfWidth;
		bool bRide;
		Sample(Along, At, Dir, HalfWidth, bRide);
		const float Squared = static_cast<float>(FVector::DistSquared2D(At, Pos));
		if (Squared < BestSquared)
		{
			BestSquared = Squared;
			Best = Along;
		}
	}
	return Best;
}

float FBSRoutePath::RideEnd(float D, float Slack) const
{
	if (Points.Num() < 2)
	{
		return D;
	}
	int32 Segment = SegmentAt(FMath::Clamp(D, 0.f, Length));
	if (!Points[Segment].bRide)
	{
		// A ridden stretch that begins just ahead counts.
		if (Segment + 1 <= Points.Num() - 2 && Points[Segment + 1].bRide && Dist[Segment + 1] - D <= Slack)
		{
			++Segment;
		}
		else
		{
			return D;
		}
	}
	while (Segment < Points.Num() - 1 && Points[Segment].bRide)
	{
		++Segment;
	}
	return Dist[Segment];
}

void FBSRouteLegSolver::SolveLeg(const FVector& From, const FVector& To, float HalfWidth, FBSRoutePath& InOutPath) const
{
	InOutPath.Add(To, HalfWidth, false);
}

// ------------------------------------------------------------------------------------------------ building

void FBSRouteGraph::Reset()
{
	Nodes.Reset();
	Edges.Reset();
	Places.Reset();
	Spots.Reset();
	Cliffs.Reset();
	UncutCliffs.Reset();
	CliffGrid.Reset();
	CliffGaps = 0;
	PlaceAliases.Reset();
	GlidePath.Reset();
}

float FBSRouteGraph::CliffDistanceToSegment(const FVector2D& A, const FVector2D& B) const
{
	float Best = BigDistance;
	const FVector A3(A, 0.0);
	const FVector B3(B, 0.0);
	for (const FCliffSegment& Cliff : Cliffs)
	{
		FVector OnLink;
		FVector OnCliff;
		FMath::SegmentDistToSegmentSafe(A3, B3, FVector(Cliff.A, 0.0), FVector(Cliff.B, 0.0), OnLink, OnCliff);
		Best = FMath::Min(Best, static_cast<float>(FVector::Dist(OnLink, OnCliff)));
	}
	return Best;
}

bool FBSRouteGraph::LinkPlace(int32 PlaceIndex, float MaxDistance, float CliffMargin)
{
	if (!Places.IsValidIndex(PlaceIndex))
	{
		return false;
	}
	FBSRoutePlace& Place = Places[PlaceIndex];
	if (Place.Node != INDEX_NONE)
	{
		return true;
	}
	int32 Join = NearestNode(Place.Centre, 200.f);
	if (Join == INDEX_NONE)
	{
		int32 EdgeIndex;
		FVector At;
		float Distance;
		if (!NearestEdge(Place.Centre, MaxDistance, EdgeIndex, At, Distance)
			|| CliffDistanceToSegment(FVector2D(Place.Centre.X, Place.Centre.Y), FVector2D(At.X, At.Y)) < CliffMargin)
		{
			Place.bReachable = false;
			return false;
		}
		Join = ConnectPoint(Place.Centre, 200.f, MaxDistance);
		if (Join == INDEX_NONE)
		{
			Place.bReachable = false;
			return false;
		}
	}
	if (Dist2D(Nodes[Join].Pos, Place.Centre) > 200.f)
	{
		const int32 Centre = AddNode(Place.Centre);
		AddEdge(Centre, Join, EBSRouteKind::Link, 200.f, false);
		Join = Centre;
	}
	Place.Node = Join;
	return true;
}

bool FBSRouteGraph::IsSafeInPlace(int32 PlaceIndex, const FVector& Point, float Margin) const
{
	if (!Places.IsValidIndex(PlaceIndex) || Cliffs.Num() == 0)
	{
		return true;
	}
	const FVector& Centre = Places[PlaceIndex].Centre;
	return CliffDistanceToSegment(FVector2D(Centre.X, Centre.Y), FVector2D(Point.X, Point.Y)) >= Margin;
}

int32 FBSRouteGraph::CloseUnsafeSpots(float Margin)
{
	// A closed spot looks taken to everyone, for ever.
	const int32 ClosedForGood = -2;
	int32 Count = 0;
	for (int32 PlaceIndex = 0; PlaceIndex < Places.Num(); ++PlaceIndex)
	{
		if (!Places[PlaceIndex].bOpen)
		{
			continue;   // its spots lie along the routes
		}
		for (int32 SpotIndex : Places[PlaceIndex].Spots)
		{
			if (Spots[SpotIndex].User == INDEX_NONE && !IsSafeInPlace(PlaceIndex, Spots[SpotIndex].Pos, Margin))
			{
				Spots[SpotIndex].User = ClosedForGood;
				++Count;
			}
		}
	}
	return Count;
}

void FBSRouteGraph::EdgesWithin(const FVector& Centre, float Radius, TArray<int32>& OutEdges) const
{
	OutEdges.Reset();
	for (int32 Index = 0; Index < Edges.Num(); ++Index)
	{
		if (Edges[Index].Kind != EBSRouteKind::Link && Dist2D(Nodes[Edges[Index].A].Pos, Centre) <= Radius && Dist2D(Nodes[Edges[Index].B].Pos, Centre) <= Radius)
		{
			OutEdges.Add(Index);
		}
	}
}

void FBSRouteGraph::SetLegSolver(TUniquePtr<FBSRouteLegSolver> Solver)
{
	LegSolver = MoveTemp(Solver);
}

int32 FBSRouteGraph::AddNode(const FVector& Pos)
{
	FBSRouteNode Node;
	Node.Pos = Pos;
	return Nodes.Add(Node);
}

int32 FBSRouteGraph::AddEdge(int32 A, int32 B, EBSRouteKind Kind, float HalfWidth, bool bRide)
{
	if (A == B || !Nodes.IsValidIndex(A) || !Nodes.IsValidIndex(B))
	{
		return INDEX_NONE;
	}
	for (int32 EdgeIndex : Nodes[A].Edges)
	{
		const FBSRouteEdge& Old = Edges[EdgeIndex];
		if ((Old.A == A && Old.B == B) || (Old.A == B && Old.B == A))
		{
			return EdgeIndex;
		}
	}
	FBSRouteEdge Edge;
	Edge.A = A;
	Edge.B = B;
	Edge.Kind = Kind;
	Edge.HalfWidth = HalfWidth;
	Edge.bRide = bRide;
	Edge.Length = Dist2D(Nodes[A].Pos, Nodes[B].Pos);
	const int32 Index = Edges.Add(Edge);
	Nodes[A].Edges.Add(Index);
	Nodes[B].Edges.Add(Index);
	return Index;
}

int32 FBSRouteGraph::NearestNode(const FVector& Pos, float MaxDistance) const
{
	int32 Best = INDEX_NONE;
	double BestSquared = FMath::Square(static_cast<double>(MaxDistance));
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		const double Squared = FVector::DistSquared2D(Nodes[Index].Pos, Pos);
		if (Squared <= BestSquared)
		{
			BestSquared = Squared;
			Best = Index;
		}
	}
	return Best;
}

bool FBSRouteGraph::NearestEdge(const FVector& Pos, float Reach, int32& OutEdge, FVector& OutPoint, float& OutDistance) const
{
	OutEdge = INDEX_NONE;
	OutDistance = Reach;
	for (int32 Index = 0; Index < Edges.Num(); ++Index)
	{
		const FBSRouteEdge& Edge = Edges[Index];
		const FVector& A = Nodes[Edge.A].Pos;
		const FVector& B = Nodes[Edge.B].Pos;
		const FVector At = FMath::Lerp(A, B, SegmentShare2D(A, B, Pos));
		const float Distance = Dist2D(At, Pos);
		if (Distance <= OutDistance)
		{
			OutDistance = Distance;
			OutEdge = Index;
			OutPoint = At;
		}
	}
	return OutEdge != INDEX_NONE;
}

int32 FBSRouteGraph::SplitEdge(int32 EdgeIndex, const FVector& At)
{
	// The old edge keeps A to the new node; a new edge takes the new node to B.
	const FBSRouteEdge Old = Edges[EdgeIndex];
	const int32 Middle = AddNode(At);
	Edges[EdgeIndex].B = Middle;
	Edges[EdgeIndex].Length = Dist2D(Nodes[Old.A].Pos, At);
	Nodes[Old.B].Edges.Remove(EdgeIndex);
	Nodes[Middle].Edges.Add(EdgeIndex);
	const int32 Other = AddEdge(Middle, Old.B, Old.Kind, Old.HalfWidth, Old.bRide);
	if (Edges.IsValidIndex(Other))
	{
		Edges[Other].bOnRoadsBridge = Old.bOnRoadsBridge;
	}
	return Middle;
}

int32 FBSRouteGraph::ConnectPoint(const FVector& Pos, float Snap, float Reach)
{
	const int32 Near = NearestNode(Pos, Snap);
	if (Near != INDEX_NONE)
	{
		return Near;
	}
	int32 EdgeIndex;
	FVector At;
	float Distance;
	if (Reach > 0.f && NearestEdge(Pos, Reach, EdgeIndex, At, Distance))
	{
		const FBSRouteEdge& Edge = Edges[EdgeIndex];
		if (Dist2D(Nodes[Edge.A].Pos, At) <= Snap) { return Edge.A; }
		if (Dist2D(Nodes[Edge.B].Pos, At) <= Snap) { return Edge.B; }
		return SplitEdge(EdgeIndex, At);
	}
	return INDEX_NONE;
}

void FBSRouteGraph::AddPolyline(const TArray<FVector>& Points, EBSRouteKind Kind, float HalfWidth, bool bRide, float SnapDistance)
{
	if (Points.Num() < 2)
	{
		return;
	}
	// Join the ends to what is there before this line's own nodes exist, so it cannot join itself.
	const int32 OldNodes = Nodes.Num();
	TArray<int32> Line;
	Line.Reserve(Points.Num());
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const bool bEnd = (Index == 0 || Index == Points.Num() - 1);
		int32 Node = INDEX_NONE;
		if (OldNodes > 0)
		{
			Node = bEnd ? ConnectPoint(Points[Index], SnapDistance, SnapDistance) : ConnectPoint(Points[Index], 30.f, 0.f);
		}
		if (Node == INDEX_NONE || Line.Contains(Node))
		{
			Node = AddNode(Points[Index]);
		}
		Line.Add(Node);
	}
	for (int32 Index = 1; Index < Line.Num(); ++Index)
	{
		AddEdge(Line[Index - 1], Line[Index], Kind, HalfWidth, bRide);
	}
}

int32 FBSRouteGraph::AddPlace(FName Id, const FString& DisplayName, const FVector& Centre, float Radius, bool bOpen)
{
	const int32 Old = FindPlaceIndex(Id);
	if (Old != INDEX_NONE)
	{
		Places[Old].Centre = Centre;
		Places[Old].Radius = Radius;
		Places[Old].bOpen = bOpen;
		if (!DisplayName.IsEmpty())
		{
			Places[Old].DisplayName = DisplayName;
		}
		return Old;
	}
	FBSRoutePlace Place;
	Place.Id = Id;
	Place.DisplayName = DisplayName;
	Place.Centre = Centre;
	Place.Radius = Radius;
	Place.bOpen = bOpen;
	return Places.Add(Place);
}

int32 FBSRouteGraph::AddSpot(FName Place, FName Kind, const FVector& Pos, float Yaw, bool bSit, FName Id)
{
	const int32 PlaceIndex = FindPlaceIndex(Place);
	if (PlaceIndex == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	FBSRouteSpot Spot;
	Spot.Id = Id;
	Spot.Place = Place;
	Spot.Kind = Kind;
	Spot.Pos = Pos;
	Spot.Yaw = Yaw;
	Spot.bSit = bSit;
	const int32 Index = Spots.Add(Spot);
	Places[PlaceIndex].Spots.Add(Index);
	return Index;
}

void FBSRouteGraph::AddCliffLine(const TArray<FVector2D>& Points, float MaxSegment)
{
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const FVector2D A = Points[Index - 1];
		const FVector2D B = Points[Index];
		const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(static_cast<float>(FVector2D::Distance(A, B)) / FMath::Max(MaxSegment, 50.f)));
		for (int32 Piece = 0; Piece < Pieces; ++Piece)
		{
			FCliffSegment Segment;
			Segment.A = FMath::Lerp(A, B, static_cast<double>(Piece) / Pieces);
			Segment.B = FMath::Lerp(A, B, static_cast<double>(Piece + 1) / Pieces);
			Cliffs.Add(Segment);
		}
	}
}

void FBSRouteGraph::Finish(float LinkDistance, float CliffGap)
{
	// Places onto the graph.
	for (FBSRoutePlace& Place : Places)
	{
		if (Place.Node != INDEX_NONE || !Place.bReachable)
		{
			continue;
		}
		int32 Join = ConnectPoint(Place.Centre, 200.f, LinkDistance);
		if (Join == INDEX_NONE)
		{
			Place.Node = AddNode(Place.Centre);   // off the graph: reached by a straight leg
			continue;
		}
		if (Dist2D(Nodes[Join].Pos, Place.Centre) > 200.f)
		{
			const int32 Centre = AddNode(Place.Centre);
			AddEdge(Centre, Join, EBSRouteKind::Link, 200.f, false);
			Join = Centre;
		}
		Place.Node = Join;
	}

	UncutCliffs = Cliffs;
	// A route that crosses a cliff line makes a gap in it: the road's own width keeps heroes safe there.
	CliffGaps = 0;
	for (int32 Index = Cliffs.Num() - 1; Index >= 0; --Index)
	{
		const FVector A(Cliffs[Index].A, 0.0);
		const FVector B(Cliffs[Index].B, 0.0);
		const FBox2D Box(FVector2D::Min(Cliffs[Index].A, Cliffs[Index].B), FVector2D::Max(Cliffs[Index].A, Cliffs[Index].B));
		bool bCrossed = false;
		for (const FBSRouteEdge& Edge : Edges)
		{
			const FVector EdgeA(Nodes[Edge.A].Pos.X, Nodes[Edge.A].Pos.Y, 0.0);
			const FVector EdgeB(Nodes[Edge.B].Pos.X, Nodes[Edge.B].Pos.Y, 0.0);
			const float Reach = Edge.HalfWidth + CliffGap;
			if (FMath::Min(EdgeA.X, EdgeB.X) - Reach > Box.Max.X || FMath::Max(EdgeA.X, EdgeB.X) + Reach < Box.Min.X
				|| FMath::Min(EdgeA.Y, EdgeB.Y) - Reach > Box.Max.Y || FMath::Max(EdgeA.Y, EdgeB.Y) + Reach < Box.Min.Y)
			{
				continue;
			}
			FVector OnCliff;
			FVector OnEdge;
			FMath::SegmentDistToSegmentSafe(A, B, EdgeA, EdgeB, OnCliff, OnEdge);
			if (FVector::Dist(OnCliff, OnEdge) < Reach)
			{
				bCrossed = true;
				break;
			}
		}
		if (bCrossed)
		{
			Cliffs.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			++CliffGaps;
		}
	}

	CliffGrid.Reset();
	for (int32 Index = 0; Index < Cliffs.Num(); ++Index)
	{
		const FVector2D Low = FVector2D::Min(Cliffs[Index].A, Cliffs[Index].B);
		const FVector2D High = FVector2D::Max(Cliffs[Index].A, Cliffs[Index].B);
		for (int32 X = FMath::FloorToInt32(Low.X / CliffCell); X <= FMath::FloorToInt32(High.X / CliffCell); ++X)
		{
			for (int32 Y = FMath::FloorToInt32(Low.Y / CliffCell); Y <= FMath::FloorToInt32(High.Y / CliffCell); ++Y)
			{
				CliffGrid.FindOrAdd(CellKey(X, Y)).Add(Index);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ asking

float FBSRouteGraph::CliffClearance(const FVector2D& P, FVector2D& OutAway, float SearchRadius) const
{
	float Best = BigDistance;
	if (Cliffs.Num() == 0)
	{
		return Best;
	}
	FVector2D Nearest = P;
	for (int32 X = FMath::FloorToInt32((P.X - SearchRadius) / CliffCell); X <= FMath::FloorToInt32((P.X + SearchRadius) / CliffCell); ++X)
	{
		for (int32 Y = FMath::FloorToInt32((P.Y - SearchRadius) / CliffCell); Y <= FMath::FloorToInt32((P.Y + SearchRadius) / CliffCell); ++Y)
		{
			const TArray<int32>* Cell = CliffGrid.Find(CellKey(X, Y));
			if (!Cell)
			{
				continue;
			}
			for (int32 Index : *Cell)
			{
				const FVector2D At = FMath::ClosestPointOnSegment2D(P, Cliffs[Index].A, Cliffs[Index].B);
				const float Distance = static_cast<float>(FVector2D::Distance(At, P));
				if (Distance < Best)
				{
					Best = Distance;
					Nearest = At;
				}
			}
		}
	}
	if (Best > SearchRadius)
	{
		return BigDistance;
	}
	OutAway = (P - Nearest).GetSafeNormal();
	return Best;
}

int32 FBSRouteGraph::FindPlaceIndex(FName Id) const
{
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		if (Places[Index].Id == Id)
		{
			return Index;
		}
	}
	const int32* Alias = PlaceAliases.Find(Id);
	return Alias ? *Alias : INDEX_NONE;
}

const FBSRoutePlace* FBSRouteGraph::FindPlace(FName Id) const
{
	const int32 Index = FindPlaceIndex(Id);
	return Index != INDEX_NONE ? &Places[Index] : nullptr;
}

int32 FBSRouteGraph::PlaceAt(const FVector& Pos) const
{
	int32 Inside = INDEX_NONE;
	float InsideDistance = BigDistance;
	int32 Nearest = INDEX_NONE;
	float NearestDistance = BigDistance;
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		const float Distance = Dist2D(Places[Index].Centre, Pos);
		if (Distance <= Places[Index].Radius && Distance < InsideDistance)
		{
			InsideDistance = Distance;
			Inside = Index;
		}
		if (Distance < NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Index;
		}
	}
	return Inside != INDEX_NONE ? Inside : Nearest;
}

int32 FBSRouteGraph::FindFreeSpot(int32 PlaceIndex, FName Kind, FRandomStream& Random) const
{
	if (!Places.IsValidIndex(PlaceIndex))
	{
		return INDEX_NONE;
	}
	TArray<int32, TInlineAllocator<32>> Free;
	for (int32 SpotIndex : Places[PlaceIndex].Spots)
	{
		const FBSRouteSpot& Spot = Spots[SpotIndex];
		if (Spot.IsFree() && (Kind.IsNone() || Spot.Kind == Kind))
		{
			Free.Add(SpotIndex);
		}
	}
	return Free.Num() > 0 ? Free[Random.RandRange(0, Free.Num() - 1)] : INDEX_NONE;
}

int32 FBSRouteGraph::CountSpots(int32 PlaceIndex, FName Kind) const
{
	if (!Places.IsValidIndex(PlaceIndex))
	{
		return 0;
	}
	int32 Count = 0;
	for (int32 SpotIndex : Places[PlaceIndex].Spots)
	{
		if (Kind.IsNone() || Spots[SpotIndex].Kind == Kind)
		{
			++Count;
		}
	}
	return Count;
}

float FBSRouteGraph::TotalLength() const
{
	float Total = 0.f;
	for (const FBSRouteEdge& Edge : Edges)
	{
		Total += Edge.Length;
	}
	return Total;
}

void FBSRouteGraph::DescribeToLog(const TCHAR* Source) const
{
	float Ridden = 0.f;
	for (const FBSRouteEdge& Edge : Edges)
	{
		if (Edge.bRide)
		{
			Ridden += Edge.Length;
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI routes (%s): %d nodes, %d stretches, %.0f m in all, %.0f m ridden, %d places, %d spots, %d cliff pieces (%d opened where a route crosses)"),
		Source, Nodes.Num(), Edges.Num(), TotalLength() / 100.f, Ridden / 100.f, Places.Num(), Spots.Num(), Cliffs.Num(), CliffGaps);
}

// ------------------------------------------------------------------------------------------------ paths

bool FBSRouteGraph::SolveNodes(int32 Start, int32 Goal, TArray<int32>& OutNodes) const
{
	OutNodes.Reset();
	const int32 Count = Nodes.Num();
	Cost.Init(BigDistance, Count);
	From.Init(INDEX_NONE, Count);
	Closed.Init(0, Count);

	struct FOpen
	{
		float Score;
		int32 Node;
		bool operator<(const FOpen& Other) const { return Score < Other.Score; }
	};
	TArray<FOpen> Open;
	Cost[Start] = 0.f;
	Open.HeapPush(FOpen{ Dist2D(Nodes[Start].Pos, Nodes[Goal].Pos), Start });

	while (Open.Num() > 0)
	{
		FOpen Top;
		Open.HeapPop(Top, EAllowShrinking::No);
		if (Closed[Top.Node])
		{
			continue;
		}
		Closed[Top.Node] = 1;
		if (Top.Node == Goal)
		{
			break;
		}
		for (int32 EdgeIndex : Nodes[Top.Node].Edges)
		{
			const FBSRouteEdge& Edge = Edges[EdgeIndex];
			const int32 Next = (Edge.A == Top.Node) ? Edge.B : Edge.A;
			if (Closed[Next])
			{
				continue;
			}
			const float NewCost = Cost[Top.Node] + Edge.Length;
			if (NewCost < Cost[Next])
			{
				Cost[Next] = NewCost;
				From[Next] = Top.Node;
				Open.HeapPush(FOpen{ NewCost + Dist2D(Nodes[Next].Pos, Nodes[Goal].Pos), Next });
			}
		}
	}

	if (!Closed[Goal])
	{
		return false;
	}
	for (int32 Node = Goal; Node != INDEX_NONE; Node = From[Node])
	{
		OutNodes.Add(Node);
	}
	Algo::Reverse(OutNodes);
	return true;
}

bool FBSRouteGraph::FindPath(const FVector& FromPos, const FVector& ToPos, FBSRoutePath& OutPath, float OffRoadHalfWidth) const
{
	static const FBSRouteLegSolver StraightLegs;
	const FBSRouteLegSolver& Legs = LegSolver.IsValid() ? *LegSolver : StraightLegs;

	OutPath.Reset();
	const float Direct = Dist2D(FromPos, ToPos);

	bool bStraight = (Nodes.Num() == 0 || Direct < 600.f);
	if (!bStraight)
	{
		// Both ends in one open place: straight across.
		for (const FBSRoutePlace& Place : Places)
		{
			if (Place.bOpen && Dist2D(Place.Centre, FromPos) <= Place.Radius * 1.1f && Dist2D(Place.Centre, ToPos) <= Place.Radius * 1.1f)
			{
				bStraight = true;
				break;
			}
		}
	}

	TArray<int32> Route;
	if (!bStraight)
	{
		const int32 Start = NearestNode(FromPos);
		const int32 Goal = NearestNode(ToPos);
		if (Start == INDEX_NONE || Goal == INDEX_NONE || Start == Goal || !SolveNodes(Start, Goal, Route) || Route.Num() < 2)
		{
			bStraight = true;
		}
		else if (Direct < Dist2D(FromPos, Nodes[Start].Pos) + Dist2D(Nodes[Goal].Pos, ToPos))
		{
			bStraight = true;   // the road would be a detour
		}
	}

	OutPath.Add(FromPos, OffRoadHalfWidth, false);
	if (bStraight)
	{
		Legs.SolveLeg(FromPos, ToPos, OffRoadHalfWidth, OutPath);
		OutPath.Finish();
		return OutPath.IsValid();
	}

	auto EdgeBetween = [this](int32 A, int32 B) -> const FBSRouteEdge*
	{
		for (int32 EdgeIndex : Nodes[A].Edges)
		{
			const FBSRouteEdge& Edge = Edges[EdgeIndex];
			if ((Edge.A == A && Edge.B == B) || (Edge.A == B && Edge.B == A))
			{
				return &Edge;
			}
		}
		return nullptr;
	};

	// Join the road where it is nearest, not at its first node, and leave it the same way.
	FVector First = Nodes[Route[0]].Pos;
	int32 FirstIndex = 0;
	{
		const FVector& A = Nodes[Route[0]].Pos;
		const FVector& B = Nodes[Route[1]].Pos;
		const float Share = SegmentShare2D(A, B, FromPos);
		if (Share > 0.02f)
		{
			First = FMath::Lerp(A, B, FMath::Min(Share, 0.98f));
		}
	}
	FVector Last = Nodes[Route.Last()].Pos;
	{
		const FVector& A = Nodes[Route[Route.Num() - 2]].Pos;
		const FVector& B = Nodes[Route.Last()].Pos;
		const float Share = SegmentShare2D(A, B, ToPos);
		if (Share < 0.98f)
		{
			Last = FMath::Lerp(A, B, FMath::Max(Share, 0.02f));
		}
	}

	Legs.SolveLeg(FromPos, First, OffRoadHalfWidth, OutPath);
	for (int32 Index = FirstIndex; Index < Route.Num() - 1; ++Index)
	{
		const FBSRouteEdge* Edge = EdgeBetween(Route[Index], Route[Index + 1]);
		const float HalfWidth = Edge ? Edge->HalfWidth : OffRoadHalfWidth;
		const bool bRide = Edge ? Edge->bRide : false;
		const bool bRoad = Edge ? Edge->Kind != EBSRouteKind::Link : false;
		const FVector At = (Index == 0) ? First : Nodes[Route[Index]].Pos;
		OutPath.Add(At, HalfWidth, bRide, bRoad);
	}
	OutPath.Add(Last, OffRoadHalfWidth, false);
	Legs.SolveLeg(Last, ToPos, OffRoadHalfWidth, OutPath);
	OutPath.Finish();
	return OutPath.IsValid();
}
