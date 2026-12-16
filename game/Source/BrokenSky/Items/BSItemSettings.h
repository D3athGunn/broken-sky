#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSItemSettings.generated.h"

/**
 * The inventory's numbers, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSItemSettings]. Most of
 * them stand where design/items.json has no number yet (agents/reports/INVENTORY.md lists which).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: items"))
class BROKENSKY_API UBSItemSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSItemSettings* Get() { return GetDefault<UBSItemSettings>(); }

	/** The design's items and people, in the data folder (UBSCombatSettings::DataFolder). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString ItemsFile = TEXT("items.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString NpcsFile = TEXT("npcs.json");

	/** A hero's bag has this many slots (the interface's bag window is five by four). */
	UPROPERTY(EditAnywhere, Config, Category = "Bag", meta = (ClampMin = "1"))
	int32 BagSlots = 20;

	/** How many of an item lie in one slot, for what stacks. */
	UPROPERTY(EditAnywhere, Config, Category = "Bag", meta = (ClampMin = "1"))
	int32 BagStack = 20;

	/** The factor on a hero's blows and heals by what is in his main hand: a tier 1 (common) weapon is the design's own
	 *  numbers; each step of rarity is clearly stronger (weapons-001): magic, unique, elite, the boss's. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float Tier1Power = 1.f;

	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float Tier2Power = 1.15f;

	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float Tier3Power = 1.3f;

	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float Tier4Power = 1.45f;

	/** The boss's weapons (demon-001 sets what they are worth). */
	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float Tier5Power = 1.6f;

	/** The power of a weapon of this tier (below 1: 1; above 5: 5). */
	float PowerOfTier(int32 Tier) const
	{
		const float Powers[] = { Tier1Power, Tier2Power, Tier3Power, Tier4Power, Tier5Power };
		return Powers[FMath::Clamp(Tier, 1, 5) - 1];
	}

	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0"))
	float EmptyHandsPower = 0.5f;

	/** The least share of his speed on foot that worn things may leave him: a loss of speed never takes more. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (ClampMin = "0.01", ClampMax = "1"))
	float GearSpeedLeast = 0.1f;

	/** His speed on foot as a share, from the worn things' speed in per cent (the game and the tooltips use this one rule). */
	float GearSpeedScale(float SpeedPercent) const { return FMath::Max(1.f + SpeedPercent / 100.f, GearSpeedLeast); }

	/** What a vendor gives for a thing that is not loot or a trophy, as a share of its price (rounded down, at least 1 silver). */
	UPROPERTY(EditAnywhere, Config, Category = "Vendor", meta = (ClampMin = "0", ClampMax = "1"))
	float SellBackShare = 0.5f;

	/** Food gives this share of his whole health back over its seconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Use", meta = (ClampMin = "0", ClampMax = "1"))
	float FoodHealShare = 1.f;

	/** Seconds before a toy or the whistle can be used again. */
	UPROPERTY(EditAnywhere, Config, Category = "Use", meta = (ClampMin = "0", Units = "s"))
	float ToyCooldown = 2.f;

	/**
	 * The kinds of the design that are medicines: they work in a fight, and they share one wait, so that a fight is not
	 * won by drinking alone. Using one starts its own wait (the design's "60 s cooldown") for all of them.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Use")
	TArray<FName> MedicineKinds = { TEXT("potion") };

	/** The name of the wait medicines share (FBSItemSpec::CooldownGroup). */
	UPROPERTY(EditAnywhere, Config, Category = "Use")
	FName MedicineGroup = TEXT("medicine");

	/**
	 * Toys of the design whose use is not built yet: using one does nothing, and its tooltip says so instead of
	 * promising the design's words. Take a toy off this list in the change that builds its use.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Use")
	TArray<FName> ToysNotBuilt = { TEXT("it_guild_banner") };

	/**
	 * Toys whose use is an emote of the hero's (lines.json's command without its slash): using one plays it, as the chat's
	 * command and the emote wheel do, with the same refusals (on a mount, moving). The design's Wishing Coin "plays the
	 * wish emote"; until 3 Dec 2026 using it did nothing.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Use")
	TMap<FName, FName> ToyEmotes = { { TEXT("it_wishing_coin"), TEXT("wish") } };

	// ---- An elixir's swimming head (the Dreamer's Draught, dreamer-001; UBSDraughtEffects). While a blessing of the
	// stat "haze" lasts, the drinker's own screen swims (the material below on his camera), his steps drift sideways and
	// his body sways; other players see the sway and the crooked path only.

	/** The post-process material of the swimming screen (Tools/Dreamer/ue_build_haze.py); its Strength goes 0 to 1. */
	UPROPERTY(EditAnywhere, Config, Category = "Draught")
	FSoftObjectPath HazeMaterial = FSoftObjectPath(TEXT("/Game/BrokenSky/Gear/Dreamer/M_DreamerHaze.M_DreamerHaze"));

	/** Seconds over which the haze comes on, and goes at its end. */
	UPROPERTY(EditAnywhere, Config, Category = "Draught", meta = (ClampMin = "0.1", Units = "s"))
	float HazeEaseIn = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Draught", meta = (ClampMin = "0.1", Units = "s"))
	float HazeEaseOut = 5.f;

	/** The most his steps drift sideways while he walks, as a share of a full sidestep (he can steer against it). */
	UPROPERTY(EditAnywhere, Config, Category = "Draught", meta = (ClampMin = "0", ClampMax = "1"))
	float DriftMost = 0.4f;

	/** The body's sway: its lean to the sides and forward and back, in degrees at the haze's full strength (from the feet). */
	UPROPERTY(EditAnywhere, Config, Category = "Draught", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float SwayRoll = 6.f;

	UPROPERTY(EditAnywhere, Config, Category = "Draught", meta = (ClampMin = "0", ClampMax = "20", Units = "deg"))
	float SwayPitch = 2.5f;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
