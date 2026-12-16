#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSAIPlayerSettings.generated.h"

/** How many AI players a place should hold, as a share of everyone online. */
USTRUCT()
struct FBSAIPlaceShare
{
	GENERATED_BODY()

	/** A place id of the route graph (design/places.json or the zone plan). */
	UPROPERTY(EditAnywhere, Config, Category = "Place")
	FName Place;

	/** Share of the online population that should be at this place; the shares are normalised. */
	UPROPERTY(EditAnywhere, Config, Category = "Place", meta = (ClampMin = "0"))
	float Share = 1.f;
};

/** A view kept clear of AI players who stand about: a wedge from a place's middle (the main approach's look at a landmark). */
USTRUCT()
struct FBSAIClearView
{
	GENERATED_BODY()

	/** A place id of the route graph; the wedge's point is its middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Place")
	FName Place;

	/** The wedge's middle line as a yaw from the place's middle (X east, Y south): south 90, east 0, north -90. */
	UPROPERTY(EditAnywhere, Config, Category = "Place", meta = (Units = "deg"))
	float Bearing = 90.f;

	/** It opens this far to each side of that line. */
	UPROPERTY(EditAnywhere, Config, Category = "Place", meta = (ClampMin = "0", ClampMax = "80", Units = "deg"))
	float HalfAngle = 40.f;

	/** And reaches this far from the middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Place", meta = (ClampMin = "0", Units = "cm"))
	float Reach = 1200.f;
};

/** How tall a people's heroes are against their body's own height: each AI player gets his own share between the two. */
USTRUCT()
struct FBSAIHeightRange
{
	GENERATED_BODY()

	/** light elf, dark elf, human, orc, draconid (as the roster writes it). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FString Race;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0.8", ClampMax = "1.2"))
	float Min = 0.96f;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0.8", ClampMax = "1.2"))
	float Max = 1.04f;
};

/** A road of the zone plan that runs through a thing (Gate Street through the court's fountain): the routes leave it before the thing and pass on either side. */
USTRUCT()
struct FBSAIRoadRound
{
	GENERATED_BODY()

	/** The spline's name in the zone plan (high_street). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FString Road;

	/** The thing's middle; the road's points nearer than Radius to it are dropped. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FVector2D Middle = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 1600.f;

	/** Where the routes leave the road's line and where they join it again. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FVector2D Leave = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FVector2D Join = FVector2D::ZeroVector;

	/** The way round on one side and on the other, from Leave to Join. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FVector2D> SideA;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FVector2D> SideB;

	/** Half the width of each way round. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "50", Units = "cm"))
	float HalfWidth = 200.f;
};

/** Where the routes along a road of the zone plan end although its line runs on (light-005: Gate Street ends at the second
 *  terrace's shut stair gate in Highcrown; its line runs on to the spire's foot for the terrain). */
USTRUCT()
struct FBSAIRoadEnd
{
	GENERATED_BODY()

	/** The spline's name in the zone plan (high_street). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FString Road;

	/** The line ends at its place nearest this point; what lies beyond it (away from the plan's first point) is dropped. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FVector2D At = FVector2D::ZeroVector;

	/** The line must pass this close to At, or the road is left whole and the log has an error (the plan's road moved,
	 *  and the end no longer stands on it). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (Units = "cm"))
	float MostOff = 300.f;
};

/** A fountain's basin nobody walks through (a test's watch counts who is inside it). */
USTRUCT()
struct FBSAIBasin
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FString Name;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FVector2D Middle = FVector2D::ZeroVector;

	/** The rim's outer reach from the middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 310.f;
};

/**
 * A public place of a town that a viewer sees first and that must never stand empty (BSAIPlayerTown.cpp): how many
 * AI players are in it at any moment and what they do there. When fewer are there, the nearest who is free is asked
 * to spend a while of his day there (a hero of a town kind first), and goes on with his own day afterwards.
 */
USTRUCT()
struct FBSAITownPlace
{
	GENERATED_BODY()

	/** The design's place (pl_gate_court). */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	FName Place;

	/** Who is within this of the place's middle is in it (0: the place's own radius). */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 0.f;

	/** The middle (x, y in cm) where it is not the place's own: the inn's front, not its hearth. Zero: the place's middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	FVector2D At = FVector2D::ZeroVector;

	/** The fewest AI players in it at any moment, on foot or in the saddle. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Least = 8;

	/** The most at any moment that still reads as a town at noon, not a throng (0: no most): over it one asked who stands about goes back to his day. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Most = 0;

	/** Of them, so many on the place's seats (a bench, a fountain's ring): never more than the seats' own share allows. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Sitting = 2;

	/** So many standing in a talking circle. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Talking = 3;

	/** So many walking across it, to one of Through and back. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Crossing = 1;

	/** So many riding across it (at a walk where riders walk), to one of Through and back. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0"))
	int32 Riding = 1;

	/** Places on its far sides that those who cross it go to: the gate, the street, the square. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	TArray<FName> Through;

	/** A party stands together at this point (x, y in cm) before it sets off, as at a gate; zero: no party. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	FVector2D PartyAt = FVector2D::ZeroVector;

	/** Those who stand about stand within this share of its radius of its middle, its circles within TalkShare (piece E5: Gate Court's at its edges looked thin from the gate). */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0.1", ClampMax = "1"))
	float StandShare = 0.65f;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0.1", ClampMax = "1"))
	float TalkShare = 0.55f;
};

/** Who gets a line in the system channel when they log in or out. */
UENUM()
enum class EBSAIAnnounce : uint8
{
	Nobody,
	/** Only heroes of the player's guild and party, as a live MMO does. */
	GuildAndParty,
	Everyone
};

/**
 * The AI players' wiring and tuning, as text in Config/DefaultGame.ini under
 * [/Script/BrokenSky.BSAIPlayerSettings]. Distances are centimetres, speeds centimetres a second,
 * times seconds, angles degrees.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: AI players"))
class BROKENSKY_API UBSAIPlayerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSAIPlayerSettings* Get() { return GetDefault<UBSAIPlayerSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---------------------------------------------------------------- switches and data

	/** The master switch. Off: no AI player is ever spawned (the test commands still work). */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bEnabled = true;

	/**
	 * Levels where the population starts by itself when play begins: a level whose name contains one of
	 * these words. On any other level (L_Dev) nothing spawns until a test asks (BSAISpawn).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	TArray<FString> AutoStartMaps = { TEXT("L_Zone") };

	/**
	 * Online (piece F of the online plan): the crowd runs on a dedicated server as the server's own, and every client
	 * joined to it sees the same AI players. On since 12 Dec 2026, when lane online had run the online set with them
	 * (BSAIPlayerOnline.cpp says what runs on a server and what is not online yet). Off: on a server no AI player comes;
	 * a test that wants an empty world says so for its server (run_online.ps1 -NoCrowd):
	 * -ini:Game:[/Script/BrokenSky.BSAIPlayerSettings]:bOnServer=False
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bOnServer = true;

	/**
	 * Online: the crowd fills a realm up to this many players in all, real and AI together. For each
	 * real player who joins one AI player leaves; when a real player leaves an AI player comes back; with this many real
	 * players or more there is no AI player. A number in Population (a load test's) holds in its place, whoever joins.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start", meta = (ClampMin = "0"))
	int32 RealmPlayers = 20;

	/**
	 * Online (piece N): the crowd's own emotes run on a server (the dance where a step has the design's word for it, a
	 * laugh in a circle near a player), through the heroes' emote components (BSAIPlayerEmotesOnline.cpp). Off: shut on a
	 * server, as before 12 Dec 2026. It says nothing about single player.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bEmotesOnServer = true;

	/**
	 * On a dedicated server the AI players sit: on the level's seats through the heroes' seat components, on the ground (a
	 * step of theirs, or before they log out) through their emote components. Off: they stand there, as before
	 * 12 Dec 2026. It says nothing about single player.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bSitOnServer = true;

	/**
	 * Online (piece N): where the crowd runs on a server, its people ride there as in single player, and every client sees
	 * them in the saddle (BSAIPlayerRideOnline.cpp). Off: they go on foot, as before piece N; for the measure of its cost
	 * (Tools/Tests/online_aiplayers_perf_walk_a.txt). Nothing in single player.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bRideOnServer = true;

	/** Online (piece N): the same for the wing down the glide line. Off: nobody of the server's crowd takes it. */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bGlideOnServer = true;

	/**
	 * On a dedicated server an AI player may fill a place that is left in a real players' party: he follows its leader and
	 * fights there (BSAIPlayerPartyOnline.cpp; who may ask him is Party/BSPartySubsystem.h's). Off: no AI player can be
	 * asked, as before. It says nothing about single player.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bPartyOnServer = true;

	/**
	 * Online (piece S): the crowd talks on a server: its lines said aloud and in the zone channel reach the players who hear
	 * them, each in his own language, and an AI player answers an emote or a whisper (BSAIPlayerChatOnline.cpp). Off: he is
	 * silent there, as before. It says nothing about single player.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	bool bChatOnServer = true;

	/** Levels that use the zone plan's roads and the design's places. Other levels get the test routes built in code. */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	TArray<FString> ZoneMaps = { TEXT("L_Zone") };

	/** How many AI players are online at once. 0 takes what the design says (ai_players.json, population.concurrent), or 120 without it; on a server 0 fills the realm (RealmPlayers). */
	UPROPERTY(EditAnywhere, Config, Category = "Start", meta = (ClampMin = "0"))
	int32 Population = 0;

	/** The seed of every random choice, so two runs of a test match. 0 takes the clock. */
	UPROPERTY(EditAnywhere, Config, Category = "Start")
	int32 Seed = 15112026;

	/** Folder under Content/ with the JSON the game reads at start. Tools/AIPlayers/sync_data.py fills it. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString DataFolder = TEXT("BrokenSky/Data");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString RosterFile = TEXT("ai_players.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString LinesFile = TEXT("lines.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString PlacesFile = TEXT("places.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString ClassesFile = TEXT("classes.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString NamesFile = TEXT("names.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString ZonePlanFile = TEXT("zone_plan.json");

	/** Lanes the design proposes (places.json, roads.proposals) that AI players walk until the zone plan has them. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	TArray<FString> DesignRoads = { TEXT("valley_road"), TEXT("village_lane") };

	/** A place off the routes is tied to the nearest one by a straight link no longer than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Data", meta = (ClampMin = "0", Units = "cm"))
	float PlaceLinkDistance = 40000.f;

	/** The place heroes walk out through when they leave the zone and new ones walk in by. */
	UPROPERTY(EditAnywhere, Config, Category = "Population")
	FName LeaveByPlace = TEXT("pl_valley_gate");

	/** A hero nearer than this to that place walks out through it; one further away sits down and fades. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "cm"))
	float LeaveWalkDistance = 30000.f;

	/** The body of an AI player. Empty: BSHeroCharacter. A Blueprint child can be named here later. */
	UPROPERTY(EditAnywhere, Config, Category = "Data", meta = (MetaClass = "/Script/BrokenSky.BSHeroCharacter"))
	FSoftClassPath HeroClass;

	/** Where the population should stand, by place. Places not named here are only visited. */
	UPROPERTY(EditAnywhere, Config, Category = "Population")
	TArray<FBSAIPlaceShare> PlaceShares;

	// ---------------------------------------------------------------- coming and going

	/** One AI player leaves the zone every so often (the design: every three to six minutes), and another comes in. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "1", Units = "s"))
	float ChurnMinSeconds = 180.f;

	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "1", Units = "s"))
	float ChurnMaxSeconds = 360.f;

	/** At least this long between two logins, so the crowd fills one by one. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "s"))
	float LoginGapMinSeconds = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "s"))
	float LoginGapMaxSeconds = 12.f;

	/** Someone who logged out stays away at least this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "s"))
	float OfflineMinSeconds = 120.f;

	/** Seconds a hero stands still before it vanishes on logging out. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "s"))
	float LogoutSeconds = 8.f;

	UPROPERTY(EditAnywhere, Config, Category = "Population")
	EBSAIAnnounce AnnounceLogins = EBSAIAnnounce::GuildAndParty;

	/** Chance that someone who comes in says hello in the zone channel, and that someone leaving says goodbye aloud. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", ClampMax = "1"))
	float HelloChance = 0.5f;

	/** Share of the online players who travel in a party of two to five. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", ClampMax = "1"))
	float PartyShare = 0.22f;

	/** Seconds between two looks at the places' head counts; one hero is sent where people are missing. */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "1", Units = "s"))
	float BalanceSeconds = 6.f;

	// ---------------------------------------------------------------- simulation levels

	/** Nearer than this to the player an AI player is simulated in full: physics, steering, reactions. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0", Units = "cm"))
	float FullRadius = 4500.f;

	/** Nearer than this it has a body that slides along its route with no physics; beyond it is only counted. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0", Units = "cm"))
	float CheapRadius = 16000.f;

	/** A level is left only this much beyond its radius, so a hero at the edge does not flicker. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "1"))
	float LevelHysteresis = 1.15f;

	/**
	 * 30 Nov 2026: only those in the player's sight act in full. Beyond this distance a hero whose body the camera
	 * has not drawn within FullSeenSeconds is simulated cheap (his body slides along its way with no physics) until he
	 * is drawn again; one of the player's party, one in the air and one nearer than this stay full. 0: off.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0", Units = "cm"))
	float FullUnseenRadius = 1500.f;

	/** Drawn within this many seconds counts as seen (FullUnseenRadius). */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0.05", Units = "s"))
	float FullSeenSeconds = 0.5f;

	/** An AI player's body is not drawn beyond this distance from the camera (its worn pieces have their own, nearer). 0: always drawn. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0", Units = "cm"))
	float BodyDrawDistance = 12000.f;

	/** Never more than this many in full simulation; the nearest win. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0"))
	int32 MaxFull = 48;

	/** Never more than this many bodies in the level (full and cheap together). */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0"))
	int32 MaxBodies = 110;

	/** Bodies spawned or removed in one frame at most. A hero's body takes about 2 ms to spawn, so one a frame keeps the frame even. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "1"))
	int32 BodyChangesPerFrame = 1;

	/** Seconds between two looks at who is at which level. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0.05", Units = "s"))
	float LevelSeconds = 0.25f;

	/** Updates a second of a cheap body's place. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "1"))
	float CheapHz = 20.f;

	/**
	 * Between two of those updates a cheap body that somebody sees is eased every frame from where it was shown to the
	 * place it was last given (ABSAIPlayerController::CarryKinematic; 2 Dec 2026: far riders moved in steps).
	 * Off: it is set at each new place at once and stands until the next.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation")
	bool bCheapCarry = true;

	/** Updates a second of a counted (bodiless) player's place. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0.2"))
	float AbstractHz = 2.f;

	/** Decisions a second of one AI player. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation", meta = (ClampMin = "0.5"))
	float ThinkHz = 4.f;

	/** A cheap body is put on the ground with one line trace per update. Off: it keeps the route's height. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation")
	bool bCheapGroundTrace = true;

	/** AI players walk through each other and the player, as in a live MMO; steering keeps them apart. */
	UPROPERTY(EditAnywhere, Config, Category = "Simulation")
	bool bBodiesBlockEachOther = false;

	// ---------------------------------------------------------------- moving

	/** Walking pace on foot. The hero's run speed is its own (600). */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm/s"))
	float WalkSpeed = 210.f;

	/** Share of AI players' trips on foot that are walked, not run (live players run nearly everywhere). */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", ClampMax = "1"))
	float WalkChance = 0.18f;

	/** Each hero's own pace differs by up to this share, so a crowd does not march in step. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", ClampMax = "0.5"))
	float SpeedSpread = 0.07f;

	/** How far ahead on its path a hero aims. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "10", Units = "cm"))
	float LookAhead = 220.f;

	/** The same on a mount. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "10", Units = "cm"))
	float MountedLookAhead = 520.f;

	/** Degrees a second an AI player's heading turns on foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "10"))
	float TurnRate = 420.f;

	/** The same on a mount. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "10"))
	float MountedTurnRate = 170.f;

	/** Degrees a second a standing hero turns to face something. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "10"))
	float FaceTurnRate = 260.f;

	/** A hero keeps this far from the middle of a road at most, as a share of the road's half width. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", ClampMax = "1"))
	float LaneShare = 0.8f;

	/** Half width of the strip a hero may use where the route has no road under it (a leg across a square). */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float OffRoadHalfWidth = 160.f;

	/** Closer than this to a spot counts as there. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "5", Units = "cm"))
	float ArriveRadius = 45.f;

	/** Heroes closer than this push apart. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float SeparationRadius = 150.f;

	/** The same on a mount. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float MountedSeparationRadius = 260.f;

	/** How hard the push apart is against the pull along the path (1: as strong). */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0"))
	float SeparationWeight = 1.6f;

	/** Someone this close ahead makes a hero give way: step to its right for one coming, slow behind one going. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float GiveWayDistance = 340.f;

	/** A hero keeps this far from a cliff edge marked in the data. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float CliffMargin = 220.f;

	/** A road leg at least this long is ridden. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float RideMinLength = 6000.f;

	/** A step the design says is walked is still ridden where the road allows if the whole way is longer than this (someone who logged in at the far end of the zone). */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm"))
	float WalkTripMaxLength = 25000.f;

	/** Gallop of a counted player with no mount spec to ask. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0", Units = "cm/s"))
	float DefaultGallopSpeed = 1150.f;

	/** Share of the gallop an AI player rides at. */
	UPROPERTY(EditAnywhere, Config, Category = "Moving", meta = (ClampMin = "0.1", ClampMax = "1"))
	float RideSpeedShare = 0.92f;

	// ---------------------------------------------------------------- stuck

	/** Moving less than this share of its pace for StuckSeconds counts as stuck. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0", ClampMax = "1"))
	float StuckSpeedShare = 0.25f;

	/** First answer after this long: step aside and take the other side of the road. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.2", Units = "s"))
	float StuckSeconds = 1.5f;

	/** Second answer after this long: jump. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.2", Units = "s"))
	float StuckJumpSeconds = 3.f;

	/** Last answer after this long: the hero is put on its path a little further on. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.2", Units = "s"))
	float StuckTeleportSeconds = 6.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0", Units = "cm"))
	float StuckTeleportAhead = 300.f;

	// ---------------------------------------------------------------- groups

	/** A circle of talkers stands this far from its middle, plus a little for each member. */
	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "30", Units = "cm"))
	float GatherRadius = 120.f;

	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "1", Units = "s"))
	float GatherMinSeconds = 45.f;

	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "1", Units = "s"))
	float GatherMaxSeconds = 150.f;

	/** Seconds between two lines of a talking circle. */
	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "0.5", Units = "s"))
	float SmallTalkMinGap = 3.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "0.5", Units = "s"))
	float SmallTalkMaxGap = 9.f;

	/** A party member keeps this far behind its leader for each row, and this far to the side. */
	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "0", Units = "cm"))
	float FormationBack = 190.f;

	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "0", Units = "cm"))
	float FormationSide = 150.f;

	/** The formation opens by this factor on mounts. */
	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "1"))
	float MountedFormationScale = 1.7f;

	// ---------------------------------------------------------------- the player's party in a fight (BSAIPlayerFight.cpp)

	/** The AI players in the player's party are units of combat and fight beside him. Off: they stand by, as before piece D. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight")
	bool bPartyFights = true;

	/** A member's hands: seconds between two decisions (a target, a skill). */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0.05", Units = "s"))
	float FightThinkSeconds = 0.2f;

	/** What attacks the player or a member within this distance of the player is fought. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0", Units = "cm"))
	float FightReach = 6000.f;

	/** A member's body turns to its target at this rate. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "30"))
	float FightTurnRate = 720.f;

	/** A mender heals whoever of the party is lowest, once that one is under this share of his health. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0", ClampMax = "1"))
	float FightHealBelow = 0.9f;

	/** A ward (Warding Glow) goes on one of the party who is being bitten and is under this share. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0", ClampMax = "1"))
	float FightWardBelow = 0.9f;

	/** A member guards (the knight's Stand Fast) under this share of his health, or at once when a creature fights another of the party near him: the guard draws it. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0", ClampMax = "1"))
	float FightGuardBelow = 0.6f;

	/** A member who fell stands again this long after the fight is over... */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0", Units = "s"))
	float MemberReviveSeconds = 5.f;

	/** ...beside the player, with this share of his health. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight", meta = (ClampMin = "0.01", ClampMax = "1"))
	float MemberReviveShare = 0.4f;

	/** A member's fights to the log (LogBrokenSky): who takes which target, falls, stands again. */
	UPROPERTY(EditAnywhere, Config, Category = "Fight")
	bool bFightLog = true;

	// ---------------------------------------------------------------- chat pacing

	/** Seconds between two lines in the zone channel with a full zone (fewer players: slower). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0.5", Units = "s"))
	float ZoneChatMinGap = 15.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0.5", Units = "s"))
	float ZoneChatMaxGap = 30.f;

	/** The population the zone gaps are meant for (the design: one line every 15 to 30 s with 80 online). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1"))
	int32 ZoneChatFullPopulation = 80;

	/** Chance that the zone channel's next turn is a question someone else answers (lines.json, conversations). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", ClampMax = "1"))
	float ConversationChance = 0.3f;

	/** Online: seconds before an AI player answers the same player's whispers again. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float WhisperAnswerRestSeconds = 20.f;

	/** Seconds before the next voice of a conversation answers. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0.5", Units = "s"))
	float ReplyMinSeconds = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0.5", Units = "s"))
	float ReplyMaxSeconds = 8.f;

	/** An AI player who stands or sits somewhere says something aloud about this often (the design: once in 60 to 120 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float SayMinGap = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float SayMaxGap = 120.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float GuildChatMinGap = 30.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float GuildChatMaxGap = 60.f;

	/** However many stand in earshot, their idle chatter and circle talk come at least this far apart (greetings and answers are not held back). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float SayHeardMinGap = 4.f;

	/** A stray whisper from someone, as happens in a live game (the design: every 10 to 20 minutes). 0 never. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float StrayWhisperMinGap = 600.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float StrayWhisperMaxGap = 1200.f;

	/** Seconds between two tries to start a group scene (a dance on the fountain, a guild meeting, a trade). */
	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "1", Units = "s"))
	float SceneMinGap = 25.f;

	UPROPERTY(EditAnywhere, Config, Category = "Groups", meta = (ClampMin = "1", Units = "s"))
	float SceneMaxGap = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float PartyChatMinGap = 30.f;

	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1", Units = "s"))
	float PartyChatMaxGap = 80.f;

	/** The same hero does not speak in the zone channel again within this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float SpeakerRestSeconds = 90.f;

	/** The same text is not said again within this long while another line fits. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float LineRepeatSeconds = 300.f;

	/** Chance that a hero says something on arriving at a spot (heard only near it). */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", ClampMax = "1"))
	float ArriveLineChance = 0.12f;

	// ---------------------------------------------------------------- reactions to the player

	/** A standing AI player may greet the player who walks up this close. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float GreetRadius = 600.f;

	/** The player counts as walking up when slower than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm/s"))
	float GreetMaxPlayerSpeed = 650.f;

	/** Seconds between two greetings by anyone, and before the same hero greets again. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float GreetGapSeconds = 7.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float GreetAgainSeconds = 180.f;

	/** The numbers of the design (reactions, rx_greet) replace this one and GreetAgainSeconds when the file is there. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", ClampMax = "1"))
	float GreetChance = 0.35f;

	/** Seconds a hero keeps looking at the player after greeting. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float GreetLookSeconds = 4.f;

	/** The player riding faster than this past a hero within RidePastRadius may get a word. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm/s"))
	float RidePastSpeed = 800.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float RidePastRadius = 1200.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float RidePastGapSeconds = 18.f;

	/** Chance that a hero the player rides past has a word for the mount, and how long before the same hero has another. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", ClampMax = "1"))
	float RidePastChance = 0.2f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float RidePastAgainSeconds = 240.f;

	/** A recruiter whispers a guild invite to a player with no guild who stands this near for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float GuildInviteRadius = 800.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float GuildInviteStandSeconds = 5.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", ClampMax = "1"))
	float GuildInviteChance = 0.7f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float GuildInviteGapSeconds = 600.f;

	/** An AI player the player waves, bows or cheers at within this distance answers in kind. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float EmoteAnswerRadius = 1000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", ClampMax = "1"))
	float EmoteAnswerChance = 0.9f;

	/** A hero steps aside when the galloping player would pass this close within DodgeSeconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float DodgeWidth = 170.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float DodgeSeconds = 1.1f;

	/** Seconds between two whispered group invites to the player. 0 never invites. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float InviteMinGap = 150.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "s"))
	float InviteMaxGap = 420.f;

	/** An invite nobody answers lapses after this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "1", Units = "s"))
	float InviteLapseSeconds = 60.f;

	/**
	 * A quest whose own party asks the player in (the design's reaction rx_party_invite: "the player has The Dark Beacon,
	 * is within 40 m of the Watch's Post, and a tower party has three members"). None: no such invite. The reaction's
	 * chance and cooldown come from ai_players.json; PartyInviteGapSeconds is the cooldown if the data has none.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions")
	FName PartyInviteQuest = TEXT("q_the_dark_beacon");

	/** The kind of AI player whose party asks, and the place the player must be near. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions")
	FName PartyInviteArchetype = TEXT("tower_party");

	UPROPERTY(EditAnywhere, Config, Category = "Reactions")
	FName PartyInvitePlace = TEXT("pl_watch_post");

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float PartyInviteRadius = 4000.f;

	/** The party that asks is at most this far from the player: an invite from over the hill would be nobody's. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "0", Units = "cm"))
	float PartyInviteReach = 8000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Reactions", meta = (ClampMin = "1", Units = "s"))
	float PartyInviteGapSeconds = 300.f;

	/** Voices whose invite lines name another place (the boars, the Grounded Rock, Cragback): another of the party speaks. */
	UPROPERTY(EditAnywhere, Config, Category = "Reactions")
	TArray<FName> PartyInviteOtherVoices = { TEXT("keen"), TEXT("loud"), TEXT("trader") };

	// ---------------------------------------------------------------- seats of the level (BSAIPlayerSeats.cpp)

	/** AI players sit on the level's seats (the quests' table: the benches, the fountain's ring). Off: they sit on the ground as before, and still keep off the seats' tops. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	bool bSeats = true;

	/** Of the seats an AI player may take, never more than this share is taken by AI players at once: the player always finds one. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", ClampMax = "1"))
	float SeatShare = 0.5f;

	/** One who only stands about at a place with seats goes to sit instead this often. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", ClampMax = "1"))
	float SeatIdleChance = 0.5f;

	/** He chooses his seat when he is this near to the place's edge, not from across the zone: a seat is not kept for somebody a ride away. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatChooseDistance = 2500.f;

	/** He stays seated between these, his own number each time. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "1", Units = "s"))
	float SeatMinSeconds = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "1", Units = "s"))
	float SeatMaxSeconds = 90.f;

	/** After his time he rises with the clip and stands this long before he walks on. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "s"))
	float SeatRiseSeconds = 1.1f;

	/** In the rise's last part he steps this far forward off the seat's point, so that his body is clear of the seat's front when it wakes (else it is pushed up onto the seat). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatRiseStepOff = 30.f;

	/** A seat belongs to every place whose edge is no further from it than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatPlaceReach = 1500.f;

	/** One who walks to a seat with a body of his own has arrived this near to its point: the last step is eased, the seat's front is in his way. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatArriveDistance = 80.f;

	/** A seat with another body this near to its point is not sat on (the quests' own measure is 55). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatBlockedRadius = 55.f;

	/** A thing's top reaches this far beyond the middles of its seats (a bench's ends, the ring's width). */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatTopReach = 30.f;

	/** Nobody stands, idles or walks nearer to a thing's top than this, except on his way to a seat of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats", meta = (ClampMin = "0", Units = "cm"))
	float SeatKeepOff = 110.f;

	/** Views kept clear (the fountain's hands from the square's main approach): a point to stand at inside one of these wedges (a spot, a place in a circle, a standing party's ring) is mirrored over the wedge's nearer side, as far from the middle. Seats and the ways through are not touched. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	TArray<FBSAIClearView> ClearViews;

	/** Seat events to the log (who goes to which seat, sits, rises, yields). The console switch is BSAISeatLog 1. */
	UPROPERTY(EditAnywhere, Config, Category = "Seats")
	bool bSeatLog = false;

	// ---------------------------------------------------------------- gliders

	/** An AI player on the glide line flies with the wing every hero has (the move lane's component). Off: nobody takes the glide line, they go by the roads. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide")
	bool bGlideWithWing = true;

	/** At the Leap he runs from the mark to the wall's open edge and jumps; if the wing has not opened this long after he set off, he is put into the air (below). */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "s"))
	float GlideLaunchSeconds = 6.f;

	/** The open edge is looked for from the mark this far, to both sides of the line's own direction by this angle. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "100", Units = "cm"))
	float GlideEdgeReach = 1600.f;

	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float GlideEdgeAngle = 70.f;

	/** A drop is an edge with no ground this far under it. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "100", Units = "cm"))
	float GlideEdgeDrop = 600.f;

	/** He jumps this far before the edge. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float GlideJumpBefore = 220.f;

	/** If the wing did not open in that time he is put into the air this far along the line, where it opens at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float GlideRescueRun = 4000.f;

	/** One who comes into sight on the line is at least this high over the ground under him. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "0", Units = "cm"))
	float GlideMinHeight = 600.f;

	/** A flight that has not ended after this many times the line's length at the wing's cruise is ended where he is. */
	UPROPERTY(EditAnywhere, Config, Category = "Glide", meta = (ClampMin = "1"))
	float GlidePatience = 1.6f;

	// ---------------------------------------------------------------- the ground a hero can have walked to (BSAIPlayerGround.cpp)

	/** A body is put only on ground a hero can have walked to (off: on the first solid thing from above, as before 21 Nov). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bWalkableGround = true;

	/** Ways go round buildings and points move out of them (off: straight legs, as before 21 Nov). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bOpenWays = true;

	/** A way is looked at in pieces this long, at the height of a knee and of a chest over the ground at their ends. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "50", Units = "cm"))
	float WayPiece = 300.f;

	/** One look over four of those pieces at a time first: where nothing but the land stands in the room over them, they are
	 *  open (off: every piece with its own lines and ball, as before 13 Dec 2026; the same answers, only slower). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bWayRoomLook = true;

	/**
	 * The end of the routes at a place whose own point lies on a thing no step leads down from (the forge's: the top of its
	 * hearth) moves back along its link to the last open ground before the thing. Off, as before 15 Dec 2026, every way from
	 * there ran straight through the smithy's posts (a test's "before").
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bWaysEndInTheOpen = true;

	/**
	 * The flood of the open cells (15 Dec 2026, the ways part two): once the routes' ends are in the open, a search from each
	 * open place's end over every cell from which a body walks to it, by the same steps the way search takes, over the place's
	 * draw circle and FloodMargin more. It is spread over the frames with FloodMsPerTick as its aim for one: a piece of it (a
	 * cell, a place's grid laid out, a spot looked at) may go past that (measured: 4.3 ms at the worst in single player, 6.2 ms
	 * on a server). Off: no flood.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bFloodPlaces = true;
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0.1"))
	float FloodMsPerTick = 2.f;
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0"))
	float FloodMargin = 500.f;
	/**
	 * Where a place's flood is done and reached the rim of its circle (or the road's end of its link), a point to stand at in it
	 * is taken only on a cell the flood reached, within a step of the height it reached it, with a straight step from the point to
	 * the cell's middle (StandIsOpen). Until then, at a place whose flood says nothing, and beyond its circle: the rule it had.
	 * Off: the rule it had.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bStandsOnFlood = true;
	/**
	 * With bStandsOnFlood: a spot of the design that its place's flood did not reach is given out at the nearest reached cell within
	 * this many cm of it, at the same place (a clear stand, the flood's word yes there, no other spot within 130 cm); with none so
	 * near, it is not given out (15 Dec 2026: 3 m). A seat is not moved: one not reached is not given out. 0: the spots
	 * stay as the design has them.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0"))
	float FloodSpotMove = 300.f;

	/**
	 * A point moved out of a building stands this far before its wall. 110 until 2 Dec 2026: the spots the design has
	 * inside a hall with no inside stood in a row a metre from its side wall, in the nooks between its buttresses, and
	 * read as people stuck in the house's corner (earlier version). Now they stand in the open before it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "30", Units = "cm"))
	float WallKeepOff = 280.f;

	/**
	 * A way is open only where a body has room on it: beside the way's own line, this far to either side at the
	 * height of a chest, nothing stands (task ai-001, 2 Dec 2026). Until then a way was looked along with lines of no
	 * width, so it ran a hand's breadth past a buttress or a house's corner; the body that walked it met the corner,
	 * asked its way again, met it again and stood where it was. 0: lines of no width, as before.
	 * It is a hero's own half width (his capsule, 38 cm), no more: with 45 the stalls of Market Row left too few
	 * ways open (the whole map's check of 2 Dec: 43 bodies held up there against 7 before).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float WayBodyRoom = 38.f;

	/** ... and keeps this far from every wall and thing round it (wider than WallElbowRoom: it is not in a nook). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float MovedOutElbowRoom = 150.f;

	/**
	 * At a gate nobody stands in the way through: a spot of a
	 * place of the kind gate keeps this far from the middle line of the road that runs through it, beside the road's
	 * own half width. 0: spots stay where the design's ring put them, in the gateway.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float GatewayClear = 220.f;

	/**
	 * ... and this far from every person posted at the gate (a road warden outside each post stands on the same line
	 * beside the road: the judge's look, 3 Dec 2026, found three AI players in a clump on the warden), and from the
	 * gate's other spots. A spot that is too near is slid along the road, away from the gate's line first.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float GatewayPersonRoom = 260.f;

	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "50", Units = "cm"))
	float GatewayApart = 160.f;

	/** How many cells of the ground the search for a way round a thing may look at before he goes as near as he can get. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "100"))
	int32 WayCellBudget = 1000;

	/**
	 * The thinking spread over frames (fx-next-10dec, 10 Dec 2026). A way searched cell by cell (round a thing in it) that
	 * is not known yet gets at most WaySearchMsPerFrame of a frame. One that needs longer goes on in the next frames, and
	 * the AI player who asked for it stands where he is until it has ended. Then he sets off on the very way he would
	 * have had at once. Off: every search runs to its end in the frame that asks for it, as before 10 Dec 2026. Such a
	 * search held a server's tick, or a frame in single player, 50 to 450 ms (piece F's runs).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bSpreadWays = true;

	/** The time a frame gives the searches for ways cell by cell while the thinking is spread. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0.5", Units = "ms"))
	float WaySearchMsPerFrame = 3.f;

	/** A point to stand at keeps this far from a wall (the room for his shoulders). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float WallElbowRoom = 60.f;

	/** Ways and points kept out of buildings to the log (each bend, each cut, each point moved). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	bool bWayLog = false;

	/** A thing's top this far over the land is ground only where a hero can have walked to it (a road at its height, or steps down to the land). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float GroundRise = 150.f;

	/** A top a body stands on has ground this far to its sides (on three of four at least): a wall's coping or a beam is not ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float GroundBodyHalfWidth = 35.f;

	/**
	 * Inside a building: a thing over his head and, of 24 lines out from his chest (12 m), at least this many meet a thing.
	 * A doorway lets two to five out, so a wall on all 24 (IsWalledIn) let a point in the inn or a house stay there (COMBAT,
	 * 21 Nov; e4a, 22 Nov); a porch, an awning or an arcade leaves half of them free.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "12", ClampMax = "24"))
	int32 InsideRays = 19;

	/** A top steeper than this (the up part of its normal) more than GroundRise over the land is a roof, wherever it leads. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", ClampMax = "1"))
	float RoofSlopeZ = 0.7f;

	/**
	 * The ground's own trace refuses a top steeper than RoofSlopeZ as a roof only this high over the land or higher
	 * (polish-001: a roof's slope begins over a door's height, chosen as 200 cm). Below it, a low steep face (a step's
	 * side, a rock, a ramp) is taken or refused as before the rule (the judge's read: a walkable ramp is no roof).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float RoofLeastRise = 200.f;

	/** The room a body needs where it is sent to stand: a capsule from 20 cm over its ground (a table, a counter, a wall there is in the way). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "10", Units = "cm"))
	float StandRadius = 34.f;

	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "30", Units = "cm"))
	float StandHalfHeight = 88.f;

	/** A far body's every step is looked at with a sphere this wide at his chest (100 cm over his ground): a thing in it stops him (piece E6). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "5", Units = "cm"))
	float StepSweepRadius = 22.f;

	/** A thing's top more than this over the land, with ground lower by more than this on two opposite sides, is a small top: no stand, no place for a body (a cart, a table, a crate; piece E7). */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "10", Units = "cm"))
	float SmallTopRise = 35.f;

	/** How far from the point the ground on its sides is asked for a small top. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "30", Units = "cm"))
	float SmallTopReach = 90.f;

	/** Nobody comes into the world (a login) or leaves it (a logout) nearer the player than this: he comes at a road point further off and walks in, he walks out to one before he goes (piece E7). */
	UPROPERTY(EditAnywhere, Config, Category = "Population", meta = (ClampMin = "0", Units = "cm"))
	float NoPopRadius = 4000.f;

	/** A step a hero takes up or down without a jump: the search for a walkable way goes by such steps. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "10", Units = "cm"))
	float GroundStep = 55.f;

	/** The search for a walkable way looks at the ground in cells this wide. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "20", Units = "cm"))
	float GroundCell = 50.f;

	/**
	 * Meshes whose tops are never ground, by the beginning of their names: a tree's crown (task ai-001, 2 Dec 2026).
	 * A wood's crowns join into one top with more cells than GroundCellBudget, which made it "a terrace": a far rider
	 * whose ground was looked for under trees was set on the crowns and rode ten metres up until the wood ended. Empty: as before.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ground")
	TArray<FString> NeverGroundMeshes = { TEXT("SM_Tree_") };

	/** A top with more cells than this joined by steps is ground (a terrace, a deck): no roof is that large. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "100"))
	int32 GroundCellBudget = 4000;

	/** A bridge or a stair of the routes this near, at the top's own height, makes it ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Ground", meta = (ClampMin = "0", Units = "cm"))
	float GroundRoadReach = 500.f;

	// ---------------------------------------------------------------- the crowd as different people (BSAIPlayerCrowd.cpp)

	UBSAIPlayerSettings();

	/**
	 * Nobody the hero's twin, no two neighbours twins: who is online is chosen for a spread of looks, a point to stand
	 * at is chosen away from one of the same look, a circle and a party take different looks, each has his own height.
	 * False: all of it off, as before 21 Nov 2026 (a test's "before").
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	bool bVariedCrowd = true;

	/** Two of one look (the same body, the same class's gear, what the gear's rows put on him in the same colours) do not stand within this of each other where another point is to be had. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float TwinRadius = 1500.f;

	/** Two in the same body with other gear keep this far apart where they can. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float SameBodyRadius = 500.f;

	/** Nobody who wears the player's body stands within this of him: such a one is not online while another of his kind can be. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float PlayerTwinRadius = 2000.f;

	/** Where a place has no point free of a twin, a point of another place within this of it is taken. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float TwinOtherPlaceReach = 4500.f;

	/** Each AI player's height against his body's own, by his people; his share between Min and Max comes from his id in the roster and never changes. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FBSAIHeightRange> HeightRanges;

	/** For a people with no row. 0: everybody at his body's own height. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", ClampMax = "0.15"))
	float HeightSpread = 0.04f;

	/** Weapons in the hands while the design's word for what he does is one of these (the others carry them stowed). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FName> DrawnWords;

	/**
	 * Custom primitive data on a hero's body, for the heroes' material once it reads it (agents/reports/AIPLAYERS.for-hero.diff):
	 * four floats from this index for the person's tint (r, g, b, 1), four for his hair's colour, four for his skin's tone.
	 * Below 0: nothing is set.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	int32 PersonDataIndex = 0;

	/** How far a person's tint strays from white (his cloth and metal a shade warmer, cooler, lighter or darker). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", ClampMax = "0.3"))
	float PersonTintSpread = 0.07f;

	// ---- faces, not backs

	/** People who stand about turn to each other in loose groups, a talker turns to whom he talks to, and one who stands alone with his back to the player turns to a profile. False: as before (a spot's own facing). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	bool bFaces = true;

	/** One who comes to stand turns to someone who stands within this of him. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float GroupReach = 420.f;

	/** A loose group is never more than this many turned to each other. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "2"))
	int32 GroupMost = 4;

	/** Of those who stand alone at a landmark's foot (the fountain), this share look out over the square, the rest at the landmark. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", ClampMax = "1"))
	float LookOutShare = 0.6f;

	/** One who stands alone within this of the player with his back to him turns to a profile or a face when he next looks about. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float FaceTurnReach = 3000.f;

	/** ...with this chance at each look about (every 5 to 14 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", ClampMax = "1"))
	float FaceTurnChance = 0.75f;

	/** One who speaks aloud turns to the nearest who stands within this of him, for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float TalkReach = 500.f;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "s"))
	float TalkTurnSeconds = 5.f;

	// ---- the new places: stalls, the court's fountain, riders at a walk

	/** A static mesh of the level whose name has this word is a stall (not one whose name has "Cloth"): a point to browse at is laid before its counter. Empty: none. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	FString StallMeshWord = TEXT("Stall");

	/** The customer stands this far from the stall's middle, on its counter's side (the stall's yaw plus 90 degrees, as the village's and the city's layouts place them). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "50", Units = "cm"))
	float StallFront = 200.f;

	/** One who browses the stalls stays this long at each. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "1", Units = "s"))
	float StallBrowseMin = 8.f;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "1", Units = "s"))
	float StallBrowseMax = 22.f;

	/** One who only stands about at a place with stalls stands at a stall with this chance. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", ClampMax = "1"))
	float StallIdleChance = 0.4f;

	/** A rider goes at a walk inside these places (the square, the court). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FName> RiderWalkPlaces;

	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "50", Units = "cm/s"))
	float RiderWalkSpeed = 280.f;

	/** Room left between a point moved out of a view kept clear and the view's edge: one stops up to ArriveRadius short of his point, on the side he comes from. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd", meta = (ClampMin = "0", Units = "cm"))
	float ClearViewRoom = 100.f;

	/** Roads that run through a thing, and the ways round it. A row here takes the place of the built-in one of the same road. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FBSAIRoadRound> RoadRounds;

	/** Roads whose routes end before their line does (a shut gate). A row here takes the place of the built-in one of the same road. */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FBSAIRoadEnd> RoadEnds;

	/** Basins for the test's watch (the fountains with seats on their ring are found from the seats). */
	UPROPERTY(EditAnywhere, Config, Category = "Crowd")
	TArray<FBSAIBasin> Basins;

	// ---------------------------------------------------------------- the towns' public places (BSAIPlayerTown.cpp)

	/** Keep the towns' public places peopled. False: who is where is the design's routines alone, as before 22 Nov 2026. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	bool bTownLife = true;

	/** The places (Gate Court, the market row, Dawnglade's square, its inn). Rows here take the place of the built-in ones whole. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	TArray<FBSAITownPlace> TownPlaces;

	/** Seconds between two looks at the places' head counts; each look asks at most one AI player to each place that is short. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0.25", Units = "s"))
	float TownSeconds = 1.5f;

	/** One who is asked spends this long of his day at the place (sitting, talking, standing, crossing it), then goes on with his own day. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "10", Units = "s"))
	float TownStayMinSeconds = 300.f;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "10", Units = "s"))
	float TownStayMaxSeconds = 720.f;

	/** After that he is not asked again for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "s"))
	float TownRestSeconds = 240.f;

	/** The design's kinds whose day is in the towns: asked first. Another kind's distance counts TownOtherKindFactor times. */
	UPROPERTY(EditAnywhere, Config, Category = "Town")
	TArray<FName> TownKinds;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "1"))
	float TownOtherKindFactor = 4.f;

	/**
	 * Of those it asked, a place counts as there only who is in it or within this of its middle: about a minute's ride (a
	 * gallop of 11.5 m/s at 0.92). One asked from two kilometres rides in for minutes, and while he was counted the place
	 * asked nobody nearer (e3b). Who is within it is asked first; one asked from beyond it gives way to one near and free
	 * when the place has asked as many as it may.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "cm"))
	float TownHoldReach = 60000.f;

	/** How long one stays at each thing he does there: on a seat, in a circle, standing about. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "5", Units = "s"))
	float TownDoMinSeconds = 35.f;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "5", Units = "s"))
	float TownDoMaxSeconds = 100.f;

	/** One who crossed the place, on foot or in the saddle, waits this long at its far side before he comes back. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "s"))
	float TownCrossPauseMin = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "s"))
	float TownCrossPauseMax = 10.f;

	/** The test's "nobody crosses it": nobody walked or rode through the place in this long (one crosser of a small place is outside it most of the time). */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "0", Units = "s"))
	float TownCrossedWithin = 20.f;

	/** A party stands at its point this long before it sets off; then the next party is asked. */
	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "5", Units = "s"))
	float TownPartyMinSeconds = 70.f;

	UPROPERTY(EditAnywhere, Config, Category = "Town", meta = (ClampMin = "5", Units = "s"))
	float TownPartyMaxSeconds = 160.f;

	// ---------------------------------------------------------------- debug

	/** Routes, spots and a label over every head. Off by default; the console switch is BSAIDebug 1. */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bDebugDraw = false;

	/** Debug drawing reaches this far from the player. */
	UPROPERTY(EditAnywhere, Config, Category = "Debug", meta = (ClampMin = "0", Units = "cm"))
	float DebugDrawRadius = 12000.f;
};

/**
 * A test's "before": the game started with -BSAIBefore runs the AI as it was until 2 Dec 2026 (task ai-001), so that
 * the whole map's check (Tools/Tests/world_check_before.txt) can be run the same way before and after: tree crowns are
 * ground again, ways are looked along with lines of no width, spots stand a metre before a wall and in a gateway, far
 * bodies are not carried on between two placings, far bodies are posed by the engine's own numbers, and the road
 * wardens stand as the design's one point put them. Never set in play.
 */
struct BROKENSKY_API FBSAIBefore
{
	static bool Is();
	/** Sets the settings back (once, when the AI players' subsystem begins). */
	static void Apply();
};
