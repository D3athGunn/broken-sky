#pragma once

#include "CoreMinimal.h"
#include "BoneIndices.h"
#include "Templates/SharedPointer.h"

struct FCompactPose;
struct FBoneContainer;
class AActor;

/**
 * Ground fit (D029): a body takes the ground it stands on. A mount's body pitches and rolls with the slope, a hero's
 * pelvis sinks until the lower foot reaches, and every foot comes down on its own piece of ground (a tread of a
 * stair, the face of a slope) with the leg's joints bent by two-bone IK.
 *
 * Nothing is baked and the animation graph is not changed: the clips' pose is fitted after the graph, in the
 * animation's worker thread (FBSGroundStep in BSGroundFitAnimInstance.h), before the sway of the loose parts. The
 * game thread traces the ground (the body's line on the simple collision, where a flight of stairs is one ramp; the
 * feet on the complex collision, where the treads are) and hands the hits to the worker. The capsule, its collision
 * and the movement are never touched.
 *
 * All numbers are data: Content/BrokenSky/Data/ground.json, in centimetres, degrees and seconds. A profile is chosen
 * by the mesh's name, then by the skeleton's.
 */

/**
 * Two bones to a place, for whoever bends a leg by itself (the ground's fit below; the feet that hold the floor,
 * UBSMountAnimInstance): the upper bone at Upper, the middle joint at Lower, the end joint at End, all in the mesh's
 * space. The middle joint stays on the side of the leg where the clip has it (Fallback when the clip's leg is straight).
 * The end joint goes to Target, or as near as the two bones reach; End is where it ended.
 */
BROKENSKY_API void BSTwoBoneReach(FTransform& Upper, FTransform& Lower, FVector& End, const FVector& Target, const FVector& Fallback);

/** One leg: two bones that bend, the joint the IK moves, and the bone whose place over the ground counts. */
struct FBSGroundLegSpec
{
	FName Name;
	FName Upper;
	FName Lower;

	/** The joint the IK puts in place (a hero's ankle, a mount's hock or knee); it keeps the clip's own turn. */
	FName End;

	/** The bone whose height over the ground is kept (a hero's ankle, a mount's hoof). End itself or under it. */
	FName Contact;

	/** The bone turned to the ground's face (a hero's foot, a mount's hoof). None: nothing is turned. */
	FName Align;

	/** Where the ground is asked for, along the body's facing from the contact bone: behind it and ahead of it. The
	 *  higher of the two holds the foot, so a foot half over a tread's edge stands on the tread. */
	float HeelCm = -4.f;
	float BallCm = 12.f;

	/** The contact bone's height over the ground when the clip has the foot planted (for the check lines). */
	float SoleCm = 0.f;

	/** Which way the middle joint goes when the clip's leg is dead straight: 1 forward (a knee), -1 back (an elbow). */
	float Bend = 1.f;
};

struct FBSGroundProfile
{
	FName Name;
	TArray<FName> Meshes;
	TArray<FName> Skeletons;

	/** The bone the whole body hangs on (Hips): it is lowered, and on a mount turned about the pivot. */
	FName Body;
	TArray<FBSGroundLegSpec> Legs;

	/** The body turns about a point this high over the mesh's origin (a mount: its back, so the saddle keeps its place). */
	float PivotCm = 0.f;

	/** The body's line on the ground: this long, with this many points, and a point this far out on either side. */
	float SpanCm = 90.f;
	float HalfWidthCm = 20.f;
	int32 Samples = 5;

	/** How much of the ground's pitch and roll the body takes (a mount 1, a hero 0), and the most it takes. */
	float PitchShare = 0.f;
	float RollShare = 0.f;

	/** A steep pitch is taken softly: of the ground's pitch beyond PitchSoftDeg the body takes only PitchSoftShare (a
	 *  horse true to a flight of 30 degrees looks as if it rears), and going down beyond PitchSoftDownDeg only
	 *  PitchSoftDownShare (true to it, it stands on its nose). The legs take the rest. */
	float PitchSoftDeg = 90.f;
	float PitchSoftShare = 1.f;
	float PitchSoftDownDeg = 90.f;
	float PitchSoftDownShare = 1.f;

	/** The pitch the body takes of a ground pitched so (degrees, rising ahead positive): limit, softening and share. */
	float BodyPitchFor(float GroundPitchDeg) const;
	float PitchLimitDeg = 35.f;
	float RollLimitDeg = 15.f;

	/** The farthest a foot goes up or down off the body's line, and the most the body sinks for a foot to reach. */
	float FootUpCm = 35.f;
	float FootDownCm = 40.f;
	float MaxDropCm = 35.f;

	/** A leg is stretched to this share of its length at most (or as far as the clip itself stretches it). */
	float StretchShare = 0.985f;

	/** How much of the ground's face a foot or hoof takes, and the most. */
	float AlignShare = 0.8f;
	float AlignLimitDeg = 30.f;

	/** How far a foot goes level with the turned body, between a leg that stays upright (0: the body turns about its
	 *  back and the feet stay where the clip has them) and a leg square to the slope (1). The shift is steady on a
	 *  steady slope, so it slides no foot. */
	float LegLeanShare = 0.f;

	/** Added to every height of the ground under this body (a mesh whose feet stand in or over the floor at rest). */
	float SoleBiasCm = 0.f;

	/** Beyond the distance of the full fit: the body's pitch alone, from the floor under the capsule (no trace). */
	bool bFarPitch = false;

	/** Lean into a turn (D029, the second piece): the body rolls by up to this many degrees, full at this turn rate, from
	 *  this speed over the ground and fully at that one. 0: the clips' own bend alone. */
	float LeanMaxDeg = 0.f;
	float LeanFullRate = 110.f;
	float LeanFromSpeed = 250.f;
	float LeanFullSpeed = 700.f;

	/** Weight on landing: the body sinks this far for every 100 cm/s it came down faster than LandFreeSpeed, LandMaxCm at
	 *  most, and comes up again (FBSGroundSettings::LandHz). 0: the landing clips alone. */
	float LandCmPer100 = 0.f;
	float LandFreeSpeed = 450.f;
	float LandMaxCm = 16.f;

	/** A wall ahead (the comb, 22 Nov): a body longer than its capsule (a mount: 240 cm on a capsule of 60) is drawn back
	 *  along its facing by up to NoseBackMaxCm, so that its head and neck do not stand in a wall the capsule has stopped
	 *  at. The bones NoseFromCm and more over the mesh's origin that lie ahead of the capsule's side are looked at; the
	 *  skin reaches NoseSkinCm beyond a bone. 0: not this body. */
	float NoseBackMaxCm = 0.f;
	float NoseFromCm = 70.f;
	float NoseSkinCm = 25.f;

	/** On a told flight of stairs the body's step is made as long as a tread's going (or two, or three: the nearest whole
	 *  number of treads), inside FBSGroundSettings::StrideMinShare and StrideMaxShare: the feet's way along the body's
	 *  going is scaled about the body, and the class that reads the clips reads them faster by as much (TakeGroundStride),
	 *  so no foot slides. False: the clips' own stride on every ground. */
	bool bStrideToTread = false;

	/** A rider (this body hung on a mount's socket): these bones lean back towards upright by this share of the mount's pitch. */
	TArray<FName> RiderBones;
	float RiderUprightShare = 0.f;

	/** A mount's neck and head (each bone hangs on the one before it): together they turn back towards level by this
	 *  share of what the body turned, so the neck reaches forward and down on a climb and the head comes up going down.
	 *  0 or no bones: the neck goes with the body. */
	TArray<FName> NeckBones;
	float NeckLevelShare = 0.f;
};

struct FBSGroundSettings
{
	/** Everybody but the player's hero and his mount: fitted within this distance of the camera when in view. */
	float OthersWithinCm = 2500.f;

	/** Beyond it and within this: a mount's or creature's body takes the floor's pitch, feet as the clips have them. */
	float OthersFarWithinCm = 7000.f;

	/** Everybody else's ground is asked for every this many frames while they move (the player's every frame). */
	int32 OthersEveryFrames = 2;

	/** Seconds the fit takes to come in and to go (off the ground, into the water, out of range). */
	float FadeSeconds = 0.2f;

	/** How long the body takes to follow the ground: its pitch, its roll, its height. */
	float PitchSeconds = 0.14f;
	float RollSeconds = 0.16f;
	float HeightSeconds = 0.09f;

	/** How long a foot takes to go up to higher ground and down to lower ground under it (a riser passing). */
	float FootUpSeconds = 0.02f;
	float FootDownSeconds = 0.03f;

	/** How long the body takes to sink for a foot to reach, and to come up again. */
	float DropSeconds = 0.035f;
	float RiseSeconds = 0.35f;

	float AlignSeconds = 0.08f;

	/** A foot that swings looks this far ahead along its way for higher ground (so it is over a riser before it gets
	 *  there): its speed over the ground times these seconds, FootLookMaxCm at most. */
	float FootLookSeconds = 0.03f;
	float FootLookMaxCm = 30.f;

	/** How long the lean into a turn takes to come and go; how fast the body comes up after a landing (swings a second)
	 *  and how soon that dies (1: without swinging past). */
	float LeanSeconds = 0.3f;
	float LandHz = 2.2f;
	float LandDamping = 0.7f;

	/** The ground is looked for this far over and under where the body's line says it is. */
	float TraceUpCm = 55.f;
	float TraceDownCm = 75.f;

	/** A body that moves faster than this in one frame has been put somewhere else: the fit starts afresh there. */
	float ResetSpeed = 6000.f;

	float MaxStepSeconds = 0.1f;

	/** The mesh stands on the capsule's bottom within this (a body lifted onto a seat is left alone). */
	float RestToleranceCm = 10.f;

	/** The feet's ground is the complex collision (the treads); false takes the simple one for them too. */
	bool bFeetComplex = true;

	/** On a told flight a foot that comes down is put wholly on the tread its middle is over (at least PlaceMarginCm from
	 *  the tread's edges, moved PlaceMaxCm at most) and stays there in the world until the clip lifts it: no hoof half
	 *  over a nosing, and no foot that changes its tread while it stands. It takes its place in PlaceSeconds and goes
	 *  back to the clip's way in PlaceGoSeconds. */
	bool bPlaceFeet = true;

	/** A foot stands (and is held) once the clip has it low and it moves slower than this over the world. */
	float PlaceSpeed = 45.f;
	float PlaceMaxCm = 14.f;
	float PlaceMarginCm = 2.f;
	float PlaceSeconds = 0.04f;
	float PlaceGoSeconds = 0.08f;

	/** FBSGroundProfile::bStrideToTread: the game's switch, the shortest and longest the step is made (a share of the
	 *  clips' own), and how long the change takes at a flight's foot and head. */
	bool bStrideToTread = true;
	float StrideMinShare = 0.6f;
	float StrideMaxShare = 1.1f;
	float StrideSeconds = 0.25f;

	/** For trying in a running game (BSGroundSet), 1 in the file: every profile's pitch_share, rider upright_share and
	 *  neck level_share times these. */
	float BodyPitchScale = 1.f;
	float RiderUprightScale = 1.f;
	float NeckLevelScale = 1.f;
	float LeanScale = 1.f;
	float LandScale = 1.f;

	/** For trying in a running game, 1 in the file: every profile's land_free_speed_cm_s times this (a plain jump lands
	 *  at the speed it left the ground with: whether it has weight is this speed, not the scale). */
	float LandFreeScale = 1.f;

	/** The wall ahead: 0 switches the draw-back off for every body; how fast the body goes back from a wall and how
	 *  slowly it comes forward again (a head that nods must not push the body to and fro). */
	float NoseScale = 1.f;

	/** GROUND7's mends (the reviewer's findings, 22 Nov): 0 switches them off, which is what the tests' "before"
	 *  stretches do. They are: a standing body's ground is asked for again once a foot is half a centimetre from where
	 *  it was asked for (not when it moves 0.3 cm in one frame: a slow slide over a step's edge was missed, and a foot
	 *  that only bobs asked every frame); a foot too long for its tread lies with its uphill end at the tread's upper
	 *  margin (centred, that end stood in the riser above). */
	float Comb7 = 1.f;
	float NoseBackSeconds = 0.08f;
	float NoseForthSeconds = 0.35f;

	/** The others' budget: of everybody but the player's hero and mount, at most this many bodies have their feet fitted
	 *  in a frame, the nearest to the camera first; the rest within OthersWithinCm take the far fit. 0: no limit. */
	int32 OthersMost = 12;
};

/**
 * A flight of stairs whose treads are seen and not felt: its collision is a ramp (the city's flights; their meshes'
 * complex collision is a simplified proxy, a ramp too), so no trace finds a tread. The flight is told here instead
 * (Content/BrokenSky/Data/ground_stairs.json, written by Tools/Ground/stairs_from_highcrown.py from the city's
 * layout): a foot over it stands on the tread the numbers give, and the body's line runs through the treads' middles.
 */
struct FBSGroundStair
{
	FName Name;

	/** The middle of the flight's head edge (the top tread's level), world; and the level way down the flight. */
	FVector Head = FVector::ZeroVector;
	FVector2D Down = FVector2D(1.0, 0.0);

	int32 Steps = 0;
	float RiseCm = 30.f;
	float GoingCm = 52.f;
	float HalfWidthCm = 200.f;

	/** How far each tread's nosing stands out over the riser under it. */
	float NoseOutCm = 0.f;

	/** The lowest step that counts: the floor at a flight's foot may lie over its lowest steps (Gate Court's paving lies
	 *  over the great stair's), and a tread under the floor is no tread. Under 0: not looked at yet, every step counts
	 *  (the game thread looks once, when a fitted body first comes near the flight's foot). */
	int32 OpenSteps = -1;

	/**
	 * The tread under the point, if the flight lies under it and the tread within WithinCm of NearZ: its height, and the
	 * height of the line through the treads' middles there (the body's line on a stair). OutAlong: how far down the
	 * flight the point lies from the head edge, level; OutStep: the tread's number below the head (0 the head's own level).
	 */
	bool TreadAt(const FVector& At, double NearZ, double WithinCm, double& OutTread, double& OutLine, double* OutAlong = nullptr, int32* OutStep = nullptr) const;

	/** The flight lies under the point or within PadCm of it, level (whatever the height). */
	bool IsNear(const FVector& At, double PadCm) const;
};

/** Where the ground was found under one point. World space. */
struct FBSGroundHit
{
	FVector Point = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	bool bHit = false;
};

/** What the game thread tells the solver each frame. */
struct FBSGroundInput
{
	/** 0 the clips, 1 the fit; eased by the game thread. */
	float Weight = 0.f;

	/** FBSGroundLibrary::Mode as the game thread had it when it built this input (a test's command writes the global
	 *  on the game thread; the worker never reads it). */
	int32 Mode = 1;

	/** 1 the feet too; 0 the far fit, the body's pitch alone with the legs as the clips have them. Eased. */
	float FeetWeight = 0.f;
	bool bReset = false;
	bool bWatched = false;

	/** The body walks on a floor with its mesh on its capsule's bottom, whatever the mode: the clip's feet are the
	 *  floor's, so the lowest a foot goes is its sole. */
	bool bOnGround = false;

	/** The mesh's origin when the ground was asked for, and the body's facing and right hand, level. World. */
	FVector Origin = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;
	FVector Right = FVector::RightVector;

	/** The body's line on the ground, eased: height at the origin over the origin, rise per centimetre ahead and to the right. */
	float PlaneC = 0.f;
	float PlaneA = 0.f;
	float PlaneB = 0.f;

	/** What the body takes of it: PlaneA and PlaneB by the profile's shares, inside its limits. */
	float BodyA = 0.f;
	float BodyB = 0.f;

	/** The lean into a turn, as a rise per centimetre to the right (eased by the game thread), and how far the body is
	 *  sunk by a landing's weight, centimetres. */
	float LeanB = 0.f;
	float SinkCm = 0.f;

	/** Two per leg: behind the contact bone and ahead of it. */
	TArray<FBSGroundHit, TInlineAllocator<8>> Hits;

	/** A rider: the normal of the mount's back under him, world; up when he is on foot. */
	FVector RiderNormal = FVector::UpVector;

	/** The told flight of stairs the body is on or near (a copy: the worker reads the treads under the feet where the
	 *  feet are this frame, which no answer asked for a frame ahead can do at a riser). */
	FBSGroundStair Stair;
	bool bStair = false;

	/** FBSGroundProfile::bStrideToTread: the share of the clips' step the body takes now (1: the clips' own), eased, and
	 *  the level way the body goes (the feet's way is scaled along it). */
	float StrideShare = 1.f;
	FVector StrideWay = FVector::ForwardVector;

	/** A wall ahead: the whole body is drawn this far back along BackWay (level, world), whatever the fit's weight. */
	float BackCm = 0.f;
	FVector BackWay = FVector::ForwardVector;
};

/** What a leg did in the last frame worked out; world space unless said. */
struct FBSGroundLegState
{
	/** The contact bone as the clip had it, in the mesh's space, now and the frame before, and the seconds between. */
	FVector ClipContact = FVector::ZeroVector;
	FVector PrevClipContact = FVector::ZeroVector;
	float Seconds = 0.f;
	bool bKnown = false;

	/** The clip has the foot on its own floor: the contact bone is within a few centimetres of the lowest it goes
	 *  (SoleCm, in the mesh's space: found while the body walks, or the profile's sole_cm). */
	bool bPlanted = false;
	float SoleCm = 0.f;

	/** How far off the body's line the ground under the foot was found this frame (before easing), and how far the
	 *  place the ground was asked for lay from where the foot turned out to be, level. Centimetres. */
	float WantedCm = 0.f;
	float AskGapCm = 0.f;

	/** The ground the fit used under the contact bone, and where the fit put the bone. World heights. */
	float GroundZ = 0.f;
	float ContactZ = 0.f;

	/** How far the foot is off the body's line (eased), and how far short of its place the leg ended. Centimetres. */
	float OffCm = 0.f;
	float ShortCm = 0.f;

	/** The foot stands on a told tread; it is held in its place on it; how far it was moved level to stand there, cm. */
	bool bTold = false;
	bool bHeld = false;
	float PlaceCm = 0.f;
};

/** The data file, read once. Game thread only; a profile handed out is never changed afterwards. */
class FBSGroundLibrary
{
public:
	static FBSGroundLibrary& Get();

	/** Reads Content/BrokenSky/Data/ground.json again. Returns the number of profiles. */
	int32 Load();

	TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> FindProfile(FName Mesh, FName Skeleton);

	const FBSGroundSettings& GetSettings() const { return Settings; }

	/**
	 * A told flight of stairs under the point, whose surface lies within WithinCm of NearZ: the tread's height there, and
	 * the height of the line through the treads' middles (the body's line on a stair). False: ask the collision.
	 */
	bool StairAt(const FVector& At, double NearZ, double WithinCm, double& OutTread, double& OutLine) const;

	/** The told flight that lies under the point or within PadCm of it, level; none: null. */
	const FBSGroundStair* StairNear(const FVector& At, double PadCm) const;

	/** A test changes one of the settings by its name in ground.json (BSGroundSet); false: no such number. */
	bool SetSetting(const FString& Key, float Value);

	/** The told flights: those of the data file first (GetLoadedStairs of them), then the tests' own. */
	TArray<FBSGroundStair> Stairs;
	int32 GetLoadedStairs() const { return LoadedStairs; }
	int32 GetGeneration() const { return Generation; }

	/** 0 the clips alone, 1 the fit (the default), 2 the body alone (no feet), 3 the feet alone (no pitch). */
	static int32 Mode;

	/** One switch for the debug lines. */
	static bool bLog;

	/** A test measures: the solver says where the clips have the feet even while nothing is fitted (BSGroundMark). */
	static bool bWatch;

	/**
	 * A test's "before" (the game started with -BSAIBefore, never in play): the far fit believes the capsule's floor
	 * wherever it lies, as it did until 2 Dec 2026 (see BSGroundFloorIsUnder in BSGroundFitAnimInstance.cpp).
	 */
	static bool FloorAsItWas();

	/** The cost since the last BSGroundCost: traces (game thread) and solves (worker threads), and their time. */
	static TAtomic<int64> TraceCount;
	static TAtomic<int64> TraceCycles;
	static TAtomic<int64> TraceBodies;
	static TAtomic<int64> SolveCount;
	static TAtomic<int64> SolveCycles;
	static TAtomic<int64> FarCount;

	/**
	 * The others' budget (FBSGroundSettings::OthersMost). Every body that would have its feet fitted says each frame how
	 * far from the camera it is and is told whether it is among the nearest Most of the frame before (a body that has
	 * its feet now is counted a tenth nearer, so two at the same distance do not take turns). Game thread.
	 */
	static bool OthersTurn(float DistanceCm, bool bHasFeet, int32 Most);
	static TArray<float> OthersAsked;
	static uint64 OthersFrame;
	static float OthersReachCm;

	/** Test rigs: actors only the body's line sees (a ramp over a flight of steps, as the city's stairs have it). */
	static TArray<TWeakObjectPtr<AActor>> SimpleOnlyActors;

private:
	bool bLoaded = false;
	int32 Generation = 0;
	int32 LoadedStairs = 0;
	FBSGroundSettings Settings;
	TArray<TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe>> Profiles;
};

/** One body's fit: stepped once a frame on the pose the graph made. Worker thread. */
class FBSGroundSolver
{
public:
	static constexpr int32 MaxLegs = 4;

	void SetProfile(TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> InProfile);
	const FBSGroundProfile* GetProfile() const { return Profile.Get(); }

	void Evaluate(FCompactPose& Pose, const FTransform& ComponentToWorld, float DeltaSeconds, const FBSGroundInput& Input, const FBSGroundSettings& Settings);

	/** One entry per leg of the profile. */
	TArray<FBSGroundLegState, TInlineAllocator<MaxLegs>> Legs;

	/** How far the body sank for the feet to reach, centimetres of the world. */
	float DropCm = 0.f;

	/** How far the body was lifted to the ground's line in the last pose made, centimetres of the world (0: the clips' own height). */
	float LiftCm = 0.f;

	/** The body's pitch and roll as written into the pose, degrees (nose up and right side down positive). */
	float BodyPitchDeg = 0.f;
	float BodyRollDeg = 0.f;

	int32 GetBoundLegs() const { return BoundLegs; }

	/** How the body turns for a ground that rises A per centimetre ahead and B to the right; in the mesh's space. */
	static FQuat BodyTurn(const FVector& ForwardCS, const FVector& RightCS, double A, double B);

	/** How far a foot goes level with the turned body (FBSGroundProfile::LegLeanShare); in the mesh's space. */
	static FVector LegShift(const FBSGroundProfile& Spec, const FVector& ContactCS, const FQuat& Turn, float FeetWeight);
	bool IsBound() const { return bBodyBound; }

private:
	struct FLeg
	{
		FCompactPoseBoneIndex Upper = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex Lower = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex End = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex Contact = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex Align = FCompactPoseBoneIndex(INDEX_NONE);
		bool bBound = false;
		bool bHasState = false;
		float Off = 0.f;
		float Recent[2] = { 0.f, 0.f };
		float Sole = 1.e9f;
		FVector Normal = FVector::UpVector;

		/** Where the clip had the foot in the world a frame ago (its way over the ground: a swinging foot looks ahead). */
		FVector Before = FVector::ZeroVector;
		bool bBefore = false;

		/** How fast it went over the world a frame ago (a foot that comes down slows: how far it still goes). */
		double Speed = 0.0;

		/** Held on a told tread: the place in the world, and how far the foot is moved level from the clip's way now. */
		FVector2D Hold = FVector2D::ZeroVector;
		FVector2D Place = FVector2D::ZeroVector;
		bool bHeld = false;

		/** The told tread under the foot, its height in the world, eased (a riser passing); known while the foot is over a flight. */
		double TreadZ = 0.0;
		bool bTreadKnown = false;
	};

	void Bind(const FBoneContainer& Bones);

	TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> Profile;
	TArray<FLeg, TInlineAllocator<MaxLegs>> Bound;
	TArray<FCompactPoseBoneIndex, TInlineAllocator<4>> RiderBones;
	TArray<FCompactPoseBoneIndex, TInlineAllocator<4>> NeckBones;
	FCompactPoseBoneIndex Body = FCompactPoseBoneIndex(INDEX_NONE);
	int32 BoundSerial = -1;
	int32 BoundLegs = 0;
	bool bBodyBound = false;
	bool bRebind = true;
	bool bHasDrop = false;
	float Drop = 0.f;
};
