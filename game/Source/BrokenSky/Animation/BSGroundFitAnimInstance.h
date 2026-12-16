#pragma once

#include "CoreMinimal.h"
#include "BSSwayAnimInstance.h"
#include "BSGroundFit.h"
#include "BSGroundLine.h"
#include "BSGroundFitAnimInstance.generated.h"

class UBSGroundFitAnimInstance;

/**
 * The fit as a step of the animation's worker (FBSPoseStep): the graph's pose, then the fit (FBSGroundSolver), then
 * the sway of the loose parts on the fitted pose, all in the animation's thread.
 */
struct FBSGroundStep : public FBSPoseStep
{
	FBSGroundSolver Ground;
	FBSGroundInput GroundInput;
	FBSGroundSettings GroundSettings;
	float GroundSeconds = 0.f;

	/** The ground under the body (BSGroundLine.h). bLinePending: the game thread has made LineFrame ready and Evaluate
	 *  asks for the ground itself, before the fit. CheckLine, CheckInput: bs.GroundOnWorker 2, the other way's result. */
	FBSGroundLine Line;
	FBSGroundFrame LineFrame;
	bool bLinePending = false;
	bool bLineCompared = false;
	FBSGroundLine CheckLine;
	FBSGroundInput CheckInput;
	void StepLine();

	FVector Contact = FVector::ZeroVector;
	FCompactPoseBoneIndex Bend{INDEX_NONE}, Follow{INDEX_NONE};
	int32 ContactSerial = -1;
	bool bLongNeck = false;
	bool bGroundActive = false;

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual void Evaluate(FPoseContext& Output, const FTransform& ComponentToWorld) override;
	virtual void PostEvaluate(UAnimInstance* Instance) override;
};

/**
 * The parent of the game's animation classes (the hero's mixer and the mount's, which the zone's creatures wear
 * too): whatever the body, it takes the ground it stands on (BSGroundFit.h). The class takes the body's profile from
 * Content/BrokenSky/Data/ground.json by the mesh's name, then by the skeleton's; a body with no profile pays nothing.
 *
 * Fitted: a body that walks (the character movement's walking mode, on a floor), whose mesh stands on its capsule's
 * bottom (not a rider on a socket, not a body lifted onto a seat) and whose class wants it (GroundFitWanted: not
 * dead). The player's hero and his mount always; everybody else near the camera and in view, and a mount or creature
 * a little farther with its body's pitch alone (FBSGroundSettings).
 *
 * What others may read, on the game thread (the sway of a cloak, a camera): GetGroundNormal, GetGroundPitchDeg,
 * GetGroundRollDeg (the ground under the body, eased), GetBodyPitchDeg, GetBodyRollDeg, GetBodyNormal (what the body
 * took of it) and GetGroundFitWeight.
 */
UCLASS(Abstract)
class BROKENSKY_API UBSGroundFitAnimInstance : public UBSSwayAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void ReactToContact(const FVector& Away, float Strength, bool bLethal) override;

	/** Off for a body that should stand as its clips have it (the class default; ground.json's "mode" is the game's switch). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ground")
	bool bGroundFit = true;

	/** The ground's face under the body, eased; straight up while the body is not fitted. World space. */
	FVector GetGroundNormal() const;

	/** The ground's pitch along the body's facing (rising ahead is positive) and its roll (rising to the right is positive), degrees. */
	float GetGroundPitchDeg() const { return GroundWeight > 0.f ? FMath::RadiansToDegrees(FMath::Atan(GroundTold.PlaneA)) : 0.f; }
	float GetGroundRollDeg() const { return GroundWeight > 0.f ? FMath::RadiansToDegrees(FMath::Atan(GroundTold.PlaneB)) : 0.f; }

	/** What the body took of it, as written into the last pose: degrees, and the body's own up. */
	float GetBodyPitchDeg() const { return BodyPitchDeg; }
	float GetBodyRollDeg() const { return BodyRollDeg; }
	FVector GetBodyNormal() const;

	/** The body's up from the ground alone, without the lean into a turn (a rider is righted against this). */
	virtual FVector GetBodyGroundNormal() const override;

	/** The share of its level speed the body keeps on the climb it is on now: 1 on the level and downhill (BSGroundClimb.h). */
	virtual float GetClimbSpeedShare() const override { return GroundTold.ClimbShare; }

	/** The same for a character: of the body that carries its capsule (its mount when it rides); 1 when nothing is fitted. */
	static float ClimbSpeedShareOf(const class ACharacter* Body);

	/**
	 * The class that reads the clips tells the fit how much ground one whole stride of theirs covers now (two steps,
	 * centimetres of the world) and is told the share of it the body takes: 1 everywhere but on a told flight of stairs,
	 * where a body whose profile says stride_to_tread steps a tread at a time. Advance the clips by the ground covered
	 * over (the stride times this share), and no foot slides.
	 */
	float TakeGroundStride(float StrideCm) { GroundStrideCm = StrideCm; return GroundTold.StrideShare; }
	float GetStrideShare() const { return GroundTold.StrideShare; }

	/** The lean into a turn, degrees, right positive, eased; and how far a landing has the body sunk now, centimetres. */
	float GetLeanDeg() const { return GroundTold.LeanDeg; }
	float GetLandSinkCm() const { return SinkCm; }

	/** How far the body is drawn back from a wall ahead now, centimetres. */
	float GetNoseBackCm() const { return BackCm; }

	/**
	 * How far a body would have to be drawn back along its facing for no bone's skin to stand in a wall ahead
	 * (not limited; 0: nothing ahead). Applied: how far it is drawn back in the pose that is read (the bones are taken
	 * as the clips have them). OutWhat, if given: the foremost bone, its reach and the wall's distance, as text.
	 */
	static float NoseBackWanted(const ACharacter* Body, const USkeletalMeshComponent* Mesh, const FBSGroundProfile& Spec, float Applied, FString* OutWhat = nullptr);

	/** 0 the clips, 1 fitted (eased over FBSGroundSettings::FadeSeconds); and the same for the feet (0 in the far fit). */
	float GetGroundFitWeight() const { return GroundWeight; }
	float GetGroundFeetWeight() const { return FeetWeight; }

	/**
	 * How far the fit draws the body over where its capsule has it, centimetres of the world (under it: negative), as
	 * given to the last pose. A check reads it: a body is where it is drawn, not where its capsule is.
	 */
	float GetBodyLiftCm() const { return LiftCm; }

	/** The same for a character: of the body that carries its capsule (its mount when it rides); 0 when nothing is fitted. */
	static float BodyLiftCmOf(const class ACharacter* Body);

	/** How far the body sank for a foot to reach, centimetres. */
	float GetGroundDropCm() const { return DropCm; }

	const FBSGroundProfile* GetGroundProfileData() const { return GroundProfile.Get(); }
	const TArray<FBSGroundLegState, TInlineAllocator<FBSGroundSolver::MaxLegs>>& GetGroundLegs() const { return LegStates; }

	/** One line: the profile, the legs found on this mesh, the weights, the ground's line and what the body took. */
	FString DescribeGround() const;

protected:
	virtual TSharedPtr<FBSPoseStep> MakePoseStep() override;

	/** False while the body should stand as its clips have it whatever the ground (a dead body lies as its clip lays it). */
	virtual bool GroundFitWanted() const { return true; }

private:
	friend struct FBSGroundStep;
	FVector ContactWay = FVector::ZeroVector;
	FVector ContactFrom = FVector::ZeroVector;
	FVector ContactNow = FVector::ZeroVector;
	double ContactStart = -1.;
	float ContactSeconds = 0.f;

	/** Game thread, before the frame's update: who is fitted, and the ground asked for (or made ready to be, BSGroundLine.h). */
	void BuildGroundInput(FBSGroundStep& Proxy, float DeltaSeconds);
	void TakeGroundProfile();

	TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> GroundProfile;
	TArray<FBSGroundLegState, TInlineAllocator<FBSGroundSolver::MaxLegs>> LegStates;

	/** The ground under the body as the last step of FBSGroundLine left it. */
	FBSGroundTold GroundTold;
	int32 GroundGeneration = -1;
	int32 GroundLegsBound = 0;
	bool bGroundProfileNew = false;
	bool bGroundTickOrdered = false;

	float GroundWeight = 0.f;
	float FeetWeight = 0.f;

	float DropCm = 0.f;
	float LiftCm = 0.f;
	float BodyPitchDeg = 0.f;
	float BodyRollDeg = 0.f;

	/** A landing: the fastest the body came down in this fall, and the sink it left with its speed. */
	float FallSpeed = 0.f;
	float SinkCm = 0.f;
	float BackCm = 0.f;
	float SinkRate = 0.f;
	bool bWasFalling = false;

	/** The clips' stride as their reader last told it (0: never told). */
	float GroundStrideCm = 0.f;
};
