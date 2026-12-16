// Piece E7: nobody comes into the world or leaves it in the player's sight; what the walkers know of the zone's
// dressing; who is in view at a place; and the piece's own probes (each mend asked as the code before E7 answered it and
// as it answers now, on the level's own walls and props).
#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSHeroCharacter.h"
#include "BSLoadingSubsystem.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"

// A test's line: Display when it holds, Error when it does not (the batch counts error lines).
#define BS_E7_LINE(bYes, Format, ...) do { if (bYes) { UE_LOG(LogBrokenSky, Display, Format, ##__VA_ARGS__); } else { UE_LOG(LogBrokenSky, Error, Format, ##__VA_ARGS__); } } while (0)

namespace
{
	bool CameraOf(const UWorld* World, FVector& OutEye, FVector& OutDir)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
		if (!Camera)
		{
			return false;
		}
		OutEye = Camera->GetCameraLocation();
		OutDir = Camera->GetCameraRotation().Vector();
		return true;
	}

	bool IsLandscape(const FHitResult& Hit)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		return Component && Component->GetClass()->GetName().StartsWith(TEXT("Landscape"));
	}

	FString NameOfThing(const FHitResult& Hit)
	{
		if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent()))
		{
			if (Mesh->GetStaticMesh())
			{
				return Mesh->GetStaticMesh()->GetName();
			}
		}
		return Hit.GetComponent() ? Hit.GetComponent()->GetName() : FString(TEXT("a thing"));
	}
}

// ------------------------------------------------------------------------------------------------ out of the player's sight

bool UBSAIPlayerSubsystem::ReactionsWait() const
{
	return !bBeforeE7 && UBSLoadingSubsystem::IsCovering(this);
}

bool UBSAIPlayerSubsystem::IsPlaceForBody(const FVector& Point, FVector* OutGround) const
{
	FVector Ground = Point;
	const bool bOpen = IsOpenGround(Point, &Ground);
	if (OutGround)
	{
		*OutGround = Ground;
	}
	return bOpen && !IsSmallTop(Ground);
}

bool UBSAIPlayerSubsystem::FindOutOfSight(const FVector& Near, FVector& OutPoint) const
{
	if (!bHasPlayer)
	{
		return false;
	}
	// Of the routes' road points further from the player than the radius nobody comes or goes in, the nearest to Near
	// where a body can stand (six looked at, nearest first).
	const double Least = Settings->NoPopRadius + 600.0;
	double After = -1.0;
	for (int32 Try = 0; Try < 6; ++Try)
	{
		int32 Best = INDEX_NONE;
		double BestDistance = 1.e18;
		for (int32 Index = 0; Index < Graph.Nodes.Num(); ++Index)
		{
			const FVector& Pos = Graph.Nodes[Index].Pos;
			if (FVector::Dist2D(Pos, PlayerPos) < Least)
			{
				continue;
			}
			const double Distance = FVector::Dist2D(Pos, Near);
			if (Distance > After && Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = Index;
			}
		}
		if (Best == INDEX_NONE || BestDistance > 30000.0)
		{
			return false;
		}
		After = BestDistance;
		FVector Ground = Graph.Nodes[Best].Pos;
		if (IsClearStand(Graph.Nodes[Best].Pos, &Ground))
		{
			OutPoint = Ground;
			return true;
		}
	}
	return false;
}

bool UBSAIPlayerSubsystem::WalkOutOfSight(FBSAIPlayer& P, uint8 TrialIfWaits)
{
	FVector Out;
	if (!FindOutOfSight(P.Pos, Out))
	{
		return false;
	}
	P.bLeavingByGate = true;
	P.Pose = EBSAIPose::Standing;
	P.bMayRide = false;
	P.SpotYaw = P.Yaw;
	// Whether a way leads there decides it. While the thinking is spread his way may be searched over frames, as anyone's:
	// then he stands where he is, and the choice waits with him; EndTrial decides it when the way is known (the judge's
	// third read: no search made at once near the player, which first ended every older search queued).
	StartTravel(P, Out, false);
	if (ABSAIPlayerController* Leaver = P.Controller.Get())
	{
		Leaver->Pose = P.Pose;
		Leaver->Activity = P.Activity;
		Leaver->Word = NAME_None;
	}
	if (P.bWayPending)
	{
		P.TrialKind = TrialIfWaits;
		++TrialsWaited;
		return true;
	}
	return P.Move == EBSAIMove::Path;
}

void UBSAIPlayerSubsystem::NoteBodyChange(const FBSAIPlayer& P, bool bCame)
{
	// A body made or removed near the camera is seen: counted, and said with its name (a test's line; the player's own
	// leaps from place to place in a test, and the seconds after them, are not his walking up to people).
	FVector Eye;
	FVector Dir;
	if (!bHasPlayer || Now < PopQuietUntil || !CameraOf(GetWorld(), Eye, Dir))
	{
		return;
	}
	const FVector To = P.Pos + FVector(0.0, 0.0, 90.0) - Eye;
	const double Distance = To.Size();
	if (Distance > Settings->NoPopRadius)
	{
		return;
	}
	const bool bInView = Distance > 1.0 && FVector::DotProduct(To / Distance, Dir) > 0.5;
	++(bInView ? PopsInSight : PopsNear);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIPlaces: %s %s %.0f cm from the camera, %s (x=%.0f y=%.0f; doing %d, phase %d)"), *P.Entry.Identity.Name,
		bCame ? TEXT("comes into the world") : TEXT("leaves the world"), Distance, bInView ? TEXT("in its view") : TEXT("behind it"), P.Pos.X, P.Pos.Y,
		static_cast<int32>(P.Activity), static_cast<int32>(P.Phase));
}

void UBSAIPlayerSubsystem::ExpectPlaces(bool bBeforeRun)
{
	const FString Seen = FString::Printf(TEXT("%d bodies came or went within %.0f m of the camera in its view, %d behind it (the seconds after the player's own leap not counted); %d logins were moved to a road out of sight, %d leavers walked out of sight first; %d bodies were held back from a point that is no place for one; %d greetings were made behind the loading screen (%d updates of the reactions waited for it); %d points were moved for a body's room, %d kept tight; %d stuck bodies were not put on a thing; %d stuck bodies asked their way again (no jump), %d full bodies were put off a small thing's top, %d far steps up onto one were refused, %d far bodies who gave up their way inside another stepped back"),
		PopsInSight, Settings->NoPopRadius / 100.f, PopsNear, LoginsMovedOut, LeaversWalked, BodiesHeldBack, GreetsCovered, ReactionsHeld, PointsNudged, PointsTight, StuckPutsRefused,
		StuckWaysAsked, SmallTopPutsOff, SmallTopSteps, GiveUpsSteppedBack);
	if (bBeforeRun)
	{
		// (A test's run of the code as it was: what it showed is said, and the counts of what is seen begin anew.)
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIPlaces before E7: %s"), *Seen);
		PopsInSight = 0;
		PopsNear = 0;
		return;
	}
	if (PopsInSight == 0 && GreetsCovered == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectPlaces: yes. %s"), *Seen);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectPlaces: NO. %s"), *Seen);
	}
}

// ------------------------------------------------------------------------------------------------ who is in view

void UBSAIPlayerSubsystem::LogPlace(const FString& Label)
{
	FVector Eye;
	FVector Dir;
	if (!CameraOf(GetWorld(), Eye, Dir))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSAIPlaces %s: no camera"), *Label);
		return;
	}
	int32 InView = 0;
	int32 Near = 0;
	int32 Standing = 0;
	int32 Walking = 0;
	int32 Riding = 0;
	int32 Fighting = 0;
	int32 Talking = 0;
	int32 Sitting = 0;
	FString Pushing;
	FString Close;
	TArray<const FBSAIPlayer*> Seen;
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || !P.Hero.IsValid())
		{
			continue;
		}
		const FVector To = P.Pos + FVector(0.0, 0.0, 90.0) - Eye;
		const double Distance = To.Size();
		if (Distance > Settings->CheapRadius || Distance < 1.0 || FVector::DotProduct(To / Distance, Dir) < 0.5)
		{
			continue;
		}
		++InView;
		Near += Distance < Settings->NoPopRadius ? 1 : 0;
		Seen.Add(&P);
		const bool bMoves = P.Move != EBSAIMove::None && P.Speed > 10.f;
		if (P.bFighting)
		{
			++Fighting;
		}
		else if (P.bMounted)
		{
			++Riding;
		}
		else if (P.Pose == EBSAIPose::Sitting || LevelSeats.IsValidIndex(P.Seat))
		{
			++Sitting;
		}
		else if (bMoves)
		{
			++Walking;
		}
		else if (P.Gathering != INDEX_NONE || P.Pose == EBSAIPose::Talking)
		{
			++Talking;
		}
		else
		{
			++Standing;
		}
		// One who wants to go and does not: against a wall, a fence, a body.
		if ((P.Level == EBSAISimLevel::Full && P.Move != EBSAIMove::None && P.StuckSeconds >= 1.f) || (P.Level == EBSAISimLevel::Cheap && P.StepBlocks > 0))
		{
			Pushing += FString::Printf(TEXT("%s%s at x=%.0f y=%.0f"), Pushing.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y);
		}
	}
	int32 Pairs = 0;
	int32 SeatedPairs = 0;
	auto Seated = [this](const FBSAIPlayer* Who)
	{
		return Who->Pose == EBSAIPose::Sitting && LevelSeats.IsValidIndex(Who->Seat);
	};
	for (int32 A = 0; A < Seen.Num(); ++A)
	{
		for (int32 B = A + 1; B < Seen.Num(); ++B)
		{
			if (FVector::DistSquared(Seen[A]->Pos, Seen[B]->Pos) < FMath::Square(45.0))
			{
				// (Two seated on two seats of one bench sit side by side by the bench's own spacing: counted apart.)
				if (Seated(Seen[A]) && Seated(Seen[B]) && Seen[A]->Seat != Seen[B]->Seat)
				{
					++SeatedPairs;
					continue;
				}
				++Pairs;
				if (Pairs <= 4)
				{
					Close += FString::Printf(TEXT("%s%s and %s at x=%.0f y=%.0f"), Close.IsEmpty() ? TEXT("") : TEXT(", "), *Seen[A]->Entry.Identity.Name, *Seen[B]->Entry.Identity.Name, Seen[A]->Pos.X, Seen[A]->Pos.Y);
				}
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIPlaces %s: %d AI players in view (%d within %.0f m): %d stand, %d walk, %d ride, %d fight, %d talk in a circle, %d sit; %d pairs stand in one another (%s), %d pairs sit side by side on one bench; pushing against a thing: %s"),
		*Label, InView, Near, Settings->NoPopRadius / 100.f, Standing, Walking, Riding, Fighting, Talking, Sitting, Pairs, Close.IsEmpty() ? TEXT("none") : *Close, SeatedPairs, Pushing.IsEmpty() ? TEXT("nobody") : *Pushing);
}

// ------------------------------------------------------------------------------------------------ what the walkers know of the dressing

void UBSAIPlayerSubsystem::LogDressing(float Radius)
{
	const UWorld* World = GetWorld();
	if (!World || !bHasPlayer)
	{
		return;
	}
	// The walkers know the level by its collision alone, as it is loaded: a way's stretch is looked along at 60, 100 and
	// 140 cm, a stand with a body's capsule, a far body's step with a sphere at the chest, all against static things. So
	// a mesh the lane's lines do not meet (no collision, another object type, no simple shapes) is one they walk through.
	const double Reach = Radius > 1.f ? Radius : 3000.0;
	struct FKind
	{
		int32 Seen = 0;
		int32 Unseen = 0;
		FVector Size = FVector::ZeroVector;
		FString Why;
	};
	TMap<FString, FKind> Kinds;
	int32 SeenAll = 0;
	int32 UnseenAll = 0;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		const UStaticMeshComponent* Component = *It;
		const UStaticMesh* Mesh = Component && Component->GetWorld() == World ? Component->GetStaticMesh() : nullptr;
		if (!Mesh || !Component->IsRegistered() || !Component->IsVisible())
		{
			continue;
		}
		const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component);
		const FVector Size = Mesh->GetBounds().BoxExtent * 2.0 * Component->GetComponentScale().GetAbs();
		// What a walker can meet: taller than a step, wider than a post.
		if (Size.Z < 45.0 || FMath::Max(Size.X, Size.Y) < 25.0)
		{
			continue;
		}
		int32 Count = 0;
		if (Instanced)
		{
			for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
			{
				FTransform At;
				if (Instanced->GetInstanceTransform(Index, At, true) && FVector::Dist2D(At.GetLocation(), PlayerPos) <= Reach)
				{
					++Count;
				}
			}
		}
		else if (FVector::Dist2D(Component->Bounds.Origin, PlayerPos) <= Reach)
		{
			Count = 1;
		}
		if (Count == 0)
		{
			continue;
		}
		const UBodySetup* Setup = Mesh->GetBodySetup();
		const bool bQuery = Component->GetCollisionEnabled() == ECollisionEnabled::QueryOnly || Component->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics;
		const bool bStatic = Component->GetCollisionObjectType() == ECC_WorldStatic;
		const bool bShapes = Setup && (Setup->AggGeom.GetElementCount() > 0 || Setup->CollisionTraceFlag == CTF_UseComplexAsSimple);
		const bool bSeen = bQuery && bStatic && bShapes;
		FKind& Kind = Kinds.FindOrAdd(Mesh->GetName());
		Kind.Size = Size;
		(bSeen ? Kind.Seen : Kind.Unseen) += Count;
		(bSeen ? SeenAll : UnseenAll) += Count;
		if (!bSeen)
		{
			Kind.Why = !bQuery ? TEXT("no collision") : (!bStatic ? TEXT("not a static thing") : TEXT("no simple shapes"));
		}
	}
	TArray<FString> Names;
	int32 UnseenKinds = 0;
	for (const TPair<FString, FKind>& Entry : Kinds)
	{
		if (Entry.Value.Unseen > 0)
		{
			++UnseenKinds;
			Names.Add(Entry.Key);
		}
	}
	Names.Sort([&Kinds](const FString& A, const FString& B)
	{
		const FKind& KindA = Kinds[A];
		const FKind& KindB = Kinds[B];
		return KindA.Size.X * KindA.Size.Y * KindA.Unseen > KindB.Size.X * KindB.Size.Y * KindB.Unseen;
	});
	FString List;
	for (int32 Index = 0; Index < Names.Num() && Index < 14; ++Index)
	{
		const FKind& Kind = Kinds[Names[Index]];
		List += FString::Printf(TEXT("%s%s x%d (%.0f by %.0f by %.0f cm, %s)"), List.IsEmpty() ? TEXT("") : TEXT("; "), *Names[Index], Kind.Unseen, Kind.Size.X, Kind.Size.Y, Kind.Size.Z, *Kind.Why);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIDressing: within %.0f m of x=%.0f y=%.0f stand %d meshes of %d kinds taller than a step (45 cm): the walkers meet %d of them by their collision; %d meshes of %d kinds they cannot meet: %s"),
		Reach / 100.0, PlayerPos.X, PlayerPos.Y, SeenAll + UnseenAll, Kinds.Num(), SeenAll, UnseenAll, UnseenKinds, List.IsEmpty() ? TEXT("none") : *List);

	// The points the lane sends people to here: the routes' spots and the seats' stands.
	int32 Spots = 0;
	int32 SpotsBad = 0;
	FString Bad;
	for (const FBSRouteSpot& Spot : Graph.Spots)
	{
		if (FVector::Dist2D(Spot.Pos, PlayerPos) > Reach)
		{
			continue;
		}
		++Spots;
		FVector Ground = Spot.Pos;
		if (!IsClearStand(Spot.Pos, &Ground))
		{
			++SpotsBad;
			FString Thing;
			FString By;
			const TCHAR* Why = IsInBuilding(Ground, By) ? TEXT("inside") : (SmallTopAt(Ground, &Thing) ? TEXT("on the top of") : TEXT("no room for a body by a thing"));
			if (SpotsBad <= 10)
			{
				Bad += FString::Printf(TEXT("%sx=%.0f y=%.0f (%s %s)"), Bad.IsEmpty() ? TEXT("") : TEXT("; "), Spot.Pos.X, Spot.Pos.Y, Why, !By.IsEmpty() ? *By : *Thing);
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIDressing: of the routes' %d spots here %d are no clear stand tonight (a point is moved off such a spot when he is sent to it): %s"), Spots, SpotsBad, Bad.IsEmpty() ? TEXT("none") : *Bad);
}

// ------------------------------------------------------------------------------------------------ the piece's probes

void UBSAIPlayerSubsystem::ProbeScreen()
{
	const bool bCovered = UBSLoadingSubsystem::IsCovering(this);
	const bool bWas = bBeforeE7;
	bBeforeE7 = true;
	const bool bWaitedBefore = ReactionsWait();
	bBeforeE7 = false;
	const bool bWaits = ReactionsWait();
	bBeforeE7 = bWas;
	const bool bRight = (bWaits == bCovered) && GreetsCovered == 0;
	BS_E7_LINE(bRight, TEXT("BSAIExpectE7 the loading screen: %s, the screen %s and the reactions to the player (a greeting, a wave, an invite) %s (before E7: %s); %d greetings were made behind it, %d updates waited for it"),
		bRight ? TEXT("yes") : TEXT("NO"), bCovered ? TEXT("covers the world") : TEXT("is not up"), bWaits ? TEXT("wait") : TEXT("go on"), bWaitedBefore ? TEXT("waited") : TEXT("went on"), GreetsCovered, ReactionsHeld);
}

void UBSAIPlayerSubsystem::ProbeE7()
{
	const UWorld* World = GetWorld();
	if (!World || !bHasPlayer || Players.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectE7: NO, no world or no player"));
		return;
	}
	const bool bWas = bBeforeE7;
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	static const FName ProbeTag(TEXT("BSAIProbeE7"));
	const FCollisionQueryParams Params(ProbeTag, false);
	FVector Here = PlayerPos;
	TraceGround(PlayerPos, Here);
	const FVector Lift(0.0, 0.0, 100.0);
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Settings->StepSweepRadius);

	// 1. A step that begins with a shoulder in a wall and goes into it (the reviewer's read of E6, finding 3).
	{
		int32 Walls = 0;
		int32 TakenBefore = 0;
		int32 RefusedNow = 0;
		int32 OutTaken = 0;
		FString First;
		for (int32 Ray = 0; Ray < 24; ++Ray)
		{
			const double Angle = Ray * 2.0 * PI / 24.0;
			const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
			FHitResult Hit;
			if (!World->SweepSingleByObjectType(Hit, Here + Lift, Here + Lift + Dir * 5000.0, FQuat::Identity, Solid, Sphere, Params) || Hit.bStartPenetrating || IsLandscape(Hit))
			{
				continue;
			}
			// His chest 10 cm further than where the sphere first touched: a shoulder in the thing.
			const FVector From = Hit.Location + Dir * 10.0 - Lift;
			const FVector In = From + Dir * 60.0;
			const FVector Out = From - Dir * 60.0;
			FHitResult Line;
			if (!World->OverlapAnyTestByObjectType(From + Lift, FQuat::Identity, Solid, Sphere, Params)
				|| !World->LineTraceSingleByObjectType(Line, From + Lift, In + Lift, Solid, Params) || Line.bStartPenetrating)
			{
				continue;   // (a post's edge, a thing only grazed: not a wall's face before him)
			}
			++Walls;
			bBeforeE7 = true;
			TakenBefore += StepIsClear(From, In) ? 1 : 0;
			bBeforeE7 = false;
			RefusedNow += StepIsClear(From, In) ? 0 : 1;
			OutTaken += StepIsClear(From, Out) ? 1 : 0;
			if (First.IsEmpty())
			{
				First = FString::Printf(TEXT("%s at x=%.0f y=%.0f"), *NameOfThing(Hit), Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
			}
		}
		const bool bRight = Walls > 0 && RefusedNow == Walls && OutTaken == Walls;
		BS_E7_LINE(bRight, TEXT("BSAIExpectE7 a step into a wall: %s, at %d walls round x=%.0f y=%.0f (the first: %s) a far body with a shoulder in the wall is refused the step 60 cm further in at %d and given the step back out at %d (before E7 the step in was taken at %d)"),
			bRight ? TEXT("yes") : TEXT("NO"), Walls, Here.X, Here.Y, First.IsEmpty() ? TEXT("none") : *First, RefusedNow, OutTaken, TakenBefore);
	}

	// 2. Small tops (a cart, a table, a crate, a wall's top) and the inside of buildings, on a grid round the player:
	// no stand, no place for a body to come at or to be put at when stuck; and a way across one is not open.
	{
		int32 Points = 0;
		int32 Tops = 0;
		int32 TopsStoodBefore = 0;
		int32 TopsStoodNow = 0;
		int32 TopsGroundBefore = 0;
		int32 TopsPlaceNow = 0;
		int32 Inside = 0;
		int32 InsidePlaceNow = 0;
		int32 CrossLines = 0;
		int32 LinesOpenBefore = 0;
		int32 LinesOpenNow = 0;
		TMap<FString, int32> Things;
		const double Reach = 3000.0;
		for (double X = -Reach; X <= Reach; X += 100.0)
		{
			for (double Y = -Reach; Y <= Reach; Y += 100.0)
			{
				const FVector Point = Here + FVector(X, Y, 0.0);
				FVector Ground = Point;
				if (!TraceGround(Point, Ground))
				{
					continue;
				}
				++Points;
				FString By;
				if (IsInBuilding(Ground, By))
				{
					++Inside;
					InsidePlaceNow += IsPlaceForBody(Point) ? 1 : 0;
					continue;
				}
				FString Thing;
				if (!SmallTopAt(Ground, &Thing))
				{
					continue;
				}
				++Tops;
				++Things.FindOrAdd(Thing);
				++TopsGroundBefore;   // (TraceGround gave it: what the stuck body was put on, and where a body came)
				bBeforeE7 = true;
				TopsStoodBefore += IsClearStand(Point) ? 1 : 0;
				bBeforeE7 = false;
				TopsStoodNow += IsClearStand(Point) ? 1 : 0;
				TopsPlaceNow += IsPlaceForBody(Point) ? 1 : 0;
				// A way across it, from lower ground 160 cm before it to lower ground 160 cm behind it, east and north.
				for (int32 Axis = 0; Axis < 2; ++Axis)
				{
					const FVector Step = Axis == 0 ? FVector(160.0, 0.0, 0.0) : FVector(0.0, 160.0, 0.0);
					FVector A = Point - Step;
					FVector B = Point + Step;
					if (!TraceGround(FVector(A), A) || !TraceGround(FVector(B), B) || Ground.Z - A.Z < Settings->SmallTopRise || Ground.Z - B.Z < Settings->SmallTopRise
						|| FMath::Abs(A.Z - B.Z) > 60.0)
					{
						continue;
					}
					++CrossLines;
					FVector Last;
					bBeforeE7 = true;
					LinesOpenBefore += WayIsOpen(A, B, false, Last) ? 1 : 0;
					bBeforeE7 = false;
					LinesOpenNow += WayIsOpen(A, B, false, Last) ? 1 : 0;
				}
			}
		}
		FString List;
		Things.ValueSort([](int32 A, int32 B) { return A > B; });
		int32 Listed = 0;
		for (const TPair<FString, int32>& Entry : Things)
		{
			if (++Listed > 10)
			{
				break;
			}
			List += FString::Printf(TEXT("%s%s %d"), List.IsEmpty() ? TEXT("") : TEXT(", "), *Entry.Key, Entry.Value);
		}
		const bool bTops = TopsStoodNow == 0 && TopsPlaceNow == 0;
		BS_E7_LINE(bTops, TEXT("BSAIExpectE7 small tops: %s, of %d ground points on a grid of 1 m within 30 m of x=%.0f y=%.0f, %d lie on a small thing's top (%s): %d of them are a stand now and %d a place for a body to come or be put when stuck (before E7: %d were a stand, and all %d were ground for a body's coming and for the stuck body's put)"),
			bTops ? TEXT("yes") : TEXT("NO"), Points, Here.X, Here.Y, Tops, List.IsEmpty() ? TEXT("none here") : *List, TopsStoodNow, TopsPlaceNow, TopsStoodBefore, TopsGroundBefore);
		const bool bInside = InsidePlaceNow == 0;
		BS_E7_LINE(bInside, TEXT("BSAIExpectE7 a body's coming: %s, of the grid's %d points inside a building %d are a place for a body to come into the world at (before E7 a body that did not walk was made wherever its point lay)"),
			bInside ? TEXT("yes") : TEXT("NO"), Inside, InsidePlaceNow);
		const bool bLines = LinesOpenNow <= LinesOpenBefore;
		BS_E7_LINE(bLines, TEXT("BSAIExpectE7 ways across a small top: %s, of %d lines of 3.2 m across one %d are open to a way now (before E7: %d; a way is looked along at 60, 100 and 140 cm now, at 60 and 140 before; a thing lower than 60 cm is still not met)"),
			bLines ? TEXT("yes") : TEXT("NO"), CrossLines, LinesOpenNow, LinesOpenBefore);
	}

	// 3. The seat's front: a step that comes into it from outside is looked at like any other.
	{
		int32 Seats = 0;
		int32 SparedBefore = 0;
		int32 SparedNow = 0;
		int32 InsideSpared = 0;
		FBSAIPlayer& P = Players[0];
		const int32 SeatWas = P.Seat;
		const FVector PosWas = P.Pos;
		for (int32 Index = 0; Index < LevelSeats.Num(); ++Index)
		{
			if (FVector::Dist2D(LevelSeats[Index].Stand, Here) > 6000.0)
			{
				continue;
			}
			++Seats;
			const FVector Stand = LevelSeats[Index].Stand;
			const FVector Dir = FRotator(0.f, LevelSeats[Index].Yaw, 0.f).Vector();
			P.Seat = Index;
			P.Pos = Stand + Dir * 100.0;
			bBeforeE7 = true;
			SparedBefore += SeatFrontSpares(P, Stand + Dir * 200.0) ? 1 : 0;
			bBeforeE7 = false;
			SparedNow += SeatFrontSpares(P, Stand + Dir * 200.0) ? 1 : 0;
			P.Pos = Stand + Dir * 60.0;
			InsideSpared += SeatFrontSpares(P, Stand + Dir * 120.0) ? 1 : 0;
		}
		P.Seat = SeatWas;
		P.Pos = PosWas;
		bBeforeE7 = bWas;
		const bool bRight = Seats > 0 && SparedNow == 0 && InsideSpared == Seats;
		BS_E7_LINE(bRight, TEXT("BSAIExpectE7 the seat's front: %s, at %d seats within 60 m a far body's step from 200 to 100 cm before the seat is spared the sweep at %d (before E7: at %d, whatever stood between); a step inside its 150 cm is spared the sphere at %d and looked along with a line at the chest"),
			bRight ? TEXT("yes") : TEXT("NO"), Seats, SparedNow, SparedBefore, InsideSpared);
	}

	// 4. A follower whose straight step met a thing just after he asked his way: he does not ask again at once.
	{
		FBSAIPlayer& P = Players[0];
		const EBSAIMove MoveWas = P.Move;
		const bool bByWayWas = P.bFollowByWay;
		const double RepathWas = P.NextRepath;
		const uint8 BlocksWas = P.StepBlocks;
		const int32 BlockedWas = StepsBlocked;
		P.Move = EBSAIMove::Follow;
		P.bFollowByWay = false;
		P.NextRepath = Now + 2.0;
		bBeforeE7 = true;
		OnStepBlocked(P);
		const bool bAtOnceBefore = P.NextRepath <= Now;
		P.bFollowByWay = false;
		P.NextRepath = Now + 2.0;
		bBeforeE7 = false;
		OnStepBlocked(P);
		const bool bAtOnceNow = P.NextRepath <= Now;
		P.Move = MoveWas;
		P.bFollowByWay = bByWayWas;
		P.NextRepath = RepathWas;
		P.StepBlocks = BlocksWas;
		StepsBlocked = BlockedWas;
		bBeforeE7 = bWas;
		BS_E7_LINE(!bAtOnceNow, TEXT("BSAIExpectE7 a follower's asking: %s, one who asked his way half a second ago and meets a thing on his straight step %s (before E7: %s, a search every update while he stood at a wall)"),
			!bAtOnceNow ? TEXT("yes") : TEXT("NO"), bAtOnceNow ? TEXT("asks again at once") : TEXT("waits for his 2.5 s"), bAtOnceBefore ? TEXT("asked again at once") : TEXT("waited"));
	}
	bBeforeE7 = bWas;
}
