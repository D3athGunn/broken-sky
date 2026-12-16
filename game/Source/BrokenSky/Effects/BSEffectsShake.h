#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "BSEffectsShake.generated.h"

/**
 * A short tremble of the camera that dies away: mostly a turn (it can put the camera through no wall), with a
 * centimetre or two of place. The scale it is started with is the turn at its peak, in degrees; how long and how
 * fast are UBSEffectsSettings' ShakeSeconds and ShakeHertz.
 */
UCLASS()
class BROKENSKY_API UBSEffectsShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;

	float Age = 0.f;
	float Seconds = 0.26f;
	float Hertz = 19.f;
	float PhasePitch = 0.f;
	float PhaseYaw = 0.f;
};

/** The one camera shake of the effects: a blow the player lands or takes. One at a time: a new one begins again. */
UCLASS()
class BROKENSKY_API UBSEffectsShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UBSEffectsShake(const FObjectInitializer& ObjectInitializer);
};

/** A local, reversible change of field of view. Additive to the player's zoom and independent of hit tremble. */
UCLASS()
class UBSChargeViewPattern : public UCameraShakePattern
{
	GENERATED_BODY()
public:
	void Begin(class UBSCombatComponent* InCaster, FName Skill);

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;
	TWeakObjectPtr<class UBSCombatComponent> Caster;
	FName SkillId;
	float Degrees = 0.f;
	float Fade = 0.f;
};

UCLASS()
class UBSChargeView : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UBSChargeView(const FObjectInitializer& ObjectInitializer);
};
