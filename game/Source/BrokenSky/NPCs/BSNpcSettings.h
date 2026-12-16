#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSText.h"
#include "BSNpcSettings.generated.h"

/**
 * The people of the zone: tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSNpcSettings].
 * Distances are centimetres, times seconds, angles degrees.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: people"))
class BROKENSKY_API UBSNpcSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSNpcSettings* Get() { return GetDefault<UBSNpcSettings>(); }

	// ------------------------------------------------------------------ data

	/** The folder under Content the JSON is read from (filled by Tools/Quests/sync_data.py and Tools/AIPlayers/sync_data.py). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString DataFolder = TEXT("BrokenSky/Data");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString NpcsFile = TEXT("npcs.json");

	/** Where the level's layout stands each person (the village lane's spots), written by Tools/Quests/sync_data.py. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString SpotsFile = TEXT("npc_spots.json");

	/** Optional: a body of their own for a person (the hero lane's townsfolk): rows with "npc", "mesh" and "scale". */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString BodiesFile = TEXT("npc_bodies.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString LinesFile = TEXT("lines.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString PlacesFile = TEXT("places.json");

	// ------------------------------------------------------------------ where they stand

	/** Levels whose name contains one of these are the zone: everyone stands at their own place when play begins. */
	UPROPERTY(EditAnywhere, Config, Category = "Places")
	TArray<FString> ZoneMaps = { TEXT("L_Zone") };

	UPROPERTY(EditAnywhere, Config, Category = "Places")
	bool bAutoStartOnZone = true;

	/** On any other level the people asked for are fitted onto the floor: the middle of them goes here. */
	UPROPERTY(EditAnywhere, Config, Category = "Places")
	FVector2D TestCentre = FVector2D(0.0, 0.0);

	/** ... and their places are drawn together until they fit this far from the middle (never spread apart). */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "500", Units = "cm"))
	float TestHalfExtent = 8500.f;

	/** No two people stand nearer than this; the later one steps aside. */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "0", Units = "cm"))
	float MinSpacing = 110.f;

	/** A person has a body within this distance of the player. */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "500", Units = "cm"))
	float BodyRadius = 6000.f;

	/** ... and loses it beyond this many times that distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "1"))
	float BodyRadiusSlack = 1.25f;

	/** Bodies made in one look (four looks a second), so a crowd does not arrive in one frame. */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "1"))
	int32 SpawnsPerLook = 3;

	/** Free height a person needs over the ground they are put on. */
	UPROPERTY(EditAnywhere, Config, Category = "Places", meta = (ClampMin = "0", Units = "cm"))
	float Headroom = 190.f;

	// ------------------------------------------------------------------ noticing the player

	/** The head follows the player within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "0", Units = "cm"))
	float LookRadius = 900.f;

	/** The body turns to the player within this distance, and back to its own facing a quarter further out. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "0", Units = "cm"))
	float FaceRadius = 420.f;

	/** How fast a person turns, degrees a second. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "10"))
	float TurnRate = 200.f;

	/** A patrol's riders go at this speed (a mount's trot) and rest so long at each end of their stretch. */
	UPROPERTY(EditAnywhere, Config, Category = "People", meta = (ClampMin = "50", Units = "cm/s"))
	float PatrolSpeed = 420.f;

	UPROPERTY(EditAnywhere, Config, Category = "People", meta = (ClampMin = "0", Units = "s"))
	float PatrolRestSeconds = 12.f;

	/** The second rider of a pair begins this far behind the first, and the two ride this far apart side by side. */
	UPROPERTY(EditAnywhere, Config, Category = "People", meta = (Units = "cm"))
	FVector2D PatrolPair = FVector2D(360.0, 150.0);

	/** A turn smaller than this is left alone, so nobody shuffles while the player walks past. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "0"))
	float TurnDeadZone = 12.f;

	// ------------------------------------------------------------------ talking

	/** The player may talk to a person this near (middle to middle, flat). */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "100", Units = "cm"))
	float TalkRange = 450.f;

	/** The exchange ends when the player is further than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "100", Units = "cm"))
	float TalkLeaveRange = 700.f;

	/** Talking to the same person again within this time gets no second greeting. */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "0", Units = "s"))
	float GreetAgainSeconds = 6.f;

	/** A farewell is said only after an exchange at least this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "0", Units = "s"))
	float FarewellAfterSeconds = 2.f;

	/** A press shorter than this, with the pointer not moved further than ClickPixels, is a click and not a camera drag. */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "0", Units = "s"))
	float ClickSeconds = 0.3f;

	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "0"))
	float ClickPixels = 6.f;

	/** A click this many pixels beside a person's body still counts. */
	UPROPERTY(EditAnywhere, Config, Category = "Talk", meta = (ClampMin = "0"))
	float ClickSlackPixels = 10.f;

	// ------------------------------------------------------------------ speaking unasked

	/** Barks, cries and talks are spoken only when the player is this near. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "cm"))
	float EarshotRadius = 2500.f;

	/** A bark every so many seconds (the design: one to three minutes). */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	FVector2D BarkSeconds = FVector2D(60.0, 180.0);

	/** A crier's announcement every so many seconds (the design: two to four minutes). */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	FVector2D CrySeconds = FVector2D(120.0, 240.0);

	/** The first bark or cry after a person gets a body comes this soon. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	FVector2D FirstBarkSeconds = FVector2D(12.0, 90.0);

	/** Two people near the player talk to each other every so many seconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	FVector2D TalkGapSeconds = FVector2D(50.0, 110.0);

	/** A talk is not played again within this time. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "s"))
	float TalkAgainSeconds = 600.f;

	/** The pause after a line of a talk or a scene: this, plus so much for every character of the line. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "s"))
	float LineGapBase = 1.8f;

	/** A told piece that waited (HoldSequence) goes on this long after its listener is back, at the soonest. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "s"))
	float SequenceResumeSeconds = 1.2f;

	/** A greeting to a hero the village greets by a title (SetPlayerGreetName): his titled name, then the person's own
	 *  greeting. {player} is the titled name, {line} the greeting. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	FString TitledGreetFormat = BSLOC("{player}! {line}");

	/** Words longer than this are said in parts of whole sentences, each no longer than this: a part fits a speech bubble's three rows. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "40"))
	int32 BubblePartChars = 100;

	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "s"))
	float LineGapPerCharacter = 0.055f;

	/** The world's state when play begins (beacon_dark until The Dark Beacon is done, lamb_missing until Home Before Dark). */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	TArray<FName> StartStates = { TEXT("beacon_dark"), TEXT("lamb_missing") };

	/** A state a quest turns on, and the state of the start it turns off (on again when it is undone): the beacon lit or
	 *  dark, the lamb home or missing (the crier calls for the lamb until it is home: the comb, 22 Nov 2026). */
	UPROPERTY(EditAnywhere, Config, Category = "Speech")
	TMap<FName, FName> OppositeStates = { { TEXT("beacon_lit"), TEXT("beacon_dark") }, { TEXT("lamb_home"), TEXT("lamb_missing") } };

	/** hero_arrives holds for this long after the people come in. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0", Units = "s"))
	float HeroArrivesSeconds = 180.f;

	/** While the loading screen hides the world nobody speaks unasked; whoever was due speaks this long after it begins to lift. */
	UPROPERTY(EditAnywhere, Config, Category = "Speech", meta = (ClampMin = "0"))
	float AfterLoadingSeconds = 1.2f;

	// ------------------------------------------------------------------ debug

	/** Write every line spoken and every exchange to LogBrokenSky (tests switch it on with BSNpcLog 1). */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bLogEvents = false;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
