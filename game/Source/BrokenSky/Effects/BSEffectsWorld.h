#pragma once

#include "CoreMinimal.h"
#include "BSEffectsData.h"
#include "BSEffectsSheet.h"

class ABSHeroCharacter;
class AController;
class UNiagaraComponent;
class UStaticMeshComponent;

/**
 * The world's own small effects: what makes a body belong to the ground and a place feel alive. Dust under hooves and
 * boots, a burst where a body lands, a skid's streak, rings and a wake on water, drops off a body that came out of it,
 * and the places that breathe (a chimney's smoke, a fountain's water, a fire).
 *
 * They are drawn on the effects' one sheet (one mesh, one material, one draw) but live in a pool of their own, loose
 * pieces with no instance behind them: a gallop's hundred puffs take no place under the skills' cap and no skill's
 * effect can crowd out the dust under the player's own mount. What a piece looks like is a layer of a row of
 * effects.json, like everything else (Tools/Effects/effects_table.py, the rows "step_", "land_", "skid_", "wade_",
 * "wake_", "water_" and "place_").
 */

/** What a foot comes down on, as the sound names it (UBSAudioSubsystem::SurfaceUnder and its water). */
enum class EBSFxSurface : uint8
{
	Dirt,
	Grass,
	Stone,
	Wood,
	Water,
	Other,
	Count
};

/** What comes down: a hero's boot, or a mount's foot by its kind. */
enum class EBSFxFeet : uint8
{
	Boot,
	Hoof,
	Claw,
	Pad,
	Count
};

/** One loose piece of the world's effects: a puff, a ring, a drop. One quad. */
struct FBSWorldMote
{
	const FBSFxLayer* Layer = nullptr;
	FBSFxCell Cell;
	FLinearColor Tint = FLinearColor::White;
	FVector Place = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	/** For a piece that lies on a surface: that surface's normal. */
	FVector Normal = FVector::UpVector;
	/** The row it is of (for the ground probe's line). */
	FName Row;
	/** Its own number among all the pieces ever made: what is known of the ground under it is kept by this, not by
	 *  its slot in the pool, which the next piece takes when it goes (the judge's second read of ground-001). */
	uint32 Serial = 0;
	/** What carries it whatever its own speed does: a stream's current under a ring. */
	FVector Drift = FVector::ZeroVector;
	/** Below 0 it waits (a layer's "at"). */
	float Age = 0.f;
	float Life = 0.3f;
	float Roll = 0.f;
	float Spin = 0.f;
	float Scale = 1.f;
	/** Its brightness's share: less in shade for what the sun lights (dust, smoke, water). */
	float Light = 1.f;
	/** The whole piece's fade on top of its own (a standing place seen from far, thinning out). */
	float Fade = 1.f;
	bool bPlayers = false;

	// Small life (a layer with "fly"): BSEffectsLife.cpp.
	/** The point it wanders about, circles or walks round. */
	FVector Home = FVector::ZeroVector;
	/** Where it goes now (a butterfly's next flower, a pigeon's next step); a petal's Z: the ground it comes down on. */
	FVector Goal = FVector::ZeroVector;
	/** Its wing beat's (or a petal's tumble's) phase in radians, and beats a second. */
	float Beat = 0.f;
	float BeatRate = 0.f;
	/** Seconds to its next choice (a new goal, a glide, a hop, a look round for whoever comes near). */
	float Next = 0.f;
	/** Its own share of what is random about it, 0 to 1; the way it faces (radians); a circle's radius or a way's angle. */
	float Seed = 0.f;
	float Yaw = 0.f;
	float Arc = 0.f;
	/** Beyond this distance from the camera it is not drawn and fades out before (cm); 0: no limit of its own. */
	float Far = 0.f;
	/** 0 calm (sits, walks, wanders), 1 fled (up and away), 2 coming down again (a pigeon). */
	uint8 State = 0;
	bool bGlide = false;
	bool bLife = false;
};

/** One quad of a body of small life, in the body's own centimetres (X forward, Y right, Z up) at its rest. */
struct FBSFxBodyQuad
{
	FVector3f Corners[4];
	FVector2f UV[4];
	FBSFxCell Cell;
	FName CellName;
	int32 Part = 0;
};

/** A part of a body that turns with the wing beat about a hinge: Rest degrees, and Share of the beat's swing (the right wing's is negative). */
struct FBSFxBodyPart
{
	FName Name;
	FVector3f Pivot = FVector3f::ZeroVector;
	FVector3f Axis = FVector3f(1.f, 0.f, 0.f);
	float Rest = 0.f;
	float Share = 0.f;
	/** The part it rides on (an outer wing on the inner one), or -1. Always before it in the list. */
	int32 Parent = -1;
	/** The angle held while it glides, degrees. */
	float Glide = 0.f;
};

/** A body of small life (Tools/Effects/life_bodies.py, made in Blender, written to effects_bodies.json): its length is 1 piece size. */
struct FBSFxBody
{
	TArray<FBSFxBodyQuad> Quads;
	TArray<FBSFxBodyPart> Parts;
	float Length = 100.f;
};

/** Where pieces of a kind of placed mesh stand: one scan of the level's placed meshes for every place and every kind of life. */
struct FBSPlacedPiece
{
	FTransform Transform;
	/** Its mesh's own box, carried by the piece's size: how high its top stands over its foot, how wide it is (cm). */
	float Top = 0.f;
	float HalfWidth = 0.f;
	int32 Mesh = 0;
};

struct FBSWorldMeshIndex
{
	/** The names asked for: a place's mesh exactly, or the start of a name (a kind of tree, "SM_Tree_Blossom_"). */
	TArray<FString> Wanted;
	/** For each of Wanted, the pieces found. */
	TArray<TArray<FBSPlacedPiece>> Pieces;
	/** The meshes met, by index (FBSPlacedPiece::Mesh), and each one's own box. */
	TArray<FName> MeshNames;
	TArray<FBox> MeshBoxes;
	double BuiltAt = -1.0;
	double Took = 0.0;
	int32 Components = 0;
	int32 Builds = 0;
	bool bDirty = true;
};

/** A finder of small life (effects_places.json "life"): it puts places of a life row near the camera, again and again. */
struct FBSWorldLifeFinder
{
	FName Id;
	FName RowId;
	/** Near pieces of these meshes (Wanted indices of the mesh index); "crown": the place is at the crown, three quarters up. */
	TArray<int32> Near;
	bool bCrown = false;
	/** Round the camera on the ground, inside one of these areas (x, y, radius); none: anywhere. */
	bool bAround = false;
	TArray<FVector> Areas;
	/** The place goes with the camera (a flock's sky). */
	bool bFollow = false;
	/** On water whose current is at most this (cm/s); below 0: not water. */
	float Water = -1.f;
	/** On the ground this far ahead of the player's hero as he rides (cm); 0: not. */
	float Ahead = 0.f;
	/** At most so many places at once, within this of the camera, this far apart; each seen from Far. */
	int32 Most = 3;
	float Within = 3000.f;
	float Apart = 600.f;
	float Far = 3500.f;
	float Up = 0.f;
	/** The sun's height in degrees (least, most) at which it puts places: day or dusk. */
	FVector2f SunDegrees = FVector2f(-90.f, 90.f);
	/** Seconds between its looks. */
	float Every = 2.f;
	double NextLook = 0.0;
	/** A road's birds: seconds before another place is made after the last one's birds have gone. */
	float Again = 30.f;
	double LastMade = -1000.0;
	int32 Made = 0;
	int32 Now = 0;
	FString Why;
};

/** A hero the world's effects follow: what his body did last frame. */
struct FBSWorldBody
{
	TWeakObjectPtr<ABSHeroCharacter> Hero;
	bool bPlayer = false;
	bool bSeen = false;
	bool bWasInAir = false;
	/** He glided in the air he is in: a glider's landing has its own dust. */
	bool bGlided = false;
	FVector LastPlace = FVector::ZeroVector;
	/** The fastest he came down in the air he is in, or was in last (cm/s, positive down). */
	float FallSpeed = 0.f;
	double LandedAt = -100.0;
	float LastSpeed = 0.f;
	FVector LastWay = FVector::ForwardVector;
	/** A skid goes on for this long yet, on this ground. */
	float SkidLeft = 0.f;
	/** How long he has gone at a skid's speed without a break: a skid needs a real run before it. */
	float RunSeconds = 0.f;
	/** Where the skid's last mark lies and how many it has laid: a mark is laid by the way he slides, not by the clock. */
	FVector SkidLastMark = FVector::ZeroVector;
	int32 SkidMarks = 0;
	EBSFxSurface SkidSurface = EBSFxSurface::Other;
	FVector SkidWay = FVector::ForwardVector;
	double SkidEndedAt = -100.0;
	/** Water. */
	bool bWasInWater = false;
	float DeepestDip = 0.f;
	float NextWake = 0.f;
	float DripLeft = 0.f;
	float DripFull = 1.f;
	float DripHeight = 60.f;
	float NextDrip = 0.f;
	int32 WaterHint = -1;
	/** When a step or a hoof of his last made rings on water: the water's own timed ring then waits. */
	double WetStepAt = -100.0;
};

/** A TEST'S HAND (BSVfxRiders): a hero the effects' frame test brought into the level, riding round a ring about a point. */
struct FBSWorldCrowdRider
{
	TWeakObjectPtr<ABSHeroCharacter> Hero;
	TWeakObjectPtr<AController> Controller;
	float Radius = 1000.f;
	/** 1 rides round one way, -1 the other. */
	float Turn = 1.f;
	FName MountId;
	bool bCalledMount = false;
};

/** A place that breathes: a row's "stand" part played at a point of the world for as long as it is switched on. */
struct FBSWorldStand
{
	FName Id;
	FName RowId;
	FVector Place = FVector::ZeroVector;
	/** Which way its "forward" is (a spout's direction), degrees of yaw. */
	float Yaw = 0.f;
	float Strength = 1.f;
	/** Beyond this distance from the camera nothing of it is made (cm). */
	float Far = 12000.f;
	bool bOn = true;
	/** Seconds since it came into reach, or was switched on. */
	float Age = 0.f;
	/** 0 to 1: its own fade in and out as it is switched. */
	float Level = 0.f;
	TArray<float> NextEmit;
	/** Where it was looked for and what was found, for the log. */
	FString Found;

	// Where it is, as the places' table gives it: a quest's thing, a placed mesh near the layout's point with a point in
	// the mesh's own centimetres (or the top middle of its box), or a point of the world (two numbers: on the ground there).
	FName Object;
	FName Mesh;
	FVector At = FVector::ZeroVector;
	FVector Offset = FVector::ZeroVector;
	float Up = 0.f;
	bool bHasAt = false;
	bool bOnGround = false;
	bool bTop = false;
	/** The world's state that switches it on (beacon_lit); none: always. */
	FName When;
	FVector Rough = FVector::ZeroVector;
	bool bHasRough = false;
	bool bResolved = false;
	bool bToldMissing = false;
	bool bForcedOn = false;
	bool bForcedOff = false;
	/** A place of a test's own (BSVfxStand): BSVfxStandClear takes it away. */
	bool bTest = false;
	/** How often it was looked for and not found: after a minute of that, once every ten seconds. */
	int32 Looks = 0;
	double NextLook = 0.0;
	/** The yaw of what it was found on; Yaw is added to it. */
	float BaseYaw = 0.f;
	float Light = 1.f;
	float Distance = 0.f;
	float Fade = 1.f;

	// Small life.
	/** Its row plays small life (a layer with "fly"): its pieces are made within Far and counted against the life's budget. */
	bool bLife = false;
	bool bLifeKnown = false;
	/** Made by a finder (its index), taken away by it; -1: a place of the table or a test's. */
	int32 Finder = -1;
	/** The ground under it (a petal comes down on it), and how far its pieces roam instead of the layer's radius (a crown's width); 0: the layer's. */
	float GroundZ = 0.f;
	float Roam = 0.f;
	/** A finder's key for what it stands on (a placed piece), so the same tree keeps its place. */
	int64 Key = 0;

	// Niagara (BSEffectsNiagara.cpp, TickStandFx).
	/** Its row plays Niagara systems here (effects_niagara.json, the moment "stand"): its loose pieces are not thrown. */
	bool bFx = false;
	/** With bFx: its sprites made to be found from far (far_grow, far_from) are still drawn. */
	bool bFxKeepFar = false;
};

/** The Niagara components a standing place plays, kept by the place's id: a place that is taken away, switched off or
 *  out of reach is not seen at the next tick, and its components go back to the pool. */
struct FBSStandFx
{
	FName Id;
	/** Where its place stood when the systems began: a place of the same name elsewhere begins anew. */
	FVector Place = FVector::ZeroVector;
	TArray<TWeakObjectPtr<UNiagaraComponent>> Components;
	/** The placed mesh the systems stand in for, and the pieces of it that were visible near the place and are hidden
	 *  while the systems play (shown again when these go: the record owns them, not the place, which may be gone first). */
	FName Hide;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Hidden;
	double NextHideLook = 0.0;
	/** With no system that plays (none could be begun, or all are gone): when it is tried again. */
	double RetryAt = 0.0;
	/** The alpha last given to the systems. */
	float Alpha = -1.f;
	/** The place's flat sprites made to be found from far are drawn as well (an entry that plays asked for it). */
	bool bKeepFar = false;
	bool bSeen = false;
};

/** What the world's effects did since the level began or the last reset: the numbers a test reads. */
struct FBSWorldCounters
{
	/** Falls of a boot (0) or a mount's foot (1) heard from the sound, by surface; and the puffs and splashes made of them. */
	int32 Heard[2][static_cast<int32>(EBSFxSurface::Count)] = {};
	int32 Made[2][static_cast<int32>(EBSFxSurface::Count)] = {};
	/** Of those made: the ones under somebody else's feet (an AI player's). */
	int32 MadeForOthers = 0;
	/** Falls on ground the sound does not know, taken as the ground the sound plays there (its event's fallback surface). */
	int32 Guessed = 0;
	int32 TooFar = 0;
	int32 TooSlow = 0;
	/** AI players' bursts let go before anything was looked up: over the second's budget, or their share of the pool was full. */
	int32 OverBudget = 0;
	int32 PoolFull = 0;
	/** AI players' hoof falls beyond WorldOneHoofDistance that raised dust under one hoof only. */
	int32 OneHoof = 0;
	int32 Landings = 0;
	/** Of the landings, those that made pieces (a test cannot pass on a landing that showed nothing). */
	int32 LandingsMade = 0;
	int32 Skids = 0;
	/** The scrapes mounts' skids laid on the ground (since 2 Dec 2026 at most SkidMaxMarks a skid, SkidMarkSpacing apart),
	 *  and the skids of those on foot, which leave dust and no mark. */
	int32 SkidMarks = 0;
	int32 Halts = 0;
	int32 Wakes = 0;
	int32 Rings = 0;
	int32 Splashes = 0;
	int32 Drips = 0;
	int32 Bursts = 0;
	/** Pieces the standing places made. */
	int32 StandPieces = 0;
	int32 Motes = 0;
	int32 MotesDropped = 0;
	int32 PeakMotes = 0;
	int32 PeakBodies = 0;
	int32 InShade = 0;
	double TickSeconds = 0.0;
	double PeakTickSeconds = 0.0;
	int32 TickFrames = 0;
	/** What the sound's footfalls and swimming's water events cost the effects (they come outside the effects' own step), and the drawing of the pool's pieces. */
	double EventSeconds = 0.0;
	int32 Events = 0;
	double DrawSeconds = 0.0;
	/** The quads the pool's pieces and the places drew in the last frame, and the most in one frame. */
	int32 QuadsNow = 0;
	int32 PeakQuads = 0;
	/** Small life: pieces made, refused (its budget, a layer's "most", the light it needs), alive now and at most, birds that
	 *  fled from somebody, places its finders made; what its finders and its pieces' steps cost, and the quads it drew last frame. */
	int32 LifeMade = 0;
	int32 LifeRefused = 0;
	int32 LifeNow = 0;
	int32 LifePeak = 0;
	int32 LifeFled = 0;
	int32 LifePlaces = 0;
	int32 LifeQuads = 0;
	double LifeSeconds = 0.0;
};

/** The zone's one wind, read from the flora's parameter collection (MPC_Flora). */
struct FBSWorldWind
{
	FVector Way = FVector(0.906f, 0.423f, 0.f);
	float Strength = 1.f;
	float GustSize = 4500.f;
	float GustSpeed = 0.12f;
	float Calm = 0.35f;
	float HighBoost = 0.8f;
	float HighStartZ = 6000.f;
	float HighEndZ = 15000.f;
	FString Source = TEXT("the flora's defaults");
};

/** For a test (BSVfxLifeProbe): one piece of small life as it was drawn in the last frame. */
struct FBSLifeDrawn
{
	/** Its layer (the probe finds the row by it) and what it was drawn as: its body, its card or its shape. */
	const FBSFxLayer* Layer = nullptr;
	FName Kind;
	FVector Place = FVector::ZeroVector;
	int32 FirstQuad = 0;
	int32 NumQuads = 0;
	float Alpha = 0.f;
	float Size = 0.f;
	/** How steeply the camera saw its wings' plane (degrees), after any tip towards it; -1: not a body (a card, a sprite). */
	float ViewDegrees = -1.f;
	uint8 State = 0;
	/** On small life's own sheet (its look 1 or 2), else on the effects' sheet. */
	bool bLifeSheet = false;
};

/** For a test (BSVfxLifeDebug): switches that take small life's drawing apart, to find what keeps a piece off the screen. */
struct FBSLifeDebug
{
	/** Every piece one loud colour, opaque and whole (no fade, no blink), to be counted in a picture. */
	bool bMarker = false;
	/** Every piece stops where it is, its wings as they are. */
	bool bFreeze = false;
	/** The sheet read from a texture of its full size only, no smaller levels. */
	bool bOneLevel = false;
	/** Every piece drawn this many times its size. */
	float SizeScale = 1.f;
	/** In place of the settings' LifeLeastPixelsScale and LifeLeastViewDegrees, when 0 or more. */
	float LeastScale = -1.f;
	float TiltDegrees = -1.f;
};

/** For a test: a placed mesh the level does not have (a kind of tree not planted yet), put into the one scan by hand. */
struct FBSMeshStandIn
{
	FString Name;
	FBSPlacedPiece Piece;
};

/** Everything the world's effects remember. */
struct FBSWorldFx
{
	TArray<FBSWorldMote> Motes;
	/** The number the last piece made was given (FBSWorldMote::Serial). */
	uint32 MoteSerial = 0;
	TArray<FBSWorldBody> Bodies;
	/** Where each followed hero's body is in Bodies: made again at every refresh (a footfall finds its body without a search). */
	TMap<const AActor*, int32> BodyIndex;
	TArray<FBSWorldStand> Stands;
	/** The Niagara systems that play at places now. */
	TArray<FBSStandFx> StandFx;
	/** AI players' bursts that may still be made this second (AIStepBurstsPerSecond, refilled every frame). */
	float AIBudget = 0.f;
	/** A test's crowd (BSVfxRiders) and the point it rides round. */
	TArray<FBSWorldCrowdRider> Crowd;
	FVector CrowdCentre = FVector::ZeroVector;
	FBSWorldCounters Counters;
	FBSWorldWind Wind;
	/** The sun's way down (a unit vector from the sun to the ground); zero: no sun was found and nothing is in shade. */
	FVector SunWay = FVector::ZeroVector;
	double NextRefresh = 0.0;
	double Now = 0.0;
	bool bBoundSteps = false;
	bool bSetUp = false;
	bool bStandsRead = false;
	/** The rows of a foot on a ground, looked up once: [feet][surface]. */
	FName StepRows[static_cast<int32>(EBSFxFeet::Count)][static_cast<int32>(EBSFxSurface::Count)];
	FName LandRows[static_cast<int32>(EBSFxSurface::Count)];
	FName SkidRows[static_cast<int32>(EBSFxSurface::Count)];
	/** Somebody on foot who stops short: dust, no mark (the rows "halt_"). */
	FName HaltRows[static_cast<int32>(EBSFxSurface::Count)];

	/** Small life: its finders, the bodies it is drawn with, the one scan of placed meshes (the places' too), its switch. */
	TArray<FBSWorldLifeFinder> Finders;
	TMap<FName, FBSFxBody> LifeBodies;
	FBSWorldMeshIndex MeshIndex;
	/** Pieces alive now of each layer that has a "most". */
	TMap<const FBSFxLayer*, int32> LifeOfLayer;
	bool bLifeOn = true;
	bool bBodiesRead = false;

	/** For a test: what small life drew in the last frame, piece by piece (BSVfxLifeProbe), and its switches (BSVfxLifeDebug). */
	TArray<FBSLifeDrawn> LifeDrawn;
	FBSLifeDebug LifeDebug;
	/** For a test: meshes that stand in for kinds the level lacks, and the level whose finders are read on this one. */
	TArray<FBSMeshStandIn> MeshStandIns;
	FString FindersMap;
	/** The screen as the camera sees it this frame: half the view's width over the tangent of half its angle (pixels), its size. */
	float Focal = 0.f;
	FIntPoint ViewSize = FIntPoint::ZeroValue;
};
