// The water of UBSMoveSubsystem: the zone's streams from zone_data.json, a test's pools and streams, and the
// answers to "is there water here, how high, how deep, which way does it run".
#include "BSMoveSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSMoveSettings.h"
#include "BrokenSky.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** The terrain's own collision, by its class's name: no dependency on the terrain's module. */
	bool IsMoveWaterTerrain(const UPrimitiveComponent* Component)
	{
		return Component && Component->GetClass()->GetName().StartsWith(TEXT("Landscape"));
	}

	const TCHAR* MoveWaterEventWord(EBSWaterEvent Kind)
	{
		switch (Kind)
		{
		case EBSWaterEvent::Enter: return TEXT("entered the water");
		case EBSWaterEvent::Leave: return TEXT("left the water");
		case EBSWaterEvent::SwimBegan: return TEXT("swim began");
		case EBSWaterEvent::SwimEnded: return TEXT("swim ended");
		case EBSWaterEvent::Stroke: return TEXT("stroke");
		case EBSWaterEvent::Ripple: return TEXT("ripple");
		case EBSWaterEvent::MountLeft: return TEXT("the mount left him at the deep");
		case EBSWaterEvent::LipWarning: return TEXT("warned: the fall is near");
		case EBSWaterEvent::LipHeld: return TEXT("held above the lip");
		default: return TEXT("?");
		}
	}
}

void UBSMoveSubsystem::FinishBody(FWaterBody& Body) const
{
	Body.Along.Reset();
	Body.Bounds = FBox2D(ForceInit);
	if (Body.bRound)
	{
		Body.Bounds += FVector2D(Body.Centre.X - Body.Radius, Body.Centre.Y - Body.Radius);
		Body.Bounds += FVector2D(Body.Centre.X + Body.Radius, Body.Centre.Y + Body.Radius);
		return;
	}
	float Way = 0.f;
	for (int32 Index = 0; Index < Body.Points.Num(); ++Index)
	{
		if (Index > 0)
		{
			Way += static_cast<float>(FVector::Dist2D(Body.Points[Index], Body.Points[Index - 1]));
		}
		Body.Along.Add(Way);
		Body.Bounds += FVector2D(Body.Points[Index].X, Body.Points[Index].Y);
	}
	Body.Bounds = Body.Bounds.ExpandBy(Body.Reach);
	Body.Banks.Init(FVector2f(-1.f, -1.f), Body.Points.Num());
}

void UBSMoveSubsystem::EnsureWaters() const
{
	if (bWatersLoaded)
	{
		return;
	}
	bWatersLoaded = true;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Where the level has a terrain, the banks and the beds are the terrain's: a rock or a bridge's pier in a
	// stream does not end its water.
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->GetClass()->GetName().StartsWith(TEXT("Landscape")))
		{
			bTerrainOnly = true;
			break;
		}
	}

	const UBSMoveSettings* Settings = UBSMoveSettings::Get();
	FString MapName = World->GetMapName();
	MapName.RemoveFromStart(World->StreamingLevelsPrefix);
	if (!Settings->WaterMaps.Contains(MapName))
	{
		return;
	}
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), Settings->WaterDataFolder, Settings->WaterDataFile);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Water: no streams from %s: nobody wades or swims on %s"), *Path, *MapName);
		return;
	}
	FVector2D Lip(0.0, 0.0);
	bool bHasLip = false;
	const TSharedPtr<FJsonObject>* Falls = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* LipPoint = nullptr;
	if (Root->TryGetObjectField(TEXT("falls"), Falls) && (*Falls)->TryGetArrayField(TEXT("lip_cm"), LipPoint) && LipPoint->Num() >= 2)
	{
		Lip = FVector2D((*LipPoint)[0]->AsNumber(), (*LipPoint)[1]->AsNumber());
		bHasLip = true;
		const TArray<TSharedPtr<FJsonValue>>* PoolPoint = nullptr;
		double PoolLevel = 0.0;
		if ((*Falls)->TryGetArrayField(TEXT("pool_cm"), PoolPoint) && PoolPoint->Num() >= 2 && (*Falls)->TryGetNumberField(TEXT("pool_water_m"), PoolLevel))
		{
			FallPool = FVector((*PoolPoint)[0]->AsNumber(), (*PoolPoint)[1]->AsNumber(), PoolLevel * 100.0);
			bHasFallPool = true;
		}
	}
	// The rift's line: where a fall is a fall into the rift.
	const TSharedPtr<FJsonObject>* Lines = nullptr;
	const TSharedPtr<FJsonObject>* Rift = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* RiftPoints = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* RiftWidths = nullptr;
	if (Root->TryGetObjectField(TEXT("lines"), Lines) && (*Lines)->TryGetObjectField(TEXT("rift_centre"), Rift) && (*Rift)->TryGetArrayField(TEXT("points_cm"), RiftPoints)
		&& (*Rift)->TryGetArrayField(TEXT("rim_half_width_m"), RiftWidths) && RiftWidths->Num() > 0)
	{
		for (int32 Index = 0; Index < RiftPoints->Num(); ++Index)
		{
			const TArray<TSharedPtr<FJsonValue>>* Point = nullptr;
			if ((*RiftPoints)[Index]->TryGetArray(Point) && Point->Num() >= 3)
			{
				RiftLine.Add(FVector((*Point)[0]->AsNumber(), (*Point)[1]->AsNumber(), (*Point)[2]->AsNumber()));
				RiftHalf.Add(static_cast<float>((*RiftWidths)[FMath::Min(Index, RiftWidths->Num() - 1)]->AsNumber() * 100.0));
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("Rift: its line has %d points"), RiftLine.Num());
	}
	const TSharedPtr<FJsonObject>* Streams = nullptr;
	if (!Root->TryGetObjectField(TEXT("streams"), Streams))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Water: %s has no streams"), *Path);
		return;
	}
	for (const auto& Pair : (*Streams)->Values)
	{
		const TSharedPtr<FJsonObject>* Stream = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Surface = nullptr;
		if (!Pair.Value->TryGetObject(Stream) || !(*Stream)->TryGetArrayField(TEXT("surface_cm"), Surface))
		{
			continue;
		}
		FWaterBody Body;
		Body.Name = FName(*FString(Pair.Key));
		for (const TSharedPtr<FJsonValue>& Value : *Surface)
		{
			const TArray<TSharedPtr<FJsonValue>>* Point = nullptr;
			if (Value->TryGetArray(Point) && Point->Num() >= 3)
			{
				Body.Points.Add(FVector((*Point)[0]->AsNumber(), (*Point)[1]->AsNumber(), (*Point)[2]->AsNumber()));
			}
		}
		if (Body.Points.Num() < 2)
		{
			continue;
		}
		double Width = 26.0;
		(*Stream)->TryGetNumberField(TEXT("width_m"), Width);
		Body.NominalHalf = static_cast<float>(Width * 50.0);
		Body.Reach = FMath::Max(Settings->DefaultReach, Body.NominalHalf);
		for (const FBSWaterTuning& Row : Settings->Waters)
		{
			if (Row.Water == Body.Name)
			{
				Body.Current = Row.Current;
				Body.Reach = FMath::Max(Row.Reach, Body.NominalHalf);
			}
		}
		Body.bLipAtEnd = bHasLip && FVector2D::Distance(FVector2D(Body.Points.Last().X, Body.Points.Last().Y), Lip) < 3000.0;
		FinishBody(Body);
		Waters.Add(MoveTemp(Body));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Water: %s"), *DescribeWaters());
}

bool UBSMoveSubsystem::GetFallPool(FVector& OutPool) const
{
	EnsureWaters();
	OutPool = FallPool;
	return bHasFallPool;
}

bool UBSMoveSubsystem::IsInRift(const FVector& Point, float AboveFloor) const
{
	EnsureWaters();
	for (int32 Index = 0; Index + 1 < RiftLine.Num(); ++Index)
	{
		const FVector& A = RiftLine[Index];
		const FVector& B = RiftLine[Index + 1];
		const FVector2D Leg(B.X - A.X, B.Y - A.Y);
		const double Length = Leg.SizeSquared();
		const double Share = Length > 1.0 ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Point.X - A.X, Point.Y - A.Y), Leg) / Length, 0.0, 1.0) : 0.0;
		const FVector Nearest = FMath::Lerp(A, B, Share);
		const double Half = FMath::Lerp(static_cast<double>(RiftHalf[Index]), static_cast<double>(RiftHalf[Index + 1]), Share);
		if (FVector::DistSquared2D(Point, Nearest) <= FMath::Square(Half) && Point.Z <= Nearest.Z + AboveFloor)
		{
			return true;
		}
	}
	return false;
}

bool UBSMoveSubsystem::GroundUnder(double X, double Y, double TopZ, double MaxDepth, double& OutZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	EnsureWaters();
	TArray<FHitResult> Hits;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSWaterGround), false);
	World->LineTraceMultiByObjectType(Hits, FVector(X, Y, TopZ), FVector(X, Y, TopZ - MaxDepth), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	for (const FHitResult& Hit : Hits)
	{
		if (!bTerrainOnly || IsMoveWaterTerrain(Hit.GetComponent()))
		{
			OutZ = Hit.ImpactPoint.Z;
			return true;
		}
	}
	return false;
}

FVector2f UBSMoveSubsystem::BanksAt(const FWaterBody& Body, int32 Index) const
{
	FVector2f& Cached = Body.Banks[Index];
	if (Cached.X >= 0.f)
	{
		return Cached;
	}
	const UBSMoveSettings* Settings = UBSMoveSettings::Get();
	const FVector& Middle = Body.Points[Index];
	const FVector& Before = Body.Points[FMath::Max(Index - 1, 0)];
	const FVector& After = Body.Points[FMath::Min(Index + 1, Body.Points.Num() - 1)];
	const FVector2D Flow = FVector2D(After.X - Before.X, After.Y - Before.Y).GetSafeNormal();
	// In this world's axes (Y to the south) this is the right-hand side of one who looks the way the water runs.
	const FVector2D Left(-Flow.Y, Flow.X);
	// Wet: ground under the water's level, and not so far under it that it is a cliff's foot and no bed.
	auto Wet = [this, &Middle, Settings](const FVector2D& At)
	{
		double Ground = 0.0;
		return GroundUnder(At.X, At.Y, Middle.Z + 2.0, Settings->MaxWaterDepth, Ground) && Ground < Middle.Z - 1.0;
	};
	const FVector2D Mid(Middle.X, Middle.Y);
	if (!Wet(Mid))
	{
		// Dry in the middle: no water here. Kept only if there is ground at this place at all: asked before the
		// level's collision is there, the answer must not stay.
		double Any = 0.0;
		if (GroundUnder(Mid.X, Mid.Y, Middle.Z + 100000.0, 200000.0, Any))
		{
			Cached = FVector2f(0.f, 0.f);
		}
		return FVector2f(0.f, 0.f);
	}
	const float Step = FMath::Max(Settings->BankStep, 10.f);
	float Sides[2] = { 0.f, 0.f };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector2D Out = Side == 0 ? Left : -Left;
		float Found = -1.f;
		for (float Far = Step; Far <= Body.Reach; Far += Step)
		{
			if (!Wet(Mid + Out * Far))
			{
				Found = Far - 0.5f * Step;
				break;
			}
		}
		// No bank within reach: the water keeps its nominal width, as its surface does.
		Sides[Side] = Found >= 0.f ? Found : Body.NominalHalf;
	}
	Cached = FVector2f(Sides[0], Sides[1]);
	return Cached;
}

bool UBSMoveSubsystem::WaterAt(const FVector& Point, FBSWaterSample& Out, int32 Hint) const
{
	EnsureWaters();
	Out = FBSWaterSample();
	Out.DistanceToWater = 1.0e9f;
	const FVector2D P(Point.X, Point.Y);
	const int32 HintBody = Hint >= 0 ? Hint / 100000 : -1;
	const int32 HintSegment = Hint >= 0 ? Hint % 100000 : -1;

	for (int32 BodyIndex = 0; BodyIndex < Waters.Num(); ++BodyIndex)
	{
		const FWaterBody& Body = Waters[BodyIndex];
		const double Outside = FMath::Sqrt(Body.Bounds.ComputeSquaredDistanceToPoint(P));
		if (Outside > 0.0)
		{
			Out.DistanceToWater = FMath::Min(Out.DistanceToWater, static_cast<float>(Outside));
			continue;
		}
		if (Body.bRound)
		{
			const double Far = FVector2D::Distance(P, FVector2D(Body.Centre.X, Body.Centre.Y));
			if (Far > Body.Radius)
			{
				Out.DistanceToWater = FMath::Min(Out.DistanceToWater, static_cast<float>(Far - Body.Radius));
				continue;
			}
			Out.bWater = true;
			Out.SurfaceZ = static_cast<float>(Body.Centre.Z);
			Out.Water = Body.Name;
			Out.Hint = BodyIndex * 100000;
			Out.DistanceToWater = 0.f;
			return true;
		}

		// The nearest piece of the middle line: round the last one first, the whole line if that was not it.
		const int32 Last = Body.Points.Num() - 2;
		int32 Best = -1;
		double BestSquared = 0.0;
		double BestT = 0.0;
		auto Look = [&Body, &P, &Best, &BestSquared, &BestT](int32 From, int32 To)
		{
			for (int32 Index = From; Index <= To; ++Index)
			{
				const FVector2D A(Body.Points[Index].X, Body.Points[Index].Y);
				const FVector2D B(Body.Points[Index + 1].X, Body.Points[Index + 1].Y);
				const FVector2D AB = B - A;
				const double Length = AB.SizeSquared();
				const double T = Length > KINDA_SMALL_NUMBER ? FVector2D::DotProduct(P - A, AB) / Length : 0.0;
				const double Squared = FVector2D::DistSquared(P, A + AB * FMath::Clamp(T, 0.0, 1.0));
				if (Best < 0 || Squared < BestSquared)
				{
					Best = Index;
					BestSquared = Squared;
					BestT = T;
				}
			}
		};
		bool bSure = false;
		if (HintBody == BodyIndex && HintSegment >= 0 && HintSegment <= Last)
		{
			const int32 From = FMath::Max(HintSegment - 8, 0);
			const int32 To = FMath::Min(HintSegment + 8, Last);
			Look(From, To);
			bSure = (Best > From || From == 0) && (Best < To || To == Last);
		}
		if (!bSure)
		{
			Best = -1;
			Look(0, Last);
		}
		const double Far = FMath::Sqrt(BestSquared);
		if (Far > Body.Reach)
		{
			Out.DistanceToWater = FMath::Min(Out.DistanceToWater, static_cast<float>(Far - Body.Reach));
			continue;
		}
		Out.DistanceToWater = 0.f;
		// A stream has no water past its end (a lip, the zone's edge); before its first point it has, as far as
		// that point's banks reach (the fall's pool lies round the rift river's first point).
		if (Best == Last && BestT > 1.0)
		{
			continue;
		}
		const FVector& A = Body.Points[Best];
		const FVector& B = Body.Points[Best + 1];
		const FVector2D Flow = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
		const double T = FMath::Clamp(BestT, 0.0, 1.0);
		const FVector2f BanksA = BanksAt(Body, Best);
		const FVector2f BanksB = BanksAt(Body, Best + 1);
		const float LeftReach = FMath::Lerp(BanksA.X, BanksB.X, static_cast<float>(T));
		const float RightReach = FMath::Lerp(BanksA.Y, BanksB.Y, static_cast<float>(T));
		const FVector2D From = P - FVector2D(A.X, A.Y);
		const float Across = static_cast<float>(Flow.X * From.Y - Flow.Y * From.X);
		bool bInside = Across >= 0.f ? Across <= LeftReach : -Across <= RightReach;
		if (Best == 0 && BestT < 0.0)
		{
			bInside = Far <= FMath::Max(BanksA.X, BanksA.Y);
		}
		if (!bInside)
		{
			// Beside the water: how far its edge is, and where to look first the next time.
			Out.DistanceToWater = FMath::Max(FMath::Abs(Across) - (Across >= 0.f ? LeftReach : RightReach), 0.f);
			Out.Hint = BodyIndex * 100000 + Best;
			continue;
		}
		Out.bWater = true;
		Out.SurfaceZ = static_cast<float>(FMath::Lerp(A.Z, B.Z, T));
		Out.Flow = Flow;
		Out.CurrentSpeed = Body.Current;
		Out.Across = Across;
		Out.Water = Body.Name;
		Out.Hint = BodyIndex * 100000 + Best;
		if (Body.bLipAtEnd)
		{
			Out.DistanceToLip = Body.Along.Last() - (Body.Along[Best] + static_cast<float>(T) * (Body.Along[Best + 1] - Body.Along[Best]));
		}
		return true;
	}
	return false;
}

float UBSMoveSubsystem::DepthAt(const FVector& Point) const
{
	FBSWaterSample Sample;
	if (!WaterAt(Point, Sample))
	{
		return 0.f;
	}
	double Ground = 0.0;
	if (!GroundUnder(Point.X, Point.Y, Sample.SurfaceZ + 2.0, UBSMoveSettings::Get()->MaxWaterDepth, Ground))
	{
		return 0.f;
	}
	return FMath::Max(Sample.SurfaceZ - static_cast<float>(Ground), 0.f);
}

bool UBSMoveSubsystem::IsDeepBetween(const FVector& A, const FVector& B, float Depth, float Step) const
{
	const double Length = FVector::Dist2D(A, B);
	const int32 Steps = FMath::Max(FMath::CeilToInt32(Length / FMath::Max(Step, 50.f)), 1);
	for (int32 Index = 0; Index <= Steps; ++Index)
	{
		if (IsDeepAt(FMath::Lerp(A, B, static_cast<double>(Index) / Steps), Depth))
		{
			return true;
		}
	}
	return false;
}

void UBSMoveSubsystem::ShowTestWater(const FVector& Middle, const FVector& Scale, float Yaw, bool bRound)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Middle, FRotator(0.f, Yaw, 0.f));
	if (!Actor)
	{
		return;
	}
	UStaticMeshComponent* Shape = Actor->GetStaticMeshComponent();
	Shape->SetMobility(EComponentMobility::Movable);
	Shape->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, bRound ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder") : TEXT("/Engine/BasicShapes/Cube.Cube")));
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shape->SetCastShadow(false);
	Actor->SetActorScale3D(Scale);
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (UMaterialInstanceDynamic* Material = Plain ? UMaterialInstanceDynamic::Create(Plain, Actor) : nullptr)
	{
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.22f, 0.36f));
		Shape->SetMaterial(0, Material);
	}
	TestWaterActors.Add(Actor);
}

void UBSMoveSubsystem::AddTestPool(const FVector& Centre, float Radius, float SurfaceZ)
{
	EnsureWaters();
	FWaterBody Body;
	Body.Name = FName(*FString::Printf(TEXT("test_pool_%d"), Waters.Num()));
	Body.bTest = true;
	Body.bRound = true;
	Body.Centre = FVector(Centre.X, Centre.Y, SurfaceZ);
	Body.Radius = Radius;
	FinishBody(Body);
	Waters.Add(MoveTemp(Body));
	// A plain blue disc 2 cm thick whose top is the water's level: what is under the water is hidden, what is
	// over it shows where the line falls on him.
	ShowTestWater(FVector(Centre.X, Centre.Y, SurfaceZ - 1.0), FVector(Radius / 50.f, Radius / 50.f, 0.02f), 0.f, true);
}

void UBSMoveSubsystem::AddTestStream(const FVector& A, const FVector& B, float HalfWidth, float SurfaceZ, float Current, bool bLipAtEnd)
{
	EnsureWaters();
	FWaterBody Body;
	Body.Name = FName(*FString::Printf(TEXT("test_stream_%d"), Waters.Num()));
	Body.bTest = true;
	const double Length = FVector::Dist2D(A, B);
	const int32 Pieces = FMath::Max(FMath::CeilToInt32(Length / 500.0), 1);
	for (int32 Index = 0; Index <= Pieces; ++Index)
	{
		const FVector At = FMath::Lerp(A, B, static_cast<double>(Index) / Pieces);
		Body.Points.Add(FVector(At.X, At.Y, SurfaceZ));
	}
	Body.NominalHalf = HalfWidth;
	Body.Reach = HalfWidth;
	Body.Current = Current;
	Body.bLipAtEnd = bLipAtEnd;
	FinishBody(Body);
	Waters.Add(MoveTemp(Body));
	const FVector Middle = (A + B) * 0.5;
	const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(B.Y - A.Y, B.X - A.X)));
	ShowTestWater(FVector(Middle.X, Middle.Y, SurfaceZ - 1.0), FVector(Length / 100.0, HalfWidth / 50.f, 0.02f), Yaw, false);
}

void UBSMoveSubsystem::ClearTestWaters()
{
	Waters.RemoveAll([](const FWaterBody& Body) { return Body.bTest; });
	for (AActor* Actor : TestWaterActors)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
	}
	TestWaterActors.Reset();
}

FString UBSMoveSubsystem::DescribeWaters() const
{
	EnsureWaters();
	FString Out = FString::Printf(TEXT("%d waters%s"), Waters.Num(), bTerrainOnly ? TEXT(" (banks and beds from the terrain)") : TEXT(" (no terrain on this level: banks and beds from whatever stands still)"));
	for (const FWaterBody& Body : Waters)
	{
		if (Body.bRound)
		{
			Out += FString::Printf(TEXT(" | %s: a pool at x=%.0f y=%.0f, %.0f m across, level %.0f"), *Body.Name.ToString(), Body.Centre.X, Body.Centre.Y, Body.Radius / 50.f, Body.Centre.Z);
		}
		else
		{
			Out += FString::Printf(TEXT(" | %s: %d points, %.0f m, %.0f m wide, levels %.0f to %.0f, current %.0f cm/s%s"), *Body.Name.ToString(), Body.Points.Num(),
				Body.Along.Last() / 100.f, Body.NominalHalf / 50.f, Body.Points[0].Z, Body.Points.Last().Z, Body.Current, Body.bLipAtEnd ? TEXT(", a lip at its end") : TEXT(""));
		}
	}
	return Out;
}

FString UBSMoveSubsystem::DescribeWaterAt(const FVector& Point) const
{
	FBSWaterSample Sample;
	if (!WaterAt(Point, Sample))
	{
		return FString::Printf(TEXT("x=%.0f y=%.0f: no water (the nearest may be %.0f m away)"), Point.X, Point.Y, Sample.DistanceToWater / 100.f);
	}
	FString Out = FString::Printf(TEXT("x=%.0f y=%.0f: %s level=%.0f across=%.0f"), Point.X, Point.Y, *Sample.Water.ToString(), Sample.SurfaceZ, Sample.Across);
	const int32 BodyIndex = Sample.Hint / 100000;
	const int32 Segment = Sample.Hint % 100000;
	if (Waters.IsValidIndex(BodyIndex) && !Waters[BodyIndex].bRound)
	{
		const FVector2f Banks = BanksAt(Waters[BodyIndex], Segment);
		Out += FString::Printf(TEXT(" banks=%.0f to the right, %.0f to the left flow=%.2f,%.2f current=%.0f lip=%.0f"), Banks.X, Banks.Y, Sample.Flow.X, Sample.Flow.Y, Sample.CurrentSpeed, Sample.DistanceToLip);
	}
	double Ground = 0.0;
	if (GroundUnder(Point.X, Point.Y, Sample.SurfaceZ + 2.0, UBSMoveSettings::Get()->MaxWaterDepth, Ground))
	{
		Out += FString::Printf(TEXT(" ground=%.0f depth=%.0f deep=%d"), Ground, Sample.SurfaceZ - Ground, IsDeepAt(Point) ? 1 : 0);
	}
	else
	{
		Out += TEXT(" ground=none under the level");
	}
	return Out;
}

void UBSMoveSubsystem::NotifyWater(const FBSWaterReport& Report, const TCHAR* Why)
{
	if (Report.Kind == EBSWaterEvent::SwimBegan)
	{
		++SwimsBegun;
	}
	else if (Report.Kind == EBSWaterEvent::SwimEnded)
	{
		++SwimsEnded;
	}
	else if (Report.Kind == EBSWaterEvent::Enter)
	{
		++WaterEntries;
	}
	// The player's own are always in the log, bar the ripples and strokes; the crowd's only on request.
	const bool bSmall = Report.Kind == EBSWaterEvent::Ripple || Report.Kind == EBSWaterEvent::Stroke;
	if (bLogAllWater || (!bSmall && Report.Hero && Report.Hero->IsPlayerControlled()))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Water: %s %s%s%s%s in %s at x=%.0f y=%.0f level=%.0f | depth=%.0f strength=%.2f speed=%.0f"),
			Report.Hero ? *IBSHeroPawn::NameOf(Report.Hero) : TEXT("nobody"), MoveWaterEventWord(Report.Kind),
			Why ? TEXT(" (") : TEXT(""), Why ? Why : TEXT(""), Why ? TEXT(")") : TEXT(""),
			Report.Water.IsNone() ? TEXT("no water") : *Report.Water.ToString(), Report.Location.X, Report.Location.Y, Report.Location.Z,
			Report.Depth, Report.Strength, Report.Speed);
	}
	OnWaterEvent.Broadcast(Report);
}
