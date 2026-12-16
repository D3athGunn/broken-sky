#pragma once

#include "CoreMinimal.h"

/**
 * The shared death clip's fixes (pig-fall-002). Every hero dies with one clip, A_Hero_Death: he turns, kneels and falls
 * forward onto his left side, the left forearm under his chest and the right fist before his face. What he holds went
 * with his arms: the shield and the bow into the ground and the body, the staff through the head, and on the War Pigs
 * their own hands through their snouts. The clip stays as it is; a hero who holds such a piece has the arm that holds it
 * turned a little more while he falls, lies and stands up again, as the set for that arm says.
 *
 * Content/BrokenSky/Data/death_fix.json, written by Tools/Heroes/death_fix.py from assets/heroes/death_fix.json, where
 * the turns were found and measured in Blender on all twelve bodies (assets/heroes/scripts/bl_fall.py, fall_fix.py).
 * A set turns some bones of one arm: keys of seconds into the clip and a turn in the bone's own axes as Unreal has them
 * (a quaternion: x, y, z, w), laid after the clip's own turn of the bone, every half frame of the clip (1/60 s). Between
 * two keys the turn goes evenly (slerp); before the first key it is the first's, after the last the last's.
 *
 * Each arm takes the first set in the file that fits the hero: its race and sex (if it names them) and the socket of a
 * piece he has drawn (if it names one; a set without a socket fits whatever he holds on that side).
 *
 * A set for the whole body ("side": "Body") lifts it: the War Pigs are broader than the body the clip was made on, and
 * as they lie the clip puts them deep in the floor. Keys of seconds into the clip and centimetres up, eased between
 * (smoothstep, as Blender measured them), laid on the Hips in the mesh's space after the clip's own place.
 */
enum class EBSDeathFixPart : uint8
{
	Left,
	Right,
	Body
};

struct FBSDeathFixBone
{
	FName Bone;
	TArray<float> Seconds;
	TArray<FQuat4f> Turns;

	/** The turn at a time into the clip. */
	FQuat TurnAt(float Time) const;
};

struct FBSDeathFixSet
{
	FName Name;
	/** The arm it turns, or the whole body. */
	EBSDeathFixPart Part = EBSDeathFixPart::Left;
	/** For a hero with a piece drawn on this socket; None: whatever he holds on that side. */
	FName Socket;
	/** For this race only (None: every race), and this sex: -1 both, 0 men, 1 women. */
	FName Race;
	int32 Female = -1;
	TArray<FBSDeathFixBone> Bones;

	/** The body's lift: seconds into the clip and centimetres up (none: no keys). */
	TArray<float> LiftSeconds;
	TArray<float> LiftCm;

	/** The lift at a time into the clip, centimetres: eased between the keys, held at the ends. */
	float LiftAt(float Time) const;
};

namespace BSDeathFix
{
	/** The sets, read once (a missing or broken file: none, said once in the log). */
	BROKENSKY_API const TArray<FBSDeathFixSet>& Sets();

	/** The set for one arm of a hero, or for his whole body, or null. Race as the hero's identity has it ("warpig" and "War Pig", "light elf"
	 *  and "light_elf" are taken alike); Drawn: the sockets his drawn pieces sit on now. */
	BROKENSKY_API const FBSDeathFixSet* Find(EBSDeathFixPart Part, FName Race, bool bFemale, const TArray<FName>& Drawn);
}
