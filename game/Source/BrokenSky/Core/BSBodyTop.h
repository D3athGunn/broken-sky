#pragma once

#include "CoreMinimal.h"

class AActor;
class USkeletalMeshComponent;

/**
 * Where the top of a body is: of a hero, a person of the world or a creature, whatever its race and size.
 *
 * The name plates hang on it. Until then each system put its plate a fixed way over its capsule's top, and a capsule is
 * not a head: the same capsule holds a short body and a tall one.
 *
 * A body's top is the top of its meshes' own bounds in the reference pose: the crown of the head with its hair or
 * horns, not a bone inside the skull. Only engine classes are asked, so every system may use it.
 */
struct BROKENSKY_API FBSBodyTop
{
	/** The top of the body as it stands in its reference pose, in world Z: it does not move with an animation.
	 *  False when the actor has no skinned mesh that shows. */
	static bool Standing(const AActor* Unit, double& OutTopZ);

	/** The top of the body in the pose it has now, in world Z: its highest bone (an arm from the elbow down does not
	 *  count: a hand held up is not the body's top), and over it the crown that its
	 *  meshes have over that bone in the reference pose. For checks, and for a body that sits or lies. */
	static bool Now(const AActor* Unit, double& OutTopZ);

	/** The body's leading skinned mesh: a character's own, else the first that shows. */
	static const USkeletalMeshComponent* LeaderOf(const AActor* Unit);
};
