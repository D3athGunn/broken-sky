#pragma once

#include "CoreMinimal.h"
#include "BSGroundFitAnimInstance.h"
#include "BSHandReach.h"
#include "BSRiderFit.h"
#include "BSHeroAnimInstance.generated.h"

class UAnimSequenceBase;
class UStaticMeshComponent;

/**
 * The hero's animation, worked out in C++. The animation Blueprint (one for all heroes, because they share
 * a skeleton) is only a mixer: it evaluates each clip at the time given here and blends by the weights given
 * here. No state machine, no event graph.
 *
 * Feet do not slide: every locomotion clip is read at a place in the stride (Phase, 0 to 1) that advances
 * with the ground covered, and each clip says at which speed its feet stand still (its clip speed).
 * All locomotion clips start on the same foot, so one Phase serves them all.
 *
 * Clip facts (the "Clips" category) are written into the Blueprint's class defaults by the builder script
 * from the animation export. Speeds are centimetres a second, times seconds, angles degrees.
 */
UCLASS()
class BROKENSKY_API UBSHeroAnimInstance : public UBSGroundFitAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativePostEvaluateAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** The rider's fit on his mount (the mount lane: Mounts/BSRiderFit.h): the mount component's order for this frame.
	 *  The instance's worker is the sway's with one step more: after the graph and the sway, the legs are solved onto
	 *  the stirrups (BSRiderFit.cpp). */
	FBSRiderFitPose RiderFit;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	// ---- What the hero does (measured every frame) ----

	/** Speed over the ground. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float GroundSpeed = 0.f;

	/** Speed along the hero's facing: negative going backwards. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float ForwardSpeed = 0.f;

	/** Speed to the hero's right: negative going left. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float RightSpeed = 0.f;

	/** Direction of travel relative to the facing: 0 forward, 90 right, -90 left, 180 back. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float MoveDirection = 0.f;

	/** Ground speed as a share of the top speed, 0 to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float SpeedShare = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	bool bMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	bool bInAir = false;

	/** Upward speed: positive rising, negative falling. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float VerticalSpeed = 0.f;

	/** Degrees a second the hero turns, right positive. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float TurnRate = 0.f;

	/** Lean into a turn, degrees, right positive: from the turn rate and the speed, eased. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero")
	float Lean = 0.f;

	// ---- The mixer's inputs (what the Blueprint's graph reads) ----

	/** Weights of the ground poses; they add up to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float IdleWeight = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float WalkWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RunWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BackWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float StrafeLeftWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float StrafeRightWeight = 0.f;

	/**
	 * The same weights as a chain of two-way blends, because the graph tools cannot grow a multi-way blend:
	 * Idle -> (Walk by BlendWalk) -> (Run by BlendRun) -> (Back by BlendBack) -> (StrafeLeft by BlendStrafeLeft)
	 * -> (StrafeRight by BlendStrafeRight). Each is the share of its pose against everything blended before it.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendWalk = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendRun = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendBack = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendStrafeLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendStrafeRight = 0.f;

	/** Place in the stride, 0 to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float Phase = 0.f;

	/** The time to read each locomotion clip at: Phase times the clip's length. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float WalkTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RunTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BackTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float StrafeTime = 0.f;

	/**
	 * Turning at a run: how much of the run's turn clips shows, 0 to 1, from the lean (the turn rate and the
	 * speed, eased). RunTurnLeft and RunTurnRight are the run itself, leaning into the turn with the chest and
	 * the head leading; they are read at RunTime and blended into the run before it enters the chain.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RunTurnLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RunTurnRightAlpha = 0.f;

	/** 1 while the corpse lies: the graph shows the death clip read at DeathTime (its last frame) over everything. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float DeadAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float DeathTime = 0.f;

	/**
	 * Weight of the upper-body layer: 0 with no action on the slot UpperBody, eased to 1 while one plays and back
	 * before it ends. The graph's layered blend takes it; with 0 the layer adds nothing (the slot's own source is
	 * empty, so its pose with nothing playing is the reference pose and must not show).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float UpperAlpha = 0.f;

	/**
	 * Turning on the spot: steps instead of a statue. The two turn clips sit between the idle and the walk in the
	 * chain: Idle -> (TurnLeft by BlendTurnLeft) -> (TurnRight by BlendTurnRight) -> (Walk by BlendWalk) -> ...
	 * They only replace the idle's share, so the chain's other alphas stay as they are.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendTurnLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float BlendTurnRight = 0.f;

	/** The time to read the turn clips at: they are read by the angle turned, as a gait is by the ground covered. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float TurnTime = 0.f;

	/** 0 on the ground, 1 in the air, eased. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float AirAlpha = 0.f;

	/** 0 on foot, 1 riding (the seat alpha of the mount component). */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideAlpha = 0.f;

	/**
	 * 0 to 1, eased: how much the right arm carries a staff. 1 while his main-hand piece is in the hand on the
	 * socket StaffHoldSocket and he is on foot and alive. The graph lays the right arm of A_Hero_StaffHold over the
	 * mixer by it, under the action slots, so a cast or a channel takes the arm back while it plays.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float StaffHoldAlpha = 0.f;

	/** 0 sitting still, 1 at a full gallop: blends the riding poses. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideGallopAlpha = 0.f;

	/** The time to read the rider's gallop clip at, in step with the mount. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideTime = 0.f;

	/** The rider's gaits as a chain, like the mount's: RideIdle -> (RideWalk by RideBlendWalk) -> (RideTrot by
	 *  RideBlendTrot) -> (RideGallop by RideBlendGallop). Backing rides as the walk. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideBlendWalk = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideBlendTrot = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideBlendGallop = 0.f;

	/** The times to read the rider's walk and trot at: the mount's Phase times the clip's length. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideWalkTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideTrotTime = 0.f;

	/** The rider over the mount's jump: the mount's AirAlpha, and the time to read RideJump at (the mount's place
	 *  in its flight). */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideAirAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideAirTime = 0.f;

	/** Which riding set the seat is taken from: 0 the shared set, k the k-th name of RideSetNames. A number and not a
	 *  name because the graph blends by it: set k's pose takes the place of those before it when RideSet reaches k.
	 *  Every set's clips are as long as the shared set's, so the times above serve them all. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float RideSet = 0.f;

	/**
	 * Gliding (BSGlideComponent; the contract is in agents/reports/MOVE.md). GlideAlpha: 0 not gliding, 1 gliding, in
	 * over GlideBlendIn and out over GlideBlendOut; the graph lays the glide pose over the whole body by it. The pose
	 * is A_Hero_Glide read at GlideTime with four poses laid in: the bank to one side (of the two at most one is
	 * above 0; 1 is the full bank), the dive and the flare (0 to 1 each; the flare also rises by itself near the
	 * ground). The roll and the tip of the whole body are C++'s, on the mesh: the poses do not hold them.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideBankLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideBankRightAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideDiveAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float GlideFlareAlpha = 0.f;

	/**
	 * Swimming (BSSwimComponent; the contract is in agents/reports/MOVE.md, section 0.1). SwimAlpha: 0 not afloat, 1
	 * afloat, in over SwimBlendIn (SwimBlendInFromAir out of a jump or a glide) and out over SwimBlendOut; the graph
	 * lays the swim over the whole body by it. The swim is A_Hero_SwimIdle (the tread) read at SwimIdleTime, with
	 * the lean to a side laid in, A_Hero_Swim (the stroke) read at SwimTime by SwimStrokeAlpha, and A_Hero_SwimBack
	 * read at SwimBackTime by SwimBackAlpha. Of the stroke and the backing at most one is above 0, and of the leans.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimIdleTime = 0.f;

	/** The ground action that plays now (GroundActions), or none. */
	FName GroundActionPlaying;
	/** ...and for how long it has (GroundActionGrace). */
	float GroundActionSeconds = 0.f;

	/** What his hands are to reach while that clip plays (SetHandReach); no clip: nothing. */
	FBSHandReachAsk HandReach;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimBackTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimStrokeAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimBackAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimLeanLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float SwimLeanRightAlpha = 0.f;

	/** 0 dry or in the shallows, 1 at the swim line and afloat: how deep he wades (for a deep-water pose of the arms). */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mixer")
	float WadeAlpha = 0.f;

	// ---- The mount ----

	/** True while a mount is under the hero (getting on, riding, getting off). */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mount")
	bool bOnMount = false;

	/** 0 on the ground, 1 seated. */
	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mount")
	float SeatAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mount")
	bool bGettingOn = false;

	UPROPERTY(BlueprintReadOnly, Category = "Hero|Mount")
	bool bGettingOff = false;

	// ---- Clip facts, written by the builder ----

	/** Length of the walk loop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float WalkClipSeconds = 1.f;

	/** Ground speed at which the walk's feet stand still. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float WalkClipSpeed = 160.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RunClipSeconds = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RunClipSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float BackClipSeconds = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float BackClipSpeed = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StrafeClipSeconds = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StrafeClipSpeed = 600.f;

	/** Length of the rider's gallop loop; it is read in step with the mount's stride. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RideClipSeconds = 0.6f;

	/** How many of the mount's strides the rider's gallop loop covers (a whole number). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	int32 RideStridesPerClip = 1;

	/** Lengths of the rider's walk and trot loops: one stride of the mount's gait each. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RideWalkClipSeconds = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RideTrotClipSeconds = 0.6f;

	/** Length of the rider's jump clip (RideJump): the mount's whole flight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RideJumpClipSeconds = 1.f;

	/** Ground a mount covers in one stride, used only when the mount has no animation of its own to follow. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RideStrideLength = 520.f;

	/** One-shot clips played over the mixer on the slot "DefaultSlot". Empty ones are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> JumpStartClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> JumpLandClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> MountUpClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> DismountClip;

	/** The riding sets beyond the shared one, by the name a mount's row gives (FBSMountSpec::RideSet). Written by
	 *  the builder, in the order of its graph's blends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TArray<FName> RideSetNames;

	/** Getting on and off in each of those sets, in the order of RideSetNames: they are made to the mount's own
	 *  height and width. A missing one falls back to the shared clip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TArray<TObjectPtr<UAnimSequenceBase>> RideSetMountUpClips;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TArray<TObjectPtr<UAnimSequenceBase>> RideSetDismountClips;

	/** True when the animation Blueprint was built with the glide pose in its graph (the builder says). Until then
	 *  the game shows a stand-in: the falling pose tipped forward under the wing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	bool bGlideLayer = false;

	/** True when the animation Blueprint was built with the swim in its graph (the builder says). Until then the
	 *  game shows a stand-in: he stands in the water to his chest, and the stride is laid forward when he swims. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	bool bSwimLayer = false;

	/** Lengths of the swim's three loops (A_Hero_SwimIdle, A_Hero_Swim, A_Hero_SwimBack), the speeds over the
	 *  ground the stroke and the backing were made for, and when in the stroke the hands begin the pull (stroke_s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimIdleClipSeconds = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimClipSeconds = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimBackClipSeconds = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimClipSpeed = 360.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimBackClipSpeed = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float SwimStrokeTime = 0.3f;

	/** Length of the glide loop (A_Hero_Glide). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float GlideClipSeconds = 4.f;

	/** The wing opening and the landing out of a glide, played on the slot "DefaultSlot". Empty: the glide pose only
	 *  blends in, and the jump's landing plays. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> GlideOpenClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> GlideLandClip;

	/** The clips' named times: when the wing begins to spread in GlideOpen (open_s), when the boots touch in GlideLand
	 *  (touch_s) and when the wing begins to furl in it (fold_s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float GlideOpenSwitch = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float GlideLandTouch = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float GlideLandFold = 0.4f;

	/** The run's stop: one clip per boot that is down when the push ends. Each begins on the run's pose at its phase. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> RunStopLeftClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TObjectPtr<UAnimSequenceBase> RunStopRightClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RunStopLeftPhase = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float RunStopRightPhase = 0.53f;

	/** Length of the death clip: the corpse is held on its last frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float DeathClipSeconds = 1.4f;

	/** True when the animation Blueprint was built with the second slot and the layered blend (the builder says). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	bool bUpperBodyLayer = false;

	/** Where in the jump start clip the push off begins, and where in the landing clip the feet touch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float JumpPushStart = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float JumpLandStart = 0.f;

	/** Length of a turn clip, and the degrees of turning one loop of it covers (its boots stand still at that). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float TurnClipSeconds = 0.4667f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float TurnClipDegrees = 90.f;

	/** Where in the stride (0 to 1) a gait is entered from standing: its boots are nearest to the idle's there. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StartPhaseForward = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StartPhaseBack = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StartPhaseLeft = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	float StartPhaseRight = 0.2f;

	// ---- Tuning ----

	/** Below this speed the hero walks; the walk shows fully at its own clip speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float WalkToRunStart = 220.f;

	/** At this speed the run shows fully. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float RunFullSpeed = 480.f;

	/** How fast weights follow what the hero does (higher is snappier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float WeightEase = 10.f;

	/** How fast the stride takes over from standing: the capsule is at full speed in a quarter of a second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float WeightEaseStart = 24.f;

	/** Letting go of the keys above this forward speed plays a stop clip; below it the stride just fades into the idle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float StopMinSpeed = 400.f;

	/** Turning on the spot slower than this shows no steps; at TurnFullRate the turn clip shows fully. Degrees a second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float TurnStartRate = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float TurnFullRate = 90.f;

	/** Most lean in a full-speed turn, degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float MaxLean = 12.f;

	/** The slot the one-shot clips play on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	FName OneShotSlot = TEXT("DefaultSlot");

	/** The slot of the actions that leave the legs to the stride, and its own group on the skeleton: clips of one
	 *  group end one another, so in a group of its own an attack survives a jump and a jump survives an attack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	FName UpperBodySlot = TEXT("UpperBody");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	FName UpperBodyGroup = TEXT("UpperBodyGroup");

	/** Faster than this over the ground, or in the air, an action plays from the spine up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float UpperBodyMinSpeed = 60.f;

	/**
	 * Actions that are arms over the idle and nothing else (a draw, a stow). They have no <Name>Upper version and
	 * need none: with the layer in the graph their own clip always plays from the spine up, on the slot UpperBody,
	 * so the legs go on with what they do, standing, turning or running.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	TArray<FName> ArmsOnlyActions = { TEXT("DrawHip"), TEXT("StowHip"), TEXT("DrawHips"), TEXT("StowHips"),
		TEXT("DrawBack"), TEXT("StowBack"), TEXT("DrawBackLeft"), TEXT("StowBackLeft") };

	/**
	 * Actions done standing on the ground (anim-001: Gather; AN, 14 Dec 2026: the six of the hands' work,
	 * Animation/BSHandWork.h). They are not played in the saddle, in the air or afloat, never hold him, and are let go
	 * at once when he moves.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	TArray<FName> GroundActions = { TEXT("Gather"), TEXT("PickGround"), TEXT("PullGround"), TEXT("LiftLow"), TEXT("UseLow"), TEXT("UseWaist"), TEXT("ReachHigh") };

	/** ... but not for the first moment of it: he may still be coming to a stand as it begins (the hands' work starts as he
	 *  brakes from his last step, and another player's copy of him a little later). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning", meta = (ClampMin = "0"))
	float GroundActionGrace = 0.25f;

	/** A ground action is let go once he moves this fast over the ground (cm/s), or leaves it... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning", meta = (ClampMin = "0"))
	float GroundActionStopSpeed = 20.f;

	/** ...over this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning", meta = (ClampMin = "0"))
	float GroundActionStopBlend = 0.12f;

	/** A main-hand piece that is in the hand on this socket is carried upright (StaffHoldAlpha): the staff, the crook. None: never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	FName StaffHoldSocket = TEXT("Gear_StaffR");

	/** How fast the arm goes into and out of the staff's hold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float StaffHoldEase = 8.f;

	/** Landing faster than this over the ground is a running landing: only the touch and the first give of the knees show. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float LandMovingSpeed = 150.f;

	/** Seconds of the landing clip a running landing shows before it blends back into the stride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float LandMovingSeconds = 0.12f;

	/** How long a running landing takes to blend back into the stride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float LandMovingBlendOut = 0.2f;

	/** Seconds the glide pose takes to come in (under the opening clip) and to go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float GlideBlendIn = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float GlideBlendOut = 0.2f;

	/** Seconds the swim takes to come in when he wades in, when he comes out of the air, and to go when he stands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimBlendIn = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimBlendInFromAir = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimBlendOut = 0.3f;

	/** The speeds through the water at which the stroke, the backing and a lean are whole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimStrokeFullSpeed = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimBackFullSpeed = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float SwimLeanFullSpeed = 200.f;

	/** Seconds of the glide's landing clip a running landing shows before the stride takes over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Tuning")
	float GlideLandMovingSeconds = 0.25f;

	/** One line for tests and the log: the class, which one-shot clips are set, what plays on the slot now. */
	virtual FString Describe() const override;

	/**
	 * Actions asked for by name: Attack1H, Attack2H, Shoot, Cast, Channel, Hit, and whatever else a system wants
	 * to call. A name in this map plays its clip; a name that is not is looked for once as the asset
	 * <NamedClipFolder>/<NamedClipPrefix><Name> (A_Hero_Attack1H) and remembered. No such asset: nothing plays.
	 * <Name>Upper is the same action from the spine up (A_Hero_Attack1HUpper), found the same way.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	TMap<FName, TObjectPtr<UAnimSequenceBase>> NamedClips;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	FString NamedClipFolder = TEXT("/Game/BrokenSky/Characters/Hero/Animations");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hero|Clips")
	FString NamedClipPrefix = TEXT("A_Hero_");

	/**
	 * Play the action of this name over the mixer: on the whole body when he stands; from the spine up
	 * (<Name>Upper on the slot UpperBody) while his legs are busy, that is while he moves or is in the air, if the
	 * animation Blueprint has the layer and there is such a clip. Returns the seconds it takes at this rate; 0, and
	 * nothing plays, if there is no clip of that name. The clips' named times (hit_s, recover_s) are in
	 * Content/BrokenSky/Data/hero_clips.json and are the same for both versions; divide them by PlayRate.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hero")
	virtual float PlayAction(FName ClipName, float PlayRate = 1.f, float BlendIn = 0.08f, float BlendOut = 0.15f, int32 Loops = 1) override;

	/** End the action that plays, on the whole body and from the spine up (a cast that is cut short). */
	UFUNCTION(BlueprintCallable, Category = "Hero")
	virtual void StopAction(float BlendOut = 0.2f) override;
	virtual float GetActionTime(FName ClipName, float* OutWeight = nullptr) const override;
	virtual void SetHandReach(const FBSHandReachAsk* Ask) override;
	virtual void StopHands(FName ClipName, float BlendOut) override;
	virtual bool GetHandReachPose(FBSHandReachPose& Out) const override;
	virtual void PauseDraw(bool bPause, float Share) override;
	virtual bool HoldAction(FName ClipName, float Seconds) override;
	virtual bool LetActionGo(float PlayRate) override;
	virtual float ActionAt(FName& ClipName) const override;
	virtual void UseWholeBody(bool bWhole) override { bWholeBody = bWhole; }
	virtual void FollowThrough(float Seconds) override;
	virtual void CarryAs(FName ClipName, float LeftCm = 0.f, bool bInSheath = false) override;
	virtual bool PutAway() override;

	/** How much both arms carry a two-handed weapon now, and each arm bone's turn for it (CarryAs). */
	float CarryAlpha = 0.f;
	TArray<TPair<FName, FQuat>> CarryTurns;
	/** Where the left palm closes on it (CarryAs), and the two palms: the hand sockets, in their hand bones. */
	float CarryLeftCm = 0.f;
	FTransform CarryPalmR = FTransform::Identity;
	FVector CarryPalmL = FVector::ZeroVector;
	/** The clips that keep both hands on the weapon: how much of one shows, where the left palm is in it, and for a gun at the
	 *  shoulder how much of that and which way the barrel points, in the mesh. */
	void UpdateTwoHands();
	/** The weapon's own turn in his fist (FBSWeaponLook::DrawnTurn). */
	FQuat InFist = FQuat::Identity;
	/** The same with nothing playing: a clip made with its weapon (Data/clip_grips.json) turns it in the fist as it goes. */
	FQuat InFistRest = FQuat::Identity;
	/** The weapon in his hand is turned as InFist says, after the pose; the piece is found again by what was written to it. */
	void TurnInFist();
	/** The frame's bones are final: the sheathed blade goes to its scabbard or his hand as they are now, not as they were. */
	void BonesDone();
	FDelegateHandle BonesHandle;
	TWeakObjectPtr<UStaticMeshComponent> TurnedPiece;
	FTransform TurnedRest = FTransform::Identity;
	FTransform TurnedTo = FTransform::Identity;
	/** A blade that lives in its scabbard (CarryAs): how much of it is in there now (1 home, 0 free of it), how firmly the clips
	 *  that play hold the hilt there and the scabbard's mouth, and where the scabbard is on the bone it hangs from. */
	bool bSheathed = false;
	float SheathShare = 0.f;
	float ClipHilt = 0.f;
	float ClipMouth = 0.f;
	FTransform SheathPlace = FTransform::Identity;
	FName SheathBone;
	TWeakObjectPtr<UStaticMeshComponent> SheathPiece;
	bool FindSheath();
	/** The weapon in the scabbard, drawn from it as far as SheathShare says, on the scabbard's bone. */
	FTransform InSheath(float FurtherCm = 0.f) const;
	/** The stance itself, on the whole body while he stands: its bones now, and how far the clip has run. */
	TArray<TPair<FName, FTransform>> StanceBones;
	float StanceSeconds = 0.f;
	void TickStance(float DeltaSeconds);
	/** The left hand's socket, in its bone. */
	FTransform PalmLeft = FTransform::Identity;
	float GripShare = 0.f;
	float GripLeftCm = 0.f;
	float ShoulderShare = 0.f;
	FVector ShoulderWay = FVector::RightVector;

	/**
	 * Dead: the clip Death plays once and its last frame is held until he is alive again (SetDead(false)), whatever
	 * else is asked of the slots meanwhile. Returns true if there is a death clip to show.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hero")
	virtual bool SetDead(bool bNowDead) override;

	/** True if a clip of this name is there to be played. Also finds its from-the-spine-up version now, not mid-swing. */
	UFUNCTION(BlueprintPure, Category = "Hero")
	virtual bool HasNamedClip(FName ClipName) override;

	virtual FString DescribeDeathFix() const override;

	/** The death fix for the pose the step is about to lay it on (BSDeathFix.h): each bone's turn and the body's lift in
	 *  centimetres up, their share already in them. The step asks in the worker's PreEvaluateAnimation (game thread,
	 *  after the frame's montages moved on and NativeUpdateAnimation chose the sets for this frame's body), with Ahead 0;
	 *  while the death clip runs the keys are read Ahead seconds further on (capped at the clip's end). */
	void GetDeathFixAhead(float Ahead, TArray<TPair<FName, FQuat>, TInlineAllocator<8>>& OutTurns, float& OutLiftCm) const;

	// IBSActionAnimator: what the other systems read of the hero's clips
	virtual bool IsActionPlaying(FName ClipName) const override;
	virtual bool GetGait(FBSAnimGait& Out) const override;
	virtual bool GetMoveClips(FBSMoveClips& Out) const override;
	virtual float GetTurnBendShare() const override { return MaxLean > 0.f ? Lean / MaxLean : 0.f; }
	virtual const FBSRiderFitPose* GetRiderFitPose() const override { return &RiderFit; }

protected:
	/** Riding: the back of the mount under him, which his cloak and tail may not enter (the mount's profile in sway.json). */
	virtual void GatherSwayCapsules(TArray<FBSSwayWorldCapsule, TInlineAllocator<2>>& Out) const override;
	virtual bool SwayRiding() const override { return bOnMount; }

	/** A dead body lies as its death clip lays it, whatever the ground. */
	virtual bool GroundFitWanted() const override { return !bDead; }

	/** The fit's step with the death fix before it (BSDeathFix.h): the arms are turned on the graph's pose first. */
	virtual TSharedPtr<FBSPoseStep> MakePoseStep() override;

private:
	// A visual nock only, on the component that actually evaluates the clip.
	TWeakObjectPtr<UAnimMontage> ShotMontage;
	TWeakObjectPtr<UStaticMeshComponent> ArrowPieces[3];
	FVector ReleasePoint = FVector::ZeroVector;
	FVector ReleaseAxis = FVector::ForwardVector;
	bool bArrowLoose = false;
	float ReleaseAt = 0.f;
	float NockAt = .19f;
	void FollowShot(FName Clip, UAnimMontage* Montage);
	void HideArrow();
	void ClearArrow();

	friend struct FBSHeroPoseStep;
	FName StrideMesh;
	const struct FBSHeroStride* BodyGait = nullptr;

	UAnimSequenceBase* FindNamedClip(FName ClipName);

	/** The hero this animates and his mount, glide and swim, found when the owner changes, not every frame. */
	TWeakObjectPtr<APawn> PartsOf;
	TWeakObjectPtr<class UBSMountComponent> HeroMount;
	TWeakObjectPtr<class UBSGlideComponent> HeroGlide;
	TWeakObjectPtr<class UBSSwimComponent> HeroSwim;

	/** In the saddle now, asked of the mount itself. bOnMount is the last update's note of it, and that can be old: an AI
	 *  player's body is updated only while it is drawn. */
	bool RidesNow() const;

	/** The staff's hold: what the hero carries is asked a few times a second, not every frame. */
	float StaffHoldCheckLeft = 0.f;
	bool bStaffInHand = false;
	FName CarryName;
	/** The last jump, landing or stop on the slot: no action, his arms go on carrying through it. */
	TWeakObjectPtr<class UAnimMontage> StepShot;

	/** PlayFor: seconds of the clip to show before it blends out; negative plays it to its end. */
	/** Plays a clip once on the one-shot slot. `What` names the clip's job: when the clip is not set, that is
	 *  logged as an error once (a missing clip is otherwise silent: the hero simply does not move). */
	void PlayOneShot(UAnimSequenceBase* Clip, float StartAt, float BlendIn, float BlendOut, float PlayRate = 1.f, float PlayFor = -1.f,
		const TCHAR* What = nullptr);

	float RideCycle = 0.f;
	float LastMountPhase = -1.f;
	float TurnPhase = 0.f;
	bool bDead = false;
	bool bDeathPlays = false;
	bool bDeathHeld = false;
	float DeadSeconds = 0.f;

	/** The death fix (pig-fall-002, BSDeathFix.h): the sets for his left arm, his right arm and his whole body, chosen
	 *  by his race, his sex and what he holds, and looked at again a few times a second while it shows; the clip's second
	 *  the pose is at (the death montage's own place, and the clip's end as the graph's hold comes in), whether the clip
	 *  still runs, its share of the pose (the death poses' share: his death clip on the slot and the graph's hold), and
	 *  the turns and lift at that second (what DescribeDeathFix tells). */
	void UpdateDeathFix(const class IBSHeroPawn* Body, float DeltaSeconds);
	const struct FBSDeathFixSet* DeathFixSets[3] = { nullptr, nullptr, nullptr };
	TWeakObjectPtr<class UAnimMontage> DeathMontage;
	TWeakObjectPtr<class UAnimMontage> BowDraw;
	TWeakObjectPtr<class UAnimMontage> Preparing;
	/** The action that is held (HoldAction), its name, and the one that began last. */
	TWeakObjectPtr<class UAnimMontage> HeldAction;
	FName HeldName;
	TWeakObjectPtr<class UAnimMontage> LastAction;
	FName LastActionName;
	bool bOnlyUpper = false;
	bool bWholeBody = false;
	/** How much of the action combat's sprint shows: a longer stride and a lean into it. */
	float SprintAlpha = 0.f;
	TWeakObjectPtr<class UAnimMontage> Flurry;
	TWeakObjectPtr<class UAnimMontage> Brace;
	bool bBraceRequested = false;
	bool bBraceHeld = false;
	void UpdateBrace(const ACharacter& Hero);
	float FlurryAt = -1.f;
	float SnapAt = 0.f;
	float DrawRate = 1.f;
	bool bDrawStopped = false;
	float DeathFixSeconds = 0.f;
	float DeathFixShare = 0.f;
	float DeathFixCheckLeft = 0.f;
	/** Whose sets they are: a body that changes while it lies dead (a test's BSBody) gets its own in the same frame. */
	FName DeathFixRace;
	bool bDeathFixFemale = false;
	bool bDeathFixLive = false;
	bool bDeathClipRuns = false;
	TArray<TPair<FName, FQuat>, TInlineAllocator<8>> DeathTurns;
	float DeathLiftCm = 0.f;
	float UpperTimeLeft = 0.f;
	float UpperBlendIn = 0.08f;
	float UpperBlendOut = 0.15f;
	bool bUpperStopPending = false;
	float StopSecondsLeft = 0.f;
	bool bWasPushing = false;
	bool bWasInAir = false;
	bool bWasGliding = false;
	bool bWasGettingOn = false;
	bool bWasGettingOff = false;
	double UpdatedAt = -1.0;         // (the world's time at the last update: a body nobody sees has none)
};
