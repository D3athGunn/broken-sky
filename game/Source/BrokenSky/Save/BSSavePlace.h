#pragma once

#include "CoreMinimal.h"

class ACharacter;

/**
 * Where a hero who was saved at a place stands when he comes back: the world may have changed under it, and some places
 * nobody could ever leave. Single player's save and a realm server's record (UBSHeroWaySubsystem) ask the same.
 */
struct FBSSavePlace
{
	/** Where his feet stand now. */
	FVector Ground = FVector::ZeroVector;
	/** No place to stand and none near it (under the world, inside rock): the village he has found, once the villages are
	 *  read (UBSReturnSubsystem::PutAtVillage with From and Why). Ground says nothing then. */
	bool bVillage = false;
	/** It lies in a known trap: he stands there and is watched (UBSReturnSubsystem::WatchLoadedInTrap). */
	bool bTrap = false;
	FVector From = FVector::ZeroVector;
	FString Why;

	/** Saved: his feet. The hero's body gives its size, and is no obstacle to himself. Nothing is moved. */
	static FBSSavePlace Find(const UWorld* World, const ACharacter* Hero, const FString& Name, const FVector& Saved);
	/** Puts him there on his feet, facing so. */
	static void Stand(ACharacter* Hero, const FVector& Ground, float Yaw);
};
