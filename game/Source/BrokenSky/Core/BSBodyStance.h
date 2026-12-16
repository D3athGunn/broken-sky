#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * How high a body stands now, for what hangs over it: a name, an icon.
 *
 * FBSBodyTop::Now is the top of the pose of this frame: it goes down with a head that grazes or bows and up with every
 * stride, and what hung on it glided after it. Here a body has two things: its height standing (the top of its meshes in
 * the reference pose, the same at every moment), and how far its trunk is from where it is in that pose. A step, a bow, a
 * grazing head do not move the trunk; a body that sits, lies down, kneels or rides moves it and stays there.
 */
struct BROKENSKY_API FBSBodyStance
{
	/** The top of the body as it stands, over the unit's own place (its actor's Z), and how far the trunk is over (or
	 *  under) its place in the reference pose. False when the unit has no skinned body that shows. */
	static bool Of(const AActor* Unit, double& OutStanding, double& OutTrunk);
};
