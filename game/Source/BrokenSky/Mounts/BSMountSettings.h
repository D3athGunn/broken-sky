#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSMountSettings.generated.h"

/**
 * What the mounts share that is no one mount's own (those are the rows of BSGameSettings.Mounts): the gallop, a
 * burst of speed while Shift is held and he rides forward (23 Nov 2026). Text in Config/DefaultGame.ini,
 * [/Script/BrokenSky.BSMountSettings].
 *
 * The charge drains over GallopSeconds while he gallops and fills again at the normal speed over
 * GallopRecoverSeconds from empty: a part spent fills in its share of that time (a 4-second gallop is back in 4
 * seconds). Until 2 Dec 2026 a new gallop waited for a full charge (rule of 23 Nov). Now (2 Dec 2026,
 * items-001) a gallop begins whenever the charge is at least GallopChargeFloor and runs until the charge is spent; with
 * Shift still held after a spent charge it begins again by itself as soon as the floor is back.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: mounts"))
class BROKENSKY_API UBSMountSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** A mount ridden by anyone but the player is not drawn beyond this distance from the camera. 0: always drawn. */
	UPROPERTY(EditAnywhere, Config, Category = "Cost", meta = (ClampMin = "0", Units = "cm"))
	float OthersDrawDistance = 12000.f;

	/** The gallop's speed as a multiple of the mount's own top speed (its row's GallopSpeed). */
	UPROPERTY(EditAnywhere, Config, Category = "Gallop", meta = (ClampMin = "1", ClampMax = "4"))
	float GallopSpeedScale = 2.f;

	/** A full charge lasts this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Gallop", meta = (ClampMin = "0.5", Units = "s"))
	float GallopSeconds = 10.f;

	/** An empty charge is full again after this long at the normal speed. */
	UPROPERTY(EditAnywhere, Config, Category = "Gallop", meta = (ClampMin = "0.5", Units = "s"))
	float GallopRecoverSeconds = 10.f;

	/** A gallop begins only with at least this share of the charge, and then runs down to empty. Without it, Shift held
	 *  on a spent charge would begin and end a gallop every frame. The bar marks it. The server's own check
	 *  (BSNetSettings.GallopLagSeconds) is derived from it. */
	UPROPERTY(EditAnywhere, Config, Category = "Gallop", meta = (ClampMin = "0.01", ClampMax = "1"))
	float GallopChargeFloor = 0.1f;

	/** How much of his push must point ahead for a gallop: 1 straight ahead only, 0.6 up to about 50 degrees off. */
	UPROPERTY(EditAnywhere, Config, Category = "Gallop", meta = (ClampMin = "0", ClampMax = "1"))
	float GallopAheadShare = 0.6f;

	static const UBSMountSettings* Get() { return GetDefault<UBSMountSettings>(); }
};
