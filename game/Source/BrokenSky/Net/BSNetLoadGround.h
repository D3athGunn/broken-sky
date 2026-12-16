#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Interfaces/Interface_CollisionDataProvider.h"
#include "BSNetLoadGround.generated.h"

class UBodySetup;

/** A way or a place of the load test's clients on one map (Tools/Online/load/routes/<map>.txt): where they go, and
 *  so where the ground is read. A road is a line of points; a spot is one point (a camp, a trader). */
struct FBSNetLoadRoute
{
	bool bRoad = false;
	/** A spot's kind (camp, trader, ...); empty for a road. */
	FString What;
	FString Id;
	float RadiusCm = 3000.f;
	TArray<FVector2D> Points;
	/** What else the line says of it, as key=value words after the points (a camp's level=, a trader's sells=). */
	TMap<FString, FString> More;

	/** One line a road or a spot: "road <id> <radius_cm> x,y x,y ..." and "spot <what> <id> <radius_cm> x,y"; '#' begins a comment. */
	static bool LoadFile(const FString& File, TArray<FBSNetLoadRoute>& Out);
};

/**
 * The ground of one map where the load test's clients go, as a server with the true map has it: heights on a grid,
 * read once from the map by line traces (BSLoadGroundWrite) and kept in a small file.
 *
 * Each grid point has one height and a kind:
 *   1  ground a hero can walk to from the map's player start: found by going from point to point from the start, each
 *      time to the surface nearest in height, so a bridge's deck, the ground under an arch and a floor under a roof
 *      come out as a hero walks them
 *   2  something solid a hero cannot walk onto from there (a roof, a rock's top, a steep face): its top
 *   0  nothing was read there
 *
 * The walk goes from a point to the next only where nothing stands between them at the height of a hero's body (a
 * sweep sideways: a wall, a fence, a post, a tree), and not into water deep enough to wade (the light client's world
 * has no water). Where two points of walked ground have something across the step between them, the point says so.
 */
struct FBSNetLoadGroundData
{
	static constexpr int32 TileSize = 32;

	struct FTile
	{
		TArray<float> Z;
		TArray<uint8> Kind;
	};

	/** The map's package it was read from, and the grid's step. */
	FString Map;
	float CellCm = 100.f;
	/** The actor and the component a hero stands on at the map's start, by name: the light client's ground takes
	 *  these names, so its hero's word of what he stands on names something the server has. */
	FString BaseActor;
	FString BaseComponent;
	/** The map's player starts. */
	TArray<FVector> Starts;
	/** The points, in tiles of TileSize x TileSize; a tile's key is its first point's grid place over TileSize. */
	TMap<FIntPoint, FTile> Tiles;

	/** A point's byte: its kind in the low bits; over them, for walked ground, the steps a hero cannot take from it
	 *  because something stands across (a wall, a fence, a tree): to the next point east, and to the next one south. */
	static constexpr uint8 KindBits = 3;
	static constexpr uint8 NoWayX = 4;
	static constexpr uint8 NoWayY = 8;

	/** One grid point: its kind (0: none) and height. */
	uint8 Point(int32 Gx, int32 Gy, float& OutZ) const;
	void SetPoint(int32 Gx, int32 Gy, float Z, uint8 Kind);
	void AddFlags(int32 Gx, int32 Gy, uint8 Flags);
	/** The ground's height at a place, within the grid's cell there; false where the cell lacks a corner. bOutWalk:
	 *  all four corners are ground a hero can walk to. */
	bool HeightAt(double X, double Y, float& OutZ, bool* bOutWalk = nullptr) const;
	bool IsWalk(double X, double Y) const;

	bool LoadFile(const FString& File, FString& OutError);
	bool SaveFile(const FString& File) const;

	/** Reads the ground of this world's map: round its player starts (StartRadiusCm) and along the routes. */
	static bool ReadFromWorld(UWorld* World, const TArray<FBSNetLoadRoute>& Routes, float CellCm, float StartRadiusCm, FBSNetLoadGroundData& Out, FString& OutReport);

private:
	void Serialize(FArchive& Ar);
};

/**
 * The walked ground as a map for finding ways: one byte a grid point, over the box the ground's tiles fill.
 *
 * A way goes from grid point to grid point, eight ways round, only where the ground was walked from the start and the
 * step between two points is no more than a hero takes; it keeps a point away from anything that is not walked ground
 * where it can (a wall, a fence, a tree, the edge of what was read).
 */
struct FBSNetLoadWalk
{
	enum : uint8
	{
		Walk = 1,    // walked ground
		WayX = 2,    // a hero steps from this point to the next one east
		WayY = 4,    // ... and to the next one south
		Open = 8     // every point round it is walked ground too, with a step to each of its four sides
	};

	int32 MinX = 0;
	int32 MinY = 0;
	int32 Width = 0;
	int32 Height = 0;
	float CellCm = 100.f;
	TArray<uint8> Cells;

	void Build(const FBSNetLoadGroundData& Data);
	bool IsThere() const { return Cells.Num() > 0; }

	uint8 At(int32 Gx, int32 Gy) const
	{
		const int32 X = Gx - MinX;
		const int32 Y = Gy - MinY;
		return (X >= 0 && Y >= 0 && X < Width && Y < Height) ? Cells[Y * Width + X] : 0;
	}
	FIntPoint PointOf(const FVector2D& Place) const { return FIntPoint(FMath::RoundToInt32(Place.X / CellCm), FMath::RoundToInt32(Place.Y / CellCm)); }
	FVector2D PlaceOf(const FIntPoint& Point) const { return FVector2D(Point.X * static_cast<double>(CellCm), Point.Y * static_cast<double>(CellCm)); }

	/** The walked point nearest to a place within RadiusCm that is not blocked; an open one before any other. */
	bool Nearest(const FVector2D& Place, float RadiusCm, const TSet<FIntPoint>& Blocked, FIntPoint& Out) const;

	/** True when a straight line between two places stays on open walked ground. */
	bool Straight(const FVector2D& From, const FVector2D& To, const TSet<FIntPoint>& Blocked) const;

	/** The way from one place to another over walked ground, as the places to walk to in order (the last is the walked
	 *  point nearest to To). False when there is none, or the search looked at more than MostLooked points. */
	bool FindPath(const FVector2D& From, const FVector2D& To, const TSet<FIntPoint>& Blocked, TArray<FVector2D>& OutPoints, float& OutLengthCm, int32 MostLooked = 600000) const;
};

/**
 * The ground as the light clients of one host stand on it: one collision mesh, cooked once, that every client's
 * stand-in world puts in with a component of its own (UBSNetLoadGroundComponent). So 32 clients have one ground.
 */
UCLASS()
class BROKENSKY_API UBSNetLoadGround : public UObject, public IInterface_CollisionDataProvider
{
	GENERATED_BODY()

public:
	/** Loads the file and cooks the mesh. CookWorld: any game world of this program (the cook asks for one). */
	static UBSNetLoadGround* Make(UObject* Outer, const FString& File, UWorld* CookWorld, FString& OutError);

	const FBSNetLoadGroundData& GetData() const { return Data; }
	const FBSNetLoadWalk& GetWalk() const { return WalkMap; }

	/** The map's roads, camps and traders (Tools/Online/load/routes/<map>.txt; the host's -BSLoadRoutes=<file>). */
	TArray<FBSNetLoadRoute> Routes;

	/** Grid points where the server's world stopped a hero although the ground read lets him through (something thin
	 *  the reading missed): the host's clients learn them as they walk, and their ways go round them. */
	TSet<FIntPoint> Blocked;
	UBodySetup* GetBodySetup() const { return BodySetup; }
	const FBox& GetBounds() const { return Bounds; }
	int32 GetTriangles() const { return Triangles; }

	/** The mesh lies this far over the heights read, so a hero on it is never under the true ground: the server's
	 *  check takes a place a little over the ground and none under it. */
	static constexpr float LiftCm = 6.f;

	// IInterface_CollisionDataProvider
	virtual bool GetPhysicsTriMeshData(struct FTriMeshCollisionData* CollisionData, bool InUseAllTriData) override;
	virtual bool ContainsPhysicsTriMeshData(bool InUseAllTriData) const override;
	virtual bool WantsNegXTriMesh() override { return false; }

	virtual UWorld* GetWorld() const override { return CookWorld.Get(); }

private:
	FBSNetLoadGroundData Data;
	FBSNetLoadWalk WalkMap;

	UPROPERTY()
	TObjectPtr<UBodySetup> BodySetup;

	TWeakObjectPtr<UWorld> CookWorld;
	FBox Bounds = FBox(ForceInit);
	int32 Triangles = 0;
};

/** One world's part of the host's ground: the collision body, and nothing to draw. */
UCLASS()
class BROKENSKY_API UBSNetLoadGroundComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UBSNetLoadGroundComponent();

	UPROPERTY()
	TObjectPtr<UBSNetLoadGround> Ground;

	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
};
