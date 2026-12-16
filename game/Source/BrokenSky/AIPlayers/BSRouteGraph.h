#pragma once

#include "CoreMinimal.h"

/** What a stretch of the route graph is. Roads are ridden; the rest is walked. */
enum class EBSRouteKind : uint8
{
	Road,
	Path,
	Stairs,
	Bridge,
	Street,
	Link
};

struct FBSRouteNode
{
	FVector Pos = FVector::ZeroVector;
	TArray<int32, TInlineAllocator<4>> Edges;
};

struct FBSRouteEdge
{
	int32 A = INDEX_NONE;
	int32 B = INDEX_NONE;
	float Length = 0.f;
	/** Half the width a hero may use, from the middle line. */
	float HalfWidth = 150.f;
	EBSRouteKind Kind = EBSRouteKind::Path;
	/** True where heroes ride. */
	bool bRide = false;
	/** A stretch of a road that lies on the road's own bridge (the plan's "bridged"): it is Bridge by that alone. */
	bool bOnRoadsBridge = false;
};

/** A spot to stand at: by the fountain, at the vendor, in the stable yard. */
struct FBSRouteSpot
{
	FName Id;
	FName Place;
	/** idle, vendor, stable, inn, fountain, bench, gather, view, ... as the design names them. */
	FName Kind;
	FVector Pos = FVector::ZeroVector;
	/** Where a hero standing here faces. */
	float Yaw = 0.f;
	/** A hero sits here. */
	bool bSit = false;
	/** The AI player using it, -1 if free. */
	int32 User = INDEX_NONE;
	/** Its place's flood is done and has not yet looked at it (it was held, or waits its turn): nobody takes it until then (SettleSpot). */
	bool bWaits = false;
	/** Free to be taken. */
	bool IsFree() const { return User == INDEX_NONE && !bWaits; }
};

/** A named part of the zone: the square, the stable, the watchtower. */
struct FBSRoutePlace
{
	FName Id;
	/** As shown to players ("Dawnglade"). */
	FString DisplayName;
	FVector Centre = FVector::ZeroVector;
	float Radius = 1000.f;
	/** The graph node a trip to this place ends at, -1 if the place is not on the graph. */
	int32 Node = INDEX_NONE;
	TArray<int32> Spots;
	/** Heroes walk straight between two points inside it (an open square). */
	bool bOpen = true;
	/** What the design calls it (square, inn, field, camp, bridge, ...) and the region it lies in. */
	FName Kind;
	FName Region;
	/** False for a place no route reaches (a street of a city not built yet): trips there go to its stand-in. */
	bool bReachable = true;
};

/** One point of a hero's path. HalfWidth and bRide describe the stretch from this point to the next. */
struct FBSPathPoint
{
	FVector Pos = FVector::ZeroVector;
	float HalfWidth = 150.f;
	bool bRide = false;
	/** True on a road, a street, a bridge or stairs: the hero keeps inside the half width. False on a leg across open ground. */
	bool bRoad = false;
};

/** A path through the zone: points with the distance along it. */
struct BROKENSKY_API FBSRoutePath
{
	TArray<FBSPathPoint> Points;
	/** Distance along the path at each point. */
	TArray<float> Dist;
	float Length = 0.f;

	void Reset();
	void Add(const FVector& Pos, float HalfWidth, bool bRide, bool bRoad = false);
	/** Call after the last Add. */
	void Finish();
	bool IsValid() const { return Points.Num() >= 2 && Length > 1.f; }

	/** The stretch that holds distance D. */
	int32 SegmentAt(float D) const;

	/** The point at distance D, the direction of travel there (flat), and the stretch's width and ride flag. */
	void Sample(float D, FVector& OutPos, FVector& OutDir, float& OutHalfWidth, bool& bOutRide) const;

	/** The stretch at distance D: its width and what it is. */
	const FBSPathPoint& StretchAt(float D) const { return Points[SegmentAt(FMath::Clamp(D, 0.f, Length))]; }

	/** The distance along the path of the point nearest to Pos, looking only between D - Back and D + Ahead. */
	float Project(const FVector& Pos, float D, float Back, float Ahead) const;

	/** The end of the ridden stretch that holds D (or begins within Slack of D); D if D is not on one. */
	float RideEnd(float D, float Slack = 0.f) const;
};

/**
 * A leg the graph has no road for: from where a hero stands to the nearest road, or across a square.
 * The default is a straight line. A NavMesh solver can take its place later (one class, one call):
 * the route graph asks it for every such leg and for nothing else.
 */
struct BROKENSKY_API FBSRouteLegSolver
{
	virtual ~FBSRouteLegSolver() = default;
	/** Add the points between From and To (To included, From not) to the path. */
	virtual void SolveLeg(const FVector& From, const FVector& To, float HalfWidth, FBSRoutePath& InOutPath) const;
};

/**
 * The zone as AI players know it: roads and paths as a graph, places, spots to stand at, and the cliff edges
 * they must not cross. Built from data (the zone plan and the design's places) or in code for a test level.
 * No NavMesh: a hero follows its path with simple steering (BSAIPlayerSubsystem).
 */
class BROKENSKY_API FBSRouteGraph
{
public:
	void Reset();

	int32 AddNode(const FVector& Pos);
	int32 AddEdge(int32 A, int32 B, EBSRouteKind Kind, float HalfWidth, bool bRide);

	/**
	 * A road or a path as a line of points. Its ends join nodes already within SnapDistance, and a point
	 * that lies on an older stretch splits it, so lines that touch are connected.
	 */
	void AddPolyline(const TArray<FVector>& Points, EBSRouteKind Kind, float HalfWidth, bool bRide, float SnapDistance = 150.f);

	int32 AddPlace(FName Id, const FString& DisplayName, const FVector& Centre, float Radius, bool bOpen = true);
	int32 AddSpot(FName Place, FName Kind, const FVector& Pos, float Yaw, bool bSit = false, FName Id = NAME_None);

	/** Another id for a place: a trip to Alias goes to the place at Index (a stand-in for a place that cannot be reached yet). */
	void AddPlaceAlias(FName Alias, int32 Index) { PlaceAliases.Add(Alias, Index); }

	/**
	 * Tie a place to the routes by a straight link from its centre to the nearest stretch within MaxDistance.
	 * False, with the place marked unreachable, if nothing is that near or the link would pass within
	 * CliffMargin of a marked cliff edge.
	 */
	bool LinkPlace(int32 PlaceIndex, float MaxDistance, float CliffMargin);

	/** The distance from the segment A-B to the nearest cliff piece (a big number if there is none). Works before Finish. */
	float CliffDistanceToSegment(const FVector2D& A, const FVector2D& B) const;

	/**
	 * True if the straight way from the place's centre to Point keeps Margin from every marked cliff edge.
	 * A place is entered at its centre, so a spot that fails this lies beyond an edge.
	 */
	bool IsSafeInPlace(int32 PlaceIndex, const FVector& Point, float Margin) const;

	/** Spots beyond a cliff edge from their place's centre are closed for good. Returns how many. Call after the places are linked. */
	int32 CloseUnsafeSpots(float Margin);

	/** The stretches with both ends within Radius of Centre. */
	void EdgesWithin(const FVector& Centre, float Radius, TArray<int32>& OutEdges) const;

	/** The glide path from the city wall to the landing green, points in the air; empty if the data has none. */
	TArray<FVector> GlidePath;

	/** A cliff edge heroes stay away from, as a line of points. */
	void AddCliffLine(const TArray<FVector2D>& Points, float MaxSegment = 800.f);

	/**
	 * Call once after everything was added: ties every place to the graph (a link to the nearest stretch within
	 * LinkDistance), drops the pieces of cliff lines that a route crosses (within its half width plus CliffGap)
	 * and builds the lookup grids.
	 */
	void Finish(float LinkDistance = 6000.f, float CliffGap = 120.f);

	/** A path from From to To along the graph, or a straight leg when both are in one open place or near each other. */
	bool FindPath(const FVector& FromPos, const FVector& ToPos, FBSRoutePath& OutPath, float OffRoadHalfWidth) const;

	/** The nearest node within MaxDistance, -1 if none. */
	int32 NearestNode(const FVector& Pos, float MaxDistance = 1.e9f) const;

	/**
	 * Distance from P to the nearest cliff edge, and the flat direction away from it.
	 * Returns a big number when no edge is within SearchRadius.
	 */
	float CliffClearance(const FVector2D& P, FVector2D& OutAway, float SearchRadius = 600.f) const;

	int32 FindPlaceIndex(FName Id) const;
	const FBSRoutePlace* FindPlace(FName Id) const;

	/** The place that holds Pos (the nearest centre among those whose radius reaches it), or the nearest place. */
	int32 PlaceAt(const FVector& Pos) const;

	/**
	 * A free spot of this kind at the place, chosen at random; any kind if Kind is none. -1 if all are taken.
	 * The spot is not claimed: set its User.
	 */
	int32 FindFreeSpot(int32 PlaceIndex, FName Kind, FRandomStream& Random) const;

	int32 CountSpots(int32 PlaceIndex, FName Kind) const;

	/** Use this solver for the legs off the graph. The graph owns it. */
	void SetLegSolver(TUniquePtr<FBSRouteLegSolver> Solver);

	float TotalLength() const;
	void DescribeToLog(const TCHAR* Source) const;

	TArray<FBSRouteNode> Nodes;
	TArray<FBSRouteEdge> Edges;
	TArray<FBSRoutePlace> Places;
	TArray<FBSRouteSpot> Spots;

	struct FCliffSegment
	{
		FVector2D A = FVector2D::ZeroVector;
		FVector2D B = FVector2D::ZeroVector;
	};
	TArray<FCliffSegment> Cliffs;
	/** Before road-width gaps are opened. Walking directions off the roads must not use these gaps. */
	TArray<FCliffSegment> UncutCliffs;

	/** How many pieces of cliff lines Finish dropped because a route crosses there. */
	int32 CliffGaps = 0;

	/** The nearest point of any stretch within Reach of Pos (light-008: public, for the place-linking rule of road ends). */
	bool NearestEdge(const FVector& Pos, float Reach, int32& OutEdge, FVector& OutPoint, float& OutDistance) const;

private:
	/** Joins Pos to the graph: an existing node within Snap, or a new node splitting the nearest stretch within Reach. */
	int32 ConnectPoint(const FVector& Pos, float Snap, float Reach);
	int32 SplitEdge(int32 EdgeIndex, const FVector& At);
	bool SolveNodes(int32 Start, int32 Goal, TArray<int32>& OutNodes) const;
	static int64 CellKey(int32 X, int32 Y) { return (static_cast<int64>(X) << 32) ^ static_cast<int64>(static_cast<uint32>(Y)); }

	TMap<FName, int32> PlaceAliases;
	TMap<int64, TArray<int32>> CliffGrid;
	float CliffCell = 1000.f;
	TUniquePtr<FBSRouteLegSolver> LegSolver;

	// Scratch of the path search.
	mutable TArray<float> Cost;
	mutable TArray<int32> From;
	mutable TArray<uint8> Closed;
};
