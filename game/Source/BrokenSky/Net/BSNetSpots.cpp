#include "BSNetSpots.h"
#include "BSNetSettings.h"
#include "BrokenSky.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"

bool FBSNetSpots::FreeSpotNear(UWorld* World, const FVector& Start, float Yaw, float Radius, float HalfHeight, FVector& OutSpot, const AActor* Ignored, bool bWarn)
{
	OutSpot = Start;
	if (!World)
	{
		return false;
	}
	const UBSNetSettings* Settings = UBSNetSettings::Get();
	// A hero's capsule, a hand wider, held a little over the ground: free of the level and of every other hero.
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius + 12.f, HalfHeight);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSSpawnSpot), false);
	if (Ignored)
	{
		Params.AddIgnoredActor(Ignored);
	}
	auto IsFree = [World, &Capsule, &Params](const FVector& Middle)
	{
		return !World->OverlapBlockingTestByChannel(Middle + FVector(0.0, 0.0, 6.0), FQuat::Identity, ECC_Pawn, Capsule, Params);
	};
	if (IsFree(Start))
	{
		return true;
	}
	for (int32 Ring = 1; Ring <= Settings->SpawnRings; ++Ring)
	{
		const int32 Spots = 6 * Ring;
		for (int32 Spot = 0; Spot < Spots; ++Spot)
		{
			// The first spots are behind the start and at its sides, so that nobody appears in front of another's face.
			const float Angle = Yaw + 180.f + 360.f * Spot / Spots;
			const FVector Flat = Start + FRotator(0.f, Angle, 0.f).Vector() * (Settings->SpawnSpacing * Ring);
			FHitResult Ground;
			const FVector Top(Flat.X, Flat.Y, Start.Z + 300.0);
			const FVector Bottom(Flat.X, Flat.Y, Start.Z - HalfHeight - 500.0);
			if (!World->LineTraceSingleByObjectType(Ground, Top, Bottom, FCollisionObjectQueryParams(ECC_WorldStatic), Params) || Ground.ImpactNormal.Z < 0.7f)
			{
				continue;
			}
			const FVector Middle = Ground.ImpactPoint + FVector(0.0, 0.0, HalfHeight + 2.0);
			if (IsFree(Middle))
			{
				OutSpot = Middle;
				return true;
			}
		}
	}
	if (bWarn)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Online: no free spot within %d rings of x=%.0f y=%.0f"), Settings->SpawnRings, Start.X, Start.Y);
	}
	return false;
}
