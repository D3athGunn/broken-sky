#pragma once

#include "CoreMinimal.h"
#include "BSGroundFitAnimInstance.h"
#include "BSMountedGait.h"
#include "BSMountAnimInstance.generated.h"

class UAnimSequenceBase;

/**
 * A mount's animation, worked out in C++, on the same plan as the hero's (BSHeroAnimInstance): the animation
 * Blueprint is only a mixer that reads each gait clip at the time given here and blends by the alphas given
 * here. The mount's mesh is a component of the hero that rides it, so these numbers are the hero's motion.
 * Each mount has its own skeleton and its own animation Blueprint, all children of this class.
 *
 * The same body walks free as a creature of the zone (ABSCreature): then the numbers are the creature's own
 * motion, and it has a stance (grazing, watching), one-shots by name (a flinch, an attack) and a death that
 * holds its last frame. A creature's Blueprint is built by Tools/Mounts/build_mount_abp.py --creature.
 *
 * Gaits: Idle -> (Walk by BlendWalk) -> (Trot by BlendTrot) -> (Gallop by BlendGallop) -> (Back by BlendBack).
 * Feet do not slide: every gait clip is read at a place in the stride (Phase, 0 to 1) that advances with the
 * ground covered, and each clip says at which speed its feet stand still. The rider's clips are read at the
 * same Phase (BSHeroAnimInstance takes it from here), so rider and mount stay in step.
 *
 * Clip facts (the "Clips" category) are written into the Blueprint's class defaults by the builder script
 * from the animation export. Speeds are centimetres a second, times seconds, angles degrees.
 */
UCLASS()
class BROKENSKY_API UBSMountAnimInstance : public UBSGroundFitAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// ---- What the mount does (measured every frame) ----

	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	float GroundSpeed = 0.f;

	/** Speed along the facing: negative when backing. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	float ForwardSpeed = 0.f;

	/** Ground speed as a share of the top speed, 0 to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	float SpeedShare = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	bool bMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	bool bInAir = false;

	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	float VerticalSpeed = 0.f;

	/** Degrees a second the mount turns, right positive. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	float TurnRate = 0.f;

	/** True while a rider sits (not while one climbs on or off). */
	UPROPERTY(BlueprintReadOnly, Category = "Mount")
	bool bRidden = false;

	// ---- The mixer's inputs (what the Blueprint's graph reads) ----

	/** Weights of the gaits; they add up to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float IdleWeight = 1.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float WalkWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float TrotWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float GallopWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BackWeight = 0.f;

	/** The same weights as a chain of two-way blends: each is the share of its pose against all blended before it. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BlendWalk = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BlendTrot = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BlendGallop = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BlendBack = 0.f;

	/** Place in the stride, 0 to 1. The rider reads it too. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float Phase = 0.f;

	/** The time to read each gait clip at: Phase times the clip's length. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float WalkTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float TrotTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float GallopTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BackTime = 0.f;

	/** 0 on the ground, 1 in the air, eased. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float AirAlpha = 0.f;

	/** The time to read the flight clip (JumpAir) at. It follows the vertical speed: the clip's start is leaving
	 *  the ground, its middle the top of the jump, its end coming down as fast as it went up. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float AirTime = 0.f;

	/** Bend into a turn, -1 (left) to 1 (right), eased: for the spine's bend, the head's lead and the lean. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float TurnBend = 0.f;

	/** The same bend split for two additive or blended poses: how much of the left bend, how much of the right. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BendLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float BendRight = 0.f;

	// ---- Clip facts, written by the builder ----

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float WalkClipSeconds = 1.1f;

	/** Ground speed at which the walk's hooves stand still. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float WalkClipSpeed = 170.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float TrotClipSeconds = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float TrotClipSpeed = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float GallopClipSeconds = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float GallopClipSpeed = 1150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float BackClipSeconds = 1.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float BackClipSpeed = 150.f;

	/** One-shot clips played over the mixer on the slot "DefaultSlot". Empty ones are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	TObjectPtr<UAnimSequenceBase> AppearClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	TObjectPtr<UAnimSequenceBase> JumpStartClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	TObjectPtr<UAnimSequenceBase> JumpLandClip;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float JumpPushStart = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float JumpLandStart = 0.f;

	/** Length of the flight clip (JumpAir). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	float AirClipSeconds = 1.f;

	// ---- Tuning ----

	/** Speeds at which the walk gives way to the trot and the trot to the gallop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float WalkToTrotStart = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float TrotFullSpeed = 380.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float TrotToGallopStart = 520.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float GallopFullSpeed = 820.f;

	/** How fast weights follow what the mount does (higher is snappier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float WeightEase = 7.f;

	/** Turn rate, degrees a second, at which the bend is full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	float FullBendTurnRate = 110.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning")
	FName OneShotSlot = TEXT("DefaultSlot");

	// ---- The same body walking free (a zone creature) ----

	/** 1 while it grazes, 1 while it watches: blended over the idle, eased. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float GrazeAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float AlertAlpha = 0.f;

	/** 1 when dead: the death clip is read at DeathTime, which runs to the clip's end and stays there. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float DeadAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float DeathTime = 0.f;

	/** 1 while it charges (the stance "Charge"): the run is replaced by the charge, on the same stride; eased. */
	UPROPERTY(BlueprintReadOnly, Category = "Mount|Mixer")
	float ChargeAlpha = 0.f;

	/** The death clip's length, written by the builder when it puts the clip into the graph. 0: this Blueprint has no death. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips", meta = (Units = "s"))
	float DeathClipSeconds = 0.f;

	/** One-shots played by name (Hit, an attack ...), written by the builder from the export. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mount|Clips")
	TMap<FName, TObjectPtr<UAnimSequenceBase>> NamedClips;

	/** Faster than this over the ground a one-shot played by name is cut to RunningClipSeconds (a flinch at a gallop is a twitch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning", meta = (Units = "cm/s"))
	float RunningClipSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mount|Tuning", meta = (Units = "s"))
	float RunningClipSeconds = 0.2f;

	/** "Idle", "Graze", "Alert" or "Charge". Graze and Alert show only while the body stands, Charge while it runs. */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	void SetStance(FName NewStance) { Stance = NewStance; }

	UFUNCTION(BlueprintPure, Category = "Mount")
	FName GetStance() const { return Stance; }

	/** True if NamedClips has a clip of that name. */
	UFUNCTION(BlueprintPure, Category = "Mount")
	virtual bool HasClip(FName Name) const override;

	/**
	 * Plays a one-shot of NamedClips on the slot; false if there is none of that name or the body is dead.
	 * PlayFor cuts it short (seconds as they pass); negative leaves it whole, or RunningClipSeconds long while the
	 * body runs. PlayRate: how many times faster than it was made the clip plays (the demon's Stomp, 1.5).
	 */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	virtual bool PlayClip(FName Name, float BlendIn = 0.05f, float BlendOut = 0.2f, float PlayFor = -1.f, float PlayRate = 1.f) override;

	/**
	 * Dead: the death clip runs once and its last frame stays. Alive again: back to the mixer.
	 * False if this Blueprint has no death clip (DeathClipSeconds is 0): the caller lays the body down itself.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mount")
	virtual bool SetDead(bool bNowDead) override;

	/** Ends the one-shot on the slot, blended out; the mixer has the whole body again. */
	virtual void StopClip(float BlendOut = 0.2f) override;

	UFUNCTION(BlueprintPure, Category = "Mount")
	bool IsDead() const { return bDead; }

	// IBSActionAnimator: what the other systems read of the mount's clips
	virtual bool GetGait(FBSAnimGait& Out) const override;
	virtual bool ShowStance(FName NewStance) override { SetStance(NewStance); return true; }
	virtual void SetLookBend(float Share) override { LookBend = FMath::Clamp(Share, -1.f, 1.f); }
	virtual float GetTurnBendShare() const override { return TurnBend; }
	virtual FString DescribeClips() const override;
	virtual float GetClipTime(FName Name) const override;
	virtual bool BringClipTo(FName Name, float Seconds) override;
	virtual void HoldGait(FName Clip, float Seconds, float WalkPhase, float BlendIn = 0.2f, float BlendOut = 0.3f) override;
	virtual void PinBone(FName Bone, const FTransform& InMesh, float Weight) override;
	virtual void SetStandingFeet(const TArray<FName>& Bones, float ToeRestCm) override { FeetBones = Bones; FeetToeRestCm = ToeRestCm; }
	virtual void HoldFeet(bool bHold) override { bFeetWanted = bHold; }
	virtual float GetFeetHeldOffCm() const override { return FeetHeldOffCm; }
	virtual int32 GetFeetLetGoCount() const override { return FeetLetGoCount; }

protected:
	/** A dead body lies as its death clip lays it, whatever the ground. */
	virtual bool GroundFitWanted() const override { return !bDead; }

	/** The ground's fit, then the feet that hold the floor (SetStandingFeet), then a pinned bone (PinBone). */
	virtual TSharedPtr<FBSPoseStep> MakePoseStep() override;

private:
	friend struct FBSMountStep;
	FBSMountedGait RiddenStep;

	/** The held gait's own part of the frame's update: the start's or the stop's clip on the slot at the time it is
	 *  held at, and what lies under it. Returns 0 the mixer's own weights, 1 standing alone, 2 the walk alone. */
	int32 UpdateHeldGait(float DeltaSeconds);

	void PlayOneShot(UAnimSequenceBase* Clip, float StartAt, float BlendIn, float BlendOut, float PlayRate = 1.f, float PlayFor = -1.f);

	bool bWasInAir = false;
	bool bAppeared = false;
	FName Stance = TEXT("Idle");
	bool bDead = false;
	bool bYawKnown = false;
	float LastYaw = 0.f;
	/** A standing beast's head to one side (SetLookBend): added to the bend of its turn. */
	float LookBend = 0.f;

	/** SetStandingFeet and HoldFeet: four bones a leg, the toe joint's height while a foot stands, and whether the
	 *  body's owner wants its standing feet held now (FBSMountStep does it, in the animation's thread). */
	TArray<FName> FeetBones;
	float FeetToeRestCm = 0.f;
	bool bFeetWanted = false;
	/** What the pose step last found (it writes them before each frame's pose, on the game thread): GetFeetHeldOffCm,
	 *  GetFeetLetGoCount. */
	mutable float FeetHeldOffCm = 0.f;
	mutable int32 FeetLetGoCount = 0;

	/** HoldGait: the clip held now (none: the walk, or nothing), its time, the walk's phase (under zero: none), the blends. */
	FName GaitClip;
	float GaitSeconds = 0.f;
	float GaitPhase = -1.f;
	float GaitBlendIn = 0.2f;
	float GaitBlendOut = 0.3f;
	/** The clip that plays on the slot for the held gait, its montage, and how long it has been held. */
	FName GaitShownClip;
	TWeakObjectPtr<class UAnimMontage> GaitMontage;
	float GaitClipAge = 0.f;

	/** PinBone: the bone, its place in the mesh's space and by how much. */
	FName PinnedBone;
	FTransform PinnedInMesh = FTransform::Identity;
	float PinnedWeight = 0.f;

	/** The body this animates, and its mount component when it is a hero's (the rider's), found when the body changes. */
	TWeakObjectPtr<const AActor> PartsOf;
	TWeakObjectPtr<const class UBSMountComponent> RiderMount;
};
