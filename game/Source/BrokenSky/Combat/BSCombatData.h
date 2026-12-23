#pragma once

#include "CoreMinimal.h"
#include "BSCombatTypes.h"

/** A place a dead hero comes back at. */
struct FBSSafePlace
{
	FName Id;
	FString Name;
	FVector Pos = FVector::ZeroVector;
	/** Where a fallen hero stands again and the way he faces, when the place names them (places.json "stand_cm",
	 *  "stand_yaw"): before the Sixth Chair's porch, not the design's point behind the inn on the mill stream. */
	FVector Stand = FVector::ZeroVector;
	float StandYaw = 0.f;
	bool bHasStand = false;
};

/**
 * A piece's own way during a clip (anim-001: the staff drawn over the shoulder), as the animation export wrote it
 * (hero_clips.json: piece_keys): at each time from the clip's start, the piece's turn and place against its socket
 * in the hand. On a draw they run from the switch, where the hand takes it, to the hold (the last key is the socket
 * itself); on a stow from the hold to the switch, where it is let go on the back.
 */
struct FBSPieceKeys
{
	TArray<float> Times;
	TArray<FQuat> Rotations;
	TArray<FVector> Locations;
	/** The socket the keys are against (the hand's: "socket"), and the one the piece hangs from that they were made
	 *  for ("from"; Gear_BackStaff for a row written before it was, the staff's). Only a piece with both takes them. */
	FName Socket;
	FName From;

	bool IsEmpty() const { return Times.Num() == 0; }
	float First() const { return Times.Num() ? Times[0] : 0.f; }
	float Last() const { return Times.Num() ? Times.Last() : 0.f; }

	/** The piece against its socket at a time from the clip's start, between the keys (held before the first, after the last). */
	FTransform Sample(float Seconds) const
	{
		if (Times.Num() == 0)
		{
			return FTransform::Identity;
		}
		if (Seconds <= Times[0])
		{
			return FTransform(Rotations[0], Locations[0]);
		}
		for (int32 Index = 1; Index < Times.Num(); ++Index)
		{
			if (Seconds <= Times[Index])
			{
				const float Span = FMath::Max(Times[Index] - Times[Index - 1], KINDA_SMALL_NUMBER);
				const float Alpha = (Seconds - Times[Index - 1]) / Span;
				return FTransform(FQuat::Slerp(Rotations[Index - 1], Rotations[Index], Alpha).GetNormalized(),
					FMath::Lerp(Locations[Index - 1], Locations[Index], Alpha));
			}
		}
		return FTransform(Rotations.Last(), Locations.Last());
	}
};

/**
 * The numbers of combat, read once from the design's JSON in Content/BrokenSky/Data as it is written:
 * classes.json (the global cooldown, the level table, five classes with their skills), creatures.json
 * (the creature kinds with their camps) and places.json (where a dead hero comes back).
 * If a file is missing the log says so and a small set marked TEST DATA stands in.
 */
/** One body's clips as the animation export wrote them: which clip is which of the design's names, and each clip's named times. */
struct FBSBodyClips
{
	/** The design's name for a clip ("attack", "charge_tell", "root") to the clip's own ("Gore", "ChargeTell", "Graze"). */
	TMap<FName, FName> Names;
	/** A clip's length as the game plays it: a clip with a rate of its own (the demon's Stomp, 1.5) is that much shorter. */
	TMap<FName, float> Seconds;
	/** "<Clip>.<time>" to seconds from the clip's start: "Gore.hit_s", "ChargeTell.go_s". As the game plays it too. */
	TMap<FName, float> Times;
	/** How many times faster than it was made the game plays a clip ("rate" in the file); a clip not named here plays at 1. */
	TMap<FName, float> Rates;
	/** A walk's start and stop (the demon's WalkStart and WalkStop, "ground_cm" in the file): how far over the ground
	 *  the body has come by each frame of the clip, in the clip's own size, so that the feet that stand in the clip
	 *  stand on the floor. GroundFps frames a second, the first at the clip's start. */
	TMap<FName, TArray<float>> Ground;
	float GroundFps = 30.f;
	/** Beside Ground ("ground_side_cm"): how far to its right the body has gone by each frame (a stop that settles the
	 *  body to one side over its standing feet). */
	TMap<FName, TArray<float>> Side;
	/** The legs whose feet hold the floor while the body stands and walks ("feet" in the file; IBSActionAnimator::
	 *  SetStandingFeet): four bones a leg, the upper and the lower bone, the ankle and the toe joint; and the toe joint's
	 *  height while the foot stands. */
	TArray<FName> FeetBones;
	float ToeRestCm = 0.f;

	FName Clip(FName DesignName) const
	{
		const FName* Found = Names.Find(DesignName);
		return Found ? *Found : NAME_None;
	}
	float Time(FName ClipName, const TCHAR* Key, float Fallback) const
	{
		const float* Found = Times.Find(FName(*FString::Printf(TEXT("%s.%s"), *ClipName.ToString(), Key)));
		return Found ? *Found : Fallback;
	}
	float Rate(FName ClipName) const
	{
		const float* Found = Rates.Find(ClipName);
		return Found ? *Found : 1.f;
	}
};

struct BROKENSKY_API FBSCombatData
{
	float GlobalCooldown = 1.f;
	int32 MaxLevel = 10;
	/** Index 0 is the experience from level 1 to 2. */
	TArray<int32> XpToNext;
	float HealthAtLevel1 = 100.f;
	float HealthPerLevel = 20.f;
	float PowerPerLevel = 0.08f;

	/**
	 * A kill's experience by the creature's level against the killer's; classes.json levels.kill_xp. A creature above him gives
	 * 1 + KillAbovePerLevel for each level, up to KillAboveMostLevels levels; one below gives less, smoothly, and
	 * nothing from KillBelowZeroAt levels below (a "grey" creature).
	 */
	float KillAbovePerLevel = 0.1f;
	int32 KillAboveMostLevels = 5;
	float KillBelowZeroAt = 5.5f;

	/** A clip's hit moment and length in seconds, by clip name (hero_clips.json: times.hit_s, seconds; Death: times.down_s). */
	TMap<FName, float> ClipHitSeconds;
	/** A bow's clip: when the arrow is on the string and when it leaves it. */
	TMap<FName, FVector2f> ClipArrowSeconds;
	TMap<FName, float> ClipSeconds;
	/** A piece's own way through a draw or a stow (hero_clips.json: piece_keys), by clip name: DrawBack, StowBack. */
	TMap<FName, FBSPieceKeys> ClipPieceKeys;

	/** The clips of the bodies creatures walk on (mount_clips.json), by the body's name there: WarBoar, WhiteStag, RidingHorse. */
	TMap<FName, FBSBodyClips> BodyClips;

	TMap<FName, FBSAbilitySpec> Abilities;
	TMap<FName, FBSClassSpec> Classes;
	TMap<FName, FBSCreatureSpec> Creatures;
	/** The classes' skill trees by class id, and the races' own parts by race id (task skills-001). */
	TMap<FName, FBSSkillTree> Trees;
	TMap<FName, FBSRaceSpec> Races;
	TArray<FBSSafePlace> SafePlaces;
	bool bLoaded = false;
	bool bTestData = false;

	void Load();

	const FBSClassSpec* FindClass(FName Id) const { return Classes.Find(Id); }
	const FBSCreatureSpec* FindCreature(FName Id) const { return Creatures.Find(Id); }
	const FBSBodyClips* FindBodyClips(FName Body) const { return BodyClips.Find(Body); }
	const FBSAbilitySpec* FindAbility(FName Id) const { return Abilities.Find(Id); }
	const FBSSkillTree* FindTree(FName ClassId) const { return Trees.Find(ClassId); }
	/** A race by its id ("light_elf", "warpig"); "Light Elf" and "light elf" find the same. */
	const FBSRaceSpec* FindRace(FName RaceId) const;

	/** A hero's health: the level table's, with the class's bonus. */
	float HeroMaxHealth(const FBSClassSpec* Class, int32 Level) const;

	/** What a hero's skill power is multiplied by at this level. */
	float PowerScale(int32 Level) const { return 1.f + PowerPerLevel * FMath::Max(Level - 1, 0); }

	/** Experience from this level to the next; 0 at the top. */
	int32 XpForNextLevel(int32 Level) const;

	/** The share of a creature's experience a killer of HeroLevel gets for one of CreatureLevel (KillAbovePerLevel and the rest). */
	float KillExperienceShare(int32 CreatureLevel, int32 HeroLevel) const;

	/** The one-shot clip a hero's skill plays, from what the design says about it. */
	static FName ClipForSkill(const FString& Weapon, const FString& Animation, float Range, float CastTime, bool bChannel, bool bProjectile);

	/** A skill as the design writes one (classes.json, a skill node of skill_trees.json, a racial ability of races.json). */
	static FBSSkillSpec ReadSkill(const TSharedPtr<FJsonObject>& SkillObject, const FString& Weapon);

	/** What a skill does in mixed aiming with no target (its "aim.with_no_target"; by its kind of aim when it has none). */
	static EBSNoTarget ReadNoTarget(const TSharedPtr<FJsonObject>& SkillObject, EBSSkillTarget Target);

	/** Sets the fields of a skill that a design object names (a skill's "power", a rank's, a talent's "set"); returns how many. */
	static int32 SetSkillFields(FBSSkillSpec& Skill, const TSharedPtr<FJsonObject>& Set);

private:
	void LoadClasses(const FString& Path);
	void LoadCreatures(const FString& Path);
	void LoadSafePlaces(const FString& Path);
	void LoadHeroClips(const FString& Path);
	void LoadBodyClips(const FString& Path);
	void LoadTrees(const FString& Path);
	void LoadRaces(const FString& Path);
	void AddTestData();
};
