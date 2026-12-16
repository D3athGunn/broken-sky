#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSRuneSettings.generated.h"

/**
 * The rune stones that bless whoever touches them (task runes-001, 2 Dec 2026). Text in Config/DefaultGame.ini,
 * [/Script/BrokenSky.BSRuneSettings]; the rules are in UBSRuneSubsystem, the stones and the blessings in RunesFile
 * (written by Tools/Runes/make_runes.py: the numbers of the blessings, how long they last and how long a stone rests
 * are changed there). These are only how a touch looks and sounds.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: rune stones"))
class BROKENSKY_API UBSRuneSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSRuneSettings* Get() { return GetDefault<UBSRuneSettings>(); }

	/** The stones and the blessings, in the combat's data folder. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString RunesFile = TEXT("runes.json");

	/** The blessings a drink gives (the Dreamer's Draught: dreamer-001), in the same folder; read after RunesFile, in the
	 *  same form, each with its own "seconds". Optional: without it there are only the stones' blessings. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString DraughtsFile = TEXT("draughts.json");

	/** The material slot of a stone whose glow takes the blessing's colour and flares at a touch. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName GlowSlot = TEXT("Runestone");

	/**
	 * The glow at rest (the material's GlowPower, which multiplies its GlowStrength of 14: 1 as the flora's stones; 0 is
	 * a dead stone). Low, so that the runes show their blessing's colour: in the zone's fixed exposure a rune's channel
	 * of about 0.6 is drawn at 183 of 255, 1.5 at 224 and 5 at 247 (runes-001, measured on the warding stone), so at the
	 * flora's 1 every colour is drawn nearly white, and a flare or a rest above it does not show.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float GlowAtRest = 0.2f;

	/** Fade in a breathing inscription on the approach. The glow stays quiet during this hero's rest. */
	UPROPERTY(EditAnywhere, Config, Category = "Runes", meta = (ClampMin = "0", Units = "cm"))
	float ApproachDistance = 1400.f;

	UPROPERTY(EditAnywhere, Config, Category = "Runes", meta = (ClampMin = "0"))
	float ApproachPower = 1.4f;

	/** The glow at the flare's height (white hot), and how long the flare takes to rise and to fall back. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float GlowFlare = 6.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01", Units = "s"))
	float FlareRiseSeconds = 0.18f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01", Units = "s"))
	float FlareFallSeconds = 2.6f;

	/** While a stone rests for the player's own hero its glow is this share of its rest glow (a quieter stone says
	 *  "not yet" without a word). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float GlowWhileResting = 0.35f;

	/**
	 * The flare's light: a point light in the blessing's colour this far before the carved face and this high over the
	 * stone's foot, at the flare's height this bright, reaching this far. It is made when the stone flares and taken
	 * away when the flare is over. The zone's sun is 11 lux: 20 cd a metre away is nearly twice it. 0: no light.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cd"))
	float FlareLightCandelas = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "100", Units = "cm"))
	float FlareLightRadius = 700.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float FlareLightAhead = 110.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float FlareLightHeight = 120.f;

	/** The effect played on the hero at a touch (a row of effects.json, given the blessing's colour family as its tint:
	 *  rune_blessing has a Niagara system for each, sfx-001), and its strength. None: no effect. (Until sfx-001 the level
	 *  gained's column stood in for it.) */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName HeroEffectRow = TEXT("rune_blessing");

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float HeroEffectStrength = 1.f;

	/** The blessing's own sound, at the hero who touched the stone (an event of audio.json, heard in the world: the
	 *  player's own touch and another hero's near him; sfx-001). None: no sound. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName BlessEvent = TEXT("rune.bless");

	/** The interface's sound at a blessing given, played only when BlessEvent is None (None since sfx-001: the blessing's
	 *  own sound is heard instead), and at a refusal. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName BlessSound = NAME_None;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName RefuseSound = TEXT("error");

	/** The toast at a blessing given. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "s"))
	float ToastSeconds = 4.f;

	/** How often the player's own hero is looked at for a stone he comes near the first time (found: on his map). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0.05", Units = "s"))
	float FoundCheckSeconds = 0.25f;

	/** The server takes a touch from a hero whose middle is this much farther than the data's reach (his position on
	 *  the server lags a little behind his own screen). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float ServerReachSlack = 150.f;

	/** A hero's feet within this height of the stone's foot may touch it. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float ReachHeight = 350.f;
};
