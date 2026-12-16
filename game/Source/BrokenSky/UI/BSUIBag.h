#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class UBSInventoryComponent;

/** One item of the design (Content/BrokenSky/Data/items.json), as the bag window and its tooltip need it. */
struct FBSUIItem
{
	FName Id;
	FString Name;
	/** The design's kind: loot, quest, food, potion, weapon, armour, trophy, supply, trinket, ... */
	FName Kind;
	FString Description;
	/** What it does when used, in the design's words ("40 health, 60 s cooldown"); empty for most. */
	FString UseText;
	/** What a vendor gives, in silver (the design's one currency); 0 cannot be sold. */
	int32 Price = 0;
	int32 MaxStack = 1;
	/** A colour token of the kit for its name: item.common, item.uncommon, item.rare, item.epic, item.quest. */
	FName QualityToken = TEXT("item.common");
	/** A kit piece. */
	FName Icon;
};

/** One slot of the bag; an empty slot has no id. */
struct FBSUIBagSlot
{
	FName ItemId;
	int32 Count = 0;
};

/**
 * The hero's bag, as far as the interface needs one to draw.
 *
 * A STAND-IN. The bag's data is the combat lane's to own (the proposal in agents/reports/UI.md: an inventory
 * component on the hero); until that exists the interface keeps this one itself so the window, the tooltips
 * and the loot toast have something true to show: twenty slots, stacks, items from the design's list. Its
 * functions carry the proposal's names, so the window changes one pointer the day the real one is in main.
 * It is not saved, and nothing can be used, sold or equipped from it.
 */
class FBSUIBag
{
public:
	/** Read the design's items; SlotCount slots, all empty. */
	void Load(const TSharedPtr<FJsonObject>& ItemsJson, const TMap<FName, FName>& IconByKind, const TMap<FName, FName>& IconByItem, int32 SlotCount, int32 StackOfMany);

	/**
	 * The quality token of an item by its kind and tier (design/items.md, "Tiers"): the colour of its name in the
	 * tooltip and of its icon's background. The one place that decides it, for this list and for whoever has only the item
	 * rules' row (the action bar, for an item this list does not hold).
	 */
	static FName QualityTokenOf(FName Kind, double Tier);

	const FBSUIItem* FindItem(FName ItemId) const { return Items.Find(ItemId); }
	int32 NumItems() const { return Items.Num(); }
	/** Every item of the design, by id, with the icon the interface chose for it. */
	const TMap<FName, FBSUIItem>& GetItems() const { return Items; }

	int32 GetSlotCount() const { return Slots.Num(); }
	const TArray<FBSUIBagSlot>& GetSlots() const { return Slots; }
	int32 GetMoney() const { return Money; }
	int32 CountOf(FName ItemId) const;
	bool IsWorn(FName ItemId) const;
	int32 UsedSlots() const;

	/** Put Count of an item in: onto stacks of it first, then into empty slots. Returns how many did not fit; OutSlot is where the last went. */
	int32 AddItem(FName ItemId, int32 Count, int32& OutSlot);

	/** A drag from one slot to another: the same item stacks, anything else swaps. */
	bool MoveSlot(int32 From, int32 To);

	bool RemoveFromSlot(int32 Slot, int32 Count);

	void AddMoney(int32 Silver);

	/**
	 * The game's inventory is the bag from now on (agents/reports/INVENTORY.md). With a source this struct only
	 * mirrors it for the window, and AddItem, MoveSlot, RemoveFromSlot and AddMoney are done by the inventory.
	 */
	void SetSource(UBSInventoryComponent* InSource);
	UBSInventoryComponent* GetSource() const { return SourceBag.Get(); }

	/** Copy the inventory's slots and purse. */
	void Mirror();

	void Clear();
	/** Put a slot back as it was saved; an item the design no longer has is refused. */
	bool SetSlot(int32 Slot, FName ItemId, int32 Count);
	void SetMoney(int32 Silver) { if (!SourceBag.IsValid()) { Money = FMath::Max(Silver, 0); } }

private:
	TMap<FName, FBSUIItem> Items;
	TArray<FBSUIBagSlot> Slots;
	int32 Money = 0;
	TWeakObjectPtr<UBSInventoryComponent> SourceBag;
};
