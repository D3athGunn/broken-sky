#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSEffectsCheats.generated.h"

class UBSEffectsSubsystem;

/**
 * The effects' test commands, on the console and in test scripts (Tools/Tests/vfx_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 */
UCLASS()
class BROKENSKY_API UBSEffectsCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** Everything off (0) or on (1): effects, holds and trembles. For the same fight seen with and without. */
	UFUNCTION(Exec)
	void BSVfx(int32 On = 1);

	/** One line of counters: played by moment, dropped by the cap, skipped as too far, live, quads, holds, trembles. Reset 1 clears them after. */
	UFUNCTION(Exec)
	void BSVfxStats(int32 Reset = 0);

	/** One line: the Niagara components playing in this world now, their emitters still running and their live particles
	 *  (fx-polish-001: what an effect costs in particles, for the cost test in the heaviest fight). */
	UFUNCTION(Exec)
	void BSVfxParticles();

	/** Every effect begun, dropped, held and trembled as a line of the log (1), or quiet (0). */
	UFUNCTION(Exec)
	void BSVfxLog(int32 On = 1);

	/**
	 * A moment of a row by hand: cast, swing, release, travel, impact, tell, rush, begin, ground. The source is the player's hero;
	 * the target is his target, or with none a point Forward cm before him. A lasting moment ends after Seconds.
	 * Tint: the colour family whose systems play (state_root in gold, as the Archer lays it); none: the row's own.
	 */
	UFUNCTION(Exec)
	void BSVfxPlay(FName Row = NAME_None, const FString& Moment = TEXT("impact"), float Forward = 400.f, float Seconds = 1.5f, FName Tint = NAME_None);

	/** A row's impact part at a point Forward and Right of the player, at his height plus Up, Strength times as large: the world's small effects by hand. */
	UFUNCTION(Exec)
	void BSVfxAt(FName Row = NAME_None, float Forward = 300.f, float Right = 0.f, float Up = 0.f, float Strength = 1.f);

	/** The water's effects by hand: enter, leave, stroke or ripple, of a strength 0 to 1, at the player's feet Forward cm before him. */
	UFUNCTION(Exec)
	void BSVfxWater(FName Kind = NAME_None, float Strength = 0.5f, float Forward = 300.f);

	/** For a test: every hero's blow is a critical hit this share of the time (combat's own setting; 0.05 is the game's). */
	UFUNCTION(Exec)
	void BSVfxCritChance(float Share = 0.05f);

	/** The same moment Count times in a ring of Radius cm round the player: a crowd's worth, to see the cap work. */
	UFUNCTION(Exec)
	void BSVfxCrowd(FName Row = NAME_None, const FString& Moment = TEXT("impact"), int32 Count = 80, float Radius = 1500.f);

	/** Tremble the camera: light, medium or heavy. */
	UFUNCTION(Exec)
	void BSVfxShake(const FString& Level = TEXT("medium"));

	/** Hold the player's hero and his target for so many milliseconds, the target with its recoil. */
	UFUNCTION(Exec)
	void BSVfxHold(float Milliseconds = 90.f);

	/** The player's two switches, as the settings window will set them (not saved by this command). */
	UFUNCTION(Exec)
	void BSVfxShakeOn(int32 On = 1);

	UFUNCTION(Exec)
	void BSVfxHoldOn(int32 On = 1);

	/** Where the ends of what the player's hero carries are: the blade's point, the staff's head. */
	UFUNCTION(Exec)
	void BSVfxGear();

	/** Read effects.json and the sheet again. */
	UFUNCTION(Exec)
	void BSVfxReload();

	/** The skills' effects in Niagara on (1) or off (0: the flat pictures of before 1 Dec 2026), for a same-fight comparison; no number: only say how it is. */
	UFUNCTION(Exec)
	void BSVfxNiagara(int32 On = -1);

	/** The cost test: Count units near the player cast every skill in turn for Seconds, each one every Cycle seconds (only the effects play, no damage). 0 stops it.
	 *  Only: the skills of one class alone, by its palette's name (cl_knight), for the cost class by class (task fx-001). */
	UFUNCTION(Exec)
	void BSVfxCasters(int32 Count = 10, float Seconds = 12.f, float Cycle = 2.f, FName Only = NAME_None);

	/** The sheet of shapes as the game holds it, to Saved/Tests/vfx_sheet.png. */
	UFUNCTION(Exec)
	void BSVfxSheet();

	// ------------------------------------------------------------------ the world's own small effects

	/** One line of the world's counters (hoof falls heard and puffs made by ground, landings, skids, wakes, rings, pieces, the step's cost); 1 clears them after. */
	UFUNCTION(Exec)
	void BSVfxWorld(int32 Reset = 0);

	/** A check line: is the world's counter (hoof.dirt, heard.hoof.stone, boot.dirt, landings, skids, wakes, rings, splashes, drips, peak, dropped) between Least and Most (Most below 0: no upper end)? "yes" or "NO". */
	UFUNCTION(Exec)
	void BSVfxWorldExpect(const FString& Counter = TEXT(""), int32 Least = 1, int32 Most = -1);

	/** The places that breathe (a chimney, a fountain, the beacon): which were found and where, on or off, how far. */
	UFUNCTION(Exec)
	void BSVfxPlaces();

	/** Switch a place by hand: 1 on, 0 off, -1 as the world's state says (the beacon burns when beacon_lit is on). No id: every place. */
	UFUNCTION(Exec)
	void BSVfxPlace(FName Id = NAME_None, int32 On = 1);

	/** A row's "stand" part at a point Forward and Right of the player, Up over his feet: a place of the test's own (place_fire, place_smoke, ...). */
	UFUNCTION(Exec)
	void BSVfxStand(FName Row = NAME_None, float Forward = 400.f, float Right = 0.f, float Up = 0.f, float Far = 12000.f, float Strength = 1.f);

	/** The high points of a placed mesh in its own centimetres, for the places' table (an uncooked game only). */
	UFUNCTION(Exec)
	void BSVfxProbe(FName Mesh = NAME_None, float Cell = 50.f);

	/** What the world's effects take the ground at the player's feet to be: the surface as the sound hears it, sun or shade, the water there and its current, the wind. */
	UFUNCTION(Exec)
	void BSVfxGround();

	/** ground-001. How what lies on the ground is drawn now (projected, or as before with bs.fx.GroundOld 1), how many ground systems project their pictures, and how many characters take no decal. */
	UFUNCTION(Exec)
	void BSVfxGroundMode();

	/** ground-001's probe. 1: from now on every ground effect that begins writes how much of its pictures the ground hides, drawn the old way (one tilted plane) and projected ("Effects: ground probe | ..."); the sums begin again. 0: off, and the sums are written. -1: the sums only. */
	UFUNCTION(Exec)
	void BSVfxGroundProbe(int32 On = -1);

	/** A check line for the probe: at least AtLeast ground effects measured since it was switched on, no picture hidden by the ground more than AfterMost per cent when projected, and no picture left off faces steeper than 60 degrees (the rule "not up a wall") by more than WallMost per cent. "yes" or "NO". */
	UFUNCTION(Exec)
	void BSVfxGroundExpect(int32 AtLeast = 1, float AfterMost = 2.f, float WallMost = 25.f);

	/** ground-001's cost. What one walk of the ground costs at the player's feet (the walk that says how deep a projection goes): Count walks for a picture that reaches Reach centimetres, none of them shared; the line says the looks at the ground and the microseconds of one walk. Write both numbers: a packaged game does not know the defaults. */
	UFUNCTION(Exec)
	void BSVfxGroundWalk(float Reach = 300.f, int32 Count = 200);

	/** A measure's switch. Rows whose id begins with Prefix are not played from now on (the colour sheets measure a class's skill with "ab_", the creatures' abilities, left out: a boar's warning under the hero is its own skill's colour, not the hero's). "none": every row plays again. */
	UFUNCTION(Exec)
	void BSVfxRowsOff(const FString& Prefix = TEXT("none"));

	/** A skill's circle on the ground by hand (the moment "ground" of a row), Forward of the player, of this radius, for Seconds. Own 0: nobody's (the held ring of aim_ground is ended at once when it is the player's and no key is held). */
	UFUNCTION(Exec)
	void BSVfxCircle(FName Row = NAME_None, float Radius = 300.f, float Seconds = 3.f, float Forward = 0.f, int32 Own = 1);

	/** A check line: are two of the world's counters the same, and at least Least (hoof.dirt and heard.hoof.dirt: a puff for every hoof fall on dirt)? "yes" or "NO". */
	UFUNCTION(Exec)
	void BSVfxWorldSame(const FString& First = TEXT(""), const FString& Second = TEXT(""), int32 Least = 1);

	/** A row's impact part as loose pieces of the world's pool, at a point Forward and Right of the player, at his feet plus Up: a puff, a splash, a ring by hand. */
	UFUNCTION(Exec)
	void BSVfxBurst(FName Row = NAME_None, float Forward = 200.f, float Right = 0.f, float Up = 0.f, float Strength = 1.f);

	/** Every place a test made with BSVfxStand goes away; the level's own places stay. */
	UFUNCTION(Exec)
	void BSVfxStandClear();

	/**
	 * A TEST'S HAND, a player has no such command: Count heroes of the player's own kind come into the level in rings
	 * round him (6 m out to Radius cm) and ride round him at a gallop, on the stable's mounts in turn (Mixed 1) or all
	 * on horses (0), for the frame with a crowd. BSVfxRiders 0 sends them away. The log says how many came and ride.
	 */
	UFUNCTION(Exec)
	void BSVfxRiders(int32 Count = 80, float Radius = 2600.f, int32 Mixed = 1);

	/** Small life: its finders and the places they found, the pieces alive by kind, the bodies, its cost. */
	UFUNCTION(Exec)
	void BSVfxLife();

	/** Small life on (1) or off (0): off takes every piece of it away, for the frame with and without. */
	UFUNCTION(Exec)
	void BSVfxLifeOn(int32 On = 1);

	/** For a test: where the living pieces of small life are now (at most Count): what, where, how far from the camera and how far off its middle. */
	UFUNCTION(Exec)
	void BSVfxLifeWhere(int32 Count = 12);

	/** For a test: every piece of small life drawn in the last frame, where it is on the screen and how big; Label names the picture taken with it. */
	UFUNCTION(Exec)
	void BSVfxLifeProbe(const FString& Label = TEXT("probe"), int32 Count = 40);

	/**
	 * For a test: a switch of small life's drawing. marker, freeze, onelevel: 1 or 0; size: a factor on every piece;
	 * least: a factor on every layer's least size on the screen (0: none); tilt: the least angle its wings are seen at
	 * (degrees, 0: none). least and tilt at -1 go back to the settings.
	 */
	UFUNCTION(Exec)
	void BSVfxLifeDebug(const FString& What = TEXT(""), float Value = 1.f);

	/** For a test: a placed mesh named Mesh as if the level had it, Forward and Right of the hero, its top Top cm over its foot, HalfWidth wide. */
	UFUNCTION(Exec)
	void BSVfxLifeStandIn(const FString& Mesh = TEXT(""), float Forward = 900.f, float Right = 0.f, float Top = 700.f, float HalfWidth = 300.f);

	/** For a test: small life's finders of another level (L_Zone) read on this one. */
	UFUNCTION(Exec)
	void BSVfxLifeFindersOf(const FString& Map = TEXT("L_Zone"));

private:
	UBSEffectsSubsystem* GetEffects() const;
};
