#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSAudioData.h"
#include "BSAudioSettings.h"
#include "BSCombatTypes.h"
#include "BSMountComponent.h"
#include "BSAudioSubsystem.generated.h"

class ABSCreature;
class ABSHeroCharacter;
class ACharacter;
class UBSGlideComponent;
struct FBSGlideReport;
struct FBSWaterReport;
class UAudioComponent;
class USceneComponent;
struct FBSAnimGait;
class USoundBase;
class USoundClass;
class USoundMix;

/** Voices are counted in groups, so a crowd's steps cannot crowd out everything else. */
enum class EBSVoiceGroup : uint8
{
	Steps,
	Hooves,
	Other,
	Interface,
	/** Blows, misses, shots and the voices of creatures in a fight. */
	Combat,
	Count
};

/** One sound to play: the event, what it is played on and where. */
struct FBSSoundRequest
{
	FName Event;
	/** For steps and hoof falls: grass, dirt, stone or wood, and walk, run or gallop. */
	FName Surface;
	FName Gait;
	FVector Location = FVector::ZeroVector;
	/** True for sounds with no place (the interface). */
	bool b2D = false;
	TWeakObjectPtr<const AActor> Owner;
	/** The player's own sound: it is never dropped by a limit. */
	bool bPlayer = true;
	/** A creature's sound: counted as creature.<event>, under the limits of the AI players' voices. */
	bool bCreature = false;
	/** Not dropped by a limit though it is not the player's (the tell of a rush must be heard). */
	bool bNoLimit = false;
	float Gain = 1.f;
	EBSVoiceGroup Group = EBSVoiceGroup::Other;

	// Skills (sfx-001).
	/** Carried by this (a shot in flight, the user's body): the sound moves with it and ends with it. */
	TWeakObjectPtr<USceneComponent> AttachTo;
	/** The unit whose skill it is, and the skill: a broken cast drops the swing that waits for its blow. */
	TWeakObjectPtr<const UBSCombatComponent> Unit;
	FName Skill;
	/** A cast's own sound: faded when the cast ends (sooner when it is broken), or after HoldSeconds. */
	bool bCast = false;
	/** Held this long, then faded (a cast, a circle's loop). 0: plays out. */
	float HoldSeconds = 0.f;
	/** Another's sound far off: faded after this many seconds (its shorter version). 0: plays out. */
	float CutAfter = 0.f;
	bool bFar = false;
};

/** A sound that waits for its moment (the hind hooves after a jump, the whinny after the mount appeared). */
struct FBSPendingSound
{
	double Time = 0.0;
	FBSSoundRequest Request;
	/** Played where its owner is by then, not where it was asked for. */
	bool bAtOwner = true;
};

/** A one-shot taken to be sounding until End: the count behind the voice limits and the status line. */
struct FBSVoice
{
	double End = 0.0;
	EBSVoiceGroup Group = EBSVoiceGroup::Other;
	bool bPlayer = true;
	/** The event's limit kind (sfx-001), and when it began. */
	FName Kind;
	double Start = 0.0;
	/**
	 * The component it plays on, where it has one: its voice is given back when that stops or is gone, not at the end its
	 * length foretold (the judge's second read, 6 Dec 2026: a cast faded early kept its voice and could silence the next).
	 */
	TWeakObjectPtr<UAudioComponent> Component;
	bool bOnComponent = false;
};

/** A sound the subsystem fades at its moment (sfx-001): a cast's, a circle's loop, a far one cut short. */
struct FBSHeldSound
{
	TWeakObjectPtr<UAudioComponent> Component;
	TWeakObjectPtr<const UBSCombatComponent> Unit;
	FName Skill;
	bool bCast = false;
	double FadeAt = 0.0;
	float Fade = 0.1f;
};

/** What the ear remembers of a unit's states between frames (sfx-001): which began, how much ward is left, when struck. */
struct FBSSoundStateWatch
{
	uint8 Bits = 0;
	float Absorb = 0.f;
	double StruckAt = -100.0;
	/** The last skill used at this unit that lays a hold with a sound of its own, when and by whom; the hold it laid. */
	FName RootSkill;
	double RootSkillAt = -100.0;
	TWeakObjectPtr<const UBSCombatComponent> RootBy;
	FName HoldSkill;
	TWeakObjectPtr<const UBSCombatComponent> HoldBy;
	/** Who struck it last: a ward's answer to his blow is his own sound and is heard as near as he is (the judge, 6 Dec 2026). */
	TWeakObjectPtr<const UBSCombatComponent> StruckBy;
};

/**
 * A boot or a mount's feet came down: said at the very moment their sound is asked for, whether or not a voice is free
 * for it. The effects hang their dust and their splashes on it (UBSAudioSubsystem::OnFootfall), so puff and thud agree.
 */
struct FBSFootfall
{
	TWeakObjectPtr<const ABSHeroCharacter> Hero;
	bool bPlayer = false;
	/** A mount's feet; else a hero's boot. */
	bool bMount = false;
	/** grass, dirt, stone, wood, water, waterdeep: what the sound is played on. */
	FName Surface;
	FName Gait;
	/** Where each foot that came down in this frame is, at the height of the ground under the body. */
	int32 Num = 0;
	FVector Places[4] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
};

DECLARE_MULTICAST_DELEGATE_OneParam(FBSFootfallEvent, const FBSFootfall& /*Fall*/);

/** What the ear remembers of one hero between frames. */
struct FBSHeroSounds
{
	TWeakObjectPtr<ABSHeroCharacter> Hero;
	bool bPlayer = false;
	bool bSeen = false;
	float Distance = 0.f;

	// On foot.
	float LastPhase = -1.f;
	float LastIdleWeight = 1.f;
	bool bWasInAir = false;
	float AirSeconds = 0.f;
	double NextCloth = 0.0;

	// Mounted.
	EBSMountState LastMountState = EBSMountState::OnFoot;
	float LastMountPhase = -1.f;
	FName LastGait;
	bool bMountWasInAir = false;
	float MountAirSeconds = 0.f;
	double NextSnort = 0.0;
};

/** What the ear remembers of one creature between frames. */
struct FBSCreatureSounds
{
	TWeakObjectPtr<ABSCreature> Creature;
	bool bSeen = false;
	float Distance = 0.f;
	/** The clip set of its body in mount_clips.json (WarBoar, WhiteStag); none for a body with no skeleton. */
	FName Clips;
	float LastPhase = -1.f;
	uint8 LastRush = 0;
	float TellSeconds = 0.f;
	int32 NextPaw = 0;
	bool bWasDead = false;
	/** Its state at the last look (wolf-001: the growl as it warns or turns on someone). */
	uint8 LastState = 0;
};

/** A loop the subsystem holds: a bed, an emitter or the music. Its level eases to Target; at nothing it stops. */
struct FBSAudioLoop
{
	FName Id;
	FSoftObjectPath Sound;
	/** 0 to 1, eased; the component's volume is Level times the square root of it (an equal-power fade). */
	float Gain = 0.f;
	float Target = 0.f;
	float Level = 1.f;
	float Pitch = 1.f;
	/** Seconds a full fade takes. */
	float FadeSeconds = 3.f;
	bool bSounding = false;
	float SentVolume = -1.f;
	double StartedAt = 0.0;
	float StartOffset = 0.f;
	float Length = 0.f;

	// Emitters only.
	int32 Emitter = INDEX_NONE;
	float Distance = 0.f;
	FVector At = FVector::ZeroVector;
};

enum class EBSMusicState : uint8
{
	/** Silence: the next theme starts at MusicNextStart. */
	Waiting,
	Playing,
	/** The place changed under a theme: it fades, then waits. */
	FadingOut
};

/**
 * The sound of the game. One per world; nothing else plays a sound.
 *
 *  - The mix: pushes the base sound mix when a level starts and holds one volume per class (the game's level in
 *    BSAudioSettings times the player's slider in BSAudioUserSettings).
 *  - Steps and hooves: read from the stride's phase of the animation mixers (BSHeroAnimInstance, BSMountAnimInstance),
 *    never from a timer; the surface comes from a trace under the boot or the hoof. The player's hero and the
 *    AI players in earshot, with a hard limit on the AI players' voices.
 *  - Jump, landing, cloth, the mount's own sounds.
 *  - Ambience: one bed by the place the hero is in, cross-faded, and emitters that come from a place (the great
 *    fall, the mill stream, the wheel, the fountain).
 *  - Music: one theme by place, silences between, a slow fade when the place changes.
 *  - Fights: a blow by the weapon of whoever strikes, a critical one, a miss, a shot, the blow the hero takes, and
 *    the voice of a creature that is struck or dies: at the moment combat says the blow landed (OnHit), never at
 *    the key.
 *  - The glider: the wind in the wing as a loop by GetAirSpeed, a landing of its own.
 *  - Water: steps and hoof falls in it by its depth, a splash going in (a big one out of the air), drips coming
 *    out, a swimmer's strokes.
 *  - The interface: PlayInterfaceSound(this, "click").
 *
 * Every sound that is asked for is counted whether or not the machine can play it (tests run with -nosound):
 * BSAudioStatus prints the counters and what sounds now, BSAudioExpect checks a counter, BSAudioRecord writes the
 * game's own output to a WAV (Tools/Audio/measure_wav.py reads it). Commands: BSAudioCheats.
 */
UCLASS()
class BROKENSKY_API UBSAudioSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSAudioSubsystem* Get(const UObject* WorldContext);

	// UWorldSubsystem
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ------------------------------------------------------------------ what other systems call

	/**
	 * An interface sound by name: click, hover, window_open, window_close, quest_accepted, quest_done, level_up,
	 * error, coins, chat_tick, enter_world (the ui.* events of audio.json). Safe to call with no world or no sound.
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio", meta = (WorldContext = "WorldContext"))
	static void PlayInterfaceSound(const UObject* WorldContext, FName Name);

	/** Any event at a place in the world (mount.appear, glider.open, ...). False if nothing was played. */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	bool PlayEventAt(FName Event, FVector Location);

	/** An event at an actor, who it belongs to known by the actor and not guessed by the place: the player's own hero's always
	 *  plays, another's only near (a rune stone's blessing on another hero who stands beside the player). False if not played. */
	bool PlayEventFrom(FName Event, const AActor* Who);

	/** The player's slider for a class, 0 to 1, on top of the game's own level. */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetUserVolume(EBSAudioClass Class, float Volume);

	UFUNCTION(BlueprintPure, Category = "Audio")
	float GetUserVolume(EBSAudioClass Class) const;

	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetMuted(EBSAudioClass Class, bool bMuted);

	UFUNCTION(BlueprintPure, Category = "Audio")
	bool IsMuted(EBSAudioClass Class) const;

	/** Write the sliders and mutes to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SaveUserVolumes();

	/** What the class is played at now: the game's level times the slider, nothing when muted. The master is not in it. */
	UFUNCTION(BlueprintPure, Category = "Audio")
	float GetClassVolume(EBSAudioClass Class) const;

	/**
	 * Hold the music of a place whatever place the hero is in: "title" on the title screen, "glide" in the air.
	 * None gives the choice back to the hero's place.
	 */
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetMusicPlace(FName PlaceId);

	// ------------------------------------------------------------------ tests and tuning (BSAudioCheats calls these)

	/** The game's own level of a class for this session (tuning by ear; the lasting value goes in DefaultGame.ini). */
	void SetMixVolume(EBSAudioClass Class, float Volume);

	void LogStatus() const;
	void ResetCounters();

	/** The sum of every counter that is Prefix or starts with "Prefix.". */
	int32 SumCounters(const FString& Prefix) const;

	/**
	 * What a loop is played at now, 0 to 1 before its own level and the class volume: a bed's share of the
	 * crossfade ("bed.SW_BedDawngladeDay"), an emitter's share by distance ("fountain"), the music's fade ("music").
	 * 0 when it does not sound.
	 */
	float GetLoopGain(FName Id) const;

	/** A word of the state: place.hero, place.bed, place.music, music.theme (the asset's name or none), music.state. */
	FString GetStateWord(const FString& Key) const;

	void SetLogEvents(bool bOn) { bLogEvents = bOn; }

	/** Record the game's own output (the master submix); StopRecording writes Saved/Audio/<Name>.wav. */
	bool StartRecording(float ExpectedSeconds);
	bool StopRecording(const FString& Name);

	/** Jump the playing theme to this many seconds before its end (a test hears the end without the two minutes). */
	void SeekMusicToEnd(float SecondsBeforeEnd);

	/** The pauses between themes, for a test that cannot wait half a minute. Negative gives the settings' back. */
	void SetMusicPauses(float MinSeconds, float MaxSeconds);

	/** Four slabs in front of the hero, one per surface (grass, dirt, stone, wood), each Length long: the step test's ground. */
	void BuildTestFloor(float Length);

	/** The surface under a point, as a step would hear it: for BSAudioSurface. */
	FName SurfaceUnder(const FVector& Point, const AActor* Ignore, FString* OutWhy = nullptr) const;

	const FBSAudioData& GetData() const { return Data; }
	bool HasDevice() const;

	/** Every step of a hero and every fall of a mount's feet that is heard (the player's, and the AI players' in earshot). */
	FBSFootfallEvent OnFootfall;

	/** What the wind in the player's wing is played at now: its level (0 to 1, before the class volume) and its pitch. 0 when it does not sound. */
	float GetGlideWindLevel() const { return bWindSounding ? WindLevel : 0.f; }
	float GetGlideWindPitch() const { return bWindSounding ? WindPitch : 0.f; }

	// ------------------------------------------------------------------ what the fights tell (bound to UBSCombatSubsystem)

	UFUNCTION()
	void HandleCombatHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);

	UFUNCTION()
	void HandleCombatMiss(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, EBSMissKind Kind);

	UFUNCTION()
	void HandleCombatHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);

	UFUNCTION()
	void HandleCombatDeath(UBSCombatComponent* Unit, UBSCombatComponent* Killer);

	UFUNCTION()
	void HandleCombatShot(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile);

	// ------------------------------------------------------------------ skills (BSAudioSkills.cpp, sfx-001)

	UFUNCTION()
	void HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds);

	UFUNCTION()
	void HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted);

	UFUNCTION()
	void HandleGroundEffect(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds);

private:
	// --- BSAudioSubsystem.cpp: the mix, one-shots, counters
	void ApplyVolumes(float FadeSeconds);
	USoundBase* LoadSound(const FSoftObjectPath& Path);
	bool Play(const FBSSoundRequest& Request);
	void PlayLater(const FBSSoundRequest& Request, float Delay, bool bAtOwner);
	void Count(const FString& Key, int32 Add = 1);
	int32 CountVoices(EBSVoiceGroup Group, bool bAIOnly) const;
	float EventGain(FName Event) const;
	FString DescribeDevice() const;

	// --- BSAudioFootsteps.cpp: heroes and mounts
	void UpdatePlayer();
	void RefreshHeard();
	void UpdateHero(FBSHeroSounds& State, float DeltaTime);
	void UpdateOnFoot(FBSHeroSounds& State, ABSHeroCharacter* Hero, const FBSAnimGait* Anim, float DeltaTime);
	void UpdateMounted(FBSHeroSounds& State, ABSHeroCharacter* Hero, float DeltaTime);
	void OnMountState(FBSHeroSounds& State, ABSHeroCharacter* Hero, EBSMountState NewState);
	FVector BootLocation(const ABSHeroCharacter* Hero, bool bLeft) const;
	FVector HoofLocation(const ABSHeroCharacter* Hero, int32 Leg) const;
	void PlayHoofFalls(FBSHeroSounds& State, ABSHeroCharacter* Hero, const TArray<int32>& Legs, FName Gait, float Gain);

	// --- BSAudioCreatures.cpp: creatures' hooves and the tell of a rush
	void RefreshCreatures();
	/** The howls (wolf-001): heard from much further than the rest of a creature, a few at a time over the whole world. */
	void HearHowls();
	void UpdateCreature(FBSCreatureSounds& State, float DeltaTime);
	bool PlayIfKnown(FName Event, const ABSCreature* Creature, bool bNoLimit);

	// --- BSAudioCombat.cpp: blows, misses, shots, the voices of creatures that are struck or die
	void BindCombat();
	bool IsFightHeard(const UBSCombatComponent* Source, const UBSCombatComponent* Target, const FVector& At, bool& bOutMine) const;
	FName BlowWordOf(const UBSCombatComponent* Source, FName SkillId) const;
	bool PlayFightSound(FName Event, const FVector& At, const AActor* Owner, bool bMine, bool bCreatureVoice, float Gain, bool bNoLimit = false);

	// --- BSAudioSkills.cpp: every moment of a skill, an ability and a state (sfx-001)
	FName SkillEvent(FName SkillId, FName Moment) const;
	void BindSkillUnits();
	float HitMomentOf(const UBSCombatComponent* Unit, FName SkillId, float CastSeconds) const;
	bool PlaySkillSound(FName Event, const FVector& At, const UBSCombatComponent* Unit, bool bMine, USceneComponent* AttachTo, float HoldSeconds,
		FName Skill, bool bCast, float Delay);
	bool PlayStateSound(FName State, const UBSCombatComponent* Unit, float Gain, const UBSCombatComponent* By = nullptr);
	bool PlayStateEvent(FName Event, const UBSCombatComponent* Unit, float Gain, const UBSCombatComponent* By = nullptr);
	FName StruckSurfaceOf(const UBSCombatComponent* Target) const;
	/** A hold took on Unit (its OnHeld, where the rules run): who laid it, with which skill. */
	void HandleHeld(UBSCombatComponent* By, FName SkillId, bool bTook, TWeakObjectPtr<UBSCombatComponent> Unit);
	/** The watch of a unit, made from what it is under now when it has none, so nothing it is already under sounds as new. */
	FBSSoundStateWatch& WatchOf(const UBSCombatComponent* Unit);
	void WatchSkillStates();
	void NoteStruck(const UBSCombatComponent* Target, const UBSCombatComponent* By);
	void UpdateHeld();

	// --- BSAudioMove.cpp: the glider's wind and landing
	void BindMove();
	void HandleGlideEnded(const FBSGlideReport& Report);
	void UpdateGlideWind(float DeltaTime);
	void StopGlideWind();
	bool IsGlideLanding(const ABSHeroCharacter* Hero) const;

	// --- BSAudioMove.cpp: water (splashes and strokes; the wading steps are the steps' own, on the surfaces water and waterdeep)
	void HandleWaterEvent(const FBSWaterReport& Report);
	FName WaterSurfaceOf(const ABSHeroCharacter* Hero) const;
	FName WaterSurfaceAt(const FVector& Feet) const;

	// --- BSAudioAmbience.cpp: beds, emitters, music
	void UpdateAmbience();
	void UpdateLoops(float DeltaTime);
	void UpdateMusic(float DeltaTime);
	FBSAudioLoop& FindOrAddLoop(FName Id, const FSoftObjectPath& Sound);
	void StartLoop(FBSAudioLoop& Loop, bool bRandomStart);
	void StopLoop(FBSAudioLoop& Loop);
	void SendLoopVolume(FBSAudioLoop& Loop, bool bForce);
	float EmitterGain(const FBSAudioEmitter& Emitter, float Distance) const;
	void StartMusic(const FSoftObjectPath& Theme, float StartAt);
	void StopMusic();

	/** Hard references to everything loaded, so nothing is collected between two steps. */
	UPROPERTY(Transient)
	TMap<FSoftObjectPath, TObjectPtr<USoundBase>> Sounds;

	UPROPERTY(Transient)
	TObjectPtr<USoundMix> Mix;

	/** One per EBSAudioClass, in its order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundClass>> Classes;

	/** The components of the loops that sound, by the loop's id. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UAudioComponent>> LoopComponents;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindComponent;

	const UBSAudioSettings* Settings = nullptr;
	FBSAudioData Data;
	bool bReady = false;
	/** This level is one of the settings' EmitterMaps. */
	bool bEmitters = false;
	bool bLogEvents = false;
	FRandomStream Random;

	/** The subsystem's clock, seconds since the level began. */
	double Now = 0.0;

	float MixVolume[static_cast<int32>(EBSAudioClass::Count)] = { 1.f, 1.f, 1.f, 1.f, 1.f };

	// One-shots.
	TArray<FBSVoice> Voices;
	TArray<FBSPendingSound> Pending;
	TMap<FString, int32> Counters;
	TSet<FName> Muted;
	TMap<FName, float> Gains;
	TSet<FSoftObjectPath> MissingTold;

	// Heroes.
	TWeakObjectPtr<ACharacter> PlayerHero;
	/** The player hero's glider, found when the hero changes (the glide wind asks every frame). */
	TWeakObjectPtr<UBSGlideComponent> PlayerGlide;
	TWeakObjectPtr<APlayerController> ListenerController;
	FVector ListenerLocation = FVector::ZeroVector;
	bool bHasListener = false;
	TArray<FBSHeroSounds> Heard;
	TArray<FBSCreatureSounds> Creatures;
	/** Each creature in a howl's earshot and how many times it had howled at the last look; when the howls sounding began. */
	TMap<TWeakObjectPtr<const ABSCreature>, uint8> HowlsHeard;
	TArray<double> HowlStarts;
	double NextHeardRefresh = 0.0;

	// Ambience.
	TArray<FBSAudioLoop> Loops;
	double NextAmbience = 0.0;
	FName BedPlace;
	FName BedCandidate;
	double BedCandidateSince = 0.0;
	FName HeroPlace;

	// Music.
	EBSMusicState MusicState = EBSMusicState::Waiting;
	FSoftObjectPath MusicTheme;
	FName MusicPlace;
	FName MusicCandidate;
	double MusicCandidateSince = 0.0;
	FName MusicHeldPlace;
	double MusicStartedAt = 0.0;
	double MusicEndsAt = 0.0;
	double MusicNextStart = 0.0;
	float MusicGain = 0.f;
	float MusicSentVolume = -1.f;
	float MusicPauseMin = -1.f;
	float MusicPauseMax = -1.f;
	int32 MusicPlays = 0;
	double MusicResumeCheck = 0.0;

	// Fights.
	double BlowsSince = -1.0;
	int32 BlowsTogether = 0;
	/**
	 * The player's own blows in the same moment, and the blows he takes, each counted apart: others' blows never use up
	 * his, and blows on him never use up the ones he strikes (the judge's two reads, 6 Dec 2026).
	 */
	int32 MyBlowsTogether = 0;
	int32 OnMeBlowsTogether = 0;
	TMap<TWeakObjectPtr<const UBSCombatComponent>, double> NextHurtVoice;

	// Skills (sfx-001).
	TSet<TWeakObjectPtr<UBSCombatComponent>> SkillUnits;
	TArray<FBSHeldSound> Held;
	TMap<TWeakObjectPtr<const UBSCombatComponent>, FBSSoundStateWatch> StateWatch;
	/** A unit's cast that has a sound, from its start to its end: its end is counted once, held or already faded. */
	TMap<TWeakObjectPtr<const UBSCombatComponent>, FName> SoundedCasts;

	// The glider.
	bool bWindSounding = false;
	float WindGain = 0.f;
	float WindShare = 0.f;
	float WindLevel = 0.f;
	float WindPitch = 1.f;
	float WindSentVolume = -1.f;
	float WindSentPitch = -1.f;
	TMap<TWeakObjectPtr<const ACharacter>, double> GlideLandedAt;

	// Recording.
	bool bRecording = false;
	int32 AppVolumeBeforeRecording = 0;
	double RecordingSince = 0.0;
};
