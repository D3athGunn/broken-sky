#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSWornCheats.generated.h"

/**
 * The worn pieces' test commands (Tools/Tests/gear_worn.txt). A cheat manager extension: there in development builds,
 * gone in shipping. Results go to LogBrokenSky.
 */
UCLASS()
class BROKENSKY_API UBSWornCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The player's hero wears an item that has a +WornLooks= row (1) or takes it off (0); the line says what shows. */
	UFUNCTION(Exec)
	void BSWorn(FName ItemId = NAME_None, int32 On = 1);

	/** What the player's hero wears that shows, a line. */
	UFUNCTION(Exec)
	void BSWornStatus();

	/**
	 * A body in parts (armour-001): the player's hero's parts beside his head, those drawn bare and those whose place a
	 * worn piece has taken. Every part must be one or the other; with Bare and Under given (0 or more) the counts must
	 * be these. One line, "BSWornParts holds" or an error.
	 */
	UFUNCTION(Exec)
	void BSWornParts(int32 Bare = -1, int32 Under = -1);

	/** Every hero in the level (the player's and the AI players') wears the item (1) or takes it off (0). */
	UFUNCTION(Exec)
	void BSWornAll(FName ItemId = NAME_None, int32 On = 1);

	/**
	 * A line: the heroes in the level, how many of them were drawn in the last quarter of a second, the worn pieces
	 * that exist as components and how many of those were drawn, and the draw distance in use.
	 */
	UFUNCTION(Exec)
	void BSWornCount();

	/**
	 * The player's hero's tabard and cloak in a guild's colours (0 to 1 each: the main colour, then the trim's), as an
	 * AI player's are given them (UBSWornComponent::SetColours). Wear the pieces first.
	 */
	UFUNCTION(Exec)
	void BSWornDye(float R = 1.f, float G = 1.f, float B = 1.f, float R2 = 1.f, float G2 = 1.f, float B2 = 1.f);

	/** The tabard's and the cloak's colours off again (UBSWornComponent::ClearColours): the textures' own. */
	UFUNCTION(Exec)
	void BSWornUndye();

	/**
	 * What the frames cost now, read from the renderer's own counters over the next Seconds: draw calls and triangles
	 * (all passes, and by pass where the engine keeps them), frame, game thread, render thread and graphics card times
	 * (medians, and the worst frame), with the heroes and pieces counted as BSWornCount does. One line, BSWornCost.
	 */
	UFUNCTION(Exec)
	void BSWornCost(FName Label = NAME_None, float Seconds = 5.f);

	/** The worn pieces' own shadows within this distance (cm; 0: none), for the cost of a cloak's shadow. */
	UFUNCTION(Exec)
	void BSWornShadow(float Centimetres = 2500.f);

	/**
	 * How far a stowed piece goes to its run socket in a run (ABSHeroCharacter::GearRunMost): 1 all the way, 0 it stays
	 * where it is carried standing. For pictures of the shield in a run at several places.
	 */
	UFUNCTION(Exec)
	void BSGearRun(float Most = 1.f);

	/**
	 * The crowd's dress (+CrowdWear= rows): 1 every AI player in the level dressed again by the rows, 0 what the rows
	 * put on taken off, 2 only counted. One line, BSWornCrowd: AI players, each item's wearers (and the share), those
	 * dyed in a guild's colours and in free colours, by class; pieces that are components now.
	 */
	UFUNCTION(Exec)
	void BSWornCrowd(int32 Dress = 2);

	/**
	 * The player's hero's worn component taken off (0) and put on again (1): the pieces must go with it (the
	 * reviewer's read of GEAR9). The line counts his skinned components before and after.
	 */
	UFUNCTION(Exec)
	void BSWornRemove(int32 On = 0);

	/**
	 * Weapons' own effects (weapons-001): 1 on, 0 off (the console variable bs.WeaponEffects), then every hero draws
	 * his again. Logs how many heroes carry one in the hand and in the other hand.
	 */
	UFUNCTION(Exec)
	void BSWeaponFx(int32 On = 1);

	/**
	 * Arms every AI player again with one of the weapons of his class and level (weapons-001). MostTier 0: drawn by
	 * his name, as in play; 1..4: the best his class and level have up to that tier (4 = elite; the cost measurement).
	 * Logs how many carry each tier.
	 */
	UFUNCTION(Exec)
	void BSWeaponCrowd(int32 MostTier = 0);

	/**
	 * The effects' cost test (weapons-001): Count heroes of the player's race and sex in a row across the view, Distance
	 * cm ahead and facing him, the classes in turn (knight, archer, mage, mender, skirmisher), each of level 10 with the
	 * best weapon of his class up to MostTier (4 = elite: the staves' richest), drawn. They have no controller and stand
	 * still. Count 0 sends the row away. Logs how many stand and their weapons.
	 */
	UFUNCTION(Exec)
	void BSWeaponStand(int32 Count = 10, int32 MostTier = 4, float Distance = 900.f);

	/**
	 * The shields' cost test (shields-001): Count knights in a row across the view, Distance cm ahead and facing him, as
	 * BSWeaponStand, each with a common sword (tier 1, no effect of its own) and one of the shields of Tier in turn
	 * (3: the three uniques, each with its own light), drawn when Drawn is 1, put away when 0. Count 0 sends the row
	 * away. Logs how many stand, their shields and how many show an overlay.
	 */
	UFUNCTION(Exec)
	void BSShieldStand(int32 Count = 10, int32 Tier = 3, float Distance = 900.f, int32 Drawn = 1);

	/**
	 * The online shape in one machine (weapons-001): the player's shown list (UBSInventoryComponent::GetShownList) is
	 * given to the nearest AI player of his class (IBSHeroPawn::ShowGearList), as another machine would dress his hero
	 * from what the server sends. Logs the list and both heroes' gear lines; the two must name the same items.
	 */
	UFUNCTION(Exec)
	void BSGearShow();
};

/**
 * Registers the commands above when a world begins, and watches the camera: one that moves further than the worn
 * settings' CameraCutDistance in a frame has cut, and every worn piece looks at its distance at once.
 */
UCLASS()
class BROKENSKY_API UBSWornSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSWornSubsystem, STATGROUP_Tickables); }

private:
	FVector LastCamera = FVector::ZeroVector;
	bool bHasCamera = false;
};
