#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Online: where a hero is put among other heroes (a join, standing up again after a death). */
struct BROKENSKY_API FBSNetSpots
{
	/** The first spot round Start where a capsule of that size stands free of the level and of every other pawn, on
	 *  ground one can walk on: Start itself if it is free, then rings of UBSNetSettings::SpawnSpacing (SpawnRings of
	 *  them), the first spots behind Start's yaw and at its sides. True with the spot in OutSpot; false (with a warning,
	 *  OutSpot = Start; bWarn false: no warning, the caller says it) if none is free. Ignored is left out of the test (the
	 *  hero who is being put there). */
	static bool FreeSpotNear(UWorld* World, const FVector& Start, float Yaw, float Radius, float HalfHeight, FVector& OutSpot, const AActor* Ignored = nullptr, bool bWarn = true);
};
