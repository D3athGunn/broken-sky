#pragma once

#include "CoreMinimal.h"
#include "BoneIndices.h"
#include "Templates/SharedPointer.h"

struct FCompactPose;
struct FBoneContainer;

/**
 * Sway: the loose parts of a body (a cloak's chains, hair, a tail, an ear) swing and settle at run time (D028).
 *
 * Each part is a chain of bones the clips already key. After the animation graph has made the frame's pose, every
 * bone of a chain is turned off the clip's direction by a damped spring that lives in the world: the far end of the
 * bone is a point with a place and a speed of its own, pulled to where the clip (and the bones above it) would put
 * it. So the part lags behind a body that moves, overshoots when the body stops, and comes to rest on the clip's
 * pose. Nothing is baked and the graph is not changed: the pose is touched after the graph, in the animation's own
 * worker thread (FBSSwayProxy in BSSwayAnimInstance.h).
 *
 * All numbers are data: Content/BrokenSky/Data/sway.json, in centimetres, degrees, seconds and hertz. A profile is
 * chosen by the mesh's name, then by the skeleton's.
 */

/** One chain of bones that swings, root first. */
struct FBSSwayChainSpec
{
	FName Name;
	TArray<FName> Bones;

	/** How fast a bone swings about where it belongs (swings a second), at the chain's first bone and at its last. */
	float RootHz = 3.f;
	float TipHz = 1.8f;

	/** How fast the swing dies: 1 comes back without swinging past, 0.3 swings past twice. First bone and last. */
	float RootDamping = 0.5f;
	float TipDamping = 0.4f;

	/** The widest a bone may stand off the clip's direction, degrees. First bone and last. */
	float RootLimitDeg = 10.f;
	float TipLimitDeg = 40.f;

	/** How much of the body's travel over the ground the part feels: 1 hangs in the world's air (a run streams it
	 *  far back), 0 is carried along and swings only by the body's own turns, steps and bounces. */
	float Travel = 0.25f;

	/** 0: every bone is pulled to its place under the swung bone above it (a whip). 1: to its own place in the clip. */
	float Hold = 0.f;

	/** Length of the last bone, centimetres; 0 takes the length of the bone before it. */
	float TipCm = 0.f;

	/** Half the part's thickness: how far its joints keep off the body's capsules. */
	float RadiusCm = 3.f;

	bool bCollide = true;

	/** The chain's joints keep off the body from this bone on (none: from the first). A tail is rooted inside the
	 *  pelvis: its first bones lie in the pelvis' capsule by the mesh's own make and are not to be pushed out of it. */
	FName CollideFrom;

	/** The swing left in the part under which it is at rest, centimetres; 0 takes the settings'. Wider for a part the
	 *  idle clip itself moves (a tail that flicks its end): the sway follows the clip a little behind. */
	float RestCm = 0.f;

	/** Weight: the share by which a bone's place of rest is turned from the clip's direction to straight down, first
	 *  bone and last. 0: it rests exactly where the clip holds it. With weight a cloak the clip lays out level sags,
	 *  drapes over whatever capsule is under it (the mount's croup) and lies down on a body that lies. */
	float RootWeight = 0.f;
	float TipWeight = 0.f;

	/** The stream: at speed the part's place of rest leaves the clip and becomes a line in the wind of the body's own
	 *  travel, behind the body and so many degrees under level, with a wave that runs down its length. Nothing below
	 *  StreamFrom (centimetres a second), all of it from StreamFull. */
	bool bStream = false;
	float StreamFrom = 650.f;
	float StreamFull = 1000.f;
	float StreamRootUnderDeg = 40.f;
	float StreamTipUnderDeg = 32.f;

	/** What Travel becomes as the stream comes in: the stream is where the wind holds the part already. */
	float StreamTravel = 0.f;

	/** The wave: how far it turns a bone up and down (degrees, first bone and last), its beats a second, and how many
	 *  bones one wave is long. Phase (0 to 1) sets a chain apart from its neighbours: a cloak's edges ripple. */
	float WaveRootDeg = 1.f;
	float WaveTipDeg = 8.f;
	float WaveHz = 2.2f;
	float WaveBones = 5.f;
	float WavePhase = 0.f;
};

/** A capsule of the body the parts may not enter: from one bone's joint to another's. */
struct FBSSwayCapsuleSpec
{
	FName Name;
	FName From;
	FName To;
	float RadiusCm = 10.f;

	/** Both ends this far under their joints (a mount's back: its spine runs along the top of its barrel). */
	float DropCm = 0.f;

	/** The chains that keep off it (none: every chain). A capsule along a tail is for the cloak alone: the tail would
	 *  push itself. A capsule on the bones of a chain goes with that chain as it swings, and is there only where the
	 *  mesh has that part. */
	TArray<FName> Only;

	/** The parts that keep off it lie over it: one found under it is put back on its upper side (a cape over a tail). */
	bool bOver = false;

	/** Its far end is the tip of the chain its `to` bone is in (a capsule along a chain's last bone, which no joint ends). */
	bool bToTip = false;

	/** It is there only while the hero is on his own feet, and left out while he rides (a War Pig's arms, armour-002:
	 *  on a mount they are on the reins and never came through the cloak, so nothing is gained there, and a capsule
	 *  that is not needed does not push a streaming cloak). */
	bool bAfoot = false;

	/** The mirror of bAfoot: there only while the hero rides (the War Pig woman's shoulder blades, armour-swap-001 F2:
	 *  leaning forward at a gallop, the cloak's first span sank into them; standing, such a capsule would push her cloak
	 *  out, so it is left out on foot). */
	bool bRiding = false;
};

struct FBSSwayProfile
{
	FName Name;
	TArray<FName> Meshes;
	TArray<FName> Skeletons;
	TArray<FBSSwayChainSpec> Chains;
	TArray<FBSSwayCapsuleSpec> Capsules;

	/** On a mount: its back, which the parts of whoever rides it may not enter. */
	bool bHasRiderBack = false;
	FBSSwayCapsuleSpec RiderBack;
};

/** What holds for every body. */
struct FBSSwaySettings
{
	/** The longest step worked out at once: a hitch longer than this does not throw the parts. */
	float MaxStepSeconds = 0.1f;

	/** A body that moves faster than this in one frame has been put somewhere else: the parts start again at rest. */
	float ResetSpeed = 6000.f;

	/** A body whose pose was not worked out for this long (off the screen) starts again at rest when it is. */
	float ResetAfterSeconds = 1.f;

	/** Seconds the sway takes to come in and to go when a body crosses the distance below. */
	float FadeSeconds = 0.3f;

	/** Everybody but the player's hero and his mount: the parts sway within this distance of the camera, centimetres. */
	float OthersWithinCm = 3000.f;

	/** Whether everybody else's parts keep off the body's capsules as the player's do. */
	bool bOthersCollide = true;

	/** A part is at rest when the swing left in its tip is under this: how far the tip is from its place in the clip,
	 *  together with how far its speed against that place would still carry it (the speed over the tip's own swing
	 *  rate). A part a capsule holds off its place rests when the speed's share alone is under it. */
	float RestCm = 3.f;

	/** A body slower than this stands. */
	float MovingSpeed = 30.f;

	/** No joint moves faster than this, centimetres a second. */
	float MaxSpeed = 3000.f;

	/** The ground: no joint of a part that keeps off the body goes lower than this over the level the body's feet
	 *  stand on (the bottom of its capsule; a level plane, nothing is traced). Under 0: there is no ground. */
	float GroundCm = 1.5f;

	/** Seconds over which the body's speed is evened out before the stream reads it. */
	float SpeedSeconds = 0.2f;
};

/** A capsule in the world, worked out by the game thread for this frame (the back of the mount under a rider). */
struct FBSSwayWorldCapsule
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	float Radius = 10.f;
};

/** What a chain did, for tests and the log. Angles in degrees, distances in centimetres of the mesh's own size. */
struct FBSSwayChainStats
{
	FName Name;
	bool bLive = false;

	/** The angle between the line from the chain's root to its tip in the clip and the same line as it swings. */
	float LagDeg = 0.f;
	float LagMaxDeg = 0.f;

	/** How far the tip is from its place in the clip. */
	float OffsetCm = 0.f;
	float OffsetMaxCm = 0.f;

	/** How deep a joint was inside a capsule of the body (0: never inside), after the limits had their say. */
	float DeepCm = 0.f;
	float DeepMaxCm = 0.f;

	/** How many degrees under level the line from the chain's root to its tip points as it swings (90: straight down,
	 *  0: level, under 0: the tip is above the root); the least and the most since the mark. */
	float UnderDeg = 0.f;
	float UnderMinDeg = 0.f;
	float UnderMaxDeg = 0.f;

	/** How much of the stream is in (0 to 1), and the body's evened speed it was read from, centimetres a second. */
	float Stream = 0.f;
	float Speed = 0.f;

	/** How high the tip is over the level of the body's feet, centimetres (0 where the body has no ground). */
	float TipUpCm = 0.f;

	/** Share of the frames since the mark in which a bone stood at its limit. */
	int32 Frames = 0;
	int32 FramesAtLimit = 0;

	bool bAtRest = true;

	/** The swing left in the tip, centimetres (see FBSSwaySettings::RestCm). */
	float SwingCm = 0.f;

	/** Seconds from the body's last movement to the part's last swing. Meaningful while the body stands. */
	float RestAfterStop = 0.f;

	/** Seconds since the body last moved, and since the part last swung. */
	float StoodFor = 0.f;
	float RestFor = 0.f;
};

/** What the game thread tells the solver each frame. */
struct FBSSwayFrameInput
{
	/** 0 clips only, 1 sway. */
	float WeightTarget = 1.f;
	bool bCollide = true;
	bool bReset = false;
	bool bMarkStats = false;

	/** Somebody reads the numbers (a test): how deep the joints are in the body is worked out too. */
	bool bWatched = false;

	/** Bit k: chain k of the profile has skin on this mesh. */
	uint32 LiveChains = 0xffffffffu;

	TArray<FBSSwayWorldCapsule, TInlineAllocator<2>> ExtraCapsules;

	/** The hero rides: a capsule marked afoot is left out, one marked riding is there (FBSSwayCapsuleSpec). */
	bool bRiding = false;

	/** The level the body's feet stand on, in the world (see FBSSwaySettings::GroundCm). */
	bool bHasGround = false;
	double GroundZ = 0.0;
};

/** The data file, read once. Game thread only; a profile handed out is never changed afterwards. */
class FBSSwayLibrary
{
public:
	static FBSSwayLibrary& Get();

	/** Reads Content/BrokenSky/Data/sway.json again. Returns the number of profiles. */
	int32 Load();

	/** For tuning in a running game (BSSwaySet): one number or pair of a chain as the file would give it, by the
	 *  file's own names ("travel", "limit_deg", "stream.under_deg"), a chain "*" for every chain whose name begins
	 *  with what stands before the star. Nothing is written to the file. Returns the number of chains changed. */
	int32 SetChainNumber(const FString& Profile, const FString& Chain, const FString& Field, float First, float Last);

	TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> FindProfile(FName Mesh, FName Skeleton);
	TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> FindProfileByName(FName Name);

	const FBSSwaySettings& GetSettings() const { return Settings; }

	/** Counted up at every Load: an animation instance that sees another number takes its profile again. */
	int32 GetGeneration() const { return Generation; }

	/** 0 clips only, 1 sway (the default), 2 the engine's trail nodes as before D028 (tests compare with them). */
	static int32 Mode;

	/** One switch for the debug lines. */
	static bool bLog;

	/** The cost: solves and their time since the last BSSwayCost. */
	static TAtomic<int64> SolveCount;
	static TAtomic<int64> SolveCycles;
	static TAtomic<int64> ChainCount;

private:
	int32 Parse();

	bool bLoaded = false;
	int32 Generation = 0;
	FBSSwaySettings Settings;
	TSharedPtr<class FJsonObject> Root;

	/** sway_bodies.json: bodies with a fit of their own (the modular heroes), each "like" a profile of sway.json. */
	TSharedPtr<class FJsonObject> BodiesRoot;
	TArray<TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe>> Profiles;
};

/** The parts of one body: their points in the world, stepped once a frame on the pose the graph made. */
class FBSSwaySolver
{
public:
	static constexpr int32 MaxBones = 8;

	void SetProfile(TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> InProfile);
	const FBSSwayProfile* GetProfile() const { return Profile.Get(); }

	/** Steps the parts by DeltaSeconds and turns the pose's bones. DeltaSeconds 0 lays the present state on the pose. */
	void Evaluate(FCompactPose& Pose, const FTransform& ComponentToWorld, float DeltaSeconds, const FBSSwayFrameInput& Input, const FBSSwaySettings& Settings);

	/** One entry per chain of the profile. */
	TArray<FBSSwayChainStats> Stats;

	float GetWeight() const { return Weight; }
	int32 GetBoundChains() const { return BoundChains; }

private:
	struct FChain
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<MaxBones>> Bones;
		FVector TipLocal = FVector::ZeroVector;
		bool bBound = false;
		bool bHasState = false;
		/** Point k is the far end of bone k, in the world. */
		FVector P[MaxBones];
		FVector V[MaxBones];
		FVector PrevAnchor = FVector::ZeroVector;
		FVector PrevTip = FVector::ZeroVector;
		double LastSwing = 0.0;
		/** The first bone whose joint keeps off the body (FBSSwayChainSpec::CollideFrom). */
		int32 CollideFrom = 0;
	};

	struct FCapsule
	{
		FCompactPoseBoneIndex From = FCompactPoseBoneIndex(INDEX_NONE);
		FCompactPoseBoneIndex To = FCompactPoseBoneIndex(INDEX_NONE);
		float Radius = 10.f;
		/** Bit k: chain k keeps off it. */
		uint32 Seen = 0xffffffffu;
		bool bOver = false;
		bool bAfoot = false;
		bool bRiding = false;
		/** An end that is a joint of a chain goes with that chain as it swings: the chain, and which of its joints
		 *  (0 the root's, k the far end of bone k - 1). No chain: -1. */
		int32 FromChain = INDEX_NONE;
		int32 FromJoint = 0;
		int32 ToChain = INDEX_NONE;
		int32 ToJoint = 0;
	};

	void Bind(const FBoneContainer& Bones);

	TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> Profile;
	TArray<FChain> Chains;
	TArray<FCapsule> Capsules;
	/** The chains in the order they are worked out: one that carries a capsule before the chains that keep off it. */
	TArray<int32, TInlineAllocator<8>> Order;
	/** The body's speed over the ground, evened out, in the world. */
	FVector Wind = FVector::ZeroVector;
	int32 BoundSerial = -1;
	int32 BoundChains = 0;
	bool bRebind = true;
	float Weight = 0.f;
	bool bHasPrev = false;
	FVector PrevLocation = FVector::ZeroVector;
	double SimTime = 0.0;
	double LastMoving = 0.0;
};
