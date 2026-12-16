#include "BSUIBag.h"
#include "BSInventoryComponent.h"
#include "Dom/JsonObject.h"

void FBSUIBag::Load(const TSharedPtr<FJsonObject>& ItemsJson, const TMap<FName, FName>& IconByKind, const TMap<FName, FName>& IconByItem, int32 SlotCount, int32 StackOfMany)
{
	Items.Reset();
	Slots.Reset();
	Slots.SetNum(FMath::Max(SlotCount, 1));
	Money = 0;
	if (!ItemsJson.IsValid())
	{
		return;
	}
	// Things that come in numbers stack; a letter, a sword or a cloak is one to a slot.
	static const TSet<FName> Stacking = { TEXT("loot"), TEXT("food"), TEXT("supply"), TEXT("potion"), TEXT("elixir") };
	static const FName Fallback(TEXT("loot"));

	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!ItemsJson->TryGetArrayField(TEXT("items"), List) || !List)
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object)
		{
			continue;
		}
		FBSUIItem Item;
		Item.Id = FName(*(*Object)->GetStringField(TEXT("id")));
		Item.Name = (*Object)->GetStringField(TEXT("name"));
		FString Kind;
		(*Object)->TryGetStringField(TEXT("kind"), Kind);
		Item.Kind = FName(*Kind);
		(*Object)->TryGetStringField(TEXT("description"), Item.Description);
		double Price = 0.0;
		(*Object)->TryGetNumberField(TEXT("vendor_price_silver"), Price);
		Item.Price = static_cast<int32>(Price);
		// What it does, where the design says: food restores, a potion heals, a toy plays, a trinket changes something.
		if (!(*Object)->TryGetStringField(TEXT("restores"), Item.UseText))
		{
			if (!(*Object)->TryGetStringField(TEXT("use"), Item.UseText))
			{
				(*Object)->TryGetStringField(TEXT("effect"), Item.UseText);
			}
		}
		Item.MaxStack = Stacking.Contains(Item.Kind) ? FMath::Max(StackOfMany, 1) : 1;

		double Tier = 0.0;
		(*Object)->TryGetNumberField(TEXT("tier"), Tier);
		Item.QualityToken = QualityTokenOf(Item.Kind, Tier);

		if (const FName* Own = IconByItem.Find(Item.Id))
		{
			Item.Icon = *Own;
		}
		else if (const FName* ByKind = IconByKind.Find(Item.Kind))
		{
			Item.Icon = *ByKind;
		}
		else if (const FName* Last = IconByKind.Find(Fallback))
		{
			Item.Icon = *Last;
		}
		Items.Add(Item.Id, MoveTemp(Item));
	}
}

FName FBSUIBag::QualityTokenOf(FName Kind, double Tier)
{
	static const FName Quest(TEXT("quest"));
	static const FName Trophy(TEXT("trophy"));
	static const FName Trinket(TEXT("trinket"));
	static const FName Cosmetic(TEXT("cosmetic"));
	static const FName TokenCommon(TEXT("item.common"));
	static const FName TokenUncommon(TEXT("item.uncommon"));
	static const FName TokenRare(TEXT("item.rare"));
	static const FName TokenEpic(TEXT("item.epic"));
	static const FName TokenLegendary(TEXT("item.legendary"));
	static const FName TokenQuest(TEXT("item.quest"));
	if (Kind == Quest)
	{
		return TokenQuest;
	}
	if (Kind == Trophy)
	{
		return TokenRare;
	}
	if (Tier >= 2.0)
	{
		// The tiers' colours (design/items.md, "Tiers"): 2 magic blue, 3 unique purple ("unique = epic"), 4 elite
		// and 5 the boss's orange.
		return Tier >= 4.0 ? TokenLegendary : Tier >= 3.0 ? TokenEpic : TokenRare;
	}
	if (Kind == Trinket || Kind == Cosmetic)
	{
		return TokenUncommon;
	}
	return TokenCommon;
}

bool FBSUIBag::IsWorn(FName ItemId) const
{
	const UBSInventoryComponent* Bag = GetSource();
	return Bag && Bag->IsWearing(ItemId);
}

int32 FBSUIBag::CountOf(FName ItemId) const
{
	int32 Total = 0;
	for (const FBSUIBagSlot& Slot : Slots)
	{
		if (Slot.ItemId == ItemId)
		{
			Total += Slot.Count;
		}
	}
	return Total;
}

int32 FBSUIBag::UsedSlots() const
{
	int32 Used = 0;
	for (const FBSUIBagSlot& Slot : Slots)
	{
		Used += Slot.ItemId.IsNone() ? 0 : 1;
	}
	return Used;
}

void FBSUIBag::SetSource(UBSInventoryComponent* InSource)
{
	SourceBag = InSource;
	Mirror();
}

void FBSUIBag::Mirror()
{
	const UBSInventoryComponent* Inventory = SourceBag.Get();
	if (!Inventory)
	{
		return;
	}
	const TArray<FBSBagSlot>& Theirs = Inventory->ReadSlots();
	Slots.SetNum(Theirs.Num());
	for (int32 Index = 0; Index < Theirs.Num(); ++Index)
	{
		Slots[Index].ItemId = Theirs[Index].ItemId;
		Slots[Index].Count = Theirs[Index].Count;
	}
	Money = Inventory->GetMoney();
}

void FBSUIBag::AddMoney(int32 Silver)
{
	if (UBSInventoryComponent* Inventory = SourceBag.Get())
	{
		Inventory->AddMoney(FMath::Max(Silver, -Inventory->GetMoney()));
		Mirror();
		return;
	}
	Money = FMath::Max(Money + Silver, 0);
}

int32 FBSUIBag::AddItem(FName ItemId, int32 Count, int32& OutSlot)
{
	OutSlot = INDEX_NONE;
	if (UBSInventoryComponent* Inventory = SourceBag.Get())
	{
		const int32 Waits = Inventory->AddItem(ItemId, Count);
		Mirror();
		OutSlot = Inventory->FindSlotOf(ItemId);
		return Waits;
	}
	if (ItemId.IsNone() || Count <= 0)
	{
		return 0;
	}
	const FBSUIItem* Item = Items.Find(ItemId);
	const int32 MaxStack = Item ? Item->MaxStack : 1;
	int32 Left = Count;
	// Onto stacks of the same item first.
	for (int32 Index = 0; Index < Slots.Num() && Left > 0; ++Index)
	{
		FBSUIBagSlot& Slot = Slots[Index];
		if (Slot.ItemId == ItemId && Slot.Count < MaxStack)
		{
			const int32 Taken = FMath::Min(MaxStack - Slot.Count, Left);
			Slot.Count += Taken;
			Left -= Taken;
			OutSlot = Index;
		}
	}
	// Then into empty slots.
	for (int32 Index = 0; Index < Slots.Num() && Left > 0; ++Index)
	{
		FBSUIBagSlot& Slot = Slots[Index];
		if (Slot.ItemId.IsNone())
		{
			const int32 Taken = FMath::Min(MaxStack, Left);
			Slot.ItemId = ItemId;
			Slot.Count = Taken;
			Left -= Taken;
			OutSlot = Index;
		}
	}
	return Left;
}

bool FBSUIBag::MoveSlot(int32 From, int32 To)
{
	if (UBSInventoryComponent* Inventory = SourceBag.Get())
	{
		const bool bMoved = Inventory->MoveSlot(From, To);
		Mirror();
		return bMoved;
	}
	if (!Slots.IsValidIndex(From) || !Slots.IsValidIndex(To) || From == To || Slots[From].ItemId.IsNone())
	{
		return false;
	}
	FBSUIBagSlot& Source = Slots[From];
	FBSUIBagSlot& Target = Slots[To];
	if (Target.ItemId == Source.ItemId)
	{
		const FBSUIItem* Item = Items.Find(Source.ItemId);
		const int32 MaxStack = Item ? Item->MaxStack : 1;
		const int32 Taken = FMath::Min(MaxStack - Target.Count, Source.Count);
		if (Taken <= 0)
		{
			Swap(Source, Target);
			return true;
		}
		Target.Count += Taken;
		Source.Count -= Taken;
		if (Source.Count <= 0)
		{
			Source = FBSUIBagSlot();
		}
		return true;
	}
	Swap(Source, Target);
	return true;
}

bool FBSUIBag::RemoveFromSlot(int32 Slot, int32 Count)
{
	if (UBSInventoryComponent* Inventory = SourceBag.Get())
	{
		const bool bRemoved = Inventory->RemoveFromSlot(Slot, Count);
		Mirror();
		return bRemoved;
	}
	if (!Slots.IsValidIndex(Slot) || Slots[Slot].ItemId.IsNone() || Count <= 0)
	{
		return false;
	}
	Slots[Slot].Count -= Count;
	if (Slots[Slot].Count <= 0)
	{
		Slots[Slot] = FBSUIBagSlot();
	}
	return true;
}

void FBSUIBag::Clear()
{
	if (SourceBag.IsValid())
	{
		Mirror();   // the inventory's to empty, not the mirror's
		return;
	}
	for (FBSUIBagSlot& Slot : Slots)
	{
		Slot = FBSUIBagSlot();
	}
	Money = 0;
}

bool FBSUIBag::SetSlot(int32 Slot, FName ItemId, int32 Count)
{
	if (SourceBag.IsValid())
	{
		return true;   // the inventory's own section of the save has put it back
	}
	const FBSUIItem* Item = Items.Find(ItemId);
	if (!Slots.IsValidIndex(Slot) || !Item || Count <= 0)
	{
		return false;
	}
	Slots[Slot].ItemId = ItemId;
	Slots[Slot].Count = FMath::Min(Count, FMath::Max(Item->MaxStack, 1));
	return true;
}
