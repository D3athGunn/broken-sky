#pragma once

#include "CoreMinimal.h"

class UBSCombatComponent;

/**
 * The player's hero is sheltered while a loading screen hides the world or the title is up (the playtest of the
 * packaged build, 22 Nov 2026: a Furrow Boar charged and struck him twice under a 9.4 s screen, and the title was no
 * shelter). Meanwhile no creature begins a blow, a charge or a cast on him, he takes no damage and nothing begins a
 * fight with him; when the screen lifts, those already in a fight with him go on and the others start fresh.
 */
struct FBSShelter
{
	/** A loading screen (from the moment it begins to come until it begins to lift) or the title hides the world. */
	static bool IsUp(const UObject* WorldContext);
	/** Unit is the player's hero, and a loading screen or the title hides the world. */
	static bool Shelters(const UBSCombatComponent* Unit);
};
