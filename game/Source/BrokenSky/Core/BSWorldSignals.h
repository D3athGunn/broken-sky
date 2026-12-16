#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * Signals between the game's systems that must not know each other's classes (lane light, task light-006, 4 Dec 2026).
 * A system that changes something others draw from says so here; a system that cares listens. Neither includes the
 * other's header, and nothing is cast.
 */
struct BROKENSKY_API FBSWorldSignals
{
	/**
	 * A placed thing now shows another mesh (a quest's lamp lit, a beacon burning, a thing spent): said only when the
	 * mesh did change, with the mesh it showed before. The quests' objects say it (ABSQuestObject); the lanterns' lights
	 * listen (UBSLanternSubsystem) and, when the mesh before or now is a lantern's, look at the zone again, so a lamp that
	 * a quest lights gives its light at once.
	 */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FShownMeshChanged, UStaticMeshComponent* /*Component*/, const UStaticMesh* /*Was*/);
	static FShownMeshChanged ShownMeshChanged;
};
