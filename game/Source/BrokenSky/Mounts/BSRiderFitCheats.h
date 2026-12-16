#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSRiderFitCheats.generated.h"

class ACameraActor;
class UBSMountComponent;

/**
 * The rider's fit, for the console and for test scripts (Tools/Tests/rider_fit*.txt). A cheat manager extension:
 * there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 */
UCLASS()
class BROKENSKY_API UBSRiderFitCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** 1: the player's rider is fitted to his mount (feet, hands, hip weapon); 0: he sits as the clips have him. */
	UFUNCTION(Exec)
	void BSRiderFit(int32 On = 1);

	/** 1: small crosses at the fit's places: yellow the tread, green where the foot is sent, cyan the rein's end. */
	UFUNCTION(Exec)
	void BSRiderFitMarks(int32 On = 1);

	/** Tries another place for the left foot on the mount he rides (centimetres in the seat's space: out, ahead, up; the
	 *  right foot mirrored) and another push of the knee, in place of mount_fit.json's. On 0: the data's again. */
	UFUNCTION(Exec)
	void BSRiderFitTry(int32 On, float Out, float Ahead, float Up, float KneeOut);

	/** One line a thing, each ending in yes or NO: sole to tread, fist to rein end, blade to the mount's body. */
	UFUNCTION(Exec)
	void BSRiderFitCheck(const FString& Label);

	/** A camera that rides with the hero and looks at one part of him: foot, hand, hip, seat or body. Yaw is against
	 *  his facing (90 looks at his left side, 0 from behind), Distance in centimetres. */
	UFUNCTION(Exec)
	void BSRiderFitWatch(FName Part, float Yaw = 90.f, float Pitch = -5.f, float Distance = 220.f);

	/** The game's own camera again. */
	UFUNCTION(Exec)
	void BSRiderFitWatchOff();

	// ---- The gallop (BSMountComponent, BSMountSettings): Tools/Tests/mount_gallop.txt ----

	/** Shift for the gallop by the keyboard's own path (Slate, the game's viewport, the player's keys): down holds the
	 *  left Shift, up lets it go; "ready" holds it down the first frame the gallop reads ready again (the charge back at
	 *  its floor), within Seconds (an Error if it does not), and logs the charge it was pressed at. */
	UFUNCTION(Exec)
	void BSGallopKey(FName Action, float Seconds = 3.f);

	/** 1: each gallop's start and end is logged with its reason ("Gallop: on ...", "Gallop: off ..."). */
	UFUNCTION(Exec)
	void BSGallopLog(int32 On);

	/** One line: the gallop's state, charge, speed, top speed and why the last one ended. */
	UFUNCTION(Exec)
	void BSGallopStatus(const FString& Label);

	/** Measures the speed over the ground and the gallop clip's play rate over the next Seconds ("BSGallopMeasure"). */
	UFUNCTION(Exec)
	void BSGallopMeasure(const FString& Label, float Seconds);

	/** A check, logged "BSGallopExpect ...: yes", or an Error with NO. "state ready|galloping|recovering", or a number
	 *  between Value and Max: speed (now, cm/s over the ground), charge (0 to 1), measured (the last measure's cm/s),
	 *  rate (its gallop clip's play rate), lasted (the last gallop's seconds). */
	UFUNCTION(Exec)
	void BSGallopExpect(FName What, const FString& Value, float Max);

private:
	UBSMountComponent* GetMount() const;
	void PressShift(bool bDown);
	void OnTickGallopReady(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	FDelegateHandle GallopReadyHandle;
	double GallopReadyUntil = 0.0;

	UPROPERTY()
	TWeakObjectPtr<ACameraActor> Camera;
};
