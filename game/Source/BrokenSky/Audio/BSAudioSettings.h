#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSAudioSettings.generated.h"

/** The five sound classes of the game: one volume each. */
UENUM(BlueprintType)
enum class EBSAudioClass : uint8
{
	Master,
	Music,
	Ambience,
	Effects,
	Interface,
	Count UMETA(Hidden)
};

/** A mesh, material or actor whose name holds Contains sounds like Surface under a boot (grass, dirt, stone, wood). */
USTRUCT()
struct FBSSurfaceNameRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Surface")
	FString Contains;

	UPROPERTY(EditAnywhere, Config, Category = "Surface")
	FName Surface;
};

/** A gain on top of an event's own volume (audio.json), to tune one sound without writing the data again. */
USTRUCT()
struct FBSAudioEventGain
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Events")
	FName Event;

	UPROPERTY(EditAnywhere, Config, Category = "Events", meta = (ClampMin = "0"))
	float Gain = 1.f;
};

/**
 * The game's sound, as text: Config/DefaultGame.ini under [/Script/BrokenSky.BSAudioSettings].
 * Which sound belongs to which event and place is data (Content/BrokenSky/Data/audio.json, written by
 * Tools/Audio/make_audio_data.py from the sound lane's audio_map.json and the zone's data). Every level, limit
 * and time is here. Every sound is a starting value: the levels are modest on purpose.
 * Distances are centimetres, speeds centimetres a second, times seconds, angles degrees.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: Audio"))
class BROKENSKY_API UBSAudioSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBSAudioSettings();

	static const UBSAudioSettings* Get() { return GetDefault<UBSAudioSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Off: the subsystem plays nothing and counts nothing. */
	UPROPERTY(EditAnywhere, Config, Category = "Audio")
	bool bEnabled = true;

	/** The events, places and emitters, relative to the Content folder. */
	UPROPERTY(EditAnywhere, Config, Category = "Audio")
	FString DataFile = TEXT("BrokenSky/Data/audio.json");

	/** Write every triggered sound to LogBrokenSky as it happens (the one debug switch; BSAudioLog sets it in play). */
	UPROPERTY(EditAnywhere, Config, Category = "Audio")
	bool bLogEvents = false;

	// ---- The mix ----

	/** The sound mix pushed as the base mix when a level starts. */
	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundMix"))
	FSoftObjectPath SoundMix = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SMX_Default.SMX_Default"));

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundClass"))
	FSoftObjectPath MasterClass = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SCL_Master.SCL_Master"));

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundClass"))
	FSoftObjectPath MusicClass = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SCL_Music.SCL_Music"));

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundClass"))
	FSoftObjectPath AmbienceClass = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SCL_Ambience.SCL_Ambience"));

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundClass"))
	FSoftObjectPath EffectsClass = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SCL_Effects.SCL_Effects"));

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (AllowedClasses = "/Script/Engine.SoundClass"))
	FSoftObjectPath InterfaceClass = FSoftObjectPath(TEXT("/Game/BrokenSky/Audio/Mix/SCL_Interface.SCL_Interface"));

	/** The game's own level of each class, 0 to 1. The player's sliders (BSAudioUserSettings) multiply these. */
	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0", ClampMax = "1"))
	float MasterVolume = 1.f;

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0", ClampMax = "1"))
	float MusicVolume = 0.12f;

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0", ClampMax = "1"))
	float AmbienceVolume = 0.08f;

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0", ClampMax = "1"))
	float EffectsVolume = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0", ClampMax = "1"))
	float InterfaceVolume = 0.5f;

	/** How long a change of a class volume takes to arrive. */
	UPROPERTY(EditAnywhere, Config, Category = "Mix", meta = (ClampMin = "0"))
	float VolumeFadeSeconds = 0.3f;

	/** Distance is heard from the hero, direction from the camera (the classic MMO way). Off: both from the camera. */
	UPROPERTY(EditAnywhere, Config, Category = "Mix")
	bool bListenAtHero = true;

	/** Events that stay silent (weak takes nobody has listened to). They are still counted. */
	UPROPERTY(EditAnywhere, Config, Category = "Events")
	TArray<FName> MutedEvents;

	UPROPERTY(EditAnywhere, Config, Category = "Events")
	TArray<FBSAudioEventGain> EventGains;

	// ---- Steps of a hero on foot ----

	/** Where in the stride (0 to 1) a boot lands: the left at 0, the right half a stride later, in every gait. */
	UPROPERTY(EditAnywhere, Config, Category = "Steps")
	float LeftBootPhase = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Steps")
	float RightBootPhase = 0.5f;

	/** At this ground speed and above a step is a running step. */
	UPROPERTY(EditAnywhere, Config, Category = "Steps", meta = (ClampMin = "0"))
	float RunStepSpeed = 330.f;

	/** Slower than this nobody makes a step sound. */
	UPROPERTY(EditAnywhere, Config, Category = "Steps", meta = (ClampMin = "0"))
	float MinStepSpeed = 25.f;

	UPROPERTY(EditAnywhere, Config, Category = "Steps")
	FName LeftFootBone = TEXT("LeftFoot");

	UPROPERTY(EditAnywhere, Config, Category = "Steps")
	FName RightFootBone = TEXT("RightFoot");

	/** Where a boot is taken to be when the mesh has no such bone: this far to the side of the capsule's foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Steps")
	float FootSideOffset = 12.f;

	// ---- The surface under a boot or a hoof ----

	/** The trace for the ground starts this far above the boot and ends this far below it. */
	UPROPERTY(EditAnywhere, Config, Category = "Surface", meta = (ClampMin = "0"))
	float SurfaceTraceUp = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "Surface", meta = (ClampMin = "0"))
	float SurfaceTraceDown = 140.f;

	/** The engine's surface types in order: SurfaceType1 is the first name, SurfaceType2 the second, and so on. */
	UPROPERTY(EditAnywhere, Config, Category = "Surface")
	TArray<FName> SurfaceTypeNames;

	/** For ground with no physical material: the first rule whose text is in the mesh's, material's or actor's name. */
	UPROPERTY(EditAnywhere, Config, Category = "Surface")
	TArray<FBSSurfaceNameRule> SurfaceNameRules;

	// ---- Hooves ----

	/** A gait counts from this weight in the mount's mixer; below it the mount stands as far as the ear goes. */
	UPROPERTY(EditAnywhere, Config, Category = "Hooves", meta = (ClampMin = "0", ClampMax = "1"))
	float MinGaitWeight = 0.3f;

	/** Two hooves of one mount that land in the same frame sound as one fall, this much louder. */
	UPROPERTY(EditAnywhere, Config, Category = "Hooves", meta = (ClampMin = "0"))
	float MergedHoofGain = 1.15f;

	/** A landing from a jump is this much louder than a stride's fall. */
	UPROPERTY(EditAnywhere, Config, Category = "Hooves", meta = (ClampMin = "0"))
	float LandingHoofGain = 1.2f;

	/** Hoof bones by leg: left front, right front, left hind, right hind. */
	UPROPERTY(EditAnywhere, Config, Category = "Hooves")
	TArray<FName> HoofBones;

	/** Where the hooves are taken to be when the mesh has no such bones: forward and sideways of the capsule's foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Hooves")
	float HoofForwardOffset = 75.f;

	UPROPERTY(EditAnywhere, Config, Category = "Hooves")
	float HoofSideOffset = 22.f;

	// ---- Jump, landing, cloth ----

	/** A landing sounds after at least this long in the air. */
	UPROPERTY(EditAnywhere, Config, Category = "Movement", meta = (ClampMin = "0"))
	float MinAirSeconds = 0.25f;

	/** Leaving the ground faster upwards than this is a jump (walking off a ledge is not). */
	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	float JumpMinRiseSpeed = 100.f;

	/** Cloth (or armour) moves on a start from standing and on a sharp turn, no more often than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Movement", meta = (ClampMin = "0"))
	float ClothMinInterval = 2.f;

	UPROPERTY(EditAnywhere, Config, Category = "Movement", meta = (ClampMin = "0"))
	float ClothTurnRate = 300.f;

	UPROPERTY(EditAnywhere, Config, Category = "Movement", meta = (ClampMin = "0"))
	float ClothTurnMinSpeed = 200.f;

	/** Classes whose heroes wear plate: they rattle (hero.armour) where others rustle (hero.cloth). */
	UPROPERTY(EditAnywhere, Config, Category = "Movement")
	TArray<FName> PlateClasses;

	// ---- The mount's voice ----

	/** Getting on sounds this long after the mount appears. */
	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "0"))
	float GetOnDelay = 0.2f;

	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "0"))
	float WhinnyDelay = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "0", ClampMax = "1"))
	float WhinnyChance = 0.3333f;

	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "1"))
	float SnortMinSeconds = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "1"))
	float SnortMaxSeconds = 45.f;

	/** A mount snorts standing or walking: slower than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Mount", meta = (ClampMin = "0"))
	float SnortMaxSpeed = 260.f;

	/** Mounts with a horse's voice (snort, whinny). */
	UPROPERTY(EditAnywhere, Config, Category = "Mount")
	TArray<FName> HorseMountIds;

	// ---- AI players ----

	/** AI players nearer than this to the player's hero make steps; further away they are silent. */
	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	float AIStepRadius = 3200.f;

	/** The same for hooves and the mount's voice. */
	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	float AIMountRadius = 4000.f;

	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0", ClampMax = "1"))
	float AIVolumeScale = 0.7f;

	/** How often the list of AI players in earshot is made again. */
	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0.05"))
	float AIRefreshSeconds = 0.25f;

	/** Hard limits on AI players' voices sounding at once. The player's own sounds always play. */
	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	int32 MaxAIStepVoices = 4;

	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	int32 MaxAIHoofVoices = 4;

	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	int32 MaxAIOtherVoices = 3;

	// ---- Creatures ----

	/** Creatures on a mount's skeleton (boar, sheep, stag) make hoof falls, and a rush's tell is heard. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures")
	bool bCreatures = true;

	/** Creatures nearer than this to the player's hero are heard; further away they are silent. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0"))
	float CreatureRadius = 4000.f;

	/** A howl (wolf-001) is heard from this far, past CreatureRadius: its own attenuation fades it out by then. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm"))
	float HowlRadius = 26500.f;

	/** At most this many howls sound at once in the whole world; one more is dropped. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1", ClampMax = "4"))
	int32 HowlsAtOnce = 2;

	/** ... the next beginning at least this long after the last ... */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float HowlGapSeconds = 1.5f;

	/** ... and a howl counted as sounding for this long after it began (the takes are 4.6 to 4.8 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0.5", Units = "s"))
	float HowlHeardSeconds = 4.8f;

	/** A creature in its rush lands its hooves this much louder than in a plain run. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0"))
	float RushHoofGain = 1.4f;

	// ---- Fights ----

	/** Blows, misses, shots and the voices of creatures that are struck or die (combat's OnHit, OnMiss, OnUnitDied). */
	UPROPERTY(EditAnywhere, Config, Category = "Fights")
	bool bCombat = true;

	/** A fight the player's hero is not part of is heard nearer than this to him; further away it is silent. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float CombatRadius = 4000.f;

	/** Hard limit on the fight sounds of others (AI players' blows, creatures' voices) sounding at once. The player's own blows and the blows he takes always play. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	int32 MaxAICombatVoices = 4;

	/** Blows that land within this long of each other (a cone, a ring) count as landing together ... */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float SameBlowSeconds = 0.06f;

	/** ... and of those only this many sound. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "1"))
	int32 MaxBlowsTogether = 2;

	/** A critical blow lands this much louder, and combat.crit sounds on top of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float CriticalGain = 1.2f;

	/** A creature that is struck cries out at most this often ... */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float HurtVoiceSeconds = 1.4f;

	/** ... and then only this often by chance: a fight is blows first, voices second. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0", ClampMax = "1"))
	float HurtVoiceChance = 0.7f;

	/** Another's skill sound (sfx-001) further than this from the listener is its far version: SkillFarGain as loud and
	 *  cut after SkillFarSeconds with a fade of SkillFarFadeSeconds, so a crowd's skills far off stay a murmur. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float SkillFarFrom = 1500.f;

	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float SkillFarGain = 0.6f;

	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0.05"))
	float SkillFarSeconds = 0.45f;

	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0.02"))
	float SkillFarFadeSeconds = 0.15f;

	/** A cast's own sound fades over this when the cast ends (its release takes over) ... */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0.02"))
	float CastEndFadeSeconds = 0.12f;

	/** ... and over this when it is broken. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0.02"))
	float CastBrokenFadeSeconds = 0.25f;

	/** The voices of creatures in a fight the player is not part of are this much quieter. */
	UPROPERTY(EditAnywhere, Config, Category = "Fights", meta = (ClampMin = "0"))
	float OthersVoiceGain = 0.7f;

	// ---- The glider ----

	/** The wind in the wing of the player's hero: a loop whose level and pitch follow GetAirSpeed (glider.wind, "by_speed"). */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	bool bGlideWind = true;

	/** The wind follows a change of speed over about this long (no zipper in a dive's first moment). */
	UPROPERTY(EditAnywhere, Config, Category = "Glider", meta = (ClampMin = "0.01"))
	float GlideWindFollowSeconds = 0.35f;

	/** A landing this soon after a glide's own landing is the glider's (glider.land), not a jump's (hero.land). */
	UPROPERTY(EditAnywhere, Config, Category = "Glider", meta = (ClampMin = "0"))
	float GlideLandSeconds = 0.6f;

	// ---- Water ----

	/**
	 * Wading steps, splashes and strokes, from the water's own events (UBSMoveSubsystem::OnWaterEvent). The four sound
	 * names of BSMoveSettings stay empty: named there too, each splash would sound twice.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	bool bWater = true;

	/** A step or a hoof fall in water deeper than this is one in water (the surface "water") ... */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0"))
	float WadeDepth = 8.f;

	/** ... and from this depth it is a wade (the surface "waterdeep"). */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0"))
	float DeepWadeDepth = 40.f;

	/** A splash of strength 0 and a stroke at no speed are played at this share of their level; at strength 1, in full. */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", ClampMax = "1"))
	float WaterQuietGain = 0.55f;

	/** A sound played by name for a hero who is not the player's (PlayEventAt: a wing opening) is heard nearer than this. */
	UPROPERTY(EditAnywhere, Config, Category = "AI Players", meta = (ClampMin = "0"))
	float AIEventRadius = 4000.f;

	// ---- Ambience ----

	/** Beds by place and the sounds that come from a place. */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience")
	bool bAmbience = true;

	/**
	 * The emitters (the fall, the stream, the wheel, the fountain) are places of the zone: they sound only on a
	 * level whose name holds one of these words. Beds and music follow the place on every level (a test level is
	 * the default place).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience")
	TArray<FString> EmitterMaps;

	/**
	 * A gain on every emitter, on top of its own volume in the data: a sound that comes from a place stands out of
	 * the place's bed when the hero is at it. Measured at 1: a fountain 3.5 m away added 1.6 dB to the bed.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience", meta = (ClampMin = "0"))
	float EmitterVolumeScale = 2.5f;

	/** A bed gives way to the next over this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience", meta = (ClampMin = "0.05"))
	float BedCrossfadeSeconds = 3.f;

	/** The hero must be in a place this long before its bed takes over (no flutter on a border). */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience", meta = (ClampMin = "0"))
	float BedHoldSeconds = 1.f;

	/** How often the place and the emitters are worked out. */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience", meta = (ClampMin = "0.02"))
	float AmbienceRefreshSeconds = 0.1f;

	/** An emitter starts when the hero is inside its reach (inner plus falloff) and stops beyond this share of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience", meta = (ClampMin = "1"))
	float EmitterStopShare = 1.1f;

	/** Level of an emitter at the end of its falloff, in decibels (the engine's natural sound curve). */
	UPROPERTY(EditAnywhere, Config, Category = "Ambience")
	float EmitterFloorDb = -60.f;

	// ---- Music ----

	/** One theme by place, with silences between. */
	UPROPERTY(EditAnywhere, Config, Category = "Music")
	bool bMusic = true;

	/** The first theme starts this long after the level. */
	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicFirstDelay = 4.f;

	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicFadeInSeconds = 1.5f;

	/** The slow fade when the place changes under a playing theme. */
	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0.05"))
	float MusicFadeOutSeconds = 6.f;

	/** Silence (the bed alone) after a theme ended by itself, before it plays again. */
	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicPauseMinSeconds = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicPauseMaxSeconds = 40.f;

	/** Silence after a theme was faded out for a new place, before the new place's theme. */
	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicChangeGapMinSeconds = 4.f;

	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicChangeGapMaxSeconds = 8.f;

	/** The hero must be in a new place this long before the music follows (a ride across a corner changes nothing). */
	UPROPERTY(EditAnywhere, Config, Category = "Music", meta = (ClampMin = "0"))
	float MusicHoldSeconds = 8.f;
};

/**
 * The player's own sliders, kept per machine in GameUserSettings.ini: 0 to 1 on top of the game's levels, and a
 * mute per class. The settings menu reads and writes them through BSAudioSubsystem.
 */
UCLASS(Config = GameUserSettings)
class BROKENSKY_API UBSAudioUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UBSAudioUserSettings* Get() { return GetMutableDefault<UBSAudioUserSettings>(); }

	UPROPERTY(Config)
	float Master = 1.f;

	UPROPERTY(Config)
	float Music = 1.f;

	UPROPERTY(Config)
	float Ambience = 1.f;

	UPROPERTY(Config)
	float Effects = 1.f;

	UPROPERTY(Config)
	float Interface = 1.f;

	UPROPERTY(Config)
	bool bMuteMaster = false;

	UPROPERTY(Config)
	bool bMuteMusic = false;

	UPROPERTY(Config)
	bool bMuteAmbience = false;

	UPROPERTY(Config)
	bool bMuteEffects = false;

	UPROPERTY(Config)
	bool bMuteInterface = false;

	float& Slider(EBSAudioClass Class);
	bool& Mute(EBSAudioClass Class);
};
