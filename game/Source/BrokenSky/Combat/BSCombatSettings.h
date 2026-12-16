#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSCombatTypes.h"
#include "BSCombatSettings.generated.h"

/**
 * A thing a creature's body holds for good: a pick, a crossbow, a sledgehammer. In a look's row:
 *   Held=((Mesh="/Game/BrokenSky/Gear/Rimcutters/SM_RimcutterPick.SM_RimcutterPick",Socket="Gear_HandR"))
 * The socket is one of the body's skeleton (on a person the heroes' hand sockets: Gear_HandR, Gear_HandL, Gear_StaffR,
 * Gear_BowL); the piece follows the body's own scale.
 */
USTRUCT(BlueprintType)
struct FBSCreatureHeld
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath Mesh;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName Socket;

	/** The piece in the socket's own space, for a grip the socket was not made for. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01"))
	float Scale = 1.f;

	/**
	 * A long tool between blows: with bRest the piece lies at RestLocation and RestRotation (the socket's own space,
	 * as Location and Rotation are) whenever no one-shot clip plays on the body (no blow, no ability, no flinch), and
	 * goes to Location and Rotation for the clip: a sledgehammer shouldered, not held level into the foe.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look|Rest")
	bool bRest = false;

	UPROPERTY(EditAnywhere, Config, Category = "Look|Rest", meta = (Units = "cm"))
	FVector RestLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Look|Rest")
	FRotator RestRotation = FRotator::ZeroRotator;

	/** Seconds from the grip of a blow back to the rest, and from the rest to the grip when a clip begins. */
	UPROPERTY(EditAnywhere, Config, Category = "Look|Rest", meta = (ClampMin = "0", Units = "s"))
	float RestSeconds = 0.35f;

	UPROPERTY(EditAnywhere, Config, Category = "Look|Rest", meta = (ClampMin = "0", Units = "s"))
	float GripSeconds = 0.12f;

	/**
	 * A bolt on a crossbow: more than 0 and the piece is not seen for this long after the creature's shot leaves (the
	 * dart is in the air, then the next bolt is laid in); it lies there at all other times, the aiming and a broken aim too.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look|Shot", meta = (ClampMin = "0", Units = "s"))
	float AwayAfterShot = 0.f;
};

/**
 * What a creature kind looks like until it has a body of its own, as text in Config/DefaultGame.ini:
 *   +CreatureLooks=(Id="cr_furrow_boar",Mesh="/Game/...",AnimClass="/Game/..._C",Scale=0.75,Tint=(R=0.45,G=0.3,B=0.2,A=1))
 * With no Mesh the creature is a plain box of Size with a nose that shows its facing, in its Tint.
 * A real mesh later is a change of this row and nothing else.
 */
USTRUCT(BlueprintType)
struct FBSCreatureLook
{
	GENERATED_BODY()

	/** The creature's id in design/creatures.json. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName Id;

	/** A skeletal mesh (the hero's, a mount's, later its own). Empty: the plain box. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath Mesh;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (MetaClass = "/Script/Engine.AnimInstance"))
	FSoftClassPath AnimClass;

	/** The kind's coats: each animal wears one of them, picked at random, on the mesh's first material. Empty: the mesh's own. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	TArray<FSoftObjectPath> Coats;

	/** Used while AnimClass is not in the project yet (its Blueprint is still to be built). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (MetaClass = "/Script/Engine.AnimInstance"))
	FSoftClassPath StandInAnimClass;

	/** The body's name in mount_clips.json (WarBoar, WhiteStag, RidingHorse): its attack's clip and the blow's moment are read there. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName Clips;

	/** How fast the body turns. A long body turns slower and runs in arcs. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "30", Units = "deg/s"))
	float TurnRate = 540.f;

	/** A body with no death clip is laid on its side this high over the ground (half its width). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float LyingHeight = 25.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	float Scale = 1.f;

	/** The mesh's offset in cm from the capsule's bottom middle (Z 0: the mesh's origin at the capsule's bottom; minus lowers the body onto the floor). Most meshes need yaw -90. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FVector MeshLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FRotator MeshRotation = FRotator(0.f, -90.f, 0.f);

	/** Set on the materials' "Tint" and "Color" parameters, where they have one (not on a coat). */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FLinearColor Tint = FLinearColor(0.6f, 0.4f, 0.24f, 1.f);

	/** The plain box: length, width, height in cm. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FVector Size = FVector(130.f, 60.f, 80.f);

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float CapsuleRadius = 50.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float CapsuleHalfHeight = 60.f;

	/**
	 * The ground the body covers, from the capsule's middle: to its nose, to its tail's end, to each side. 0: measured
	 * from the mesh's own box (the log says what was measured for each kind when its first body is made).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cm"))
	float BodyFront = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cm"))
	float BodyBack = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cm"))
	float BodyHalfWidth = 0.f;

	/** What the body holds, each on a socket of its skeleton. A piece whose mesh or socket is missing is left out and the log says so. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	TArray<FBSCreatureHeld> Held;
};

/**
 * Combat's tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSCombatSettings].
 * What a skill does and how hard a creature hits is in the design's JSON, not here.
 * Distances are centimetres, times seconds, angles degrees.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: combat"))
class BROKENSKY_API UBSCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSCombatSettings* Get() { return GetDefault<UBSCombatSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---------------------------------------------------------------- data

	/** Folder under Content/ with the design's JSON (Tools/AIPlayers/sync_data.py fills it). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString DataFolder = TEXT("BrokenSky/Data");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString ClassesFile = TEXT("classes.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString CreaturesFile = TEXT("creatures.json");

	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString PlacesFile = TEXT("places.json");

	/** The heroes' clips with their lengths and named times (hit_s), written by the animation lane. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString HeroClipsFile = TEXT("hero_clips.json");

	/** The clips of the mounts' bodies, which creatures walk on too (the mounts' animation export writes it). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString BodyClipsFile = TEXT("mount_clips.json");

	/** The classes' skill trees (design/skill_trees.json, task skills-001): slots 5 and 6, ranks, talents, the branch at level 6. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString TreesFile = TEXT("skill_trees.json");

	/** The races' own parts (design/races.json, task skills-001): a racial ability and a trait each, the War Pigs too. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString RacesFile = TEXT("races.json");

	/** The action bar's slot of a racial ability (the class's skills fill 1 to 6). */
	UPROPERTY(EditAnywhere, Config, Category = "Data", meta = (ClampMin = "1", ClampMax = "12"))
	int32 RacialSlot = 7;

	/** The class of a hero whose identity names none (the player, until character creation). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FName DefaultClass = TEXT("cl_knight");

	/** Creature bodies until they have their own. A kind with no row is a plain box. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures")
	TArray<FBSCreatureLook> CreatureLooks;

	/** The kinds whose camps the design's "spawns" make. Empty: every kind. Stage 1 has the boar. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures")
	TArray<FName> CampCreatures = { TEXT("cr_furrow_boar"), TEXT("cr_meadow_horse"), TEXT("cr_furrowling"), TEXT("cr_grandmother_tusk"), TEXT("cr_glade_sheep"),
		TEXT("cr_dapple_stag"), TEXT("cr_pale_hind"), TEXT("cr_wild_white_stag"),
		TEXT("cr_cliff_wyrmling"), TEXT("cr_old_brasscrest"), TEXT("cr_shade_lizard"), TEXT("cr_wild_rift_strider"), TEXT("cr_cragback"), TEXT("cr_grey_wolf") };

	/** Levels whose name contains one of these words get the design's camps by themselves. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures")
	TArray<FString> CampMaps = { TEXT("L_Zone") };

	// ---------------------------------------------------------------- fighting

	/** A unit is in combat for this long after it last dealt or took damage. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "s"))
	float CombatSeconds = 6.f;

	/** Out of combat a hero wins back this share of its health a second. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0"))
	float RegenShare = 0.04f;

	/** A skill aimed at an enemy needs the enemy within this angle of the unit's facing, to either side. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", ClampMax = "180"))
	float FacingHalfAngle = 75.f;

	/**
	 * The same angle for the player's own hero and the foe he has chosen. 180: his facing is not asked at all, so his plain
	 * attack and every skill aimed at the foe go on while he runs round it, strafes or has his back to it. A or D
	 * turn him 190 degrees in a second: with FacingHalfAngle's 75 degrees less than half a second of a key took the
	 * foe out of the angle, and every swing was refused in silence until he turned back. AI players and creatures keep
	 * FacingHalfAngle: they turn themselves to their target.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", ClampMax = "180"))
	float PlayerFacingHalfAngle = 180.f;

	/**
	 * The player's own hero turns to the foe he attacks while no hand is on him: no key moves or turns him and the
	 * right button does not steer. At the keys' own turning rate. So one who has run round his foe and stops does not
	 * strike it with his back to it. A key or the right button has him again at once.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting")
	bool bPlayerTurnsToFoe = true;

	/** A hero's blow is a critical hit this often (0 to 1). The design has no critical hits yet: this number and the next are the combat lane's. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", ClampMax = "1"))
	float CritChance = 0.05f;

	/** ...and then does this many times its damage. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "1"))
	float CritMultiplier = 1.5f;

	/**
	 * Worn armour takes a hundredth off the damage a hero takes for each point, and never more than this share of it
	 * (0.6: sixty points count, the rest do nothing). A guard (Stand Fast) multiplies what is left.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", ClampMax = "0.95"))
	float ArmourMostShare = 0.6f;

	/**
	 * The design's rule: a skill beyond level 1 (slot 3 at level 2, slot 4 at level 4) is known once the hero's own class
	 * trainer has taught it. A hero made at a level (SetupHero, a test's BSCombatLevel) knows what that level allows; only a
	 * level gained in play waits for the trainer. False: the level itself teaches, as before the inventory.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting")
	bool bTrainerTeaches = true;

	/** How fast a hero covers the ground in a charge, a dash or a leap (Shield Rush, Slip Step, Leap Back). */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "100", Units = "cm/s"))
	float DashSpeed = 2400.f;

	/** A dash through a target ends this far behind it; a charge ends this far in front of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "cm"))
	float DashGap = 60.f;

	/** A line of sight that begins inside a solid thing (the eyes in a rock's hull) goes on through it for this far
	 *  at the most; out of it by then, the thing blocks only where the line meets it again; deeper in, it blocks. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "cm"))
	float SightInsideMost = 150.f;

	/** A dash covers the ground in pieces no longer than this, each onto ground its hero could walk on: where the
	 *  ground ends (a ledge, a roof's edge, a drop deeper than a step) the dash ends on the last piece. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "5", Units = "cm"))
	float DashStepMost = 30.f;

	/** A dash never ends inside a wall or another body: its hero's capsule, slimmer by this (a brush is no overlap)... */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "cm"))
	float DashFreeSlack = 8.f;

	/** ...and with its foot lifted by this (the ground he stands on, a step, a slope are not in his place) must be
	 *  free where the dash ends, or he is put back on the dash's last free place. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "cm"))
	float DashFreeLift = 45.f;

	/** A shard falls this long before it lands (Falling Shard: a skill aimed at an enemy with a radius). */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "s"))
	float AreaFallSeconds = 0.5f;

	/** Someone thrown back by a blow is in the air about this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0.1", Units = "s"))
	float KnockbackSeconds = 0.35f;

	/** Moving faster than this breaks a cast. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "cm/s"))
	float CastBreakSpeed = 30.f;

	/** With a hostile target chosen and auto-attack on, the class's first skill is used this often by itself. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0.2", Units = "s"))
	float AutoAttackSeconds = 2.f;

	/**
	 * The line of sight (the main chat's word, 22 Nov 2026): the player's own ranged skills and spells (a reach beyond
	 * SightFromRange: a shot, a bolt, a charge, a dash, a circle laid under a foe, a heal on a chosen friend) are refused
	 * at their start, "not in line of sight", while solid world stands between his eyes and the target's body: the
	 * ground, rock, walls, houses. A shot already in flight is not stopped; AI players and the party do not ask (the creatures:
	 * bCreaturesNeedSight).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting|Sight")
	bool bPlayerNeedsSight = true;

	/**
	 * The same line for the creatures (online-a-001, 8 Dec 2026: a Rimcutter Lookout on Kestrel Crag shot a hero who stood
	 * inside the walls of the Watch's top, through the tower's stone). A creature's strike from afar (its plain attack, or
	 * an aimed ability such as a spit or a shot, of a reach beyond SightFromRange) begins only at a target in its sight.
	 * One whose plain attack strikes from afar notices only a hero in its sight, and gives up a foe it has not seen for
	 * CreatureSightGiveUpSeconds, as at the water's edge. A bite, a sweep, a stamp or a ring does not ask, and one that comes
	 * up to bite does not give up for want of sight. A shot in flight is not stopped, as the player's is not.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting|Sight")
	bool bCreaturesNeedSight = true;

	/** A creature that strikes from afar and has not seen its foe for this long gives the fight up and goes home. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting|Sight", meta = (ClampMin = "0", Units = "s"))
	float CreatureSightGiveUpSeconds = 4.f;

	/** A skill of a longer reach than this asks for a clear line; a blade's blow at arm's length does not. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting|Sight", meta = (ClampMin = "0", Units = "cm"))
	float SightFromRange = 400.f;

	/**
	 * Thin and living things hide no one: a static mesh whose name holds one of these words (in any case) is seen
	 * through: trees, bushes, plants, grass, flowers, hedges, fences and rails, cloth and banners, posts and poles,
	 * lanterns and signs, running water, a horse in its stall. Creatures, people and unseen things are seen through too.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting|Sight")
	TArray<FString> SightPassWords = { TEXT("Tree_"), TEXT("Bush_"), TEXT("Plant_"), TEXT("Grass_"), TEXT("Sweetgrass"), TEXT("Flower"),
		TEXT("Hedge_"), TEXT("Cypress"), TEXT("Topiary"), TEXT("RoseVine"), TEXT("Moss"), TEXT("Reed"), TEXT("Fence"), TEXT("HitchingRail"),
		TEXT("PaddockGate"), TEXT("Cloth"), TEXT("Banner_"), TEXT("BannerPole"), TEXT("WallBanner"), TEXT("TerraceBanner"), TEXT("GateBanners"),
		TEXT("Bunting"), TEXT("WashLine"), TEXT("Post"), TEXT("Lantern"), TEXT("Sign"), TEXT("Scarecrow"), TEXT("Horse"), TEXT("Water_"),
		TEXT("FountainWater"), TEXT("FountainSpill") };

	/** Seconds from the start of an instant skill to the moment it lands, for a unit whose clip gives no hit time (a creature). */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "0", Units = "s"))
	float SwingSeconds = 0.25f;

	/** The plain dart a projectile is until the effects lane dresses it: its colour, length and thickness. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting")
	FLinearColor ProjectileColour = FLinearColor(1.f, 0.85f, 0.35f, 1.f);

	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "1", Units = "cm"))
	float ProjectileLength = 90.f;

	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "1", Units = "cm"))
	float ProjectileThickness = 12.f;

	/** A projectile counts as arrived this near its target's middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Fighting", meta = (ClampMin = "1", Units = "cm"))
	float ProjectileHitRadius = 45.f;

	// ---------------------------------------------------------------- targets

	/** Tab looks this far for hostile units. */
	UPROPERTY(EditAnywhere, Config, Category = "Targets", meta = (ClampMin = "0", Units = "cm"))
	float TabRange = 4000.f;

	/** ...within this angle of where the camera looks, to either side. */
	UPROPERTY(EditAnywhere, Config, Category = "Targets", meta = (ClampMin = "0", ClampMax = "180"))
	float TabHalfAngle = 60.f;

	/** A left click selects only if the button came up within this time and the pointer moved less than ClickPixels. */
	UPROPERTY(EditAnywhere, Config, Category = "Targets", meta = (ClampMin = "0", Units = "s"))
	float ClickSeconds = 0.3f;

	UPROPERTY(EditAnywhere, Config, Category = "Targets", meta = (ClampMin = "0"))
	float ClickPixels = 6.f;

	// ---------------------------------------------------------------- death

	/** Seconds the player lies dead before it stands again at the nearest safe place. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float PlayerReviveSeconds = 6.f;

	/** Share of its health a revived hero stands up with. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0.01", ClampMax = "1"))
	float ReviveHealthShare = 0.5f;

	/** The kinds of place of design/places.json a dead hero comes back at. */
	UPROPERTY(EditAnywhere, Config, Category = "Death")
	TArray<FName> SafePlaceKinds = { TEXT("inn"), TEXT("camp"), TEXT("square") };

	/** A creature's body lies this long before it is taken away. */
	UPROPERTY(EditAnywhere, Config, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float CorpseSeconds = 20.f;

	// ---------------------------------------------------------------- creatures

	/** Creatures have bodies within this distance of the player; beyond it a camp only keeps its counts and timers. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm"))
	float CreatureRadius = 14000.f;

	/** A creature with a body loses it this much beyond that distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1"))
	float CreatureRadiusSlack = 1.2f;

	/** Bodies made in one frame at most. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1"))
	int32 CreatureSpawnsPerFrame = 1;

	/**
	 * Within this distance of the player a missing body does not wait for its turn: the nearest are made first and several
	 * in one look. A hero who appears in the middle of a camp (a saved place, a revive, a test's jump) then meets its
	 * creatures at once; one who walks in sees no difference, the bodies were made 140 m out.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm"))
	float CreatureNearRadius = 5000.f;

	/** Bodies made in one look inside CreatureNearRadius, at most. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1"))
	int32 CreatureNearSpawns = 12;

	/** The kinds that go for a creature marked "attackable_by_creatures" (the Lost Lamb) that comes within their
	 *  sight, as they go for a hero. The design (Home Before Dark): Driftstones attack the lamb if she is led through them;
	 *  wolves come for her (wolf-001). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures")
	TArray<FName> PreyHunters = { TEXT("cr_driftstone"), TEXT("cr_greater_driftstone"), TEXT("cr_grey_wolf") };

	/** A kind that spares its prey (the design's "spares_prey": the Grey Wolf) never takes prey below this share of its
	 *  greatest health: the lamb shies and bleats, and lives. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0.01", ClampMax = "1"))
	float PreySliver = 0.1f;

	/** One of a pack (the design's group "pack") that begins a fight calls the rest of its camp within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm"))
	float PackCallDistance = 4000.f;

	/** One of a pack that does not bite circles the fight on its waiting ring at this pace, and turns the other way
	 *  after a while between these two (wolf-001: "one circling while one bites"). 0: it stands, as others do. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm/s"))
	float CircleSpeed = 130.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float CircleTurnMinSeconds = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float CircleTurnMaxSeconds = 7.f;

	/** A kind that howls (the design's "howls") does so only while the sun stands lower than this: dusk (2.5 degrees)
	 *  and last light, not the golden hour (9) or the day. The zone has no night of its own. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (Units = "deg"))
	float HowlSunBelow = 4.f;

	/** One of a pack at peace howls once in a while between these two, and the others of its camp answer a moment later. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1", Units = "s"))
	float HowlMinSeconds = 45.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "1", Units = "s"))
	float HowlMaxSeconds = 150.f;

	/** How long a howl holds the one that howls, if its body has no howl clip (with one: the clip's own length). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float HowlSeconds = 3.5f;

	/** A body with a clip of its own for looking round (the wolf's LookRound) plays it this share of the times it stops after a stroll. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", ClampMax = "1"))
	float LookRoundShare = 0.5f;

	/** A level below the creature's, a hero is noticed this share further away; a level above, this share nearer. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", ClampMax = "0.5"))
	float NoticePerLevel = 0.1f;

	/** A territorial creature attacks someone who stays inside its warn radius this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float CrowdedSeconds = 3.f;

	/** Seconds a creature stands between two strolls round its camp. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float IdleMinSeconds = 4.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "s"))
	float IdleMaxSeconds = 12.f;

	/** A creature strolls this far from where it lives at most (the camp's radius if that is smaller). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0", Units = "cm"))
	float StrollRadius = 800.f;

	/** On its way home past the leash a creature wins back this share of its health a second and cannot be hurt. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures", meta = (ClampMin = "0"))
	float LeashHealShare = 0.5f;

	// ---------------------------------------------------------------- what a body costs

	/** A creature's skeleton is posed only while it is rendered (its animation stands still out of view). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost")
	bool bPoseOnlyWhenSeen = true;

	/** ...and at a lower rate the smaller it is on the screen (the engine's update rate optimisation). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost")
	bool bLowerPoseRateWhenFar = true;

	/** A creature that stands with no hero within this distance has its movement switched off until it has somewhere to go or someone comes. 0: never. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "cm"))
	float StandStillRadius = 6000.f;

	/**
	 * Tiers. A creature that fights, chases,
	 * warns, runs, goes home or follows, or has a hero within this distance, thinks and moves every frame. One that a
	 * camera has drawn lately but no hero is near thinks and moves every SlowTickSeconds. Any other sleeps: no brain,
	 * no movement, no animation, until a hero comes this near, it is struck or it is drawn again (looked at four
	 * times a second by the creatures' subsystem). 0: no tiers, every creature awake.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "cm"))
	float AwakeRadius = 4000.f;

	/** A creature's body is not drawn beyond this distance from the camera (bodies are made within CreatureRadius). 0: always drawn. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "cm"))
	float CreatureDrawDistance = 12000.f;

	/** How often a seen creature with no hero near thinks and moves. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "s"))
	float SlowTickSeconds = 0.1f;

	/** Drawn within this many seconds counts as seen. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0.05", Units = "s"))
	float SeenSeconds = 0.5f;

	/**
	 * On a server, which draws nothing: a creature with no hero near counts as seen while a real player is within this
	 * distance (online piece OO): as far as it is drawn (CreatureDrawDistance), so that nobody sees one that stands like a
	 * statue. It only walks then (ABSCreature::TickWalksOnly). 0: it stands wherever no hero is near.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "cm"))
	float ServerSeenRadius = 12000.f;

	/** How often such a one takes its step and thinks of the next. The players' games carry it on between two steps. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0.05", Units = "s"))
	float ServerWalkSeconds = 0.25f;

	/**
	 * How long after a step's word should have come a player's game still carries such a one on. Then it stands until the next
	 * word: a word lost on the way may have said that it stops, and one lost twice comes a second later (200 ms of delay each
	 * way, 5 % loss: a boar walked 140 cm too far, 14 Dec 2026).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Cost", meta = (ClampMin = "0", Units = "s"))
	float WalkWordGrace = 0.15f;

	// ---------------------------------------------------------------- the Tusk Rush (the design's ab_tusk_rush)

	/** The ability these numbers are for. The design gives it a tell and 8 m; the rest was set on 17 Nov 2026. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush")
	FName RushAbility = TEXT("ab_tusk_rush");

	/** It rushes when its target is between these two distances: it opens the fight with it. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "cm"))
	float RushMinDistance = 400.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "cm"))
	float RushMaxDistance = 800.f;

	/** ...and again when this long has passed since the last one began. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "s"))
	float RushCooldown = 12.f;

	/** How far it goes, in a straight line it cannot leave. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "100", Units = "cm"))
	float RushLength = 800.f;

	/** Its run speed times this while it rushes. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "1"))
	float RushSpeedFactor = 1.5f;

	/** Its bite times this to whoever is in its line. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0"))
	float RushDamageFactor = 2.f;

	/** In its line: in front of it and no further than this from its body. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "cm"))
	float RushReach = 60.f;

	/** It stands this long after a rush. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "s"))
	float RushRecoverSeconds = 0.5f;

	/** These kinds rush twice in a row when their health is under RushTwiceHealthShare (the design's Grandmother Tusk). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush")
	TArray<FName> RushTwiceCreatures = { TEXT("cr_grandmother_tusk") };

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", ClampMax = "1"))
	float RushTwiceHealthShare = 0.5f;

	/** Between the two it stands this long, so that a hero who stood can step away. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "s"))
	float RushTwiceBreathSeconds = 2.f;

	/** A rush ends with its tusks this far short of a hero who still stands in its line. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Tusk Rush", meta = (ClampMin = "0", Units = "cm"))
	float RushStopGap = 20.f;

	// ---------------------------------------------------------------- the other abilities, and how many fight one hero

	/**
	 * The design's abilities in numbers (the Tusk Rush keeps its own above). The design gives no damage for an ability:
	 * each is its creature's bite times a factor. In a row: reach, factor, cooldown, nearest and furthest target, not
	 * before the fight is this old, the clip, the clip's time of the blow, and for a rush its speed factor.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities")
	TArray<FBSCreatureAbilityRow> CreatureAbilities = {
		FBSCreatureAbilityRow(TEXT("ab_tail_sweep"), EBSAbilityKind::Sweep, 300.f, 1.5f, 10.f, 0.f, 150.f, 3.f, TEXT("tail sweep")),
		FBSCreatureAbilityRow(TEXT("ab_ember_spit"), EBSAbilityKind::Spit, 1500.f, 1.5f, 8.f, 500.f, 1500.f, 0.f, TEXT("spit"), TEXT("fire_s")),
		FBSCreatureAbilityRow(TEXT("ab_lunge"), EBSAbilityKind::Rush, 600.f, 2.f, 10.f, 250.f, 600.f, 0.f, TEXT("lunge"), TEXT("hit_s"), 2.2f),
		FBSCreatureAbilityRow(TEXT("ab_stone_stamp"), EBSAbilityKind::Ring, 400.f, 1.5f, 9.f, 0.f, 200.f, 3.f, TEXT("stamp")),
		FBSCreatureAbilityRow(TEXT("ab_shoulder_flare"), EBSAbilityKind::Ring, 800.f, 3.f, 22.f, 0.f, 600.f, 8.f, TEXT("flare")),
		FBSCreatureAbilityRow(TEXT("ab_shard_toss"), EBSAbilityKind::Spit, 1200.f, 1.5f, 8.f, 0.f, 1200.f, 2.f, TEXT("toss"), TEXT("fire_s")),
		// The Rimcutters (21 Nov 2026). A person's clips have no go_s: the swing or the shot is begun late in the tell, so that it lands with the blow.
		// The pick: an arc of 100 degrees in front, 2 m from its middle; a step back takes a hero out of it.
		FBSCreatureAbilityRow(TEXT("ab_pick_swing"), EBSAbilityKind::Swing, 200.f, 2.f, 8.f, 0.f, 150.f, 3.f, TEXT("pick swing")).WithArc(100.f).WithLateClip(0.1f, 0.6f),
		// The lookout's bolt: 18 m/s from the shoulder, to where its target stands when the tell ends; not at one nearer than 3.5 m.
		FBSCreatureAbilityRow(TEXT("ab_lookouts_shot"), EBSAbilityKind::Spit, 2000.f, 2.f, 7.f, 350.f, 1500.f, 0.f, TEXT("aimed shot"), TEXT("hit_s")).WithLateClip(0.1f, 0.5f).WithFlight(1800.f, 0.55f),
		// The sledge: the half circle in front of her, 4 m from her middle; behind her or further off is out of it.
		FBSCreatureAbilityRow(TEXT("ab_sledge_swing"), EBSAbilityKind::Swing, 400.f, 2.f, 10.f, 0.f, 250.f, 4.f, TEXT("sledge swing")).WithArc(180.f).WithLateClip(0.15f, 0.8f),
		// The call: once, under half her health; up to two of her crew within 25 m come, and one of them strikes beside her.
		FBSCreatureAbilityRow(TEXT("ab_call_the_crew"), EBSAbilityKind::Call, 2500.f, 0.f, 15.f, 0.f, 3000.f, 0.f, TEXT("call")).WithCall(0.5f, 2, 1, { FName(TEXT("cr_rimcutter_chiseler")), FName(TEXT("cr_rimcutter_lookout")) }),
		// The demon (demon-001). His stomp: every hero within 6 m of his middle (a hero's edge), at a hero nearer than
		// 5.25 m, every 12 s from 5 s into the fight; he stands in the rest of his clip for 2 s (3 s of the clip as the designer
		// made it: the game plays it 1.5 times faster, mount_clips.json "rate"; 7 Dec 2026). (6 m and 5.25 m were
		// 4 m and 3.5 m before the demon grew by half, 8 Dec 2026; the ring drawn on the ground grew by the same, Tools/VFX/fx_demon.py STAMP.)
		FBSCreatureAbilityRow(TEXT("ab_demon_stomp"), EBSAbilityKind::Ring, 600.f, 2.f, 12.f, 0.f, 525.f, 5.f, TEXT("stomp")).WithRecover(2.f),
		// His fireball: from his left palm (the FireballHand bone) at 16 m/s, in a straight line through where his target
		// stood when the throw began; it bursts on the first hero in its path and misses one who stepped aside. At a hero
		// 4.5 to 24 m away, every 8 s from 2 s into the fight. (4.5 m as before he grew, 8 Dec 2026. For half a day it was 6.75 m, half as long again as he grew, and a
		// Mage who stands off him met no fireball. His sword reaches 4.95 m, so from 4.5 to 4.95 m both can come; his
		// stomp, first in his list, comes first when it is ready and the hero is within 5.25 m. The ball itself, its
		// burst and what it hits keep their size: 24 m is the arena's.)
		FBSCreatureAbilityRow(TEXT("ab_demon_fireball"), EBSAbilityKind::Spit, 2400.f, 1.6f, 8.f, 450.f, 2400.f, 2.f, TEXT("fireball"), TEXT("fire_s")).WithFlight(1600.f, 0.5f).WithSocket(TEXT("FireballHand")).WithRecover(2.6f) };

	// ---------------------------------------------------------------- one that strikes from afar keeps off (the lookout)

	/** A kind whose attack reaches further than MeleeRangeMax backs away from a target nearer than this, between its shots. 0: it stands. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", Units = "cm"))
	float RangedKeepOff = 500.f;

	/** ...at this share of its run (a hero who runs at it catches it), */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", ClampMax = "1"))
	float RangedBackSpeedShare = 0.5f;

	/** ...no further from where it lives than this (a kind's own back_room_cm in creatures.json goes first), and never onto ground that lies more than RangedBackDrop below its feet (a ledge's edge). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", Units = "cm"))
	float RangedBackRoom = 700.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", Units = "cm"))
	float RangedBackDrop = 120.f;

	/** It stands this long for each shot before it steps back again. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", Units = "s"))
	float RangedShotStandSeconds = 0.9f;

	/** One that is cornered (its target nearer than this) stands and shoots: it does not run from a sword it cannot outrun. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Ranged", meta = (ClampMin = "0", Units = "cm"))
	float RangedCornered = 160.f;

	// (No line shows a kind's aim since ground-001, 3 Dec 2026. The setting and the creature's line went with it; an aimed shot is told by the ring under its target and the glint at the
	// weapon: Tools/VFX/fx_creatures.py, Lookout's Shot.)

	/** The design's fairness ("one_melee_attacker"): at most this many creatures engage one hero at once; the others wait their turn. 0: no limit. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0"))
	int32 MaxEngagers = 2;

	/**
	 * ...and of those that engage him only this many are at him and bite. The others keep the waiting distance and do
	 * from there what can be done from there: a spit, a rush, a lunge. 0: all that engage bite.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0"))
	int32 MaxMeleeAttackers = 1;

	/**
	 * Whom a creature fights when several heroes are at it: whoever it noticed or whoever struck it first, until
	 * another has done this many times the harm to it that its foe has done...
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Whom it fights", meta = (ClampMin = "1.0"))
	float FoeSwitchFactor = 1.3f;

	/** ...and this many points more (a first scratch does not turn it from one who has not struck it yet). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Whom it fights", meta = (ClampMin = "0"))
	float FoeSwitchMargin = 10.f;

	/** A hero who guards (the knight's Stand Fast) draws every creature that fights one of his party within this distance of him. 0: a guard draws nothing. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Whom it fights", meta = (ClampMin = "0", Units = "cm"))
	float GuardDrawRadius = 1200.f;

	/** ...this far from him, facing him (the design: "a third waits at 6 m until one falls"). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float EngageWaitDistance = 600.f;

	/** One of a pair that begins a fight calls its mate if the mate is within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float PairCallDistance = 1500.f;

	/** The two of a pair live this far from each other, and stroll no further than PairStrollRadius from where they live. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float PairGap = 350.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float PairStrollRadius = 300.f;

	/**
	 * Where a camp has room, those that attack on sight live this many times their aggro radius apart (pairs: from
	 * pair to pair), so that a hero can fight one pull and rest before the next. 0: only a few steps apart, as before.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0"))
	float HomeSpacingFactor = 2.2f;

	/** A place to live is not taken where the ground is steeper than this, or lies further above or below the camp's middle than HomeHeightShare of the camp's radius and HomeHeightSlack. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float HomeMaxSlope = 35.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0"))
	float HomeHeightShare = 0.4f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float HomeHeightSlack = 500.f;

	/** Water this deep is not a creature's: it does not live there, stroll there, follow there or fight one who swims. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "cm"))
	float CreatureDeepWater = 100.f;

	/** Held at a water's edge with its target out of reach for this long, it gives the fight up and goes home. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities", meta = (ClampMin = "0", Units = "s"))
	float WaterGiveUpSeconds = 4.f;

	/** Passive kinds that do not lift their heads at a rider (the design's Wild Rift Strider "ignores riders"). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Abilities")
	TArray<FName> IgnoresRiders = { TEXT("cr_wild_rift_strider") };

	// ---------------------------------------------------------------- bodies never share a place

	/** A mesh's box is wider than what fills it: a measured body is its box times this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0.3", ClampMax = "1.2"))
	float BodyMeasureShare = 0.9f;

	/** A creature whose attack reaches no further than this bites: it comes right up to its target. One that reaches further stands off.
	 *  (500: it was 400 until the demon, half as big again, got a sword's reach of 4.95 m, 8 Dec 2026. No kind's reach lies
	 *  between 400 and 1200, so nobody else changed sides.) */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float MeleeRangeMax = 500.f;

	/** One that bites stops with its nose this far from its target's body. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float MeleeStandGap = 40.f;

	/** ...and goes after a target that has stepped away only when the gap is this much wider (never beyond its attack's reach). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float MeleeFollowSlack = 60.f;

	/** Those that bite the same target take places round it: one on its way looks for the others within this distance of its target's ring and aims beside them, not into them. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float FoeSpotRadius = 500.f;

	/** Kept from its place by the others round its target, yet within its attack's reach: it fights from where it stands this long, then tries for its place again. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "s"))
	float MeleeHeldShortSeconds = 3.f;

	/** Bodies nearer to each other than this are pushed apart (a creature gives way; a hero and an AI player are never pushed). 0: no pushing. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float ApartMargin = 10.f;

	/** A creature does not walk on into a body nearer than this: what it wanted of its legs towards that body is taken away (all of it at the margin), and it slides along it. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float ApartSlideGap = 30.f;

	/** How gently: cm/s of giving way for each cm inside the margin... */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0"))
	float ApartRate = 10.f;

	/** ...and never faster than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm/s"))
	float ApartMaxSpeed = 400.f;

	/** A hero or an AI player who walks into a creature: it gives way as fast as he comes, up to this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm/s"))
	float ApartGiveWaySpeed = 700.f;

	/** ...and begins this long before he would reach it (his pace times this is added to the margin). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "s"))
	float ApartGiveWayAhead = 0.06f;

	/** ...and gets going this quickly when it does. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "100"))
	float ApartAcceleration = 8000.f;

	/** A creature looks for the bodies round it this often, this far beyond its own body. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0.05", Units = "s"))
	float ApartLookSeconds = 0.25f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float ApartLookRadius = 200.f;

	/** Bodies whose feet are further apart in height than this share no ground (one stands on a ledge above the other). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float ApartHeight = 150.f;

	/** A creature's body falls no nearer than this to the body of a living hero (the player's, an AI player's): one
	 *  that dies with a hero in it or against it slides straight back from him. 0: the dead lie where they died. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float DeadClearGap = 30.f;

	/** ...never further than this... */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float DeadClearMost = 200.f;

	/** ...and in this time, as its death clip begins. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0.01", Units = "s"))
	float DeadClearSeconds = 0.25f;

	/** A body that died on a slope lies along it: its mesh turns to the ground under it (front, back and both sides)
	 *  about the ground under its middle, by this much of the slope at most (0: it lies level, as its death clip
	 *  lays it, and its downhill end hangs in the air)... */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", ClampMax = "60", Units = "deg"))
	float DeadTiltMostDeg = 40.f;

	/** ...in this time from its death, while the death clip lays it down. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0.01", Units = "s"))
	float DeadTiltSeconds = 0.4f;

	/** A test's watch (BSCombatApartWatch) counts the time two bodies overlap deeper than this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Bodies", meta = (ClampMin = "0", Units = "cm"))
	float ApartCountDepth = 10.f;

	// ---------------------------------------------------------------- a creature that follows a unit (FollowUnit)

	/** This far beyond where it wants to be it has fallen behind: from there it goes as fast as it can. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "1", Units = "cm"))
	float FollowBehind = 400.f;

	/** Fallen behind, it goes at its leader's pace times this, so that it comes up with him again. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "1"))
	float FollowCatchUp = 1.2f;

	/** ...but never faster than its own run times this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "1"))
	float FollowTopFactor = 1.5f;

	/** Lost (its leader further ahead than it will go), it comes again when he is back within that distance times this. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0.1", ClampMax = "1"))
	float FollowFoundShare = 0.9f;

	// ---------------------------------------------------------------- creatures that follow

	/** A kind that follows another (the Furrowling) looks for the nearest of that kind within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FollowKindRadius = 6000.f;

	/** ...and trots after it when it is further off than this, to a spot within FollowKindNear of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FollowKindFar = 600.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FollowKindNear = 300.f;

	/** When the one it follows begins to fight it runs this far from the fight, and comes back when the fight is over. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FollowScatterDistance = 1500.f;

	/** A flock (the Glade Sheep) walks away from a rider nearer than this... */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FlockShuffleRadius = 900.f;

	/** ...this far, at its walk. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Following", meta = (ClampMin = "0", Units = "cm"))
	float FlockShuffleDistance = 600.f;

	// ---------------------------------------------------------------- creatures that do not fight

	/** A passive creature lifts its head and watches a rider nearer than this (the kind's own watch_radius_cm goes first). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "cm"))
	float WatchRadius = 2000.f;

	/** ...and someone on foot at this share of it. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", ClampMax = "1"))
	float WatchOnFootShare = 0.4f;

	/** Struck, a creature with no attack runs to the far side of its camp: this share of the camp's radius past its centre. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", ClampMax = "1"))
	float FleeShare = 0.8f;

	/** ...and never less than this far from what struck it (a camp may be small). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "cm"))
	float FleeMinDistance = 2500.f;

	/** After a run it stands with its head up this long before it grazes again. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "s"))
	float WarySeconds = 6.f;

	/** A timid creature lifts its head at anyone within its flee radius times this (the stag: 15 m and 25 m). */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "1"))
	float TimidWatchFactor = 1.67f;

	/** ...and when they come within its flee radius it runs until it is this far from them, stops and looks back. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "cm"))
	float TimidStopDistance = 4000.f;

	/** A herd gallops a loop inside its camp this often: a time between the two, picked anew after every run. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "5", Units = "s"))
	float HerdRunMinSeconds = 120.f;

	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "5", Units = "s"))
	float HerdRunMaxSeconds = 240.f;

	/** The loop's radius as a share of the camp's. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0.1", ClampMax = "1"))
	float HerdLoopShare = 0.6f;

	/** On a run each of the herd keeps its place beside the others, but no further than this from the herd's middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "cm"))
	float HerdSpread = 700.f;

	/** ...and no nearer than this to the next one. */
	UPROPERTY(EditAnywhere, Config, Category = "Creatures|Passive", meta = (ClampMin = "0", Units = "cm"))
	float HerdGap = 280.f;

	// ---------------------------------------------------------------- mixed aiming (design/skill_trees.md, task skills-001)

	/** The soft target: an enemy within this many degrees of the hero's facing, the one nearest the facing. */
	UPROPERTY(EditAnywhere, Config, Category = "Aiming", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float SoftTargetHalfAngle = 35.f;

	/** Of two enemies within this many degrees of each other, the soft target is the nearer. */
	UPROPERTY(EditAnywhere, Config, Category = "Aiming", meta = (ClampMin = "0", Units = "deg"))
	float SoftTargetTieDegrees = 5.f;

	/** The enemy under the pointer counts for a skill for one foe within this many degrees of the facing; a fan or a line turns to its foe within it. */
	UPROPERTY(EditAnywhere, Config, Category = "Aiming", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float AimHelpHalfAngle = 75.f;

	/** A free swing (a blow with no target) lands on the nearest enemy in an arc this wide in all. */
	UPROPERTY(EditAnywhere, Config, Category = "Aiming", meta = (ClampMin = "0", ClampMax = "360", Units = "deg"))
	float FreeSwingArcDegrees = 90.f;

	/** "Ahead": a circle on the ground with nowhere else to fall, and a dash with nobody to cut, go this far along the facing. */
	UPROPERTY(EditAnywhere, Config, Category = "Aiming", meta = (ClampMin = "0", Units = "cm"))
	float AheadDistance = 800.f;

	// ---------------------------------------------------------------- debug

	/** Names, health and state over every unit and a ring under the target. Off by default; the console switch is BSCombatDebug 1. */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bDebugDraw = false;
};

/**
 * What the player chose for combat, kept per machine in GameUserSettings.ini (task skills-001). Classic aiming, with a
 * target, is the default for now; mixed aiming is the design's proposal (design/skill_trees.md, "Mixed
 * combat"). The console switch is BSCombatAim classic|mixed; the settings window's row is lane server's to add.
 */
UCLASS(Config = GameUserSettings)
class BROKENSKY_API UBSCombatUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UBSCombatUserSettings* Get() { return GetMutableDefault<UBSCombatUserSettings>(); }

	/** True: a skill used with no target chosen finds its own aim (mixed). False: the game as it was (classic). */
	UPROPERTY(Config)
	bool bMixedAim = false;
};
