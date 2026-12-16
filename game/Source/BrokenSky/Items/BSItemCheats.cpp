#include "BSItemCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSGameSettings.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSDraughtEffects.h"
#include "BSRuneSubsystem.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString ResultWord(EBSItemResult Result)
	{
		return StaticEnum<EBSItemResult>()->GetNameStringByValue(static_cast<int64>(Result));
	}

	FString SectionText(const UBSItemSubsystem& Items)
	{
		const TSharedRef<FJsonObject> Section = MakeShared<FJsonObject>();
		Items.WriteSection(*Section);
		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Section, Writer);
		return Text;
	}

	TSharedPtr<FJsonObject> ParseText(const FString& Text)
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		FJsonSerializer::Deserialize(Reader, Root);
		return Root;
	}
}

void UBSItemCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSItemCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSItemCheats>(Manager));
		}
	}));
}

UBSItemSubsystem* UBSItemCheats::GetItems() const
{
	return UBSItemSubsystem::Get(this);
}

UBSInventoryComponent* UBSItemCheats::GetBag() const
{
	const UBSItemSubsystem* Items = GetItems();
	UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	if (!Bag)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBag: the player has no inventory yet"));
	}
	return Bag;
}

void UBSItemCheats::Answer(const FString& What, EBSItemResult Result, FName Expect) const
{
	const FString Word = ResultWord(Result);
	const UBSInventoryComponent* Bag = GetBag();
	const FString Purse = Bag ? FString::Printf(TEXT("; the purse holds %d silver, %d of %d slots are used"), Bag->GetMoney(), Bag->GetUsedSlots(), Bag->GetSlotCount()) : FString();
	if (Expect.IsNone() || Word.Equals(Expect.ToString(), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: %s (\"%s\")%s"), *What, *Word, *UBSInventoryComponent::ResultText(Result), *Purse);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: %s, and %s was expected%s"), *What, *Word, *Expect.ToString(), *Purse);
	}
}

void UBSItemCheats::BSBag()
{
	if (const UBSInventoryComponent* Bag = GetBag())
	{
		TArray<FString> Lines;
		Bag->Describe(Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSBag: %s"), *Line);
		}
	}
}

void UBSItemCheats::BSBagItems()
{
	const UBSItemSubsystem* Items = GetItems();
	if (!Items)
	{
		return;
	}
	for (const FName& ItemId : Items->GetItemOrder())
	{
		const FBSItemSpec* Spec = Items->FindItem(ItemId);
		if (!Spec || !Spec->bUsable)
		{
			continue;
		}
		FString Does;
		if (Spec->EquipSlot != EBSEquipSlot::None)
		{
			Does = FString::Printf(TEXT("worn: %s"), UBSInventoryComponent::SlotWord(Spec->EquipSlot));
			if (!Spec->ForClass.IsNone())
			{
				Does += FString::Printf(TEXT(", for %s, tier %d"), *Spec->ForClass.ToString(), Spec->Tier);
			}
			if (!Spec->EffectKind.IsNone())
			{
				Does += FString::Printf(TEXT(", %s +%.0f%%"), *Spec->EffectKind.ToString(), Spec->EffectPercent);
			}
		}
		else if (Spec->BagSlots > 0)
		{
			Does = FString::Printf(TEXT("opened: %d more slots"), Spec->BagSlots);
		}
		else if (Spec->HealNow > 0.f)
		{
			Does = FString::Printf(TEXT("heals %.0f at once, %.0f s cooldown"), Spec->HealNow, Spec->UseCooldown);
		}
		else if (Spec->HealOverSeconds > 0.f)
		{
			Does = FString::Printf(TEXT("his health back over %.0f s%s"), Spec->HealOverSeconds, Spec->bOutOfCombatOnly ? TEXT(", out of combat") : TEXT(""));
		}
		else
		{
			Does = Spec->bConsumed ? TEXT("used up, does nothing") : TEXT("fires OnItemUsed");
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagItems: %s (%s, %s): %s; stack %d, a vendor asks %d and gives %d"), *ItemId.ToString(), *Spec->Kind.ToString(), *Spec->Quality.ToString(),
			*Does, Spec->MaxStack, Spec->PriceSilver, Spec->SellSilver);
	}
}

void UBSItemCheats::BSBagGive(FName ItemId, int32 Count)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		const int32 Left = Bag->AddItem(ItemId, Count, EBSItemWhy::Other);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagGive %s %d: %d did not go into the slots; he has %d of it, %d things wait, %d of %d slots are used"), *ItemId.ToString(), Count, Left,
			Bag->CountOf(ItemId), Bag->GetWaitingCount(), Bag->GetUsedSlots(), Bag->GetSlotCount());
	}
}

void UBSItemCheats::BSBagTake(FName ItemId, int32 Count)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		const int32 Taken = Bag->RemoveItem(ItemId, Count);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagTake %s %d: %d taken; he has %d of it, %d things wait"), *ItemId.ToString(), Count, Taken, Bag->CountOf(ItemId), Bag->GetWaitingCount());
	}
}

void UBSItemCheats::BSBagDrop(int32 Slot, int32 Count)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagDrop %d %d: %s; %d things wait"), Slot, Count, Bag->RemoveFromSlot(Slot, Count) ? TEXT("thrown away") : TEXT("the slot holds fewer"), Bag->GetWaitingCount());
	}
}

void UBSItemCheats::BSBagMove(int32 From, int32 To)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagMove %d %d: %s"), From, To, Bag->MoveSlot(From, To) ? TEXT("moved") : TEXT("nothing to move"));
	}
}

void UBSItemCheats::BSBagMoney(int32 Change)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		const bool bDone = Bag->AddMoney(Change);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagMoney %d: %s; the purse holds %d silver"), Change, bDone ? TEXT("done") : TEXT("the purse holds too little"), Bag->GetMoney());
	}
}

void UBSItemCheats::BSBagMoneySet(int32 Silver)
{
	UBSInventoryComponent* Bag = GetBag();
	if (!Bag)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagMoneySet %d: the hero has no bag"), Silver);
		return;
	}
	// AddMoney takes a change either way (a lower purse pays the difference) and nothing at all for the same sum.
	const int32 Wanted = FMath::Max(Silver, 0);
	Bag->AddMoney(Wanted - Bag->GetMoney());
	if (Bag->GetMoney() == Wanted)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagMoneySet %d: done; the purse holds %d silver"), Silver, Bag->GetMoney());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagMoneySet %d: NOT done; the purse holds %d silver"), Silver, Bag->GetMoney());
	}
}

void UBSItemCheats::BSBagUse(FName ItemId, FName Expect)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		const int32 Slot = Bag->FindSlotOf(ItemId);
		Answer(FString::Printf(TEXT("BSBagUse %s (slot %d)"), *ItemId.ToString(), Slot), Bag->UseSlot(Slot), Expect);
	}
}

void UBSItemCheats::BSBagUseSlot(int32 Slot, FName Expect)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		Answer(FString::Printf(TEXT("BSBagUseSlot %d"), Slot), Bag->UseSlot(Slot), Expect);
	}
}

void UBSItemCheats::BSBagUnequip(FName SlotWord, FName Expect)
{
	if (UBSInventoryComponent* Bag = GetBag())
	{
		Answer(FString::Printf(TEXT("BSBagUnequip %s"), *SlotWord.ToString()), Bag->Unequip(UBSInventoryComponent::SlotFromWord(SlotWord.ToString()), -1), Expect);
	}
}

void UBSItemCheats::BSBagExpect(const FString& What, const FString& Value)
{
	const UBSItemSubsystem* Items = GetItems();
	const UBSInventoryComponent* Bag = GetBag();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Unit = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Items || !Bag || !Unit)
	{
		return;
	}
	FString Key = What;
	FString Rest;
	What.Split(TEXT("."), &Key, &Rest);
	const FName Id(*Rest.ToLower());
	FString Is;
	bool bYes = false;
	bool bKnownKey = true;
	auto Whole = [&Is, &bYes, &Value](int32 Number)
	{
		Is = FString::FromInt(Number);
		bYes = Number == FCString::Atoi(*Value);
	};
	if (Key == TEXT("count")) { Whole(Bag->CountOf(Id)); }
	else if (Key == TEXT("room")) { Whole(Bag->RoomFor(Id)); }
	else if (Key == TEXT("cooling")) { Whole(Bag->GetUseCooldownLeft(Id) > 0.f ? 1 : 0); }
	else if (Key == TEXT("silver")) { Whole(Bag->GetMoney()); }
	else if (Key == TEXT("slots")) { Whole(Bag->GetSlotCount()); }
	else if (Key == TEXT("used")) { Whole(Bag->GetUsedSlots()); }
	else if (Key == TEXT("waiting")) { Whole(Bag->GetWaitingCount()); }
	else if (Key == TEXT("waits"))
	{
		// waits.<item>: how many of it wait for room in the bag (armour-swap-light-001: an old save's moved pieces)
		TArray<FBSBagSlot> Queue;
		Bag->GetWaiting(Queue);
		int32 Number = 0;
		for (const FBSBagSlot& Each : Queue)
		{
			Number += Each.ItemId == Id ? Each.Count : 0;
		}
		Whole(Number);
	}
	else if (Key == TEXT("slot"))
	{
		// slot.<n>: what lies in the bag's slot n, as <item> or <item>*<count> for more than one; none: the slot is free.
		// A slot the bag does not have is never a yes (the same task: slot for slot).
		const TArray<FBSBagSlot>& All = Bag->ReadSlots();
		// The slot's number is whole: digits only (IsNumeric takes "1.5" too, and Atoi would read it as 1), read here
		// with the bag's size as its limit, so that no number is too long to read.
		int32 Index = Rest.IsEmpty() ? INDEX_NONE : 0;
		for (const TCHAR Letter : Rest)
		{
			if (!FChar::IsDigit(Letter) || Index == INDEX_NONE || Index >= All.Num())
			{
				Index = INDEX_NONE;
				break;
			}
			Index = Index * 10 + (Letter - TEXT('0'));
		}
		if (!All.IsValidIndex(Index))
		{
			Is = TEXT("no such slot");
		}
		else if (All[Index].ItemId.IsNone())
		{
			Is = TEXT("none");
		}
		else
		{
			// One piece is its bare word; any other count is said with it (a taken slot that counts nothing too).
			Is = All[Index].Count != 1 ? FString::Printf(TEXT("%s*%d"), *All[Index].ItemId.ToString(), All[Index].Count) : All[Index].ItemId.ToString();
		}
		bYes = All.IsValidIndex(Index) && Is.Equals(Value, ESearchCase::IgnoreCase);
	}
	else if (Key == TEXT("teachable")) { Whole(Unit->GetTeachableCount()); }
	else if (Key == TEXT("level")) { Whole(Unit->GetLevel()); }
	else if (Key == TEXT("xp")) { Whole(Unit->GetExperience()); }
	else if (Key == TEXT("known")) { Whole(Unit->IsSkillKnown(Id) ? 1 : 0); }
	else if (Key == TEXT("sells")) { Whole(Items->GetSellPrice(Id)); }
	else if (Key == TEXT("sold"))
	{
		// sold.<npc>.<item>: what the trader asks for it, 0 if it is not in his stock (acc-001, the judge's point)
		FString Npc;
		FString ItemWord;
		Rest.ToLower().Split(TEXT("."), &Npc, &ItemWord);
		TArray<FBSVendorOffer> Offers;
		int32 Asks = 0;
		if (Items->GetVendorStock(FName(*Npc), Offers))
		{
			for (const FBSVendorOffer& Offer : Offers)
			{
				Asks = Offer.ItemId == FName(*ItemWord) ? Offer.PriceSilver : Asks;
			}
		}
		Whole(Asks);
	}
	else if (Key == TEXT("drop") || Key == TEXT("reward"))
	{
		// drop.<creature>.<item>, reward.<quest>.<item>: where a thing comes from, as the game itself read the design (acc-001)
		FString Whose;
		FString ItemWord;
		Rest.ToLower().Split(TEXT("."), &Whose, &ItemWord);
		const FName ItemId(*ItemWord);
		int32 Number = 0;
		if (Key == TEXT("drop"))
		{
			UBSCombatSubsystem* Rules = UBSCombatSubsystem::Get(this);
			const FBSCreatureSpec* Spec = Rules ? Rules->GetData().FindCreature(FName(*Whose)) : nullptr;
			for (const FBSDropSpec& Drop : Spec ? Spec->Drops : TArray<FBSDropSpec>())
			{
				Number += Drop.Item == ItemId ? FMath::RoundToInt32(Drop.Chance * 1000.f) : 0;
			}
		}
		else if (const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this))
		{
			FBSQuestLogEntry Entry;
			if (Quests->GetQuest(FName(*Whose), Entry))
			{
				for (const FBSQuestItemStack& Stack : Entry.Rewards.Items)
				{
					Number += Stack.ItemId == ItemId ? Stack.Count : 0;
				}
				for (const FBSQuestItemStack& Stack : Entry.Rewards.ChooseOne)
				{
					Number += Stack.ItemId == ItemId ? Stack.Count : 0;
				}
			}
		}
		Whole(Number);
	}
	else if (Key == TEXT("worn"))
	{
		const FName Worn = Bag->GetWorn(UBSInventoryComponent::SlotFromWord(Rest));
		Is = Worn.IsNone() ? FString(TEXT("none")) : Worn.ToString();
		bYes = Is.Equals(Value, ESearchCase::IgnoreCase);
	}
	else if (Key == TEXT("power"))
	{
		Is = FString::Printf(TEXT("%.2f"), Unit->GetGearPower());
		bYes = FMath::IsNearlyEqual(Unit->GetGearPower(), FCString::Atof(*Value), 0.006f) && FMath::IsNearlyEqual(Bag->GetWeaponPower(), Unit->GetGearPower(), 0.001f);
	}
	else if (Key == TEXT("health"))
	{
		const float Percent = Unit->GetHealthShare() * 100.f;
		Is = FString::Printf(TEXT("%.0f"), Percent);
		bYes = FMath::Abs(Percent - FCString::Atof(*Value)) <= 2.f;
	}
	// The Dreamer's Draught (dreamer-001): his damage and his healing against what they are without his blessings, a
	// blessing's seconds left, whether he is a trader to the player now, and the swimming head (its screen and sway).
	else if (Key == TEXT("dmgx") || Key == TEXT("healx"))
	{
		const bool bDamage = Key == TEXT("dmgx");
		const float Plain = bDamage ? Unit->DamageFactorWith(Unit->GetGearPower(), Unit->GetGearBonus(), false) : Unit->HealFactorWith(Unit->GetGearPower(), Unit->GetGearBonus(), false);
		const float Ratio = Plain > 0.f ? (bDamage ? Unit->GetDamageFactor() : Unit->GetHealFactor()) / Plain : 0.f;
		Is = FString::Printf(TEXT("%.3f (factor %.3f, %.3f without blessings)"), Ratio, bDamage ? Unit->GetDamageFactor() : Unit->GetHealFactor(), Plain);
		bYes = FMath::IsNearlyEqual(Ratio, FCString::Atof(*Value), 0.005f);
	}
	else if (Key == TEXT("blow"))
	{
		// Real blows on a creature near him (the "training dummy" of the test: any live creature within 20 m), through the
		// combat's own sum (ApplyDamage from him): his first skill's least blow as he deals it now, and as he dealt it
		// without his blessings; the creature takes each at full health and is left as it was found. Value: the ratio.
		UBSCombatComponent* Hero = Combat->GetPlayerCombat();
		TArray<UBSCombatComponent*> Units;
		if (Hero && Hero->GetOwner())
		{
			Combat->GetUnits(Units);
		}
		UBSCombatComponent* Dummy = nullptr;
		for (UBSCombatComponent* Each : Units)
		{
			if (Each && Each != Hero && Each->GetCreatureSpec() && !Each->IsDead() && FVector::Dist(Each->GetOwner()->GetActorLocation(), Hero->GetOwner()->GetActorLocation()) < 2000.0)
			{
				Dummy = Each;
				break;
			}
		}
		const FBSSkillSpec* Skill = Units.Num() > 0 ? Hero->ReadSkills().FindByPredicate([](const FBSSkillSpec& Each) { return Each.DamageMax > 0.f; }) : nullptr;
		if (!Dummy || !Skill)
		{
			Is = Units.Num() == 0 ? TEXT("no hero, or nothing in the world fights") : Dummy ? TEXT("no skill of his deals damage") : TEXT("no live creature within 20 m");
		}
		else
		{
			float Min = 0.f;
			float Max = 0.f;
			Hero->GetSkillDamage(*Skill, Min, Max);
			const float Plain = Hero->DamageFactorWith(Hero->GetGearPower(), Hero->GetGearBonus(), false);
			const float PlainMin = FMath::RoundToFloat(Skill->DamageMin * Plain);
			const float Had = Dummy->GetHealth();
			Dummy->SetHealthForTest(Dummy->GetMaxHealth());
			const float TakenNow = Dummy->ApplyDamage(Min, Hero, Skill->Id, false);
			Dummy->SetHealthForTest(Dummy->GetMaxHealth());
			const float TakenPlain = Dummy->ApplyDamage(PlainMin, Hero, Skill->Id, false);
			Dummy->SetHealthForTest(Had);
			const float Ratio = TakenPlain > 0.f ? TakenNow / TakenPlain : 0.f;
			Is = FString::Printf(TEXT("%.3f: %s's least blow %.0f now (to %.0f), %.0f without blessings; %s (%.0f health) took %.0f and %.0f"), Ratio, *Skill->Name, Min, Max, PlainMin,
				*Dummy->GetUnitName(), Dummy->GetMaxHealth(), TakenNow, TakenPlain);
			// a whole-number blow rounds: the ratio within one point of the plain blow
			bYes = TakenPlain >= 1.f && FMath::Abs(TakenNow - TakenPlain * FCString::Atof(*Value)) <= 1.f;
		}
	}
	else if (Key == TEXT("blessed"))
	{
		const UBSRuneSubsystem* Runes = UBSRuneSubsystem::Get(this);
		const APawn* Hero = Bag->GetOwner<APawn>();
		const float Left = Runes ? Runes->SecondsLeft(Hero, Id) : 0.f;
		Whole(Left > 0.f ? 1 : 0);
		Is += FString::Printf(TEXT(" (%.1f s left)"), Left);
	}
	else if (Key == TEXT("vendor"))
	{
		Whole(Items->IsVendor(Id) ? 1 : 0);
	}
	else if (Key == TEXT("hazing") || Key == TEXT("hazefull") || Key == TEXT("screen") || Key == TEXT("swaying"))
	{
		// hazing.other, swaying.other: another player's hero as this machine sees him (online: the drinker's sway is
		// seen by the others; the screen is only ever this machine's own).
		const UBSDraughtEffects* Draughts = UBSDraughtEffects::Get(this);
		const APawn* Hero = Bag->GetOwner<APawn>();
		if (Id == TEXT("other"))
		{
			const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
			const APawn* Own = Hero;
			Hero = nullptr;
			for (const APlayerState* Each : GameState ? GameState->PlayerArray : TArray<TObjectPtr<APlayerState>>())
			{
				if (Each && Each->GetPawn() && Each->GetPawn() != Own)
				{
					Hero = Each->GetPawn();
					break;
				}
			}
		}
		const float Haze = Draughts ? Draughts->HazeOf(Hero) : 0.f;
		const FVector2D Lean = Draughts ? Draughts->GetSwayOf(Hero) : FVector2D::ZeroVector;
		const float Screen = Draughts ? Draughts->GetScreenStrength() : 0.f;
		// hazefull: the haze fully in (0.9 or more), as it stays when a second swig refreshes it (no second ease in).
		const bool bOn = Key == TEXT("hazing") ? Haze > 0.02f : Key == TEXT("hazefull") ? Haze >= 0.9f : Key == TEXT("screen") ? Screen > 0.02f
			: !Lean.IsNearlyZero(0.001f);
		Whole(bOn ? 1 : 0);
		Is += Hero ? FString::Printf(TEXT(" (%s: haze %.2f, screen %.2f, lean %.2f / %.2f deg)"), *Hero->GetName(), Haze, Screen, Lean.X, Lean.Y) : FString(TEXT(" (no other player's hero here)"));
		bYes = bYes && Hero;
	}
	else
	{
		bKnownKey = false;
	}
	if (!bKnownKey)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagExpect %s: no such thing to ask"), *What);
	}
	else if (bYes)
	{
		// what it is, when that says more than the value asked for (the blow's numbers, a blessing's time)
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagExpect %s %s: yes%s"), *What, *Value, Is.IsEmpty() || Is == Value ? TEXT("") : *FString::Printf(TEXT(", it is %s"), *Is));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagExpect %s %s: NO, it is %s"), *What, *Value, *Is);
	}
}

void UBSItemCheats::BSVendor(FName NpcId)
{
	const UBSItemSubsystem* Items = GetItems();
	const UBSInventoryComponent* Bag = GetBag();
	if (!Items || !Bag)
	{
		return;
	}
	TArray<FBSVendorOffer> Offers;
	if (!Items->GetVendorStock(NpcId, Offers))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVendor %s: not a vendor"), *NpcId.ToString());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSVendor %s (%s): %d wares; the purse holds %d silver"), *NpcId.ToString(), *Items->NpcName(NpcId), Offers.Num(), Bag->GetMoney());
	for (const FBSVendorOffer& Offer : Offers)
	{
		const FBSItemSpec* Spec = Items->FindItem(Offer.ItemId);
		UE_LOG(LogBrokenSky, Display, TEXT("BSVendor   %s (%s): %d silver; he can buy %d now (the purse %s, the bag %s)"), *Offer.ItemId.ToString(), Spec ? *Spec->Name : TEXT("?"), Offer.PriceSilver,
			Offer.MaxBuy, Offer.bCanAfford ? TEXT("pays") : TEXT("is too thin"), Offer.bFits ? TEXT("has room") : TEXT("is full"));
	}
	FString Gives;
	for (const FBSBagSlot& Slot : Bag->ReadSlots())
	{
		if (!Slot.ItemId.IsNone())
		{
			const int32 Each = Items->GetSellPrice(Slot.ItemId);
			Gives += FString::Printf(TEXT("%s%s x%d: %s"), Gives.IsEmpty() ? TEXT("") : TEXT(", "), *Slot.ItemId.ToString(), Slot.Count,
				Each > 0 ? *FString::Printf(TEXT("%d each"), Each) : TEXT("not taken"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSVendor   for the bag he gives: %s"), Gives.IsEmpty() ? TEXT("nothing in it") : *Gives);
}

void UBSItemCheats::BSVendorBuy(FName NpcId, FName ItemId, int32 Count, FName Expect)
{
	if (UBSItemSubsystem* Items = GetItems())
	{
		Answer(FString::Printf(TEXT("BSVendorBuy %s %s %d"), *NpcId.ToString(), *ItemId.ToString(), Count), Items->Buy(NpcId, ItemId, Count), Expect);
	}
}

void UBSItemCheats::BSVendorSell(FName NpcId, FName ItemId, int32 Count, FName Expect)
{
	UBSItemSubsystem* Items = GetItems();
	const UBSInventoryComponent* Bag = GetBag();
	if (Items && Bag)
	{
		Answer(FString::Printf(TEXT("BSVendorSell %s %s %d"), *NpcId.ToString(), *ItemId.ToString(), Count), Items->Sell(NpcId, Bag->FindSlotOf(ItemId), Count), Expect);
	}
}

void UBSItemCheats::BSTrainer(FName NpcId, FName Expect)
{
	const UBSItemSubsystem* Items = GetItems();
	if (!Items)
	{
		return;
	}
	TArray<FBSTrainerOffer> Offers;
	const EBSItemResult Result = Items->GetTrainerOffers(NpcId, Offers);
	Answer(FString::Printf(TEXT("BSTrainer %s (%s)"), *NpcId.ToString(), *Items->NpcName(NpcId)), Result, Expect);
	for (const FBSTrainerOffer& Offer : Offers)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTrainer   slot %d %s (%s), level %d, %d silver: %s"), Offer.Slot, *Offer.Name, *Offer.SkillId.ToString(), Offer.Level, Offer.CostSilver,
			Offer.State == EBSTrainState::Known ? TEXT("known") : Offer.State == EBSTrainState::CanLearn ? TEXT("can be learned now") : TEXT("his level is too low"));
	}
}

void UBSItemCheats::BSTrainerLearn(FName NpcId, FName SkillId, FName Expect)
{
	UBSItemSubsystem* Items = GetItems();
	if (!Items)
	{
		return;
	}
	if (SkillId == TEXT("all"))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSTrainerLearn %s all: %d skills taught"), *NpcId.ToString(), Items->LearnAll(NpcId));
		return;
	}
	Answer(FString::Printf(TEXT("BSTrainerLearn %s %s"), *NpcId.ToString(), *SkillId.ToString()), Items->Learn(NpcId, SkillId), Expect);
}

void UBSItemCheats::BSTrainerUndo(FName NpcId, FName Expect, FName Shown)
{
	// (Shown: the way a window would have shown as chosen when the player clicked; none: what he holds.)
	if (UBSItemSubsystem* Items = GetItems())
	{
		Answer(FString::Printf(TEXT("BSTrainerUndo %s"), *NpcId.ToString()), Items->UndoChoice(NpcId, Shown), Expect);
	}
}

void UBSItemCheats::BSBagSave()
{
	if (const UBSItemSubsystem* Items = GetItems())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagSave: %s"), *SectionText(*Items));
	}
}

void UBSItemCheats::BSBagSaveRoundTrip()
{
	UBSItemSubsystem* Items = GetItems();
	if (!Items || !GetBag())
	{
		return;
	}
	const FString Written = SectionText(*Items);
	Items->ResetSection();
	const FString Fresh = SectionText(*Items);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBagSaveRoundTrip: written %s"), *Written);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBagSaveRoundTrip: after the reset %s"), *Fresh);
	const TSharedPtr<FJsonObject> Parsed = ParseText(Written);
	if (!Parsed.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagSaveRoundTrip: what was written does not parse"));
		return;
	}
	Items->ReadSection(*Parsed);
	const FString Again = SectionText(*Items);
	if (Again == Written && Fresh != Written)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBagSaveRoundTrip: the same again after a reset and a reading (%d characters)"), Written.Len());
	}
	else if (Again == Written)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagSaveRoundTrip: the reset changed nothing, so nothing was proved (give the hero something first)"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagSaveRoundTrip: NOT the same after reading: %s"), *Again);
	}
}

void UBSItemCheats::BSBagSaveRubbish()
{
	UBSItemSubsystem* Items = GetItems();
	if (!Items || !GetBag())
	{
		return;
	}
	// An item the design has not, a slot that is not there, a count that is a word, a stack too large for its slot,
	// silver below nothing, an old weapon the design replaced (weapons-001: it becomes the Shardglass Bow, an archer's)
	// in a knight's hand, a slot name that is none, skills that are not his.
	const FString Rubbish = TEXT("{\"xp\":\"many\",\"health\":7,\"learned\":[\"sk_no_such\",12],\"silver\":-40,\"bag_slots\":3,")
		TEXT("\"bag\":[{\"slot\":0,\"item\":\"it_no_such_thing\",\"count\":2},{\"slot\":99,\"item\":\"it_boar_tusk\",\"count\":\"x\"},")
		TEXT("{\"slot\":1,\"item\":\"it_whetstone\",\"count\":45},17,{\"count\":3}],")
		TEXT("\"waiting\":\"none\",\"worn\":{\"main_hand\":\"it_kestrel_longbow\",\"back\":\"it_boar_tusk\",\"elbow\":\"it_roadwardens_cloak\",\"hands\":\"it_fieldhands_gloves\"}}");
	const TSharedPtr<FJsonObject> Parsed = ParseText(Rubbish);
	if (!Parsed.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBagSaveRubbish: the test's own text does not parse"));
		return;
	}
	Items->ReadSection(*Parsed);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBagSaveRubbish: read without a fall; it became %s"), *SectionText(*Items));
}
