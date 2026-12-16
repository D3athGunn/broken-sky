#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSUIBarCheats.generated.h"

class UBSCombatComponent;
class UBSUISubsystem;

/**
 * Test commands for the action bar's layout, the skills window and the sell hold at a trader (BSUIActionBar.cpp; the
 * points 11 and 16, 3 Dec 2026), on the console and in test scripts (Tools/Tests/ui_actionbar*.txt, ui_sellhold.txt).
 * An extension of the cheat manager like UBSUICheats: there in development builds, gone in shipping. Results go to
 * LogBrokenSky; a check that fails is an Error line ("BSUIBarExpect ... NO, it is ...").
 */
UCLASS()
class BROKENSKY_API UBSUIBarCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/** Press the right mouse button at a point of a part (shares of it, as BSUIClick) and hold it. */
	UFUNCTION(Exec)
	void BSUIRightPress(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/** Move the pointer to a point of a part with the right button still held (BSUIRightPress first); it stays held. */
	UFUNCTION(Exec)
	void BSUIRightMove(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/** Move the pointer to a point of a part (the button still held), then let the right button go there. With no part:
	 *  let go where it was pressed (or last moved to). */
	UFUNCTION(Exec)
	void BSUIRightRelease(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/**
	 * Check one thing; a "no" is an Error line. What is one of:
	 * place.N (what place N, 1 to 12, holds: a skill's id, an item's id, or none), count.N (the number on it),
	 * usable.N (1 or 0), cooldown.N (yes or no), layout (design or own), skills (open or closed),
	 * hold (none, or ring while a ring fills on a bag slot), error (the red line now, spaces as underscores; none),
	 * healthrose (yes if the hero's health is above the mark BSUIBarHealthMark set), used.<skill id> (how many times
	 * the hero began that skill since BSUIBarUseMark; 0 before any mark).
	 */
	UFUNCTION(Exec)
	void BSUIBarExpect(const FString& What = TEXT(""), const FString& Value = TEXT(""));

	/** Remember the hero's health now, for BSUIBarExpect healthrose. */
	UFUNCTION(Exec)
	void BSUIBarHealthMark();

	/** From now on count every skill the hero begins (combat's OnCastStarted, instant skills too), for
	 *  BSUIBarExpect used.<skill id>; the count starts again at 0. */
	UFUNCTION(Exec)
	void BSUIBarUseMark();

	/** Write the bar's layout to the log. */
	UFUNCTION(Exec)
	void BSUIBar();

	/** The design's layout again (each skill in the place its design gives it). */
	UFUNCTION(Exec)
	void BSUIBarReset();

	/** A skill the hero knows put on place N (1 to 12), as a drag from the skills window does (task skills-001); or a thing
	 *  that is used from the bag, by its id (it_...), as a drag from the bag does. */
	UFUNCTION(Exec)
	void BSUIBarPutSkill(FName SkillId = NAME_None, int32 Place = 1);

private:
	UBSUISubsystem* GetSubsystem() const;
	float HealthMark = -1.f;

	UFUNCTION()
	void HandleSkillBegun(UBSCombatComponent* Unit, FName SkillId, float Seconds);
	TMap<FName, int32> SkillUses;
	TWeakObjectPtr<UBSCombatComponent> CountedUnit;
};
