#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSGroundClimb.generated.h"

/**
 * Slower on a climb (D029): a body that goes uphill loses a little of its speed, and none downhill or on the level,
 * small enough that a player feels the hill and never curses it. A flight of stairs counts as its slope. The slope is
 * the ground's line under the body that the ground fit already has (UBSGroundFitAnimInstance), taken along the way
 * the body moves; the hero's top speed is multiplied by UBSGroundFitAnimInstance::ClimbSpeedShareOf.
 *
 * Text in Config/DefaultGame.ini under [/Script/BrokenSky.BSGroundClimbSettings]. Degrees, seconds, shares of 1.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: slower on a climb"))
class BROKENSKY_API UBSGroundClimbSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSGroundClimbSettings* Get() { return GetDefault<UBSGroundClimbSettings>(); }

	/** Off: every slope is taken at the level's speed. */
	UPROPERTY(EditAnywhere, Config, Category = "Climb")
	bool bSlowerOnClimb = true;

	/** A climb gentler than this costs nothing. */
	UPROPERTY(EditAnywhere, Config, Category = "Climb", meta = (ClampMin = "0", Units = "deg"))
	float FreeSlopeDeg = 6.f;

	/** At this slope and steeper the loss is whole. */
	UPROPERTY(EditAnywhere, Config, Category = "Climb", meta = (ClampMin = "1", Units = "deg"))
	float FullSlopeDeg = 32.f;

	/** The share of his speed a hero on foot loses on the steepest climb. */
	UPROPERTY(EditAnywhere, Config, Category = "Climb", meta = (ClampMin = "0", ClampMax = "0.5"))
	float LossOnFoot = 0.12f;

	/** The share of its speed a mount loses on the steepest climb. */
	UPROPERTY(EditAnywhere, Config, Category = "Climb", meta = (ClampMin = "0", ClampMax = "0.5"))
	float LossMounted = 0.15f;

	/** How long the loss takes to come and to go (the foot of a stair, its head). */
	UPROPERTY(EditAnywhere, Config, Category = "Climb", meta = (ClampMin = "0", Units = "s"))
	float EaseSeconds = 0.5f;
};
