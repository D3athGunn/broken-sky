#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BSCombatBrain.generated.h"

class UBSCombatComponent;

/** What a creature is doing. Animation and sound read it. */
UENUM(BlueprintType)
enum class EBSCreatureState : uint8
{
	/** Stands where it is. */
	Idle,
	/** Walks to another spot of its camp. */
	Stroll,
	/** Has seen someone too near, faces them and warns (a territorial creature). */
	Warn,
	/** Runs at its target or fights it. */
	Fight,
	/** Past its leash or with nobody left to fight: runs home, heals, cannot be hurt. */
	Return,
	Dead,
	/** Stands with its head up and watches someone who came near (a passive creature). */
	Watch,
	/** Gallops with nobody to fight: away from what struck it, or round its camp with the herd. Where it stops is its new home. */
	Run,
	/** Walks after a unit it was told to follow (FollowUnit), and eats where it stands when that unit rides or is far ahead. */
	Follow
};

/** Where a creature is in an ability with a tell (the Tusk Rush). */
UENUM(BlueprintType)
enum class EBSRushPhase : uint8
{
	None,
	/** It shows what is coming: its unit casts the ability's name for the tell's time. */
	Tell,
	/** It goes, in a straight line it cannot leave. */
	Rush,
	/** It stands a moment after. */
	Recover
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBSCombatBrain : public UInterface
{
	GENERATED_BODY()
};

/**
 * What the other systems ask of a creature's brain (ABSCreature): what it does now, where it is in an ability, where
 * to step out of it, where it lives. A hero's helpers, the effects, the AI players and the tests read creatures through
 * this, with Cast<IBSCombatBrain>(Unit->GetOwner()), and need not know the creature's class.
 */
class BROKENSKY_API IBSCombatBrain
{
	GENERATED_BODY()

public:
	/** Its combat unit. */
	virtual UBSCombatComponent* GetCombat() const = 0;

	/** What it does now. */
	virtual EBSCreatureState GetState() const = 0;

	/** Its kind, as the design names it. */
	virtual FName GetCreatureId() const = 0;

	/** Where it lives: the point it strolls round and runs back to. */
	virtual FVector GetHome() const = 0;

	/** While it fights: None, or where it is in its rush. */
	virtual EBSRushPhase GetRushPhase() const = 0;

	/** While it fights: None, or where it is in an ability that is no rush. */
	virtual EBSRushPhase GetAbilityPhase() const = 0;

	/** The ability it shows or does now (a rush too); none when it does none. */
	virtual FName GetAbilityId() const = 0;

	/** How many blows of that ability (no rush) have landed, on every machine (a count that wraps; 0 for an ability it
	 *  does not have): whoever shows a blow's picture takes each change of it for one blow, also when the ability is over
	 *  at once after it. */
	virtual uint8 GetAbilityBlows(FName AbilityId) const = 0;

	/** True while Unit should move out of what it shows or does, and OutWay is the way to go (see ABSCreature::GetDodge). */
	virtual bool GetDodge(const UBSCombatComponent* Unit, FVector& OutWay, bool* bOutEitherSide = nullptr) const = 0;

	/** In a fight and keeping a few steps off while another bites. */
	virtual bool IsWaiting() const = 0;

	/** In a fight and one of the few that may do its hero harm now. */
	virtual bool IsEngaging() const = 0;

	/** True if another body may push it aside now. */
	virtual bool CanBePushed() const = 0;
};
