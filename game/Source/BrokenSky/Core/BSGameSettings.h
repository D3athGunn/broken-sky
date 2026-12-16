#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSMountTypes.h"
#include "BSGameSettings.generated.h"

/** A body for one race and sex: a hero's (a row +HeroBodies=(...), the bodies in parts) or one of the zone's
 *  people's (+PersonBodies=(...)), under [/Script/BrokenSky.BSGameSettings]. */
USTRUCT(BlueprintType)
struct FBSHeroBody
{
	GENERATED_BODY()

	/** The race as the design writes it ("light elf", "human", "orc", "dark elf", "draconid"); case, spaces and
	 *  underscores do not matter. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FString Race;

	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	bool bFemale = false;

	/** A skeletal mesh on the shared hero skeleton (SKEL_Hero). */
	UPROPERTY(EditAnywhere, Config, Category = "Hero", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath Mesh;

	/** Leg length against the light elf man's, whose clips every hero shares. This body's stride is the clips'
	 *  stride times this, so its boots hold on the ground at the same game speed as everyone's. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	float StrideScale = 1.f;

	/** Visual equipment scale for this build of hero. Broad shoulders call for a wider bow
	 * even on a body with a short stride. The grip and the combat reach stay fixed. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	float GearScale = 1.f;

	/** How the piece in his right hand (Gear_HandR) turns in the grip as he falls dead and while he lies (pig-fall-001):
	 *  degrees about the piece's own axes, X its front edge, Y across its flat, Z its length, about the grip; turned
	 *  about Z, then Y, then X (FQuat(X) * FQuat(Y) * FQuat(Z)). Eased in from the fall's start and away as he stands up
	 *  (ABSHeroCharacter::GearFallSeconds). Zero: held as the shared fall holds it. For the bodies whose snout the
	 *  shared fall put the blade through, measured in Blender (assets/heroes/scripts/bl_fall.py). */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FVector FallGrip = FVector::ZeroVector;
};

/** One thing a hero carries: its mesh, the socket of SKEL_Hero it sits on in the hand, and the one it is stowed on. */
USTRUCT(BlueprintType)
struct FBSGearPiece
{
	GENERATED_BODY()

	/** A static mesh made to the gear rule (agents/reports/GEAR.md): the grip at its origin. Empty: no such piece. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath Mesh;

	/** The design's item this piece is (it_watchmans_sword): what the interface and the bag call it. None: no item. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FName ItemId;

	/** Where it sits while the weapons are drawn. None: it stays where it is stowed (a quiver). */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FName DrawnSocket;

	/** Where it sits while the weapons are put away. None: it is not shown then. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FName StowedSocket;

	/** Its own shift off the stowed socket, centimetres in the socket's axes (X the piece's front, Z its length): a weapon
	 *  longer or wider than the socket was fitted for keeps out of the hair and the arms (weapons-001; FBSWeaponLook). */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FVector StowedOffset = FVector::ZeroVector;
};

/** What a class carries, or anyone else by an id: a row +ClassGear=(...) under [/Script/BrokenSky.BSGameSettings]. */
USTRUCT(BlueprintType)
struct FBSClassGear
{
	GENERATED_BODY()

	/** A class id of the design (cl_knight), or any other id a hero is given with SetGearId (a road warden's spear). */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FName Id;

	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FBSGearPiece MainHand;

	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FBSGearPiece OffHand;

	/** Worn and never drawn: the archer's quiver. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	FBSGearPiece Worn;
};

/**
 * The game's wiring, kept as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSGameSettings]:
 * which meshes and animation classes the C++ classes use. Any chat can change it without the editor.
 * Everything under /Game/BrokenSky is cooked, so a path named here needs no other reference.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky"))
class BROKENSKY_API UBSGameSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSGameSettings* Get() { return GetDefault<UBSGameSettings>(); }

	/** The hero's skeletal mesh until races and customisation choose it. Empty keeps the stand-in pillar. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath HeroMesh;

	/** The hero's animation Blueprint class (a child of BSHeroAnimInstance). */
	UPROPERTY(EditAnywhere, Config, Category = "Hero", meta = (MetaClass = "/Script/Engine.AnimInstance"))
	FSoftClassPath HeroAnimClass;

	/** The hero's mesh relative to the capsule's centre (feet at the capsule's bottom, most meshes need yaw -90). */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FVector HeroMeshLocation = FVector(0.f, 0.f, -92.f);

	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FRotator HeroMeshRotation = FRotator(0.f, -90.f, 0.f);

	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	float HeroMeshScale = 1.f;

	/** The heroes' bodies (modular, armour-swap-001): one in parts per race and sex, for a player's hero and an AI player
	 *  of every class (the classes differ by what is worn). Mesh is the body's lead, its head, which carries the whole
	 *  skeleton; UBSWornComponent draws the other parts and what is worn in their place. A hero whose race and sex are
	 *  not listed, or who has no race, gets the first row's body. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	TArray<FBSHeroBody> HeroBodies;

	/** The zone's people's bodies: one whole body per race and sex, worn by a person who has no body of his own in
	 *  npc_bodies.json (7 Dec 2026, point 17: the zone's people keep their bodies and clothes). A person whose race
	 *  and sex are not listed gets HeroMesh. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	TArray<FBSHeroBody> PersonBodies;

	/** The body of a player's hero and of an AI player of a race and sex (a +HeroBodies= row), or nullptr. A dedicated
	 *  server asks this too (it loads no body: the row is the word it says of a hero's body). The class is not asked
	 *  any more (every class wears the same body); the word stays until lane online's caller drops it. */
	const FBSHeroBody* FindHeroBody(FName RaceId, bool bFemale, FName ClassId = NAME_None) const;

	/** FindHeroBody by its name of before the swap (armour-swap-001): only for Net/BSNetTools.cpp's word of a hero's
	 *  body on a dedicated server, until lane online asks FindHeroBody there. Nothing else may call it. */
	const FBSHeroBody* FindNewHeroBody(FName RaceId, bool bFemale) const { return FindHeroBody(RaceId, bFemale); }

	/** The body one of the zone's people wears when he has none of his own (a +PersonBodies= row), or nullptr. */
	const FBSHeroBody* FindPersonBody(FName RaceId, bool bFemale) const;

	/** The stable: every mount the game knows. */
	UPROPERTY(EditAnywhere, Config, Category = "Mounts")
	TArray<FBSMountSpec> Mounts;

	/** The mount the hero calls with the mount key until the stable master hands one out. */
	UPROPERTY(EditAnywhere, Config, Category = "Mounts")
	FName DefaultMountId;

	/** The mount with this id, or nullptr. */
	const FBSMountSpec* FindMount(FName Id) const;

	/** What each class carries in its hands and on its back. A hero whose class is not listed carries nothing. */
	UPROPERTY(EditAnywhere, Config, Category = "Gear")
	TArray<FBSClassGear> ClassGear;

	/** The gear row with this id (a class id, or another row's own id), or nullptr. */
	const FBSClassGear* FindGear(FName Id) const;

	/**
	 * Loads every hero body, the hero's animation class, every mount's mesh and animation class and every piece of
	 * gear, and adds what
	 * loaded to Out. The caller keeps Out in a UPROPERTY: then no body is loaded in the middle of play (the first
	 * AI player of each race and sex once cost a frame of 0.3 to 0.5 s). Returns how many paths did not load.
	 */
	int32 LoadBodiesAndMounts(TArray<TObjectPtr<UObject>>& Out) const;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
