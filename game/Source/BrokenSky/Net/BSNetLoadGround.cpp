#include "BSNetLoadGround.h"

#include "Algo/Reverse.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "BrokenSky.h"
#include "BSMoveSubsystem.h"
#include "BSWaterTypes.h"

// ---------------------------------------------------------------------------------------------------------------
// The routes.

bool FBSNetLoadRoute::LoadFile(const FString& File, TArray<FBSNetLoadRoute>& Out)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File))
	{
		return false;
	}
	for (const FString& Raw : Lines)
	{
		FString Line = Raw;
		int32 Hash = INDEX_NONE;
		if (Line.FindChar(TEXT('#'), Hash))
		{
			Line.LeftInline(Hash);
		}
		TArray<FString> Words;
		Line.ParseIntoArrayWS(Words);
		if (Words.Num() < 4)
		{
			continue;
		}
		FBSNetLoadRoute Route;
		int32 At = 1;
		if (Words[0] == TEXT("road"))
		{
			Route.bRoad = true;
			Route.Id = Words[At++];
		}
		else if (Words[0] == TEXT("spot") && Words.Num() >= 5)
		{
			Route.What = Words[At++];
			Route.Id = Words[At++];
		}
		else
		{
			continue;
		}
		Route.RadiusCm = FMath::Clamp(FCString::Atof(*Words[At++]), 200.f, 20000.f);
		for (; At < Words.Num(); ++At)
		{
			FString X;
			FString Y;
			if (Words[At].Split(TEXT("="), &X, &Y))
			{
				Route.More.Add(X, Y);
			}
			else if (Words[At].Split(TEXT(","), &X, &Y))
			{
				Route.Points.Add(FVector2D(FCString::Atod(*X), FCString::Atod(*Y)));
			}
		}
		if (Route.Points.Num() > 0)
		{
			Out.Add(MoveTemp(Route));
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The ground's data.

namespace
{
	const uint32 GroundMagic = 0x42534752;   // "BSGR"
	const int32 GroundVersion = 2;   // 2: the steps something stands across (NoWayX, NoWayY)

	FIntPoint TileOf(int32 Gx, int32 Gy, int32& OutIndex)
	{
		const int32 N = FBSNetLoadGroundData::TileSize;
		// (Floor division: the grid goes below zero, and the engine's DivideAndRoundDown rounds towards zero there.)
		const int32 Tx = Gx >= 0 ? Gx / N : -((N - 1 - Gx) / N);
		const int32 Ty = Gy >= 0 ? Gy / N : -((N - 1 - Gy) / N);
		OutIndex = (Gy - Ty * N) * N + (Gx - Tx * N);
		return FIntPoint(Tx, Ty);
	}
}

uint8 FBSNetLoadGroundData::Point(int32 Gx, int32 Gy, float& OutZ) const
{
	int32 Index = 0;
	const FTile* Tile = Tiles.Find(TileOf(Gx, Gy, Index));
	if (!Tile || (Tile->Kind[Index] & KindBits) == 0)
	{
		return 0;
	}
	OutZ = Tile->Z[Index];
	return Tile->Kind[Index] & KindBits;
}

void FBSNetLoadGroundData::AddFlags(int32 Gx, int32 Gy, uint8 Flags)
{
	int32 Index = 0;
	if (FTile* Tile = Tiles.Find(TileOf(Gx, Gy, Index)))
	{
		Tile->Kind[Index] |= Flags;
	}
}

void FBSNetLoadGroundData::SetPoint(int32 Gx, int32 Gy, float Z, uint8 Kind)
{
	int32 Index = 0;
	FTile& Tile = Tiles.FindOrAdd(TileOf(Gx, Gy, Index));
	if (Tile.Z.Num() == 0)
	{
		Tile.Z.SetNumZeroed(TileSize * TileSize);
		Tile.Kind.SetNumZeroed(TileSize * TileSize);
	}
	Tile.Z[Index] = Z;
	Tile.Kind[Index] = Kind;
}

bool FBSNetLoadGroundData::HeightAt(double X, double Y, float& OutZ, bool* bOutWalk) const
{
	const double Fx = X / CellCm;
	const double Fy = Y / CellCm;
	const int32 Gx = FMath::FloorToInt32(Fx);
	const int32 Gy = FMath::FloorToInt32(Fy);
	float Z00 = 0.f;
	float Z10 = 0.f;
	float Z01 = 0.f;
	float Z11 = 0.f;
	const uint8 K00 = Point(Gx, Gy, Z00);
	const uint8 K10 = Point(Gx + 1, Gy, Z10);
	const uint8 K01 = Point(Gx, Gy + 1, Z01);
	const uint8 K11 = Point(Gx + 1, Gy + 1, Z11);
	if (!K00 || !K10 || !K01 || !K11)
	{
		return false;
	}
	// (The cell's two triangles as the mesh has them: split from its first corner to the one across.)
	const float U = static_cast<float>(Fx - Gx);
	const float V = static_cast<float>(Fy - Gy);
	OutZ = U >= V ? Z00 + U * (Z10 - Z00) + V * (Z11 - Z10) : Z00 + V * (Z01 - Z00) + U * (Z11 - Z01);
	if (bOutWalk)
	{
		*bOutWalk = K00 == 1 && K10 == 1 && K01 == 1 && K11 == 1;
	}
	return true;
}

bool FBSNetLoadGroundData::IsWalk(double X, double Y) const
{
	float Z = 0.f;
	bool bWalk = false;
	return HeightAt(X, Y, Z, &bWalk) && bWalk;
}

void FBSNetLoadGroundData::Serialize(FArchive& Ar)
{
	uint32 Magic = GroundMagic;
	int32 Version = GroundVersion;
	Ar << Magic << Version;
	if (Magic != GroundMagic || Version != GroundVersion)
	{
		Ar.SetError();
		return;
	}
	Ar << Map << CellCm << BaseActor << BaseComponent << Starts;
	int32 Count = Tiles.Num();
	Ar << Count;
	if (Ar.IsLoading())
	{
		Tiles.Reset();
		for (int32 Index = 0; Index < Count && !Ar.IsError(); ++Index)
		{
			FIntPoint Key;
			FTile Tile;
			Ar << Key.X << Key.Y << Tile.Z << Tile.Kind;
			if (Tile.Z.Num() != TileSize * TileSize || Tile.Kind.Num() != TileSize * TileSize)
			{
				Ar.SetError();
				return;
			}
			Tiles.Add(Key, MoveTemp(Tile));
		}
	}
	else
	{
		for (TPair<FIntPoint, FTile>& Pair : Tiles)
		{
			Ar << Pair.Key.X << Pair.Key.Y << Pair.Value.Z << Pair.Value.Kind;
		}
	}
}

bool FBSNetLoadGroundData::LoadFile(const FString& File, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("no ground file at %s"), *File);
		return false;
	}
	FMemoryReader Reader(Bytes);
	Serialize(Reader);
	if (Reader.IsError() || CellCm < 10.f)
	{
		OutError = FString::Printf(TEXT("%s is not a ground file of this version"), *File);
		return false;
	}
	return true;
}

bool FBSNetLoadGroundData::SaveFile(const FString& File) const
{
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	const_cast<FBSNetLoadGroundData*>(this)->Serialize(Writer);
	return FFileHelper::SaveArrayToFile(Bytes, *File);
}

// ---------------------------------------------------------------------------------------------------------------
// Reading the ground from a world that has the true map.

namespace
{
	struct FGroundLayer
	{
		float Z = 0.f;
		bool bSlopeOk = false;
		/** Under water deep enough to wade: the light client's world has no water, so its hero keeps out of it. */
		bool bWet = false;
	};
	using FGroundLayers = TArray<FGroundLayer, TInlineAllocator<2>>;

	struct FGroundWork
	{
		TArray<FGroundLayers> Points;
		TArray<int8> Chosen;
	};

	/** A hero needs this much free over the ground he stands on. */
	const float HeadRoomCm = 190.f;
	/** A step up or down a hero takes, over what a walkable slope gives across one cell. */
	const float StepCm = 45.f;
	const float SlopeRise = 1.2f;

	/** Every surface under the sky at this place that would hold a hero's capsule, from the top down. */
	void ReadLayers(UWorld* World, double X, double Y, FCollisionQueryParams& Params, FGroundLayers& Out)
	{
		double Top = 150000.0;
		const double Bottom = -150000.0;
		for (int32 Try = 0; Try < 80 && Out.Num() < 6 && Top > Bottom; ++Try)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, FVector(X, Y, Top), FVector(X, Y, Bottom), ECC_Pawn, Params))
			{
				break;
			}
			if (const AActor* Owner = Hit.GetActor())
			{
				// (A creature or a person that happens to stand there is no ground.)
				if (Owner->IsA<APawn>())
				{
					Params.AddIgnoredActor(Owner);
					continue;
				}
			}
			if (Hit.bStartPenetrating)
			{
				// Inside something solid: on down until the line begins in the open.
				Top -= 100.0;
				continue;
			}
			FGroundLayer Layer;
			Layer.Z = static_cast<float>(Hit.ImpactPoint.Z);
			Layer.bSlopeOk = Hit.ImpactNormal.Z >= 0.64f;
			Out.Add(Layer);
			Top = Hit.ImpactPoint.Z - 10.0;
		}
	}

	bool CanStandOn(const FGroundLayers& Layers, int32 Index)
	{
		return Layers[Index].bSlopeOk && !Layers[Index].bWet && (Index == 0 || Layers[Index - 1].Z - Layers[Index].Z >= HeadRoomCm);
	}

	/** Water this deep over the ground is no ground to walk (a hero wades from 40 cm and is slower there). */
	const float WetFromCm = 30.f;

	/**
	 * Can a hero step from one grid point's ground to the next one's: the ground between them is a slope and no ledge,
	 * and nothing stands between them at the height of
	 * his body. A ball as wide as most of him is swept from over the one to over the other, at his knees' height (just
	 * over anything he steps onto), his waist's and his chest's. So a wall, a fence, a post or a tree between two points
	 * of ground is seen although the line down at each point missed it.
	 */
	bool SideIsOpen(UWorld* World, const FVector& From, const FVector& To, FCollisionQueryParams& Params)
	{
		// First the ground between them: a slope rises a little with every quarter of the way, a ledge (a low wall's flat
		// top, a terrace, a rock's edge) all at once, and a gap (a ditch, a crack) has none at a quarter. A hero walks the
		// one and not the others, and the server lets a walking hero be only where its ground holds him. (Looked at
		// between any two points, of the same height too: a gap lies between two banks of one height.)
		{
			const double MostRise = FMath::Max(StepCm, 0.25 * FVector::Dist2D(From, To) * SlopeRise) + 3.0;
			double Last = From.Z;
			for (int32 Part = 1; Part <= 4; ++Part)
			{
				double Here = To.Z;
				if (Part < 4)
				{
					const FVector At = FMath::Lerp(From, To, 0.25 * Part);
					FHitResult Hit;
					bool bFound = false;
					for (int32 Try = 0; Try < 6 && !bFound; ++Try)
					{
						if (!World->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Last + StepCm + 60.0), FVector(At.X, At.Y, Last - 400.0), ECC_Pawn, Params))
						{
							return false;   // nothing under him there: a gap
						}
						const AActor* Owner = Hit.GetActor();
						if (Owner && Owner->IsA<APawn>())
						{
							Params.AddIgnoredActor(Owner);
							continue;
						}
						bFound = true;
					}
					if (!bFound || Hit.bStartPenetrating)
					{
						return false;
					}
					Here = Hit.ImpactPoint.Z;
				}
				if (FMath::Abs(Here - Last) > MostRise)
				{
					return false;
				}
				Last = Here;
			}
		}
		// (The lowest ball's underside is just over the step a hero takes, StepCm: a rail at his knee stops him.)
		const FCollisionShape Ball = FCollisionShape::MakeSphere(28.f);
		for (const float Up : { StepCm + 30.f, 110.f, 150.f })
		{
			bool bClear = false;
			for (int32 Try = 0; Try < 6 && !bClear; ++Try)
			{
				FHitResult Hit;
				if (!World->SweepSingleByChannel(Hit, From + FVector(0.0, 0.0, Up), To + FVector(0.0, 0.0, Up), FQuat::Identity, ECC_Pawn, Ball, Params))
				{
					bClear = true;
					break;
				}
				const AActor* Owner = Hit.GetActor();
				if (Owner && Owner->IsA<APawn>())
				{
					Params.AddIgnoredActor(Owner);
					continue;
				}
				return false;
			}
			// (Six pawns in the way and still something: no clear sweep, so no step.)
			if (!bClear)
			{
				return false;
			}
		}
		return true;
	}
}

bool FBSNetLoadGroundData::ReadFromWorld(UWorld* World, const TArray<FBSNetLoadRoute>& Routes, float InCellCm, float StartRadiusCm, FBSNetLoadGroundData& Out, FString& OutReport)
{
	if (!World)
	{
		return false;
	}
	const double Began = FPlatformTime::Seconds();
	Out = FBSNetLoadGroundData();
	Out.Map = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	Out.CellCm = FMath::Clamp(InCellCm, 25.f, 500.f);
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		Out.Starts.Add(It->GetActorLocation());
	}
	const double Cell = Out.CellCm;
	const int32 N = TileSize;
	const double TileCm = Cell * N;

	// ---- The tiles to read: round every player start, and along every route.
	TMap<FIntPoint, FGroundWork> Work;
	auto Want = [&](const FVector2D& At, double Radius)
	{
		const int32 X0 = FMath::FloorToInt32((At.X - Radius) / TileCm);
		const int32 X1 = FMath::FloorToInt32((At.X + Radius) / TileCm);
		const int32 Y0 = FMath::FloorToInt32((At.Y - Radius) / TileCm);
		const int32 Y1 = FMath::FloorToInt32((At.Y + Radius) / TileCm);
		for (int32 Ty = Y0; Ty <= Y1; ++Ty)
		{
			for (int32 Tx = X0; Tx <= X1; ++Tx)
			{
				Work.FindOrAdd(FIntPoint(Tx, Ty));
			}
		}
	};
	for (const FVector& Start : Out.Starts)
	{
		Want(FVector2D(Start), StartRadiusCm);
	}
	for (const FBSNetLoadRoute& Route : Routes)
	{
		for (int32 Index = 0; Index < Route.Points.Num(); ++Index)
		{
			Want(Route.Points[Index], Route.RadiusCm);
			if (Route.bRoad && Index + 1 < Route.Points.Num())
			{
				const double Length = FVector2D::Distance(Route.Points[Index], Route.Points[Index + 1]);
				const int32 Steps = FMath::CeilToInt32(Length / FMath::Max(TileCm * 0.5, 100.0));
				for (int32 Step = 1; Step < Steps; ++Step)
				{
					Want(FMath::Lerp(Route.Points[Index], Route.Points[Index + 1], static_cast<double>(Step) / Steps), Route.RadiusCm);
				}
			}
		}
	}
	if (Work.Num() == 0)
	{
		OutReport = TEXT("the map has no player start and the routes name no place: nothing to read");
		return false;
	}

	// ---- Every surface at every point of those tiles, and the water over it.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSLoadGround), false);
	const UBSMoveSubsystem* Waters = UBSMoveSubsystem::Get(World);
	int64 PointsRead = 0;
	int64 PointsWet = 0;
	int32 WaterHint = -1;
	for (TPair<FIntPoint, FGroundWork>& Pair : Work)
	{
		FGroundWork& Tile = Pair.Value;
		Tile.Points.SetNum(N * N);
		Tile.Chosen.Init(-1, N * N);
		for (int32 Ly = 0; Ly < N; ++Ly)
		{
			for (int32 Lx = 0; Lx < N; ++Lx)
			{
				const double X = (Pair.Key.X * N + Lx) * Cell;
				const double Y = (Pair.Key.Y * N + Ly) * Cell;
				FGroundLayers& Layers = Tile.Points[Ly * N + Lx];
				ReadLayers(World, X, Y, Params, Layers);
				++PointsRead;
				FBSWaterSample Water;
				if (Waters && Layers.Num() > 0 && Waters->WaterAt(FVector(X, Y, 0.0), Water, WaterHint))
				{
					WaterHint = Water.Hint;
					bool bAnyWet = false;
					for (FGroundLayer& Layer : Layers)
					{
						Layer.bWet = Water.SurfaceZ - Layer.Z >= WetFromCm;
						bAnyWet |= Layer.bWet;
					}
					PointsWet += bAnyWet ? 1 : 0;
				}
			}
		}
	}

	// ---- The ground a hero walks: from the starts, from point to point, each time to the surface nearest in height
	// that he can stand on, no further up or down than a slope and a step allow.
	auto PointWork = [&](int32 Gx, int32 Gy, int32& OutIndex) -> FGroundWork*
	{
		return Work.Find(TileOf(Gx, Gy, OutIndex));
	};
	TArray<FIntPoint> Queue;
	auto Seed = [&](const FVector2D& At, const float* NearZ) -> bool
	{
		const int32 Gx = FMath::RoundToInt32(At.X / Cell);
		const int32 Gy = FMath::RoundToInt32(At.Y / Cell);
		int32 Index = 0;
		FGroundWork* Tile = PointWork(Gx, Gy, Index);
		if (!Tile)
		{
			return false;
		}
		if (Tile->Chosen[Index] >= 0)
		{
			return true;
		}
		const FGroundLayers& Layers = Tile->Points[Index];
		int32 Best = INDEX_NONE;
		for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
		{
			if (!CanStandOn(Layers, Layer))
			{
				continue;
			}
			if (!NearZ)
			{
				Best = Layer;   // the topmost he can stand on
				break;
			}
			if (FMath::Abs(Layers[Layer].Z - *NearZ) < 300.f && (Best == INDEX_NONE || FMath::Abs(Layers[Layer].Z - *NearZ) < FMath::Abs(Layers[Best].Z - *NearZ)))
			{
				Best = Layer;
			}
		}
		if (Best == INDEX_NONE)
		{
			return false;
		}
		Tile->Chosen[Index] = static_cast<int8>(Best);
		Queue.Add(FIntPoint(Gx, Gy));
		return true;
	};
	auto Flood = [&]()
	{
		static const FIntPoint Sides[] = { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) };
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const FIntPoint At = Queue[Head];
			int32 Index = 0;
			const FGroundWork* Tile = PointWork(At.X, At.Y, Index);
			const float Z = Tile->Points[Index][Tile->Chosen[Index]].Z;
			for (const FIntPoint& Side : Sides)
			{
				int32 NextIndex = 0;
				FGroundWork* Next = PointWork(At.X + Side.X, At.Y + Side.Y, NextIndex);
				if (!Next || Next->Chosen[NextIndex] >= 0)
				{
					continue;
				}
				const FGroundLayers& Layers = Next->Points[NextIndex];
				int32 Best = INDEX_NONE;
				for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
				{
					if (CanStandOn(Layers, Layer) && (Best == INDEX_NONE || FMath::Abs(Layers[Layer].Z - Z) < FMath::Abs(Layers[Best].Z - Z)))
					{
						Best = Layer;
					}
				}
				if (Best != INDEX_NONE && FMath::Abs(Layers[Best].Z - Z) <= Cell * SlopeRise + StepCm
					&& SideIsOpen(World, FVector(At.X * Cell, At.Y * Cell, Z), FVector((At.X + Side.X) * Cell, (At.Y + Side.Y) * Cell, Layers[Best].Z), Params))
				{
					Next->Chosen[NextIndex] = static_cast<int8>(Best);
					Queue.Add(FIntPoint(At.X + Side.X, At.Y + Side.Y));
				}
			}
		}
		Queue.Reset();
	};
	int32 StartsFound = 0;
	for (const FVector& Start : Out.Starts)
	{
		// (A player start stands a capsule's half over the ground.)
		const float Feet = static_cast<float>(Start.Z) - 90.f;
		StartsFound += Seed(FVector2D(Start), &Feet) ? 1 : 0;
	}
	Flood();
	// A place of a route the walk from the starts did not come to (another part of the map, or no start at all): its
	// topmost ground is taken, and the walk goes on from there.
	int32 RoutePoints = 0;
	int32 RoutePointsApart = 0;
	for (const FBSNetLoadRoute& Route : Routes)
	{
		for (const FVector2D& At : Route.Points)
		{
			++RoutePoints;
			int32 Index = 0;
			const FGroundWork* Tile = PointWork(FMath::RoundToInt32(At.X / Cell), FMath::RoundToInt32(At.Y / Cell), Index);
			if (Tile && Tile->Chosen[Index] < 0)
			{
				++RoutePointsApart;
				if (Seed(At, nullptr))
				{
					Flood();
				}
			}
		}
	}

	// ---- What is kept: the walked ground, and the top of everything else.
	int64 Walk = 0;
	int64 Solid = 0;
	for (const TPair<FIntPoint, FGroundWork>& Pair : Work)
	{
		for (int32 Index = 0; Index < N * N; ++Index)
		{
			const FGroundLayers& Layers = Pair.Value.Points[Index];
			const int32 Gx = Pair.Key.X * N + Index % N;
			const int32 Gy = Pair.Key.Y * N + Index / N;
			if (Pair.Value.Chosen[Index] >= 0)
			{
				Out.SetPoint(Gx, Gy, Layers[Pair.Value.Chosen[Index]].Z, 1);
				++Walk;
			}
			else if (Layers.Num() > 0)
			{
				Out.SetPoint(Gx, Gy, Layers[0].Z, 2);
				++Solid;
			}
		}
	}

	// ---- The steps between two points of walked ground that something stands across (the walk went round them).
	int64 StepsShut = 0;
	for (const TPair<FIntPoint, FGroundWork>& Pair : Work)
	{
		for (int32 Index = 0; Index < N * N; ++Index)
		{
			if (Pair.Value.Chosen[Index] < 0)
			{
				continue;
			}
			const int32 Gx = Pair.Key.X * N + Index % N;
			const int32 Gy = Pair.Key.Y * N + Index / N;
			const float Z = Pair.Value.Points[Index][Pair.Value.Chosen[Index]].Z;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Nx = Gx + (Side == 0 ? 1 : 0);
				const int32 Ny = Gy + (Side == 0 ? 0 : 1);
				int32 NextIndex = 0;
				const FGroundWork* Next = PointWork(Nx, Ny, NextIndex);
				if (!Next || Next->Chosen[NextIndex] < 0)
				{
					continue;
				}
				const float NextZ = Next->Points[NextIndex][Next->Chosen[NextIndex]].Z;
				if (FMath::Abs(NextZ - Z) <= Cell * SlopeRise + StepCm && !SideIsOpen(World, FVector(Gx * Cell, Gy * Cell, Z), FVector(Nx * Cell, Ny * Cell, NextZ), Params))
				{
					Out.AddFlags(Gx, Gy, Side == 0 ? NoWayX : NoWayY);
					++StepsShut;
				}
			}
		}
	}

	// ---- What a hero stands on at the start, by name.
	const FVector NameAt = Out.Starts.Num() > 0 ? Out.Starts[0] : (Routes.Num() > 0 ? FVector(Routes[0].Points[0], 150000.0) : FVector::ZeroVector);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, NameAt + FVector(0.0, 0.0, 20.0), FVector(NameAt.X, NameAt.Y, -150000.0), ECC_Pawn, Params)
		&& Hit.GetComponent() && Hit.GetActor() && Hit.GetComponent()->IsFullNameStableForNetworking())
	{
		Out.BaseActor = Hit.GetActor()->GetName();
		Out.BaseComponent = Hit.GetComponent()->GetName();
	}

	OutReport = FString::Printf(TEXT("map %s, a point every %.0f cm: %d tiles, %lld points read, %lld of walked ground and %lld of something solid; %lld points under water (%s); %lld steps between walked points with something across; %d of %d player starts on ground; %d of %d route points were apart from the walk; a hero at the start stands on %s.%s; %.1f s"),
		*Out.Map, Out.CellCm, Work.Num(), PointsRead, Walk, Solid, PointsWet, Waters ? TEXT("the game's waters asked") : TEXT("no waters to ask"), StepsShut, StartsFound, Out.Starts.Num(), RoutePointsApart, RoutePoints,
		Out.BaseActor.IsEmpty() ? TEXT("(nothing with a name the network knows)") : *Out.BaseActor, *Out.BaseComponent, FPlatformTime::Seconds() - Began);
	return Walk > 0;
}

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD // piece L: no test words in a public build
namespace
{
	// BSLoadGroundWrite <file> [<routes file> or -] [<cell cm>] [<start radius cm>]: in a program that has the true map
	// open (a game with no window does), reads the ground where the load test's clients go and writes the file.
	FAutoConsoleCommandWithWorldAndArgs GBSLoadGroundWrite(
		TEXT("BSLoadGroundWrite"),
		TEXT("BSLoadGroundWrite <file> [<routes file> or -] [<cell cm>] [<start radius cm>]: writes the load test's ground file of this map"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1 || !World)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("BSLoadGround: BSLoadGroundWrite <file> [<routes file> or -] [<cell cm>] [<start radius cm>]"));
				return;
			}
			TArray<FBSNetLoadRoute> Routes;
			if (Args.Num() > 1 && Args[1] != TEXT("-") && !FBSNetLoadRoute::LoadFile(Args[1], Routes))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSLoadGround: NO: the routes file %s could not be read"), *Args[1]);
				return;
			}
			const float Cell = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 100.f;
			const float Radius = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 6000.f;
			FBSNetLoadGroundData Data;
			FString Report;
			const bool bRead = FBSNetLoadGroundData::ReadFromWorld(World, Routes, Cell, Radius, Data, Report);
			if (bRead && Data.SaveFile(Args[0]))
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSLoadGround: OK: %s written: %s"), *Args[0], *Report);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSLoadGround: NO: %s was not written: %s"), *Args[0], *Report);
			}
		}));

	// BSLoadGroundProbe <x> <y> <x2> <y2>: what stands between two places at the heights of a hero's body, in a
	// program that has the true map: for finding out why a light client's hero was stopped where the ground read lets
	// him through.
	FAutoConsoleCommandWithWorldAndArgs GBSLoadGroundProbe(
		TEXT("BSLoadGroundProbe"),
		TEXT("BSLoadGroundProbe <x> <y> <x2> <y2>: what a ball swept from the one place to the other hits, every 10 cm of height over the ground"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 4 || !World)
			{
				return;
			}
			const FVector2D From(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]));
			const FVector2D To(FCString::Atod(*Args[2]), FCString::Atod(*Args[3]));
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BSLoadGroundProbe), false);
			FGroundLayers FromLayers;
			FGroundLayers ToLayers;
			ReadLayers(World, From.X, From.Y, Params, FromLayers);
			ReadLayers(World, To.X, To.Y, Params, ToLayers);
			if (FromLayers.Num() == 0 || ToLayers.Num() == 0)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSLoadGroundProbe: no ground under one of the two places"));
				return;
			}
			const float FromZ = FromLayers.Last().Z;
			const float ToZ = ToLayers.Last().Z;
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadGroundProbe: from %.0f,%.0f (ground %.0f, %d surfaces) to %.0f,%.0f (ground %.0f, %d surfaces)"),
				From.X, From.Y, FromZ, FromLayers.Num(), To.X, To.Y, ToZ, ToLayers.Num());
			for (float Up = 30.f; Up <= 190.f; Up += 10.f)
			{
				FHitResult Hit;
				const bool bHit = World->SweepSingleByChannel(Hit, FVector(From, FromZ + Up), FVector(To, ToZ + Up), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(28.f), Params);
				const FString What = !bHit ? FString(TEXT("free")) : FString::Printf(TEXT("stopped by %s.%s at %.0f,%.0f,%.0f%s"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"),
					Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("?"), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Hit.bStartPenetrating ? TEXT(" (inside it at the start)") : TEXT(""));
				UE_LOG(LogBrokenSky, Display, TEXT("BSLoadGroundProbe:   a ball %3.0f cm over the ground: %s"), Up, *What);
			}
		}));
}
#endif

// ---------------------------------------------------------------------------------------------------------------
// The walked ground as a map for finding ways.

void FBSNetLoadWalk::Build(const FBSNetLoadGroundData& Data)
{
	Cells.Reset();
	Width = 0;
	Height = 0;
	CellCm = Data.CellCm;
	if (Data.Tiles.Num() == 0)
	{
		return;
	}
	const int32 N = FBSNetLoadGroundData::TileSize;
	FIntPoint Low(MAX_int32, MAX_int32);
	FIntPoint High(MIN_int32, MIN_int32);
	for (const TPair<FIntPoint, FBSNetLoadGroundData::FTile>& Pair : Data.Tiles)
	{
		Low = FIntPoint(FMath::Min(Low.X, Pair.Key.X), FMath::Min(Low.Y, Pair.Key.Y));
		High = FIntPoint(FMath::Max(High.X, Pair.Key.X), FMath::Max(High.Y, Pair.Key.Y));
	}
	const int64 Wide = static_cast<int64>(High.X - Low.X + 1) * N;
	const int64 Tall = static_cast<int64>(High.Y - Low.Y + 1) * N;
	if (Wide * Tall > 96 * 1024 * 1024)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLoad: the ground's box is %lld x %lld points: too large for a map of ways; the clients find none"), Wide, Tall);
		return;
	}
	MinX = Low.X * N;
	MinY = Low.Y * N;
	Width = static_cast<int32>(Wide);
	Height = static_cast<int32>(Tall);
	Cells.SetNumZeroed(Width * Height);
	TArray<float> Heights;
	Heights.SetNumZeroed(Width * Height);
	TArray<uint8> Shut;
	Shut.SetNumZeroed(Width * Height);
	for (const TPair<FIntPoint, FBSNetLoadGroundData::FTile>& Pair : Data.Tiles)
	{
		const int32 X0 = Pair.Key.X * N - MinX;
		const int32 Y0 = Pair.Key.Y * N - MinY;
		for (int32 Index = 0; Index < N * N; ++Index)
		{
			const int32 At = (Y0 + Index / N) * Width + X0 + Index % N;
			Heights[At] = Pair.Value.Z[Index];
			Cells[At] = (Pair.Value.Kind[Index] & FBSNetLoadGroundData::KindBits) == 1 ? Walk : 0;
			Shut[At] = Pair.Value.Kind[Index] & (FBSNetLoadGroundData::NoWayX | FBSNetLoadGroundData::NoWayY);
		}
	}
	const float MostStep = CellCm * SlopeRise + StepCm;
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			const int32 At = Y * Width + X;
			if (!(Cells[At] & Walk))
			{
				continue;
			}
			if (X + 1 < Width && (Cells[At + 1] & Walk) && !(Shut[At] & FBSNetLoadGroundData::NoWayX) && FMath::Abs(Heights[At + 1] - Heights[At]) <= MostStep)
			{
				Cells[At] |= WayX;
			}
			if (Y + 1 < Height && (Cells[At + Width] & Walk) && !(Shut[At] & FBSNetLoadGroundData::NoWayY) && FMath::Abs(Heights[At + Width] - Heights[At]) <= MostStep)
			{
				Cells[At] |= WayY;
			}
		}
	}
	for (int32 Y = 1; Y + 1 < Height; ++Y)
	{
		for (int32 X = 1; X + 1 < Width; ++X)
		{
			const int32 At = Y * Width + X;
			const bool bRound = (Cells[At] & Walk) && (Cells[At - Width - 1] & Walk) && (Cells[At - Width + 1] & Walk) && (Cells[At + Width - 1] & Walk) && (Cells[At + Width + 1] & Walk);
			// (Open: a step to each of its four sides, and the steps round it across each corner.)
			const bool bSides = (Cells[At] & WayX) && (Cells[At] & WayY) && (Cells[At - 1] & WayX) && (Cells[At - Width] & WayY)
				&& (Cells[At - Width - 1] & WayX) && (Cells[At - Width - 1] & WayY) && (Cells[At - Width] & WayX) && (Cells[At - Width + 1] & WayY)
				&& (Cells[At - 1] & WayY) && (Cells[At + 1] & WayY) && (Cells[At + Width - 1] & WayX) && (Cells[At + Width] & WayX);
			if (bRound && bSides)
			{
				Cells[At] |= Open;
			}
		}
	}
}

bool FBSNetLoadWalk::Nearest(const FVector2D& Place, float RadiusCm, const TSet<FIntPoint>& Blocked, FIntPoint& Out) const
{
	if (!IsThere())
	{
		return false;
	}
	const FIntPoint Middle = PointOf(Place);
	const int32 Reach = FMath::Clamp(FMath::CeilToInt32(RadiusCm / CellCm), 0, 200);
	double Best = TNumericLimits<double>::Max();
	for (int32 Y = Middle.Y - Reach; Y <= Middle.Y + Reach; ++Y)
	{
		for (int32 X = Middle.X - Reach; X <= Middle.X + Reach; ++X)
		{
			const uint8 Cell = At(X, Y);
			if (!(Cell & Walk) || Blocked.Contains(FIntPoint(X, Y)))
			{
				continue;
			}
			// (An open point counts as two cells nearer than one beside a wall.)
			const double Far = FVector2D::Distance(PlaceOf(FIntPoint(X, Y)), Place) + ((Cell & Open) ? 0.0 : 2.0 * CellCm);
			if (Far < Best && FVector2D::Distance(PlaceOf(FIntPoint(X, Y)), Place) <= RadiusCm + CellCm)
			{
				Best = Far;
				Out = FIntPoint(X, Y);
			}
		}
	}
	return Best < TNumericLimits<double>::Max();
}

bool FBSNetLoadWalk::Straight(const FVector2D& From, const FVector2D& To, const TSet<FIntPoint>& Blocked) const
{
	if (!IsThere())
	{
		return false;
	}
	const double Length = FVector2D::Distance(From, To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / (CellCm * 0.5)));
	FIntPoint Last(MAX_int32, MAX_int32);
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const FIntPoint Point = PointOf(FMath::Lerp(From, To, static_cast<double>(Step) / Steps));
		if (Point == Last)
		{
			continue;
		}
		Last = Point;
		if (!(At(Point.X, Point.Y) & Open) || (Blocked.Num() > 0 && Blocked.Contains(Point)))
		{
			return false;
		}
	}
	return true;
}

bool FBSNetLoadWalk::FindPath(const FVector2D& From, const FVector2D& To, const TSet<FIntPoint>& Blocked, TArray<FVector2D>& OutPoints, float& OutLengthCm, int32 MostLooked) const
{
	OutPoints.Reset();
	OutLengthCm = 0.f;
	FIntPoint Start;
	FIntPoint Goal;
	static const TSet<FIntPoint> Nothing;
	// (Where he stands is where he stands, blocked or not; where he goes is not blocked.)
	if (!Nearest(From, 400.f, Nothing, Start) || !Nearest(To, 1200.f, Blocked, Goal))
	{
		return false;
	}
	// The search's own box: the two ends and room round them, at most MostBoxPoints points (9 bytes each while the
	// search runs: about 36 MB at the most). Less room where the box would be bigger; ends too far apart for even the
	// least room have no way (on the zone's read part the longest way, across it, takes about a third of that).
	const int64 MostBoxPoints = 4 * 1024 * 1024;
	int32 Room = FMath::Max(120, FMath::RoundToInt32(0.6 * FVector2D::Distance(From, To) / CellCm));
	int32 X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;
	for (;;)
	{
		X0 = FMath::Max(MinX, FMath::Min(Start.X, Goal.X) - Room);
		Y0 = FMath::Max(MinY, FMath::Min(Start.Y, Goal.Y) - Room);
		X1 = FMath::Min(MinX + Width - 1, FMath::Max(Start.X, Goal.X) + Room);
		Y1 = FMath::Min(MinY + Height - 1, FMath::Max(Start.Y, Goal.Y) + Room);
		if (static_cast<int64>(X1 - X0 + 1) * (Y1 - Y0 + 1) <= MostBoxPoints || Room <= 20)
		{
			break;
		}
		Room = FMath::Max(20, Room * 3 / 4);
	}
	const int32 W = X1 - X0 + 1;
	const int32 H = Y1 - Y0 + 1;
	if (W <= 0 || H <= 0 || static_cast<int64>(W) * H > MostBoxPoints)
	{
		return false;
	}
	TArray<float> Cost;
	Cost.Init(TNumericLimits<float>::Max(), W * H);
	TArray<int32> Came;
	Came.Init(-1, W * H);
	TBitArray<> Done(false, W * H);
	struct FOpen
	{
		float Guess;
		int32 Index;
		bool operator<(const FOpen& Other) const { return Guess < Other.Guess; }
	};
	TArray<FOpen> Heap;
	auto Guess = [&](int32 X, int32 Y)
	{
		const int32 Dx = FMath::Abs(X - Goal.X);
		const int32 Dy = FMath::Abs(Y - Goal.Y);
		return static_cast<float>(FMath::Max(Dx, Dy)) + 0.41421356f * FMath::Min(Dx, Dy);
	};
	// (A step between two neighbours: both ends have the way's bit on the lower one.)
	auto Way = [&](int32 X, int32 Y, int32 Dx, int32 Dy) -> bool
	{
		if (Dx != 0 && Dy == 0)
		{
			return (At(Dx > 0 ? X : X - 1, Y) & WayX) != 0;
		}
		if (Dx == 0 && Dy != 0)
		{
			return (At(X, Dy > 0 ? Y : Y - 1) & WayY) != 0;
		}
		// Across a cell: round both of its other corners too, so no corner is cut.
		return (At(Dx > 0 ? X : X - 1, Y) & WayX) && (At(Dx > 0 ? X : X - 1, Y + Dy) & WayX) && (At(X, Dy > 0 ? Y : Y - 1) & WayY) && (At(X + Dx, Dy > 0 ? Y : Y - 1) & WayY);
	};
	const int32 StartIndex = (Start.Y - Y0) * W + (Start.X - X0);
	const int32 GoalIndex = (Goal.Y - Y0) * W + (Goal.X - X0);
	Cost[StartIndex] = 0.f;
	Heap.HeapPush(FOpen{ Guess(Start.X, Start.Y), StartIndex });
	int32 Looked = 0;
	bool bFound = false;
	while (Heap.Num() > 0)
	{
		FOpen Top;
		Heap.HeapPop(Top, EAllowShrinking::No);
		if (Done[Top.Index])
		{
			continue;
		}
		Done[Top.Index] = true;
		if (Top.Index == GoalIndex)
		{
			bFound = true;
			break;
		}
		if (++Looked > MostLooked)
		{
			break;
		}
		const int32 X = Top.Index % W + X0;
		const int32 Y = Top.Index / W + Y0;
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				const int32 Nx = X + Dx;
				const int32 Ny = Y + Dy;
				if ((Dx == 0 && Dy == 0) || Nx < X0 || Ny < Y0 || Nx > X1 || Ny > Y1)
				{
					continue;
				}
				const int32 Next = (Ny - Y0) * W + (Nx - X0);
				if (Done[Next] || !Way(X, Y, Dx, Dy))
				{
					continue;
				}
				const uint8 Cell = At(Nx, Ny);
				if (Blocked.Num() > 0 && Blocked.Contains(FIntPoint(Nx, Ny)))
				{
					continue;
				}
				// (Beside something that is no walked ground: three times as far, so a way keeps off where it can.)
				const float Step = ((Dx != 0 && Dy != 0) ? 1.41421356f : 1.f) * ((Cell & Open) ? 1.f : 3.f);
				const float NewCost = Cost[Top.Index] + Step;
				if (NewCost < Cost[Next])
				{
					Cost[Next] = NewCost;
					Came[Next] = Top.Index;
					Heap.HeapPush(FOpen{ NewCost + Guess(Nx, Ny), Next });
				}
			}
		}
	}
	if (!bFound)
	{
		return false;
	}
	TArray<FIntPoint> Points;
	for (int32 Index = GoalIndex; Index >= 0; Index = Came[Index])
	{
		Points.Add(FIntPoint(Index % W + X0, Index / W + Y0));
	}
	Algo::Reverse(Points);
	// Fewer places: from each kept one, on to the farthest later one a straight line over open ground reaches.
	int32 Kept = 0;
	OutPoints.Add(PlaceOf(Points[0]));
	while (Kept + 1 < Points.Num())
	{
		int32 Next = Kept + 1;
		const int32 Far = FMath::Min(Points.Num() - 1, Kept + 40);
		for (int32 Try = Far; Try > Kept + 1; --Try)
		{
			if (Straight(PlaceOf(Points[Kept]), PlaceOf(Points[Try]), Blocked))
			{
				Next = Try;
				break;
			}
		}
		OutLengthCm += static_cast<float>(FVector2D::Distance(PlaceOf(Points[Kept]), PlaceOf(Points[Next])));
		OutPoints.Add(PlaceOf(Points[Next]));
		Kept = Next;
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The host's one ground.

UBSNetLoadGround* UBSNetLoadGround::Make(UObject* Outer, const FString& File, UWorld* InCookWorld, FString& OutError)
{
	const double Began = FPlatformTime::Seconds();
	UBSNetLoadGround* Ground = NewObject<UBSNetLoadGround>(Outer);
	if (!Ground->Data.LoadFile(File, OutError))
	{
		return nullptr;
	}
	if (!InCookWorld || !InCookWorld->IsGameWorld())
	{
		OutError = TEXT("no game world to cook the ground's mesh in");
		return nullptr;
	}
	Ground->CookWorld = InCookWorld;
	// As a procedural mesh makes its collision at run time: complex collision used as the simple one. Not marked as
	// having cooked data, so the engine cooks it here and now and asks no cache for it.
	UBodySetup* Setup = NewObject<UBodySetup>(Ground);
	Setup->BodySetupGuid = FGuid::NewGuid();
	Setup->bGenerateMirroredCollision = false;
	Setup->bDoubleSidedGeometry = true;
	Setup->CollisionTraceFlag = CTF_UseComplexAsSimple;
	Setup->bHasCookedCollisionData = false;
	Ground->BodySetup = Setup;
	Setup->CreatePhysicsMeshes();
	if (Ground->Triangles == 0)
	{
		OutError = FString::Printf(TEXT("%s has no ground to stand on"), *File);
		return nullptr;
	}
	Ground->WalkMap.Build(Ground->Data);
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the ground of %s: %d triangles from %d tiles, a point every %.0f cm, its map of ways %d x %d points, made in %.1f s (%s)"),
		*Ground->Data.Map, Ground->Triangles, Ground->Data.Tiles.Num(), Ground->Data.CellCm, Ground->WalkMap.Width, Ground->WalkMap.Height, FPlatformTime::Seconds() - Began, *File);
	return Ground;
}

bool UBSNetLoadGround::ContainsPhysicsTriMeshData(bool InUseAllTriData) const
{
	return Data.Tiles.Num() > 0;
}

bool UBSNetLoadGround::GetPhysicsTriMeshData(FTriMeshCollisionData* CollisionData, bool InUseAllTriData)
{
	const int32 N = FBSNetLoadGroundData::TileSize;
	const float Cell = Data.CellCm;
	TArray<int32> Local;
	Bounds = FBox(ForceInit);
	for (const TPair<FIntPoint, FBSNetLoadGroundData::FTile>& Pair : Data.Tiles)
	{
		// The tile's cells, with the next tiles' first points as their far corners: each corner once a tile.
		Local.Init(INDEX_NONE, (N + 1) * (N + 1));
		const int32 Gx0 = Pair.Key.X * N;
		const int32 Gy0 = Pair.Key.Y * N;
		auto Corner = [&](int32 Lx, int32 Ly) -> int32
		{
			int32& Index = Local[Ly * (N + 1) + Lx];
			if (Index == INDEX_NONE)
			{
				float Z = 0.f;
				if (!Data.Point(Gx0 + Lx, Gy0 + Ly, Z))
				{
					Index = -2;
				}
				else
				{
					const FVector3f At((Gx0 + Lx) * Cell, (Gy0 + Ly) * Cell, Z + LiftCm);
					Index = CollisionData->Vertices.Add(At);
					Bounds += FVector(At);
				}
			}
			return Index;
		};
		for (int32 Ly = 0; Ly < N; ++Ly)
		{
			for (int32 Lx = 0; Lx < N; ++Lx)
			{
				const int32 A = Corner(Lx, Ly);
				const int32 B = Corner(Lx + 1, Ly);
				const int32 C = Corner(Lx + 1, Ly + 1);
				const int32 D = Corner(Lx, Ly + 1);
				if (A < 0 || B < 0 || C < 0 || D < 0)
				{
					continue;
				}
				FTriIndices First;
				First.v0 = A;
				First.v1 = C;
				First.v2 = B;
				FTriIndices Second;
				Second.v0 = A;
				Second.v1 = D;
				Second.v2 = C;
				CollisionData->Indices.Add(First);
				CollisionData->Indices.Add(Second);
				CollisionData->MaterialIndices.Add(0);
				CollisionData->MaterialIndices.Add(0);
			}
		}
	}
	CollisionData->bFlipNormals = true;
	CollisionData->bDeformableMesh = false;
	CollisionData->bFastCook = false;
	Triangles = CollisionData->Indices.Num();
	return Triangles > 0;
}

// ---------------------------------------------------------------------------------------------------------------
// One world's part of it.

UBSNetLoadGroundComponent::UBSNetLoadGroundComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Mobility = EComponentMobility::Static;
	SetCollisionProfileName(TEXT("BlockAll"));
	SetGenerateOverlapEvents(false);
	bCanEverAffectNavigation = false;
}

UBodySetup* UBSNetLoadGroundComponent::GetBodySetup()
{
	return Ground ? Ground->GetBodySetup() : nullptr;
}

FBoxSphereBounds UBSNetLoadGroundComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return Ground && Ground->GetBounds().IsValid ? FBoxSphereBounds(Ground->GetBounds().TransformBy(LocalToWorld)) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.f);
}
