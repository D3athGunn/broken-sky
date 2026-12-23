#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Animation/AnimInstance.h"   // the callers cast a mesh's UAnimInstance to this
#include "BSActionAnimator.generated.h"

struct FBSHandReachAsk;
struct FBSHandReachPose;
struct FBSRiderFitPose;
struct FBSSwayProfile;

/** Where a body's stride is now and how much of each gait it shows (the weights are eased already). */
struct FBSAnimGait
{
	/** True for a mount's or a beast's clips (UBSMountAnimInstance: trot, gallop, hooves); false for a hero's. */
	bool bMount = false;
	/** 0 to 1 through one stride of the gait that leads. */
	float Phase = 0.f;
	float IdleWeight = 1.f;
	float WalkWeight = 0.f;
	/** A hero's run. */
	float RunWeight = 0.f;
	/** A mount's trot and gallop. */
	float TrotWeight = 0.f;
	float GallopWeight = 0.f;
	float BackWeight = 0.f;
	/** A mount's jump: how much of it shows, where its clip is, and the clip's length. */
	float AirAlpha = 0.f;
	float AirTime = 0.f;
	float AirClipSeconds = 1.f;
	/** A mount's gallop clip: its length and the ground it covers a second at its own speed. */
	float GallopClipSeconds = 0.f;
	float GallopClipSpeed = 0.f;
};

/** The clips a hero's ways of moving have (the glide's and the swim's layers), for the components that time by them. */
struct FBSMoveClips
{
	bool bGlideLayer = false;
	bool bGlideOpenClip = false;
	bool bGlideLandClip = false;
	float GlideOpenSwitch = 0.f;
	float GlideLandTouch = 0.f;
	float GlideLandFold = 0.f;
	bool bSwimLayer = false;
	float SwimClipSeconds = 1.f;
	float SwimClipSpeed = 1.f;
	float SwimBackClipSeconds = 1.f;
	float SwimBackClipSpeed = 1.f;
	float SwimStrokeTime = 0.f;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBSActionAnimator : public UInterface
{
	GENERATED_BODY()
};

/**
 * What other systems ask of a body's animation: play a named action or clip, hold the dead pose, change the stance, and
 * read where its stride is. Every animation instance of the game has it (UBSSwayAnimInstance, and so the ground fit, the
 * hero's and the mounts'); each kind answers what it can and leaves the rest at these defaults, which do nothing.
 * Reached with Cast<IBSActionAnimator>(Mesh->GetAnimInstance()), so no system needs another's animation class.
 */
class BROKENSKY_API IBSActionAnimator
{
	GENERATED_BODY()

public:
	/** A short upper-body response. Away is in world space. This never owns movement or a montage slot. */
	virtual void ReactToContact(const FVector& Away, float Strength, bool bLethal) {}

	/** A held bow pauses just its own draw, never locomotion or another action. */
	virtual void PauseDraw(bool bPause, float Share) {}

	/** This action's clip is shown at Seconds of its own and kept there, from the spine up, until it is let go: a charged blow,
	 *  a drawn bow. Asked for every frame while it is held; false if it cannot play. */
	virtual bool HoldAction(FName ClipName, float Seconds) { return false; }

	/** Both arms carry what is in the hand as this clip has them, under every action; none: as the body's own graph does.
	 *  LeftCm: where the left palm closes on it, along the weapon from the right palm; 0: as the clip has it.
	 *  bSheathed: the blade stays in the scabbard at his hip, the right hand on its hilt and the left at the scabbard's mouth. */
	virtual void CarryAs(FName ClipName, float LeftCm = 0.f, bool bSheathed = false) {}

	/** He runs out of a blow with the blade still out: his arms put it away while his legs run. False if it is home, or has none. */
	virtual bool PutAway() { return false; }

	/** While true an action moves the whole body even if he was running as it began: he plants his feet and strikes. */
	virtual void UseWholeBody(bool bWhole) {}

	/** The blow has landed: what is left of its clip takes so many seconds, so that a fast strike does not snap away. */
	virtual void FollowThrough(float Seconds) {}

	/** The held action goes on from where it is, at this rate; false if none is held. */
	virtual bool LetActionGo(float PlayRate) { return false; }

	// ---- A hero's actions (UBSHeroAnimInstance)

	/** Play the action of this name; the seconds it takes at this rate, 0 if there is no clip of that name. */
	virtual float PlayAction(FName ClipName, float PlayRate = 1.f, float BlendIn = 0.08f, float BlendOut = 0.15f, int32 Loops = 1) { return 0.f; }

	/** Where the last action's clip is now, in its own seconds, and which clip that is; -1 when it no longer plays. */
	virtual float ActionAt(FName& ClipName) const { return -1.f; }

	/** End the action that plays. */
	virtual void StopAction(float BlendOut = 0.2f) {}

	/** True if an action of this name is there to be played. */
	virtual bool HasNamedClip(FName ClipName) { return false; }

	/** True while the action of this name plays: on the whole body's slot, or from the spine up with nothing on the whole body's. */
	virtual bool IsActionPlaying(FName ClipName) const { return false; }

	/** Where the action of this name is now, in its clip's own seconds; under zero while it does not play (one that is
	 *  being let go counts till it is gone: OutWeight is how much of it still shows). Asked for twice, it is the one that
	 *  began last, never the first that still fades. */
	virtual float GetActionTime(FName ClipName, float* OutWeight = nullptr) const { return -1.f; }

	/** The hands' work (UBSHandWorkSubsystem): while this clip plays, the hands are brought to these places in the world;
	 *  null lets them go. A body that has no hands of the hero's does nothing. */
	virtual void SetHandReach(const FBSHandReachAsk* Ask) {}

	/** Lets that clip go within these seconds, and nothing else that plays (a cast may have begun over it). */
	virtual void StopHands(FName ClipName, float BlendOut) {}

	/** That reach for the frame that is being made, in the mesh's own space; false while nothing is reached for. */
	virtual bool GetHandReachPose(FBSHandReachPose& Out) const { return false; }

	// ---- A beast's clips (UBSMountAnimInstance)

	/** Play a one-shot clip of this name; false if there is none or the body is dead. PlayFor is in seconds as they pass
	 *  (not the clip's own), PlayRate how many times faster than it was made the clip plays. */
	virtual bool PlayClip(FName Name, float BlendIn = 0.05f, float BlendOut = 0.2f, float PlayFor = -1.f, float PlayRate = 1.f) { return false; }

	/** Where the one-shot clip of this name is now, in the clip's own seconds; under zero while it does not play. */
	virtual float GetClipTime(FName Name) const { return -1.f; }

	/** Bring the one-shot clip of this name forward to Seconds of its own, never back; false while it does not play.
	 *  (A blow that lands by a clock holds both bodies from its very frame: the clip is brought to where that frame
	 *  would have shown it, or the body is held in the pose of the frame before, a foot still in the air.) */
	virtual bool BringClipTo(FName Name, float Seconds) { return false; }

	/**
	 * A walk with a start and a stop of its own (the demon's WalkStart and WalkStop): whoever moves the body says where
	 * its legs are, by the ground it has covered, so that a foot that stands in the clip stands on the floor.
	 * Clip: the start's or the stop's clip, read at Seconds (the clip's own). None with Phase from 0 to 1: the walk
	 * itself at that place in its stride. None with Phase under zero: the legs are the mixer's again (it stands).
	 * BlendIn is taken when a clip begins, BlendOut when it gives way to the walk or to standing.
	 */
	virtual void HoldGait(FName Clip, float Seconds, float Phase, float BlendIn = 0.2f, float BlendOut = 0.3f) {}

	/** A bone held at a place in the mesh's own space whatever the clips say, by Weight (0 lets it go): a thrown sword
	 *  that lies must not hang on the arm that threw it. */
	virtual void PinBone(FName Bone, const FTransform& InMesh, float Weight) {}

	/** The feet that hold the floor (a body whose clips stand differently from each other, the demon's: every blend
	 *  between two of them carried his standing feet 10 to 27 cm over the floor). Bones: four names a leg, the upper and
	 *  the lower bone, the ankle and the toe joint; ToeRestCm: the toe joint's height over the mesh's floor while the
	 *  foot stands. HoldFeet(true): while the body stands or walks, a foot that stands stays where it stands in the
	 *  world, its leg bent to it, until its clip lifts it. Under a one-shot clip (PlayClip) a standing foot keeps the
	 *  offset it has and moves as the clip moves it. */
	virtual void SetStandingFeet(const TArray<FName>& Bones, float ToeRestCm) {}
	virtual void HoldFeet(bool bHold) {}
	/** For a measure: how far from its clip's place the foot held furthest is shown now (cm over the floor), and how
	 *  often a held foot has been let go because its leg would not reach, since the instance was made (a foot let go
	 *  comes back to its clip's place in a few frames: a slide one can see). */
	virtual float GetFeetHeldOffCm() const { return 0.f; }
	virtual int32 GetFeetLetGoCount() const { return 0; }

	/** True if a one-shot clip of this name is there. */
	virtual bool HasClip(FName Name) const { return false; }

	/** End the one-shot clip that plays, blended out over BlendOut (a dog that barks sets off: its legs are the gait's again). */
	virtual void StopClip(float BlendOut = 0.2f) {}

	/** Show a stance (Idle, Graze, Alert, Charge); false if this body has no stances. */
	virtual bool ShowStance(FName NewStance) { return false; }

	/** Where a beast that stands holds its head and neck: -1 (to its left) to 1 (to its right) of its full bend, 0 straight (the stable's animals). */
	virtual void SetLookBend(float Share) {}

	// ---- Any body

	/** Dead: the death clip plays and its last frame is held; alive again with false. False if there is no death clip to show. */
	virtual bool SetDead(bool bNowDead) { return false; }

	/** For the tests (pig-fall-002): the death fix laid on now, "<left arm's set>,<right arm's set>,<body's set>" (each a
	 *  name or none), its share of the pose (0 to 1), the second of the clip it is at and the body's lift; empty for a
	 *  body that has none. */
	virtual FString DescribeDeathFix() const { return FString(); }

	/** A mesh that follows this body's pose was put on or taken off (the sway looks at its chains again). */
	virtual void SwayFollowersChanged() {}

	/** The body's sway profile (sway.json), or null. */
	virtual const FBSSwayProfile* GetSwayProfileData() const { return nullptr; }

	/** The stride and the gaits now; false for a body whose clips have no stride (it fills nothing). */
	virtual bool GetGait(FBSAnimGait& Out) const { return false; }

	/** A hero's glide and swim clips; false for any other body. */
	virtual bool GetMoveClips(FBSMoveClips& Out) const { return false; }

	/** How far the body bends into its turn, -1 to 1 of the most it bends (a hero's lean, a mount's bend). */
	virtual float GetTurnBendShare() const { return 0.f; }

	/** The normal of the ground as the body stands on it (a mount under its rider); up for a body not fitted to the ground. */
	virtual FVector GetBodyGroundNormal() const { return FVector::UpVector; }

	/** Share of its top speed the body keeps on the slope it climbs; 1 for a body not fitted to the ground. */
	virtual float GetClimbSpeedShare() const { return 1.f; }

	/** A rider's fit to the saddle this frame, or null for a body that rides nothing. */
	virtual const FBSRiderFitPose* GetRiderFitPose() const { return nullptr; }

	/** One line for tests and the log about the actions; empty for a body that has none. */
	virtual FString Describe() const { return FString(); }

	/** A few words about the one-shot clips, for a body's description: " (n clips by name, death held)"; empty for none. */
	virtual FString DescribeClips() const { return FString(); }
};
