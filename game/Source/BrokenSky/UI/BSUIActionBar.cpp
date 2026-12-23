// The action bar's own layout: twelve places, each holding nothing, a skill of the
// hero's class or an item that can be used, chosen by the player with the mouse and kept with the hero (the save's
// section "actionbar", by ids). A new hero's layout is the design's: each skill in the place its design gives it. The
// keys 1 to 0, - and = and a click use what a place holds; combat no longer binds 1 to 0 for the player.
//
// Also here: the skills window's rows (key P; the window itself is SBSHudSkills.cpp) and the sell hold at a trader
//: the right button on a stack in the bag sells one piece when it is let go soon, and the whole
// stack when it is held for SellHoldSeconds while a ring fills on the slot.
//
// Online the bag is the server's: a thing used from the bar is asked of the server by the bag itself, as one used in the
// bag's window is (UBSInventoryComponent::UseSlot), and the number on the bar follows its answer. The layout lives in
// memory on any machine, so a joined client can arrange its bar; it is saved where the save has a slot (single player) and, online,
// in his hero's record on a realm server (UBSNetBagComponent::TellBar, piece W).

#include "BSUISubsystem.h"
#include "BSText.h"
#include "BSUIBarCheats.h"
#include "BSActionSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNetBagComponent.h"
#include "BSSaveSubsystem.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BrokenSky.h"
#include "SBSHud.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "BSKeyMap.h"

namespace
{
	const int32 ActionBarPlaceCount = 12;
	/** In the action combat: the weapon's five and the race's own. */
	const int32 ActionBarActionPlaces = 6;
	const FName ActionBarPart(TEXT("actionbar"));
	const FName ActionBarGroup(TEXT("hud.actionbar"));
	const FName ActionBarVendorWindow(TEXT("vendor"));

	const FBSSkillView* ActionBarFindView(const TArray<FBSSkillView>& Views, FName SkillId)
	{
		return SkillId.IsNone() ? nullptr : Views.FindByPredicate([SkillId](const FBSSkillView& View) { return View.Spec.Id == SkillId; });
	}

	bool ActionBarInside(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}
}

// ---------------------------------------------------------------------------------------------- the section "actionbar"

void FBSUIBarSaveSection::WriteSave(FJsonObject& Out) const
{
	if (!Owner)
	{
		return;
	}
	// The default layout is not written out: it follows the class's skills, so a hero who never changed his bar
	// keeps the design's places whatever the design does later.
	Out.SetBoolField(TEXT("custom"), Owner->bBarCustom);
	if (!Owner->bBarCustom)
	{
		return;
	}
	TArray<TSharedPtr<FJsonValue>> Places;
	for (int32 Index = 0; Index < ActionBarPlaceCount; ++Index)
	{
		const FBSUIBarPlace& Place = Owner->BarPlaces[Index];
		TSharedRef<FJsonObject> Each = MakeShared<FJsonObject>();
		if (!Place.SkillId.IsNone())
		{
			Each->SetStringField(TEXT("skill"), Place.SkillId.ToString());
		}
		else if (!Place.ItemId.IsNone())
		{
			Each->SetStringField(TEXT("item"), Place.ItemId.ToString());
		}
		Places.Add(MakeShared<FJsonValueObject>(Each));
	}
	Out.SetArrayField(TEXT("places"), Places);
}

void FBSUIBarSaveSection::ReadSave(const FJsonObject& In, int32 SavedVersion)
{
	ResetSave();
	if (!Owner)
	{
		return;
	}
	bool bCustom = false;
	const TArray<TSharedPtr<FJsonValue>>* Places = nullptr;
	if (!In.TryGetBoolField(TEXT("custom"), bCustom) || !bCustom || !In.TryGetArrayField(TEXT("places"), Places) || !Places)
	{
		return;
	}
	for (int32 Index = 0; Index < FMath::Min(Places->Num(), ActionBarPlaceCount); ++Index)
	{
		const TSharedPtr<FJsonValue>& Value = (*Places)[Index];
		const TSharedPtr<FJsonObject>* Each = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Each) || !Each || !Each->IsValid())
		{
			continue;
		}
		FString Skill;
		FString Item;
		(*Each)->TryGetStringField(TEXT("skill"), Skill);
		(*Each)->TryGetStringField(TEXT("item"), Item);
		// A skill or an item the design no longer has is shown as an empty place and kept (it does no harm).
		Owner->BarPlaces[Index].SkillId = Skill.IsEmpty() ? NAME_None : FName(*Skill);
		Owner->BarPlaces[Index].ItemId = (Skill.IsEmpty() && !Item.IsEmpty()) ? FName(*Item) : NAME_None;
	}
	Owner->bBarCustom = true;
}

void FBSUIBarSaveSection::ResetSave()
{
	if (!Owner)
	{
		return;
	}
	// A new hero, or a file without the section: the design's layout, from the first frame on.
	Owner->bBarCustom = false;
	for (FBSUIBarPlace& Place : Owner->BarPlaces)
	{
		Place = FBSUIBarPlace();
	}
	Owner->BarKnownSkills.Reset();
	Owner->bBarKnownSeen = false;
	Owner->Model.BarDragFrom = INDEX_NONE;
	Owner->Model.bSkillsOpen = false;
}

void UBSUISubsystem::RegisterBarSave()
{
	// The bar's test commands come with it (BSUIBarCheats).
	UBSUIBarCheats::RegisterWithCheatManagers();
	if (!BarSave.IsValid())
	{
		BarSave = MakeShared<FBSUIBarSaveSection>(this);
	}
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		// After "ui_help" (150): nothing depends on the order; the layout is ids only.
		Save->RegisterSection(this, BarSave.Get(), 160);
	}
	// Online: the bar of his hero's record, read as the save's section is (piece W).
	UBSNetBagComponent::ShowBar = [](UWorld* World, const FBSNetBar& Kept)
	{
		UBSUISubsystem* Interface = World ? World->GetSubsystem<UBSUISubsystem>() : nullptr;
		if (!Interface)
		{
			return false;
		}
		const TSharedRef<FJsonObject> Section = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> Places;
		for (int32 Index = 0; Index < ActionBarPlaceCount; ++Index)
		{
			const TSharedRef<FJsonObject> Place = MakeShared<FJsonObject>();
			if (!Kept.Held(Index).IsNone())
			{
				Place->SetStringField(Kept.IsItem(Index) ? TEXT("item") : TEXT("skill"), Kept.Held(Index).ToString());
			}
			Places.Add(MakeShared<FJsonValueObject>(Place));
		}
		Section->SetBoolField(TEXT("custom"), Kept.bCustom);
		Section->SetArrayField(TEXT("places"), Places);
		FBSUIBarSaveSection(Interface).ReadSave(*Section, 1);
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the action bar as his hero's record has it: %s"), *Interface->DescribeBarLayout());
		return true;
	};
}

void UBSUISubsystem::UnregisterBarSave()
{
	if (!BarSave.IsValid())
	{
		return;
	}
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->UnregisterSection(BarSave.Get());
	}
}

// ---------------------------------------------------------------------------------------------- the layout

void UBSUISubsystem::GetDefaultBarLayout(const UBSCombatComponent* Player, FBSUIBarPlace* Out) const
{
	// Out has room for the twelve places.
	for (int32 Index = 0; Index < ActionBarPlaceCount; ++Index)
	{
		Out[Index] = FBSUIBarPlace();
	}
	if (!Player)
	{
		return;
	}
	TArray<FBSSkillView> Views;
	Player->GetSkillViews(Views);
	GetDefaultBarLayout(Views, Out);
}

void UBSUISubsystem::GetDefaultBarLayout(const TArray<FBSSkillView>& Views, FBSUIBarPlace* Out) const
{
	for (int32 Index = 0; Index < ActionBarPlaceCount; ++Index)
	{
		Out[Index] = FBSUIBarPlace();
	}
	for (const FBSSkillView& View : Views)
	{
		const int32 Index = View.Spec.Slot - 1;
		if (Index >= 0 && Index < ActionBarPlaceCount && Out[Index].IsEmpty())
		{
			Out[Index].SkillId = View.Spec.Id;
		}
	}
}

void UBSUISubsystem::MakeBarCustom()
{
	if (!bBarCustom)
	{
		// What the bar shows now becomes the player's own; from here on only he changes it (and a skill he learns).
		GetDefaultBarLayout(BoundPlayerCombat.Get(), BarPlaces);
		bBarCustom = true;
	}
}

void UBSUISubsystem::NoteBarChanged(const TCHAR* Why)
{
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the action bar %s: %s"), Why, *DescribeBarLayout());
	// Online the server keeps it with his hero, where it keeps heroes (piece W).
	FBSNetBar Told;
	Told.bCustom = bBarCustom;
	for (int32 Index = 0; bBarCustom && Index < ActionBarPlaceCount; ++Index)
	{
		const bool bItem = BarPlaces[Index].SkillId.IsNone();
		Told.Put(Index, bItem ? BarPlaces[Index].ItemId : BarPlaces[Index].SkillId, bItem);
	}
	UBSNetBagComponent::TellBar(GetWorld(), Told);
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("the action bar changed"));
	}
}

FBSUIBarPlace UBSUISubsystem::GetBarPlace(int32 Index) const
{
	if (Index < 0 || Index >= ActionBarPlaceCount)
	{
		return FBSUIBarPlace();
	}
	if (const UBSActionSubsystem* Action = UBSActionSubsystem::Get(this); Action && Action->IsApplied())
	{
		// The action combat: 1 to 5 are the weapon's skills, 6 the race's own; there are no more.
		FBSUIBarPlace Place;
		if (Index < ActionBarActionPlaces)
		{
			Place.SkillId = Action->GetSkillOnKey(Index);
		}
		return Place;
	}
	if (!bBarCustom)
	{
		// The design's layout, asked now (the frame's copy may be a frame old).
		FBSUIBarPlace Default[12];
		GetDefaultBarLayout(BoundPlayerCombat.Get(), Default);
		return Default[Index];
	}
	return BarPlaces[Index];
}

bool UBSUISubsystem::PutSkillOnBar(FName SkillId, int32 Index)
{
	const UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (Index < 0 || Index >= ActionBarPlaceCount || !Player || SkillId.IsNone())
	{
		return false;
	}
	if (IsBarHeldByCast(*SkillId.ToString()))
	{
		return false;
	}
	TArray<FBSSkillView> Views;
	Player->GetSkillViews(Views);
	const FBSSkillView* View = ActionBarFindView(Views, SkillId);
	if (!View || !View->bKnown)
	{
		ShowError(BSLOC("You have not learned that yet"));
		PlaySound(TEXT("error"));
		return false;
	}
	MakeBarCustom();
	BarPlaces[Index] = FBSUIBarPlace();
	BarPlaces[Index].SkillId = SkillId;
	PlaySound(TEXT("click"));
	NoteBarChanged(*FString::Printf(TEXT("took %s on place %d"), *SkillId.ToString(), Index + 1));
	return true;
}

bool UBSUISubsystem::PutItemOnBar(FName ItemId, int32 Index)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (Index < 0 || Index >= ActionBarPlaceCount || !Items || ItemId.IsNone())
	{
		return false;
	}
	if (IsBarHeldByCast(*ItemId.ToString()))
	{
		return false;
	}
	// Only what is used from the bag goes on the bar: a draught, food, a scroll. Not what is worn, nor loot.
	if (!IsBarItem(ItemId))
	{
		ShowError(BSLOC("That cannot go on the action bar"));
		PlaySound(TEXT("error"));
		return false;
	}
	MakeBarCustom();
	BarPlaces[Index] = FBSUIBarPlace();
	BarPlaces[Index].ItemId = ItemId;
	PlaySound(TEXT("click"));
	NoteBarChanged(*FString::Printf(TEXT("took %s on place %d"), *ItemId.ToString(), Index + 1));
	return true;
}

bool UBSUISubsystem::IsBarItem(FName ItemId) const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	const FBSItemSpec* Spec = (Items && !ItemId.IsNone()) ? Items->FindItem(ItemId) : nullptr;
	return Spec && Spec->bUsable && Spec->EquipSlot == EBSEquipSlot::None;
}

bool UBSUISubsystem::IsBarHeldByCast(const TCHAR* What) const
{
	const UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (Player && Player->IsCasting())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the action bar is not changed (%s): a cast runs"), What);
		return true;
	}
	return false;
}

bool UBSUISubsystem::PutBagSlotOnBar(int32 BagSlot, int32 Index)
{
	if (!Bag.GetSlots().IsValidIndex(BagSlot) || Bag.GetSlots()[BagSlot].ItemId.IsNone())
	{
		return false;
	}
	return PutItemOnBar(Bag.GetSlots()[BagSlot].ItemId, Index);
}

void UBSUISubsystem::MoveBarPlace(int32 From, int32 To)
{
	if (From < 0 || From >= ActionBarPlaceCount || To < 0 || To >= ActionBarPlaceCount || From == To)
	{
		return;
	}
	MakeBarCustom();
	// Onto an empty place it moves; onto a full one the two swap.
	Swap(BarPlaces[From], BarPlaces[To]);
	PlaySound(TEXT("click"));
	NoteBarChanged(*FString::Printf(TEXT("moved place %d to %d"), From + 1, To + 1));
}

void UBSUISubsystem::ClearBarPlace(int32 Index)
{
	if (Index < 0 || Index >= ActionBarPlaceCount)
	{
		return;
	}
	MakeBarCustom();
	if (BarPlaces[Index].IsEmpty())
	{
		return;
	}
	BarPlaces[Index] = FBSUIBarPlace();
	PlaySound(TEXT("click"));
	NoteBarChanged(*FString::Printf(TEXT("cleared place %d"), Index + 1));
}

void UBSUISubsystem::ResetBarLayout()
{
	bBarCustom = false;
	for (FBSUIBarPlace& Place : BarPlaces)
	{
		Place = FBSUIBarPlace();
	}
	NoteBarChanged(TEXT("went back to the design's layout"));
}

FString UBSUISubsystem::DescribeBarLayout() const
{
	FString Text;
	for (int32 Index = 0; Index < ActionBarPlaceCount; ++Index)
	{
		const FBSUIBarPlace Place = GetBarPlace(Index);
		if (Place.IsEmpty())
		{
			continue;
		}
		Text += FString::Printf(TEXT("%s%d:%s"), Text.IsEmpty() ? TEXT("") : TEXT(" "), Index + 1, *(Place.SkillId.IsNone() ? Place.ItemId : Place.SkillId).ToString());
		if (!Place.ItemId.IsNone() && Model.Slots.IsValidIndex(Index))
		{
			Text += FString::Printf(TEXT("(%d)"), Model.Slots[Index].Count);
		}
	}
	return FString::Printf(TEXT("%s, %s"), bBarCustom ? TEXT("the player's own") : TEXT("the design's"), Text.IsEmpty() ? TEXT("empty") : *Text);
}

// ---------------------------------------------------------------------------------------------- every frame

void UBSUISubsystem::UpdateActionBar(UBSCombatComponent* Player)
{
	const UBSUISettings* Config = UBSUISettings::Get();
	TArray<FBSSkillView> Views;
	Player->GetSkillViews(Views);

	// A skill learned since the last frame goes on a bar the player arranged himself: to its design's place if that
	// is free, else to the first free place. (The design's layout has it already.)
	TSet<FName> Known;
	for (const FBSSkillView& View : Views)
	{
		if (View.bKnown)
		{
			Known.Add(View.Spec.Id);
		}
	}
	// A place whose skill is not this class's or whose item can no longer be used from the bar shows empty, so a new
	// skill may take it as it takes an empty one.
	auto IsFree = [this, &Views](const FBSUIBarPlace& Place)
	{
		return Place.IsEmpty() || (!Place.SkillId.IsNone() && !ActionBarFindView(Views, Place.SkillId))
			|| (Place.SkillId.IsNone() && !Place.ItemId.IsNone() && !IsBarItem(Place.ItemId));
	};
	const UBSActionSubsystem* Action = UBSActionSubsystem::Get(this);
	const bool bAction = Action && Action->IsApplied();
	Style->ShapeActionBar(bAction ? ActionBarActionPlaces : 0);
	if (bBarCustom && bBarKnownSeen && !bAction)
	{
		for (const FBSSkillView& View : Views)
		{
			if (!View.bKnown || BarKnownSkills.Contains(View.Spec.Id))
			{
				continue;
			}
			bool bOnBar = false;
			for (const FBSUIBarPlace& Place : BarPlaces)
			{
				bOnBar |= Place.SkillId == View.Spec.Id;
			}
			if (bOnBar)
			{
				continue;
			}
			int32 Free = (View.Spec.Slot >= 1 && View.Spec.Slot <= ActionBarPlaceCount && IsFree(BarPlaces[View.Spec.Slot - 1])) ? View.Spec.Slot - 1 : INDEX_NONE;
			for (int32 Index = 0; Free == INDEX_NONE && Index < ActionBarPlaceCount; ++Index)
			{
				if (IsFree(BarPlaces[Index]))
				{
					Free = Index;
				}
			}
			if (Free != INDEX_NONE)
			{
				BarPlaces[Free] = FBSUIBarPlace();
				BarPlaces[Free].SkillId = View.Spec.Id;
				NoteBarChanged(*FString::Printf(TEXT("took the new skill %s on place %d"), *View.Spec.Id.ToString(), Free + 1));
			}
		}
	}
	BarKnownSkills = MoveTemp(Known);
	bBarKnownSeen = true;
	if (!bBarCustom)
	{
		GetDefaultBarLayout(Views, BarPlaces);   // this frame's views, not asked for again
	}

	const float Global = Player->GetGlobalCooldownLeft();
	const bool bDead = Player->IsDead();
	const UBSInventoryComponent* Inventory = Bag.GetSource();
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	for (int32 Index = 0; Index < ActionBarPlaceCount && Index < Model.Slots.Num(); ++Index)
	{
		const FBSUIBarPlace Place = bAction ? GetBarPlace(Index) : BarPlaces[Index];
		FBSUIActionSlot Slot;
		bool bFilled = false;
		if (const FBSSkillView* View = ActionBarFindView(Views, Place.SkillId))
		{
			const FName* Icon = Config->SkillIcons.Find(View->Spec.Id);
			Slot.Icon = Icon ? *Icon : Config->DefaultSkillIcon;
			Slot.SkillId = View->Spec.Id;
			Slot.CooldownLeft = View->CooldownLeft;
			Slot.CooldownTotal = View->CooldownTotal;
			// Only the global cooldown runs on it: the lighter wedge with no number.
			Slot.bGlobalCooldown = Global > 0.f && FMath::IsNearlyEqual(View->CooldownLeft, Global, 0.001f);
			Slot.bLocked = !View->bKnown;
			Slot.bUsable = View->bKnown && View->Spec.bBuilt && !bDead;
			if (Slot.bUsable)
			{
				const EBSSkillResult Result = Player->CanUseSkill(View->Spec.Slot);
				Slot.bOutOfRange = Result == EBSSkillResult::OutOfRange || Result == EBSSkillResult::TooClose;
			}
			// Auto-attack swings the class's first skill by itself: its place glows while it is on, wherever it is.
			Slot.bActive = View->Spec.Slot == 1 && Player->IsAutoAttacking() && !bDead;
			if (bAction)
			{
				// Aimed by hand: nobody is out of range before he tries, and only a skill's own wait is shown.
				Slot.CooldownLeft = Player->GetOwnCooldownLeft(View->Spec.Id);
				Slot.CooldownTotal = Player->GetOwnCooldownTotal(View->Spec.Id);
				Slot.bGlobalCooldown = Slot.bOutOfRange = Slot.bActive = false;
			}
			bFilled = true;
		}
		else if (!Place.ItemId.IsNone() && Place.SkillId.IsNone() && IsBarItem(Place.ItemId))
		{
			// An item: its icon, how many he carries (shown at 0 too, greyed, until more come) and its wait. (One the
			// design no longer has, or that is now worn, is not shown: the place looks and acts empty.)
			const FBSUIItem* Shown = Bag.FindItem(Place.ItemId);
			const FBSItemSpec* Spec = Items ? Items->FindItem(Place.ItemId) : nullptr;
			Slot.Icon = (Shown && !Shown->Icon.IsNone()) ? Shown->Icon : ((Spec && !Spec->Icon.IsNone()) ? Spec->Icon : FName(TEXT("icon_ui_bag")));
			Slot.ItemId = Place.ItemId;
			Slot.Quality = Shown ? Shown->QualityToken : (Spec ? FBSUIBag::QualityTokenOf(Spec->Kind, Spec->Tier) : FName(NAME_None));
			Slot.Count = Inventory ? Inventory->CountOf(Place.ItemId) : 0;
			Slot.CooldownLeft = Inventory ? Inventory->GetUseCooldownLeft(Place.ItemId) : 0.f;
			Slot.CooldownTotal = Inventory ? Inventory->GetUseCooldownTotal(Place.ItemId) : 0.f;
			Slot.bUsable = Slot.Count > 0 && !bDead;
			bFilled = true;
		}
		if (bFilled)
		{
			Slot.KeyLabel = KeyLabel(UBSKeyMap::SlotKey(Index), true);
			SetActionSlot(Index, Slot);
		}
		else if (bSlotFromCombat[Index])
		{
			SetActionSlot(Index, FBSUIActionSlot());
		}
		// A place this layout did not fill is left as it is (a test's BSUISlot); one it filled before is cleared.
		bSlotFromCombat[Index] = bFilled;
	}

	// The skills window's rows: every skill of the class, in the order of its places. Made again only while the window
	// is open or when the class's skills or what is learned have changed (not every frame for a closed window).
	uint32 RowsKey = static_cast<uint32>(Views.Num());
	for (const FBSSkillView& View : Views)
	{
		RowsKey = HashCombine(RowsKey, HashCombine(GetTypeHash(View.Spec.Id), View.bKnown ? 1u : 0u));
	}
	if (RowsKey == SkillRowsKey && !IsPartVisible(TEXT("skills")))
	{
		return;
	}
	SkillRowsKey = RowsKey;
	Model.SkillRows.Reset();
	for (const FBSSkillView& View : Views)
	{
		FBSUISkillRow Row;
		Row.SkillId = View.Spec.Id;
		Row.Name = View.Spec.Name;
		const FName* Icon = Config->SkillIcons.Find(View.Spec.Id);
		Row.Icon = Icon ? *Icon : Config->DefaultSkillIcon;
		Row.bKnown = View.bKnown;
		Row.Level = View.Spec.LearnedAtLevel;
		Model.SkillRows.Add(Row);
	}
	TMap<FName, int32> Order;
	for (const FBSSkillView& View : Views)
	{
		Order.Add(View.Spec.Id, View.Spec.Slot);
	}
	Model.SkillRows.StableSort([&Order](const FBSUISkillRow& A, const FBSUISkillRow& B) { return Order.FindRef(A.SkillId) < Order.FindRef(B.SkillId); });
}

// ---------------------------------------------------------------------------------------------- using a place

void UBSUISubsystem::PressSlot(int32 Index, bool bByKey)
{
	// Under the title or through a spyglass the keys belong to them: nothing on the bar is used.
	if (!Model.Slots.IsValidIndex(Index) || Model.bTitle || Model.bSpyglass)
	{
		return;
	}
	Model.Slots[Index].PressedAt = Model.Now;
	const FBSUIBarPlace Place = GetBarPlace(Index);
	if (UBSActionSubsystem* Action = UBSActionSubsystem::Get(this); Action && Action->IsApplied() && !Place.SkillId.IsNone())
	{
		Action->Ask(EBSActAsk::Skill, Index);
		return;
	}
	if (!Place.SkillId.IsNone())
	{
		// A skill is found by its id; combat is asked for it by its own slot. A refusal comes back through
		// OnSkillRefused and is shown as the red line.
		UBSCombatSubsystem* Combat = BoundCombat.Get();
		const UBSCombatComponent* Player = BoundPlayerCombat.Get();
		if (!Combat || !Player)
		{
			return;
		}
		TArray<FBSSkillView> Views;
		Player->GetSkillViews(Views);
		if (const FBSSkillView* View = ActionBarFindView(Views, Place.SkillId))
		{
			// A key goes by combat's press (in mixed aiming a circle on the ground waits for the key to be let go:
			// ReleaseSlot); a click uses the skill at once.
			if (bByKey)
			{
				// The key that holds a circle on the ground is remembered with the skill's slot as it was pressed:
				// only that key's release uses it (the judge's read of the merge, 3 Dec 2026).
				if (Combat->PressPlayerSlot(View->Spec.Slot))
				{
					HeldBarPlace = Index;
					HeldBarSkillSlot = View->Spec.Slot;
				}
			}
			else
			{
				Combat->UsePlayerSkill(View->Spec.Slot);
			}
		}
	}
	else if (!Place.ItemId.IsNone())
	{
		// Only a thing used from the bag: a saved place whose item is now worn (or gone) does nothing, never equips.
		if (!IsBarItem(Place.ItemId))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: place %d holds %s, which is not used from the bar: nothing is done"), Index + 1, *Place.ItemId.ToString());
			return;
		}
		UseBarItem(Place.ItemId);
	}
}

void UBSUISubsystem::ReleaseSlot(int32 Index)
{
	// A key let go (task skills-001): the key that holds a circle on the ground in mixed aiming uses it now, by the
	// skill's slot as it was when pressed (whatever the place holds now); any other key's release does nothing. Under the
	// title or a spyglass the hold is given up instead (UpdateHeldKey gives it up as soon as either comes up).
	if (Index != HeldBarPlace || HeldBarPlace == INDEX_NONE)
	{
		return;
	}
	const int32 Slot = HeldBarSkillSlot;
	HeldBarPlace = INDEX_NONE;
	HeldBarSkillSlot = 0;
	UBSCombatSubsystem* Combat = BoundCombat.Get();
	if (!Combat)
	{
		return;
	}
	if (Model.bTitle || Model.bSpyglass)
	{
		Combat->CancelHeldPlayerSlot();
		return;
	}
	Combat->ReleasePlayerSlot(Slot);
}

void UBSUISubsystem::UpdateHeldKey()
{
	// A circle on the ground held when the title or a spyglass comes up is given up at once: its ring goes and its
	// key's release uses nothing. So is one combat no longer holds (another key took the hold over).
	if (HeldBarPlace == INDEX_NONE)
	{
		return;
	}
	UBSCombatSubsystem* Combat = BoundCombat.Get();
	if (!Combat || Model.bTitle || Model.bSpyglass || Combat->GetHeldPlayerSlot() != HeldBarSkillSlot)
	{
		if (Combat && Combat->GetHeldPlayerSlot() == HeldBarSkillSlot)
		{
			Combat->CancelHeldPlayerSlot();
		}
		HeldBarPlace = INDEX_NONE;
		HeldBarSkillSlot = 0;
	}
}

void UBSUISubsystem::HandleAppActive(const bool bActive)
{
	// The game's window lost the keyboard (another program came in front): the held key is let go where the game cannot
	// see it, so the hold is given up now: its ring goes, and a release that reaches the game later uses nothing
	// (ReleaseSlot finds no held place). Each place of the bar has one key of its own (BindInput: Keys[Index]), so the
	// place is the key; a key's auto-repeat is IE_Repeat, which is not bound, so only the first press takes a hold.
	if (bActive || HeldBarPlace == INDEX_NONE)
	{
		return;
	}
	UBSCombatSubsystem* Combat = BoundCombat.Get();
	if (Combat && Combat->GetHeldPlayerSlot() == HeldBarSkillSlot)
	{
		Combat->CancelHeldPlayerSlot();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the game's window lost the keyboard: the held key of place %d is given up, and its release will use nothing"), HeldBarPlace + 1);
	HeldBarPlace = INDEX_NONE;
	HeldBarSkillSlot = 0;
}

void UBSUISubsystem::UseBarItem(FName ItemId)
{
	// (Online the bag asks the server by itself, and a second press before its answer asks nothing: UBSInventoryComponent::AskServer.)
	UBSInventoryComponent* Inventory = Bag.GetSource();
	if (!Inventory)
	{
		ShowError(BSLOC("You cannot use that yet"));
		return;
	}
	const int32 BagSlot = Inventory->FindSlotOf(ItemId);
	if (BagSlot == INDEX_NONE)
	{
		ShowError(BSFMT("You have no {Item} left", { TEXT("Item"), ItemName(ItemId) }));
		return;
	}
	// The same as a right click on it in the bag (UseBagSlot, without a trader's sale): the same refusals.
	const EBSItemResult Result = Inventory->UseSlot(BagSlot);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
	}
}

// ---------------------------------------------------------------------------------------------- dragging a place

int32 UBSUISubsystem::BarPlaceAtAbsolute(const FVector2f& Absolute) const
{
	if (!Root.IsValid() || !Style.IsValid() || !IsPartVisible(ActionBarPart))
	{
		return INDEX_NONE;
	}
	TArray<SBSHudRoot::FPartRect> Rects;
	Root->GetPartRects(Rects);
	// Only where the bar is on top: a window drawn over it there (they all are drawn after it) takes the drop instead.
	static const TSet<FName> Over = { TEXT("menu"), TEXT("bag"), TEXT("bag32"), TEXT("character"), TEXT("character2"), TEXT("log"), TEXT("skills"),
		TEXT("quest"), TEXT("mount"), TEXT("guild"), TEXT("vendor"), TEXT("trainer"), TEXT("map"), TEXT("spyglass"), TEXT("title"), TEXT("emotes"), TEXT("pause") };
	const FVector2f Point = Root->AbsoluteToPicture(Absolute);
	for (const SBSHudRoot::FPartRect& Rect : Rects)
	{
		if (Rect.bVisible && Over.Contains(Rect.Part) && Point.X >= Rect.Widget.Min.X && Point.X < Rect.Widget.Max.X && Point.Y >= Rect.Widget.Min.Y && Point.Y < Rect.Widget.Max.Y)
		{
			return INDEX_NONE;
		}
	}
	const SBSHudRoot::FPartRect* Found = Rects.FindByPredicate([](const SBSHudRoot::FPartRect& Each) { return Each.Part == ActionBarPart; });
	if (!Found)
	{
		return INDEX_NONE;
	}
	// The bar where it is drawn (the sheet's place when it is not), from picture pixels to the group's design pixels.
	const FBSUIGroup& Group = Style->Group(ActionBarGroup);
	const FBox2f Drawn = (Found->bVisible && Found->Widget.GetSize().X > 1.f) ? Found->Widget : Found->Sheet;
	if (Drawn.GetSize().X < 1.f || Group.Size.X < 1.f)
	{
		return INDEX_NONE;
	}
	const float PerDesign = Drawn.GetSize().X / Group.Size.X;
	const FVector2f Local = (Root->AbsoluteToPicture(Absolute) - Drawn.Min) / PerDesign;
	const int32 Count = FMath::Min3(Group.RepeatCount, Model.Slots.Num(), ActionBarPlaceCount);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (ActionBarInside(SBSActionBar::SlotRect(Group, Index), Local))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool UBSUISubsystem::BeginBarDrag(int32 Index)
{
	if (Index < 0 || Index >= ActionBarPlaceCount || GetBarPlace(Index).IsEmpty())
	{
		return false;
	}
	// Nothing is dragged while a cast runs: the bar stays as the cast began.
	const UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (Player && Player->IsCasting())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: place %d is not dragged: a cast runs"), Index + 1);
		return false;
	}
	Model.BarDragFrom = Index;
	Model.BarDragAbsolute = GetPointerAbsolute();
	return true;
}

void UBSUISubsystem::MoveBarDrag(const FVector2f& Absolute)
{
	Model.BarDragAbsolute = Absolute;
}

void UBSUISubsystem::EndBarDrag(const FVector2f& Absolute)
{
	const int32 From = Model.BarDragFrom;
	Model.BarDragFrom = INDEX_NONE;
	if (From < 0 || From >= ActionBarPlaceCount)
	{
		return;
	}
	const int32 To = BarPlaceAtAbsolute(Absolute);
	if (To == From || IsBarHeldByCast(TEXT("a place dragged")))
	{
		return;
	}
	if (To != INDEX_NONE)
	{
		MoveBarPlace(From, To);
	}
	else if (WindowAtAbsolute(Absolute).IsNone())
	{
		// Let go on nothing: the place is cleared (the skill stays learned, the item stays in the bag).
		ClearBarPlace(From);
	}
}

void UBSUISubsystem::CancelBarDrag()
{
	Model.BarDragFrom = INDEX_NONE;
}

// ---------------------------------------------------------------------------------------------- the skills window

void UBSUISubsystem::OnKeySkills()
{
	if (!Model.bMenuOpen && !Model.bSettingsOpen)
	{
		ToggleSkills();
	}
}

// ---------------------------------------------------------------------------------------------- the sell hold

bool UBSUISubsystem::BeginSellHold(int32 Slot)
{
	CancelSellHold();
	if (!Model.bVendorOpen || !IsPartVisible(ActionBarVendorWindow) || !Bag.GetSlots().IsValidIndex(Slot) || Bag.GetSlots()[Slot].ItemId.IsNone())
	{
		return false;
	}
	SellHold.Slot = Slot;
	SellHold.ItemId = Bag.GetSlots()[Slot].ItemId;
	SellHold.Start = FPlatformTime::Seconds();
	SellHold.bDone = false;
	return true;
}

float UBSUISubsystem::SellHoldShareNow(int32& OutCount) const
{
	OutCount = 0;
	if (SellHold.Slot == INDEX_NONE || !Bag.GetSlots().IsValidIndex(SellHold.Slot) || Bag.GetSlots()[SellHold.Slot].ItemId != SellHold.ItemId)
	{
		return 0.f;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	OutCount = Bag.GetSlots()[SellHold.Slot].Count;
	// Only a stack of more than one that the trader buys has a ring; anything else waits for the release (one piece).
	if (OutCount <= 1 || !Items || Items->GetSellPrice(SellHold.ItemId) <= 0)
	{
		return 0.f;
	}
	const double Seconds = FMath::Max(UBSUISettings::Get()->SellHoldSeconds, 0.1f);
	return static_cast<float>(FMath::Clamp((FPlatformTime::Seconds() - SellHold.Start) / Seconds, 0.0, 1.0));
}

void UBSUISubsystem::EndSellHold(bool bOverSameSlot)
{
	// The release asks the tick's own question by the live clock: a hold that is full now sells the stack even when no
	// frame came between (a hitch), and one that is not full sells one piece.
	int32 Count = 0;
	const float Share = (SellHold.Slot != INDEX_NONE && !SellHold.bDone) ? SellHoldShareNow(Count) : 0.f;
	const FSellHold Was = SellHold;
	CancelSellHold();
	// Held to the end, the stack was sold already; let go elsewhere, nothing is sold.
	if (Was.Slot == INDEX_NONE || Was.bDone || !bOverSameSlot)
	{
		return;
	}
	if (!Bag.GetSlots().IsValidIndex(Was.Slot) || Bag.GetSlots()[Was.Slot].ItemId != Was.ItemId)
	{
		return;
	}
	if (Share >= 1.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: the right button held to its end on bag slot %d and let go: the stack of %d %s is sold"), Was.Slot, Count, *Was.ItemId.ToString());
		SellBagSlot(Was.Slot, -1, Was.ItemId);
		return;
	}
	// Let go before the ring was full: one piece (a thing that does not stack is asked for twice, SellBagSlot).
	SellBagSlot(Was.Slot, 1, Was.ItemId);
}

void UBSUISubsystem::CancelSellHold()
{
	SellHold = FSellHold();
	Model.SellHoldSlot = INDEX_NONE;
	Model.SellHoldShare = 0.f;
}

void UBSUISubsystem::UpdateSellHold()
{
	if (SellHold.Slot == INDEX_NONE)
	{
		return;
	}
	// The trader's window closed, or the slot holds something else now: the hold is given up.
	if (!Model.bVendorOpen || !IsPartVisible(ActionBarVendorWindow) || !Bag.GetSlots().IsValidIndex(SellHold.Slot) || Bag.GetSlots()[SellHold.Slot].ItemId != SellHold.ItemId)
	{
		CancelSellHold();
		return;
	}
	Model.SellHoldSlot = INDEX_NONE;
	Model.SellHoldShare = 0.f;
	if (SellHold.bDone)
	{
		return;
	}
	int32 Count = 0;
	const float Share = SellHoldShareNow(Count);
	if (Count <= 1 || Share <= 0.f)
	{
		return;
	}
	if (Share < 1.f)
	{
		Model.SellHoldSlot = SellHold.Slot;
		Model.SellHoldShare = Share;
		return;
	}
	// Full: the whole stack, once. The item subsystem never sells more than the slot holds.
	SellHold.bDone = true;
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: the right button held %.2f s on bag slot %d: the stack of %d %s is sold"), UBSUISettings::Get()->SellHoldSeconds, SellHold.Slot, Count, *SellHold.ItemId.ToString());
	SellBagSlot(SellHold.Slot, -1, SellHold.ItemId);
}
