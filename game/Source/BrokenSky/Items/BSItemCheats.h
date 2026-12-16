#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSItemTypes.h"
#include "BSItemCheats.generated.h"

class UBSInventoryComponent;
class UBSItemSubsystem;

/**
 * The inventory's test commands, on the console and in test scripts (Tools/Tests/inventory_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky. Pass every parameter in a
 * test script. A command that takes Expect checks its answer against that word (Done, TooPoor, BagFull ...; the
 * names of EBSItemResult) and writes an Error line if it is another: the runner counts it.
 */
UCLASS()
class BROKENSKY_API UBSItemCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The bag slot by slot, what waits, the purse, what is worn and the weapon's power. */
	UFUNCTION(Exec)
	void BSBag();

	/** What the design's sentences were read as: every item that can be used or worn, with its numbers. */
	UFUNCTION(Exec)
	void BSBagItems();

	/** Count of an item into the bag, as a reward would come. */
	UFUNCTION(Exec)
	void BSBagGive(FName ItemId = NAME_None, int32 Count = 1);

	/** Count of an item out of the bag, wherever it lies. */
	UFUNCTION(Exec)
	void BSBagTake(FName ItemId = NAME_None, int32 Count = 1);

	/** Count out of one slot (thrown away). */
	UFUNCTION(Exec)
	void BSBagDrop(int32 Slot = 0, int32 Count = 1);

	/** Drag one slot onto another. */
	UFUNCTION(Exec)
	void BSBagMove(int32 From = 0, int32 To = 1);

	/** Silver into the purse, or out of it with a negative number. */
	UFUNCTION(Exec)
	void BSBagMoney(int32 Change = 10);

	/** The purse set to so much silver, whatever it held (a test's sure start before a reward: kills drop silver too). */
	UFUNCTION(Exec)
	void BSBagMoneySet(int32 Silver = 0);

	/** The right click on the first slot that holds this item. */
	UFUNCTION(Exec)
	void BSBagUse(FName ItemId = NAME_None, FName Expect = NAME_None);

	/** The right click on a slot by its number. */
	UFUNCTION(Exec)
	void BSBagUseSlot(int32 Slot = 0, FName Expect = NAME_None);

	/** Take a worn piece off into the bag: main_hand, off_hand, hands, wrists, back, tabard, neck, belt, trinket. */
	UFUNCTION(Exec)
	void BSBagUnequip(FName SlotWord = NAME_None, FName Expect = NAME_None);

	/**
	 * Is it so: an Error line if not. What is one of: count.<item>, room.<item>, cooling.<item> (1 or 0), silver, slots,
	 * used, waiting, worn.<slot> (an item id or none), power (two decimals), known.<skill> (1 or 0), teachable, level,
	 * xp, health (percent, within 2), sells.<item> (what a vendor gives for one), sold.<npc>.<item> (what that trader asks
 * for it, 0 if he has none), drop.<creature>.<item> (the chance in
 * thousandths that a creature of that kind drops it, as the game read creatures.json), reward.<quest>.<item> (how many
 * the quest gives, or offers as a choice, of it; the quest's id with its q_).
	 */
	UFUNCTION(Exec)
	void BSBagExpect(const FString& What, const FString& Value);

	/** A vendor's stock as the window would get it, and what he would give for what is in the bag. */
	UFUNCTION(Exec)
	void BSVendor(FName NpcId = NAME_None);

	UFUNCTION(Exec)
	void BSVendorBuy(FName NpcId = NAME_None, FName ItemId = NAME_None, int32 Count = 1, FName Expect = NAME_None);

	/** Sell Count of an item from the first slot that holds it (-1: that whole stack). */
	UFUNCTION(Exec)
	void BSVendorSell(FName NpcId = NAME_None, FName ItemId = NAME_None, int32 Count = -1, FName Expect = NAME_None);

	/** A trainer's offers as the window would get them. */
	UFUNCTION(Exec)
	void BSTrainer(FName NpcId = NAME_None, FName Expect = NAME_None);

	/** Learn one skill by its id, or "all". */
	UFUNCTION(Exec)
	void BSTrainerLearn(FName NpcId = NAME_None, FName SkillId = NAME_None, FName Expect = NAME_None);

	/** The trainer undoes the choice of level 6, as his window's button does (task skills-001). */
	UFUNCTION(Exec)
	void BSTrainerUndo(FName NpcId = NAME_None, FName Expect = NAME_None, FName Shown = NAME_None);

	/** The save's section "combat" as it would be written now, in one line. */
	UFUNCTION(Exec)
	void BSBagSave();

	/** Write the section, reset it (a new hero's state), read it back: an Error line unless it is the same again. */
	UFUNCTION(Exec)
	void BSBagSaveRoundTrip();

	/** Read a section full of mistakes (an unknown item, a slot that is not there, wrong types, another class's weapon): the game must take it. */
	UFUNCTION(Exec)
	void BSBagSaveRubbish();

private:
	UBSItemSubsystem* GetItems() const;
	UBSInventoryComponent* GetBag() const;
	/** Writes the answer, and an Error line if Expect is given and is another word. */
	void Answer(const FString& What, EBSItemResult Result, FName Expect) const;
};
