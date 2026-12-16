#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSMoveCheats.generated.h"

class ACharacter;
class UBSGlideComponent;
class UBSSwimComponent;

/**
 * The test commands of gliding and of swimming, on the console and in test scripts
 * (Tools/Tests/move_*.txt). A cheat manager extension: there in development builds, gone in shipping.
 * Results go to LogBrokenSky. Pass every parameter in a test script: only the editor's binaries know the defaults.
 */
UCLASS()
class BROKENSKY_API UBSMoveCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers(UWorld* World);

	/** Give the player's hero the glider (1) or take it away (0): the folded wing shows on his back, Space in the air opens it. */
	UFUNCTION(Exec)
	void BSGlideGrant(int32 Has = 1);

	/** Open the wing as the Space key would; from the ground a running jump along his facing first (stand him at an edge). Logs why not. */
	UFUNCTION(Exec)
	void BSGlideBegin();

	/** Close the wing in the air. */
	UFUNCTION(Exec)
	void BSGlideEnd();

	/** The wing steers itself to a point of the world; Z is the ground's height there (it dives to come down at it). */
	UFUNCTION(Exec)
	void BSGlideTo(float X, float Y, float Z);

	/** The wing steers itself down the map's glide line (the AI players' glide path of this level) to its landing. */
	UFUNCTION(Exec)
	void BSGlideHome();

	/** Give the steering back to the keys. */
	UFUNCTION(Exec)
	void BSGlideStop();

	/** One line: gliding or not, the place, the heading, the speeds forward and down, the height over the ground, the bank, the time and the way so far, the wing shown, the last ending. */
	UFUNCTION(Exec)
	void BSGlideStatus();

	/** 1: a status line every second of a glide. 0: none. */
	UFUNCTION(Exec)
	void BSGlideLog(int32 On = 1);

	/**
	 * A check that logs yes, or NO as an error: `gliding 1`, `has 1`, `ended landed|closed|wall|water|dead|moved`,
	 * `landed_in pl_landing_green` (the last glide ended on his feet inside that place), `landed_near <metres> <x> <y>`
	 * as `landed_near 150,-127500,47000`.
	 */
	UFUNCTION(Exec)
	void BSGlideExpect(const FString& What, const FString& Value);

	// ------------------------------------------------------------------ swimming

	/** A round pool of still water for a test level: its middle, its radius, and how deep it stands over the floor found there. Shown as a plain blue disc. */
	UFUNCTION(Exec)
	void BSSwimPool(float X, float Y, float Radius, float Depth);

	/** A straight stream for a test level, from one point to another: half its width, its depth over the floor at its first point, its current in cm/s, and 1 for a lip at its end. */
	UFUNCTION(Exec)
	void BSSwimStream(float X0, float Y0, float X1, float Y1, float HalfWidth, float Depth, float Current, int32 Lip);

	/** A ramp to walk into a test's water by: its top end at X, Y and TopHeight over the floor, going down along Yaw at Slope degrees to the floor, Width wide. */
	UFUNCTION(Exec)
	void BSSwimRamp(float X, float Y, float Yaw, float TopHeight, float Slope, float Width);

	/** Take the tests' waters away again. */
	UFUNCTION(Exec)
	void BSSwimClear();

	/** One line: afloat or wading, the water and its depth at him, his swim line, the speeds, the lip, the camera, the last entry and ending; and the world's counts. */
	UFUNCTION(Exec)
	void BSSwimStatus();

	/** 1: a line twice a second while he is in water. 2: every hero's water events too, with the ripples and strokes. 0: none. */
	UFUNCTION(Exec)
	void BSSwimLog(int32 On = 1);

	/** The water at a point of the world: which, its level, its banks there, the ground and the depth. With no point: the level's waters. */
	UFUNCTION(Exec)
	void BSSwimWater(float X = 0.f, float Y = 0.f);

	/** Is there water deeper than a creature goes (100 cm) anywhere on the straight way between two points. */
	UFUNCTION(Exec)
	void BSSwimDeepBetween(float X0, float Y0, float X1, float Y1);

	/**
	 * A check that logs yes, or NO as an error: `swimming 1`, `wading 1`, `in_water 0`, `depth_over 100`,
	 * `depth_under 45`, `entry waded|fell|glided|mount`, `ended stood|nowater|moved`, `held 1`, `lip_under 26` and
	 * `lip_over 24` (metres to the lip), `mounted 0`, `line_near 120` (within 3), `speed_near 360` (within 30),
	 * `speed_under 20`, `camera_over 20` (the camera is that far over the water, or not over water at all),
	 * `deep_at 3000,3000` and `dry_at 0,0` (water over 100 cm at that point, or none).
	 */
	UFUNCTION(Exec)
	void BSSwimExpect(const FString& What, const FString& Value);

private:
	ACharacter* GetHero(const TCHAR* Command) const;
	UBSGlideComponent* GetGlide(const TCHAR* Command) const;
	UBSSwimComponent* GetSwim(const TCHAR* Command) const;
};
