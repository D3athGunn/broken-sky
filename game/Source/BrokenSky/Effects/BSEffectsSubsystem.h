#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSCombatTypes.h"
#include "BSEffectsData.h"
#include "BSEffectsSheet.h"
#include "BSEffectsWorld.h"
#include "BSWaterTypes.h"
#include "BSEffectsSubsystem.generated.h"

class ABSCreature;
class ABSHeroCharacter;
struct FBSFootfall;
class UBSCombatComponent;
class UBSCombatSubsystem;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UTexture2D;

/** A small piece in flight. */
struct FBSFxCrumb
{
	FVector Place = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Age = 0.f;
	float Life = 0.3f;
	float Roll = 0.f;
	float Spin = 0.f;
	float SizeScale = 1.f;
};

/** One recorded moment of a strip: a blade's grip and tip, or a flyer's place. */
struct FBSFxColumn
{
	FVector Base = FVector::ZeroVector;
	FVector Tip = FVector::ZeroVector;
	float Born = 0.f;
};

/** What a layer of a playing effect remembers from frame to frame. */
struct FBSFxLayerState
{
	TArray<FBSFxCrumb> Crumbs;
	TArray<FBSFxColumn> Columns;
	FVector Place = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	FVector LastAnchor = FVector::ZeroVector;
	FVector AnchorVelocity = FVector::ZeroVector;
	float NextEmit = 0.f;
	/** A trail takes its next column at this time about the blow. */
	float NextRecord = -1.e9f;
	float Roll = 0.f;
	bool bPlaced = false;
	bool bHasLastAnchor = false;
	/** Where a lifted layer's anchor was when it began: what falls, falls to there. */
	FVector Foot = FVector::ZeroVector;
};

/** Where the two ends of a carried piece are, in the piece's own space. */
struct FBSFxGear
{
	TWeakObjectPtr<UStaticMeshComponent> Piece;
	FVector Grip = FVector::ZeroVector;
	FVector Tip = FVector::ZeroVector;
	FVector Butt = FVector::ZeroVector;
	/** OffFace: the middle of the piece's +X side (a shield's face: the shields stand face +X, shields-001). */
	FVector Face = FVector::ZeroVector;
	bool bLooked = false;
	/** MainTop: which end was the higher one when the effect began (kept, so a glow does not jump ends mid-cast). */
	int32 TopEnd = 0;
};

/** Which way a Niagara system's forward (its X) looks when it begins. */
enum class EBSFxFace : uint8
{
	/** Along the blow: from the source to the target, level. */
	Blow,
	/** As the source stands. */
	Actor,
	/** As the target stands. */
	Target,
	/** Along a flyer's way (a travel). */
	Mover,
	/** The world's own X. */
	None
};

/** One flat picture of a system that stands on the ground, at its largest (the table's "pictures"; ground-001). The
 *  game does not draw with these numbers (Niagara does): it asks with them how far the system reaches (is water under
 *  any of it?) and how much of each picture the ground hides (BSVfxGroundProbe). */
struct FBSFxGroundShape
{
	/** Its middle from the system's: forward and right, centimetres. */
	FVector2f Offset = FVector2f::ZeroVector;
	/** Half its length (along its own forward) and half its width, centimetres. */
	FVector2f Half = FVector2f(50.f, 50.f);
	/** Above zero: both halves are the moment's radius (User.Radius) times this. */
	float RadiusTimes = 0.f;
	/** Its turn about the ground's up, degrees. */
	float Yaw = 0.f;
	/** Only a band is drawn: SM_VFX_Ring's, from 0.7 of the half out to its edge. */
	bool bRing = false;
};

/** One Niagara system of a row's moment (a row of effects_niagara.json). */
struct FBSFxNiagaraEntry
{
	FName Row;
	EBSFxMoment Moment = EBSFxMoment::Impact;
	UNiagaraSystem* System = nullptr;   // kept alive by UBSEffectsSubsystem::NiagaraSystems
	FBSFxAnchor Anchor;
	EBSFxFace Face = EBSFxFace::Blow;
	/** It goes with its anchor every frame (a circle under a caster who is pushed, a glow at a staff). */
	bool bFollow = false;
	/** It stands on the ground under its anchor. Its flat pictures are projected onto the ground (ground-001: decals,
	 *  BSEffectsGround.cpp), so the system itself stands level; on water it lies on the surface, its pictures drawn flat. */
	bool bGround = false;
	/** ground-001, one colour for a skill: a shared row (a state, the critical hit) has this system for the skills of
	 *  this colour family (the table's "tint"); none: the row's own. See BeginNiagara and TintOf. */
	FName Tint;
	/** Its flat pictures (ground systems only), and whether the system on the disk projects them (it has User.Decal). */
	TArray<FBSFxGroundShape> Pictures;
	bool bProjects = false;
	/** Its User.End is the target's place, every frame (a beam, a line of aim). */
	bool bEnd = false;
	/** A critical or a last blow makes it bigger (the instance's strength scales the component). */
	bool bStrengthScales = true;
	/** Seconds about the moment's zero at which it begins (a swing's zero is its blow: below zero is before the blow). */
	float At = 0.f;
	/** A one-shot's whole length, its last particle included. */
	float Seconds = 1.f;
	/** A lasting one goes on this long after it is told to end, fading (User.Alpha), and comes in over FadeIn. */
	float Fade = 0.6f;
	/** Seconds its last particles need after it ended, when that is longer than the fade (particles the game cannot fade). */
	float Drain = 0.f;
	float FadeIn = 0.12f;
	float Scale = 1.f;
	/** Centimetres above its place, along the ground's own up. */
	float Lift = 0.f;
	/** Degrees about its forward for each further blow of the skill (Twin Cut's second cut crosses the first). */
	float RollStep = 0.f;
	/** How much larger it is far from the camera: 0 not at all, 1 twice the size at NiagaraFarEnd (the table's far_scale). */
	float FarScale = 0.f;
	// A standing place's (the moment "stand": a fire, a fountain's water; BSEffectsNiagara.cpp, TickStandFx).
	/** The placed mesh it stands in for, hidden while the place's systems play (a fountain's still threads of water). */
	FName Hide;
	/** The row's sprites that are made to be found from far (a layer with far_grow or far_from) are drawn as well. */
	bool bKeepFar = false;
	/** Only for a place of the table: one the game's code adds brings its own (the New Hero stage's braziers have their light). */
	bool bPlacedOnly = false;
	/** It is played once for each of these turns about the place's up (degrees from the place's own forward), its offset
	 *  turned with it: the five threads round a fountain's bowl. None: once, as the place faces. */
	TArray<float> Turns;
	/** Each copy begins up to this many seconds into its own run, a different way for every place and turn: two
	 *  braziers side by side never burn in step, and a fire that comes into reach is already burning. */
	float Ahead = 0.f;
};

/** A Niagara component that plays for an instance, by the instance's serial. */
struct FBSFxNiagaraLive
{
	int32 Serial = 0;
	TWeakObjectPtr<UNiagaraComponent> Component;
};

struct FBSFxNiagaraCounters
{
	int32 Spawned = 0;
	int32 Culled = 0;
	int32 PeakLive = 0;
	/** The most components that were still playing at once: what Niagara's scalability shut after its start (too many alive at this effects quality) is live but plays no more. */
	int32 PeakPlaying = 0;
};

/** One moment of one skill, playing. */
struct FBSFxInstance
{
	enum { MaxFx = 4 };
	/** Its Niagara systems, if the row has any for this moment: then no flat picture of it is drawn. */
	TArray<int32, TInlineAllocator<MaxFx>> FxEntries;
	TArray<TWeakObjectPtr<UNiagaraComponent>, TInlineAllocator<MaxFx>> Fx;
	uint8 FxBegun = 0;
	/** For a system that follows a unit on the ground: where its anchor stood when the ground under it was last found, and what was found. */
	TArray<FVector, TInlineAllocator<MaxFx>> FxAnchor;
	TArray<FVector, TInlineAllocator<MaxFx>> FxGround;
	TArray<FVector, TInlineAllocator<MaxFx>> FxNormal;
	/** A bit for each system, how its flat pictures are drawn where it stands: flat on a surface (water, or the old
	 *  way), projected onto the ground, or both (the water's edge). */
	uint8 FxFlat = 0;
	uint8 FxDecal = 0;
	/** The scale each system was begun with (its entry's, a blow's strength, the growth far from the camera): the ground
	 *  mode sets the component's own scale by it (SetGroundMode). */
	TArray<float, TInlineAllocator<MaxFx>> FxScale;
	/** How far each system's projection reaches above and below its ground point, centimetres: as far as the ground
	 *  found under its pictures asks (GroundDepth), asked with the ground itself. */
	TArray<float, TInlineAllocator<MaxFx>> FxDepth;
	/** The depth each system's component was last TOLD (User.Depth): what a new depth is compared with, so that many
	 *  small changes cannot add up unsent (the judge's second read). */
	TArray<float, TInlineAllocator<MaxFx>> FxSent;
	bool bFxEnded = false;
	/** A circle's radius on the ground, centimetres (User.Radius); 0 when the moment has none. */
	float Radius = 0.f;
	/** How long the moment is known to last when it begins (a cast's seconds, a circle's): User.Duration. 0: not known. */
	float Duration = 0.f;
	int32 Serial = 0;
	const FBSFxRow* Row = nullptr;
	/** The colour family it was begun for (BeginTinted): of the row's systems, those made for that family play. */
	FName Tint;
	EBSFxMoment Moment = EBSFxMoment::Impact;
	TWeakObjectPtr<UBSCombatComponent> Source;
	TWeakObjectPtr<UBSCombatComponent> Target;
	TWeakObjectPtr<AActor> Mover;
	/** Where the target is when there is no unit to ask (an effect played by hand at a point). */
	FVector TargetPlace = FVector::ZeroVector;
	bool bHasTargetPlace = false;
	/** The way the blow goes: from the source to the target, level. */
	FVector Blow = FVector::ForwardVector;
	float Age = 0.f;
	/** The part's own zero, seconds after it began: a swing's is its blow. */
	float Zero = 0.f;
	/** A one-shot is over at this age. */
	float TotalLife = 0.f;
	/** It lasts until it is told to end (a cast, a flight, a tell, a charge). */
	bool bLasting = false;
	bool bEnding = false;
	float EndAge = 0.f;
	bool bPlayers = false;
	/** 1, or 0.5 far from the camera: the share of its small pieces it makes. */
	float Detail = 1.f;
	float Strength = 1.f;
	FRandomStream Random;
	TArray<FBSFxLayerState> States;
	FBSFxGear MainGear;
	FBSFxGear OffGear;
	/** A flyer as it is seen: combat's own straight line, begun at the hand and arced. */
	FVector MoverPlace = FVector::ZeroVector;
	FVector MoverWay = FVector::ForwardVector;
	FVector MoverStartOffset = FVector::ZeroVector;
	float MoverStartDistance = 0.f;
	/** Where it was last seen, for the cap (the farthest goes first). */
	FVector Place = FVector::ZeroVector;
	int32 QuadsThisFrame = 0;
	/** Which blow of its skill this is, from 0 (Twin Cut's second cut crosses its first). */
	int32 HitIndex = 0;
	/** A flyer of the effects' own, with no dart of combat's under it: from, to, how long. */
	bool bFree = false;
	FVector FreeFrom = FVector::ZeroVector;
	FVector FreeTo = FVector::ZeroVector;
	float FreeSeconds = 0.f;
};

/** Something to play at a place once this frame's effects have been stepped. */
struct FBSFxDeferred
{
	FName RowId;
	FVector Place = FVector::ZeroVector;
	float Strength = 1.f;
};

/** What a unit was last seen to be under (a guard, a shell, a stun, a root, a slow), and which blow of its skill is next. */
struct FBSHandLight
{
	FBSFxGear Gear;
	FName Item;
	FName Socket;
	FLinearColor Tint = FLinearColor::White;
	int32 Tier = 0;
	bool bShield = false;
	double SampleTime = -100.;
	FVector LastTip = FVector::ZeroVector;
	struct FTrace
	{
		FVector Point;
		double At;
	};
	TArray<FTrace> Trace;
};

struct FBSFxUnitWatch
{
	FBSHandLight MainLight, OffLight;
	double NextMarksAt = -1.;
	TArray<FBSCombatStatusView> Marks;
	FName ActiveSkill;
	double ReleaseAt = -100.;
	double StrikeAt = -100.;
	double BlockAt = -100.;
	double ImpactAt = -100.;
	float WindSeconds = 0.f;
	bool bSignature = false;
	bool bWinding = false;
	float ImpactWeight = 0.f;
	FVector ImpactDirection = FVector::ZeroVector;
	FLinearColor ImpactColour = FLinearColor::White;
	uint8 Bits = 0;
	float Absorb = 0.f;
	float WardSeconds = 0.f;
	/** How long the shell had to run when it was laid: one that ends sooner was broken. */
	float WardTotal = 0.f;
	FName HitSkill;
	int32 HitCount = 0;
	double LootAt = -100.0;
	/** The skills that last struck or healed this unit, and when, the newest first: what it is under after such a blow
	 *  takes that skill's colour. Three: two blows that land in one frame must not hide the one that laid the state. */
	enum { MaxStruck = 3 };
	FName StruckBy[MaxStruck];
	double StruckAt[MaxStruck] = { -100.0, -100.0, -100.0 };
	/** When each state began (as StateRows has them): a blow that is heard a moment after its state colours it still. */
	double StateAt[5] = { -100.0, -100.0, -100.0, -100.0, -100.0 };
	/** When this unit last began a skill of its own (HitSkill is that skill). */
	double OwnAt = -100.0;
	/** The colour family each state's effect was begun with (as StateRows has them), for its blows and its end. */
	FName StateTint[5];
};

/** A hero who used a skill that carries him (a charge, a dash, a leap): his row's rush part plays while he is carried. */
struct FBSFxDashWatch
{
	TWeakObjectPtr<UBSCombatComponent> Unit;
	FName RowId;
	float Left = 0.6f;
	bool bBegun = false;
};

/** A fan of flyers that is about to leave: when it has, the ones combat sent at nobody are added. */
struct FBSFxFan
{
	TWeakObjectPtr<UBSCombatComponent> Unit;
	FName RowId;
	float Wait = 0.f;
};

/** A body whose animation is held for a moment, and its recoil. */
struct FBSFxHold
{
	TWeakObjectPtr<USkeletalMeshComponent> Body;
	float Left = 0.f;
	float SavedRate = 1.f;
	bool bRateHeld = false;
	bool bRecoil = false;
	FVector RecoilWay = FVector::ZeroVector;
	float RecoilAge = 0.f;
	FVector Applied = FVector::ZeroVector;
};

/** How many of what, since the level began or the last reset: the numbers a test reads. */
struct FBSFxCounters
{
	int32 Played[static_cast<int32>(EBSFxMoment::Count)] = {};
	int32 PlayedTotal = 0;
	int32 DroppedByCap = 0;
	int32 SkippedFar = 0;
	int32 NoRow = 0;
	int32 Holds = 0;
	int32 Shakes = 0;
	int32 PeakLive = 0;
	/** What the effects' own step costs on the game thread: the sum over the frames counted, and the worst frame. */
	double TickSeconds = 0.0;
	double PeakTickSeconds = 0.0;
	int32 TickFrames = 0;
};

/**
 * The skills' effects, the hold of a blow and the camera's tremble: the task's "skills that hit", without the sound.
 *
 * It listens to combat (a unit begins a cast or a swing, an arrow or a bolt leaves, a blow lands, a creature shows
 * what is coming and charges) and plays what the skill's row of Content/BrokenSky/Data/effects.json says for that
 * moment. Everything it draws is quads on one sheet (FBSEffectsSheet): one mesh, one material, one texture, one
 * draw, with a cap on live effects (the farthest goes first, the player's own last). It changes nothing in combat.
 *
 *   BSVfx 0|1            everything off or on (for a same-fight comparison)
 *   BSVfxStats [1]       one line of counters (1 clears them after)
 *   BSVfxParticles       the Niagara components playing now, their emitters and live particles (fx-polish-001)
 *   BSVfxPlay <row> <moment> [forward cm]   a moment of a row by hand, at the player or his target
 *   more in BSEffectsCheats.h
 */
UCLASS()
class BROKENSKY_API UBSEffectsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSEffectsSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ------------------------------------------------------------------ the player's switches (the settings window)

	/** The camera trembles at the player's heavy blows and at blows he takes. Kept per machine. */
	UFUNCTION(BlueprintPure, Category = "Effects")
	static bool IsCameraShakeOn();

	UFUNCTION(BlueprintCallable, Category = "Effects")
	static void SetCameraShakeOn(bool bOn);

	/** A blow holds the two bodies for a moment. Kept per machine. */
	UFUNCTION(BlueprintPure, Category = "Effects")
	static bool IsHitHoldOn();

	UFUNCTION(BlueprintCallable, Category = "Effects")
	static void SetHitHoldOn(bool bOn);

	/** Write the two switches to GameUserSettings.ini. */
	UFUNCTION(BlueprintCallable, Category = "Effects")
	static void SaveUserSettings();

	// ------------------------------------------------------------------ playing

	/**
	 * Play one moment of a row: for combat's events this class calls it itself; quests, the world and tests may too.
	 * Target may be none if TargetPlace is given. A lasting moment (cast, travel, tell, rush) played by hand ends
	 * after Seconds. False if nothing was begun (no such row or part, too far, over the cap, effects off).
	 * Tint: the colour family whose systems play (a state laid by a skill of another colour); none: the row's own.
	 */
	bool PlayMoment(FName RowId, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, const FVector* TargetPlace = nullptr, float Seconds = 1.f, float Strength = 1.f,
		FName Tint = NAME_None);

	/** Does the row have Niagara systems made for this colour family at this moment? */
	bool HasNiagaraTint(const FBSFxRow* Row, EBSFxMoment Moment, FName Tint) const;

	/** A row's impact part at a place of the world, with nobody: dust where a glider lands, a splash, a quest's thing. Strength scales its sizes. */
	bool PlayAt(FName RowId, const FVector& Place, float Strength = 1.f);
	/** For a test's measure: the newest effect of this row and moment from this unit that shows on this machine by now (its
	 *  first system has been spawned, or its flat pictures' zero has come): where it stands and its number (a new one has a
	 *  higher number). False while none of them shows. */
	bool FindShown(FName RowId, EBSFxMoment Moment, const UBSCombatComponent* Source, FVector& OutPlace, int32& OutSerial) const;
	/** How far a projection that stands at Place must reach above and below it to lie on all the ground within Reach:
	 *  the ground is walked outwards from the place along eight ways, each step no steeper than a slope a ring can lie
	 *  on, so a flight of stairs is followed to the ring's edge and a floor or a bridge over the place is never reached.
	 *  Centimetres to each side (half the box's depth). Public for a decal that a system places by itself (the
	 *  demon's cracks, demon-001): every picture on the ground takes its depth from here. */
	float GroundDepth(const FVector& Place, float Reach) const;

	// ---- ground-001's tests (BSEffectsGround.cpp) ----
	/** A skill's circle on the ground by hand, as HandleGroundEffect begins it (BSVfxCircle). */
	bool PlayGroundCircle(UBSCombatComponent* Source, FName RowId, const FVector& Place, float Radius, float Seconds);
	/** The probe on or off: while it is on, every ground system that begins and every picture of the sheet on the
	 *  ground writes how much of it the ground hides, drawn the old way (one tilted plane) and projected. */
	void SetGroundProbe(bool bOn);
	/** What the probe saw since it was switched on: how many, the means and the worst. */
	FString DescribeGroundProbe() const;
	/** The probe's sums, for a test's check: how many were measured, the mean share hidden before and after, the worst
	 *  after, and the most of one picture that the rule "not up a wall" left off ground steeper than 60 degrees. */
	void GetGroundProbe(int32& OutCount, float& OutBefore, float& OutAfter, float& OutWorstAfter, float& OutWorstWall) const;
	/** How many pictures were projected last frame, and how many characters are kept free of decals (BSVfxGroundMode). */
	FString DescribeGroundPictures() const;
	/** What a walk of the ground costs under a point (BSVfxGroundWalk): Count walks for a picture that reaches Reach
	 *  centimetres, none shared; the words say the looks at the ground and the microseconds of one walk. */
	FString TimeGroundWalk(const FVector& Near, float Reach, int32 Count) const;

	/**
	 * The water's small effects: Kind is "enter" (a splash), "leave" (drips), "stroke" (a swirl) or "ripple" (a ring);
	 * Location is on the surface, Strength 0 to 1 as swimming's FBSWaterReport gives it. Bound to
	 * UBSMoveSubsystem::OnWaterEvent (Enter, MountLeft, Leave, Stroke, Ripple).
	 */
	void PlayWater(FName Kind, const FVector& Location, float Strength);

	// ------------------------------------------------------------------ the world's own small effects (BSEffectsWorld.cpp)

	/**
	 * A row's impact part as loose pieces of the world's own pool, which no skill's effect shares: dust, a splash, a
	 * ring. Way: the way the body goes that raised it (what "behind" and "away" mean; a piece with "heading" lies along
	 * it). Carry: what carries the pieces that ask for it (a stream's current). The number of pieces made; 0 when the
	 * row is not there, the place is too far from the camera or effects are off.
	 */
	int32 WorldBurst(FName RowId, const FVector& Place, const FVector& Way, float Strength = 1.f, bool bPlayers = false, const FVector& Carry = FVector::ZeroVector, float Light = -1.f);

	/** One line of the world's counters; a counter by its name (hoof.dirt, heard.hoof.stone, landings, wakes, rings, ...), -1 for a name it does not know. */
	FString DescribeWorld() const;
	int32 WorldCount(const FString& What) const;
	void ResetWorldStats();

	/** The zone's wind at a place now, cm/s (the flora's own gusts). */
	FVector WindAt(const FVector& Place) const;

	/** The places that breathe, in a line. A place switched by hand: How 1 on, 0 off, -1 as the world says; no id: all of them. The number changed. */
	FString DescribeStands() const;
	int32 SwitchStand(FName Id, int32 How);

	/** A place of a test's own: a row's "stand" part at a point, seen from Far centimetres. False for a row that is not there. */
	bool AddStand(FName Id, FName RowId, const FVector& Place, float Yaw = 0.f, float Far = 12000.f, float Strength = 1.f);

	/** Every place a test made (AddStand) goes; the level's own stay. The number taken away. */
	int32 ClearTestStands();

	/**
	 * A TEST'S HAND, for the frame with a crowd: Count heroes of the player's own kind come into the level in rings round
	 * the player's feet (from 6 m out to Radius), each on a mount (MountIds in turn), and ride round at a gallop until
	 * EndCrowd. The number that came.
	 */
	int32 StartCrowd(int32 Count, float Radius, const TArray<FName>& MountIds);
	void EndCrowd();
	FString DescribeCrowd() const;

	/** For whoever writes the places' table: the high points of a placed mesh, in its own centimetres (an uncooked game only). */
	FString ProbeMesh(FName MeshName, float CellSize = 50.f) const;

	/** Small life (BSEffectsLife.cpp): its finders and what they found, the pieces alive by row, the bodies, its cost. */
	FString DescribeLife() const;
	/** For a test: the living pieces of small life one by one, where they are against the camera. */
	FString DescribeLifeWhere(int32 Count) const;
	/** Small life on or off (for the frame's cost with and without); off takes away every living piece of it. */
	void SetLifeOn(bool bOn);
	bool IsLifeOn() const { return WorldFx.bLifeOn; }
	/**
	 * For a test: every piece of small life drawn in the last frame, one line each: where it is on the screen (pixels, as
	 * the player's camera projects the corners of its quads), how big (its box and the area its quads cover), its alpha,
	 * how steeply its wings were seen, and what stands between it and the camera. Label names the picture taken with it.
	 */
	FString ProbeLife(const FString& Label, int32 Count) const;
	/** For a test: a switch of small life's drawing (marker, freeze, onelevel, size, least, tilt) and its value. */
	FString SetLifeDebug(const FString& What, float Value);
	/** For a test: a placed mesh of this name at Foot, its top Top over it and HalfWidth wide, as if the level had it. */
	FString AddMeshStandIn(const FString& Name, const FVector& Foot, float Top, float HalfWidth);
	/** For a test: small life's finders of another level (its name or a part of it) read on this one. */
	FString ReadFindersOf(const FString& Map);

	/** For a test: what the world's effects take the ground at a hero's feet to be (the surface, sun or shade, the water and its current, the wind). */
	FString DescribeGround(const ACharacter* Hero) const;

	/** Hold a unit's animation for Seconds (it is scaled and capped by the settings). RecoilWay: push its body that way and let it spring back; zero for none. */
	void HoldUnit(UBSCombatComponent* Unit, float Seconds, const FVector& RecoilWay = FVector::ZeroVector);

	/** Tremble the player's camera; nothing if he switched it off. */
	void ShakeCamera(EBSFxShake Level, float Scale = 1.f);

	void SetEnabled(bool bOn);
	bool IsEnabled() const { return bEnabled; }
	/** A measure's switch (BSVfxRowsOff): rows whose id begins with these letters are not played. The colour sheets
	 *  measure a class's skill with the creatures' abilities (ab_) left out, so that a boar's own warning under the
	 *  hero is not read as a second colour of the hero's skill. Empty: every row plays. */
	void SetRowsOff(const FString& Prefix) { RowsOff = Prefix; }
	const FString& GetRowsOff() const { return RowsOff; }
	void SetLogEvents(bool bOn) { bLogEvents = bOn; }

	/** One line of counters for the log. */
	FString DescribeStats() const;

	/** The skills' effects in Niagara (BSEffectsNiagara.cpp): on or off (off: the flat pictures play, as before 1 Dec 2026). */
	bool IsNiagaraOn() const { return bNiagara; }
	void SetNiagara(bool bOn);
	FString DescribeNiagara() const;

	/** For the cost test: so many units near the player (heroes first) cast every skill in turn, one every CycleSeconds each,
	 *  for Seconds: gathering at the caster, then the release, a flyer to a point ahead and its impact, or the blow and
	 *  its impact for a skill that throws nothing. No damage is done; only the effects play. 0 casters stops it. */
	int32 StartCasters(int32 Count, float Seconds, float CycleSeconds, FName OnlyPalette = NAME_None);
	void ResetStats();

	/** Read effects.json and the sheet again (a test after the tool wrote them). */
	void Reload();

	FBSEffectsData& GetData();
	const FBSEffectsAtlas& GetAtlas() const { return Atlas; }
	int32 GetLiveCount() const { return Instances.Num(); }
	const FString& GetMaterialSource() const { return MaterialSource; }

	/** For a test: where the ends of what the player's hero carries are, in words. */
	FString DescribeGear(UBSCombatComponent* Unit);

private:
	UFUNCTION()
	void HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds);

	UFUNCTION()
	void HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted);

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);

	UFUNCTION()
	void HandleMiss(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, EBSMissKind Kind);

	UFUNCTION()
	void HandleGroundEffect(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds);

	UFUNCTION()
	void HandleLoot(UBSCombatComponent* Unit, FName ItemId, int32 Count);

	UFUNCTION()
	void HandleThingUsed(FName ObjectId, int32 Point);

	UFUNCTION()
	void HandleQuestCompleted(FName QuestId);

	UFUNCTION()
	void HandleProjectile(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile);

	UFUNCTION()
	void HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);

	UFUNCTION()
	void HandleUnitDied(UBSCombatComponent* Unit, UBSCombatComponent* Killer);

	UFUNCTION()
	void HandleExperience(UBSCombatComponent* Unit, int32 Amount, int32 Experience, int32 Level);

	void BindCombat(UBSCombatSubsystem* Combat);

	void Setup();
	void BindUnits(float DeltaTime);
	/** The quests and the movement (a glider's landing, the water), once each is there. */
	void BindWorld();
	void WatchRushes();
	void WatchStates(const TArray<UBSCombatComponent*>& Units, float DeltaTime);
	/** A skill struck or healed this unit: remembered for the colour of what it is under after it (WatchStates). */
	void NoteStruck(UBSCombatComponent* Target, FName SkillId);
	void WatchDashes(float DeltaTime);
	void TickFans(float DeltaTime);
	int32 HitsOf(const UBSCombatComponent* Unit, FName SkillId) const;
	/** The skill a hero used, from his own list (class, tree and race) or else his class's. */
	const FBSSkillSpec* SkillOf(const UBSCombatComponent* Unit, FName SkillId) const;
	void TickHolds(float DeltaTime);
	void Contact(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, bool bKilled, bool bCritical, bool bLast);
	void DrawCombatFeedback();
	void DrawCast(UBSCombatComponent* Unit, const FBSFxUnitWatch& Watch, const FVector& Hand, double Now);
	void DrawCombatGear(UBSCombatComponent* Unit, FBSFxUnitWatch& Watch, double Now, FVector& OutHand);
	void FrameCast(UBSCombatComponent* Unit, FName SkillId);
	FLinearColor CombatColour(FName SkillId) const;
	void ReleaseHolds();

	FBSFxInstance* Begin(const FBSFxRow* Row, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, const FVector* TargetPlace);
	/** The same for a shared row, in a skill's colour family: of the row's systems, those made for that family play
	 *  (ground-001: one colour through every part of a skill, the state it lays and its critical hit included). */
	FBSFxInstance* BeginTinted(const FBSFxRow* Row, EBSFxMoment Moment, UBSCombatComponent* Source, UBSCombatComponent* Target, FName Tint);
	/** A skill's colour family from the table's "colours"; none when the skill has none. */
	FName TintOf(FName SkillId) const;
	/** Does this skill lay this state (the bit as WatchStates has them)? */
	bool GivesState(FName SkillId, uint8 Bit) const;
	FBSFxInstance* FindLasting(const UBSCombatComponent* Source, FName RowId, EBSFxMoment Moment);
	void End(FBSFxInstance& Instance);
	/** One step of an instance; false when it is over. Pass 0 draws what lies on the ground, pass 1 the rest. */
	bool Advance(FBSFxInstance& Instance, float DeltaTime);
	// Niagara (BSEffectsNiagara.cpp)
	void LoadNiagara(bool bEvenIfOff = false);
	bool HasNiagara(const FBSFxRow* Row, EBSFxMoment Moment) const;
	/** The row has something for this moment: flat pictures or a Niagara system. */
	bool HasMoment(const FBSFxRow* Row, EBSFxMoment Moment) const;
	void BeginNiagara(FBSFxInstance& Instance);
	bool AdvanceNiagara(FBSFxInstance& Instance, float DeltaTime);
	bool PlaceNiagara(FBSFxInstance& Instance, const FBSFxNiagaraEntry& Entry, FVector& OutPlace, FQuat& OutTurn, int32 Slot = INDEX_NONE, bool* bOutFlat = nullptr, bool* bOutDecal = nullptr,
		float* OutDepth = nullptr);
	/** Components whose instance is gone finish and go back to the pool. */
	void SweepNiagara();
	void WarmNiagara();
	void TickCasters(float DeltaTime);
	/** Mixed aiming, stage 2 (task skills-001): a thin ring under the soft target, and a ring where a held circle would fall. */
	void TickAimRings();
	void ReleaseAllNiagara();
	/** A standing place whose row has Niagara systems for its "stand": they are begun, faded with the place and kept where it is. */
	bool TickStandFx(FBSWorldStand& Stand, const FBSFxRow& Row);
	/** The systems of places that did not play this frame (out of reach, switched off, taken away) go back to the pool. */
	void SweepStandFx(bool bAll = false);
	/** One place's systems go back to the pool, and the mesh they stood in for is shown again. */
	void ReleaseStandFx(FBSStandFx& Fx);
	void Draw(FBSFxInstance& Instance, int32 Pass);
	void DrawLayer(FBSFxInstance& Instance, const FBSFxLayer& Layer, FBSFxLayerState& State, int32 Pass);
	void StepCrumbs(FBSFxInstance& Instance, const FBSFxLayer& Layer, FBSFxLayerState& State, float Local, float DeltaTime, bool bAlive);

	bool ResolveAnchor(FBSFxInstance& Instance, const FBSFxAnchor& Anchor, FVector& OutPlace);
	bool ResolveGear(FBSFxInstance& Instance, UBSCombatComponent* Unit, bool bMain, EBSFxPoint Point, FVector& OutPlace);
	bool ResolveGearPoint(FBSFxGear& Gear, UBSCombatComponent* Unit, bool bMain, EBSFxPoint Point, FVector& OutPlace);
	bool FindGround(const FVector& Near, FVector& OutPlace, FVector& OutNormal) const;

	// ---- What lies on the ground (ground-001, BSEffectsGround.cpp) ----
	// Every flat picture under or round a unit is PROJECTED onto the ground (a deferred decal), so it follows the
	// road's ruts, a slope, steps, a bridge and a rock; one flat plane cut through them and half the ring was gone.
	// On water the picture is drawn flat on the surface (water takes no decal). Characters take no decal.
	/** The ground a picture lies on near a point, and how it is drawn there: the standing ground (projected), the
	 *  water's surface where water covers all it reaches (flat), or the surface with both where it reaches from water
	 *  onto a bank. Reach: how far its pictures go from the point, centimetres. */
	bool FindGroundSpot(const FVector& Near, float Reach, FVector& OutPlace, FVector& OutNormal, bool& bOutFlat, bool& bOutDecal, float& OutDepth) const;
	bool FindGroundSpotAs(bool bOld, const FVector& Near, float Reach, FVector& OutPlace, FVector& OutNormal, bool& bOutFlat, bool& bOutDecal, float& OutDepth) const;
	/** Is everything on the ground drawn the old way now (bs.fx.GroundOld, for the pictures of before)? */
	bool GroundDrawnOld() const;
	/** The walk itself, not shared: how far above or below Place the ground within Reach was found (never less than
	 *  the depth every projection holds whole), centimetres; OutLooks: how many times it looked at the ground. */
	double WalkGroundDepth(const FVector& Place, float Reach, int32* OutLooks = nullptr) const;
	/** Does a picture that stands in water (its surface at SurfaceZ) reach a bank within Reach of Middle? */
	bool GroundReachesBank(const FVector& Middle, float Reach, double SurfaceZ) const;
	/** How far an entry's pictures reach from its middle, for a moment's radius. */
	static float GroundReach(const FBSFxNiagaraEntry& Entry, float Radius, float Scale);
	/** Tell a ground system how its flat pictures are drawn: projected (decals; they take Scale as User.Size and reach
	 *  Depth above and below, User.Depth), flat meshes, or both. Scale is the scale the system was begun with; the
	 *  component's own scale is set here. */
	void SetGroundMode(UNiagaraComponent* Component, bool bFlat, bool bDecal, float Scale, float Depth) const;
	/** A flat picture of the sheet on the ground: asked for this frame, drawn by FlushGroundPictures. LargestHalf, Key
	 *  (the instance and its layer) and What are for the probe: each picture is measured once, at its largest. */
	void AddGroundPicture(const FVector& Place, const FVector& Normal, float HalfSize, float Turn, const FBSFxCell& Cell, const FBSFxStyle& Style, float LargestHalf = 0.f, int32 Key = 0, const FString* What = nullptr,
		float Aspect = 1.f);
	void FlushGroundPictures();
	void SetupGround();
	void ShutdownGround();
	void TickGroundFigures(float DeltaTime);
	void NoteGroundFigure(AActor* Actor);
	/** Tells every part of a character, and of what is attached to it, to take no decal; how many parts it has. */
	static int32 TakeNoDecals(AActor* Figure, TArray<AActor*>& Attached);
	/** How a picture was really drawn projected, for the probe. */
	struct FBSFxGroundDrawn
	{
		/** The ground point, or the water's surface, it stands at (not lifted). */
		FVector Place = FVector::ZeroVector;
		/** Flat on a water's surface, projected, or both. */
		bool bFlat = false;
		bool bDecal = true;
		/** How far the projection's box reaches above and below its middle, centimetres. */
		float Depth = 0.f;
		/** How far over Place the flat picture is drawn, and the projection's middle. */
		float FlatLift = 0.f;
		float DecalLift = 0.f;
	};
	/** The probe: how much of these pictures the ground hides at this place, drawn the old way (lifted by Lift) and
	 *  projected. Drawn: the projected way as the game drew it; null while the old way is drawn, and the probe then
	 *  works out what the projected way would be. */
	void ProbeGround(const FString& What, const FVector& Anchor, const FVector& Forward, TConstArrayView<FBSFxGroundShape> Pictures, float Scale, float Radius, float Lift, float OldFade,
		const FBSFxGroundDrawn* Drawn = nullptr);
	FBSFxStyle MakeStyle(const FBSFxInstance& Instance, const FBSFxLayer& Layer, float Alpha, float Erode) const;
	float HitMomentOf(const UBSCombatComponent* Unit, FName SkillId, float CastSeconds) const;
	void Note(const FString& Text) const;

	// --- BSEffectsWorld.cpp
	void SetupWorld();
	void BindFootfalls();
	void HandleFootfall(const FBSFootfall& Fall);
	void HandleWater(const FBSWaterReport& Report);
	void TickWorld(float DeltaTime);
	void TickStands(float DeltaTime);
	void ReadStands();
	bool ResolveStand(FBSWorldStand& Stand);
	void DrawStands(int32 Pass);
	void AddUpright(const FVector& Centre, float HalfWidth, float HalfHeight, const FBSFxCell& Cell, const FBSFxStyle& Style);
	void RefreshBodies();
	/** The followed body of a hero, found through the index; none when he is not followed. */
	FBSWorldBody* FindBody(const AActor* Hero);
	void UpdateBody(FBSWorldBody& Body, float DeltaTime);
	/** An AI player's burst may be made: the second's budget and the AI's share of the pool. False: let it go (counted), before anything is looked up. */
	bool TakeAIBudget(int32 Bursts);
	void TickCrowd(float DeltaTime);
	int32 CountRiders() const;
	void StepMotes(float DeltaTime);
	void DrawMotes(int32 Pass);
	FBSWorldMote* NewMote(bool bPlayers);
	/** From: the place that throws it (small life takes its home, ground, roam and far from it). */
	int32 SpawnLayer(const FBSFxRow& Row, const FBSFxLayer& Layer, const FVector& Place, const FVector& Way, float Strength, float Detail, bool bPlayers, const FVector& Carry, float Light, float Fade,
		const FBSWorldStand* From = nullptr);

	// --- BSEffectsLife.cpp
	void ReadBodies();
	/** The index of a name (or a name's start) in the one scan of placed meshes; asked before the scan is made. */
	int32 WantMesh(const FString& NameOrStart);
	void BuildMeshIndex();
	void TickLife(float DeltaTime);
	/** May a piece of this life layer be made now (its budget, its layer's "most")? Counted when not. */
	bool LifeAllowed(const FBSFxLayer& Layer);
	/** A new piece of small life: where it begins and how it means to move. */
	void BeginLife(FBSWorldMote& Mote, const FBSFxLayer& Layer, const FVector& Way, const FBSWorldStand* From, int32 InBurst, const FVector& BurstWay, float BurstSide, float BurstHeight);
	void StepLife(FBSWorldMote& Mote, const FBSFxLayer& Layer, float DeltaTime);
	/** Draws a piece of small life (its far limit and blink go into Style, its least size on the screen into Size); false when
	 *  the pool's own drawing draws it as a plain quad. */
	bool DrawLife(const FBSWorldMote& Mote, const FBSFxLayer& Layer, FBSFxStyle& Style, float& Size);
	/** For a test: what a piece of small life drew this frame (BSVfxLifeProbe reads it). */
	void NoteLifeDrawn(const FBSWorldMote& Mote, int32 FirstQuad, int32 NumQuads, float Alpha, float Size, float ViewDegrees, bool bLifeSheet);
	bool IsInShade(const FVector& Place) const;
	/** In the shadow of a tree's crown (the one scan's trees, the crowns as balls): shade the sun's line cannot find where leaves have no collision. */
	bool IsInCrownShadow(const FVector& Place) const;
	EBSFxSurface SurfaceAt(const FVector& Feet, const AActor* Ignore, bool bMount) const;
	/** Ground the sound does not know treads as the sound plays it there: the fallback surface of its step's event. */
	EBSFxSurface KnownSurface(EBSFxSurface Surface, bool bMount) const;
	EBSFxFeet FeetKindOf(const AActor* Hero) const;
	/** The current of the water at a place, cm/s over the ground; nothing where there is no water. */
	FVector CurrentAt(const FVector& Place, int32* Hint) const;

	FBSWorldFx WorldFx;

	FBSEffectsData Data;
	FBSEffectsAtlas Atlas;
	FBSEffectsSheet Sheet;
	/** Small life's own sheet, drawn with a material that writes depth (BSEffectsMaterial::ResolveLife); see LifeLook. */
	FBSEffectsSheet LifeSheet;
	/** The look small life is drawn with now: 0 on Sheet, 1 masked on LifeSheet, 2 translucent with depth on LifeSheet. */
	int32 LifeLook = 0;
	FString LifeMaterialSource;
	bool bWaitingForLifeShaders = false;
	/** Make small life draw with a look (UBSEffectsSettings::LifeLook, or a test's): its material resolved, its sheet set. */
	FString SetLifeLook(int32 Look);
	/** The sheet small life draws on now. */
	FBSEffectsSheet& LifeOut() { return LifeLook > 0 ? LifeSheet : Sheet; }
	TArray<FBSFxInstance> Instances;

	/** Mixed aiming's rings: the unit the soft ring stands under, and whether the ground ring is shown. */
	TWeakObjectPtr<UBSCombatComponent> SoftRingUnit;
	bool bGroundRing = false;
	struct FBSFxGroundAsk
	{
		FVector Place = FVector::ZeroVector;
		float HalfSize = 50.f;
		/** Its depth across its width, as a share of the width (a skid's scuff is longer than it is deep). */
		float Aspect = 1.f;
		/** How far its projection reaches above and below its place (GroundDepth). */
		float Depth = 100.f;
		float Turn = 0.f;
		FBSFxCell Cell;
		FBSFxStyle Style;
	};
	TArray<FBSFxGroundAsk> GroundAsks;
	/** What the ground under one of the sheet's pictures asks: how deep its projection goes, and, where it stands in
	 *  water, whether it reaches a bank. Asked again when it has moved or grown. */
	struct FBSFxBankKnown
	{
		FVector Place = FVector::ZeroVector;
		float Half = 0.f;
		float Depth = 100.f;
		bool bWater = false;
		bool bBank = false;
		double At = 0.0;
	};
	TMap<int32, FBSFxBankKnown> GroundBanks;
	bool bGroundProbe = false;
	int32 ProbeCount = 0;
	/** Of them, those with a projected picture that had ground to be measured on. */
	int32 ProbeAfterCount = 0;
	double ProbeBefore = 0.0;
	double ProbeAfter = 0.0;
	float ProbeWorstBefore = 0.f;
	float ProbeWorstAfter = 0.f;
	FString ProbeWorstWhat;
	/** What the rule "not up a wall" left off steep ground: the sum of the effects' means, the worst picture and whose. */
	double ProbeWall = 0.0;
	float ProbeWorstWall = 0.f;
	FString ProbeWorstWallWhat;
	/** What was painted on a second floor inside a box as well: the sum of the effects' means, the worst picture, whose. */
	double ProbeOver = 0.0;
	float ProbeWorstOver = 0.f;
	FString ProbeWorstOverWhat;
	/** Walks of the ground made a moment ago (GroundDepth): shared by the systems of one cast and by what follows a
	 *  unit that moves. Kept by a function that only reads the world, so mutable. */
	struct FBSFxGroundWalk
	{
		FVector Place = FVector::ZeroVector;
		float Reach = 0.f;
		double Most = 0.0;
		double At = 0.0;
	};
	mutable TArray<FBSFxGroundWalk> GroundWalks;
	mutable int32 GroundWalksMade = 0;
	mutable int32 GroundWalksShared = 0;
	TSet<int32> ProbeKeys;
	int32 GroundShown = 0;
	TArray<TWeakObjectPtr<AActor>> GroundFigures;
	/** Characters that came this frame: looked at on the next, when their parts are there. */
	TArray<TWeakObjectPtr<AActor>> GroundFiguresNew;
	/** The others are gone round a few each frame: where the round stands, and the parts counted in it. */
	int32 GroundFigureNext = 0;
	/** What bs.fx.GroundOld was last frame (TickGroundFigures: a change makes every standing effect ask its ground again). */
	bool bGroundOldWas = false;
	int32 GroundFigurePartsNow = 0;
	int32 GroundFigureParts = 0;
	FDelegateHandle GroundSpawnHandle;
	TWeakObjectPtr<AActor> GroundActor;
	struct FBSFxRowColour
	{
		FLinearColor Light = FLinearColor::White;
		FName Family;
		/** The states its skill lays, as bits in the order of WatchStates' rows. */
		uint8 Gives = 0;
	};
	TMap<FName, FBSFxRowColour> RowColours;
	/** The family the next Begin is for; BeginTinted sets and clears it. */
	FName NextTint;
	TArray<FBSFxNiagaraEntry> NiagaraEntries;
	TMap<FName, TArray<int32>> NiagaraByRow;
	TArray<FBSFxNiagaraLive> NiagaraLive;
	FBSFxNiagaraCounters NiagaraCounters;
	/** Seconds the warm-up's components still play (their serial is WarmSerial, which no effect has). */
	float NiagaraWarmLeft = 0.f;
	int32 NiagaraWarmed = 0;
	enum { WarmSerial = -7 };
	struct FBSFxTestCaster
	{
		TWeakObjectPtr<UBSCombatComponent> Unit;
		int32 Skill = 0;
		float Clock = 0.f;
		int32 Phase = 0;
	};
	TArray<FBSFxTestCaster> TestCasters;
	TArray<FName> TestSkills;
	/** Whose skills TestSkills holds: none for every class's, or one class's palette (the cost class by class). */
	FName TestSkillsOf;
	float TestCastersLeft = 0.f;
	float TestCycle = 2.f;
	int32 TestCasts = 0;
	bool bNiagara = false;
	TArray<FBSFxHold> Holds;
	TSet<TWeakObjectPtr<UBSCombatComponent>> BoundUnits;
	TArray<TWeakObjectPtr<AActor>> RushWatch;
	TMap<TWeakObjectPtr<UBSCombatComponent>, FBSFxUnitWatch> Watches;
	TArray<FBSFxDashWatch> DashWatch;
	TArray<FBSFxFan> Fans;
	TArray<FBSFxDeferred> Deferred;
	bool bBoundQuests = false;
	bool bBoundMove = false;
	/** The level each hero was last seen at: a higher one is a level gained. */
	TMap<TWeakObjectPtr<UBSCombatComponent>, int32> LastLevels;
	FBSFxCounters Counters;
	FString MaterialSource;
	FRandomStream Random;
	FVector CameraPlace = FVector::ZeroVector;
	int32 NextSerial = 1;
	bool bEnabled = true;
	FString RowsOff;
	bool bLogEvents = false;
	bool bSetUp = false;
	bool bBoundCombat = false;
	bool bWaitingForShaders = false;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> AtlasTexture;

	/** Every Niagara system the table names, held while the level runs. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraSystem>> NiagaraSystems;

	/** For a test (BSVfxLifeDebug onelevel): the sheet's texture with its full size only. */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> OneLevelTexture;

	/** Small life's materials of look 1 (masked) and look 2 (translucent with depth), once resolved. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LifeMaterialMasked;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> LifeMaterialDepth;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseMaterial;

	/** The sheet's pictures on the ground: the decal material, and a pool of decals with a material instance each. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> GroundMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDecalComponent>> GroundDecals;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> GroundDecalMaterials;
};
