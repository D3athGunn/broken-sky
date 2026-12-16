// The level's sun, wherever it lives (light-look-001, 10 Dec 2026).
//
// The game has one light: a fixed time of day and one weather, the sky and its sun placed in L_Zone. That sun is a
// directional light component on the sky's own actor, not a directional light actor, so code that looked for an
// ADirectionalLight found nothing. Find it here: the sun of the placed sky (ABSSky) first, else the directional light
// the sky atmosphere takes as its first sun (a level with a sun actor of its own, the test level). Nothing may turn it:
// the time of day is fixed (knowledge/light.md).
#pragma once

#include "CoreMinimal.h"

class ABSSky;
class UDirectionalLightComponent;
class UWorld;

namespace BSSun
{
	/** The world's placed sky (the first ABSSky); null in a level without one. */
	BROKENSKY_API ABSSky* Sky(const UWorld* World);

	/** The world's sun: the placed sky's sun, else the visible directional light used as the atmosphere's sun 0 (a lit
	 *  one before a dark one); null when there is none. */
	BROKENSKY_API UDirectionalLightComponent* Find(const UWorld* World);

	/** How high the sun stands, in degrees above the horizon; 90 (day) when the world has no sun. */
	BROKENSKY_API float Degrees(const UWorld* World);

	/** The way the sun's light travels (a unit vector pointing down from the sun); zero when the world has no sun. */
	BROKENSKY_API FVector Way(const UWorld* World);

	/** Whether the world's light is the fixed light: a sky is placed, and the sun is its own, lights the world and stands
	 *  where the sky's fixed time puts it (within half a degree) with its own light. OutWhy says what is not so (the dev
	 *  tools' check "sun fixed"). */
	BROKENSKY_API bool IsAsPlaced(const UWorld* World, FString& OutWhy);
}
