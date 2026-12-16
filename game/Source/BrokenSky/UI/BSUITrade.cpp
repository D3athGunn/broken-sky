// Trade and training as the subsystem knows them: whose window is open, what opens and closes it, buying,
// selling and learning through the combat lane's item subsystem (agents/reports/INVENTORY.md), and the state
// report. The two windows themselves are in SBSHudTrade.cpp.
//
// How a person's quest talk and his trade live together: a talk with someone who has quest business for the hero
// opens the quest's window first, as before; that window carries a third button ("Browse goods", "Training") for a
// person who also sells or teaches, and an offer accepted or a quest handed in is followed by his trade by itself.
// A person with no quest business opens his trade at once.

#include "BSPrice.h"
#include "BSUISubsystem.h"
#include "BSText.h"
#include "BSCombatComponent.h"
#include "BSHeroCharacter.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSNpcTypes.h"
#include "BSQuestSubsystem.h"
#include "BSQuestTypes.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BrokenSky.h"
#include "SBSHud.h"

namespace
{
	const FName TradeWindowBag(TEXT("bag"));

	/** The window stays open this many talk ranges from the person; beyond it he has walked off. */
	const float ShopLeaveFactor = 1.5f;

	/** A sale asked for once is done by a second click within this long. */
	const double SellAskSeconds = 4.0;
}

FString UBSUISubsystem::EquipSlotShown(EBSEquipSlot Slot)
{
	// "Back" is the place of a cloak here and a button elsewhere: two words in another language.
	return Slot == EBSEquipSlot::Back ? BSLOCX("Back", "equipment slot") : FBSText::Tr(EquipSlotWords(Slot));
}

FString UBSUISubsystem::EquipSlotWords(EBSEquipSlot Slot)
{
	switch (Slot)
	{
	case EBSEquipSlot::MainHand: return BSLOC("Main hand");
	case EBSEquipSlot::OffHand: return BSLOC("Off hand");
	case EBSEquipSlot::Hands: return BSLOC("Hands");
	case EBSEquipSlot::Wrists: return BSLOC("Wrists");
	case EBSEquipSlot::Back: return TEXT("Back");   // shown through EquipSlotShown: the word is also a button's
	case EBSEquipSlot::Tabard: return BSLOC("Tabard");
	case EBSEquipSlot::Neck: return BSLOC("Neck");
	case EBSEquipSlot::Belt: return BSLOC("Belt");
	case EBSEquipSlot::Trinket: return BSLOC("Trinket");
	case EBSEquipSlot::Chest: return BSLOC("Chest");
	case EBSEquipSlot::Legs: return BSLOC("Legs");
	case EBSEquipSlot::Feet: return BSLOC("Feet");
	case EBSEquipSlot::Ring: return BSLOC("Ring");
	default: return FString();
	}
}

bool UBSUISubsystem::CanTradeWith(FName NpcId) const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || NpcId.IsNone())
	{
		return false;
	}
	if (Items->IsVendor(NpcId))
	{
		return true;
	}
	if (!Items->IsTrainer(NpcId))
	{
		return false;
	}
	TArray<FBSTrainerOffer> Offers;
	return Items->GetTrainerOffers(NpcId, Offers) == EBSItemResult::Done;
}

FString UBSUISubsystem::TradeWords(FName NpcId) const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	return Items && Items->IsVendor(NpcId) ? FString(BSLOC("Browse goods")) : FString(BSLOC("Training"));
}

bool UBSUISubsystem::OpenShop(FName NpcId)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || NpcId.IsNone() || !Root.IsValid() || Model.bTitle)
	{
		return false;
	}
	// A person who both sells and teaches would open his wares (the design has none such).
	const bool bVendor = Items->IsVendor(NpcId);
	bool bTrainer = false;
	if (!bVendor && Items->IsTrainer(NpcId))
	{
		TArray<FBSTrainerOffer> Offers;
		const EBSItemResult Answer = Items->GetTrainerOffers(NpcId, Offers);
		if (Answer != EBSItemResult::Done)
		{
			// Another class's trainer: the person says so in his own words when he greets; the red line says it every time.
			ShowError(UBSInventoryComponent::ResultText(Answer));
			return false;
		}
		bTrainer = true;
	}
	if (!bVendor && !bTrainer)
	{
		return false;
	}
	if (Model.ShopNpc == NpcId && Model.bVendorOpen == bVendor && Model.bTrainerOpen == bTrainer)
	{
		return true;
	}
	Model.ShopNpc = NpcId;
	++Model.ShopOpenings;
	Model.bVendorOpen = bVendor;
	Model.bTrainerOpen = bTrainer;
	Model.ShopChanged = Model.Now;
	Model.ShopSelected = NAME_None;
	Model.ShopCount = 1;
	SellAskedSlot = INDEX_NONE;
	// Selling is a right click in the bag: it comes up with a vendor's window, and goes down with it if it did.
	bShopOpenedBag = bVendor && !Model.bBagOpen;
	if (bShopOpenedBag)
	{
		SetWindowOpen(TradeWindowBag, true);
	}
	PlaySound(TEXT("window_open"));
	if (UBSUISettings::Get()->bDebugLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: %s window of %s (%s) opens"), bVendor ? TEXT("a vendor's") : TEXT("a trainer's"), *Items->NpcName(NpcId), *NpcId.ToString());
	}
	UpdateEscapeKey();
	return true;
}

void UBSUISubsystem::CloseShop(bool bByPlayer)
{
	if (Model.ShopNpc.IsNone())
	{
		return;
	}
	const FName NpcId = Model.ShopNpc;
	const bool bWasVendor = Model.bVendorOpen;
	Model.ShopNpc = NAME_None;
	Model.bVendorOpen = false;
	Model.bTrainerOpen = false;
	Model.ShopChanged = Model.Now;
	Model.ShopSelected = NAME_None;
	SellAskedSlot = INDEX_NONE;
	if (bShopOpenedBag && Model.bBagOpen)
	{
		SetWindowOpen(TradeWindowBag, false);
	}
	bShopOpenedBag = false;
	PlaySound(TEXT("window_close"));
	if (UBSUISettings::Get()->bDebugLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: %s window of %s closes (%s)"), bWasVendor ? TEXT("the vendor's") : TEXT("the trainer's"), *NpcId.ToString(),
			bByPlayer ? TEXT("by the player") : TEXT("he walked off, died or talks to another"));
	}
	if (bByPlayer)
	{
		// The window was the exchange: closed, the person is free again and may say goodbye.
		UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
		if (People && People->GetTalkNpcId() == NpcId)
		{
			People->EndTalk(true);
		}
	}
	UpdateEscapeKey();
}

void UBSUISubsystem::UpdateTrade()
{
	// A talk that began in the frame before with someone who sells or teaches: his trade opens now, unless a quest
	// counted the greeting (Know Your Neighbours greets Dawnglade's vendors and the hero's trainer). Then the
	// talk was quest business: the trade opens when he is asked again, or by the quest window's own button.
	if (!ShopWanted.IsNone() && GFrameCounter > ShopWantedFrame)
	{
		const FName Wanted = ShopWanted;
		ShopWanted = NAME_None;
		const UBSQuestSubsystem* Asked = UBSQuestSubsystem::Get(this);
		FBSQuestDialog Open;
		const bool bCounted = ObjectiveFrame + 1 >= ShopWantedFrame && ObjectiveFrame <= ShopWantedFrame + 1;
		if (bCounted)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: the talk with %s counted for a quest: no trade opens (he asks again for it)"), *Wanted.ToString());
		}
		else if (!(Asked && Asked->GetDialog(Open) && Open.Kind != EBSQuestDialogKind::None && Open.NpcId == Wanted))
		{
			OpenShop(Wanted);
		}
	}
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (People && BoundPeople.Get() != People)
	{
		People->OnTalkStarted.AddDynamic(this, &UBSUISubsystem::HandleTalkStarted);
		BoundPeople = People;
	}
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (Items && BoundItems.Get() != Items)
	{
		Items->OnTraded.AddDynamic(this, &UBSUISubsystem::HandleTraded);
		Items->OnChoiceUndone.AddDynamic(this, &UBSUISubsystem::HandleChoiceUndone);
		BoundItems = Items;
	}
	UBSCombatComponent* Player = BoundPlayerCombat.Get();
	if (Player != BoundLearner.Get())
	{
		if (UBSCombatComponent* Old = BoundLearner.Get())
		{
			Old->OnSkillLearned.RemoveDynamic(this, &UBSUISubsystem::HandleSkillLearned);
		}
		BoundLearner = Player;
		if (Player)
		{
			Player->OnSkillLearned.AddDynamic(this, &UBSUISubsystem::HandleSkillLearned);
			LastTeachable = Player->GetTeachableCount();
		}
	}
	// A level gained in play opened a skill that waits for the trainer: said once, when the count rises.
	if (Player)
	{
		const int32 Teachable = Player->GetTeachableCount();
		if (Teachable > LastTeachable && !Model.bTitle)
		{
			// Who teaches what, concretely: the trainer of his class and
			// the first skill he can learn from him now.
			FString Trainer;
			FString Skill;
			for (int32 Index = 0; People && Items && Index < People->GetData().Npcs.Num(); ++Index)
			{
				const FBSNpcSpec& Spec = People->GetData().Npcs[Index];
				TArray<FBSTrainerOffer> Offers;
				if (!Spec.Teaches.IsNone() && Items->GetTrainerOffers(Spec.Id, Offers) == EBSItemResult::Done)
				{
					if (const FBSTrainerOffer* Ready = Offers.FindByPredicate([](const FBSTrainerOffer& Offer) { return Offer.State == EBSTrainState::CanLearn; }))
					{
						Trainer = Spec.Name;
						Skill = Ready->Name;
					}
					break;
				}
			}
			if (!Trainer.IsEmpty() && !Skill.IsEmpty())
			{
				AddChatLine(BSFMT("Your trainer {Trainer} can teach you {Skill} now.", FBSArg::Plain(TEXT("Trainer"), Trainer), { TEXT("Skill"), Skill }), TEXT("chat.system"), false);
				QueueToast(BSLOC("A new skill waits"), BSFMT("{Skill}: see {Trainer}", { TEXT("Skill"), Skill }, FBSArg::Plain(TEXT("Trainer"), Trainer)), TEXT("icon_ui_trainer"), 4.f);
			}
			else
			{
				AddChatLine(BSLOC("Your trainer has something new to teach you."), TEXT("chat.system"), false);
				QueueToast(BSLOC("A new skill waits"), BSLOC("Visit your class trainer"), TEXT("icon_ui_trainer"), 4.f);
			}
		}
		LastTeachable = Teachable;
	}
	if (Model.ShopNpc.IsNone())
	{
		return;
	}
	// He walked off, died, or the title went up: the window goes (the inventory does not ask where he stands).
	bool bGone = Model.bTitle || (Player && Player->IsDead());
	FVector Where;
	if (!bGone && People && People->GetNpcLocation(Model.ShopNpc, Where))
	{
		bGone = FVector::DistSquared2D(Where, Model.HeroLocation) > FMath::Square(UBSNpcSettings::Get()->TalkRange * ShopLeaveFactor);
	}
	if (bGone)
	{
		CloseShop(false);
	}
}

void UBSUISubsystem::HandleTalkStarted(FName NpcId, ABSNpcCharacter* Npc)
{
	// A new talk forgets a trade that an earlier talk asked for and that has not opened yet (the judge's read of
	// 2 Dec 2026: a shop wanted from one trader must never open after business with another).
	ShopWanted = NAME_None;
	if (!Model.ShopNpc.IsNone() && Model.ShopNpc != NpcId)
	{
		CloseShop(false);
	}
	// The quests have opened their window for this person already (the opening line is asked before this event):
	// the quest comes first, and its window offers the trade.
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	FBSQuestDialog Dialog;
	if (Quests && Quests->GetDialog(Dialog) && Dialog.Kind != EBSQuestDialogKind::None && Dialog.NpcId == NpcId)
	{
		// A reminder of a quest that is not finished is nothing to accept and nothing to hand in. Somebody who also
		// sells or teaches is then asked for his trade: he says his reminder aloud, the reminder's window
		// does not come, and his wares open. With a quest to give or to take, the quest's window comes first and
		// offers the trade with its own button.
		if (Dialog.Kind == EBSQuestDialogKind::Progress && CanTradeWith(NpcId))
		{
			Quests->CloseDialog();
			ShopWanted = NpcId;
			ShopWantedFrame = GFrameCounter;
		}
		return;
	}
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (Items && (Items->IsVendor(NpcId) || Items->IsTrainer(NpcId)))
	{
		// Not in this call: the quests hear the same talk begin, in an order nobody promises, and may count this
		// very greeting for an objective. A talk that is quest business opens no trade (UpdateTrade decides).
		ShopWanted = NpcId;
		ShopWantedFrame = GFrameCounter;
	}
}

void UBSUISubsystem::SelectWare(FName ItemId)
{
	if (Model.ShopSelected != ItemId)
	{
		Model.ShopSelected = ItemId;
		Model.ShopCount = 1;
	}
}

void UBSUISubsystem::SetWareCount(int32 Count)
{
	Model.ShopCount = FMath::Max(Count, 1);
}

void UBSUISubsystem::BuyFromVendor(FName ItemId, int32 Count)
{
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || !Model.bVendorOpen || ItemId.IsNone() || Count <= 0)
	{
		return;
	}
	const EBSItemResult Result = Items->Buy(Model.ShopNpc, ItemId, Count);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
		PlaySound(TEXT("error"));
	}
}

void UBSUISubsystem::SellBagSlot(int32 Slot, int32 Count, FName Expected)
{
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || !Model.bVendorOpen || !Bag.GetSlots().IsValidIndex(Slot) || Bag.GetSlots()[Slot].ItemId.IsNone())
	{
		return;
	}
	// The live bag, not the interface's copy of the last frame: if the slot holds something else now (a loot, a move
	// since the copy), the hand did not press that, and nothing is sold.
	const UBSInventoryComponent* Live = Items->GetPlayerInventory();
	const FName Pressed = Expected.IsNone() ? Bag.GetSlots()[Slot].ItemId : Expected;
	if (!Live || !Live->ReadSlots().IsValidIndex(Slot) || Live->ReadSlots()[Slot].ItemId != Pressed)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: bag slot %d no longer holds %s: nothing is sold"), Slot, *Pressed.ToString());
		return;
	}
	// (Online the sale is asked of the server, which checks it as a cheater's: UBSItemSubsystem::Sell. Stage 3, part 3.)
	const FName ItemId = Bag.GetSlots()[Slot].ItemId;
	const FBSItemSpec* Spec = Items->FindItem(ItemId);
	if (Items->GetSellPrice(ItemId) <= 0)
	{
		ShowError(UBSInventoryComponent::ResultText(EBSItemResult::NotSellable));
		return;
	}
	// Nothing sold can be bought back: a thing that does not stack (a weapon, a cloak, a charm) is asked for twice.
	const bool bAsked = SellAskedSlot == Slot && SellAskedItem == ItemId && Model.Now - SellAskedAt < SellAskSeconds;
	if (Spec && Spec->MaxStack <= 1 && !bAsked)
	{
		SellAskedSlot = Slot;
		SellAskedItem = ItemId;
		SellAskedAt = Model.Now;
		PlaySound(TEXT("click"));
		return;
	}
	SellAskedSlot = INDEX_NONE;
	// The item subsystem clamps the count to the stack: no sale is ever more than the slot holds.
	const EBSItemResult Result = Items->Sell(Model.ShopNpc, Slot, Count);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
	}
}

FString UBSUISubsystem::GetShopNote() const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (Items && SellAskedSlot != INDEX_NONE && Model.Now - SellAskedAt < SellAskSeconds && Bag.GetSlots().IsValidIndex(SellAskedSlot) && Bag.GetSlots()[SellAskedSlot].ItemId == SellAskedItem)
	{
		return BSFMT("Click again to sell {Item} for {Price}.", { TEXT("Item"), ItemName(SellAskedItem) }, FBSPrice::Amount(Items->GetSellPrice(SellAskedItem)));
	}
	return FString();
}

void UBSUISubsystem::HandleTraded(FName NpcId, FName ItemId, int32 Count, int32 Silver, bool bBought)
{
	const FString Name = ItemName(ItemId);
	FString Line;
	if (Count > 1)
	{
		Line = bBought ? BSFMT("You buy {Item} x{Count} for {Price}.", { TEXT("Item"), Name }, { TEXT("Count"), Count }, FBSPrice::Amount(Silver))
			: BSFMT("You sell {Item} x{Count} for {Price}.", { TEXT("Item"), Name }, { TEXT("Count"), Count }, FBSPrice::Amount(Silver));
	}
	else
	{
		Line = bBought ? BSFMT("You buy {Item} for {Price}.", { TEXT("Item"), Name }, FBSPrice::Amount(Silver))
			: BSFMT("You sell {Item} for {Price}.", { TEXT("Item"), Name }, FBSPrice::Amount(Silver));
	}
	AddChatLine(Line, TEXT("chat.loot"), false);
	PlaySound(TEXT("coins"));
	// The people have lines for a purchase made near them; not after every biscuit.
	if (bBought && Model.Now - LastPurchaseReact > 20.0)
	{
		LastPurchaseReact = Model.Now;
		if (UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this))
		{
			People->React(TEXT("purchase"));
		}
	}
}

void UBSUISubsystem::LearnFromTrainer(FName SkillId)
{
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || !Model.bTrainerOpen)
	{
		return;
	}
	bool bLearned = false;
	if (SkillId.IsNone())
	{
		bLearned = Items->LearnAll(Model.ShopNpc) > 0;
		if (!bLearned)
		{
			// What is next instead, where there is something ("Next: Stand Fast at level 4.").
			FBSUIService Service;
			ShowError(MakeService(Model.ShopNpc, Service) && !Service.ForYou.IsEmpty() ? Service.ForYou : FString(BSLOC("There is nothing new to learn")));
		}
	}
	else
	{
		const EBSItemResult Result = Items->Learn(Model.ShopNpc, SkillId);
		bLearned = Result == EBSItemResult::Done;
		if (!bLearned)
		{
			ShowError(UBSInventoryComponent::ResultText(Result));
		}
	}
	if (bLearned)
	{
		// The trainer's own words for it, once for the lot.
		if (UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this))
		{
			People->SayLine(Model.ShopNpc, EBSNpcLineKind::TrainerTeach);
		}
	}
}

void UBSUISubsystem::UndoTrainerChoice(FName ShownBranch)
{
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!Items || !Model.bTrainerOpen)
	{
		return;
	}
	// (What it did is said when it is done, HandleChoiceUndone: online that is when the server has done it.)
	// (ShownBranch: the way the button he clicked stood for; a choice made since that picture is not undone by it.)
	const EBSItemResult Result = Items->UndoChoice(Model.ShopNpc, ShownBranch);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
	}
}

void UBSUISubsystem::HandleChoiceUndone(FName NpcId, int32 Silver)
{
	AddChatLine(BSLOC("Your choice is undone: you may choose again."), TEXT("chat.system"), false);
}

void UBSUISubsystem::HandleSkillLearned(UBSCombatComponent* Unit, FName SkillId, int32 Slot)
{
	if (!Unit || Unit != BoundPlayerCombat.Get() || Model.bTitle)
	{
		return;
	}
	const FString Name = SkillNameOf(Unit, SkillId);
	const UBSUISettings* Config = UBSUISettings::Get();
	const FName* Icon = Config->SkillIcons.Find(SkillId);
	AddChatLine(BSFMT("You have learned {Skill}.", { TEXT("Skill"), Name.IsEmpty() ? SkillId.ToString() : Name }), TEXT("chat.system"), false);
	QueueToast(BSLOC("You have learned"), Name.IsEmpty() ? SkillId.ToString() : Name, Icon ? *Icon : Config->DefaultSkillIcon, 3.f);
	PlaySound(TEXT("skill_learned"));
}

void UBSUISubsystem::EquipBagSlot(int32 Slot)
{
	UBSInventoryComponent* Inventory = Bag.GetSource();
	if (!Inventory)
	{
		return;
	}
	const EBSItemResult Result = Inventory->EquipFromSlot(Slot);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
	}
}

void UBSUISubsystem::UnequipWorn(EBSEquipSlot Slot)
{
	UBSInventoryComponent* Inventory = Bag.GetSource();
	if (!Inventory || Inventory->GetWorn(Slot).IsNone())
	{
		return;
	}
	const EBSItemResult Result = Inventory->Unequip(Slot, -1);
	if (Result != EBSItemResult::Done)
	{
		ShowError(UBSInventoryComponent::ResultText(Result));
	}
}

FName UBSUISubsystem::WindowAtAbsolute(const FVector2f& Absolute) const
{
	if (!Root.IsValid())
	{
		return NAME_None;
	}
	static const TSet<FName> Windows = { TEXT("bag"), TEXT("bag32"), TEXT("character"), TEXT("character2") };
	const FVector2f Point = Root->AbsoluteToPicture(Absolute);
	TArray<SBSHudRoot::FPartRect> Rects;
	Root->GetPartRects(Rects);
	for (const SBSHudRoot::FPartRect& Rect : Rects)
	{
		if (Rect.bVisible && Windows.Contains(Rect.Part) && Point.X >= Rect.Widget.Min.X && Point.X < Rect.Widget.Max.X && Point.Y >= Rect.Widget.Min.Y && Point.Y < Rect.Widget.Max.Y)
		{
			return Rect.Part;
		}
	}
	return NAME_None;
}

void UBSUISubsystem::LogTradeState() const
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	const UBSInventoryComponent* Inventory = Bag.GetSource();
	if (Inventory)
	{
		TArray<FBSWornPiece> Worn;
		Inventory->GetWornPieces(Worn);
		FString Words;
		for (const FBSWornPiece& Piece : Worn)
		{
			if (!Piece.ItemId.IsNone())
			{
				Words += FString::Printf(TEXT("%s%s: %s"), Words.IsEmpty() ? TEXT("") : TEXT(", "), *EquipSlotWords(Piece.Slot), *ItemName(Piece.ItemId));
			}
		}
		const UBSCombatComponent* Player = BoundPlayerCombat.Get();
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: worn: %s; blows and heals at %d%%; %d things wait for room in the bag; %d skills wait for a trainer"), Words.IsEmpty() ? TEXT("nothing") : *Words,
			FMath::RoundToInt32(Inventory->GetWeaponPower() * 100.f), Inventory->GetWaitingCount(), Player ? Player->GetTeachableCount() : 0);
	}
	if (!Items || Model.ShopNpc.IsNone())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: trade: no vendor's or trainer's window is open"));
		return;
	}
	if (Model.bVendorOpen)
	{
		TArray<FBSVendorOffer> Offers;
		Items->GetVendorStock(Model.ShopNpc, Offers);
		FString Wares;
		for (const FBSVendorOffer& Offer : Offers)
		{
			Wares += FString::Printf(TEXT("%s%s %d silver (%s)"), Wares.IsEmpty() ? TEXT("") : TEXT(", "), *ItemName(Offer.ItemId), Offer.PriceSilver,
				!Offer.bCanAfford ? TEXT("cannot afford") : !Offer.bFits ? TEXT("no room") : *FString::Printf(TEXT("up to %d"), Offer.MaxBuy));
		}
		const FString Note = GetShopNote();
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: trade: the vendor's window of %s (%s), %d wares: %s; chosen %s x%d; purse %d silver; the foot says '%s'"), *Items->NpcName(Model.ShopNpc), *Model.ShopNpc.ToString(),
			Offers.Num(), Wares.IsEmpty() ? TEXT("none") : *Wares, Model.ShopSelected.IsNone() ? TEXT("nothing") : *ItemName(Model.ShopSelected), Model.ShopCount, Bag.GetMoney(), *Note);
		return;
	}
	TArray<FBSTrainerOffer> Offers;
	Items->GetTrainerOffers(Model.ShopNpc, Offers);
	FString Skills;
	for (const FBSTrainerOffer& Offer : Offers)
	{
		Skills += FString::Printf(TEXT("%s%s (%s)"), Skills.IsEmpty() ? TEXT("") : TEXT(", "), *Offer.Name,
			Offer.State == EBSTrainState::Known ? TEXT("known") : Offer.State == EBSTrainState::CanLearn ? *FString::Printf(TEXT("can learn, %s"), Offer.CostSilver > 0 ? *FString::Printf(TEXT("%d silver"), Offer.CostSilver) : TEXT("free"))
			: *FString::Printf(TEXT("at level %d"), Offer.Level));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: trade: the trainer's window of %s (%s), %d skills: %s"), *Items->NpcName(Model.ShopNpc), *Model.ShopNpc.ToString(), Offers.Num(), Skills.IsEmpty() ? TEXT("none") : *Skills);
}
