#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSEffectsSettings.generated.h"

/**
 * The effects' tuning that is not a skill's own (those are rows of Content/BrokenSky/Data/effects.json):
 * where the one material is, how many effects may live at once, how strong a hold and a shake are.
 * Text in Config/DefaultGame.ini under [/Script/BrokenSky.BSEffectsSettings].
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Broken Sky Effects"))
class BROKENSKY_API UBSEffectsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSEffectsSettings* Get() { return GetDefault<UBSEffectsSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** The one material every effect is drawn with (built by Tools/Effects/ue_build_effects.py). Missing: the same graph is built in memory where the editor's code is there (an uncooked game), else a plain engine material stands in. */
	UPROPERTY(EditAnywhere, Config, Category = "Assets", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath Material = FSoftObjectPath(TEXT("/Game/BrokenSky/VFX/M_BSEffects.M_BSEffects"));

	/** The stand-in of last resort (a packaged build without the material): unlit, takes a colour, no texture. */
	UPROPERTY(EditAnywhere, Config, Category = "Assets", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath FallbackMaterial = FSoftObjectPath(TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));

	/** Small life's own material, of the look LifeLook (built by Tools/Effects/ue_build_effects.py); missing: built in memory where the editor's code is. */
	UPROPERTY(EditAnywhere, Config, Category = "Assets", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath LifeMaterial = FSoftObjectPath(TEXT("/Game/BrokenSky/VFX/M_BSEffectsLife.M_BSEffectsLife"));

	/**
	 * How small life is drawn: 1 on a sheet of its own, masked (solid, it writes depth: the engine's temporal anti-aliasing
	 * then keeps a moving piece of a few pixels); 2 on a sheet of its own, translucent, writing depth and velocity; 0 on the
	 * effects' sheet (piece 6: small moving pieces were averaged away by TSR).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "0", ClampMax = "2"))
	int32 LifeLook = 1;

	/** Master switch: off, combat goes on with nothing drawn, held or shaken. */
	UPROPERTY(EditAnywhere, Config, Category = "Effects")
	bool bEnabled = true;

	// ------------------------------------------------------------------ the budget

	/** Effects alive at once. Over it the farthest from the camera goes first; the player's own are kept longest. */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "1"))
	int32 MaxLiveEffects = 48;

	/** Quads drawn in a frame, all effects together (one quad is four vertices, one small sprite). */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "16"))
	int32 MaxQuads = 1536;

	/** Quads one effect may ask for; what a row asks beyond it is cut. */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "1"))
	int32 MaxQuadsPerEffect = 64;

	/** An effect farther from the camera than this is not begun (cm). The player's own always are. */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "0", Units = "cm"))
	float MaxDistance = 7000.f;

	/** Beyond this distance an effect is drawn with half its small pieces (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "0", Units = "cm"))
	float HalfDetailDistance = 3000.f;

	// ------------------------------------------------------------------ the hold (hit-stop)

	/** The design's hit_stop_ms is multiplied by this. 0: no hold at all. */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0", ClampMax = "3"))
	float HoldScale = 1.f;

	/** While held, a body's animation runs at this share of its speed (not quite still: a dead stop reads as a fault). */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0", ClampMax = "1"))
	float HoldRate = 0.04f;

	/** No hold is longer than this, whatever a row says (s). */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0", Units = "s"))
	float MaxHoldSeconds = 0.18f;

	/** Holds are for blows whose attacker or victim is within this distance of the camera (cm); farther ones are not noticed and not held. */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0", Units = "cm"))
	float HoldMaxDistance = 4000.f;

	/** The victim of a held blow is pushed back by this much and springs back (cm): the body only, never the unit's place. 0: none. */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0", Units = "cm"))
	float RecoilDistance = 7.f;

	/** The push peaks after this long and is over after RecoilSeconds (s). */
	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0.001", Units = "s"))
	float RecoilPeakSeconds = 0.03f;

	UPROPERTY(EditAnywhere, Config, Category = "Hold", meta = (ClampMin = "0.01", Units = "s"))
	float RecoilSeconds = 0.18f;

	// ------------------------------------------------------------------ the shake

	/** The camera's turn at the peak of a "light", "medium" and "heavy" shake (degrees). Small on purpose. */
	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "0", Units = "deg"))
	float ShakeLightDegrees = 0.22f;

	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "0", Units = "deg"))
	float ShakeMediumDegrees = 0.42f;

	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "0", Units = "deg"))
	float ShakeHeavyDegrees = 0.75f;

	/** How long a shake lasts (s) and how fast it trembles (Hz). */
	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "0.02", Units = "s"))
	float ShakeSeconds = 0.26f;

	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "1"))
	float ShakeHertz = 19.f;

	/** The camera's place moves by this many centimetres for each degree of turn (it never goes through a wall: 0.75 degrees is 1.5 cm). */
	UPROPERTY(EditAnywhere, Config, Category = "Shake", meta = (ClampMin = "0"))
	float ShakeCentimetresPerDegree = 2.f;

	// ------------------------------------------------------------------ a critical hit, the last blow of several

	/** A critical hit's own effect is this much larger, and the row "crit" plays over it. */
	UPROPERTY(EditAnywhere, Config, Category = "Critical", meta = (ClampMin = "1", ClampMax = "3"))
	float CritSizeScale = 1.35f;

	/** A critical hit holds the two bodies this much longer. */
	UPROPERTY(EditAnywhere, Config, Category = "Critical", meta = (ClampMin = "1", ClampMax = "3"))
	float CritHoldScale = 1.4f;

	/** The player's critical hit trembles one step harder than its skill (none becomes light). */
	UPROPERTY(EditAnywhere, Config, Category = "Critical")
	bool bCritShakesHarder = true;

	/** The last blow of a skill of several whose row says so (Six Cuts) is this much larger. */
	UPROPERTY(EditAnywhere, Config, Category = "Critical", meta = (ClampMin = "1", ClampMax = "3"))
	float LastHitSizeScale = 1.5f;

	/** One unit shows loot taken at most once in this many seconds (a kill gives several things in one frame). */
	UPROPERTY(EditAnywhere, Config, Category = "Budget", meta = (ClampMin = "0", Units = "s"))
	float LootEverySeconds = 0.5f;

	/** A blow the player takes shakes at least this much ("none", "light", "medium", "heavy") when the attack's row says less. */
	UPROPERTY(EditAnywhere, Config, Category = "Shake")
	FName ShakeWhenStruck = TEXT("light");

	// ------------------------------------------------------------------ the look, for every effect

	/** Every effect's brightness is multiplied by this (1: as the rows say). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float GlowScale = 1.f;

	/** Every effect's dark halo (what makes a pale effect read on pale stone) is multiplied by this. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float ShadeScale = 1.f;

	/** A ground mark lies this far above the ground it found (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cm"))
	float GroundLift = 4.f;

	/** Write every effect played, dropped and held to LogBrokenSky (BSVfxLog switches it too). */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bLogEvents = false;

	// ------------------------------------------------------------------ the skills' effects in Niagara (BSEffectsNiagara.cpp)

	/** A row's moment that has Niagara systems plays them and not its flat pictures. Off: as before. BSVfxNiagara switches it in a test. */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara")
	bool bNiagaraSkills = true;

	/** The table of them in Content/BrokenSky/Data, written by Tools/VFX/build_systems.py. */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara")
	FString NiagaraFile = TEXT("effects_niagara.json");

	/** Fill each system's pool of components when the level starts (each system's own PoolPrimeSize). */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara")
	bool bNiagaraPrime = true;

	/** At least so many components wait in each system's pool (several units cast the same skill at once in a fight). */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara", meta = (ClampMin = "1", ClampMax = "8"))
	int32 NiagaraPrimeAtLeast = 3;

	/** Play every system once, far under the level, when the level starts: the first cast of a skill in a fight then begins nothing for the first time
	 *  (ten casters' first casts cost one frame of 60 to 125 ms without it, measured 1 Dec 2026). */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara")
	bool bNiagaraWarm = true;

	/** A system whose table row has far_scale grows with its distance from the camera, between these two (cm): an arrow's hit far up the road stays readable. */
	UPROPERTY(EditAnywhere, Config, Category = "Niagara", meta = (ClampMin = "0", Units = "cm"))
	float NiagaraFarBegin = 700.f;

	UPROPERTY(EditAnywhere, Config, Category = "Niagara", meta = (ClampMin = "1", Units = "cm"))
	float NiagaraFarEnd = 2600.f;

	// ------------------------------------------------------------------ the world's own effects (BSEffectsWorld.cpp)

	/** Loose pieces of the world's effects alive at once (a puff, a ring, a drop: one quad each). Over it the player's own take the place of others' oldest. */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "16"))
	int32 MaxWorldMotes = 640;

	/** Of MaxWorldMotes, so many are kept for the player's own (his dust, his splashes): AI players' pieces and the places' never take them. */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0"))
	int32 PlayerReservedMotes = 160;

	/**
	 * Bursts under AI players' feet (a step, a hoof's puff, a splash) the world's effects make in a second at most,
	 * whatever the crowd: one over the budget is let go before anything is looked up for it (its ground, its shade,
	 * its water). Eighty riders at a gallop announce some five hundred hoof falls a second.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0"))
	float AIStepBurstsPerSecond = 160.f;

	/** An AI player's mount farther from the camera than this raises dust under one hoof of each fall only, not under every hoof that came down (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0", Units = "cm"))
	float WorldOneHoofDistance = 1400.f;

	/** Heroes within this distance of the player's are followed (their landings, skids, wakes and drips), looked for every WorldRefreshSeconds (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0", Units = "cm"))
	float WorldBodyDistance = 4200.f;

	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0.05", Units = "s"))
	float WorldRefreshSeconds = 0.5f;

	/** Nothing of the world's small effects is made farther from the camera than this, but the player's own (cm); beyond WorldHalfDistance half the pieces. */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0", Units = "cm"))
	float WorldMaxDistance = 4500.f;

	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0", Units = "cm"))
	float WorldHalfDistance = 2200.f;

	/** An AI player's step or hoof fall farther from the camera than this raises nothing (cm). The sound itself hears them to 32 m on foot and 40 m mounted. */
	UPROPERTY(EditAnywhere, Config, Category = "World", meta = (ClampMin = "0", Units = "cm"))
	float WorldStepDistance = 3500.f;

	/** Mounts that tread on claws, and on stone pads; every other one has hooves. */
	UPROPERTY(EditAnywhere, Config, Category = "World")
	TArray<FName> ClawMounts = { TEXT("Wyrmling"), TEXT("DuskLizard") };

	UPROPERTY(EditAnywhere, Config, Category = "World")
	TArray<FName> PadMounts = { TEXT("RiftStrider") };

	/** Creatures whose death raises no dust: the demon burns away on his feet, and the dust of a falling body stood white between them. */
	UPROPERTY(EditAnywhere, Config, Category = "World")
	TArray<FName> NoDeathDust = { TEXT("cr_demon") };

	/** A mount's dust: at HoofDustWalkSpeed and slower it is HoofDustWalkStrength of a gallop's (cm/s). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Dust", meta = (ClampMin = "0", Units = "cm/s"))
	float HoofDustWalkSpeed = 220.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Dust", meta = (ClampMin = "0", ClampMax = "1"))
	float HoofDustWalkStrength = 0.42f;

	/** Boots raise dust from this speed on only: a run (cm/s). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Dust", meta = (ClampMin = "0", Units = "cm/s"))
	float BootDustMinSpeed = 330.f;

	/** A body that comes down at LandMinSpeed or faster raises a burst, LandMinStrength of its size there and LandFullStrength at LandFullSpeed (cm/s; a jump lands at about 450, a fall of 5 m at 990). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0", Units = "cm/s"))
	float LandMinSpeed = 280.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0", Units = "cm/s"))
	float LandFullSpeed = 1300.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0"))
	float LandMinStrength = 0.6f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0"))
	float LandFullStrength = 1.5f;

	/** A mount's landing and skid are this much larger than a hero's on foot. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0"))
	float MountLandScale = 1.35f;

	/** In water deeper than this at his feet the water's own splash answers a landing, and nothing skids (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Landing", meta = (ClampMin = "0", Units = "cm"))
	float LandMaxWaterDepth = 15.f;

	/** A skid: from at least this speed (on foot, mounted) he loses SkidMinDeceleration or more; it goes on for SkidSeconds at most, until he is slower than SkidEndSpeed. How its marks are laid: SkidMinRunSeconds and after. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0", Units = "cm/s"))
	float SkidMinSpeed = 450.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0", Units = "cm/s"))
	float SkidMinSpeedMounted = 620.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0"))
	float SkidMinDeceleration = 1100.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0", Units = "s"))
	float SkidSeconds = 0.6f;

	/**
	 * A skid's marks, as they are since 2 Dec 2026. Until then a mark was laid every twentieth of a second, and any
	 * sudden loss of speed counted as a skid: an AI player who was set a step aside, or who stopped and started in one
	 * place, laid a ladder of scrapes across his way. Now a skid needs a real run before it (SkidMinRunSeconds at a
	 * skid's speed without a break), a mark is laid only when he has slid SkidMarkSpacing along the ground since the
	 * last one, and a skid lays at most SkidMaxMarks. Only a mount scrapes the ground (the rows "skid_"); somebody on
	 * foot who stops short kicks up dust once, at SkidFootScale of a mount's strength, and leaves no mark ("halt_").
	 */
	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0", Units = "s"))
	float SkidMinRunSeconds = 0.4f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "1", Units = "cm"))
	float SkidMarkSpacing = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0"))
	int32 SkidMaxMarks = 3;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0.1"))
	float SkidFootScale = 0.7f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Skid", meta = (ClampMin = "0", Units = "cm/s"))
	float SkidEndSpeed = 70.f;

	/** A wake: in at least this much water at his feet (on foot, mounted; a swimmer always), moving through the water at WakeMinSpeed or faster, one piece of it every WakeSpacing centimetres of his way. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "cm"))
	float WakeMinDepth = 35.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "cm"))
	float WakeMinDepthMounted = 55.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "1", Units = "cm/s"))
	float WakeMinSpeed = 70.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "5", Units = "cm"))
	float WakeSpacing = 65.f;

	/** The same for a swimmer and for a mount: their waves are larger and lie farther apart (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "5", Units = "cm"))
	float WakeSpacingSwim = 95.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "5", Units = "cm"))
	float WakeSpacingMounted = 130.f;

	/** A splash of this strength or more (swimming's own number, 0 to 1) throws up a column as well: a fall or a dive. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0"))
	float PlungeFromStrength = 0.6f;

	/** Drops fall off a body that came out of water at least DripShallowFrom deep (for DripSecondsShallow) or DripDeepFrom deep (DripSecondsDeep): one every DripFastSeconds at first, every DripSlowSeconds at the end. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "cm"))
	float DripShallowFrom = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "cm"))
	float DripDeepFrom = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "s"))
	float DripSecondsShallow = 0.9f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "s"))
	float DripSecondsDeep = 2.8f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0.01", Units = "s"))
	float DripFastSeconds = 0.06f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0.01", Units = "s"))
	float DripSlowSeconds = 0.3f;

	/** What lies on water lies this far over its level (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Water", meta = (ClampMin = "0", Units = "cm"))
	float WaterLift = 2.f;

	/** The zone's wind: the flora's parameter collection (strength, direction, gusts). Missing: the flora's own defaults. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Wind", meta = (AllowedClasses = "/Script/Engine.MaterialParameterCollection"))
	FSoftObjectPath WindCollection = FSoftObjectPath(TEXT("/Game/BrokenSky/Environment/Flora/Materials/MPC_Flora.MPC_Flora"));

	/** How fast a piece that the wind carries wholly goes at the wind's full strength, in a gust (cm/s); and how long a new piece takes to be taken up by it. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Wind", meta = (ClampMin = "0", Units = "cm/s"))
	float WindSpeed = 190.f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Wind", meta = (ClampMin = "0.01", Units = "s"))
	float WindEaseSeconds = 1.2f;

	/** A standing place throws its loose pieces (smoke, sparks, drops) only for a camera within this distance; from farther off only what stands of it is drawn, a glow or a beam (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Places", meta = (ClampMin = "0", Units = "cm"))
	float StandPiecesDistance = 14000.f;

	/** What the sun lights (a layer's "lit") is this bright where the sun does not reach, and how far towards the sun shade is looked for (cm). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Light", meta = (ClampMin = "0", ClampMax = "1"))
	float ShadeLight = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "World|Light", meta = (ClampMin = "0", Units = "cm"))
	float ShadeTraceLength = 6000.f;

	/** A dry fall this near water (as the water's map says) has every hoof looked at: a hoof in the water raises no dust. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Dust", meta = (ClampMin = "0", Units = "cm"))
	float ShoreLookDistance = 400.f;

	/** A hoof less than this over the water's level, or under it, is in the water. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Dust", meta = (ClampMin = "0", Units = "cm"))
	float HoofInWaterAbove = 15.f;

	/** Small life's own budget: at most so many of its pieces live at once (they come out of the world's pool, never out of the player's reserve). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "0"))
	int32 MaxLifePieces = 200;

	/** Small life draws at most so many quads a frame (a bird is six, a butterfly two). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "0"))
	int32 MaxLifeQuads = 520;

	/** A flying body (a butterfly, a bird) is tipped towards the camera so that the camera sees its wings' plane at least
	 *  this steeply: flat wings seen from the side are slivers under a pixel thick, which the screen does not draw (degrees). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "0", ClampMax = "80", Units = "deg"))
	float LifeLeastViewDegrees = 30.f;

	/** Each life layer's "least_px" (the least it is drawn on the screen) is taken times this; 0: every piece at its own size. */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "0"))
	float LifeLeastPixelsScale = 1.f;

	/** While a place of the table is still missing, the one scan of placed meshes is made again this often (s). */
	UPROPERTY(EditAnywhere, Config, Category = "World|Life", meta = (ClampMin = "1", Units = "s"))
	float MeshScanAgainSeconds = 30.f;
};

/**
 * What the player chose, kept per machine in GameUserSettings.ini. The interface's settings window reads and
 * writes it through UBSEffectsSubsystem (IsCameraShakeOn, SetCameraShakeOn, SaveUserSettings).
 */
UCLASS(Config = GameUserSettings)
class BROKENSKY_API UBSEffectsUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UBSEffectsUserSettings* Get() { return GetMutableDefault<UBSEffectsUserSettings>(); }

	/** The camera trembles at the player's heavy blows and at blows he takes. */
	UPROPERTY(Config)
	bool bCameraShake = true;

	/** Blows hold the two bodies for a moment. */
	UPROPERTY(Config)
	bool bHitHold = true;
};
