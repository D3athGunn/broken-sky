#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSLightCheats.generated.h"

/**
 * The light's commands, on the console and in test scripts (Tools/Light). A cheat manager extension: there in
 * development builds, gone in shipping. Results go to LogBrokenSky. Pass every parameter in a test script: a
 * packaged build has no default arguments.
 *
 * The values themselves are in Content/BrokenSky/Data/light.json (BSLightSubsystem.h says how).
 */
UCLASS()
class BROKENSKY_API UBSLightCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/** What the file wrote onto the level and what it could not. */
	UFUNCTION(Exec)
	void BSLight();

	/** 1: the light the map itself holds, as it was cooked (a before). 0: the file's light again (the after). */
	UFUNCTION(Exec)
	void BSLightOwn(int32 On);

	/** Reads light.json again and writes it onto the level. */
	UFUNCTION(Exec)
	void BSLightReload();

	/**
	 * One value by hand, for trying: BSLightSet look FilmToe 0.5, BSLightSet look ColorGainShadows 1 1 1.2 1,
	 * BSLightSet sky_light Intensity 1.6, BSLightSet place:Dawnglade LumenSkylightLeaking 0.4,
	 * BSLightSet grade ColorGradingIntensity 0.5, BSLightSet look FilmToe null (the override off).
	 * A material's parameter: BSLightSet material:look:/Game/BrokenSky/Environment/Light/M_ShadeLift ShadeFloor 0.5.
	 * It stays until the light is written again: BSLightOwn, BSLightReload, another band of the sun, or a quality
	 * level that has values of its own coming or going.
	 */
	UFUNCTION(Exec)
	void BSLightSet(const FString& Target, const FString& Name, const FString& Values);

	/**
	 * One of the placed sky's own values, for trying (light-look-001): BSSkySet MieScale 0.003, BSSkySet SkyBrightness 1.2,
	 * BSSkySet CloudBrightness (R=1.2,G=1.2,B=1.3,A=1). The sky sets all its parts again from its values at once. Its
	 * values in the level and in ABSSky's defaults stay as they are: the next play has them again.
	 */
	UFUNCTION(Exec)
	void BSSkySet(const FString& Name, const FString& Value);

	/** A scalar of the sky's cloud material, for trying: BSSkyCloud ExtinctionPerM 0.08. It gives the clouds an instance of their own. */
	UFUNCTION(Exec)
	void BSSkyCloud(const FString& Name, float Value);

	/** Every value of the level's sun, sky light, air, fog and post-process volumes as they are now, and the light's console variables. */
	UFUNCTION(Exec)
	void BSLightLevel();

	/**
	 * A check for a test: BSLightExpect written 14 (at least so many values written), BSLightExpect refused 0,
	 * BSLightExpect applied 1, BSLightExpect materials 1 (so many post-process materials of the file stand on volumes),
	 * BSLightExpect rigid_foliage 20 (at least so many placed foliage components keep a rigid shadow in the cache; 0: none).
	 */
	UFUNCTION(Exec)
	void BSLightExpect(const FString& What, int32 Value);

	/**
	 * A check of a value as it is on the level now, not of what was asked for: BSLightExpectValue look
	 * LocalExposureShadowContrastScale 0.6, BSLightExpectValue sky_light LowerHemisphereColor 0.11 0.10 0.08,
	 * BSLightExpectValue look bOverride_FilmToe 1 (a setting's override switch). Colours: as many numbers as given.
	 */
	UFUNCTION(Exec)
	void BSLightExpectValue(const FString& Target, const FString& Name, const FString& Values);

	/**
	 * A check of a console variable's number and of who set it last (Scalability, ProjectSetting, Console, ...; "any"
	 * for whoever): BSLightExpectVariable r.SkylightIntensityMultiplier 1 Scalability.
	 */
	UFUNCTION(Exec)
	void BSLightExpectVariable(const FString& Name, float Value, const FString& SetBy);

	/** A check that a value is refused, and nothing written: BSLightExpectRefused sun Intensity 5 (the times of day own it). */
	UFUNCTION(Exec)
	void BSLightExpectRefused(const FString& Target, const FString& Name, const FString& Values);

	/**
	 * Writes a value as another system of the game would: nothing is kept, so BSLightOwn does not give it back. For
	 * tests that a value the light's file does not name survives the file's light going on and off:
	 * BSLightPoke look VignetteIntensity 0.33.
	 */
	UFUNCTION(Exec)
	void BSLightPoke(const FString& Target, const FString& Name, const FString& Values);

	/** The trees seen from far, in a line: how many kinds and trees the level's foliage has, how many have a far copy, and from where (BSFarTrees.h). */
	UFUNCTION(Exec)
	void BSFarTrees();

	/**
	 * A check of the far trees as they stand now. It only looks: nothing is put right first, so a far layer that did
	 * not follow by itself fails. An error line unless: copies N (so many kinds of tree have a far copy at least;
	 * with 0: none has), start N (every copy begins at N cm), trees N (the level's foliage has so many trees at
	 * least), whole 1 (every kind of tree has a copy and every tree is in one), wrong N (so many kinds are not as they
	 * should be, read from the foliage components themselves: a kind with an end distance and no copy, a copy that
	 * begins elsewhere than its foliage ends or holds other trees, a copy whose foliage has no end distance).
	 * BSFarTreesExpect copies 0 at Epic; BSFarTreesExpect start 60000 and BSFarTreesExpect wrong 0 at the view
	 * distance level Low.
	 */
	UFUNCTION(Exec)
	void BSFarTreesExpect(const FString& What, int32 Value);

	/**
	 * The figures' mark in a line: how many pawns there are and how many of their meshes carry the mark (BSFigures.h).
	 * It also notes the three counts (pawns, marked meshes, meshes marked when new) for BSFiguresExpect's "more" checks.
	 */
	UFUNCTION(Exec)
	void BSFigures();

	/**
	 * A check of the figures' mark as it stands now (it only looks). An error line unless: marked N (so many meshes
	 * carry the mark at least; with 0: none does), unmarked N (no more than so many visible meshes of pawns are
	 * without it), others N (no more than so many are left to another stencil value), pawns N (the world has so many
	 * pawns at least), new N (so many meshes at least were marked in the frame after their pawn was spawned). Against
	 * the counts the last BSFigures line noted: morepawns N (so many more pawns at least), moremarked N (so many more
	 * marked meshes), morenew N (so many more meshes marked in the frame after their pawn was spawned).
	 */
	UFUNCTION(Exec)
	void BSFiguresExpect(const FString& What, int32 Value);

	/**
	 * For frame-rate tests (light-006): changes the level's placed foliage of one kind while the game runs, and logs how
	 * many components and instances it touched. Part: a piece of the mesh's name ("Tree_", "Plant_Fern", "Flower_") or
	 * "all"; the far trees' copies (BSFarTrees.h) count as the trees they copy. What: show (Value 1 or 0), shadow (1 or
	 * 0), cull (the end distance in cm, the start set to 75% of it; 0: no end), wpo (the distance in cm from which
	 * the wind's movement stops; 0: everywhere; -1: none at all), cache (the shadow's cache: 0 the engine's own, 2 rigid:
	 * a swaying tree keeps its shadow). Nothing is saved: the level is as before at the next start. BSFoliage list all 0
	 * logs each kind's components, instances and settings.
	 */
	UFUNCTION(Exec)
	void BSFoliage(const FString& What, const FString& Part, int32 Value);

	/** The lanterns' lights (BSLanterns.h): how many by mesh, the sun's height, their strength and why they are off. 1: find them again first. */
	UFUNCTION(Exec)
	void BSLanterns(int32 FindAgain);

	/**
	 * Tries a look of the lights in a running game (light-006): BSLanternsSet fire candelas 400, or lantern radius 900.
	 * Who: fire or lantern. What: candelas, radius (cm), source (cm), indirect, volumetric, shadows (0 or 1), colour_r, colour_g,
	 * colour_b. It lasts until the game ends; light.json is not changed.
	 */
	UFUNCTION(Exec)
	void BSLanternsSet(const FString& Who, const FString& What, float Value);

	/**
	 * A check for a test: BSLanternsExpect lights 40 (at least so many lights stand at lanterns; lights 0: none at
	 * all, a dedicated server), BSLanternsExpect shining 40 (at least so many are drawn now), BSLanternsExpect
	 * shining 0 (none: by day, or off at this quality). BSLanternsExpect fires N (light-006: at least so many fires'
	 * lights are drawn; fires 0: none). BSLanternsExpect shining:SM_SkystepsLamp_Lit 1 (at least so many lights of that
	 * mesh's glass are drawn; 0: none).
	 */
	UFUNCTION(Exec)
	void BSLanternsExpect(const FString& What, int32 Value);

private:
	/** What the last BSFigures line counted: pawns, marked meshes, meshes marked when new. */
	int32 NotedPawns = 0;
	int32 NotedMarked = 0;
	int32 NotedNew = 0;
};
