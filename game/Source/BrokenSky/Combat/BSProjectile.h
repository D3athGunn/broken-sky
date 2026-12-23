#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BSCombatComponent.h"
#include "BSProjectile.generated.h"

class UStaticMeshComponent;

/**
 * An arrow or a spell on its way: flies at its speed straight at its target, turning with it, and lands the hit
 * when it arrives. It cannot miss and hits nothing on the way. Its look is a small plain shape until the
 * effects lane dresses it (UBSCombatSubsystem::OnProjectileLaunched hands the actor over).
 */
UCLASS()
class BROKENSKY_API ABSProjectile : public AActor
{
	GENERATED_BODY()

public:
	ABSProjectile();

	virtual void Tick(float DeltaSeconds) override;

	void Launch(UBSCombatComponent* InSource, const FBSPendingHit& InHit, float InSpeed);

	/**
	 * Thrown at a place, not at a unit (a creature's ember): it flies straight through Aim for Range cm in all and
	 * strikes the first hero in its way for its thrower's bite times Factor. Whoever has left its line is missed, and
	 * the miss is announced for Meant.
	 */
	void LaunchAimed(UBSCombatComponent* InSource, UBSCombatComponent* InMeant, FName SkillId, const FVector& Aim, float InSpeed, float Range, float InFactor);

	/**
	 * The action combat's shot (the player's): straight along Way for Range cm, and the first foe in it, or the world,
	 * takes it; a Burst above 0 strikes round where it ends. Shared: how many of one volley have met each foe (two at most).
	 */
	void LaunchFree(UBSCombatComponent* InSource, const FBSSkillSpec& Skill, const FVector& Way, float InSpeed, float Range, float InFactor, uint8 InBlow, float InBurst,
		const TSharedPtr<TMap<TWeakObjectPtr<UBSCombatComponent>, int32>>& InShared);

	UFUNCTION(BlueprintPure, Category = "Projectile")
	FName GetSkillId() const { return Hit.Skill.Id; }

	/**
	 * Online, on a client (stage 3): the same flight drawn only. The server's own projectile lands the hit; this one
	 * flies the same way at the same speed and is gone when it arrives (or at the end of its line), harming nobody.
	 */
	void LaunchShown(UBSCombatComponent* InSource, UBSCombatComponent* InTarget, FName SkillId, float InSpeed);
	void LaunchAimedShown(UBSCombatComponent* InSource, UBSCombatComponent* InMeant, FName SkillId, const FVector& Aim, float InSpeed, float Range);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> Body;

private:
	TWeakObjectPtr<UBSCombatComponent> Source;
	FBSPendingHit Hit;
	float Speed = 3000.f;
	float Age = 0.f;
	bool bAimed = false;
	/** The player's own aimed shot (LaunchFree). */
	bool bFree = false;
	uint8 Blow = 0;
	float Burst = 0.f;
	TSharedPtr<TMap<TWeakObjectPtr<UBSCombatComponent>, int32>> Shared;
	void TickFree(float DeltaSeconds);
	FVector AimDirection = FVector::ForwardVector;
	float RangeLeft = 0.f;
	float Factor = 1.f;
	/** Drawn only (a client's copy of the server's): it lands nothing. */
	bool bShownOnly = false;
};
