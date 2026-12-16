#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSDemonSettings.generated.h"

/**
 * The secret demon (task demon-001). Text in Config/DefaultGame.ini, [/Script/BrokenSky.BSDemonSettings]. Where
 * the stones, the pentagram and the arena are, and the reward, are in DemonFile (written by Tools/Demon/make_demon.py);
 * the demon's own numbers are the design's (design/creatures.json, cr_demon) and his abilities' rows
 * (UBSCombatSettings::CreatureAbilities). These are how it all looks, sounds and is timed.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the secret demon"))
class BROKENSKY_API UBSDemonSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSDemonSettings* Get() { return GetDefault<UBSDemonSettings>(); }

	/** The stones, the pentagram, the arena and the reward, in the combat's data folder. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString DemonFile = TEXT("demon.json");

	/** The tag of the demon's camp (UBSCreatureSubsystem::AddOnceCamp). */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FName CampTag = TEXT("Demon");

	// ---------------------------------------------------------------------------------------------- what is in the world

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath StoneMesh;

	/** The stone's runes: the material's scalar that lights them (1 lit, 0 dark). */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName RuneGlowParam = TEXT("RuneGlow");

	/** How long the runes take to go dark at a press. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01", Units = "s"))
	float RuneDarkSeconds = 1.2f;

	/** The pentagram painted on the ground (a decal's material, with Glow: 0 dark, 1 ready). */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath PentagramMaterial;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName PentagramGlowParam = TEXT("Glow");

	/** The pentagram material's strength of its red paint (0 none, 1 the paint alone, no stone through it). */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName PentagramPaintParam = TEXT("PaintOpacity");

	/** The pentagram material's picture (a texture: R the paint, G the fire). */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName PentagramMaskParam = TEXT("Mask");

	/** The way back's pentagram on the arena's floor: its picture's half size, the floor's middle pentagram's too. Half
	 *  of the 4.5 m it was (7 Dec 2026: the small pentagrams half as big). The way back's ring of tiny flames stands
	 *  on its edge (Tools/VFX/fx_demon.py, NS_Demon_Portal). Where a hero steps into the way back is the data's
	 *  (demon.json, portal_reach_cm: 3 m), and stays as it was. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float PortalRadiusCm = 225.f;

	/** How deep the pentagram's decal reaches up and down (its ground is not flat). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float PentagramDepthCm = 120.f;

	/** The fire on a point of the pentagram, lit by each stone, and how high over the ground it stands. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath PointFire;

	/** The bed of embers on the ground under each of those fires (a decal's material, with Glow), how far it reaches from the point and how fast it lights and dies. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath EmbersMaterial;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "1", Units = "cm"))
	float EmbersRadiusCm = 125.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01", Units = "s"))
	float EmbersSeconds = 1.5f;

	/** The pentagram when all is ready: a slow glow in its lines. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath ReadyGlow;

	/** The flash at the pentagram as a hero goes, and as one comes back. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath SummonFlash;

	/** The arena: its rock (floor and cliff, made in Blender), its fire round the edge, the marks on its floor. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath ArenaMesh;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath RimFire;

	/** The floor's pentagrams: one big pentagram of the pentagram's
	 *  material over the whole floor, inside the ring of fire at its edge, a small one in each of the five spaces between
	 *  its star's points, and in its middle the way back's (PortalRadiusCm), there from the start and lit at his fall.
	 *  The big one's picture is its own (FloorStarMask): the same pentagram with lines half as wide.
	 *  FloorStarRadiusCm: the big one's half size (its outer ring is at 0.94 of it, the star's points at 0.79:
	 *  assets/creatures/demon/props/make_decals.py). FloorStarYaw: its turn, and the way back's (their points line up).
	 *  FloorStarPointYaw: where the picture's first point (its top) lies from a decal's own turn: -90, against the
	 *  decal's Y axis (the engine's DeferredDecal.usf takes U from the decal's Z and V from its Y; a decal turned
	 *  pitch -90 has its Y along the world's Y turned by its yaw).
	 *  FloorSpaceShare: how far out the small ones stand, in the big one's half size (the middle of the largest circle in
	 *  a space between two points, clear of the star's lines and its inner ring); FloorSpaceRadiusCm: their half size.
	 *  FloorDepthCm: how far up and down the floor's decals reach (shallow: a decal paints whatever stands in its box). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float FloorStarRadiusCm = 2350.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "deg"))
	float FloorStarYaw = 0.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "deg"))
	float FloorStarPointYaw = -90.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FloorSpaceShare = 0.5905f;

	/** (Half of the 4.3 m they were until 7 Dec 2026.) */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float FloorSpaceRadiusCm = 215.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "1", Units = "cm"))
	float FloorDepthCm = 80.f;

	/** How strongly the floor's pentagrams show over it: a third of the films he saw then, in which every one of them, the
	 *  big one too, drew with the pentagram material's paint (0.95) and a glow of 0.35. The small ones (the five in the
	 *  spaces and the middle one): FloorPaint, FloorGlow (the pentagram's Glow: 0 paint only, 1 fire). The big one:
	 *  FloorStarPaint, FloorStarGlow, and its own picture with lines half as wide (FloorStarMask): 0.46 to 0.83 m wide
	 *  over the 47 m floor, where they were 0.93 to 1.66 m (Tools/Demon/pentagram_widths.py measures the pictures).
	 *  A third of the values is not a third of what shows: the paint is blended and the glow is lit, then the picture's
	 *  tone curve, and a third of both (paint 0.317, glow 0.117) showed 0.6 as strongly. Measured in the same frames from
	 *  three cameras (Tools/Tests/demon_floor_measure.txt, Tools/Demon/floor_contrast.py: the lines' colour distance from
	 *  the bare floor under them and beside them), a third shows at paint 0.165 and glow 0.061, in the old ones' proportion. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FloorPaint = 0.165f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FloorGlow = 0.061f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FloorStarGlow = 0.061f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FloorStarPaint = 0.165f;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FSoftObjectPath FloorStarMask;

	/** At his death the floor fades: from the start of his death the big one's paint and glow go evenly to nothing over
	 *  FloorFadeSeconds, the five in the spaces the same, FloorSmallFadeDelaySeconds later; then they are hidden. The middle
	 *  one stays (the way back burns on it). Every machine fades from the server's moment of his death; the next fight
	 *  has the whole floor again. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.01", Units = "s"))
	float FloorFadeSeconds = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "s"))
	float FloorSmallFadeDelaySeconds = 1.f;

	/** The arena's red lights: so many round its edge, this bright, this far in from the fire. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	int32 ArenaLights = 4;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cd"))
	float ArenaLightCandelas = 60.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FLinearColor ArenaLightColour = FLinearColor(1.f, 0.18f, 0.05f);

	/** The arena's post-process inside its ring: the scene's colour times this, and the exposure moved by this. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FLinearColor ArenaGain = FLinearColor(1.f, 0.72f, 0.66f);

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	float ArenaExposureBias = -0.6f;

	/** The invisible wall round the arena that nobody passes (it is reached only through the pentagram): how high. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (Units = "cm"))
	float WallHeightCm = 4000.f;

	/** The wall stands right along the arena's edge.
	 *  WallInnerCm: how far its inner face is from the arena's middle: just inside the ring of fire (26.2 m,
	 *  Tools/VFX/fx_demon.py RIM_R), so that a hero pressed against it stands at the flames and not in them, and well
	 *  inside the rock's own edge (its collision ends 26.8 m out: nobody comes to where the floor ends). It was 24.9 m,
	 *  1.3 m short of the fire. WallThickCm: how thick, outwards: beyond the rock's edge, so that there is no place to
	 *  stand behind it (a dash ended on a free place there: demon-001-fix-3). WallPieces: so many flat pieces round the
	 *  circle (96: the face is nowhere more than 1.4 cm off the circle, and no two pieces meet in a corner to stand in). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "100", Units = "cm"))
	float WallInnerCm = 2560.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "60", Units = "cm"))
	float WallThickCm = 300.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "12", ClampMax = "360"))
	int32 WallPieces = 96;

	/** A hero who is in the arena by the rules and is found outside its wall or under its floor, yet no further than
	 *  this from its middle, is put back on its floor at once (no way a player has should take him there: the net under
	 *  the wall, counted and logged as a warning). Further off he has left by another way (the menu's way to the
	 *  village, a test's move). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", Units = "cm"))
	float WallNetCm = 6000.f;

	// ---------------------------------------------------------------------------------------------- the demon's look

	/** The fire along his blade from the draw to his death (its system runs along its own X, BladeLengthCm long). */
	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	FSoftObjectPath BladeFire;

	/** The fireball in his hand through the wind-up. */
	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	FSoftObjectPath HandFire;

	/** The flames that wrap his body at his death, one on each of these bones, and the embers he goes into. */
	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	FSoftObjectPath DeathFlame;

	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	TArray<FName> DeathBones;

	/** The lava cracks of his stomp: a decal's material (Glow, faded from 1 to 0), its size, and how long it fades.
	 *  (780 cm: it was 520 until he grew by half, 8 Dec 2026; the cracks lie round a foot half as big again.) */
	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	FSoftObjectPath CrackMaterial;

	UPROPERTY(EditAnywhere, Config, Category = "Demon", meta = (Units = "cm"))
	float CrackSizeCm = 780.f;

	UPROPERTY(EditAnywhere, Config, Category = "Demon", meta = (ClampMin = "0.1", Units = "s"))
	float CrackSeconds = 5.f;

	/** His stomp shakes the camera of a player within this distance (strongest at his feet, none at the edge). (24 m,
	 *  the arena's own: 16 m until he grew by half, 8 Dec 2026.) */
	UPROPERTY(EditAnywhere, Config, Category = "Demon", meta = (Units = "cm"))
	float StompShakeRadiusCm = 2400.f;

	/** The way back: the burning pentagram with a column of red fire, in the arena's middle. */
	UPROPERTY(EditAnywhere, Config, Category = "Demon")
	FSoftObjectPath Portal;

	// ---------------------------------------------------------------------------------------------- the times

	/** After the first hero has come into the arena and this machine's loading screen is gone, he waits this long
	 *  before his Awakening clip runs on (the Kneeling phase, long enough for a script or another machine to see it).
	 *  A dedicated server has no screen: it waits for the word of a player in the arena whose screen is gone
	 *  (demon.seen), and for RiseUnseenSeconds from the arrival at most. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float RiseAfterSeconds = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float RiseUnseenSeconds = 8.f;

	/** He kneels at this place of his Awakening clip and rises from it. The clip's first two seconds are his breath on
	 *  his knees, his first move is 2.1 s into it: held 1.6 s into it for RiseAfterSeconds, his rise is seen about one
	 *  second after the screen is gone. The Rising phase's own seconds count from here: the clip's time is the
	 *  phase's seconds and this. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float KneelClipSeconds = 1.6f;

	/** His Awakening clip: the moment the blade catches fire, and the moment he fights (the clip's own times). */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float IgniteAtSeconds = 9.45f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float FightAtSeconds = 10.6f;

	/** His Awakening clip: from here he has stood in his stance for a moment (he takes it at about 11 s) and the clip
	 *  gives way to his standing, over ReadyBlendSeconds; then his body is his brain's. Until then he does not move
	 *  from where he knelt, though the fight has begun and he can be hurt. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float ReadyAtSeconds = 11.8f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float ReadyBlendSeconds = 0.4f;

	/** His Stomp clip: the moment his right foot is on the ground again (the clip's own time, as the designer made it; the game
	 *  plays the clip faster). A client's picture puts the ring of fire, the cracks and the shake on the frame its own
	 *  clip reaches it. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float StompContactAtSeconds = 2.767f;

	/** His Fireball clip: the moment the fireball appears in his hand (it leaves at the clip's go_s). */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float FireballAppearSeconds = 0.567f;

	/** His death (the Death clip's times): the flames from, the dissolve from and to (his face reaches the ground at
	 *  3.93 s: he is gone before), the sword's own burning out from, for how long, and when the way back opens and the
	 *  reward is offered. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float FlamesAtSeconds = 0.25f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float DissolveFromSeconds = 1.3f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float DissolveToSeconds = 3.75f;

	/** How high his toe's joint stands over the floor while the foot stands on it (the model: 7.3 cm), for a test's
	 *  measure of how far a standing foot slides (BSDemonMeasure). */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "cm"))
	float ToeRestCm = 7.3f;

	/** His Death clip: from here the sword he threw lies on the floor (it lands at 2.43 s and has stopped bouncing at
	 *  2.63 s; frame 81 of the clip). From here it is held where the clip's last frame has it (DeathClip), so that
	 *  the arm that threw it no longer carries it. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float SwordLiesAtSeconds = 2.7f;

	/** His Death clip itself: the lying sword's place is read from its last frame. */
	UPROPERTY(EditAnywhere, Config, Category = "Demon", meta = (AllowedClasses = "/Script/Engine.AnimSequence"))
	FSoftObjectPath DeathClip = FSoftObjectPath(TEXT("/Game/BrokenSky/Mounts/Demon/Animations/A_Demon_Death.A_Demon_Death"));

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float SwordFadeFromSeconds = 6.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float SwordFadeSeconds = 3.f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float PortalAtSeconds = 7.f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float ChooseAtSeconds = 5.5f;

	/** No living hero in the arena for this long: he is taken away, whole again, and kneels anew for the next. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float ResetSeconds = 8.f;

	/** The red notice when all is ready, its time on the screen. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float OmenSeconds = 6.5f;

	/** The screen's longest wait on a trip, and its dark before the loading screen (travel-001's way). */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float TripMaxWaitSeconds = 20.f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (Units = "s"))
	float TripDarkSeconds = 0.6f;

	// ---------------------------------------------------------------------------------------------- the sounds

	/** Events of audio.json (sfx-001's levels). None: no sound. */
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName StoneEvent = TEXT("demon.stone");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName ReadyEvent = TEXT("demon.ready");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName SummonEvent = TEXT("demon.summon");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName RoarEvent = TEXT("demon.roar");

	/** When in the Awakening clip the roar begins. */
	UPROPERTY(EditAnywhere, Config, Category = "Sound", meta = (Units = "s"))
	float RoarAtSeconds = 5.6f;

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName DrawEvent = TEXT("demon.draw");

	UPROPERTY(EditAnywhere, Config, Category = "Sound", meta = (Units = "s"))
	float DrawAtSeconds = 9.4f;

	/** His sword on its way before each of the Attack clip's two blows (1.467 and 2.433 s), started the swing takes' rise to
	 *  their loudest (0.36 s, their median) ahead of each, so that the whoosh peaks as the blade lands. */
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName SwingEvent = TEXT("demon.swing");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	TArray<float> SwingAtSeconds = { 1.11f, 2.08f };

	/** His Burning Stamp's foot landing, with its cracks and the camera's shake. */
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName StompEvent = TEXT("demon.stomp");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName DeathEvent = TEXT("demon.death");

	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName PortalEvent = TEXT("demon.portal");

	/** The interface's sounds: a refusal, the question marks' window. */
	UPROPERTY(EditAnywhere, Config, Category = "Sound")
	FName RefuseSound = TEXT("error");
};
