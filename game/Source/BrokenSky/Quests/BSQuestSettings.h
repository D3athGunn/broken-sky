#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSText.h"
#include "BSQuestGate.h"
#include "BSQuestSettings.generated.h"

/**
 * How one thing of the world is used: a row +ThingUses=(...) under [/Script/BrokenSky.BSQuestSettings]. The word the
 * prompt begins with ("Cut: sweetgrass"), and how far F and a click reach it where UseRange is too wide: a lectern's
 * area is its own size and front, not a sphere that covers the person beside it.
 */
USTRUCT(BlueprintType)
struct FBSQuestThingUse
{
	GENERATED_BODY()

	/** The design's id: ob_guild_ledger, ob_sweetgrass, cr_lost_lamb. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Object;

	/** The prompt's first word, in English (the painter looks it up). Empty: the word of the objective's kind. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FString Verb;

	/** F and a click reach it this far away, flat; 0 keeps UseRange. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float Range = 0.f;

	/**
	 * The prompt's whole words, in English, in place of "Verb: name". The
	 * painter looks them up as it does the verbs (BSQuestThings.cpp, PromptVerb). Empty: the verb and the name.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FString Prompt;
};

/** A mesh for a thing of the world in place of its plain stand-in: a row +ObjectMeshes=(...) under [/Script/BrokenSky.BSQuestSettings]. */
USTRUCT(BlueprintType)
struct FBSQuestObjectMesh
{
	GENERATED_BODY()

	/** The design's id: ob_sky_shard, ob_skysteps_lamp, cr_lost_lamb. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Object;

	/** A static mesh with its origin on the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath Mesh;

	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	float Scale = 1.f;

	/** Turned by this much against the thing's own facing. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	float Yaw = 0.f;

	/**
	 * The mesh it shows once it is used, lit or passed (the art's two-state things: SM_SkystepsLamp_Lit, whose glass
	 * glows; SM_LapPost_Passed). Same pivot and size as Mesh. Empty: it keeps Mesh. Until the comb (22 Nov 2026) no
	 * row had one, and a lamp the player lit looked exactly as it did dark.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath SpentMesh;

	/**
	 * A Niagara system that plays on it for as long as it stands, wanted by a quest or not, and goes with it when it is
	 * picked (the dreambloom's pink shimmer, dreamer-001, 6 Dec 2026). Empty: none. Not on a dedicated server.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath Effect;

	/**
	 * The thing's body stands in the level already (the paddock's own gate; paddock-fence-001, 11 Dec 2026): the name of
	 * that model's mesh. Where the level has the mesh within LevelReach of the thing's point, that model is the thing: it
	 * stands at the model's middle, shows no mesh of its own, and is its name over the model and the place F is pressed
	 * at, as a village's notice board is. Where the level has none (a test level), Mesh is shown as before. None: the
	 * thing has a body of its own. Until then the paddock gate was a gate leaf of its own (SM_PaddockGate) standing
	 * alone in the middle of the paddock.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName LevelModel;

	/** How far from the thing's point its LevelModel is looked for, flat, middle to point. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "50", Units = "cm"))
	float LevelReach = 600.f;
};

/**
 * A thing that burns once it is used (the beacon's brazier). With bEye (the beacon's row since fx-003), a watching eye floats
 * over it: shut while the thing is dark, it wakes when it is lit (UBSBeaconEyeComponent). Without it, a plain stand-in
 * for its fire: a flame (a cone) and its heart (a ball) over the thing's top, a thin beam of warm light over it, in the
 * engine's shapes with the engine's unlit material. Either way a small light, and nothing of it collides. A row
 * +Fires=(...) under [/Script/BrokenSky.BSQuestSettings].
 *
 * The light is small and steady: it reaches no
 * further than MaxLightRadius whatever a row asks for, it casts shadows, it gives nothing to the bounced light and it
 * does not flicker. The first one (250000 of the engine's unitless number: 400 cd, 45 m of reach, no shadows, flickering
 * by a sixth) stood 11 m over the crag and lit the ground, the rocks and the trees round the tower through its floor.
 */
USTRUCT(BlueprintType)
struct FBSQuestFire
{
	GENERATED_BODY()

	FBSQuestFire() = default;
	FBSQuestFire(const TCHAR* InObject, const TCHAR* InLine) : Object(InObject), Line(InLine) {}

	/** A beacon's row: the watching eye, seen from far (bEye, SeenFrom). A new fire's row keeps the plain defaults. */
	static FBSQuestFire Beacon(const TCHAR* InObject, const TCHAR* InLine)
	{
		FBSQuestFire Fire(InObject, InLine);
		Fire.bEye = true;
		Fire.SeenFrom = 150000.f;
		return Fire;
	}

	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Object;

	/** Said in the chat's system colour at the moment it is lit. Empty: nothing is said. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FString Line;

	/** The flame: its width at the foot and its height. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "10", Units = "cm"))
	float FlameWidth = 170.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "10", Units = "cm"))
	float FlameHeight = 380.f;

	/**
	 * fx-003: a
	 * watching eye floats over the thing instead of the flame, its heart and the beam (UBSBeaconEyeComponent,
	 * BSBeaconEye.h). Shut and dim while the thing is dark, it wakes when it is lit. The light below is the eye's.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	bool bEye = false;

	/** The eye: how wide, and how high its middle floats over the bowl while it watches. Dark, it rests just over the
	 *  bowl. The tower's merlons reach about 9 m over the brazier's foot (read from level side views of the tower, 5 Dec
	 *  2026), and from below the tower (the view 61) or from the road a player looks up steeply past the near wall,
	 *  so the eye's middle floats about 5 m over them (with its middle 10 m over the foot the near wall hid it there, and
	 *  at 13.7 m the highest stone still covered its ring's lower edge from view 61: the judge's look, 5 Dec). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "50", Units = "cm"))
	float EyeSize = 230.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float EyeHeight = 1420.f;

	/** The sound of its waking, an event of Content/BrokenSky/Data/audio.json played at the eye 0.55 s into the moment.
	 *  None: it wakes in silence. The game has no fitting sound yet (5 Dec 2026): a task for sfx-001 (beacon.wake). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName WakeSound;

	/** The beam over it (a fire without the eye): its width and its height. 0 high: no beam. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1", Units = "cm"))
	float BeamWidth = 55.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float BeamHeight = 9000.f;

	/** The fire's colour, and how many times brighter than white it is drawn (the bloom makes the glow). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FLinearColor Colour = FLinearColor(1.f, 0.42f, 0.08f);

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1"))
	float Brightness = 14.f;

	/** The light it throws on what stands right round the bowl, never on the land: how strong (candelas) and how far. 0: no light. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", ClampMax = "60"))
	float LightCandelas = 16.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "100", ClampMax = "600", Units = "cm"))
	float LightRadius = 450.f;

	/** No fire's light reaches further than this, and none is stronger than that: the code holds a row to both, the flare too. */
	static constexpr float MinLightRadius = 100.f;
	static constexpr float MaxLightRadius = 600.f;
	static constexpr float MaxLightCandelas = 60.f;

	/** The light is drawn for a player nearer than this (it fades out over the last quarter): from further off nobody sees what it lights. */
	static constexpr float LightDrawDistance = 8000.f;

	/** The moment itself: it flares to FlareScale times its size and settles within this time. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0.1", Units = "s"))
	float CatchSeconds = 2.4f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "1"))
	float FlareScale = 1.7f;

	/** Once lit, the thing (and its fire) is in the level within this distance of the player: a beacon is there to be seen
	 *  from the road. The beacon's row has 1.5 km since fx-003 (Beacon): the eye's glint is seen from Highcrown's wall and
	 *  from Dawnglade's mill (the quest: "They will see it from the wall at Highcrown and from the mill in Dawnglade"). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "500", Units = "cm"))
	float SeenFrom = 60000.f;

	/** Its flicker: every frame for a player nearer than this, ten times a second further off. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float FlickerNear = 6000.f;

	/** Further off than this, once it has caught, the fire stands still at its size (nobody sees a flicker from there) and costs nothing a frame. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float StillBeyond = 20000.f;
};

/**
 * One point of a thing stood somewhere else than the design's data has it, until that data is changed: a row
 * +PointMoves=(...) under [/Script/BrokenSky.BSQuestSettings]. A spot of the level's layout for the thing still wins.
 */
USTRUCT(BlueprintType)
struct FBSQuestPointMove
{
	GENERATED_BODY()

	FBSQuestPointMove() = default;
	FBSQuestPointMove(FName InObject, int32 InPoint, FVector2D InTo, const TCHAR* InWhy, FVector2D InPassAt = FVector2D::ZeroVector) : Object(InObject), Point(InPoint), To(InTo), Why(InWhy), PassAt(InPassAt) {}

	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Object;

	/** Which of its points, counted from 1 as BSQuestObjects prints them. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	int32 Point = 1;

	/** Where it stands instead, in the design's centimetres (X east, Y south). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FVector2D To = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FString Why;

	/**
	 * For a point of a ride that stands beside its way (a lap post on the verge): the middle of the way beside it, in the
	 * design's centimetres. Its gate of light stands there, across the way, and riding through that gate counts as
	 * riding past the thing does. Zero: the gate stands at the thing itself.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FVector2D PassAt = FVector2D::ZeroVector;
};

/**
 * A mark at a place of a glide, seen from afar: a banner pole of the village's kit with its banner (one, or several
 * in a ring). It stands for a thing of the design that is no body to use (the wind rings' start, the Leap's mark,
 * the landing ring): a row +Marks=(...) under [/Script/BrokenSky.BSQuestSettings].
 */
USTRUCT(BlueprintType)
struct FBSQuestMark
{
	GENERATED_BODY()

	FBSQuestMark() = default;
	FBSQuestMark(FName InObject, const TCHAR* InName, FVector2D InAt, float InHeight, float InYaw, float InScale, int32 InRing, float InRingRadius, bool bInGoal)
		: Object(InObject), Name(InName), At(InAt), Height(InHeight), Yaw(InYaw), Scale(InScale), Ring(InRing), RingRadius(InRingRadius), bGoal(bInGoal) {}

	/** A landing ring on a place of the design, with a middle, that stands only while its objective is open (lap-001). */
	static FBSQuestMark OnPlace(FName InObject, const TCHAR* InName, FName InPlace, float InScale, int32 InRing, float InRingRadius)
	{
		FBSQuestMark Mark(InObject, InName, FVector2D::ZeroVector, 0.f, 0.f, InScale, InRing, InRingRadius, false);
		Mark.Place = InPlace;
		Mark.bWhileOpen = true;
		Mark.bMiddle = true;
		return Mark;
	}

	/** The design's thing it stands for: ob_glide_ring, ob_leap_mark, ob_landing_ring. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Object;

	/** Over it while its objective is open, and on the map: "The Practice Step". */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FString Name;

	/** Where it stands (a ring's middle), in the design's centimetres (X east, Y south). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FVector2D At = FVector2D::ZeroVector;

	/** The floor's height where the ground under the open sky is not it (a wall walk). 0: the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (Units = "cm"))
	float Height = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (Units = "deg"))
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0.1"))
	float Scale = 1.f;

	/** More than 0: so many poles in a ring of RingRadius around the point, each looking at its middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0"))
	int32 Ring = 0;

	UPROPERTY(EditAnywhere, Config, Category = "Quest", meta = (ClampMin = "0", Units = "cm"))
	float RingRadius = 0.f;

	/** A goal on the minimap and the map of its own while its objective is open (where the objective's own place is somewhere
	 *  else). No mark is one now: until lap-001 the Practice Step's pole was, while the practice glide's place was Gate Court;
	 *  the glide now starts at the Leap, 27 m along the wall, so a pin on that pole would lead the player to the wrong spot. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	bool bGoal = false;

	/** It stands only while its objective is the hero's to do, for him alone (board-001's rule for quest-only things): First Wind's landing ring (lap-001). */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	bool bWhileOpen = false;

	/**
	 * A ring of poles with a middle (First Wind's landing, lap-001): the name and the step's marker hang over the middle,
	 * seen from MarkerFar, and a ring of light (LandingRing) lies on the ground at RingRadius. The poles stand on it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	bool bMiddle = false;

	/** Where it stands, from the design: this place's middle (places.json), in place of At. None: At. */
	UPROPERTY(EditAnywhere, Config, Category = "Quest")
	FName Place;
};

/** The quests: tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSQuestSettings]. */
/**
 * The swindler's table in Highcrown and what becomes of him (task quests-002, 6 Dec 2026, the swindler; the quests'
 * side: BSQuestSwindle.cpp). He sits at a shell game in Gate Court and takes Stake silver a round; the hero always
 * loses. The quest about him: called a cheat (AccuseObjective, a talk with him) he runs off along Flight and stands
 * panting at its end (PantClip); caught (ChooseObjective, his plea), he pays the hero off (BribeOption: he walks back to
 * his table and will not be talked to again) or the watchman walks over from his post along WatchWay and holds him
 * there (WatchOption). The tally of silver lost at his table from the first round on is Tally (UBSQuestSession).
 */
USTRUCT(BlueprintType)
struct FBSShellGameSpec
{
	GENERATED_BODY()

	/** The swindler (npcs.json). None: no table anywhere. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName Npc;

	/** The quest about him and its objectives: the talk that accuses him, and his plea (a "choose" objective). */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName Quest;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName AccuseObjective;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName ChooseObjective;

	/** The plea's answers (the objective's options): the one that lets him go back to his table, the one that calls the watch. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName BribeOption = TEXT("bribe");

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName WatchOption = TEXT("watch");

	/** The table's middle (level centimetres) and the way the hero's side of it faces from there (the swindler, behind it, faces the same way). */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FVector2D Table = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	float Yaw = 0.f;

	/** Silver a round, and how long the cups are shuffled. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (ClampMin = "1"))
	int32 Stake = 10;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (ClampMin = "0.5", Units = "s"))
	float ShuffleSeconds = 4.f;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FSoftObjectPath TableMesh;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FSoftObjectPath CupMesh;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FSoftObjectPath BallMesh;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FSoftObjectPath StoolMesh;

	/**
	 * quests-002-fix-1: the cups' own wood, a lighter one than the table's, put on the cup mesh's material slot CupWoodSlot
	 * (empty: the mesh's own), and the outline a cup wears while it is lit (the material of its outline's shell; empty: none).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath CupWood;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName CupWoodSlot = TEXT("M_Village_Wood");

	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath CupOutline;

	/** His flight (level points from his seat), how fast he runs, the way he faces where he gives out, and the loop he pants in there. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	TArray<FVector2D> Flight;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (Units = "cm/s"))
	float FlightSpeed = 430.f;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	float FlightEndYaw = 180.f;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName PantClip = TEXT("Winded");

	/** The onlookers at his table (one role of several bodies): the nearest has a word when the hero loses. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName Onlookers;

	/** The watchman who comes when he is handed in: his way from his post (level points; its end is beside the swindler) and his pace. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName Watchman;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	TArray<FVector2D> WatchWay;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (Units = "cm/s"))
	float WatchSpeed = 320.f;

	/** How he walks back to his table after paying the hero off. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (Units = "cm/s"))
	float ReturnSpeed = 170.f;

	/** The session's tally of the silver lost at his table (UBSQuestSession::Tallies), which one ending pays back. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FName Tally = TEXT("shell_game");

	/** The watchman and the swindler talk while the hero is this near: a line each so often (their "react" lines, trigger watch_talk). */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (Units = "cm"))
	float TalkHeard = 2000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Swindler", meta = (Units = "s"))
	float TalkEvery = 7.f;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: quests"))
class BROKENSKY_API UBSQuestSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSQuestSettings* Get() { return GetDefault<UBSQuestSettings>(); }

	/** Read from the people's data folder (BSNpcSettings::DataFolder). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString QuestsFile = TEXT("quests.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString ItemsFile = TEXT("items.json");

	/** For the creatures a quest has the player find and lead. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString CreaturesFile = TEXT("creatures.json");

	/** No quests anywhere: nobody offers, nothing is counted. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	bool bEnabled = true;

	/** Until the interface has a quest window: the offer, the objectives and the rewards are written into the chat. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	bool bChatDialog = true;

	/** Every step of an objective is a line in the chat ("Furrow Boars driven off: 3/6"). */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	bool bChatProgress = true;

	/** A toast at the top when a quest is accepted and when it is done; this long. 0 shows none. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests", meta = (ClampMin = "0", Units = "s"))
	float ToastSeconds = 3.f;

	/** The kit's piece on that toast. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	FName ToastIcon = TEXT("icon_ui_quests");

	/** How many quests the log holds at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests", meta = (ClampMin = "1"))
	int32 MaxActiveQuests = 20;

	/**
	 * When a quest begins to ask for a thing only one creature carries (the Beacon Lens, Foreman Brugga) and the hero does
	 * not carry it, a dead one of that kind is due again within this long. 0: its own time stands.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quests", meta = (ClampMin = "0", Units = "s"))
	float WantedCreatureBackSeconds = 30.f;

	/** The markers over people are looked at again this often (a level gained opens a quest). */
	UPROPERTY(EditAnywhere, Config, Category = "Quests", meta = (ClampMin = "0.1", Units = "s"))
	float MarkerSeconds = 0.5f;

	/** The kit's pieces over a person's head. */
	UPROPERTY(EditAnywhere, Config, Category = "Markers")
	FName MarkerAvailable = TEXT("marker_quest_available");

	UPROPERTY(EditAnywhere, Config, Category = "Markers")
	FName MarkerTurnIn = TEXT("marker_quest_turnin");

	/** Over a turn-in whose quest is still in progress. */
	UPROPERTY(EditAnywhere, Config, Category = "Markers")
	FName MarkerInactive = TEXT("marker_quest_inactive");

	/**
	 * Over every person an open step of an accepted quest needs (to talk to, to hand something to, to hear a tale
	 * from) and over every thing it needs used: the fourth marker. It goes when the step is done.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Markers")
	FName MarkerStep = TEXT("marker_quest_step");

	/**
	 * A thing a quest wants gathered (sweetgrass, a sky shard) shows this effect while the quest needs it, so that it
	 * stands out of the ordinary grass and stones; a Niagara system, played at the thing, gone when the quest no
	 * longer asks. Empty or missing: no effect.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Markers", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath WantedEffect = FSoftObjectPath(TEXT("/Game/BrokenSky/VFX/Skills/World/NS_QuestWanted.NS_QuestWanted"));

	/**
	 * A giver whose next quest waits only for the hero's level (every quest before it is done): the quiet mark over him,
	 * and what he says when talked to, {level} for the level the quest asks. A quest's own "not_yet" text, if the design
	 * gives one, is said instead.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	FName MarkerNotYet = TEXT("marker_quest_later");

	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	FString NotYetText = BSLOC("I have work for you, but not yet. Come back when you are level {level}.");

	// ------------------------------------------------------------------ things of the world

	/** A village's notice board whose model is not found in the level: its name stands this high over its foot (the
	 *  boards are 2.6 m high). */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float BoardPlateHeight = 290.f;

	/**
	 * A board's name and its "!" stand over the middle of the board's own model, this far over its roof. The model is looked for by its mesh's name (design/board.json, "model") within BoardModelReach of the
	 * design's point: the level decides where a board stands, and its marker goes with it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float BoardMarkerOverRoof = 22.f;

	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "100", Units = "cm"))
	float BoardModelReach = 3000.f;

	/** A board's window closes when the hero is this far from the board. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "100", Units = "cm"))
	float BoardWindowRange = 700.f;

	/** Meshes for things, by the design's id; a thing with no row is a plain stand-in. */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	TArray<FBSQuestObjectMesh> ObjectMeshes;

	/**
	 * Points moved from where the design's places.json has them. None now: until lap-001 (5 Dec 2026) lap post 1 stood
	 * moved out of the Riftway Gate's roadway; the lap's posts now stand where the design has them, each at the foot of
	 * its gate of light (places.json, "pass_cm").
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	TArray<FBSQuestPointMove> PointMoves;

	/** A thing is in the level within this distance of the player. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "500", Units = "cm"))
	float ThingRadius = 6000.f;

	/** F and a right click reach a thing this far away (middle to middle, flat). */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float UseRange = 350.f;

	/** A thing's own word and reach (FBSQuestThingUse): the guild ledger, the sweetgrass, the lamps. */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	TArray<FBSQuestThingUse> ThingUses;

	/** ...and no more than this above or below the ground he stands on: a lamp on a ledge is not lit from the foot of the rock. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float UseHeight = 300.f;

	/**
	 * Things used from the ground beneath them, until there is a way up. From 21 Nov 2026 the beacon's brazier was
	 * (the tower had no stair); since the comb (22 Nov 2026) Kestrel Watch has its timber stair to the deck beside the
	 * brazier (the village's round 6, walked in zone_village_stair and in quests_zone_beacon_a and _b), so the list is
	 * empty and the beacon is lit on top of the tower, as its quest says. A hero who stands below a thing of this list,
	 * within UseFromBelowRange of its point across, has it in reach of F.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	TArray<FName> UsedFromBelow;

	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float UseFromBelowRange = 1100.f;

	/**
	 * Things that burn once they are used, each with its watching eye or a plain stand-in for its fire (FBSQuestFire): the
	 * beacon's brazier. Its own mesh has no lit form, so without this nothing changed on the tower when the beacon was lit.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	TArray<FBSQuestFire> Fires = { FBSQuestFire::Beacon(TEXT("ob_beacon_brazier"), BSLOC("The lens catches the flame. The beacon of Kestrel Watch burns again.")) };

	const FBSQuestFire* FindFire(FName Object) const
	{
		return Fires.FindByPredicate([Object](const FBSQuestFire& Each) { return Each.Object == Object; });
	}

	/**
	 * A thing whose own point has no ground beside it where a hero can stand (a rock face, a drop) is set on the nearest
	 * level ground within this distance, and the log says so. 0: it stays where the design put it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float StandSearchRadius = 1000.f;

	/** A right click this many pixels from a thing's middle still means it. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "5"))
	float ClickPixels = 60.f;

	/** A thing picked up is back after its own time, and never sooner than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "s"))
	float MinRespawnSeconds = 5.f;

	/** A lap post counts when the rider passes within this distance (the design: 6 m). */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float RideRadius = 600.f;

	/**
	 * The one point a ride has the player pass next carries a gate of light (ABSQuestGate; 2 Dec 2026): an arch
	 * across the way, as wide as the pass counts, with a column of light over it. Off: the posts alone, as before.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	bool bGates = true;

	UPROPERTY(EditAnywhere, Config, Category = "Things")
	FBSQuestGateLook Gate;

	/** The point after the next one shows a faint gate (lap-001): along posts in their order, and from a ride's last post to
	 *  the next ride of the same step (the lap's finish). Off: only the next one, as before. */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	bool bGateAfter = true;

	UPROPERTY(EditAnywhere, Config, Category = "Things")
	FBSQuestGateLook GateAfter = FBSQuestGateLook::Faint();

	/** The gate is in the level while the player is within this distance of it: it is there to be seen from afar. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "1000", Units = "cm"))
	float GateSeenFrom = 90000.f;

	/** A creature that is led keeps this far behind the hero. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float FollowDistance = 220.f;

	/** It runs to catch up when the hero is further ahead than this, and walks when nearer. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "50", Units = "cm"))
	float FollowRunDistance = 600.f;

	/** It stops and waits when the hero is further ahead than this, or rides (the design: 40 m). */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "100", Units = "cm"))
	float FollowLoseDistance = 4000.f;

	/** Said when a creature the hero leads dies (the Lost Lamb among the Driftstones): it is back where it was lost and
	 *  the step begins again. {name} is the creature's name, {place} the place of the step that finds it. */
	UPROPERTY(EditAnywhere, Config, Category = "Things")
	FString LedLostText = BSLOC("The {name} did not get through. Find it again at {place} and lead it home.");

	UPROPERTY(EditAnywhere, Config, Category = "Things")
	FString LedLostHead = BSLOC("The {name} is gone");

	UPROPERTY(EditAnywhere, Config, Category = "Things")
	FString LedLostLine = BSLOC("Find it again: {place}.");

	/** An escort's ambush (wolf-001): the creature that is led stops and waits where it is once one of them is this near it. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "100", Units = "cm"))
	float AmbushHoldDistance = 2500.f;

	/** ... and shies inside this much ground round the spot while they are at it. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "100", Units = "cm"))
	float AmbushShyRadius = 600.f;

	/** They follow it this much further than it stood from their lair when they came out, before they give up and go home. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float AmbushLeashSlack = 4000.f;

	/** An ambush that is due comes out only when its lair is this much inside the ground where camps have bodies round the
	 *  hero (combat's CreatureRadius), so its creatures stand in the world at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float AmbushReachMargin = 1500.f;

	/** An ambush with no body of it in the world for this long (its lair gave none, or what was left of it went back out of
	 *  reach) ends, and the led creature goes on. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "1", Units = "s"))
	float AmbushEmptySeconds = 20.f;

	/** How often the creatures near the led one are counted for strays (a test's check; a look over 150 m). */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "s"))
	float AmbushStrayCountSeconds = 1.f;

	/** It is home inside the place it is led to (the place's own radius). More than 0 here: only this near the place's middle, if that is nearer. */
	UPROPERTY(EditAnywhere, Config, Category = "Things", meta = (ClampMin = "0", Units = "cm"))
	float EscortArriveRadius = 0.f;

	/**
	 * The marks of the glides (20 Nov 2026), from meshes the game has. The Practice Step: one pole on the Wallwalk beside
	 * the step's opening (the step is at 83729, -41125 and looks along 32.4 degrees; the pole stands 2.2 m to its right
	 * and 1.2 m back). The Leap: one pole on the bastion's top before the parapet, right of the right-hand pillar of the
	 * way out to the ledge (the ledge's root is at 81313, -42618, 4 m wide, looking along 156.4 degrees; the pole stands
	 * 3.3 m back from it and 4.2 m to its right, where the floor is free). The Landing Green: four
	 * poles on the ring of 30 m the design draws by Oswin's stable, twice the village's height, for a glider's eye.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Marks")
	TArray<FBSQuestMark> Marks = {
		FBSQuestMark(TEXT("ob_glide_ring"), BSLOC("The Practice Step"), FVector2D(83510.0, -41003.0), 20500.f, 32.4f, 1.5f, 0, 0.f, false),
		FBSQuestMark(TEXT("ob_leap_mark"), BSLOC("The Leap"), FVector2D(81518.0, -43111.0), 20500.f, 156.4f, 1.5f, 0, 0.f, false),
		FBSQuestMark(TEXT("ob_landing_ring"), BSLOC("The Landing Green"), FVector2D(-127500.0, 47000.0), 0.f, 0.f, 2.f, 4, 1500.f, false),
		FBSQuestMark::OnPlace(TEXT("ob_glide_ring"), BSLOC("Fledgling Green"), TEXT("pl_fledgling_green"), 2.f, 4, 2000.f) };

	/** The ring of light on the ground of a mark with a middle (bMiddle): the gate's ring laid on the grass, gold, still. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks")
	FBSQuestGateLook LandingRing = FBSQuestGateLook::Landing();

	/** A middle's name and marker show this far: from the Practice Step to the meadow across the river and more. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (ClampMin = "0", Units = "cm"))
	float MarkerFar = 40000.f;

	/** The middle's name and marker hang this high over the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (ClampMin = "0", Units = "cm"))
	float MiddleNameHeight = 600.f;

	/** A mark's pole (its origin on the ground) and the banner that hangs on it. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath MarkPole = FSoftObjectPath(TEXT("/Game/BrokenSky/Environment/Village/Props/SM_Dawnglade_BannerPole.SM_Dawnglade_BannerPole"));

	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath MarkBanner = FSoftObjectPath(TEXT("/Game/BrokenSky/Environment/Village/Props/SM_Dawnglade_Banner_Blue.SM_Dawnglade_Banner_Blue"));

	/** Where the banner hangs from the pole's foot at scale 1 (the village's own: Tools/Village/make_layout.py). */
	UPROPERTY(EditAnywhere, Config, Category = "Marks")
	FVector MarkBannerOffset = FVector(0.0, 50.0, 430.0);

	/** A mark is in the level within this distance of the player: far, since it is there to be seen from afar. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (ClampMin = "500", Units = "cm"))
	float MarkRadius = 80000.f;

	/** A mark's name shows this far while its objective is open. */
	UPROPERTY(EditAnywhere, Config, Category = "Marks", meta = (ClampMin = "0", Units = "cm"))
	float MarkNameDistance = 8000.f;

	/** The red line when a thing a quest of the log still needs leaves the bag by another hand than the quests' (it is put back). {item} is its name. */
	UPROPERTY(EditAnywhere, Config, Category = "Quests")
	FString KeptItemText = BSLOC("A quest needs it: {item} stays with you");

	/** The word in a quest's "unlock" list that makes riding the hero's (A Mount of Your Own). */
	UPROPERTY(EditAnywhere, Config, Category = "Riding")
	FString RidingUnlock = TEXT("riding");

	/**
	 * The H key, the bar's button and the whistle call a mount only once the hero has chosen one at the paddock gate (the
	 * practice lap is ridden before the hand-in) or a quest has unlocked riding, as the design has it. False: from the
	 * first minute, as it was until 30 Nov 2026. Test commands (BSMount), the admin panel and AI players are never held.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Riding")
	bool bRidingNeedsQuest = true;

	/** The red line when he calls a mount too early. */
	UPROPERTY(EditAnywhere, Config, Category = "Riding")
	FString NoMountYetText = BSLOC("You have no mount yet. Oswin at the stable in Dawnglade gives the first one.");

	/** The word in a quest's "unlock" list that makes the glider the hero's (First Wind). A quest with it lends the glider from its first glide objective on. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FString GliderUnlock = TEXT("gliding");

	/** A practice glide begins with the wing opened inside one of these places of the design (the built Practice Step stands on the Wallwalk, ten metres from the design's point). */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	TArray<FName> PracticeFromPlaces = { TEXT("pl_practice_step"), TEXT("pl_wallwalk"), TEXT("pl_the_leap") };

	/** ... or this far outside its circle: a running jump opens the wing some metres out from the wall. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float PracticeFromSlack = 1000.f;

	/** The practice landing (firstwind-001, 9 Dec 2026): it counts as far out as the ring of light is drawn (its
	 *  radius and half its tube) and this much more, a boot's grace at the edge. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float PracticeRingGrace = 150.f;

	/** ... and only a coming down from the air: from at least this high over where he lands, with the wing open, closed
	 *  or never opened. A jump on flat ground rises about 100; a hero who walks into the ring never leaves the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "150", Units = "cm"))
	float PracticeLandDrop = 300.f;

	/** A jump from a mark counts when the wing opens within this distance of it (a running jump off the Leap opens it up to nine metres out). */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "100", Units = "cm"))
	float GlideJumpRadius = 2500.f;

	/** A landing at a ring counts within this distance of it (the design: 150 m of the Landing Green's ring). */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "100", Units = "cm"))
	float GlideLandRadius = 15000.f;

	/** What the landing objective reads once he came down short of the ring (the design's words). */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FString LandedShortText = BSLOC("Reach Dawnglade");

	// ---- titles

	/** While this state of the world holds (the design: after The Glide Home), the people and the AI players within
	 *  TitleGreetRadius of TitleGreetPlace greet the hero by the title of the quest that set it. */
	UPROPERTY(EditAnywhere, Config, Category = "Titles")
	FName TitleGreetState = TEXT("player_flew_home");

	UPROPERTY(EditAnywhere, Config, Category = "Titles")
	FName TitleGreetPlace = TEXT("pl_five_hands_fountain");

	UPROPERTY(EditAnywhere, Config, Category = "Titles", meta = (ClampMin = "0", Units = "cm"))
	float TitleGreetRadius = 20000.f;

	/** On the glide home a hero down in the rift (no more than this over its floor) is set back on the Leap. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float RiftFloorReach = 4500.f;

	/** Where he is set back: the Leap's mark (the design's centimetres, Z the Wallwalk's floor) and the way he faces. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FVector RiftReturnPoint = FVector(82064.0, -42826.0, 20600.0);

	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	float RiftReturnYaw = 164.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FString RiftReturnText = BSLOC("You fell into the rift and are back on the Leap. Jump again and keep the wing open.");

	/** The same on the screen's middle, where it is not missed: its head and its line. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FString RiftReturnHead = BSLOC("Back on the Leap");

	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	FString RiftReturnLine = BSLOC("Jump again and keep the wing open.");

	/** Said in the chat when a tale waits because its listener stood up from the chair. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString ScenePausedText = BSLOC("The tale waits while you stand. Sit down again to hear the rest.");

	// ---- seats (BSQuestSeats.cpp)

	/** F seats the hero on the sixth chair, the benches and the fountain's ring. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	bool bSeats = true;

	/** The seats of the village's layout, in the people's data folder (written by Tools/Quests/sync_data.py --seats). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString SeatsFile = TEXT("seats.json");

	/** The seat's height the clips SitSeatDown, SitSeat and SitSeatUp are made for (the animation lane's bench). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "10", Units = "cm"))
	float SeatClipHeight = 49.6f;

	/** A sitter's point is this far in front of the seat's middle line (the animation lane's rule for the seat clips). For a chair of the design; the layout's seats bring their own point. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatStandForward = 42.5f;

	/** A chair's sitter faces the chair's own yaw plus this (its mesh's front is along its X). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (Units = "deg"))
	float ChairSeatYaw = 0.f;

	/** F offers a seat whose middle is within this distance of his feet. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "50", Units = "cm"))
	float SeatRange = 260.f;

	/** ... whose point is no more than this above or below his feet. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatStepHeight = 80.f;

	/** ... which lies within this angle of the way the camera looks (the thing he looks at). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "10", ClampMax = "180", Units = "deg"))
	float SeatLookAngle = 80.f;

	/** ... and he may stand this far behind the seat's middle line, no further (nobody sits down through a bench's back). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatBehindSlack = 30.f;

	/** A seat with another body within this distance of its point is taken. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "10", Units = "cm"))
	float SeatTakenRadius = 55.f;

	/** He walks towards the seat's point at this share of his run until he is this near (or stopped by the seat), then is eased onto it at SeatEaseSpeed. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0.1", ClampMax = "1"))
	float SeatWalkShare = 0.45f;

	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "5", Units = "cm"))
	float SeatEaseDistance = 70.f;

	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "20", Units = "cm/s"))
	float SeatEaseSpeed = 220.f;

	/** The walk to a seat is given up for the ease after this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0.2", Units = "s"))
	float SeatWalkSeconds = 2.5f;

	/** How much of the difference between the seat's height and the height the clips sit this body at is made good by lifting the body (1: he sits on the seat's top; 0: the clips as they are). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", ClampMax = "1"))
	float SeatFitShare = 1.f;

	/** The seats find their ground within this distance of the player. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "500", Units = "cm"))
	float SeatGroundRadius = 4000.f;

	/** F's prompt at a seat. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString SitPrompt = BSLOC("Sit");

	/** The same for the chair whose tale waits for him. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString SitTalePrompt = BSLOC("Sit to hear the rest");

	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString SeatTakenText = BSLOC("Somebody sits there");

	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	FString CannotSitText = BSLOC("You cannot sit now");

	/**
	 * The guild book (the lectern ob_guild_ledger, or Yrvane's window; rules set by the lane's agent for task items-001,
	 * 3 Dec 2026, written on the wiki page ai-players): the quest whose taking opens joining and founding (game rule:
	 * until it is in the log or done, the book explains where to get it and lets nobody join; an invitation neither).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Guilds")
	FName GuildQuest = TEXT("q_a_banner_to_stand_under");

	/** After a leave or a switch, no join, founding or switch for this long (against hopping). Kept in memory only: a new session starts without it. */
	UPROPERTY(EditAnywhere, Config, Category = "Guilds", meta = (ClampMin = "0", Units = "s"))
	float GuildRejoinSeconds = 60.f;

	/** "Leave guild" and "Switch" ask twice: the second click counts within this long of the first (the quest log's Abandon waits 4 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Guilds", meta = (ClampMin = "1", Units = "s"))
	float GuildConfirmSeconds = 4.f;

	/** A person with this service (UBSNpcSubsystem::HasService) offers the guild book in her window, and opens it after her greeting when she has no quest business. */
	UPROPERTY(EditAnywhere, Config, Category = "Guilds")
	FName GuildBookService = TEXT("guild");

	/** The swindler in Highcrown (quests-002): his table, his flight, the watch. */
	UPROPERTY(EditAnywhere, Config, Category = "Swindler")
	FBSShellGameSpec ShellGame;

	/** Write every quest event to LogBrokenSky (tests switch it on with BSQuestLog 1). */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bLogEvents = false;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
