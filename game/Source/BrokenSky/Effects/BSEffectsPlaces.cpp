// The places that breathe: a chimney's smoke, a forge's sparks, a fountain's water, the beacon's fire. Each is a row's
// "stand" part played at a point of the world for as long as it is switched on: its crumbs become loose pieces of the
// world's pool, its sprites stand and flicker. Where the places are is data: Content/BrokenSky/Data/effects_places.json
// (Tools/Effects/make_places.py), found in the level by the mesh that was placed there or by a quest's thing.

#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSNpcSubsystem.h"
#include "BSQuestObject.h"
#include "BrokenSky.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"
#include "UObject/UObjectIterator.h"

namespace
{
	FVector ReadVector(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, const FVector& Fallback, int32* OutCount = nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Object->TryGetArrayField(Key, List) || List->Num() < 2)
		{
			if (OutCount)
			{
				*OutCount = 0;
			}
			return Fallback;
		}
		if (OutCount)
		{
			*OutCount = List->Num();
		}
		return FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), List->Num() >= 3 ? (*List)[2]->AsNumber() : Fallback.Z);
	}
}

void UBSEffectsSubsystem::ReadStands()
{
	FBSWorldFx& W = WorldFx;
	W.Stands.Reset();
	W.Finders.Reset();
	W.bStandsRead = true;
	const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/effects_places.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("places"), Places))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Effects of the world: %s is not what Tools/Effects/make_places.py writes"), *Path);
		return;
	}
	const UWorld* World = GetWorld();
	const FString MapName = World ? World->GetMapName() : FString();
	for (const TSharedPtr<FJsonValue>& Value : *Places)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object))
		{
			continue;
		}
		FString Word;
		// A place belongs to a level: the zone's chimneys are not on the test level.
		if ((*Object)->TryGetStringField(TEXT("map"), Word) && !MapName.Contains(Word))
		{
			continue;
		}
		FBSWorldStand& Stand = W.Stands.AddDefaulted_GetRef();
		(*Object)->TryGetStringField(TEXT("id"), Word);
		Stand.Id = FName(*Word);
		(*Object)->TryGetStringField(TEXT("row"), Word);
		Stand.RowId = FName(*Word);
		if ((*Object)->TryGetStringField(TEXT("when"), Word))
		{
			Stand.When = FName(*Word);
		}
		if ((*Object)->TryGetStringField(TEXT("object"), Word))
		{
			Stand.Object = FName(*Word);
		}
		if ((*Object)->TryGetStringField(TEXT("mesh"), Word))
		{
			Stand.Mesh = FName(*Word);
		}
		double Number = 0.0;
		Stand.Yaw = (*Object)->TryGetNumberField(TEXT("yaw"), Number) ? static_cast<float>(Number) : 0.f;
		Stand.Strength = (*Object)->TryGetNumberField(TEXT("strength"), Number) ? static_cast<float>(Number) : 1.f;
		Stand.Far = (*Object)->TryGetNumberField(TEXT("far"), Number) ? static_cast<float>(Number) : 12000.f;
		Stand.Up = (*Object)->TryGetNumberField(TEXT("up"), Number) ? static_cast<float>(Number) : 0.f;
		int32 Count = 0;
		Stand.At = ReadVector(*Object, TEXT("at"), FVector::ZeroVector, &Count);
		Stand.bHasAt = Count >= 2;
		Stand.bOnGround = Count == 2;
		Stand.Offset = ReadVector(*Object, TEXT("offset"), FVector::ZeroVector, &Count);
		Stand.bTop = (*Object)->HasField(TEXT("top")) && (*Object)->GetBoolField(TEXT("top"));
		Stand.Rough = Stand.At;
		Stand.bHasRough = Stand.bHasAt;
		Stand.GroundZ = Stand.At.Z;
		if (!Stand.Mesh.IsNone())
		{
			// Found in the one scan of placed meshes.
			WantMesh(Stand.Mesh.ToString());
		}
	}

	// Small life's finders: they put places of a life row near the camera (BSEffectsLife.cpp). A test may read another
	// level's finders on this one (BSVfxLifeFindersOf: the zone's, on the test level with meshes that stand in).
	const FString FinderMap = W.FindersMap.IsEmpty() ? MapName : W.FindersMap;
	const TArray<TSharedPtr<FJsonValue>>* Life = nullptr;
	if (Root->TryGetArrayField(TEXT("life"), Life))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Life)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object))
			{
				continue;
			}
			FString Word;
			if ((*Object)->TryGetStringField(TEXT("map"), Word) && !FinderMap.Contains(Word))
			{
				continue;
			}
			FBSWorldLifeFinder& Finder = W.Finders.AddDefaulted_GetRef();
			(*Object)->TryGetStringField(TEXT("id"), Word);
			Finder.Id = FName(*Word);
			(*Object)->TryGetStringField(TEXT("row"), Word);
			Finder.RowId = FName(*Word);
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("near"), List))
			{
				for (const TSharedPtr<FJsonValue>& Name : *List)
				{
					Finder.Near.Add(WantMesh(Name->AsString()));
				}
			}
			if ((*Object)->TryGetArrayField(TEXT("areas"), List))
			{
				for (const TSharedPtr<FJsonValue>& Area : *List)
				{
					const TArray<TSharedPtr<FJsonValue>>* Numbers = nullptr;
					if (Area.IsValid() && Area->TryGetArray(Numbers) && Numbers->Num() >= 3)
					{
						Finder.Areas.Add(FVector((*Numbers)[0]->AsNumber(), (*Numbers)[1]->AsNumber(), (*Numbers)[2]->AsNumber()));
					}
				}
			}
			double Number = 0.0;
			auto Read = [&](const TCHAR* Key, float Fallback) { return (*Object)->TryGetNumberField(Key, Number) ? static_cast<float>(Number) : Fallback; };
			Finder.bCrown = (*Object)->HasField(TEXT("crown")) && (*Object)->GetBoolField(TEXT("crown"));
			Finder.bFollow = (*Object)->HasField(TEXT("follow")) && (*Object)->GetBoolField(TEXT("follow"));
			Finder.bAround = (*Object)->HasField(TEXT("around")) && (*Object)->GetBoolField(TEXT("around"));
			Finder.Water = Read(TEXT("water"), -1.f);
			Finder.Ahead = Read(TEXT("ahead"), 0.f);
			Finder.Most = FMath::Clamp(FMath::RoundToInt(Read(TEXT("most"), 3.f)), 0, 16);
			Finder.Within = Read(TEXT("within"), 3000.f);
			Finder.Apart = Read(TEXT("apart"), 600.f);
			Finder.Far = Read(TEXT("far"), 3500.f);
			Finder.Up = Read(TEXT("up"), 0.f);
			Finder.Every = FMath::Max(Read(TEXT("every"), 2.f), 0.25f);
			Finder.Again = Read(TEXT("again"), 30.f);
			const FVector Sun = ReadVector(*Object, TEXT("sun"), FVector(-90.0, 90.0, 0.0));
			Finder.SunDegrees = FVector2f(Sun.X, Sun.Y);
			// The first look comes soon, the finders a little apart.
			Finder.NextLook = 1.0 + 0.1 * W.Finders.Num();
		}
	}
	if (W.Finders.Num() > 0)
	{
		// The trees whose crowns make shade for what needs it (a firefly) or shuns it (a mote in a sunbeam): IsInCrownShadow.
		WantMesh(TEXT("SM_Tree_"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Effects of the world: %d places that breathe on this level (%s), %d finders of small life"), W.Stands.Num(), *MapName, W.Finders.Num());
}

bool UBSEffectsSubsystem::ResolveStand(FBSWorldStand& Stand)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// 1. A quest's thing: the actor itself says where it stands (the beacon's brazier).
	if (!Stand.Object.IsNone())
	{
		for (TActorIterator<ABSQuestObject> It(World); It; ++It)
		{
			if (It->GetObjectId() == Stand.Object)
			{
				const FBox Box = It->GetComponentsBoundingBox(true);
				Stand.Place = FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z) + FVector(0.f, 0.f, Stand.Up);
				Stand.BaseYaw = static_cast<float>(It->GetActorRotation().Yaw);
				Stand.Found = FString::Printf(TEXT("the quest's thing %s: its bounds %.0f x %.0f x %.0f cm, top middle at x=%.0f y=%.0f z=%.0f, and %.0f cm over it"), *Stand.Object.ToString(),
					Box.GetSize().X, Box.GetSize().Y, Box.GetSize().Z, Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z, Stand.Up);
				return true;
			}
		}
		return false;
	}
	// 2. A placed mesh, by its name and the layout's point: the piece's own transform carries the point given in the
	//    mesh's own centimetres, or the top middle of its bounds.
	if (!Stand.Mesh.IsNone())
	{
		// From the one scan of placed meshes that serves every place and every finder of small life (no scan of its own).
		const int32 Wanted = WantMesh(Stand.Mesh.ToString());
		const FBSWorldMeshIndex& Index = WorldFx.MeshIndex;
		if (Index.bDirty || Index.BuiltAt < 0.0)
		{
			return false;
		}
		const FVector2D Near(Stand.At.X, Stand.At.Y);
		double Best = FMath::Square(3000.0);
		FTransform BestTransform;
		FBox BestLocal(ForceInit);
		bool bAny = false;
		for (const FBSPlacedPiece& Piece : Index.Pieces[Wanted])
		{
			// The scan takes names by their start: this place wants its mesh exactly.
			if (Index.MeshNames[Piece.Mesh] != Stand.Mesh)
			{
				continue;
			}
			const double Each = FVector2D::DistSquared(FVector2D(Piece.Transform.GetLocation()), Near);
			if (!Stand.bHasAt || Each < Best)
			{
				Best = Stand.bHasAt ? Each : Best;
				BestTransform = Piece.Transform;
				BestLocal = Index.MeshBoxes[Piece.Mesh];
				bAny = true;
			}
		}
		if (!bAny)
		{
			return false;
		}
		const FVector Local = Stand.bTop ? FVector(BestLocal.GetCenter().X, BestLocal.GetCenter().Y, BestLocal.Max.Z) + Stand.Offset : Stand.Offset;
		Stand.Place = BestTransform.TransformPosition(Local) + FVector(0.f, 0.f, Stand.Up);
		Stand.BaseYaw = static_cast<float>(BestTransform.Rotator().Yaw);
		Stand.Found = FString::Printf(TEXT("the placed mesh %s at x=%.0f y=%.0f z=%.0f, yaw %.0f, scale %.2f; its own box %.0f..%.0f, %.0f..%.0f, %.0f..%.0f cm; the point %s in its own centimetres"),
			*Stand.Mesh.ToString(), BestTransform.GetLocation().X, BestTransform.GetLocation().Y, BestTransform.GetLocation().Z, Stand.BaseYaw, BestTransform.GetScale3D().X,
			BestLocal.Min.X, BestLocal.Max.X, BestLocal.Min.Y, BestLocal.Max.Y, BestLocal.Min.Z, BestLocal.Max.Z, *Local.ToCompactString());
		return true;
	}
	// 3. A point of the world, on the ground there or at a height of its own.
	if (Stand.bHasAt)
	{
		Stand.Place = Stand.At;
		if (Stand.bOnGround)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BSEffectsPlace), false);
			const FVector Top(Stand.At.X, Stand.At.Y, 60000.0);
			if (!World->LineTraceSingleByObjectType(Hit, Top, Top - FVector(0.0, 0.0, 120000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				return false;
			}
			Stand.Place = Hit.ImpactPoint;
		}
		Stand.Place.Z += Stand.Up;
		Stand.Found = Stand.bOnGround ? TEXT("the ground under the layout's point") : TEXT("the point as given");
		return true;
	}
	return false;
}

void UBSEffectsSubsystem::TickStands(float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	if (!W.bStandsRead)
	{
		ReadStands();
	}
	for (FBSStandFx& Fx : W.StandFx)
	{
		Fx.bSeen = false;
	}
	if (W.Stands.Num() == 0)
	{
		SweepStandFx();
		return;
	}
	const UBSNpcSubsystem* States = UBSNpcSubsystem::Get(this);
	for (FBSWorldStand& Stand : W.Stands)
	{
		const bool bWanted = Stand.bForcedOn || (!Stand.bForcedOff && (Stand.When.IsNone() || (States && States->HasWorldState(Stand.When))));
		Stand.bOn = bWanted;
		if (!Stand.bResolved)
		{
			// Looked for once a second while it is wanted and its point (where one is known) is in reach.
			const bool bNear = !Stand.bHasRough || FVector::DistSquared2D(Stand.Rough, CameraPlace) < FMath::Square(Stand.Far + 4000.f);
			if (bWanted && bNear && W.Now >= Stand.NextLook)
			{
				// Once a second for its first minute in reach, then every ten seconds; a place on a mesh reads the one scan of
				// placed meshes, which is made again for all of them together, and no more often than MeshScanAgainSeconds.
				Stand.NextLook = W.Now + (Stand.Looks++ < 60 ? 1.0 : 10.0);
				Stand.bResolved = ResolveStand(Stand);
				if (!Stand.bResolved && !Stand.Mesh.IsNone() && W.MeshIndex.BuiltAt >= 0.0
					&& W.Now - W.MeshIndex.BuiltAt > UBSEffectsSettings::Get()->MeshScanAgainSeconds)
				{
					W.MeshIndex.bDirty = true;
				}
				if (Stand.bResolved)
				{
					Stand.Light = IsInShade(Stand.Place) ? UBSEffectsSettings::Get()->ShadeLight : 1.f;
					UE_LOG(LogBrokenSky, Display, TEXT("Effects place %s (%s): at x=%.0f y=%.0f z=%.0f, %s; read from %s"), *Stand.Id.ToString(), *Stand.RowId.ToString(),
						Stand.Place.X, Stand.Place.Y, Stand.Place.Z, Stand.Light < 1.f ? TEXT("in shade") : TEXT("in the sun"), *Stand.Found);
				}
				else if (!Stand.bToldMissing && W.Now > 20.0 && bNear && Stand.bHasRough && FVector::DistSquared2D(Stand.Rough, CameraPlace) < FMath::Square(3000.f))
				{
					Stand.bToldMissing = true;
					UE_LOG(LogBrokenSky, Warning, TEXT("Effects place %s: nothing found for it 30 m from its point (mesh %s, thing %s): it shows nothing"), *Stand.Id.ToString(),
						*Stand.Mesh.ToString(), *Stand.Object.ToString());
				}
			}
			continue;
		}
		const FBSFxRow* Row = GetData().Find(Stand.RowId);
		if (!Stand.bLifeKnown && Row)
		{
			// A place of small life: its row's pieces fly, walk or drift (a layer with "fly").
			Stand.bLifeKnown = true;
			for (const FBSFxLayer& Layer : Row->Part(EBSFxMoment::Stand).Layers)
			{
				Stand.bLife |= Layer.Fly != EBSFxFly::None;
			}
		}
		const float Distance = static_cast<float>(FVector::Dist(Stand.Place, CameraPlace));
		const bool bInReach = Distance <= Stand.Far && (!Stand.bLife || W.bLifeOn);
		const float Target = (bWanted && bInReach) ? 1.f : 0.f;
		Stand.Level = FMath::FInterpConstantTo(Stand.Level, Target, DeltaTime, Target > Stand.Level ? 1.25f : 0.7f);
		if (Stand.Level <= 0.f)
		{
			Stand.Age = 0.f;
			Stand.NextEmit.Reset();
			continue;
		}
		if (!Row)
		{
			continue;
		}
		const FBSFxPart& Part = Row->Part(EBSFxMoment::Stand);
		if (Stand.NextEmit.Num() != Part.Layers.Num())
		{
			Stand.NextEmit.Init(0.f, Part.Layers.Num());
		}
		Stand.Age += DeltaTime;
		Stand.Distance = Distance;
		// Thinner from half its reach on, and fading out over the last sixth of it: nothing pops in on the road.
		const float Detail = Distance > Stand.Far * 0.5f ? 0.5f : 1.f;
		Stand.Fade = FMath::Clamp((Stand.Far - Distance) / FMath::Max(Stand.Far * 0.16f, 1.f), 0.f, 1.f);
		// A row with Niagara systems for its "stand" (a fire baked from a simulation, a fountain's water) plays those
		// here: none of its loose pieces is thrown, and of its sprites only what is made to be found from far is drawn.
		// (Only while a system really plays: one that could not be begun leaves the flat pictures, and what is not asked
		// for in a frame is swept at the end of this function, which also shows a hidden mesh again.)
		Stand.bFx = HasNiagara(Row, EBSFxMoment::Stand) && TickStandFx(Stand, *Row);
		if (Stand.bFx)
		{
			continue;
		}
		if (Target <= 0.f)
		{
			continue;
		}
		const FVector Way = FRotator(0.f, Stand.BaseYaw + Stand.Yaw, 0.f).Vector();
		for (int32 Index = 0; Index < Part.Layers.Num(); ++Index)
		{
			const FBSFxLayer& Layer = Part.Layers[Index];
			// What comes again and again is thrown into the world's pool; near enough to be told apart, that is. From
			// farther off only what stands (a glow, a beam) is drawn.
			if (Layer.Every <= 0.f || Distance > (Stand.bLife ? Stand.Far : UBSEffectsSettings::Get()->StandPiecesDistance))
			{
				continue;
			}
			int32 Bursts = 0;
			while (Stand.Age >= Stand.NextEmit[Index] && Bursts < 4)
			{
				++Bursts;
				Stand.NextEmit[Index] += Layer.Every / Detail;
				W.Counters.StandPieces += SpawnLayer(*Row, Layer, Stand.Place, Way, Stand.Strength, 1.f, false, FVector::ZeroVector, Stand.Light, Stand.Fade, &Stand);
			}
			if (Stand.Age - Stand.NextEmit[Index] > 1.f)
			{
				Stand.NextEmit[Index] = Stand.Age;
			}
		}
	}
	SweepStandFx();
}

void UBSEffectsSubsystem::DrawStands(int32 Pass)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	for (const FBSWorldStand& Stand : WorldFx.Stands)
	{
		if (!Stand.bResolved || Stand.Level <= 0.f || Stand.Fade <= 0.f || (Stand.bFx && !Stand.bFxKeepFar))
		{
			continue;
		}
		const FBSFxRow* Row = GetData().Find(Stand.RowId);
		if (!Row)
		{
			continue;
		}
		const FQuat Facing = FRotator(0.f, Stand.BaseYaw + Stand.Yaw, 0.f).Quaternion();
		for (const FBSFxLayer& Layer : Row->Part(EBSFxMoment::Stand).Layers)
		{
			if ((Layer.Kind != EBSFxKind::Sprite && Layer.Kind != EBSFxKind::Ground) || Layer.Every > 0.f)
			{
				continue;
			}
			// Its Niagara systems play: only what is made to be found from far stays of the flat pictures (the beacon's
			// glow and its column of smoke from the road).
			if (Stand.bFx && Layer.FarGrow <= 0.f && Layer.FarFrom <= 0.f)
			{
				continue;
			}
			const bool bOnGround = Layer.Kind == EBSFxKind::Ground;
			if (bOnGround != (Pass == 0))
			{
				continue;
			}
			const float Local = Stand.Age - Layer.At;
			if (Local < 0.f)
			{
				continue;
			}
			const float Share = Layer.FadeIn > 0.f ? FMath::Clamp(Local / Layer.FadeIn, 0.f, 1.f) : 1.f;
			float Size = FMath::Lerp(Layer.Size.X, Layer.Size.Y, Share) * Stand.Strength;
			// Seen from far it keeps a size on the screen: a fire on a tower is found from the road below.
			if (Layer.FarGrow > 0.f)
			{
				Size = FMath::Max(Size, Layer.FarGrow * Stand.Distance);
			}
			if (Layer.Pulse.X != 0.f)
			{
				// Two beats that never fall together: a fire's flicker, not a lamp's pulse.
				const float T = Local * Layer.Pulse.Y * UE_TWO_PI;
				Size *= 1.f + Layer.Pulse.X * (0.6f * FMath::Sin(T) + 0.4f * FMath::Sin(T * 1.73f + 1.3f));
			}
			FBSFxCell Cell;
			Atlas.FindCell(Layer.Cell, Cell);
			FBSFxStyle Style;
			Style.Tint = Layer.bOwnTint ? Layer.OwnTint : Row->Colour(Layer.TintKey);
			Style.Alpha = Share * Stand.Level * Stand.Fade;
			if (Layer.FarFrom > 0.f)
			{
				Style.Alpha *= FMath::Clamp((Stand.Distance - Layer.FarFrom) / (Layer.FarFrom * 0.25f), 0.f, 1.f);
				if (Style.Alpha <= 0.f)
				{
					continue;
				}
			}
			Style.Glow = Layer.Glow * Settings->GlowScale * (Layer.bLit ? Stand.Light : 1.f);
			Style.Core = Layer.Core;
			Style.Solid = Layer.Solid;
			Style.Shade = Layer.Shade * Settings->ShadeScale;
			Style.Erode = Layer.Erode.X;
			const FVector Place = Stand.Place + Facing.RotateVector(Layer.Anchor.Offset);
			const float Roll = FMath::DegreesToRadians(Layer.Roll + Layer.Spin * Local);
			if (bOnGround)
			{
				Sheet.AddSurfaceQuad(Place + FVector(0.f, 0.f, Settings->WaterLift), FVector::UpVector, Size * 0.5f, Roll, Cell, Style);
			}
			else if (Layer.bUpright)
			{
				AddUpright(Place + FVector(0.0, 0.0, Size * 0.5f * Layer.Aspect * Layer.Foot), Size * 0.5f, Size * 0.5f * Layer.Aspect, Cell, Style);
			}
			else
			{
				Sheet.AddBillboard(Place, Size * 0.5f, Size * 0.5f * Layer.Aspect, Roll, Cell, Style);
			}
		}
	}
}

void UBSEffectsSubsystem::AddUpright(const FVector& Centre, float HalfWidth, float HalfHeight, const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	// Upright whatever the camera does: it turns about the world's up only, the shape's top stays up.
	FVector Right = Sheet.GetCameraRight();
	Right.Z = 0.0;
	if (!Right.Normalize())
	{
		Right = FVector::RightVector;
	}
	const FVector Side = Right * HalfWidth;
	const FVector Up(0.0, 0.0, HalfHeight);
	const FVector Corners[4] = { Centre - Side + Up, Centre + Side + Up, Centre + Side - Up, Centre - Side - Up };
	Sheet.AddQuad(Corners, Cell, Style);
}

int32 UBSEffectsSubsystem::SwitchStand(FName Id, int32 How)
{
	int32 Changed = 0;
	for (FBSWorldStand& Stand : WorldFx.Stands)
	{
		if (Id.IsNone() || Stand.Id == Id)
		{
			Stand.bForcedOn = How > 0;
			Stand.bForcedOff = How == 0;
			++Changed;
		}
	}
	return Changed;
}

bool UBSEffectsSubsystem::AddStand(FName Id, FName RowId, const FVector& Place, float Yaw, float Far, float Strength)
{
	if (!WorldFx.bStandsRead)
	{
		ReadStands();
	}
	if (!GetData().Find(RowId))
	{
		return false;
	}
	FBSWorldStand& Stand = WorldFx.Stands.AddDefaulted_GetRef();
	Stand.Id = Id;
	Stand.RowId = RowId;
	Stand.At = Stand.Rough = Stand.Place = Place;
	Stand.bHasAt = Stand.bHasRough = true;
	Stand.Yaw = Yaw;
	Stand.Far = Far;
	Stand.Strength = Strength;
	Stand.bResolved = true;
	Stand.bTest = true;
	// What comes down from it (a petal from a crown) comes down on the ground under it.
	Stand.GroundZ = Place.Z;
	FHitResult Hit;
	if (const UWorld* World = GetWorld(); World && World->LineTraceSingleByObjectType(Hit, Place + FVector(0.f, 0.f, 50.f), Place - FVector(0.f, 0.f, 3000.f),
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BSEffectsLifeGround), false)))
	{
		Stand.GroundZ = Hit.ImpactPoint.Z;
	}
	Stand.Found = TEXT("a test's own point");
	Stand.Light = IsInShade(Place) ? UBSEffectsSettings::Get()->ShadeLight : 1.f;
	return true;
}

int32 UBSEffectsSubsystem::ClearTestStands()
{
	return WorldFx.Stands.RemoveAll([](const FBSWorldStand& Stand) { return Stand.bTest; });
}

FString UBSEffectsSubsystem::DescribeStands() const
{
	FString Out;
	for (const FBSWorldStand& Stand : WorldFx.Stands)
	{
		Out += FString::Printf(TEXT("%s%s (%s): %s, %s, %.0f m from the camera of %.0f m, level %.2f"), Out.IsEmpty() ? TEXT("") : TEXT(" | "), *Stand.Id.ToString(), *Stand.RowId.ToString(),
			Stand.bResolved ? TEXT("found") : TEXT("NOT found yet"), Stand.bOn ? TEXT("on") : TEXT("off"), Stand.Distance / 100.f, Stand.Far / 100.f, Stand.Level);
	}
	int32 Components = 0;
	for (const FBSStandFx& Fx : WorldFx.StandFx)
	{
		for (const TWeakObjectPtr<UNiagaraComponent>& Each : Fx.Components)
		{
			Components += Each.IsValid() ? 1 : 0;
		}
	}
	if (!Out.IsEmpty())
	{
		Out += FString::Printf(TEXT(" | Niagara plays at %d places now (%d systems)"), WorldFx.StandFx.Num(), Components);
	}
	return Out.IsEmpty() ? FString(TEXT("no places on this level")) : Out;
}

FString UBSEffectsSubsystem::ProbeMesh(FName MeshName, float CellSize) const
{
#if WITH_EDITOR
	// For whoever writes the places' table: where the high points of a placed mesh are, in the mesh's own centimetres
	// (a chimney's top is the highest thing of a house). Read from the mesh's own points, which only an uncooked game keeps.
	const UWorld* World = GetWorld();
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		UStaticMesh* Mesh = It->GetStaticMesh();
		if (It->GetWorld() != World || !Mesh || Mesh->GetFName() != MeshName)
		{
			continue;
		}
		const FStaticMeshRenderData* Render = Mesh->GetRenderData();
		if (!Render || Render->LODResources.Num() == 0 || Render->LODResources[0].VertexBuffers.PositionVertexBuffer.GetNumVertices() == 0)
		{
			return FString::Printf(TEXT("%s has no geometry to read here"), *MeshName.ToString());
		}
		const FBox Box = Mesh->GetBoundingBox();
		TMap<FIntPoint, float> Tops;
		const FPositionVertexBuffer& Positions = Render->LODResources[0].VertexBuffers.PositionVertexBuffer;
		for (uint32 Vertex = 0; Vertex < Positions.GetNumVertices(); ++Vertex)
		{
			const FVector3f Point = Positions.VertexPosition(Vertex);
			const FIntPoint Cell(FMath::FloorToInt(Point.X / CellSize), FMath::FloorToInt(Point.Y / CellSize));
			float& Top = Tops.FindOrAdd(Cell, -1.e9f);
			Top = FMath::Max(Top, Point.Z);
		}
		// The cells that stand over all eight of their neighbours: the tops.
		TArray<TPair<FIntPoint, float>> Peaks;
		for (const TPair<FIntPoint, float>& Each : Tops)
		{
			bool bPeak = true;
			for (int32 X = -1; X <= 1 && bPeak; ++X)
			{
				for (int32 Y = -1; Y <= 1 && bPeak; ++Y)
				{
					const float* Other = (X || Y) ? Tops.Find(Each.Key + FIntPoint(X, Y)) : nullptr;
					bPeak = !Other || *Other <= Each.Value;
				}
			}
			if (bPeak)
			{
				Peaks.Emplace(Each.Key, Each.Value);
			}
		}
		Peaks.Sort([](const TPair<FIntPoint, float>& A, const TPair<FIntPoint, float>& B) { return A.Value > B.Value; });
		FString Out = FString::Printf(TEXT("%s at x=%.0f y=%.0f z=%.0f yaw %.0f: its own box x %.0f..%.0f, y %.0f..%.0f, z %.0f..%.0f cm; its tops (cells of %.0f cm, the mesh's own centimetres):"),
			*MeshName.ToString(), It->GetComponentLocation().X, It->GetComponentLocation().Y, It->GetComponentLocation().Z, It->GetComponentRotation().Yaw,
			Box.Min.X, Box.Max.X, Box.Min.Y, Box.Max.Y, Box.Min.Z, Box.Max.Z, CellSize);
		for (int32 Index = 0; Index < Peaks.Num() && Index < 8; ++Index)
		{
			Out += FString::Printf(TEXT(" [%.0f, %.0f, %.0f]"), (Peaks[Index].Key.X + 0.5f) * CellSize, (Peaks[Index].Key.Y + 0.5f) * CellSize, Peaks[Index].Value);
		}
		return Out;
	}
	return FString::Printf(TEXT("no mesh %s is placed on this level"), *MeshName.ToString());
#else
	return TEXT("only where the editor's code is (an uncooked game)");
#endif
}
