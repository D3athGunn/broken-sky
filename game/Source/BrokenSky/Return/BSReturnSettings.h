#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSReturnSettings.generated.h"

/**
 * The way back to the village (4 Dec 2026, task hud-001 point 5): the pause menu's "Return to the village". Text
 * in Config/DefaultGame.ini, [/Script/BrokenSky.BSReturnSettings]; the rules are in UBSReturnSubsystem.
 *
 * A hero asks, waits WaitSeconds with the cast bar (a blow, a fight, a cast of his own or his death breaks the wait;
 * moving does not), gets off his mount and stands on open ground at the nearest village he has found (Dawnglade
 * always counts). Then the button rests for CooldownSeconds, except for a hero who is stuck: in deep water, in a known
 * trap (traps.json), on no ground he can stand on, with no room for his body, or falling for StuckFallSeconds.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the way back to the village"))
class BROKENSKY_API UBSReturnSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSReturnSettings* Get() { return GetDefault<UBSReturnSettings>(); }

	/** The wait with the cast bar before he is moved. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float WaitSeconds = 5.f;

	/** After a return the button rests this long (a stuck hero may use it all the same). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float CooldownSeconds = 180.f;

	/** A hero falling this long counts as stuck (a glide does not). */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.5", Units = "s"))
	float StuckFallSeconds = 3.f;

	/** Water this deep over his feet counts as stuck in the water (also while his swim says he swims). */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0", Units = "cm"))
	float StuckWaterDepth = 100.f;

	/** Falling with nothing at all under him for this long (under the world, past the land's edge): he is put at the
	 *  village at once, without the button, once he has stood on ground since he came into the world. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.1", Units = "s"))
	float UnderWorldSeconds = 1.f;

	/** The same for one who glides: he steers, and may turn back over the land, so he is left longer before he is
	 *  caught. A glide that ends over nothing is a fall, and is caught after UnderWorldSeconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Stuck", meta = (ClampMin = "0.1", Units = "s"))
	float UnderWorldGlideSeconds = 6.f;

	/** A saved place this far or more under the land at its x and y (inside the ground or under the world) is loaded at
	 *  the village; less, and he is put on the land near it, as before. */
	UPROPERTY(EditAnywhere, Config, Category = "Loading", meta = (ClampMin = "0", Units = "cm"))
	float UnderGroundDepth = 500.f;

	/** A hero loaded in a known trap stands there this long after the loading screen before he is put at the village:
	 *  time for a quest that brings him out by itself to do so first (the glide home sets a hero who is down in the
	 *  rift back on the Leap at once, on the first frame he is on the ground or swimming). */
	UPROPERTY(EditAnywhere, Config, Category = "Loading", meta = (ClampMin = "0", Units = "s"))
	float TrapLoadHoldSeconds = 3.f;

	/** A village is found when the hero comes this near its safe place's point. */
	UPROPERTY(EditAnywhere, Config, Category = "Villages", meta = (ClampMin = "0", Units = "cm"))
	float FoundReach = 4000.f;

	/** Places of these kinds in places.json count as villages to return to too, beside the revive rule's safe places
	 *  (inns, camps, squares): the hamlets, which have no square of their own in the data. The spot is looked for on
	 *  open ground round the hamlet's point. */
	UPROPERTY(EditAnywhere, Config, Category = "Villages")
	TArray<FName> ExtraPlaceKinds = { TEXT("hamlet") };

	/** The village every hero has found: Dawnglade's square. */
	UPROPERTY(EditAnywhere, Config, Category = "Villages")
	FName DefaultPlace = TEXT("pl_dawnglade_square");

	/** Open ground for him is looked for this far round the safe place's point (FindOpenGroundNear's rings). */
	UPROPERTY(EditAnywhere, Config, Category = "Villages", meta = (ClampMin = "0", Units = "cm"))
	float SpotSearch = 2400.f;

	/** Room kept between him and anybody else where he is put (on top of his own capsule's radius). */
	UPROPERTY(EditAnywhere, Config, Category = "Villages", meta = (ClampMin = "0", Units = "cm"))
	float CrowdRoom = 60.f;

	/** The known traps, in Content/BrokenSky/Data (UBSCombatSettings::DataFolder). */
	UPROPERTY(EditAnywhere, Config, Category = "Traps")
	FString TrapsFile = TEXT("traps.json");
};
