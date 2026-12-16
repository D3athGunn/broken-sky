// Small life: what makes a still picture of a meadow or a court feel alive. Butterflies over flowers, birds high over
// the towers, a flock that crosses the plain, birds that fly up from the road, pigeons that walk and scatter, petals
// and leaves from their trees, fireflies in shade, motes in a sunbeam, rings of fish on still water, dragonflies.
//
// Each kind is a row of effects.json ("life_...", Tools/Effects/world_table.py) whose "stand" part is played by a place
// of the world (BSEffectsPlaces.cpp): the places' table says where (effects_places.json, Tools/Effects/make_places.py),
// fixed (a tower, the court) or found near the camera by its finders (the flora's trees and flowers by their meshes,
// areas round the camera, still water, the road ahead of a rider). A piece is a loose piece of the world's pool with a
// way of moving of its own (the layer's "fly") and a body of a few quads made in Blender (effects_bodies.json,
// Tools/Effects/life_bodies.py). Only near the camera, under a budget of its own, on the effects' one sheet: no
// shadow, no collision, no component.

#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSMoveSubsystem.h"
#include "BrokenSky.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

namespace
{
	FVector3f ReadPoint(const TSharedPtr<FJsonValue>& Value)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Value.IsValid() || !Value->TryGetArray(List) || List->Num() < 2)
		{
			return FVector3f::ZeroVector;
		}
		return FVector3f((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), List->Num() >= 3 ? (*List)[2]->AsNumber() : 0.0);
	}

	float FacingOf(const FVector& Way, float Fallback)
	{
		return Way.SizeSquared2D() > 1.0 ? FMath::Atan2(static_cast<float>(Way.Y), static_cast<float>(Way.X)) : Fallback;
	}

	/** How many of the piece's beats are seen as beats: at 60 frames a second a wing faster than this is a blur. */
	constexpr float MostBeatsSeen = 14.f;
}

// ------------------------------------------------------------------------------------------------ the bodies

void UBSEffectsSubsystem::ReadBodies()
{
	FBSWorldFx& W = WorldFx;
	W.bBodiesRead = true;
	W.LifeBodies.Reset();
	const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/effects_bodies.json");
	FString Text;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Bodies = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()
		|| !Root->TryGetObjectField(TEXT("bodies"), Bodies))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Small life: no bodies (%s); every piece is one quad"), *Path);
		return;
	}
	FString Names;
	for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Bodies)->Values)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Object))
		{
			continue;
		}
		FBSFxBody Body;
		double Number = 100.0;
		Body.Length = (*Object)->TryGetNumberField(TEXT("length"), Number) ? FMath::Max(static_cast<float>(Number), 1.f) : 100.f;
		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("parts"), Parts))
		{
			for (const TSharedPtr<FJsonValue>& Each : *Parts)
			{
				const TSharedPtr<FJsonObject>* PartObject = nullptr;
				if (!Each.IsValid() || !Each->TryGetObject(PartObject))
				{
					continue;
				}
				FBSFxBodyPart& Part = Body.Parts.AddDefaulted_GetRef();
				FString Word;
				(*PartObject)->TryGetStringField(TEXT("name"), Word);
				Part.Name = FName(*Word);
				Part.Pivot = ReadPoint((*PartObject)->TryGetField(TEXT("pivot")));
				Part.Axis = ReadPoint((*PartObject)->TryGetField(TEXT("axis"))).GetSafeNormal();
				Part.Rest = (*PartObject)->TryGetNumberField(TEXT("rest"), Number) ? static_cast<float>(Number) : 0.f;
				Part.Share = (*PartObject)->TryGetNumberField(TEXT("share"), Number) ? static_cast<float>(Number) : 0.f;
				Part.Glide = (*PartObject)->TryGetNumberField(TEXT("glide"), Number) ? static_cast<float>(Number) : Part.Rest;
				Part.Parent = (*PartObject)->TryGetNumberField(TEXT("parent"), Number) ? FMath::RoundToInt(Number) : -1;
				if (Part.Parent >= Body.Parts.Num() - 1)
				{
					Part.Parent = -1;
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Quads = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("quads"), Quads))
		{
			for (const TSharedPtr<FJsonValue>& Each : *Quads)
			{
				const TSharedPtr<FJsonObject>* QuadObject = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* Corners = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* UVs = nullptr;
				if (!Each.IsValid() || !Each->TryGetObject(QuadObject) || !(*QuadObject)->TryGetArrayField(TEXT("corners"), Corners) || Corners->Num() != 4
					|| !(*QuadObject)->TryGetArrayField(TEXT("uv"), UVs) || UVs->Num() != 4)
				{
					continue;
				}
				FBSFxBodyQuad& Quad = Body.Quads.AddDefaulted_GetRef();
				for (int32 Corner = 0; Corner < 4; ++Corner)
				{
					Quad.Corners[Corner] = ReadPoint((*Corners)[Corner]);
					const FVector3f UV = ReadPoint((*UVs)[Corner]);
					Quad.UV[Corner] = FVector2f(UV.X, UV.Y);
				}
				FString Word;
				(*QuadObject)->TryGetStringField(TEXT("cell"), Word);
				Quad.CellName = FName(*Word);
				if (!Atlas.FindCell(Quad.CellName, Quad.Cell))
				{
					Data.Problems.Add(FString::Printf(TEXT("effects_bodies.json: %s's shape '%s' is not on the sheet"), *Pair.Key, *Word));
				}
				Quad.Part = (*QuadObject)->TryGetNumberField(TEXT("part"), Number) ? FMath::Clamp(FMath::RoundToInt(Number), 0, FMath::Max(Body.Parts.Num() - 1, 0)) : 0;
			}
		}
		if (Body.Parts.Num() == 0)
		{
			Body.Parts.AddDefaulted();
		}
		Names += FString::Printf(TEXT("%s%s (%d quads, %d parts)"), Names.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Body.Quads.Num(), Body.Parts.Num());
		W.LifeBodies.Add(FName(*Pair.Key), MoveTemp(Body));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Small life: bodies %s"), *Names);
}

// ------------------------------------------------------------------------------------------------ the one scan of placed meshes

int32 UBSEffectsSubsystem::WantMesh(const FString& NameOrStart)
{
	FBSWorldMeshIndex& Index = WorldFx.MeshIndex;
	const int32 Found = Index.Wanted.IndexOfByKey(NameOrStart);
	if (Found != INDEX_NONE)
	{
		return Found;
	}
	Index.bDirty = true;
	Index.Pieces.AddDefaulted();
	return Index.Wanted.Add(NameOrStart);
}

void UBSEffectsSubsystem::BuildMeshIndex()
{
	// Every place of the table that stands on a mesh and every finder that looks for a kind of tree or flower is served by
	// this one pass over the level's placed meshes, made once things have loaded and again only while a place is missing.
	FBSWorldMeshIndex& Index = WorldFx.MeshIndex;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	Index.bDirty = false;
	Index.BuiltAt = WorldFx.Now;
	++Index.Builds;
	Index.Components = 0;
	Index.MeshNames.Reset();
	Index.MeshBoxes.Reset();
	for (TArray<FBSPlacedPiece>& Each : Index.Pieces)
	{
		Each.Reset();
	}
	if (Index.Wanted.Num() == 0)
	{
		return;
	}
	TMap<const UStaticMesh*, int32> MeshSlots;
	TArray<int32> Matches;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		const UStaticMeshComponent* Component = *It;
		const UStaticMesh* Mesh = Component->GetStaticMesh();
		if (!Mesh || Component->GetWorld() != World)
		{
			continue;
		}
		const FString Name = Mesh->GetName();
		Matches.Reset();
		for (int32 Wanted = 0; Wanted < Index.Wanted.Num(); ++Wanted)
		{
			if (Name.StartsWith(Index.Wanted[Wanted], ESearchCase::CaseSensitive))
			{
				Matches.Add(Wanted);
			}
		}
		if (Matches.Num() == 0)
		{
			continue;
		}
		++Index.Components;
		int32* Slot = MeshSlots.Find(Mesh);
		if (!Slot)
		{
			Slot = &MeshSlots.Add(Mesh, Index.MeshNames.Add(Mesh->GetFName()));
			Index.MeshBoxes.Add(Mesh->GetBoundingBox());
		}
		const FBox& Box = Index.MeshBoxes[*Slot];
		auto Add = [&](const FTransform& Transform)
		{
			FBSPlacedPiece Piece;
			Piece.Transform = Transform;
			const FVector Scale = Transform.GetScale3D().GetAbs();
			Piece.Top = static_cast<float>(Box.Max.Z * Scale.Z);
			Piece.HalfWidth = static_cast<float>(0.25 * ((Box.Max.X - Box.Min.X) * Scale.X + (Box.Max.Y - Box.Min.Y) * Scale.Y));
			Piece.Mesh = *Slot;
			for (const int32 Wanted : Matches)
			{
				Index.Pieces[Wanted].Add(Piece);
			}
		};
		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
		{
			const int32 Count = Instanced->GetInstanceCount();
			for (int32 Each = 0; Each < Count; ++Each)
			{
				FTransform Transform;
				if (Instanced->GetInstanceTransform(Each, Transform, true))
				{
					Add(Transform);
				}
			}
		}
		else
		{
			Add(Component->GetComponentTransform());
		}
	}
	// A test's stand-ins: meshes the level does not have (a kind of tree not planted yet), found as if it had them.
	for (const FBSMeshStandIn& StandIn : WorldFx.MeshStandIns)
	{
		const FName Name(*StandIn.Name);
		int32 Slot = Index.MeshNames.IndexOfByKey(Name);
		if (Slot == INDEX_NONE)
		{
			Slot = Index.MeshNames.Add(Name);
			Index.MeshBoxes.Add(FBox(FVector(-StandIn.Piece.HalfWidth, -StandIn.Piece.HalfWidth, 0.f), FVector(StandIn.Piece.HalfWidth, StandIn.Piece.HalfWidth, StandIn.Piece.Top)));
		}
		for (int32 Wanted = 0; Wanted < Index.Wanted.Num(); ++Wanted)
		{
			if (StandIn.Name.StartsWith(Index.Wanted[Wanted], ESearchCase::CaseSensitive))
			{
				FBSPlacedPiece Piece = StandIn.Piece;
				Piece.Mesh = Slot;
				Index.Pieces[Wanted].Add(Piece);
			}
		}
	}
	Index.Took = FPlatformTime::Seconds() - Began;
	FString Counts;
	for (int32 Wanted = 0; Wanted < Index.Wanted.Num(); ++Wanted)
	{
		Counts += FString::Printf(TEXT("%s%s %d"), Counts.IsEmpty() ? TEXT("") : TEXT(", "), *Index.Wanted[Wanted], Index.Pieces[Wanted].Num());
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Effects: one scan of the placed meshes (%d, at %.0f s): %d components of %d meshes in %.2f ms; %s"), Index.Builds, WorldFx.Now,
		Index.Components, Index.MeshNames.Num(), Index.Took * 1000.0, *Counts);
}

// ------------------------------------------------------------------------------------------------ the finders

void UBSEffectsSubsystem::TickLife(float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	if (W.MeshIndex.bDirty && W.Now > 2.0)
	{
		BuildMeshIndex();
	}
	if (!W.bLifeOn || W.Finders.Num() == 0)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		W.Counters.LifeSeconds += FPlatformTime::Seconds() - Began;
	};
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	const float SunDegrees = W.SunWay.IsZero() ? 45.f : FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(-W.SunWay.Z), -1.f, 1.f)));
	const float ShadeLight = UBSEffectsSettings::Get()->ShadeLight;
	const FVector Camera = CameraPlace;

	for (int32 F = 0; F < W.Finders.Num(); ++F)
	{
		FBSWorldLifeFinder& Finder = W.Finders[F];
		if (Finder.bFollow)
		{
			// A sky that goes with the camera: the flock is thrown from where the camera is now.
			for (FBSWorldStand& Stand : W.Stands)
			{
				if (Stand.Finder == F)
				{
					Stand.Place = Camera + FVector(0.f, 0.f, Finder.Up);
				}
			}
		}
		if (W.Now < Finder.NextLook)
		{
			continue;
		}
		Finder.NextLook = W.Now + Finder.Every;
		const bool bTime = SunDegrees >= Finder.SunDegrees.X && SunDegrees <= Finder.SunDegrees.Y;
		bool bInArea = Finder.Areas.Num() == 0;
		for (const FVector& Area : Finder.Areas)
		{
			bInArea |= FVector::DistSquared2D(Camera, FVector(Area.X, Area.Y, 0.0)) < FMath::Square(Area.Z);
		}

		// What is too far now, or out of its time or its area, goes (its pieces live out their lives).
		Finder.Now = 0;
		for (int32 S = W.Stands.Num() - 1; S >= 0; --S)
		{
			const FBSWorldStand& Stand = W.Stands[S];
			if (Stand.Finder != F)
			{
				continue;
			}
			const double Distance = FVector::Dist2D(Stand.Place, Camera);
			bool bGo = !bTime || (Finder.bAround && !bInArea) || (!Finder.bFollow && Distance > Finder.Far);
			if (Finder.Ahead > 0.f)
			{
				// The road's birds: gone once they flew or the rider is well past them.
				bGo |= Stand.Age > 90.f || (Stand.Age > 3.f && Distance > Finder.Ahead * 1.6f);
			}
			if (bGo)
			{
				W.Stands.RemoveAtSwap(S, EAllowShrinking::No);
				continue;
			}
			++Finder.Now;
		}
		if (!bTime || !bInArea)
		{
			Finder.Why = !bTime ? FString::Printf(TEXT("not at this hour (the sun %.0f degrees high)"), SunDegrees) : FString(TEXT("the camera is outside its areas"));
			continue;
		}
		Finder.Why.Reset();
		if (Finder.Now >= Finder.Most)
		{
			continue;
		}

		auto FarFromOthers = [&](const FVector& Place) -> bool
		{
			for (const FBSWorldStand& Stand : W.Stands)
			{
				if (Stand.Finder == F && FVector::DistSquared2D(Stand.Place, Place) < FMath::Square(Finder.Apart))
				{
					return false;
				}
			}
			return true;
		};
		auto Make = [&](const FVector& Place, float GroundZ, float Roam, int64 Key, const FString& Found)
		{
			FBSWorldStand& Stand = W.Stands.AddDefaulted_GetRef();
			Stand.Id = Finder.Id;
			Stand.RowId = Finder.RowId;
			Stand.Place = Stand.At = Stand.Rough = Place;
			Stand.bHasAt = Stand.bHasRough = true;
			Stand.Far = Finder.Far;
			Stand.bResolved = true;
			Stand.Finder = F;
			Stand.GroundZ = GroundZ;
			Stand.Roam = Roam;
			Stand.Key = Key;
			Stand.bLife = Stand.bLifeKnown = true;
			Stand.Found = Found;
			Stand.Light = (!Finder.bFollow && (IsInShade(Place) || IsInCrownShadow(Place))) ? ShadeLight : 1.f;
			++Finder.Now;
			++Finder.Made;
			++W.Counters.LifePlaces;
			Finder.LastMade = W.Now;
		};
		auto GroundAt = [&](double X, double Y, double& OutZ) -> bool
		{
			if (Move && Move->GroundUnder(X, Y, Camera.Z + 4000.0, 12000.0, OutZ))
			{
				return true;
			}
			FVector Ground;
			FVector Normal;
			if (FindGround(FVector(X, Y, Camera.Z), Ground, Normal))
			{
				OutZ = Ground.Z;
				return true;
			}
			return false;
		};
		auto IsWet = [&](const FVector& Place) -> bool
		{
			FBSWaterSample Sample;
			return Move && Move->WaterAt(Place, Sample) && Sample.SurfaceZ > Place.Z - 10.f;
		};

		if (Finder.Near.Num() > 0)
		{
			// The nearest pieces of its kinds of mesh (a tree, a flower patch, a reed bed) that have no place yet.
			// Those in front of the camera first (piece 9): what is behind it, no player sees; one behind counts as four times as far.
			struct FCandidate { double Score; double Distance; int32 Wanted; int32 Piece; };
			TArray<FCandidate> Candidates;
			const FVector Ahead = Sheet.GetCameraForward().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
			for (const int32 Wanted : Finder.Near)
			{
				const TArray<FBSPlacedPiece>& Pieces = W.MeshIndex.Pieces[Wanted];
				for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
				{
					const FVector To = Pieces[Piece].Transform.GetLocation() - Camera;
					const double Distance = To.SizeSquared2D();
					if (Distance < FMath::Square(Finder.Within))
					{
						const bool bInFront = FVector::DotProduct(To.GetSafeNormal2D(), Ahead) > 0.5;
						Candidates.Add({ bInFront ? Distance : Distance * 16.0, Distance, Wanted, Piece });
					}
				}
			}
			Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Score < B.Score; });
			for (const FCandidate& Candidate : Candidates)
			{
				if (Finder.Now >= Finder.Most)
				{
					break;
				}
				const int64 Key = (static_cast<int64>(Candidate.Wanted) << 32) | static_cast<int64>(Candidate.Piece);
				bool bTaken = false;
				for (const FBSWorldStand& Stand : W.Stands)
				{
					bTaken |= Stand.Finder == F && Stand.Key == Key;
				}
				const FBSPlacedPiece& Piece = W.MeshIndex.Pieces[Candidate.Wanted][Candidate.Piece];
				const FVector Foot = Piece.Transform.GetLocation();
				if (bTaken || !FarFromOthers(Foot))
				{
					continue;
				}
				const FVector Place = Foot + FVector(0.f, 0.f, Finder.bCrown ? Piece.Top * 0.72f : Finder.Up);
				Make(Place, static_cast<float>(Foot.Z), Finder.bCrown ? Piece.HalfWidth * 0.55f : 0.f, Key,
					FString::Printf(TEXT("%s, %.0f m from the camera"), *W.MeshIndex.MeshNames[Piece.Mesh].ToString(), FMath::Sqrt(Candidate.Distance) / 100.0));
			}
		}
		else if (Finder.Water >= 0.f)
		{
			// Still water near the camera: a few looks at points round it, in front of it first.
			if (!Move)
			{
				continue;
			}
			const FVector Forward = Sheet.GetCameraForward().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
			for (int32 Try = 0; Try < 6 && Finder.Now < Finder.Most; ++Try)
			{
				const float Angle = Random.FRandRange(-70.f, 70.f) + (Try >= 4 ? 180.f : 0.f);
				const FVector Way = Forward.RotateAngleAxis(Angle, FVector::UpVector);
				const FVector Point = Camera + Way * Random.FRandRange(FMath::Min(800.f, Finder.Within * 0.5f), Finder.Within);
				FBSWaterSample Sample;
				if (!Move->WaterAt(Point, Sample) || Sample.CurrentSpeed > Finder.Water || FMath::Abs(Sample.SurfaceZ - Camera.Z) > 4000.f)
				{
					continue;
				}
				const FVector Place(Point.X, Point.Y, Sample.SurfaceZ + Finder.Up);
				if (FarFromOthers(Place))
				{
					Make(Place, Sample.SurfaceZ, 0.f, 0, FString::Printf(TEXT("water %s, its current %.0f cm/s"), *Sample.Water.ToString(), Sample.CurrentSpeed));
				}
			}
		}
		else if (Finder.Ahead > 0.f)
		{
			// Birds on the road ahead of a rider, now and then: they sit until he comes near.
			const FVector Velocity = Player ? Player->GetVelocity() : FVector::ZeroVector;
			if (!Player || Velocity.Size2D() < 550.0 || W.Now - Finder.LastMade < Finder.Again)
			{
				continue;
			}
			const FVector Point = Player->GetActorLocation() + Velocity.GetSafeNormal2D() * Finder.Ahead;
			double Z = 0.0;
			if (GroundAt(Point.X, Point.Y, Z) && !IsWet(FVector(Point.X, Point.Y, Z)))
			{
				Make(FVector(Point.X, Point.Y, Z + Finder.Up), static_cast<float>(Z), 0.f, 0, TEXT("the ground ahead of the rider"));
			}
		}
		else if (Finder.bFollow)
		{
			Make(Camera + FVector(0.f, 0.f, Finder.Up), static_cast<float>(Camera.Z), 0.f, 0, TEXT("the sky over the camera"));
		}
		else if (Finder.bAround)
		{
			// Points of open ground round the camera (a meadow, a wood), not in water: in front of it, 12 to 55 degrees off its
			// line to either side, 4 m out at the least (piece 9: piece 6 put them all round it, half of them where no player
			// looks; straight ahead the hero stands in the way and hid 4 of 12 butterflies in the Barley Field).
			const FVector Ahead = Sheet.GetCameraForward().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
			for (int32 Try = 0; Try < 4 && Finder.Now < Finder.Most; ++Try)
			{
				const float Angle = Random.FRandRange(12.f, 55.f) * (Random.FRand() < 0.5f ? -1.f : 1.f);
				const FVector Point = Camera + Ahead.RotateAngleAxis(Angle, FVector::UpVector) * Random.FRandRange(FMath::Min(400.f, Finder.Within), Finder.Within);
				double Z = 0.0;
				if (!GroundAt(Point.X, Point.Y, Z))
				{
					continue;
				}
				const FVector Place(Point.X, Point.Y, Z + Finder.Up);
				if (!IsWet(FVector(Point.X, Point.Y, Z)) && FarFromOthers(Place))
				{
					Make(Place, static_cast<float>(Z), 0.f, 0, TEXT("open ground round the camera"));
				}
			}
		}
	}
}

bool UBSEffectsSubsystem::LifeAllowed(const FBSFxLayer& Layer)
{
	FBSWorldFx& W = WorldFx;
	if (!W.bLifeOn || W.Counters.LifeNow >= UBSEffectsSettings::Get()->MaxLifePieces)
	{
		++W.Counters.LifeRefused;
		return false;
	}
	if (Layer.Most > 0)
	{
		int32& Alive = W.LifeOfLayer.FindOrAdd(&Layer);
		if (Alive >= Layer.Most)
		{
			++W.Counters.LifeRefused;
			return false;
		}
		++Alive;
	}
	++W.Counters.LifeNow;
	++W.Counters.LifeMade;
	return true;
}

// ------------------------------------------------------------------------------------------------ a piece's own way

void UBSEffectsSubsystem::BeginLife(FBSWorldMote& Mote, const FBSFxLayer& Layer, const FVector& Way, const FBSWorldStand* From, int32 InBurst, const FVector& BurstWay, float BurstSide, float BurstHeight)
{
	auto InDisc = [this](float Radius)
	{
		const float Angle = Random.FRandRange(0.f, UE_TWO_PI);
		const float Reach = Radius * FMath::Sqrt(Random.FRand());
		return FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, 0.f);
	};
	auto Between = [this](const FVector2f& Range) { return Random.FRandRange(Range.X, FMath::Max(Range.X, Range.Y)); };
	Mote.bLife = true;
	Mote.Seed = Random.FRand();
	Mote.Home = From ? From->Place : Mote.Place;
	Mote.Far = From ? From->Far : 0.f;
	Mote.Velocity = FVector::ZeroVector;
	Mote.Drift = FVector::ZeroVector;
	Mote.BeatRate = Between(Layer.Flap);
	Mote.Beat = Random.FRandRange(0.f, UE_TWO_PI);
	Mote.Next = Random.FRandRange(0.f, 1.f);
	Mote.Scale = Random.FRandRange(0.85f, 1.15f);
	Mote.Fade = 1.f;
	Mote.State = 0;
	Mote.bGlide = false;
	Mote.Yaw = Random.FRandRange(-UE_PI, UE_PI);
	if (Layer.Tints.Num() > 0)
	{
		Mote.Tint = Layer.Tints[Random.RandRange(0, Layer.Tints.Num() - 1)];
	}
	const float Roam = Between(Layer.Roam);
	const float Height = Between(Layer.Height);
	switch (Layer.Fly)
	{
	case EBSFxFly::Flutter:
	case EBSFxFly::Hover:
	case EBSFxFly::Dart:
		Mote.Place = Mote.Home + InDisc(Roam * 0.7f) + FVector(0.f, 0.f, Height);
		Mote.Goal = Mote.Place;
		break;
	case EBSFxFly::Circle:
		// Goal holds its circle: the radius, the height over its home, the way round.
		Mote.Arc = Random.FRandRange(0.f, UE_TWO_PI);
		Mote.Goal = FVector(Roam, Height, Random.FRand() < 0.5f ? 1.f : -1.f);
		Mote.Place = Mote.Home + FVector(FMath::Cos(Mote.Arc) * Roam, FMath::Sin(Mote.Arc) * Roam, Height);
		Mote.bGlide = Random.FRand() < 0.6f;
		break;
	case EBSFxFly::Cross:
	{
		// A loose wedge: the first leads, the others behind it on either side; all of them one way, one speed.
		const int32 Rank = (InBurst + 1) / 2;
		const float Side = (InBurst % 2 == 0) ? 1.f : -1.f;
		const FVector Right(-BurstWay.Y, BurstWay.X, 0.f);
		const FVector Lead = Mote.Home - BurstWay * Layer.Roam.Y + Right * BurstSide + FVector(0.f, 0.f, BurstHeight);
		Mote.Place = Lead - BurstWay * (Rank * 240.f + Random.FRandRange(-60.f, 60.f)) + Right * (Side * Rank * 200.f + Random.FRandRange(-50.f, 50.f))
			+ FVector(0.f, 0.f, Random.FRandRange(-80.f, 80.f));
		const float Speed = 0.5f * (Layer.Speed.X + Layer.Speed.Y) * Random.FRandRange(0.98f, 1.02f);
		Mote.Velocity = BurstWay * Speed;
		Mote.Life = (2.f * Layer.Roam.Y + Rank * 240.f) / FMath::Max(Speed, 1.f);
		Mote.Yaw = FacingOf(BurstWay, 0.f);
		Mote.bGlide = Random.FRand() < 0.4f;
		break;
	}
	case EBSFxFly::Flush:
	case EBSFxFly::Walk:
	{
		// On the ground (or a ridge) about its home, at its home's own height.
		Mote.Place = Mote.Home + InDisc(Roam) + FVector(0.f, 0.f, Height);
		Mote.Goal = Mote.Place;
		Mote.Next = Random.FRandRange(0.2f, 1.5f);
		Mote.Arc = Random.FRandRange(0.f, 0.2f);
		// No beats while it sits: Beat 0 is a peck.
		Mote.BeatRate = 0.f;
		Mote.Beat = 1.f;
		break;
	}
	case EBSFxFly::Drift:
	{
		// It leaves the crown within its width and comes down on the ground under it.
		const float Width = (From && From->Roam > 0.f) ? From->Roam : Layer.Radius;
		Mote.Place = Mote.Home + InDisc(Width) + FVector(0.f, 0.f, Random.FRandRange(-0.3f, 0.3f) * Width);
		Mote.Goal = FVector(Mote.Place.X, Mote.Place.Y, From ? From->GroundZ : Mote.Home.Z - 600.f);
		Mote.Velocity = FVector(0.f, 0.f, -Random.FRandRange(Layer.Speed.X, Layer.Speed.Y) * 0.3f);
		Mote.Arc = Random.FRandRange(0.f, UE_TWO_PI);
		break;
	}
	default:
		break;
	}
}

void UBSEffectsSubsystem::StepLife(FBSWorldMote& Mote, const FBSFxLayer& Layer, float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	const float Speed = FMath::Lerp(Layer.Speed.X, Layer.Speed.Y, Mote.Seed);
	auto Between = [this](const FVector2f& Range) { return Random.FRandRange(Range.X, FMath::Max(Range.X, Range.Y)); };
	auto InDisc = [this](float Radius)
	{
		const float Angle = Random.FRandRange(0.f, UE_TWO_PI);
		const float Reach = Radius * FMath::Sqrt(Random.FRand());
		return FVector(FMath::Cos(Angle) * Reach, FMath::Sin(Angle) * Reach, 0.f);
	};
	auto Steer = [&Mote, DeltaTime](const FVector& Wanted, float Rate) { Mote.Velocity += (Wanted - Mote.Velocity) * FMath::Min(Rate * DeltaTime, 1.f); };
	auto Face = [&Mote, DeltaTime](float Rate)
	{
		if (Mote.Velocity.SizeSquared2D() > 4.0)
		{
			const float Want = FacingOf(Mote.Velocity, Mote.Yaw);
			Mote.Yaw += FMath::FindDeltaAngleRadians(Mote.Yaw, Want) * FMath::Min(Rate * DeltaTime, 1.f);
		}
	};
	Mote.Next -= DeltaTime;
	if (!Mote.bGlide)
	{
		Mote.Beat += Mote.BeatRate * UE_TWO_PI * DeltaTime;
	}

	switch (Layer.Fly)
	{
	case EBSFxFly::Flutter:
	{
		// From flower to flower: a new one every second or two, a zigzag and a bob on the way, now and then a glide.
		if (Mote.Next <= 0.f || FVector::DistSquared(Mote.Place, Mote.Goal) < 100.0)
		{
			if (!Mote.bGlide && Random.FRand() < 0.2f)
			{
				Mote.bGlide = true;
				Mote.Next = Random.FRandRange(0.25f, 0.6f);
			}
			else
			{
				Mote.bGlide = false;
				Mote.Next = Random.FRandRange(0.8f, 2.4f);
				Mote.Goal = Mote.Home + InDisc(Between(Layer.Roam)) + FVector(0.f, 0.f, Between(Layer.Height));
			}
		}
		FVector Wanted = (Mote.Goal - Mote.Place).GetSafeNormal() * Speed;
		const FVector Side = FVector(-Wanted.Y, Wanted.X, 0.f).GetSafeNormal();
		Wanted += Side * (Speed * 0.7f * FMath::Sin(Mote.Age * 3.3f + Mote.Seed * 20.f));
		Wanted.Z += Layer.Sway * FMath::Sin(Mote.Beat) - (Mote.bGlide ? Speed * 0.15f : 0.f);
		Steer(Wanted, 5.f);
		Face(7.f);
		break;
	}
	case EBSFxFly::Hover:
	{
		if (Mote.Next <= 0.f)
		{
			Mote.Next = Random.FRandRange(1.5f, 4.f);
			Mote.Goal = Mote.Home + InDisc(Between(Layer.Roam)) + FVector(0.f, 0.f, Between(Layer.Height));
		}
		const FVector To = Mote.Goal - Mote.Place;
		Steer(To.GetSafeNormal() * Speed * FMath::Min(static_cast<float>(To.Size()) / 60.f, 1.f), 1.2f);
		break;
	}
	case EBSFxFly::Dart:
	{
		if (Mote.State == 0)
		{
			// It stands in the air, trembling; then it darts.
			Mote.Velocity *= FMath::Exp(-9.f * DeltaTime);
			Mote.Velocity.Z += FMath::Sin(Mote.Age * 11.f + Mote.Seed * 30.f) * 40.f * DeltaTime;
			if (Mote.Next <= 0.f)
			{
				Mote.Goal = Mote.Home + InDisc(Between(Layer.Roam)) + FVector(0.f, 0.f, Between(Layer.Height));
				Mote.State = 1;
				Mote.Next = 0.7f;
			}
		}
		else
		{
			const FVector To = Mote.Goal - Mote.Place;
			if (To.SizeSquared() < 144.0 || Mote.Next <= 0.f)
			{
				Mote.State = 0;
				Mote.Next = Random.FRandRange(0.5f, 1.8f);
			}
			else
			{
				Steer(To.GetSafeNormal() * Speed, 14.f);
				Face(16.f);
			}
		}
		break;
	}
	case EBSFxFly::Circle:
	{
		// Round its home on a circle of its own, rising and falling a little; beats a while, glides a while.
		const float Radius = FMath::Max(static_cast<float>(Mote.Goal.X), 100.f);
		Mote.Arc += static_cast<float>(Mote.Goal.Z) * Speed / Radius * DeltaTime;
		const FVector Was = Mote.Place;
		Mote.Place = Mote.Home + FVector(FMath::Cos(Mote.Arc) * Radius, FMath::Sin(Mote.Arc) * Radius, Mote.Goal.Y + 150.f * FMath::Sin(Mote.Age * 0.3f + Mote.Seed * 6.f));
		Mote.Velocity = (Mote.Place - Was) / FMath::Max(DeltaTime, 1.e-4f);
		Mote.Yaw = FacingOf(Mote.Velocity, Mote.Yaw);
		if (Mote.Next <= 0.f)
		{
			Mote.bGlide = !Mote.bGlide;
			Mote.Next = Mote.bGlide ? Random.FRandRange(2.5f, 6.f) : Random.FRandRange(1.f, 2.2f);
		}
		return;
	}
	case EBSFxFly::Cross:
		Mote.Velocity.Z = 35.f * FMath::Sin(Mote.Age * 0.8f + Mote.Seed * 5.f);
		if (Mote.Next <= 0.f)
		{
			Mote.bGlide = !Mote.bGlide;
			Mote.Next = Mote.bGlide ? Random.FRandRange(1.f, 2.5f) : Random.FRandRange(0.8f, 1.8f);
		}
		break;
	case EBSFxFly::Flush:
	case EBSFxFly::Walk:
	{
		if (Mote.State == 0)
		{
			// Sitting or walking: a look round for whoever comes near five times a second.
			Mote.Arc -= DeltaTime;
			if (Mote.Arc <= 0.f && Layer.Flee > 0.f)
			{
				Mote.Arc = 0.2f;
				for (const FBSWorldBody& Body : W.Bodies)
				{
					const ABSHeroCharacter* Hero = Body.Hero.Get();
					if (!Hero)
					{
						continue;
					}
					const FVector Him = Hero->GetActorLocation();
					if (FVector::DistSquared2D(Him, Mote.Place) < FMath::Square(Layer.Flee) && FMath::Abs(Him.Z - Mote.Place.Z) < 400.0)
					{
						FVector Away = (Mote.Place - Him).GetSafeNormal2D();
						if (Away.IsNearlyZero())
						{
							Away = FVector::ForwardVector.RotateAngleAxis(Random.FRandRange(0.f, 360.f), FVector::UpVector);
						}
						Away = Away.RotateAngleAxis(Random.FRandRange(-40.f, 40.f), FVector::UpVector);
						Mote.State = 1;
						Mote.Goal = Him;
						Mote.Velocity = (Away * 0.75f + FVector(0.f, 0.f, 0.66f)).GetSafeNormal() * Layer.Speed.Y * Random.FRandRange(0.85f, 1.1f);
						Mote.BeatRate = FMath::Max(Layer.Flap.Y, 1.f) * Random.FRandRange(1.05f, 1.3f);
						Mote.bGlide = false;
						Mote.Next = Random.FRandRange(0.9f, 1.6f);
						Mote.Yaw = FacingOf(Away, Mote.Yaw);
						if (Layer.Fly == EBSFxFly::Flush)
						{
							Mote.Life = FMath::Min(Mote.Life, Mote.Age + Random.FRandRange(5.f, 7.f));
						}
						++W.Counters.LifeFled;
						break;
					}
				}
			}
			if (Mote.State == 0)
			{
				if (Mote.Next <= 0.f)
				{
					const float Pick = Random.FRand();
					if (Layer.Fly == EBSFxFly::Walk && Pick < 0.5f)
					{
						// A few steps, about the way it faces, kept in its yard.
						FVector Step = FVector(FMath::Cos(Mote.Yaw), FMath::Sin(Mote.Yaw), 0.f).RotateAngleAxis(Random.FRandRange(-60.f, 60.f), FVector::UpVector) * Random.FRandRange(40.f, 120.f);
						if (FVector::DistSquared2D(Mote.Place + Step, Mote.Home) > FMath::Square(Layer.Roam.Y))
						{
							Step = (Mote.Home - Mote.Place).GetSafeNormal2D() * 80.f;
						}
						Mote.Goal = Mote.Place + Step;
						Mote.Next = Random.FRandRange(1.f, 2.4f);
						Mote.Beat = 1.f;
					}
					else if (Pick < 0.8f)
					{
						// A peck (a pigeon) or a look round (a bird on the road).
						Mote.Goal = Mote.Place;
						Mote.Next = Random.FRandRange(0.5f, 1.4f);
						Mote.Beat = 0.f;
					}
					else
					{
						Mote.Yaw += Random.FRandRange(-1.6f, 1.6f);
						Mote.Goal = Mote.Place;
						Mote.Beat = 1.f;
						Mote.Next = Random.FRandRange(0.4f, 1.2f);
					}
				}
				const FVector To(Mote.Goal.X - Mote.Place.X, Mote.Goal.Y - Mote.Place.Y, 0.f);
				if (To.SizeSquared() > 16.0)
				{
					Mote.Velocity = To.GetSafeNormal() * Layer.Speed.X;
					Mote.Yaw = FacingOf(To, Mote.Yaw);
				}
				else
				{
					Mote.Velocity = FVector::ZeroVector;
				}
			}
		}
		else if (Mote.State == 1)
		{
			// Up and away, beating hard; then a pigeon turns and comes down elsewhere in its yard, a road's bird goes on.
			Mote.Velocity.Z += 120.f * DeltaTime;
			Face(4.f);
			if (Mote.Next <= 0.f)
			{
				if (Layer.Fly == EBSFxFly::Walk)
				{
					Mote.State = 2;
					Mote.Next = 9.f;
					Mote.BeatRate = Between(Layer.Flap);
					FVector Land = Mote.Home + InDisc(Layer.Roam.Y);
					if (FVector::DistSquared2D(Land, Mote.Goal) < FMath::Square(Layer.Flee))
					{
						Land = Mote.Home + (Mote.Home - Mote.Goal).GetSafeNormal2D() * Layer.Roam.Y * 0.8f;
					}
					Mote.Goal = FVector(Land.X, Land.Y, Mote.Home.Z + Layer.Height.X);
				}
				else
				{
					Mote.bGlide = !Mote.bGlide;
					Mote.Next = Mote.bGlide ? Random.FRandRange(0.5f, 1.1f) : Random.FRandRange(0.6f, 1.2f);
				}
			}
		}
		else
		{
			// Coming down on its new spot: slower as it nears, the wings held out for the last of it.
			const FVector To = Mote.Goal - Mote.Place;
			const float Distance = static_cast<float>(To.Size());
			if (Distance < 25.f || Mote.Next <= 0.f)
			{
				Mote.State = 0;
				Mote.Place = Mote.Goal;
				Mote.Velocity = FVector::ZeroVector;
				Mote.Next = Random.FRandRange(0.5f, 1.5f);
				Mote.bGlide = false;
				Mote.Arc = 0.5f;
				Mote.BeatRate = 0.f;
				Mote.Beat = 1.f;
			}
			else
			{
				Steer(To / FMath::Max(Distance, 1.f) * FMath::Clamp(Distance * 1.3f, 110.f, Speed), 3.f);
				Mote.bGlide = Distance < 320.f;
				Face(5.f);
			}
		}
		break;
	}
	case EBSFxFly::Drift:
	{
		// It falls slowly, swings across its way and tumbles; on the ground it lies a moment and fades.
		if (Mote.Place.Z <= Mote.Goal.Z + 2.0)
		{
			Mote.Place.Z = Mote.Goal.Z + 2.0;
			Mote.Velocity = FVector::ZeroVector;
			Mote.BeatRate = 0.f;
			Mote.Life = FMath::Min(Mote.Life, Mote.Age + 0.9f);
			return;
		}
		Mote.Velocity.Z += (-Speed - Mote.Velocity.Z) * FMath::Min(2.f * DeltaTime, 1.f);
		const float Swing = Layer.Sway * FMath::Sin(Mote.Age * (1.5f + Mote.Seed) + Mote.Seed * 6.f);
		Mote.Velocity.X = FMath::Cos(Mote.Arc) * Swing;
		Mote.Velocity.Y = FMath::Sin(Mote.Arc) * Swing;
		break;
	}
	default:
		break;
	}
	Mote.Place += Mote.Velocity * DeltaTime;
}

// ------------------------------------------------------------------------------------------------ drawing

bool UBSEffectsSubsystem::DrawLife(const FBSWorldMote& Mote, const FBSFxLayer& Layer, FBSFxStyle& Style, float& Size)
{
	FBSWorldCounters& C = WorldFx.Counters;
	const FBSLifeDebug& Debug = WorldFx.LifeDebug;
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	if (Layer.Kind == EBSFxKind::Ground)
	{
		// What lies on water (a fish's ring) is drawn by the pool, on the effects' sheet: big, slow and see-through.
		return false;
	}
	// Small life's own sheet: its material writes depth, so the engine's TSR keeps a moving piece of a few pixels.
	FBSEffectsSheet& Out = LifeOut();
	const bool bOwnSheet = &Out == &LifeSheet;
	const int32 Before = Out.GetQuadsThisFrame();
	// -2: nothing to note; -1: drawn, not a body; else the angle its wings were seen at.
	float Noted = -2.f;
	ON_SCOPE_EXIT
	{
		C.LifeQuads += Out.GetQuadsThisFrame() - Before;
		if (Noted > -1.5f)
		{
			NoteLifeDrawn(Mote, Before, Out.GetQuadsThisFrame() - Before, Style.Alpha, Size, Noted, bOwnSheet);
		}
	};
	const float Distance = static_cast<float>(FVector::Dist(Mote.Place, CameraPlace));
	const float LeastScale = Debug.LeastScale >= 0.f ? Debug.LeastScale : Settings->LifeLeastPixelsScale;
	if (Layer.LeastPixels > 0.f && LeastScale > 0.f && WorldFx.Focal > 1.f)
	{
		// Never less than its least on the screen: from farther off it is drawn bigger than it is. A butterfly of 7 cm is 9 px
		// at 10 m, 3 px at 30 m; flat on the screen and under a pixel or two, the screen does not draw it at all.
		Size = FMath::Max(Size, Layer.LeastPixels * LeastScale * Distance / WorldFx.Focal);
	}
	if (C.LifeQuads >= Settings->MaxLifeQuads)
	{
		Noted = -1.f;
		return true;
	}
	if (Mote.Far > 0.f && !Debug.bMarker)
	{
		// Its far limit: nothing beyond, and it fades out over the last sixth.
		Style.Alpha *= FMath::Clamp((Mote.Far - Distance) / (Mote.Far * 0.16f), 0.f, 1.f);
	}
	if (Layer.Blink.Y > 0.f && !Debug.bMarker)
	{
		// A firefly glows for a share of each blink, up and down.
		const float Phase = FMath::Frac(Mote.Age * Layer.Blink.Y + Mote.Seed);
		const float On = FMath::Max(Layer.Blink.X, 0.05f);
		const float Glow = Phase < On ? FMath::Sin(UE_PI * Phase / On) : 0.f;
		Style.Alpha *= Glow;
	}
	if (Style.Alpha <= 0.003f)
	{
		Noted = -1.f;
		return true;
	}
	if (LifeLook == 1)
	{
		// Masked: a piece is there or not, so its fade (in, out, at its far limit, a firefly's blink) is drawn as its size,
		// and what is only light (a firefly, a mote: Solid under 1) is drawn as a solid bright dot (its glow blooms).
		Size *= FMath::Clamp(Style.Alpha, 0.f, 1.f);
		Style.Alpha = 1.f;
		Style.Solid = FMath::Max(Style.Solid, 1.f);
		if (Size <= 0.1f)
		{
			Noted = -1.f;
			return true;
		}
	}
	const FVector Place = Mote.Place;
	const FVector CameraRight = Out.GetCameraRight();

	if (!Layer.Sit.IsNone() && Mote.State == 0)
	{
		// Sitting or walking: an upright card seen from the side, its head the way it faces as the camera sees it; it bobs
		// as it walks and tips forward to peck.
		FBSFxCell Cell;
		Atlas.FindCell(Layer.Sit, Cell);
		FVector Right = CameraRight;
		Right.Z = 0.0;
		if (!Right.Normalize())
		{
			Right = FVector::RightVector;
		}
		const FVector Facing(FMath::Cos(Mote.Yaw), FMath::Sin(Mote.Yaw), 0.f);
		const bool bHeadRight = FVector::DotProduct(Facing, Right) >= 0.0;
		const bool bWalking = Mote.Velocity.SizeSquared2D() > 4.0;
		const bool bPecking = !bWalking && Mote.Beat == 0.f && Layer.Fly == EBSFxFly::Walk && FMath::Frac(Mote.Age * 1.7f + Mote.Seed) < 0.35f;
		const float Half = Size * 0.5f;
		const float Bob = bWalking ? FMath::Abs(FMath::Sin(Mote.Age * 11.f)) * Size * 0.05f : 0.f;
		const float Tip = bPecking ? 0.35f : 0.f;
		const FVector Side = Right * Half;
		const FVector Up = FVector(0.0, 0.0, Half).RotateAngleAxis(FMath::RadiansToDegrees(Tip) * (bHeadRight ? 1.f : -1.f), FVector::CrossProduct(Right, FVector::UpVector));
		const FVector Middle = Place + FVector(0.0, 0.0, Half + Bob);
		const FVector Corners[4] = { Middle - Side + Up, Middle + Side + Up, Middle + Side - Up, Middle - Side - Up };
		const FVector2f Flat[4] = { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f) };
		const FVector2f Mirror[4] = { FVector2f(1.f, 0.f), FVector2f(0.f, 0.f), FVector2f(0.f, 1.f), FVector2f(1.f, 1.f) };
		const float Alpha[4] = { 1.f, 1.f, 1.f, 1.f };
		Out.AddQuadFree(Corners, bHeadRight ? Flat : Mirror, Alpha, Cell, Style);
		Noted = -1.f;
		return true;
	}

	const FBSFxBody* Body = Layer.Body.IsNone() ? nullptr : WorldFx.LifeBodies.Find(Layer.Body);
	if (!Body || Body->Quads.Num() == 0)
	{
		// A petal or a leaf tumbles: the camera sees it narrow and widen (never to a line: a third of it at the least).
		// A firefly or a mote is a sprite that faces the camera.
		const float Turn = Layer.Fly == EBSFxFly::Drift ? 0.35f + 0.65f * FMath::Abs(FMath::Cos(Mote.Beat)) : 1.f;
		Out.AddBillboard(Place, Size * 0.5f * Turn, Size * 0.5f * Layer.Aspect, Mote.Roll, Mote.Cell, Style);
		Noted = -1.f;
		return true;
	}

	// The body's turn: the way it faces, its climb, its bank on a circle.
	const float Speed = static_cast<float>(Mote.Velocity.Size());
	const float Climb = Speed > 1.f ? FMath::Asin(FMath::Clamp(static_cast<float>(Mote.Velocity.Z) / Speed, -1.f, 1.f)) * 0.6f : 0.f;
	const float Bank = Layer.Fly == EBSFxFly::Circle ? -static_cast<float>(Mote.Goal.Z) * FMath::DegreesToRadians(22.f) : 0.f;
	FQuat Turn(FRotator(FMath::RadiansToDegrees(Climb), FMath::RadiansToDegrees(Mote.Yaw), FMath::RadiansToDegrees(Bank)));
	{
		// Its wings' plane seen at least so steeply: a body the camera sees edge on (a butterfly at the eye's height, a bird
		// flying away) is tipped towards the camera about the line across the view, its top or its belly to it, whichever is nearer.
		const float TiltDegrees = FMath::Clamp(Debug.TiltDegrees >= 0.f ? Debug.TiltDegrees : Settings->LifeLeastViewDegrees, 0.f, 80.f);
		const FVector ToCamera = (CameraPlace - Place).GetSafeNormal();
		const FVector Up = Turn.GetUpVector();
		const float Facing = static_cast<float>(FVector::DotProduct(Up, ToCamera));
		const float Least = FMath::Sin(FMath::DegreesToRadians(TiltDegrees));
		float Seen = FMath::Abs(Facing);
		if (Seen < Least && !ToCamera.IsNearlyZero())
		{
			const FVector Axis = FVector::CrossProduct(Up, ToCamera * (Facing >= 0.f ? 1.f : -1.f)).GetSafeNormal();
			if (!Axis.IsNearlyZero())
			{
				Turn = FQuat(Axis, FMath::Asin(Least) - FMath::Asin(Seen)) * Turn;
				Seen = Least;
			}
		}
		Noted = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Seen, 0.f, 1.f)));
	}
	const float Scale = Size / Body->Length;
	// Beats faster than the frames can show are drawn slower: a wing that seems to stand is worse than a slow one.
	const float Beat = Mote.BeatRate > MostBeatsSeen ? Mote.Beat * MostBeatsSeen / Mote.BeatRate : Mote.Beat;
	const float Swing = FMath::Sin(Beat);

	// Each part turns about its hinge (and rides on its parent): at most eight parts.
	constexpr int32 MaxParts = 8;
	FQuat4f Turns[MaxParts];
	FVector3f Moves[MaxParts];
	const int32 NumParts = FMath::Min(Body->Parts.Num(), MaxParts);
	for (int32 Index = 0; Index < NumParts; ++Index)
	{
		const FBSFxBodyPart& Part = Body->Parts[Index];
		const float Degrees = Mote.bGlide ? Part.Glide : Part.Rest + Part.Share * Layer.FlapDegrees * Swing;
		const FQuat4f Own = Part.Axis.IsNearlyZero() ? FQuat4f::Identity : FQuat4f(Part.Axis, FMath::DegreesToRadians(Degrees));
		// p' = Own * (p - pivot) + pivot, then the parent's.
		FQuat4f Q = Own;
		FVector3f T = Part.Pivot - Own.RotateVector(Part.Pivot);
		if (Part.Parent >= 0 && Part.Parent < Index)
		{
			T = Turns[Part.Parent].RotateVector(T) + Moves[Part.Parent];
			Q = Turns[Part.Parent] * Q;
		}
		Turns[Index] = Q;
		Moves[Index] = T;
	}
	const float Alpha[4] = { 1.f, 1.f, 1.f, 1.f };
	for (const FBSFxBodyQuad& Quad : Body->Quads)
	{
		const int32 Part = FMath::Clamp(Quad.Part, 0, FMath::Max(NumParts - 1, 0));
		FVector Corners[4];
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector3f Local = NumParts > 0 ? Turns[Part].RotateVector(Quad.Corners[Corner]) + Moves[Part] : Quad.Corners[Corner];
			Corners[Corner] = Place + Turn.RotateVector(FVector(Local) * Scale);
		}
		Out.AddQuadFree(Corners, Quad.UV, Alpha, Quad.Cell, Style);
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ shade under a crown

bool UBSEffectsSubsystem::IsInCrownShadow(const FVector& Place) const
{
	const FBSWorldMeshIndex& Index = WorldFx.MeshIndex;
	const int32 Trees = Index.Wanted.IndexOfByKey(TEXT("SM_Tree_"));
	if (Trees == INDEX_NONE || !Index.Pieces.IsValidIndex(Trees))
	{
		return false;
	}
	// The line from the place towards the sun (straight up without a sun) against each crown as a ball: its middle at six
	// tenths of the tree's height, nine tenths of its half width round. A low sun throws a crown's shadow far: piece 6's
	// Lantern Wood stood in the shadow of trees 26 m off, and the sun's line alone (leaves have no collision) found none.
	const FVector ToSun = WorldFx.SunWay.IsZero() ? FVector::UpVector : -WorldFx.SunWay.GetSafeNormal();
	const double Rise = FMath::Max(ToSun.Z, 0.2);
	for (const FBSPlacedPiece& Tree : Index.Pieces[Trees])
	{
		const FVector Crown = Tree.Transform.GetLocation() + FVector(0.0, 0.0, Tree.Top * 0.6);
		const double Radius = Tree.HalfWidth * 0.9;
		const FVector To = Crown - Place;
		// A crown farther off than its height's shadow reaches casts none here.
		if (To.Z <= 0.0 || To.SizeSquared2D() > FMath::Square(To.Z / Rise + Radius))
		{
			continue;
		}
		const double Along = FVector::DotProduct(To, ToSun);
		if (Along > 0.0 && (To - ToSun * Along).SizeSquared() < Radius * Radius)
		{
			return true;
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------ for tests

void UBSEffectsSubsystem::NoteLifeDrawn(const FBSWorldMote& Mote, int32 FirstQuad, int32 NumQuads, float Alpha, float Size, float ViewDegrees, bool bLifeSheet)
{
	TArray<FBSLifeDrawn>& Drawn = WorldFx.LifeDrawn;
	if (Drawn.Num() >= 400 || !Mote.Layer)
	{
		return;
	}
	const FBSFxLayer& Layer = *Mote.Layer;
	FBSLifeDrawn& Each = Drawn.AddDefaulted_GetRef();
	Each.Layer = Mote.Layer;
	Each.Kind = (!Layer.Sit.IsNone() && Mote.State == 0) ? Layer.Sit : !Layer.Body.IsNone() ? Layer.Body : Layer.Cell;
	Each.Place = Mote.Place;
	Each.FirstQuad = FirstQuad;
	Each.NumQuads = NumQuads;
	Each.Alpha = Alpha;
	Each.Size = Size;
	Each.ViewDegrees = ViewDegrees;
	Each.State = Mote.State;
	Each.bLifeSheet = bLifeSheet;
}

FString UBSEffectsSubsystem::ProbeLife(const FString& Label, int32 Count) const
{
	const FBSWorldFx& W = WorldFx;
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Controller)
	{
		return FString::Printf(TEXT("%s head: no player"), *Label);
	}
	const IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	const IConsoleVariable* Percentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const FBSLifeDebug& D = W.LifeDebug;
	FString Out = FString::Printf(TEXT("%s head: view %dx%d, focal %.0f px, camera %s looking %s, aa %d, screen percentage %.0f, pieces drawn %d; look %d; debug: marker %d, freeze %d, onelevel %d, size x%.2f, least %.2f, tilt %.0f"),
		*Label, W.ViewSize.X, W.ViewSize.Y, W.Focal, *CameraPlace.ToCompactString(), *Sheet.GetCameraForward().ToCompactString(), Method ? Method->GetInt() : -1,
		Percentage ? Percentage->GetFloat() : -1.f, W.LifeDrawn.Num(), LifeLook, D.bMarker ? 1 : 0, D.bFreeze ? 1 : 0, D.bOneLevel ? 1 : 0, D.SizeScale,
		D.LeastScale >= 0.f ? D.LeastScale : UBSEffectsSettings::Get()->LifeLeastPixelsScale, D.TiltDegrees >= 0.f ? D.TiltDegrees : UBSEffectsSettings::Get()->LifeLeastViewDegrees);
	// What each sheet's draw is given (piece 9: piece 7 found its own sheet drawing nothing and could not say why).
	Out += FString::Printf(TEXT("\n%s sheet effects: %s\n%s sheet life: %s"), *Label, *Sheet.Describe(), *Label, *LifeSheet.Describe());

	// The rows by their layers, to name each piece by its row.
	TMap<const FBSFxLayer*, FName> RowOf;
	for (const TPair<FName, FBSFxRow>& Pair : Data.Rows)
	{
		for (int32 Moment = 0; Moment < static_cast<int32>(EBSFxMoment::Count); ++Moment)
		{
			for (const FBSFxLayer& Layer : Pair.Value.Parts[Moment].Layers)
			{
				if (Layer.Fly != EBSFxFly::None)
				{
					RowOf.Add(&Layer, Pair.Key);
				}
			}
		}
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSLifeProbe), true);
	Params.AddIgnoredActor(Controller->GetPawn());
	int32 Shown = 0;
	for (const FBSLifeDrawn& Each : W.LifeDrawn)
	{
		if (Shown >= Count)
		{
			break;
		}
		++Shown;
		FVector2D Middle(-1.0, -1.0);
		// In front of the camera and inside the picture (piece 9: the projection alone said yes for x -389 and 2049).
		const bool bOnScreen = Controller->ProjectWorldLocationToScreen(Each.Place, Middle, false)
			&& Middle.X >= 0.0 && Middle.Y >= 0.0 && Middle.X < W.ViewSize.X && Middle.Y < W.ViewSize.Y;
		FBox2D Box(ForceInit);
		double Area = 0.0;
		bool bBehind = false;
		for (int32 Quad = Each.FirstQuad; Quad < Each.FirstQuad + Each.NumQuads; ++Quad)
		{
			FVector Corners[4];
			if (!(Each.bLifeSheet ? LifeSheet : Sheet).GetQuadCorners(Quad, Corners))
			{
				continue;
			}
			FVector2D Screen[4];
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				bBehind |= !Controller->ProjectWorldLocationToScreen(Corners[Corner], Screen[Corner], false);
				Box += Screen[Corner];
			}
			// The quad's area on the screen (the shoelace), whatever share of it the shape fills.
			double Twice = 0.0;
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				const FVector2D& A = Screen[Corner];
				const FVector2D& B = Screen[(Corner + 1) % 4];
				Twice += A.X * B.Y - B.X * A.Y;
			}
			Area += FMath::Abs(Twice) * 0.5;
		}
		const float Away = static_cast<float>(FVector::Dist(Each.Place, CameraPlace));
		FString Hidden = TEXT("no");
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, CameraPlace, Each.Place, ECC_Visibility, Params) && Hit.Distance < Away - 15.f)
		{
			Hidden = FString::Printf(TEXT("by_%s_at_%.1fm"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("something"), Hit.Distance / 100.f);
		}
		const FName* Row = RowOf.Find(Each.Layer);
		Out += FString::Printf(TEXT("\n%s piece %d: row=%s kind=%s x=%.1f y=%.1f box=%.1f,%.1f,%.1f,%.1f w=%.1f h=%.1f area=%.1f quads=%d alpha=%.2f size=%.1f px=%.1f dist=%.1f view=%.0f state=%d onscreen=%d hidden=%s"),
			*Label, Shown, Row ? *Row->ToString() : TEXT("?"), *Each.Kind.ToString(), Middle.X, Middle.Y,
			Box.bIsValid ? Box.Min.X : -1.0, Box.bIsValid ? Box.Min.Y : -1.0, Box.bIsValid ? Box.Max.X : -1.0, Box.bIsValid ? Box.Max.Y : -1.0,
			Box.bIsValid ? Box.Max.X - Box.Min.X : 0.0, Box.bIsValid ? Box.Max.Y - Box.Min.Y : 0.0, Area, Each.NumQuads, Each.Alpha, Each.Size,
			W.Focal > 0.f ? Each.Size * W.Focal / FMath::Max(Away, 1.f) : -1.f, Away / 100.f, Each.ViewDegrees, Each.State, (bOnScreen && !bBehind) ? 1 : 0, *Hidden);
	}
	return Out;
}

FString UBSEffectsSubsystem::SetLifeDebug(const FString& What, float Value)
{
	FBSLifeDebug& D = WorldFx.LifeDebug;
	const bool bOn = Value > 0.5f;
	if (What == TEXT("marker"))
	{
		D.bMarker = bOn;
	}
	else if (What == TEXT("freeze"))
	{
		D.bFreeze = bOn;
	}
	else if (What == TEXT("onelevel") || What == TEXT("reset"))
	{
		if (What == TEXT("reset"))
		{
			D = FBSLifeDebug();
		}
		else if (bOn && !OneLevelTexture)
		{
			OneLevelTexture = Atlas.MakeOneLevelTexture();
		}
		D.bOneLevel = What == TEXT("onelevel") && bOn && OneLevelTexture != nullptr;
		Sheet.SetAtlasTexture(D.bOneLevel ? OneLevelTexture.Get() : AtlasTexture.Get());
		LifeSheet.SetAtlasTexture(D.bOneLevel ? OneLevelTexture.Get() : AtlasTexture.Get());
	}
	else if (What == TEXT("look"))
	{
		return SetLifeLook(FMath::RoundToInt(Value));
	}
	else if (What == TEXT("size"))
	{
		D.SizeScale = FMath::Clamp(Value, 0.05f, 50.f);
	}
	else if (What == TEXT("least"))
	{
		D.LeastScale = Value;
	}
	else if (What == TEXT("tilt"))
	{
		D.TiltDegrees = Value;
	}
	else
	{
		return TEXT("NO such switch: marker, freeze, onelevel, look, size, least, tilt, reset");
	}
	return FString::Printf(TEXT("look %d, marker %d, freeze %d, onelevel %d, size x%.2f, least %s, tilt %s"), LifeLook, D.bMarker ? 1 : 0, D.bFreeze ? 1 : 0, D.bOneLevel ? 1 : 0, D.SizeScale,
		D.LeastScale >= 0.f ? *FString::Printf(TEXT("x%.2f"), D.LeastScale) : TEXT("as the settings"),
		D.TiltDegrees >= 0.f ? *FString::Printf(TEXT("%.0f degrees"), D.TiltDegrees) : TEXT("as the settings"));
}

FString UBSEffectsSubsystem::AddMeshStandIn(const FString& Name, const FVector& Foot, float Top, float HalfWidth)
{
	FBSMeshStandIn& StandIn = WorldFx.MeshStandIns.AddDefaulted_GetRef();
	StandIn.Name = Name;
	StandIn.Piece.Transform = FTransform(Foot);
	StandIn.Piece.Top = FMath::Max(Top, 10.f);
	StandIn.Piece.HalfWidth = FMath::Max(HalfWidth, 10.f);
	WorldFx.MeshIndex.bDirty = true;
	FString Answers;
	for (const FString& Wanted : WorldFx.MeshIndex.Wanted)
	{
		if (Name.StartsWith(Wanted, ESearchCase::CaseSensitive))
		{
			Answers += FString::Printf(TEXT("%s%s"), Answers.IsEmpty() ? TEXT("") : TEXT(", "), *Wanted);
		}
	}
	return FString::Printf(TEXT("%s stands in at %s, its top %.0f cm over its foot, %.0f cm wide each way: what the finders look for that it answers: %s"),
		*Name, *Foot.ToCompactString(), StandIn.Piece.Top, StandIn.Piece.HalfWidth, Answers.IsEmpty() ? TEXT("NOTHING") : *Answers);
}

FString UBSEffectsSubsystem::ReadFindersOf(const FString& Map)
{
	WorldFx.FindersMap = Map;
	ReadStands();
	FString Ids;
	for (const FBSWorldLifeFinder& Finder : WorldFx.Finders)
	{
		Ids += FString::Printf(TEXT("%s%s"), Ids.IsEmpty() ? TEXT("") : TEXT(", "), *Finder.Id.ToString());
	}
	return FString::Printf(TEXT("%d finders read for this level (the level's own places too): %s"), WorldFx.Finders.Num(), Ids.IsEmpty() ? TEXT("none") : *Ids);
}

void UBSEffectsSubsystem::SetLifeOn(bool bOn)
{
	FBSWorldFx& W = WorldFx;
	W.bLifeOn = bOn;
	if (!bOn)
	{
		W.Motes.RemoveAll([](const FBSWorldMote& Mote) { return Mote.bLife; });
		W.Stands.RemoveAll([](const FBSWorldStand& Stand) { return Stand.Finder >= 0; });
		W.LifeOfLayer.Reset();
		W.Counters.LifeNow = 0;
	}
}

FString UBSEffectsSubsystem::DescribeLife() const
{
	const FBSWorldFx& W = WorldFx;
	TMap<FName, int32> ByRow;
	TMap<FName, int32> Fled;
	for (const FBSWorldMote& Mote : W.Motes)
	{
		if (Mote.bLife && Mote.Layer)
		{
			// The row a layer belongs to is not kept on the piece: count by its body or shape.
			const FName Kind = !Mote.Layer->Body.IsNone() ? Mote.Layer->Body : Mote.Layer->Cell;
			++ByRow.FindOrAdd(Kind);
			if (Mote.State > 0)
			{
				++Fled.FindOrAdd(Kind);
			}
		}
	}
	FString Alive;
	for (const TPair<FName, int32>& Pair : ByRow)
	{
		const int32* Up = Fled.Find(Pair.Key);
		Alive += FString::Printf(TEXT("%s%s %d%s"), Alive.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key.ToString(), Pair.Value, Up ? *FString::Printf(TEXT(" (%d in flight from somebody)"), *Up) : TEXT(""));
	}
	FString Finders;
	for (int32 F = 0; F < W.Finders.Num(); ++F)
	{
		const FBSWorldLifeFinder& Finder = W.Finders[F];
		float Nearest = -1.f;
		for (const FBSWorldStand& Stand : W.Stands)
		{
			if (Stand.Finder == F)
			{
				const float Distance = static_cast<float>(FVector::Dist(Stand.Place, CameraPlace)) / 100.f;
				Nearest = Nearest < 0.f ? Distance : FMath::Min(Nearest, Distance);
			}
		}
		// For a finder of meshes: how near the nearest of them is (a wood whose trees are all beyond its reach makes nothing).
		FString Meshes;
		if (Finder.Near.Num() > 0)
		{
			float NearestMesh = -1.f;
			int32 Pieces = 0;
			for (const int32 Wanted : Finder.Near)
			{
				if (!W.MeshIndex.Pieces.IsValidIndex(Wanted))
				{
					continue;
				}
				for (const FBSPlacedPiece& Piece : W.MeshIndex.Pieces[Wanted])
				{
					const float Away = static_cast<float>(FVector::Dist2D(Piece.Transform.GetLocation(), CameraPlace)) / 100.f;
					NearestMesh = NearestMesh < 0.f ? Away : FMath::Min(NearestMesh, Away);
					++Pieces;
				}
			}
			Meshes = NearestMesh >= 0.f ? FString::Printf(TEXT(", of %d meshes the nearest %.0f m (reach %.0f m)"), Pieces, NearestMesh, Finder.Within / 100.f)
				: FString(TEXT(", none of its meshes in the level"));
		}
		Finders += FString::Printf(TEXT("%s%s (%s): %d places now%s, %d made%s%s"), Finders.IsEmpty() ? TEXT("") : TEXT(" | "), *Finder.Id.ToString(), *Finder.RowId.ToString(), Finder.Now,
			Nearest >= 0.f ? *FString::Printf(TEXT(", the nearest %.0f m"), Nearest) : TEXT(""), Finder.Made, *Meshes, Finder.Why.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", %s"), *Finder.Why));
	}
	int32 FixedOn = 0;
	for (const FBSWorldStand& Stand : W.Stands)
	{
		FixedOn += (Stand.bLife && Stand.Finder < 0 && Stand.bResolved && Stand.Level > 0.f) ? 1 : 0;
	}
	const FBSWorldCounters& C = W.Counters;
	const double Frames = FMath::Max(C.TickFrames, 1);
	return FString::Printf(TEXT("%s; alive %d (at most %d of %d), made %d, refused %d, fled %d; places of the table playing %d; finders: %s; quads last frame %d; finders %.3f ms a frame; the mesh scan %d times, last %.1f ms (%d components)"),
		W.bLifeOn ? TEXT("on") : TEXT("OFF"), C.LifeNow, C.LifePeak, UBSEffectsSettings::Get()->MaxLifePieces, C.LifeMade, C.LifeRefused, C.LifeFled, FixedOn,
		Finders.IsEmpty() ? TEXT("none") : *Finders, C.LifeQuads, C.LifeSeconds / Frames * 1000.0, W.MeshIndex.Builds, W.MeshIndex.Took * 1000.0, W.MeshIndex.Components)
		+ FString::Printf(TEXT("; by kind: %s"), Alive.IsEmpty() ? TEXT("none") : *Alive);
}

FString UBSEffectsSubsystem::DescribeLifeWhere(int32 Count) const
{
	const FVector Forward = Sheet.GetCameraForward();
	FString Out = FString::Printf(TEXT("the camera at %s, the sheet's camera at %s looking %s"), *CameraPlace.ToCompactString(), *Sheet.GetCameraLocation().ToCompactString(),
		*Forward.ToCompactString());
	int32 Shown = 0;
	for (const FBSWorldMote& Mote : WorldFx.Motes)
	{
		if (!Mote.bLife || !Mote.Layer || Shown >= Count)
		{
			continue;
		}
		++Shown;
		const FVector To = Mote.Place - Sheet.GetCameraLocation();
		const float Distance = static_cast<float>(To.Size());
		const float Cos = static_cast<float>(FVector::DotProduct(To / FMath::Max(Distance, 1.f), Forward));
		Out += FString::Printf(TEXT(" | %s at %s: %.1f m from the camera, %.0f degrees off its middle; %.0f cm over its home, %.1f m from it; age %.1f of %.1f, state %d%s, speed %.0f, light %.2f"),
			*(Mote.Layer->Body.IsNone() ? Mote.Layer->Cell : Mote.Layer->Body).ToString(), *Mote.Place.ToCompactString(), Distance / 100.f,
			FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1.f, 1.f))), Mote.Place.Z - Mote.Home.Z, FVector::Dist2D(Mote.Place, Mote.Home) / 100.f, Mote.Age, Mote.Life,
			Mote.State, Mote.bGlide ? TEXT(" gliding") : TEXT(""), Mote.Velocity.Size(), Mote.Light);
	}
	return Out;
}
