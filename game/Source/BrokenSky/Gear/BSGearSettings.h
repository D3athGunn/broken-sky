#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Combat/BSCombatSettings.h"
#include "BSGearSettings.generated.h"

struct FBSClassGear;
struct FBSGearPiece;
struct FBSHeroIdentity;

/**
 * One weapon item's look (weapons-001, the weapons): the mesh it shows on its class's sockets (the class's +ClassGear=
 * row gives the sockets, the draw clips and, for a pair of daggers, the other hand) and its effect. Written by
 * Tools/Gear/weapons.py:  +WeaponLooks=(Item="it_x",Mesh="/Game/BrokenSky/Gear/Weapons/SM_...",Effect="...",
 * EffectFloats=(("Rate",1.0)),EffectColors=(("Color",(R=1,G=0.5,B=0.2,A=1))))
 */
USTRUCT()
struct FBSWeaponLook
{
	GENERATED_BODY()

	/** The design's item id (design/items.json). */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FName Item;

	/** A static mesh made to the gear rule: the middle of the grip at its origin, the length along +Z, the edge along +X. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath Mesh;

	/** Nothing to see (bare or wrapped fists): it is worn in the main hand and has no mesh. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	bool bBare = false;

	/** The +ClassGear= row whose sockets it is carried on (cl_knight for a sword, cl_skirmisher for a pair of daggers): the
	 *  weapon's kind decides where it hangs, not who holds it. None: the holder's class's row. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FName Sockets;

	/** A looping Niagara system fixed to the weapon (and to the other hand's for a pair). Empty: none (a common weapon). */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon", meta = (AllowedClasses = "/Script/Niagara.NiagaraSystem"))
	FSoftObjectPath Effect;

	/** The effect's own user parameters, each set as User.<name>. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	TMap<FName, float> EffectFloats;

	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	TMap<FName, FLinearColor> EffectColors;

	/** Its shift off the stowed socket, centimetres in the socket's axes: the least that keeps the model out of the hero's
	 *  hair, head, arms and body there and still resting on him (assets/gear/source/scripts/bl_weapon_stow_fit.py, the light
	 *  elf man; weapon_stow_fit.json). Zero: on the socket itself. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FVector StowedOffset = FVector::ZeroVector;

	/** Its turn on the stowed socket, about its own grip: a sword hangs point down, where a staff stands. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FRotator StowedTurn = FRotator::ZeroRotator;

	/** Its turn in the hand, about its own grip: how the fist sits on it (a rifle's stock lies aslant in the palm). Written by the pose tools. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FRotator DrawnTurn = FRotator::ZeroRotator;

	/** Its shift more in the saddle, centimetres in the same axes as StowedOffset (the piece's own place then, so in the
	 *  saddle along the turned piece), eased in with the saddle's turn (GearRideTilt): the
	 *  tallest shield, lowered on the back on foot, rested its foot on the saddle's cantle (polish-002, the item
	 *  13). Written by Tools/Gear/shields.py. Zero: none. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	FVector StowedRideOffset = FVector::ZeroVector;

	/** Its size put away, as a share of its size in the hand, about the mesh's own origin (StowedOffset is not made
	 *  smaller with it). On the bodies the tallest shield's lower rim met the raised heel at every stride of a run
	 *  (armour-swap-001; assets/heroes/scripts/bl_run.py measures it against every body); smaller about its top edge,
	 *  it clears every body's heel and its top stays where it stood. Eased with the piece's way to and from the hand
	 *  (ABSHeroCharacter::TickGear). Written by Tools/Gear/shields.py. 1, or 0 and under: as in the hand. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	float StowedScale = 1.f;

	/** A shield (shields-001, the nine shields): carried in the other hand, on the Sockets row's off-hand sockets (the
	 *  knight's Gear_ForearmL, stowed Gear_BackShield), beside whatever weapon is in the main hand. Its mesh follows the gear
	 *  rule for a shield: the middle of the back at the origin, the face +X, the top +Z. Written by Tools/Gear/shields.py. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	bool bOffHand = false;

	/** A shield's turn about its own face (X) in the hand, degrees: the forearm socket lays the forearm straight across
	 *  the shield (right for the old round one); turned, the arm crosses its back aslant and a tall shield stands upright
	 *  in the hero's stance, as a kite's straps are set. The fit through the player's camera: Tools/Gear/shields.py. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon")
	float DrawnRoll = 0.f;

	/** A material drawn over the piece, the same mesh again (UMeshComponent's overlay): a shield's own light, fitted to
	 *  its model (the eagle's glowing bronze, the clouds drifting in the shattered sky, a sheen of water). It comes from the
	 *  item's data, so every hero that carries the item shows it, online too. Its strength is the piece's custom primitive
	 *  data OverlayQuietIndex (0 in the hand; put away, 1 - StowedEffectAlpha). Empty: none (a common shield). */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath Overlay;

	/** The lighter overlay shown while the effects' quality is below High (sg.EffectsQuality < 2): its glow alone, no moving
	 *  layer. Empty: the overlay is not drawn below High. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapon", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath OverlayLow;
};

/** What one kind of creature holds: the rows a look's own Held= would have, by the kind's id. */
USTRUCT()
struct FBSCreatureHeldRow
{
	GENERATED_BODY()

	/** The creature's id in design/creatures.json (cr_rimcutter_chiseler). */
	UPROPERTY(EditAnywhere, Config, Category = "Held")
	FName Id;

	UPROPERTY(EditAnywhere, Config, Category = "Held")
	TArray<FBSCreatureHeld> Held;
};

/**
 * Where a piece that leaves the hand in the death fall comes to rest (pig-fall-003, option a): the shared fall has
 * no clear place for the shield and the bow on the arm he lands on, the staff in his right fist or the left dagger, so
 * as he lands the piece leaves the hand and lies flat on the ground beside him; a blade in his right hand stays there.
 * One row per hand's socket, under [/Script/BrokenSky.BSGearSettings]:
 *   +DeathDrops=(Socket="Gear_ForearmL",Place=(X=20,Y=-95),Yaw=0)
 * Worked out from where he stood and the way he faced, which are the server's, so every machine lays it alike.
 */
USTRUCT()
struct FBSDeathDrop
{
	GENERATED_BODY()

	/** The hand's socket the piece leaves (Gear_ForearmL). A socket with no row keeps its piece (Gear_HandR). */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	FName Socket;

	/** The middle of the piece at rest, centimetres from where he stood, in his own frame as he stood: X ahead, Y to his right. */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	FVector2D Place = FVector2D::ZeroVector;

	/** The way the piece's longest side lies on the ground, degrees from the way he faced (to his right is 90). */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	float Yaw = 0.f;

	/** The piece lies on its thinnest side; true: the other face of it up. */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	bool bFlip = false;

	/** Seconds after the blow that it leaves the hand; 0: UBSGearSettings::DeathDropAt. The left dagger goes early: the
	 *  clip's own left hand passes through the trunk at about 0.3 to 0.5 s. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float At = 0.f;
};

/**
 * The gear lane's rows that belong to no one hero, in a block of their own in Config/DefaultGame.ini so that the
 * creatures' looks are not rewritten when a tool gains a number:
 *   [/Script/BrokenSky.BSGearSettings]
 *   +CreatureHeld=(Id="cr_foreman_brugga",Held=((Mesh="...",Socket="Gear_HandR",bRest=True,RestRotation=(...))))
 * A row here takes the place of the Held= of that creature's +CreatureLooks= row, whole.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Broken Sky Gear"))
class BROKENSKY_API UBSGearSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSGearSettings* Get() { return GetDefault<UBSGearSettings>(); }

	/** What the creature of this id holds: this block's row if it has one, else what its look says. */
	static const TArray<FBSCreatureHeld>& HeldOf(FName Id, const TArray<FBSCreatureHeld>& OfItsLook);

	UPROPERTY(EditAnywhere, Config, Category = "Held")
	TArray<FBSCreatureHeldRow> CreatureHeld;

	// ------------------------------------------------------------------ weapons (weapons-001)

	/** Each weapon item's mesh and effect. */
	UPROPERTY(EditAnywhere, Config, Category = "Weapons")
	TArray<FBSWeaponLook> WeaponLooks;

	/** A weapon's effect while it is put away on the back or the hip, as a share of the effect in the hand (User.Alpha). */
	UPROPERTY(EditAnywhere, Config, Category = "Weapons", meta = (ClampMin = "0", ClampMax = "1"))
	float StowedEffectAlpha = 0.35f;

	/**
	 * AI players carry the weapons by the players' rules (UBSWornComponent::ArmAsCrowd): a weapon of his class whose
	 * item level is not above his. Of a hundred, so many carry the best tier their class and level have up to common,
	 * up to magic, up to unique and up to elite (a draw by his name, so it is the same every time).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Weapons", meta = (ClampMin = "0"))
	int32 CrowdUpToCommon = 55;

	UPROPERTY(EditAnywhere, Config, Category = "Weapons", meta = (ClampMin = "0"))
	int32 CrowdUpToMagic = 25;

	UPROPERTY(EditAnywhere, Config, Category = "Weapons", meta = (ClampMin = "0"))
	int32 CrowdUpToUnique = 15;

	UPROPERTY(EditAnywhere, Config, Category = "Weapons", meta = (ClampMin = "0"))
	int32 CrowdUpToElite = 5;

	// ------------------------------------------------------------------ the death fall (pig-fall-003)

	/** The pieces that leave the hand as he lands in the death fall, and where each comes to rest (FBSDeathDrop). */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	TArray<FBSDeathDrop> DeathDrops;

	/** Seconds after the blow that the piece leaves the hand: just before his left hand meets the ground (0.6 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float DeathDropAt = 0.55f;

	/** Seconds it takes from the hand to its rest on the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float DeathDropSeconds = 0.3f;

	/** Seconds it takes from the ground back into his hand as he stands up beside it. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float DeathPickSeconds = 0.35f;

	/** Farther than this from its socket as he stands up (he stood up elsewhere), it is in his hand at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "cm"))
	float DeathPickMostCm = 300.f;

	/** The row for a hand's socket; null for a socket whose piece stays in the hand. */
	static const FBSDeathDrop* DeathDropOf(FName Socket);

	/** The look of a weapon item; null for an item that has none. */
	static const FBSWeaponLook* LookOf(FName ItemId);

	/** Local XYZ factors at the grip before the item's own stowed size. Use the same type in the hand and on the body. */
	static FVector BodyPieceScale(FName StowedSocket, float BodyScale);

	/**
	 * The pieces a hero of the class carries with this weapon item in his hands: his class's +ClassGear= row (its sockets,
	 * what is worn with it, the other hand of a pair) with the item's own mesh. False if the item has no look, its look is
	 * a shield's (bOffHand) or the class no row. The other hand's own item (the knight's shield) is the caller's:
	 * MakeOffHand.
	 */
	static bool MakePieces(FName ClassId, FName MainItem, FBSClassGear& Out);

	/**
	 * The other hand's piece for a shield item (a look with bOffHand): the off hand of the look's Sockets row (else his
	 * class's), its sockets with the item's own mesh and stowed shift. False if the item is no shield with a look, or the
	 * row carries nothing of its own in the other hand (a pair of daggers holds the main hand's item there), or the
	 * wearer's class (ClassId, when given) carries nothing of its own there: a shield never shows on a class that carries
	 * none, whatever asks (a cheat, a list from before a change of class; the judge's read, 5 Dec).
	 */
	static bool MakeOffHand(FName ClassId, FName OffItem, FBSGearPiece& Out);

	/**
	 * The weapon an AI player carries: of his class, at most his level, the tier drawn by his name (the Crowd shares);
	 * none if his class has none.
	 */
	static FName CrowdWeapon(const UObject* WorldContext, const FBSHeroIdentity& Who, int32 MostTier = 0);

	/**
	 * The shield an AI player carries (shields-001), by the players' rules: an off-hand item his class may wear, with a
	 * look, whose item level is not above his; the best tier up to one drawn by his name with the Crowd shares (its own
	 * draw, so his shield's tier is not always his weapon's). None if his class carries no shield.
	 */
	static FName CrowdShield(const UObject* WorldContext, const FBSHeroIdentity& Who, int32 MostTier = 0);

	/** Whether weapons show their effects (the console variable bs.WeaponEffects, BSWeaponFx): on unless switched off.
	 *  It switches the shields' overlays too. */
	static bool WeaponEffectsOn();

	/** Only the loop the hero currently owns for a piece, never a retired effect. */
	static const FName ActiveWeaponLoop;

	/** The overlay of a look for the effects' quality now: Overlay at High and above, else OverlayLow; null if none. */
	static class UMaterialInterface* OverlayOf(const FBSWeaponLook* Look);

	/** The custom primitive data index an overlay reads as how quiet it is (0 in full, 1 gone). */
	static constexpr int32 OverlayQuietIndex = 0;
};
