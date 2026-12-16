#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BSSway.h"
#include "BSActionAnimator.h"
#include "BSSwayAnimInstance.generated.h"

class UBSSwayAnimInstance;

/**
 * A step of another system on the pose, between the graph and the sway (the body's fit to the ground, BSGroundFit.h).
 * The instance makes it (UBSSwayAnimInstance::MakePoseStep) and the worker owns it, so it runs whatever worker a child
 * class makes of FBSSwayProxy.
 */
struct FBSPoseStep
{
	virtual ~FBSPoseStep() = default;

	/** Game thread, before the frame's update. */
	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) {}

	/** Game thread, after the frame's update (its montages and NativeUpdateAnimation), before the pose is made: what
	 *  the step needs of this frame's state is copied here. */
	virtual void PreEvaluate(UAnimInstance* Instance) {}

	/** The animation's thread, on the pose the graph made. */
	virtual void Evaluate(FPoseContext& Output, const FTransform& ComponentToWorld) {}

	/** Game thread, after the pose was made. */
	virtual void PostEvaluate(UAnimInstance* Instance) {}
};

/**
 * The animation instance's own worker: it lets the graph make the frame's pose and then lays the sway on it
 * (FBSSwaySolver), in the animation's thread. The graph is not changed and knows nothing of it.
 */
struct FBSSwayProxy : public FAnimInstanceProxy
{
	FBSSwayProxy() = default;
	explicit FBSSwayProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	FBSSwaySolver Solver;
	FBSSwayFrameInput Input;
	FBSSwaySettings Settings;
	float PendingSeconds = 0.f;
	bool bActive = false;

	/** What runs between the graph and the sway (FBSPoseStep); asked of the instance once. */
	TSharedPtr<FBSPoseStep> BeforeSway;
	bool bStepAsked = false;

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void PreEvaluateAnimation(UAnimInstance* InAnimInstance) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;
	virtual void PostEvaluate(UAnimInstance* InAnimInstance) override;
};

/**
 * The parent of the game's animation classes (the hero's mixer and the mount's): whatever the body, its loose parts
 * sway (BSSway.h). The class takes the body's profile from Content/BrokenSky/Data/sway.json by the mesh's name, then
 * by the skeleton's; a body with no profile, or whose mesh has no skin on any chain, pays nothing.
 *
 * The player's hero and his mount sway always; everybody else within FBSSwaySettings::OthersWithinCm of the camera.
 */
UCLASS(Abstract)
class BROKENSKY_API UBSSwayAnimInstance : public UAnimInstance, public IBSActionAnimator
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;

	/** A profile of sway.json by name; None takes the mesh's, then the skeleton's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway")
	FName SwayProfile;

	/** Off for a body whose parts should stay the clips' (the class default; sway.json's "mode" is the game's switch). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sway")
	bool bSway = true;

	/** The parts start again at rest on the next frame (after a jump of the body that the solver cannot see). */
	void ResetSway() { bSwayResetAsked = true; }

	/** The highest and the worst since now are counted afresh (tests). */
	void MarkSwayStats() { bSwayMarkAsked = true; }

	/** What each chain did in the last frame it was worked out; kept only while somebody watches (tests). */
	const TArray<FBSSwayChainStats>& GetSwayStats() const { return SwayStats; }
	void WatchSway(bool bOn) { bSwayWatched = bOn; }

	virtual const FBSSwayProfile* GetSwayProfileData() const override { return Profile.Get(); }
	float GetSwayWeight() const { return SwayWeight; }
	uint32 GetSwayLiveChains() const { return LiveChains; }

	/** (The gear lane's.) A mesh that follows this body's pose was put on or taken off: which chains have skin is looked at again before the next frame. */
	virtual void SwayFollowersChanged() override { ProfileGeneration = -1; }

	/** The engine's trail nodes of the graph on (mode 2) or off: they and the sway would lag the same bones twice. */
	int32 SetTrailNodes(bool bOn);

	/** One line: the profile, the chains with skin on this mesh, the weight, the trail nodes found. */
	FString DescribeSway() const;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

	/** A step on the pose between the graph and the sway, or none (UBSGroundFitAnimInstance: the fit to the ground). */
	virtual TSharedPtr<FBSPoseStep> MakePoseStep() { return nullptr; }

	/** Capsules in the world that this frame's parts may not enter, beyond the body's own (the mount under a rider). */
	virtual void GatherSwayCapsules(TArray<FBSSwayWorldCapsule, TInlineAllocator<2>>& Out) const {}

	/** He rides: the body's capsules that are there only on his own feet are left out (FBSSwayInput::bRiding). */
	virtual bool SwayRiding() const { return false; }

private:
	friend struct FBSSwayProxy;

	/** Game thread, before the frame's update: what the solver is told. */
	void BuildSwayInput(FBSSwayProxy& Proxy);
	void TakeProfile();

	TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> Profile;
	TArray<FBSSwayChainStats> SwayStats;
	uint32 LiveChains = 0;
	int32 ProfileGeneration = -1;
	int32 TrailNodes = 0;
	int32 TrailMode = -1;
	float SwayWeight = 0.f;
	bool bSwayResetAsked = false;
	bool bSwayMarkAsked = false;
	bool bSwayWatched = false;
	bool bProfileNew = false;
	TWeakObjectPtr<USceneComponent> LastAttachParent;
	FName LastAttachSocket;
};
