#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSText.h"
#include "BSMoveSettings.generated.h"

/** One stream's own numbers: a row +Waters=(Water="river_plateau",Current=80,Reach=3000). */
USTRUCT(BlueprintType)
struct FBSWaterTuning
{
	GENERATED_BODY()

	/** The stream's name in zone_data.json. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FName Water;

	/** How fast it carries a swimmer, cm/s. */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", Units = "cm/s"))
	float Current = 0.f;

	/** How far from its middle a bank is looked for (the same reach its surface was built with), cm. */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", Units = "cm"))
	float Reach = 3000.f;
};

/**
 * Gliding and swimming: the content they show and the data they read, as text in Config/DefaultGame.ini under
 * [/Script/BrokenSky.BSMoveSettings]. The tuning of a glide is on UBSGlideComponent, of a swim on UBSSwimComponent.
 * Distances are centimetres.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: gliding and swimming"))
class BROKENSKY_API UBSMoveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBSMoveSettings()
	{
		FBSWaterTuning Plateau;
		Plateau.Water = TEXT("river_plateau");
		Plateau.Current = 80.f;
		Plateau.Reach = 3000.f;
		FBSWaterTuning Rift;
		Rift.Water = TEXT("river_rift");
		Rift.Current = 60.f;
		Rift.Reach = 4800.f;
		FBSWaterTuning Mill;
		Mill.Water = TEXT("mill_stream");
		Mill.Current = 0.f;
		Mill.Reach = 900.f;
		Waters = { Plateau, Rift, Mill };
	}

	static const UBSMoveSettings* Get() { return GetDefault<UBSMoveSettings>(); }

	/** The glider in flight (SM_GliderOpen: its origin at the middle of the bar, +Y the flight, +Z up, X the span). Empty: two plain sheets stand in. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath GliderOpenMesh;

	/** The glider folded on the back (SM_GliderFolded: its origin at the bundle's middle, its length along +X). Empty: a plain roll stands in. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath GliderFoldedMesh;

	/**
	 * The span the wing's mesh has when it begins to spread and when it has furled, as a share of its full span:
	 * it is scaled along X from this to 1 over the glide component's SpreadSeconds, and back. Not from nothing: the
	 * hoop round the pilot is part of the mesh and passes through his arms below about 0.7.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Glider", meta = (ClampMin = "0.02", ClampMax = "1"))
	float GliderSpreadFrom = 0.7f;

	/** The folded glider's socket on the hero's skeleton. Until the skeleton has it the stand-in rides the bone below. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FName GliderFoldedSocket = TEXT("Gear_GliderBack");

	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FName GliderFoldedStandInBone = TEXT("Spine");

	/**
	 * Where the bar's middle is in flight, from the capsule's middle: X forward, Y right, Z up. The same point as
	 * the socket Gear_GliderOpen of the contract (0, 62, 70 over the still root of a hero whose capsule is 92 high).
	 * The wing hangs here on a pivot of the capsule, not on a bone: nothing of the body's motion shakes it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FVector GliderBarOffset = FVector(62.0, 0.0, -22.0);

	/** The stand-in: two flat halves beside him. The whole span, the length along the flight, the gap between the
	 *  halves that he lies in, how far over the bar they are and how far behind it their middle is. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	float StandInSpan = 640.f;

	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	float StandInChord = 230.f;

	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	float StandInGap = 156.f;

	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	float StandInRise = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	float StandInBack = 69.f;

	/** Give every player's hero the glider at once (tests, and builds made before the trainer's quest hands it out). */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	bool bPlayerStartsWithGlider = false;

	/** The music held while the player glides (a place id of audio.json). None: the hero's own place goes on. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FName GlideMusicPlace = TEXT("glide");

	/** The sound of the wing opening (an event of audio.json). */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FName GlideOpenSound = TEXT("glider.open");

	/** The sound of the wing furling, after a landing or when it is closed in the air. None until the sound set has
	 *  the event (glider.furl is the name asked for): an event the data does not know is an error line. */
	UPROPERTY(EditAnywhere, Config, Category = "Glider")
	FName GlideFurlSound;

	// ------------------------------------------------------------------ the water

	/** The levels whose streams are read from the data file (the map's short name). On any other level there is only the water a test makes. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	TArray<FString> WaterMaps = { TEXT("L_Zone") };

	/** The built terrain's data under Content: its `streams` (a middle line with the water's level every 5 m, a width) and `falls.lip_cm`. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FString WaterDataFolder = TEXT("BrokenSky/Data");

	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FString WaterDataFile = TEXT("zone_data.json");

	/** Each stream's current and the reach its banks are looked for in. A stream with no row: no current, DefaultReach. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	TArray<FBSWaterTuning> Waters;

	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", Units = "cm"))
	float DefaultReach = 3000.f;

	/** How far apart the ground is asked on the way out from a stream's middle to its bank. */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "10", Units = "cm"))
	float BankStep = 100.f;

	/** Ground further under a water's level than this is not its bed (a cliff's foot beside a lip): no water there. */
	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", Units = "cm"))
	float MaxWaterDepth = 600.f;

	/** What the player is told when he swims within the warning distance of a fall's lip. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FString LipWarningText = BSLOC("The fall is near: swim for the bank");

	/** The sounds of the water (events of audio.json), played at the hero. None until the sound set has them: an
	 *  event the data does not know is an error line. Asked for: water.enter, water.enter.big, water.leave, swim.stroke. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FName WaterEnterSound;

	/** A splash of strength BigSplashStrength and more; None: the small one. */
	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FName WaterEnterBigSound;

	UPROPERTY(EditAnywhere, Config, Category = "Water", meta = (ClampMin = "0", ClampMax = "1"))
	float BigSplashStrength = 0.6f;

	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FName WaterLeaveSound;

	UPROPERTY(EditAnywhere, Config, Category = "Water")
	FName SwimStrokeSound;
};
