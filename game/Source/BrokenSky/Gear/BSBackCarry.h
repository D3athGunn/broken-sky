#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSBackCarry.generated.h"

/**
 * The cloak under the weapons on the back (armour-light-002, piece C2). On the bodies the cloak hangs straight down
 * behind the jacket worn, and a weapon put away on the back (a shield, a bow and the archer's quiver, a staff, a
 * crook) lay half under it. While a cloak is worn the stowed weapon lies on the cloth instead: turned about the line
 * across it through its origin (its lower end out) and moved out, by the least that leaves the cloth under all of it
 * but a shield's handle.
 *
 * The turn and the move are measured in Blender for every body, jacket fit and back weapon
 * (game/Tools/Heroes/back_carry/back_carry.py) and read from Content/BrokenSky/Data/back_carry.json. The hero's stow
 * code applies them to the piece's place (ABSHeroCharacter::GearRunPlace), in the piece's own axes, before its own
 * shift (StowedOffset). For any body, jacket, socket or weapon the table does not have, nothing moves.
 */
struct BROKENSKY_API FBSBackCarry
{
	/**
	 * The turn and move of a weapon stowed on Socket of this body (its skeletal mesh asset) over a worn cloak, with that
	 * jacket fit worn (None: no jacket): identity when there is none. WithMesh: the hero's main-hand weapon's mesh, when
	 * the piece is not it (the archer's quiver over his bow).
	 */
	static FTransform Of(const UObject* BodyMesh, FName JacketFit, FName Socket, const UObject* PieceMesh, const UObject* WithMesh = nullptr);

	/**
	 * The same from names: body as the mesh's ("SK_HumanMan"), fit "Bare" or "Ord2", the weapon's mesh's name. With: the
	 * hero's main-hand weapon's mesh, for the archer's quiver, which lies over the bow on the back (its row for that bow
	 * if the table has one, else its own).
	 */
	static bool Find(FName BodyMesh, FName Fit, FName Socket, FName PieceMesh, float& OutCentimetres, float& OutDegrees, FName With = NAME_None);

	/** (Re)reads the table; the number of rows read. */
	static int32 Load();

	/**
	 * Changes when the table is read again: a fit found before (ABSHeroCharacter's cache) is
	 * found again.
	 */
	static int32 Stamp();

	/** The items that carry this mesh, as the table lists them (for the test's line). */
	static const TArray<FName>* ItemsOf(FName PieceMesh);
};

/** The back carry's test commands (Tools/Tests/armour_back_carry.txt). Results go to LogBrokenSky. */
UCLASS()
class BROKENSKY_API UBSBackCarryCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/**
	 * A line for each weapon stowed on the player's hero's back: the body, the jacket fit, the socket and the weapon,
	 * the table's turn and move, and whether the piece is where the stow code puts it with them (over a cloak, on one of
	 * the bodies) or without them (no cloak), and at its size on this body including the item's StowedScale: "yes" or
	 * "NO". Stand still: a run moves the pieces.
	 * Expect (optional, words joined by commas): "fit=<fit>" the jacket fit he must wear (Bare: none);
	 * "<place>=<item>" (chest, hands, legs, feet or back; the item or none) what that place must show, as it is drawn;
	 * every other word a weapon mesh that must be on his back, e.g. "BSBackCarryCheck fit=Ord1,chest=it_bonesetters_coat,
	 * back=it_roadwardens_cloak,SM_Shield_Unique_1" (the judge's reads of armour-swap-light-001: a picture must not pass
	 * with the wrong shield, jacket or dress).
	 */
	UFUNCTION(Exec)
	void BSBackCarryCheck(const FString& Expect);

	/** Reads Content/BrokenSky/Data/back_carry.json again; the pieces take it at their next fit. */
	UFUNCTION(Exec)
	void BSBackCarryReload();
};

/** Registers the commands in every world. */
UCLASS()
class BROKENSKY_API UBSBackCarrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
};
