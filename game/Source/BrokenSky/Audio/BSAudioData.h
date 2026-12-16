#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

/** One sound event of the game (hero.step, mount.appear, ui.click): which asset, how loud, how much the pitch strays. */
struct FBSAudioEventDef
{
	FName Id;

	/** The one sound of an event that has one. */
	FSoftObjectPath Sound;

	/** Sounds by surface and gait, keyed "dirt.run" (steps and hoof falls). */
	TMap<FName, FSoftObjectPath> Variants;

	/** The surface used where the ground's own has no sound in Variants. */
	FName FallbackSurface;

	/** A surface played as another (hooves have no wood: they take stone). */
	TMap<FName, FName> SurfaceAliases;

	float Volume = 1.f;
	float PitchMin = 1.f;
	float PitchMax = 1.f;

	/** A weak take by the sound lane's own notes: imported and played unless the settings mute it. */
	bool bWeak = false;

	/** "also": an event that sounds with this one (the body's thud under a sword's steel). Played by the fights. */
	FName Also;

	/**
	 * "limit" with a "kind" (sfx-001): sounds of one kind (skill swings, skill hits, casts, shots in flight) are held to
	 * AtOnce at a time, the player's own and others' counted apart, and a second does not start within StartGap of the
	 * last. A "limit" without a kind is the event's own code's rule (the wolf's howl) and is not read here.
	 */
	FName Kind;
	int32 AtOnce = 0;
	float StartGap = 0.f;

	/** "lead_s": seconds from the sound's start to its loudest moment. A swing is started that long before its blow. */
	float Lead = 0.f;

	/** A loop (the glider's wind): it sounds while something lasts, and fades in and out over FadeSeconds. */
	bool bLoop = false;
	float FadeSeconds = 0.4f;

	/**
	 * "by_speed": the loop's level and pitch follow a speed, from SpeedMin (played at SpeedVolume.X and SpeedPitch.X)
	 * to SpeedMax (at .Y). SpeedMax 0: no such rule.
	 */
	float SpeedMin = 0.f;
	float SpeedMax = 0.f;
	FVector2f SpeedVolume = FVector2f(1.f, 1.f);
	FVector2f SpeedPitch = FVector2f(1.f, 1.f);
};

/** A closed outline on the map, world centimetres; a hero within Grow of it counts as inside. */
struct FBSAudioRegion
{
	FName Name;
	TArray<FVector2D> Polygon;
	float Grow = 0.f;
	FBox2D Bounds = FBox2D(ForceInit);

	bool Contains(const FVector2D& Point) const;
};

/** A place of the zone as the ear knows it: its bed, its music, where it is. A place with no region is the default. */
struct FBSAudioPlace
{
	FName Id;
	FSoftObjectPath Bed;
	FSoftObjectPath Music;
	TArray<FBSAudioRegion> Regions;

	bool Contains(const FVector2D& Point) const;
};

/** A sound that comes from a place: a point, or a line it follows the listener along (a stream, a waterfall). */
struct FBSAudioEmitter
{
	FName Id;
	FSoftObjectPath Sound;
	float Volume = 1.f;
	float Pitch = 1.f;
	/** Full level within Inner of the nearest point; it falls off over Falloff beyond that. */
	float Inner = 400.f;
	float Falloff = 3000.f;
	TArray<FVector> Points;
	FBox Bounds = FBox(ForceInit);

	/** The point of the emitter nearest to From. */
	FVector Nearest(const FVector& From) const;
};

/** Where in a mount's stride (0 to 1) each hoof lands, per gait: left front, right front, left hind, right hind. */
struct FBSMountHoofTimes
{
	TMap<FName, TArray<float>> GaitPhases;

	/** After a jump the hind hooves land this long after the front ones. */
	float LandHindDelay = 0.08f;

	/** Seconds into a creature's tell (the ChargeTell clip) at which it paws the ground. */
	TArray<float> TellPaws;
};

/** Everything the sound of the game is told by data: Content/BrokenSky/Data/audio.json and mount_clips.json. */
struct FBSAudioData
{
	TMap<FName, FBSAudioEventDef> Events;
	TArray<FBSAudioPlace> Places;
	FName DefaultPlace;
	TArray<FBSAudioEmitter> Emitters;
	TMap<FName, FBSMountHoofTimes> Mounts;

	/** "weapons": what a class's blow sounds like (cl_knight: blade), and a skill's where it differs: combat.hit.<word>. */
	TMap<FName, FName> Weapons;

	/** "creature_voices": whose voice a creature kind has (cr_furrow_boar: boar): creature.hurt.<word>, creature.death.<word>. */
	TMap<FName, FName> CreatureVoices;

	/** "skill_sounds" (sfx-001): a skill's or an ability's event for each of its moments (begin, cast, swing, burst,
	 *  release, travel, hit, miss, heal, ground, ground_loop, root, root_end): BSAudioSkills.cpp. */
	TMap<FName, TMap<FName, FName>> SkillSounds;

	/** "state_sounds": guard_block, ward_hit, ward_break, stun, root, root_end, slow: the event of each. */
	TMap<FName, FName> StateSounds;

	/** "struck_by_class", "struck_by_creature": what a blow on such a unit sounds like on top of the blow (plate, stone). */
	TMap<FName, FName> StruckByClass;
	TMap<FName, FName> StruckByCreature;

	FString Status;
	FString Written;

	/** Reads both files. False, with the reason, when audio.json cannot be read; a missing mount file only warns. */
	bool Load(const FString& AudioFile, const FString& MountClipsFile, FString& OutProblem, TArray<FString>& OutWarnings);

	const FBSAudioPlace* FindPlace(FName Id) const;

	/** The place a point of the map is in: the first with a region around it, else the default place. */
	const FBSAudioPlace* PlaceAt(const FVector2D& Point) const;
};
