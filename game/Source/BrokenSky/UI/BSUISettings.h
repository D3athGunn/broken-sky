#pragma once

#include "CoreMinimal.h"
#include "BSText.h"
#include "Engine/DeveloperSettings.h"
#include "BSUISettings.generated.h"

/**
 * One layer of a race's backdrop behind the stage (hero-screen-001, hero-screen-002): the race's picture is cut into
 * layers by depth, each pixel in exactly one of them (Tools/Stage/backdrops2.py). All are drawn on one plane, as one
 * still picture; when the mouse moves, each slides a few pixels against the pointer, the near ones more than the far.
 */
USTRUCT(BlueprintType)
struct FBSStageLayer
{
	GENERATED_BODY()

	/** The picture: a texture with its cut in alpha (the farthest layer is whole). */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	FSoftObjectPath Texture;

	/** How far it slides against the pointer, as a share of UBSUISettings::StageParallax (0: still; 1: the most). */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	float Parallax = 1.f;
};

/** A race's backdrop behind the stage and the stage's light for it (hero-screen-001). */
USTRUCT(BlueprintType)
struct FBSStageBackdrop
{
	GENERATED_BODY()

	/** The race (human, light_elf, ...); a row with none is for any race without its own. */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	FName Race;

	/** Width over height of the race's pictures. */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	float Aspect = 1.78f;

	/** Farthest first: the whole picture, then up to two cut layers in front of it (the material draws three). */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	TArray<FBSStageLayer> Layers;

	/** The key light's colour (from the front) and the rim lights' (from behind, the edge of his outline). */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	FLinearColor Key = FLinearColor(1.f, 0.9f, 0.78f);
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	FLinearColor Rim = FLinearColor(0.75f, 0.85f, 1.f);

	/** Exposure added for this race (EV), over StageExposure. */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	float Exposure = 0.f;
};

/**
 * An armour set the stage shows on the new hero's page (hero-screen-001): its four pieces and, for each class, the
 * weapons in his hands. Shown only: the hero enters the world in his class's start armour.
 */
USTRUCT(BlueprintType)
struct FBSStageShowcase
{
	GENERATED_BODY()

	/** The set's key in design/armour_sets.json (Uni4): its name on the page. */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	FName Set;

	/** Its worn pieces (each an item with a +WornLooks= row). */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	TArray<FName> Items;

	/** "class|main hand|off hand" (the off hand may be empty): what each class holds with it. */
	UPROPERTY(EditAnywhere, Config, Category = "Stage")
	TArray<FString> Arms;
};

/**
 * The interface's wiring and tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSUISettings].
 * The look itself (colours, type, layout, pieces) is not here: it is the kit's, read from
 * Content/BrokenSky/Data/ui_tokens.json, ui_layout.json and ui_kit.json (Tools/UI/sync_kit.py writes them).
 * Distances are centimetres, times seconds, sizes design pixels of the 1920 x 1080 sheet.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: interface"))
class BROKENSKY_API UBSUISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSUISettings* Get() { return GetDefault<UBSUISettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** False: no interface at all, on any level. */
	UPROPERTY(EditAnywhere, Config, Category = "Interface")
	bool bEnabled = true;

	/** Levels (short names, L_Title) that show no HUD. */
	UPROPERTY(EditAnywhere, Config, Category = "Interface")
	TArray<FString> MapsWithoutHud;

	// ------------------------------------------------------------------ scale

	/** The sheet's size: every offset and size of the layout is in these pixels. */
	UPROPERTY(EditAnywhere, Config, Category = "Scale")
	FVector2D ReferenceSize = FVector2D(1920.0, 1080.0);

	/** s = clamp(min(width / 1920, height / 1080), MinScale, MaxScale) times the player's interface scale. */
	UPROPERTY(EditAnywhere, Config, Category = "Scale", meta = (ClampMin = "0.1"))
	float MinScale = 0.8f;

	UPROPERTY(EditAnywhere, Config, Category = "Scale", meta = (ClampMin = "0.1"))
	float MaxScale = 2.5f;

	/**
	 * The interface is drawn this much larger than the sheet by default, wherever the picture has the room
	 * (MinSheetSize): at 1920 x 1080 the sheet's own size reads small from a chair's distance. 1 is the sheet
	 * as drawn. At 1280 x 720 there is no room and the scale stays 0.8; the player's own scale multiplies this.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Scale", meta = (ClampMin = "0.5", ClampMax = "2"))
	float DefaultScaleBoost = 1.15f;

	/**
	 * The smallest sheet the layout fits, in design pixels (the kit: 1600 x 900, which is 1280 x 720 at 0.8).
	 * The scale never goes above what leaves this much room, so a large interface scale on a small picture
	 * cannot push groups into each other; it can always make the interface smaller.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Scale")
	FVector2D MinSheetSize = FVector2D(1600.0, 900.0);

	/** The limits of the player's own interface scale (UBSUIUserSettings::InterfaceScale). */
	UPROPERTY(EditAnywhere, Config, Category = "Scale", meta = (ClampMin = "0.1"))
	float MinInterfaceScale = 0.8f;

	UPROPERTY(EditAnywhere, Config, Category = "Scale", meta = (ClampMin = "0.1"))
	float MaxInterfaceScale = 1.3f;

	// ------------------------------------------------------------------ the kit

	/**
	 * The kit's folder (the one with png/ and index.json) for a game that runs from the editor's binaries before
	 * the pieces were imported as assets. Empty looks beside the game repository: <project>/../assets/ui/kit.
	 * A packaged build never reads it: it has the assets.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Kit")
	FString KitSourceDir;

	/** Draw every piece as a plain tinted box and all text in the engine's font, as if nothing of the kit were there (a test). */
	UPROPERTY(EditAnywhere, Config, Category = "Kit")
	bool bPretendKitMissing = false;

	// ------------------------------------------------------------------ the player's hero

	/**
	 * Who the player's hero is while no character screen has said so: written to a hero whose identity has no
	 * name when play begins. Names from the run's list; ids from the design data.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FString DefaultHeroName = TEXT("Saelis");

	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FName DefaultHeroRace = TEXT("light_elf");

	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	FName DefaultHeroClass = TEXT("cl_knight");

	UPROPERTY(EditAnywhere, Config, Category = "Hero", meta = (ClampMin = "1"))
	int32 DefaultHeroLevel = 1;

	/**
	 * The second bar of a unit frame. The design's first build has cooldowns only and no resource: False hides
	 * the bar and moves nothing. True draws it full until combat says otherwise.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	bool bShowResourceBar = true;

	/** The resource bar's colour token by class id (focus, mana, fury); a class not named here takes focus. */
	UPROPERTY(EditAnywhere, Config, Category = "Hero")
	TMap<FName, FName> ResourceTokenByClass;

	// ------------------------------------------------------------------ combat

	/** The action bar's icon for a skill, by the skill's id in the design; the kit's icons are stand-ins with working names. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat")
	TMap<FName, FName> SkillIcons;

	/** The icon of a skill that has none above. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat")
	FName DefaultSkillIcon = TEXT("icon_skill_attack");

	/** The piece in the target frame's portrait for a creature, until creatures have portraits. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat")
	FName CreaturePortrait = TEXT("icon_skill_attack");

	/** The piece in a portrait's ring for a unit whose own portrait the kit has no picture of (a townsperson, a quest's
	 *  object made the target, a race with no portrait): never an empty ring. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat")
	FName PortraitFallback = TEXT("icon_ui_character");

	/** A dead creature keeps its grey name plate this long (the target keeps it while it is the target). */
	UPROPERTY(EditAnywhere, Config, Category = "Combat", meta = (ClampMin = "0", Units = "s"))
	float DeadPlateSeconds = 8.f;

	/** A fallen body's name plate stands this far over its highest bone, so that it lies with the body (bag-001); the
	 *  sight test looks NameplateSightDrop under the plate, which must stay over the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat", meta = (ClampMin = "0", Units = "cm"))
	float FallenPlateOverBones = 45.f;

	/** Damage and healing between the player and others are written on the chat's Combat tab. */
	UPROPERTY(EditAnywhere, Config, Category = "Combat")
	bool bCombatLog = true;

	// ------------------------------------------------------------------ windows, the bag, tooltips

	/** A tooltip comes up this long after the pointer came to rest on something. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0", Units = "s"))
	float TooltipDelay = 0.35f;

	/** The bag's slots: the kit's bag is five by four. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "1"))
	int32 BagSlots = 20;

	/** How many of a thing that stacks (loot, food, supplies, potions) fit one slot; the design does not say. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "1"))
	int32 BagStack = 20;

	/** The icon of an item by its kind in the design, until items have icons of their own. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TMap<FName, FName> ItemIconByKind;

	/** The icon of one item, by its id; wins over its kind's. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TMap<FName, FName> ItemIcons;

	/** The icon of a creature's news in a toast (a follower with the hero again), by the creature's id in the design.
	 *  A creature not named here has none: its toast shows no icon and says so in the log. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TMap<FName, FName> CreatureIcons;

	/** A loot toast stays this long; several in a row follow each other. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0.2", Units = "s"))
	float LootToastSeconds = 2.2f;

	/**
	 * Things received this soon after a loot toast came up join it as rows of their own (polish-002, the judge's look at
	 * the hunter's quest: one kill gave a pelt and meat, and the toast showed only the meat). Up to LootToastRows rows;
	 * what comes later, or past the last row, follows as a toast of its own.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0", Units = "s"))
	float LootToastJoinSeconds = 0.6f;
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "1", ClampMax = "4"))
	int32 LootToastRows = 3;
	/** Each row a loot toast gains keeps it this much longer on the screen, and before the next toast may replace it. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0", Units = "s"))
	float LootToastRowSeconds = 0.6f;

	/**
	 * A refusal said again and again (a key held or pressed on a skill that is not ready) keeps the red line up only this
	 * long from its first showing; then it fades and stays away while the same refusal keeps coming, until it pauses for
	 * the line's own two seconds (polish-002: "error lines stay on the screen").
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "2", Units = "s"))
	float ErrorLineMostSeconds = 4.f;

	/** The target frame's name: a long one takes a smaller size, a pixel at a time, down to this (polish-002). */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "8"))
	float TargetNameMinPx = 13.f;

	/** A tooltip keeps this much room from the picture's edges, in design pixels (polish-002: one at the foot left almost none). */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0"))
	float TooltipEdgeMargin = 18.f;

	/**
	 * At a trader, the right button held this long on a stack in the bag sells the whole stack (a ring fills on the
	 * slot meanwhile); let go sooner, it sells one piece.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "0.1", Units = "s"))
	float SellHoldSeconds = 0.5f;

	/** A press on the action bar or on the skills window becomes a drag once the pointer has moved this many design pixels; less is a click. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows", meta = (ClampMin = "1"))
	float BarDragPixels = 6.f;

	/**
	 * Interface sounds that are asked for but stay silent: the takes the sound lane calls weak. Take a name out
	 * of the list when a better take is in.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TArray<FName> QuietSounds;

	/** The game opens on its title when a person starts it (never in an unattended run or the editor's play; see BSUITitle.cpp). */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	bool bTitleScreen = true;

	/** The small line at the title's foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FString TitleLine = BSLOC("World of Oldcraft: The Broken Sky");

	/** Where a new hero steps into the world: a place of the design. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FName StartPlace = TEXT("pl_valley_gate");

	/**
	 * Open ground for the new hero is looked for this far from the place's middle (cm; X east, Y south). The Valley
	 * Gate's middle is under its arch, and a hero put on the nearest open ground east of it had the arch's post
	 * across a fifth of his first picture (the camera stood between the posts, 22 Nov 2026): six metres in, the arch
	 * is behind the camera and Hegga is still in the picture and in reach.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector2D StartOffset = FVector2D(600.0, -110.0);

	/** The new hero's page: the hero being made faces the camera, and the camera stands at this share of its usual
	 *  distance (0.68 makes a body of 185 cm about half the picture's height). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0.2", ClampMax = "1"))
	float NewHeroCameraScale = 0.68f;

	/** The new hero's page: the camera's pivot is this much higher than usual (negative: lower, so that the feet stand
	 *  over the name and the button). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float NewHeroCameraRise = -72.f;

	/** The new hero's page: the camera's tilt (the game's own looks down on a hero's back from higher up; a face
	 *  wants a flatter look). It goes back to what it was when the page is left. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "-60", ClampMax = "30", Units = "deg"))
	float NewHeroCameraPitch = -8.f;

	/** The new hero's page: the camera's field of view; 0 keeps the game's own. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0", ClampMax = "120", Units = "deg"))
	float NewHeroFieldOfView = 0.f;

	/** The new hero's page: a body nearer than this to the line from the camera to the hero, or anywhere in the
	 *  picture and nearer to the camera than he is, is not drawn while the page is up. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0", Units = "cm"))
	float NewHeroClearWidth = 160.f;

	/** The title's view (build 3.1): a camera of its own on the Long Look's rim (the photo set's menu picture, w21), so
	 *  high over the ground there, turned to Highcrown's foot and then by the offsets (Highcrown right of the login). */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector2D TitleViewAt = FVector2D(-90600.0, -45700.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float TitleViewRise = 300.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector TitleViewLook = FVector(100000.0, -41000.0, 20500.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float TitleViewYawOffset = -10.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float TitleViewPitchOffset = 1.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "20", ClampMax = "120", Units = "deg"))
	float TitleViewFieldOfView = 55.f;
	/** The login's drift: so many degrees of yaw either way, so many cm forward and back, one loop in so many seconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float TitleDriftYaw = 3.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float TitleDriftDolly = 350.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "5", Units = "s"))
	float TitleDriftSeconds = 48.f;
	/** The golden hour while the title stands (the photo camera's sun, BSPhotoSun): off leaves the level's own sun. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	bool bTitleGoldenSun = true;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float TitleSunElevation = 8.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float TitleSunTravelYaw = -22.5f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FColor TitleSunColour = FColor(255, 204, 150);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float TitleSunLux = 9.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float TitleSunExposure = 0.5f;
	/** The login's account name before anything is typed. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FString TitleAccountDefault = TEXT("Player");

	/** The stage of the hero list and the new hero: where a copy of the hero's body stands (the Long Look's rim, the
	 *  tour's spot), and the camera: from this way (yaw from him), so far, so high over his ground, aimed at so high on
	 *  him, so wide. Highcrown and the fall stand behind him at his right. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector2D StageAt = FVector2D(-89300.0, -45300.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float StageCameraYaw = 176.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageCameraDistance = 700.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageCameraRise = 55.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageCameraAim = 80.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "15", ClampMax = "120", Units = "deg"))
	float StageFieldOfView = 45.f;
	/** On the new hero's page he turns so many degrees a second (a drag turns him by hand); on the hero list he
	 *  stands turned so far from facing the camera. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float StageTurnSpeed = 14.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float StageListYaw = 35.f;

	/** A new look on the stage waits at most this long for its textures, while the old copy stays (polish-002). They
	 *  came in after 0.36 to 1.15 s with three editors open, and once two looks still lacked some at
	 *  1.2 s (whole by 1.6 s in the picture): 2 s leaves room for a busy machine. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0", Units = "s"))
	float StageNewLookMostSeconds = 2.f;
	/** The stage's ground is looked for from this height down (under the square's bunting and roofs); 0 from the sky. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageGroundFrom = 0.f;
	/** The set dressed round him on the title's pages only (made when the stage is, destroyed when it goes; nothing of the
	 *  world changes): "mesh path|cm towards the camera|cm to its right|yaw from the camera's way|scale", one a line. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	TArray<FString> StageSet;
	/** A dais under him, drawn only when the asset exists (he stands on its top). */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FString StageDaisPath;
	/** hero-screen-002: the dais's top stands this high over the stage's ground, however far down its foot reaches (its
	 *  foot runs on past the frame's foot); 0: its foot on the ground, as tall as it is. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageDaisStand = 0.f;

	/**
	 * hero-screen-001: the stage stands this high (world z, cm) over StageAt, in the open air, and not on the ground:
	 * nothing of the zone stands near it, and the race's backdrop is all that shows behind him. 0: on the ground as before.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageFloat = 0.f;
	/** The races' backdrops (hero-screen-001); none: the zone behind him as before. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	TArray<FBSStageBackdrop> StageBackdrops;
	/**
	 * hero-screen-002: the material every backdrop is drawn with: unlit, see-through at full opacity (so no fog reaches
	 * it), the layers laid over each other as painted, then through a table that undoes the stage lens's tone curve and
	 * its exposure, so that the picture shows on screen in its own colours (Tools/Stage/backdrops2.py lut). Nothing in it
	 * moves with time.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FSoftObjectPath StageBackdropMaterial;
	/** The flat mesh the backdrop is drawn on, and the ways (in its own space) its texture's U and V run. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FSoftObjectPath StagePlaneMesh = FSoftObjectPath(TEXT("/Engine/BasicShapes/Plane.Plane"));
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StagePlaneU = FVector(1.0, 0.0, 0.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StagePlaneV = FVector(0.0, 1.0, 0.0);
	/** How far behind the camera the backdrop's plane stands (the hero stands at StageCameraDistance). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "cm"))
	float StageBackdropDistance = 10000.f;
	/** The backdrop's brightness on screen (1: as painted; 0: black, for the check that it lights nothing). */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageBackdropBrightness = 1.f;
	/** The backdrop covers the frame and this many degrees more at each edge (the parallax's room). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (Units = "deg"))
	float StageBackdropMargin = 3.f;
	/**
	 * The mouse parallax (hero-screen-002): with the pointer at the frame's edge, the nearest layer stands this many
	 * pixels (of a frame 1080 high) the other way from the centre; each layer by its own share (FBSStageLayer::Parallax).
	 * It follows the pointer only when the mouse moves, eased over about StageParallaxSeconds; nothing else moves it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0"))
	float StageParallax = 6.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0.01", Units = "s"))
	float StageParallaxSeconds = 0.3f;
	/**
	 * The stage's own light (hero-screen-001), independent of the zone's sun: the hero and the dais are lit by these, on
	 * their own lighting channel, and by no light of the zone. Each light: where it stands from his feet (cm towards the
	 * camera, to the camera's right, up), its strength (candelas) and its cone (degrees; 0: a point light). The key alone
	 * casts a shadow.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StageKeyAt = FVector(300.0, -220.0, 330.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageKeyCandelas = 60.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageKeyCone = 40.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StageRimAt = FVector(-260.0, 200.0, 300.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageRimCandelas = 90.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageRimCone = 35.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StageRim2At = FVector(-260.0, -240.0, 220.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageRim2Candelas = 40.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector StageFillAt = FVector(500.0, 150.0, 160.0);
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageFillCandelas = 8.f;
	/**
	 * The stage camera's own exposure (EV, manual: the zone's sky changes nothing), bloom and vignette. The lens also
	 * keeps the zone's colour grading out (a neutral grade, StageNeutralLUT at full strength over the zone's table, no
	 * post-process material of the zone's volumes, and the engine's filmic curve, which the backdrop's table undoes) and
	 * draws no light from the screen into Lumen, so the backdrop lights nothing (hero-screen-002).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageExposure = 0.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageBloom = 0.f;
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	float StageVignette = 0.f;
	/** The identity colour-grading table (Tools/Stage/backdrops2.py lut): the engine skips an empty one, so the lens sets
	 *  this one at intensity 1 in place of the zone's (its unbound volume's T_GradeLUT). */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FSoftObjectPath StageNeutralLUT;
	/** The sets the new hero's page shows on him, one at a time (hero-screen-001); none: he shows his start armour. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	TArray<FBSStageShowcase> StageShowcases;
	/** Where a set on show's own material is: a piece's row names none, its mesh wears its set's (every body the same).
	 *  {Set} is the set's name. The page asks for it with the arms' meshes, so a step of the set finds its maps in. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FString StageShowcaseSetMaterial = TEXT("/Game/BrokenSky/Gear/Worn/Armour/MI_Armour{Set}.MI_Armour{Set}");

	/** A line about each race on the new hero's page. Stand-in words until the design has its own. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	TMap<FName, FString> RaceLines;

	/**
	 * The expansion's logo, "WoO" over "BROKEN SKY". G uses Open Sky 06 (the kit's logo_woo_g).
	 * A uses Cracked Stone (logo_woo_a). The title uses this logo and
	 * this one setting changes it everywhere: the title, the loading screen and the small mark over the escape menu
	 * (mark_woo_g, mark_woo_a). "Old" draws the old two-line wordmark (logo_title) where it stood and no mark; anything
	 * else is read as G and said in the log. A logo that cannot be drawn gives way to the next (GetLogoOrder).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Logo")
	FString LogoChoice = TEXT("G");

	/** The logo on the title's own page, top centre: its width and its top's distance from the picture's top, in design
	 *  pixels (420 and 28 are 483 and 32 real pixels on a 1080p screen). Its height is the picture's own. At the logo
	 *  lane's 487 (560 real) its foot, the line BROKEN SKY, lay on the head of the saved hero standing behind the title
	 *  (the first play of 22 Nov, frames 131 and 201); at 420 it ends about 50 real pixels above it. */
	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "64"))
	float TitleLogoWidth = 560.f;

	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "0"))
	float TitleLogoTop = 34.f;

	/** The title's logo is fitted to the picture's height as well as its width: its foot never lower than this share
	 *  of the picture's height (its shape kept, so it becomes narrower). At 16 to 9 the sheet is never under 1600 x 900
	 *  design pixels and the logo's foot stands at about 0.31, so this holds only for a picture of another shape. */
	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "0.1", ClampMax = "1"))
	float TitleLogoMaxShare = 0.40f;

	/** The logo on a loading screen, in its top left corner, clear of the still's middle: its width and how far in from
	 *  the picture's edges (365 and 42 are 420 and 48 real pixels at 1080p). */
	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "64"))
	float LoadingLogoWidth = 365.f;

	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "0"))
	float LoadingLogoInset = 42.f;

	/** The small mark in the escape menu, between its last button and the line at its foot: its width in design pixels
	 *  (never under 64 real pixels), the room it wants above and below it (without that room it stands this far over
	 *  the window), and its tint on the menu's dark cloth (gold #E2BA6A). */
	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "56"))
	float MenuMarkWidth = 132.f;

	UPROPERTY(EditAnywhere, Config, Category = "Logo", meta = (ClampMin = "0"))
	float MenuMarkGap = 18.f;

	UPROPERTY(EditAnywhere, Config, Category = "Logo")
	FLinearColor MarkTint = FLinearColor(0.7605f, 0.4910f, 0.1441f, 1.f);

	/** The kit's piece of the chosen logo and of its mark: logo_woo_g and mark_woo_g for G; NAME_None for "Old". */
	FName GetLogoPiece() const;
	FName GetLogoMarkPiece() const;

	/**
	 * The logos in the order they are tried, the first that can be drawn is drawn (the reviewer's read of wave 1, 22 Nov
	 * 2026: a logo that is in the kit but cannot be drawn left an empty plate): the chosen one, the other one, then the
	 * old wordmark (logo_title); "Old" puts the wordmark first. With none of them the title's name is written in
	 * letters. bMark: the marks of the escape menu, the chosen then the other; none for "Old", and none drawn is no mark.
	 */
	TArray<FName> GetLogoOrder(bool bMark) const;

	/** The map window's title. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	FString MapTitle = BSLOC("The Broken Sky");

	/** Where a region's name stands on the map: over this place of the design. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TMap<FName, FName> MapRegionLabelPlace;

	/** Places of the design named on the map in small letters. */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TArray<FName> MapNamedPlaces;

	/** Places of the design named on the map in small letters only while a quest's open goal is there: the name stands
	 *  by the goal's pin and goes with it (lap-001: the meadow First Wind's glide lands on). */
	UPROPERTY(EditAnywhere, Config, Category = "Windows")
	TArray<FName> MapNamedGoalPlaces;

	// ------------------------------------------------------------------ the title at the top (a place's, a level's)

	/** How dark the soft plate behind a place's title is at its middle (0 none, 1 solid). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0", ClampMax = "1"))
	float BannerShade = 0.55f;

	/** The dark edge round the large line's letters, in design pixels (3 Dec 2026: 2, for a name of 22 px; it was 3 at 60 px). */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "1", ClampMax = "4"))
	int32 BannerOutline = 2;

	/** How long a title stands, from its first light to gone: it comes in, holds, and fades over its last 0.9 s. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "1.5", Units = "s"))
	float BannerSeconds = 4.2f;

	/** A name too wide for the title's place (hud.banner) is drawn smaller, down to this share of its size; a name
	 *  wider still ends in an ellipsis. It never goes past its place onto the frames beside it. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0.3", ClampMax = "1"))
	float BannerSmallestName = 0.6f;

	/** A name too wide for its place even at BannerSmallestName (a long place name in Spanish or Portuguese, 9 Dec 2026)
	 *  takes a second row instead of an ellipsis: broken where the wider of the two rows is narrowest (between the
	 *  pieces FBSUIPaint::BreakPieces gives), both rows drawn at the largest share of the name's size that fits them,
	 *  but no larger than this; the rule under the name moves down by the second row. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0.3", ClampMax = "1"))
	float BannerTwoRowsLargest = 0.75f;

	/** The two rows are drawn no smaller than this share of the name's size; a row wider still ends in an ellipsis. A
	 *  name of one word, which cannot break, is drawn smaller in its one row down to the same share. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0.3", ClampMax = "1"))
	float BannerTwoRowsSmallest = 0.5f;

	/** How far the soft plate behind each line of the title reaches past its words, across and down, design pixels. */
	UPROPERTY(EditAnywhere, Config, Category = "Title")
	FVector2D BannerPlateFeather = FVector2D(12.0, 6.0);

	/** The name comes in with its letters this much further apart (thousandths of an em over its own spacing) and
	 *  closes up; never so far apart that it would leave the title's place. */
	UPROPERTY(EditAnywhere, Config, Category = "Title", meta = (ClampMin = "0"))
	int32 BannerOpenTracking = 140;

	// ------------------------------------------------------------------ name plates

	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bShowNameplates = true;

	/** The player's own name over the player's own head. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bShowOwnNameplate = false;

	/** A plate is full to FadeStart and gone at FadeEnd (its size: NameplateShrinkStart and after). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateFadeStart = 4000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateFadeEnd = 5000.f;

	/** The target's plate stays to this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateTargetDistance = 8000.f;

	/**
	 * One height for everyone: a plate hangs this many centimetres over the top of its own body, whatever its race, its
	 * size, its mount or its seat (FBSBodyStance: the top of its meshes as it stands). Until then every system put its
	 * plate a fixed way over its capsule, and a capsule is not a head: measured in Dawnglade, plates hung from 8 cm (a
	 * tall race) to 46 cm (a small one) over the head, and 91 to 97 cm over a rider's.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateOverHead = 26.f;

	/**
	 * Nothing that hangs over a body follows an animation: the name and the icon are as high as the body stands, whatever its pose. A step, a bow, a
	 * grazing head move nothing. Only when its trunk has been farther than NameplateStanceBand from where it was for
	 * NameplateStanceHold (it sat down, lay down, mounted) do they glide to the new height, in NameplateStanceMove, and
	 * stay there. Until 14 Dec they followed the highest bone (4 cm, half a second): over the paddock's horses they went up
	 * and down with every head that grazed.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateStanceBand = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "s"))
	float NameplateStanceHold = 0.8f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.01", Units = "s"))
	float NameplateStanceMove = 0.35f;

	/** The plate's lowest point sits this many design pixels above its point on the screen. 0 since hud-001: pixels
	 *  are more centimetres far away than near (6 px were 3 cm at 5 m and 25 cm at 40 m), and the height over the
	 *  head is to be the same at every distance; NameplateOverHead holds it, in the world's own measure. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	float NameplateLift = 0.f;

	/** At most this many plates are drawn, nearest first. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "1"))
	int32 MaxNameplates = 60;

	/** A click on a name plate targets its unit. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bClickNameplateToTarget = true;

	// A plate in a crowd (21 Nov): hidden when the world hides the head, never on a stronger plate, smaller far away.

	/** A plate whose head the world hides from the camera is not drawn. The target and party keep their plates. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bNameplatesHideBehindWorld = true;

	/** The point looked for is this far under the plate's place: the head. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (Units = "cm"))
	float NameplateSightDrop = 38.f;

	/** And this far under it the chest: a plate goes only when head and chest are both hidden (somebody whose body
	 *  shows under an awning keeps his name). No more than NameplateSightDrop: the head alone decides. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (Units = "cm"))
	float NameplateSightChestDrop = 95.f;

	/** Each plate's head is looked for again after this long (the plates take turns). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "s"))
	float NameplateSightInterval = 0.1f;

	/** Beyond this distance from the camera a plate is looked for NameplateSightFarFactor times less often (lane perf, 30 Nov 2026). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateSightNearDistance = 2500.f;

	/** How many times longer a far plate waits between two looks. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "1"))
	float NameplateSightFarFactor = 3.f;

	/** Seen or hidden must hold this long before the plate follows: no flicker at a wall's edge. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "s"))
	float NameplateSightHoldSeconds = 0.15f;

	/** Opacity transition for sight, bubbles, titles and returning plates. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.01", Units = "s"))
	float NameplateFadeSeconds = 0.25f;

	/** The look goes against the meshes' own triangles (a doorway is open); off: against their simple shapes. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bNameplateSightComplex = true;

	/** A plate is full size to here and NameplateFarScale of it from NameplateShrinkEnd on (in steps of a pixel of its letters). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateShrinkStart = 1200.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateShrinkEnd = 3600.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.4", ClampMax = "1"))
	float NameplateFarScale = 0.73f;

	/** A far plate is also this much paler at NameplateShrinkEnd (before it fades out at NameplateFadeStart). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.2", ClampMax = "1"))
	float NameplateFarAlpha = 0.8f;

	/** A guild's line shows to here (the target's always); it fades over the last fifth. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateGuildDistance = 1500.f;

	/** A person's role ("Tea Seller") shows to here. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "cm"))
	float NameplateRoleDistance = 3000.f;

	/**
	 * Where two plates meet, neither moves (task hud-001): the nearer one is drawn on top, and the farther one fades
	 * by as much of its box as lies under the plates that show before it. Under NameplateFadeFromShare of it nothing
	 * changes; from there it fades evenly down to NameplateUnderAlpha at NameplateHideFromShare, and beyond that it
	 * goes out (a name drawn on a name reads as neither). The target's plate, the party's and a quest's marker are
	 * never faded; the others give way to them.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", ClampMax = "0.9"))
	float NameplateFadeFromShare = 0.08f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.05", ClampMax = "0.95"))
	float NameplateHideFromShare = 0.65f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.05", ClampMax = "1"))
	float NameplateUnderAlpha = 0.45f;

	/**
	 * A speech bubble is never drawn on a frame, a toast, a bar or a window (SBSWorldLayer::AvoidFrames): it moves aside
	 * by the shortest way and keeps this many design pixels from the part. A move down (the bubble then stands on its
	 * speaker) or up (the part then lies between them) counts this many times its length, so sideways is taken first;
	 * the side once taken is kept while another is not shorter by BubbleSideHold design pixels.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0"))
	float BubbleFrameGap = 6.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "1"))
	float BubbleDownCost = 2.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "1"))
	float BubbleUpCost = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0"))
	float BubbleSideHold = 48.f;

	/** How long a hidden plate needs uninterrupted room before it starts to reappear. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "s"))
	float NameplateReturnSeconds = 0.25f;

	/**
	 * The mouse cursor: a hardware cursor, so it
	 * never lags behind the mouse, from the PNG files at this path under Content, given without its ending. The
	 * engine takes the file nearest the screen's scale (Gauntlet.png is 32 px for 100 %, Gauntlet@2x.png 64 px).
	 * Made by assets/ui/source/scripts/cursor_gauntlet.py. Empty keeps the system's own pointer.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor")
	FString CursorPath = TEXT("BrokenSky/UI/Cursors/Gauntlet");

	/** Its hot spot, the fingertip, as shares of the picture (the tool prints it). */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor")
	FVector2D CursorHotSpot = FVector2D(0.026, 0.0156);

	/**
	 * Over a living unit the hero may attack (a creature, a hostile hero) the cursor is a sword in the gauntlet's
	 * painted style: these PNG files, in the gauntlet's seven sizes, registered as a second
	 * hardware cursor on the shape Crosshairs, which nothing else of the game uses. Made by
	 * assets/ui/source/scripts/cursor_sword.py. Missing files: one line in the log, and the gauntlet stays everywhere.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor")
	FString SwordCursorPath = TEXT("BrokenSky/UI/Cursors/Sword");

	/** The sword's hot spot, the blade's tip, as shares of the picture (the tool prints it). */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor")
	FVector2D SwordCursorHotSpot = FVector2D(0.0469, 0.0469);

	/** How far the pointer's ray looks for a unit under it, as the click that targets does. */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor", meta = (ClampMin = "100", Units = "cm"))
	float CursorHoverRange = 20000.f;

	/** A unit whose middle is this near the pointer on the screen counts as under it when the ray hits none: the
	 *  click's near miss (BSCombatSubsystem::SelectAtScreen, 48), in pixels of the picture as the click's are. */
	UPROPERTY(EditAnywhere, Config, Category = "Cursor", meta = (ClampMin = "0"))
	float CursorNearMiss = 48.f;

	// ------------------------------------------------------------------ the emote wheel

	/**
	 * The emote wheel on X, its sectors clockwise from 12 o'clock. Each must be an emote of
	 * lines.json with its clip in hero_clips.json; one that is not is left off, with a line in the log. toast, whistle,
	 * wish and look stay the chat's only (/toast).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Emote wheel")
	TArray<FName> EmoteWheel = { TEXT("dance"), TEXT("wave"), TEXT("cheer"), TEXT("sit"), TEXT("bow"), TEXT("laugh"), TEXT("clap"), TEXT("salute"), TEXT("point"), TEXT("shrug"), TEXT("thank"), TEXT("yawn") };

	/** The ring's outer and inner radius, design pixels; inside the inner one is the middle, where nothing is chosen. */
	UPROPERTY(EditAnywhere, Config, Category = "Emote wheel", meta = (ClampMin = "60"))
	float EmoteWheelOuterRadius = 230.f;

	UPROPERTY(EditAnywhere, Config, Category = "Emote wheel", meta = (ClampMin = "10"))
	float EmoteWheelInnerRadius = 78.f;

	/** The outer radius is never more than this share of the picture's shorter side (design pixels): at 1280 x 720
	 *  (a sheet of 1600 x 900) the ring and its rim keep clear of the edges. */
	UPROPERTY(EditAnywhere, Config, Category = "Emote wheel", meta = (ClampMin = "0.1", ClampMax = "0.5"))
	float EmoteWheelRoomShare = 0.4f;

	/** When the wheel opens the pointer is put at its middle (not for a test's pointer). */
	UPROPERTY(EditAnywhere, Config, Category = "Emote wheel")
	bool bEmoteWheelCentresPointer = true;

	/**
	 * A plate that carries a quest's marker keeps its place and is never put away for want of room (FBSUIPlate::IsPinned),
	 * and the target's and a party member's plates are hidden by the world like everyone's. Both true since 2 Dec 2026;
	 * false gives the rules of before, for a test that measures the two side by side (BSUIOldPlates).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bPinQuestMarkers = true;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	bool bTargetHidesBehindWorld = true;

	/**
	 * A quest's marker over a name, in design pixels: this large near, shrinking with the name to MarkerFarSize at
	 * NameplateShrinkEnd and no smaller beyond (it must read at 40 m). Until 2 Dec 2026 it was 40 at every distance.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "16"))
	float MarkerSize = 62.f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "16"))
	float MarkerFarSize = 46.f;

	/**
	 * The icons over the world (task icons-001; 14 Dec 2026): every icon, a quest's, a trader's, a trainer's, over a
	 * person, an animal or a thing, comes when the hero is WorldIconShowDistance from what it stands over, and goes when he
	 * is WorldIconHideDistance from it. Nothing else takes it away: no wall, no awning, no other name, no number of plates,
	 * not the hero's own body (an open window lies over it). The two are apart so that a hero who stands at the edge does
	 * not make it blink. A body or a thing is made at 60 m (UBSNpcSettings::BodyRadius, UBSQuestSettings::ThingRadius), so
	 * both are under that. What is seen from much farther (a landing ring: 400 m, for who glides to it) has a pair of its
	 * own by the same rule: it comes at its distance and goes at WorldIconOwnHideShare of it (420 m).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "500", Units = "cm"))
	float WorldIconShowDistance = 5200.f;

	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "500", Units = "cm"))
	float WorldIconHideDistance = 5800.f;

	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "1", ClampMax = "1.5"))
	float WorldIconOwnHideShare = 1.05f;

	/** It comes and goes over this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "0.01", Units = "s"))
	float WorldIconFadeSeconds = 0.25f;

	/** The icon's lower edge stands this far over the top of what it belongs to, the same for everyone, and so many design
	 *  pixels more (at a distance centimetres are less than a pixel). The name is over the icon. */
	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "0", Units = "cm"))
	float WorldIconOverTop = 9.f;

	UPROPERTY(EditAnywhere, Config, Category = "Icons over the world", meta = (ClampMin = "0"))
	float WorldIconGap = 2.f;

	/** The marker's glow breathes once in this many seconds (the marker itself keeps its place: it neither bobs nor rises). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.2", Units = "s"))
	float MarkerPulseSeconds = 2.2f;

	/**
	 * A marker over a head drawn larger than MarkerSize and MarkerFarSize, by its kit piece: the gold "!" and "?" carry
	 * wings beside their plate (hero-screen-001, part 2: assets/ui/source/scripts/elite_markers.py draws their plate at
	 * 0.78 of the picture, centred in it), so their picture is this much larger and the plate stays as large as before.
	 * The picture is centred where the plain marker is: what it draws reaches 0.38 of the picture up and down from its
	 * centre, within the plain marker's room over the name; the plate's width for the layout is the picture's. An ini that
	 * sets this map (or MarkerGlintAt or MapMarkPieces) sets all of it: name every entry there, not just the changed one.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	TMap<FName, float> MarkerPieceScale;

	/** A glint crosses a gold quest marker over a head once in this many seconds (each person's at its own moment, spread
	 *  by the person's id); 0 for none. The console variable bs.UI.MarkerGlintShare holds every glint at one moment, for
	 *  tests. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", Units = "s"))
	float MarkerGlintSeconds = 4.5f;

	/** How long the glint lasts, and how large it grows, as a share of the marker's picture. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.1", Units = "s"))
	float MarkerGlintLife = 0.8f;

	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0.05", ClampMax = "1"))
	float MarkerGlintSize = 0.6f;

	/** The markers that glint, and where on each one's picture (shares of its width and height) the glint stands: on the
	 *  upper left edge of its plate, where the light comes from. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	TMap<FName, FVector2D> MarkerGlintAt;

	/** The glint's kit piece (elite_markers.py). */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	FName MarkerGlintPiece = TEXT("marker_glint");

	/**
	 * A mark's piece on the minimap and the map, in place of the model's (hero-screen-001, part 2): the gold "!" and "?"
	 * without their wings, which would only blur at 24 to 30 px, and the goal's gem in place of the old pin. The model
	 * keeps its own pieces (the tests read them); a piece the kit does not have yet is drawn as the model names it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates")
	TMap<FName, FName> MapMarkPieces;

	/** A soft glow behind a quest's gold mark on the minimap, breathing with the markers over heads (MarkerPulseSeconds):
	 *  this strong at its fullest; 0 for none. */
	UPROPERTY(EditAnywhere, Config, Category = "Name plates", meta = (ClampMin = "0", ClampMax = "1"))
	float MinimapMarkerGlow = 0.36f;

	/**
	 * A service's marker over a person who has no quest's marker (a trader, a trainer, the guild book; task items-001,
	 * 3 Dec 2026): calmer than a quest's, with no glow, in design pixels this large near and ServiceMarkerFarSize from
	 * NameplateShrinkEnd on. Six tenths of MarkerSize and MarkerFarSize.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "8"))
	float ServiceMarkerSize = 37.f;

	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "8"))
	float ServiceMarkerFarSize = 28.f;

	/** The service markers' colours times this, so that they stay quieter than a quest's; the trainer of the hero's class
	 *  with a skill to learn now is drawn at full brightness. */
	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "0.3", ClampMax = "1"))
	float ServiceMarkerDim = 0.85f;

	/** The service's glyph at the start of the line under the name (a person whose quest's marker stands over the head):
	 *  this many times the line's height. */
	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "0.5", ClampMax = "2"))
	float ServiceGlyphScale = 1.2f;

	/** The service's line under the title ("Sells food and drink.", "Next: Stand Fast at level 4.") shows to here, fading
	 *  over the last fifth (the guild's line of another player's plate shows to NameplateGuildDistance). */
	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "0", Units = "cm"))
	float ServiceLineDistance = 1500.f;

	/** A service's mark on the minimap and the map, design pixels at the minimap's size (a quest's marker is drawn at 24). */
	UPROPERTY(EditAnywhere, Config, Category = "Services", meta = (ClampMin = "8"))
	float ServiceMapMarkSize = 18.f;

	/** The kit's piece of each service (UBSNpcSubsystem::HasService), in the order the map's legend names them. A service
	 *  with no piece here gets no mark. */
	UPROPERTY(EditAnywhere, Config, Category = "Services")
	TMap<FName, FName> ServiceMarkerPieces;

	/** What a trader sells, by the kind of his wares (items.json "kind"): "Sells {these}." At most two kinds of words, else
	 *  "Sells many kinds of goods."; a kind not named here is left out. */
	UPROPERTY(EditAnywhere, Config, Category = "Services")
	TMap<FName, FString> TraderWordsByKind;

	/** A friendly target (a person, another player) farther than this from the hero is let go: its frame closes.
	 *  0: never. Something hostile is kept. */
	UPROPERTY(EditAnywhere, Config, Category = "Target", meta = (ClampMin = "0", Units = "cm"))
	float TargetLetGoDistance = 5000.f;

	/** ...and so is one the world has hidden for this long (a house between; farther than the name plates reach). 0: never. */
	UPROPERTY(EditAnywhere, Config, Category = "Target", meta = (ClampMin = "0", Units = "s"))
	float TargetLetGoSeconds = 4.f;

	// ------------------------------------------------------------------ chat

	/** Rows the log shows. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "1"))
	int32 ChatRows = 8;

	/** The backing fades out this long after the pointer left the chat and the input closed. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float ChatBackingSeconds = 8.f;

	/** A line fades out this long after it was said. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float ChatLineSeconds = 60.f;

	/** How long a line takes to fade once its time is up. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "s"))
	float ChatLineFadeSeconds = 1.5f;

	/** Lines the window keeps to scroll back through. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "8"))
	int32 ChatKeptLines = 300;

	/** Design pixels kept free between an open window's bottom edge and the chat's highest row. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0"))
	float ChatWindowGap = 6.f;

	/** Chat bubbles over the heads of those who say something near the player. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat")
	bool bChatBubbles = true;

	/** A say is shown as a bubble within this distance. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0", Units = "cm"))
	float BubbleDistance = 2000.f;

	/** At most this many bubbles at once; the oldest goes first. */
	UPROPERTY(EditAnywhere, Config, Category = "Chat", meta = (ClampMin = "0"))
	int32 MaxBubbles = 4;

	// ------------------------------------------------------------------ minimap and places

	/** The zone map picture: pixels of the plan it shows (1600 x 1000), and the world it stands for. */
	UPROPERTY(EditAnywhere, Config, Category = "Map")
	FVector2D MapPlanSize = FVector2D(1600.0, 1000.0);

	/** The plan pixel that is the world's origin. World X runs east, Y south. */
	UPROPERTY(EditAnywhere, Config, Category = "Map")
	FVector2D MapPlanOrigin = FVector2D(800.0, 500.0);

	/** Centimetres of world to one plan pixel. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "1", Units = "cm"))
	float MapCmPerPlanPixel = 250.f;

	/** The kit piece that is the zone map picture. */
	UPROPERTY(EditAnywhere, Config, Category = "Map")
	FName MapPiece = TEXT("zone_map");

	/**
	 * The big map's largest zoom (task hud-001): times the whole zone. The picture is 8192 x 4096 texels over the part
	 * 1216 x 760 of win.map, which is 1398 x 874 screen pixels at 1920 x 1080 (the interface's scale 1.15 there). One
	 * texel is one screen pixel at 4.7 down (4096 / 874) and 5.9 across (8192 / 1398): beyond 4.7 the picture blurs
	 * down first, so the zoom stops there. The minimap does not use it.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "1"))
	float MapZoomMax = 4.7f;

	/** Each notch of the wheel over the big map multiplies the zoom it goes to by this (in) or divides it (out). */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "1.01"))
	float MapZoomStep = 1.25f;

	/** The big map's zoom eases to the wheel's in so many seconds; the place under the pointer stays under it meanwhile. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0", Units = "s"))
	float MapZoomSeconds = 0.12f;

	/** A press on the big map that moves farther than this (design pixels) drags it and is no click; a shorter one clicks. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0"))
	float MapDragPixels = 5.f;

	/** The minimap's zoom steps: centimetres of world to one design pixel. The mouse wheel over the map moves between them. */
	UPROPERTY(EditAnywhere, Config, Category = "Map")
	TArray<float> MinimapZoomSteps;

	/**
	 * The step of MinimapZoomSteps the minimap starts at (0 is the closest). Choose it in Config/DefaultGame.ini
	 * (MinimapStartStep=, 0 there since light-004); BSUIMinimap <step> tries one in play. At 240 cm a design pixel
	 * (step 2, this default) the disc shows about 440 m across, and a person 30 m away stands almost under the hero's
	 * arrow; at 60 cm (step 0) it shows about 110 m, and the same person stands 50 pixels away.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0"))
	int32 MinimapStartStep = 2;

	/** The clock under the minimap. Off until the game has a time of day: the machine's clock is not the world's. */
	UPROPERTY(EditAnywhere, Config, Category = "Map")
	bool bShowClock = false;

	/** The zone's name on the plate under the minimap: one row at its size when it fits; else two rows at its size
	 *  (broken where the wider row is narrowest), the plate growing down by the second row and the clock with it; and
	 *  smaller, down to this share of its size, only while a row is still too wide (a row wider still ends in an
	 *  ellipsis). A name of one word, which cannot break, is drawn smaller in its one row down to the same share.
	 *  9 Dec 2026: "The Skysteps" and "the Riftway" were cut in Spanish and Portuguese. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0.5", ClampMax = "1"))
	float ZoneNameSmallest = 0.85f;

	/** At most this many dots for other players on the minimap. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0"))
	int32 MaxMinimapDots = 80;

	/** The banner for a place is not shown again within this time. */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0", Units = "s"))
	float PlaceBannerAgainSeconds = 300.f;

	/** A place smaller than this radius gets no banner of its own (a fountain inside a square). */
	UPROPERTY(EditAnywhere, Config, Category = "Map", meta = (ClampMin = "0", Units = "cm"))
	float PlaceBannerMinRadius = 600.f;

	/** A level's banner waits while a person's window is open (a quest, a vendor, a trainer, the paddock), and this
	 *  long after the last of them closed. */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0", ClampMax = "5", Units = "s"))
	float LevelBannerAfterWindowSeconds = 0.3f;

	/** A level's banner also waits while somebody this near to the hero has a speech bubble up (the person's parting
	 *  words stand where the banner does), though no longer than LevelBannerSpeechSeconds after the last window. */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0", Units = "cm"))
	float LevelBannerSpeechDistance = 700.f;

	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0", ClampMax = "30", Units = "s"))
	float LevelBannerSpeechSeconds = 8.f;

	/** Numbers over the hero and numbers over another unit go to opposite sides when the two are nearer to each other
	 *  in the picture than this, across and up (design pixels): the creature between the hero and the camera. */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0"))
	float FloatingSplitWidth = 220.f;

	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0"))
	float FloatingSplitHeight = 150.f;

	/** How far from the unit's middle such a number starts, in design pixels (14 when nothing is near). */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0"))
	float FloatingSplitStart = 38.f;

	/** How far the second and the third of such numbers start from the first, across and down, in design pixels. */
	UPROPERTY(EditAnywhere, Config, Category = "News")
	FVector2f FloatingSplitLane = FVector2f(30.f, 28.f);

	/** The top of a window that news must not lie on: its title, its rule and its close control, in design pixels. */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0"))
	float WindowTitleRowHeight = 54.f;

	/** The room between a toast and a window's title row, in design pixels. */
	UPROPERTY(EditAnywhere, Config, Category = "News", meta = (ClampMin = "0"))
	float ToastWindowGap = 6.f;

	// ------------------------------------------------------------------ debug

	/** Write what the interface does to LogBrokenSky (places entered, pieces loaded). */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bDebugLog = false;

	UBSUISettings();
};

/** What the player chose for the interface. Kept per user (Saved/Config/.../GameUserSettings.ini), never in the project's files. */
UCLASS(Config = GameUserSettings)
class BROKENSKY_API UBSUIUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UBSUIUserSettings* Get() { return GetMutableDefault<UBSUIUserSettings>(); }

	/** The player's interface scale, 0.8 to 1.3: multiplies the scale the screen's size gives. */
	UPROPERTY(Config)
	float InterfaceScale = 1.f;

	/** First-time help: one line the first time a thing happens (the first quest, the first thing in the bag). The settings' tick box. */
	UPROPERTY(Config)
	bool bFirstTimeHelp = true;

	/** The lines of first-time help read on a realm, "<realm>/<hero>/<line>" (BSUIHelp.cpp). In single player they are in the hero's save. */
	UPROPERTY(Config)
	TArray<FString> HelpReadOnline;

	/** Painted or studio portraits for the same head, in the game and on the two hero pages. */
	UPROPERTY(Config)
	bool bPaintedPortraits = true;
};
