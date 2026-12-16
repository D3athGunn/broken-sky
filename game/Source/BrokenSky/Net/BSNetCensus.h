#pragma once

#include "CoreMinimal.h"

/**
 * What this server keeps for its players outside of any actor or object, counted by name (online, piece V, lane gear): a
 * long run's test reads it to see that nothing of a player who left stays behind (Net/BSNetLoadServer.cpp,
 * Tools/Online/load/README.md, "The long run").
 *
 * A system that keeps a list or a map of its players says once how many entries it has:
 *
 *     FBSNetCensus::Add(TEXT("party.players"), [](const UWorld& World) { ... return Players.Num(); });
 *
 * With nobody in the realm each count is to be what it was before anybody came. What is an actor or an object is counted
 * by its class and needs no word here. Only a dedicated server started for that read-out (-BSLoadTicks) keeps the names:
 * in any other game, and in a shipping build, Add does nothing.
 */
struct BROKENSKY_API FBSNetCensus
{
	using FCount = TFunction<int32(const UWorld&)>;

	/** Said once for each name (said again, the newer one stays). */
	static void Add(const TCHAR* Name, FCount Count);

	/** Every count now, in the names' order. */
	static TArray<TPair<FString, int32>> Read(const UWorld& World);
};
