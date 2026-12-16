// The bag, trade and lessons online (stage 3, part 2; task online-003): the client's route for the player's asks and
// the server's handlers. What the server sends back is UBSNetBagComponent's.

#include "BSNetBag.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNet.h"
#include "BSNetBagComponent.h"
#include "BSNetRequests.h"
#include "BSNetSettings.h"
#include "BSNetTools.h"
#include "BSNpcSubsystem.h"
#include "BrokenSky.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

// (Named after the file, never unnamed: a unity build joins this file to others, and an unnamed namespace's names are
// then every later file's too. Its KindUse met the quest file's own on 9 Dec 2026, when a merge moved the groups;
// game/AGENTS.md, gotcha 233.)
namespace BSNetBagLocal
{
	const FName KindMove(TEXT("bag.move"));
	const FName KindUse(TEXT("bag.use"));
	const FName KindEquip(TEXT("bag.equip"));
	const FName KindUnequip(TEXT("bag.unequip"));
	const FName KindDrop(TEXT("bag.drop"));
	const FName KindBuy(TEXT("trade.buy"));
	const FName KindSell(TEXT("trade.sell"));
	const FName KindLearn(TEXT("trainer.learn"));
	const FName KindUndo(TEXT("trainer.undo"));
	const FName KindBar(TEXT("bar.set"));
	/** (Ends with "test": the cheater's client, which sends every kind there is, leaves such words out.) */
	const FName KindTestStop(TEXT("trade.stop_test"));

	void Count(FName Kind, const TCHAR* What)
	{
		FBSNetRequests::Count(*FString::Printf(TEXT("%s_%s"), *Kind.ToString(), What));
	}

	/** What every request needs: his bag on the server, and a number above the last dealt with (which it becomes). */
	bool Take(FName Kind, APawn* Hero, const FBSNetArgs& Args, UBSNetBagComponent*& OutPart, UBSInventoryComponent*& OutBag, int32& OutNumber)
	{
		OutPart = UBSNetBagComponent::Of(Hero);
		OutBag = UBSItemSubsystem::GetInventoryOf(Hero);
		OutNumber = Args.Int(0);
		if (!OutPart || !OutBag)
		{
			// (His client asks only once his bag's state has come from here, so this is no honest player's request.)
			FBSNetRequests::Count(TEXT("bag.no_bag"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: %s from %s, who has no bag here: not taken"), *Kind.ToString(), *GetNameSafe(Hero));
			return false;
		}
		// Whose numbers these are is settled before the number is read: a new player's first request is not judged by
		// the numbers of the one before him, whatever came first this frame, the request or the hero's tick.
		OutPart->NoteController();
		if (OutNumber <= 0)
		{
			FBSNetRequests::Count(TEXT("bag.unnumbered"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: %s with no number from %s: not taken"), *Kind.ToString(), *GetNameSafe(Hero));
			return false;
		}
		if (OutNumber <= OutPart->GetDone())
		{
			FBSNetRequests::Count(TEXT("bag.number_old"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: %s numbered %d from %s, who is past %d: not taken"), *Kind.ToString(), OutNumber, *GetNameSafe(Hero), OutPart->GetDone());
			return false;
		}
		// No leap that would leave his next honest numbers behind (a client never asks more than AskAhead above the
		// last number dealt with that it has been shown).
		if (static_cast<int64>(OutNumber) > static_cast<int64>(OutPart->GetDone()) + UBSNetBagComponent::AskAhead)
		{
			FBSNetRequests::Count(TEXT("bag.number_far"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: %s numbered %d from %s, more than %d past %d: not taken"), *Kind.ToString(), OutNumber, *GetNameSafe(Hero), UBSNetBagComponent::AskAhead, OutPart->GetDone());
			return false;
		}
		OutPart->NoteDone(OutNumber);
		return true;
	}

	/** The end of every request: counted, and a refusal told to his window. */
	void Answer(FName Kind, UBSNetBagComponent& Part, int32 Number, EBSItemResult Result, const APawn* Hero)
	{
		if (Result == EBSItemResult::Done)
		{
			Count(Kind, TEXT("done"));
			return;
		}
		Count(Kind, TEXT("refused"));
		FBSNetBag::CountRefusal(Kind, Result);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetBag: %s's %s (request %d) is refused: %s"), *GetNameSafe(Hero), *Kind.ToString(), Number, *FBSNetBag::ResultWord(Result));
		Part.Refuse(Kind, Number, Result);
	}

	/** A slot of his bag, or -1 for "none" where allowed; anything else is out of range. */
	bool IsSlot(const UBSInventoryComponent& Bag, int32 Slot, bool bNoneAllowed = false)
	{
		return Bag.ReadSlots().IsValidIndex(Slot) || (bNoneAllowed && Slot == INDEX_NONE);
	}

	/** What a slot of his bag (a valid one) holds: none when it is empty. */
	FName HeldIn(const UBSInventoryComponent& Bag, int32 Slot)
	{
		const FBSBagSlot& Each = Bag.ReadSlots()[Slot];
		return Each.Count > 0 ? Each.ItemId : NAME_None;
	}
}

FString FBSNetBag::ResultWord(EBSItemResult Result)
{
	const UEnum* Enum = StaticEnum<EBSItemResult>();
	return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Result)) : FString::FromInt(static_cast<int32>(Result));
}

void FBSNetBag::CountRefusal(FName Kind, EBSItemResult Result)
{
	FBSNetRequests::Count(*FString::Printf(TEXT("bag.refused_%s"), *ResultWord(Result)));
}

EBSItemResult FBSNetBag::CheckPerson(const APawn* Hero, FName NpcId, EBSItemResult NotThere)
{
	const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
	if (!Hero || !Unit)
	{
		return NotThere;
	}
	if (Unit->IsDead())
	{
		return EBSItemResult::Dead;
	}
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(Hero);
	double Distance = 0.0;
	if (!People || !People->GetFlatDistanceTo(NpcId, Hero->GetActorLocation(), Distance))
	{
		return NotThere;
	}
	return Distance <= UBSNetSettings::Get()->PersonReach ? EBSItemResult::Done : EBSItemResult::TooFar;
}

void FBSNetBag::RegisterOnce()
{
	using namespace BSNetBagLocal;   // (in the function only: a unity build joins this file to others)
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;

	{
		TArray<FString> Names = { TEXT("bag.no_bag"), TEXT("bag.unnumbered"), TEXT("bag.number_old"), TEXT("bag.number_far"), TEXT("bag.not_asked"), TEXT("bag.over_limit"), TEXT("bag.undone_waits"), TEXT("bag.undone_waits_behind"), TEXT("bag.undone_wait_given_up"), TEXT("bag.undone_wait_overtaken"), TEXT("bag.undone_wait_other_player"), TEXT("bag.undone_waited"), TEXT("heard.trainer.undone_overtaken"), TEXT("heard.unit.learned"), TEXT("heard.trainer.undone"), TEXT("heard.trainer.undone_dropped"), TEXT("heard.trainer.undone_clear"), TEXT("heard.trainer.undone_unclear"), TEXT("heard.trainer.undone_unproven"), TEXT("heard.trainer.undone_untreed") };
		for (const FName& Kind : { KindMove, KindUse, KindEquip, KindUnequip, KindDrop, KindBuy, KindSell, KindLearn, KindUndo })
		{
			Names.Add(Kind.ToString() + TEXT("_done"));
			Names.Add(Kind.ToString() + TEXT("_refused"));
		}
		if (const UEnum* Enum = StaticEnum<EBSItemResult>())
		{
			for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
			{
				Names.Add(TEXT("bag.refused_") + Enum->GetNameStringByIndex(Index));
			}
		}
		Names.Append({ TEXT("bar.set_done"), TEXT("bar.set_unknown"), TEXT("bar.set_refused"), TEXT("bag.test_word") });
		for (const FString& Name : Names)
		{
			FBSNetRequests::Countable.Add(Name);
		}
	}

	// ---------------------------------------------------------------- his client: what his bag asks goes to the server

	UBSInventoryComponent::AsksServerFor = [](const UBSInventoryComponent& Bag)
	{
		// His own hero's bag, once its first state from the server is shown in it: before that his window shows nothing
		// the server has, and nothing is asked. His unit's own state must be shown too (what he had been taught): a
		// lesson asked before it could come with that first state and not be announced.
		const APawn* Hero = Cast<APawn>(Bag.GetOwner());
		const UBSNetBagComponent* Part = UBSNetBagComponent::Of(Hero);
		return Hero && Part && FBSNet::IsOwnHeroOnClient(Hero) && Part->HasShownState() && Part->HasShownUnitState();
	};
	UBSInventoryComponent::AskServer = [](UBSInventoryComponent& Bag, const UBSInventoryComponent::FAsk& Ask)
	{
		UBSNetBagComponent* Part = UBSNetBagComponent::Of(Bag.GetOwner());
		const UWorld* World = Bag.GetWorld();
		if (!World || !FBSNetRequests::CanSend(World))
		{
			// Nothing can go now (his controller's part is not here): no number is used, and the window hears Busy.
			FBSNetRequests::Count(TEXT("bag.not_asked"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: a request cannot go to the server now (no controller of this player here): not sent"));
			return false;
		}
		if (Part && Ask.Ask == UBSInventoryComponent::EAsk::Use && Part->WaitsForUse(Ask.A, Ask.Holds))
		{
			return false;   // a second press before the answer to the first: one thing is used, not two (the window hears Busy)
		}
		const int32 Number = Part ? Part->NextAsk() : 0;
		if (Number <= 0)
		{
			// AskAhead of his requests wait for the server's answer: this one is not sent (the window hears Busy).
			FBSNetRequests::Count(TEXT("bag.not_asked"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetBag: %d requests wait for the server's answer: this one is not sent"), UBSNetBagComponent::AskAhead);
			return false;
		}
		FBSNetArgs Args;
		Args.AddInt(Number);
		FName Kind;
		switch (Ask.Ask)
		{
		case UBSInventoryComponent::EAsk::Move:    Kind = KindMove;    Args.AddInt(Ask.A).AddInt(Ask.B).AddName(Ask.Holds).AddName(Ask.HoldsB); break;
		case UBSInventoryComponent::EAsk::Use:     Kind = KindUse;     Args.AddInt(Ask.A).AddName(Ask.Holds); break;
		case UBSInventoryComponent::EAsk::Equip:   Kind = KindEquip;   Args.AddInt(Ask.A).AddName(Ask.Holds); break;
		case UBSInventoryComponent::EAsk::Unequip: Kind = KindUnequip; Args.AddInt(Ask.A).AddInt(Ask.B).AddName(Ask.Holds); break;
		case UBSInventoryComponent::EAsk::Drop:    Kind = KindDrop;    Args.AddInt(Ask.A).AddInt(Ask.B).AddName(Ask.Holds); break;
		case UBSInventoryComponent::EAsk::Buy:     Kind = KindBuy;     Args.AddInt(Ask.A).AddName(Ask.Npc).AddName(Ask.Thing); break;
		case UBSInventoryComponent::EAsk::Sell:    Kind = KindSell;    Args.AddInt(Ask.A).AddInt(Ask.B).AddName(Ask.Npc).AddName(Ask.Holds); break;
		case UBSInventoryComponent::EAsk::Learn:   Kind = KindLearn;   Args.AddName(Ask.Npc).AddName(Ask.Thing); break;
		case UBSInventoryComponent::EAsk::Undo:    Kind = KindUndo;    Args.AddName(Ask.Npc).AddName(Ask.Thing); break;
		}
		// (Send's own word is the answer: nothing is taken as asked that was not sent. The judge's seventeenth read.)
		const bool bSent = FBSNetRequests::Send(World, Kind, Args);
		if (bSent && Ask.Ask == UBSInventoryComponent::EAsk::Undo && Part)
		{
			Part->NoteUndoAsked(Number);
		}
		if (bSent && Ask.Ask == UBSInventoryComponent::EAsk::Use && Part)
		{
			Part->NoteUseAsked(Number, Ask.A, Ask.Holds);
		}
		return bSent;
	};

	// ---------------------------------------------------------------- the server

	// A request the limit dropped is dealt with all the same, as a skill's is: its number is taken, so his window stops
	// waiting for it. Without this a flood the limit dropped left his count more than AskAhead above the server's, and
	// nothing could be asked again (NextAsk). Nothing else is done, and nothing is written or sent for each one (the
	// limit writes its own line now and then): a flood must cost the server next to nothing.
	for (const FName& Kind : { KindMove, KindUse, KindEquip, KindUnequip, KindDrop, KindBuy, KindSell, KindLearn, KindUndo })
	{
		FBSNetRequests::HandleOverLimit(Kind, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
		{
			UBSNetBagComponent* Part = UBSNetBagComponent::Of(Hero);
			if (!Part)
			{
				return;
			}
			Part->NoteController();
			const int64 Number = Args.Int(0);
			if (Number > Part->GetDone() && Number <= static_cast<int64>(Part->GetDone()) + UBSNetBagComponent::AskAhead)
			{
				FBSNetRequests::Count(TEXT("bag.over_limit"));
				Part->NoteDone(static_cast<int32>(Number));
			}
		});
	}

	// How he arranged his action bar, for his record on a realm server (piece W). It is his own interface's: the server holds
	// it and reads nothing from it, so a place that names no skill of his and nothing he could use is left empty, no more.
	// (His last word always arrives: the limit keeps it.)
	FBSNetRequests::KeepOverLimit(KindBar, [](const FBSNetArgs&) { return KindBar; });
	FBSNetRequests::Handle(KindBar, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part = UBSNetBagComponent::Of(Hero);
		const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
		const UBSItemSubsystem* Items = UBSItemSubsystem::Get(Hero);
		FBSNetBar Bar;
		Bar.bCustom = Args.Int(0) == 1;
		TArray<FBSSkillView> Skills;
		if (Bar.bCustom && Part && Unit && Items)
		{
			Unit->GetSkillViews(Skills);
			for (int32 Index = 0; Index < FBSNetBar::PlaceCount; ++Index)
			{
				const FName Id = Args.Name(Index);
				const bool bItem = (Args.Int(1) & (1 << Index)) != 0;
				const FBSItemSpec* Spec = bItem ? Items->FindItem(Id) : nullptr;
				const bool bKnown = bItem ? Spec && Spec->bUsable && Spec->EquipSlot == EBSEquipSlot::None
					: Skills.ContainsByPredicate([Id](const FBSSkillView& Each) { return Each.Spec.Id == Id; });
				if (!Id.IsNone() && !bKnown)
				{
					Count(KindBar, TEXT("unknown"));
				}
				Bar.Put(Index, bKnown ? Id : NAME_None, bItem);
			}
		}
		if (!Part || !Unit || !Items || !Part->SetBar(Bar))
		{
			// (His client sends none before the server has sent him his record's: no honest player's.)
			Count(KindBar, TEXT("refused"));
			FBSNetRequests::Refuse(Hero, KindBar, TEXT("no record of his is read here"));
			return;
		}
		Count(KindBar, TEXT("done"));
		FBSNetRequests::NoteDone();
	});

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD // piece L: no test words in a public build
	// A test's word: the server's program ends in the middle of the purchase so many purchases from now (BSItemSubsystem.h).
	static FAutoConsoleCommandWithWorldAndArgs StopCommand(TEXT("BSNetStopInPurchase"), TEXT("A test: the server ends in the middle of his purchase so many purchases from now."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (World && FBSNetTools::TestsAllowed())
			{
				FBSNetRequests::Send(World, KindTestStop, FBSNetArgs().AddInt(Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 1));
			}
		}));
	FBSNetRequests::Handle(KindTestStop, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		if (!FBSNetTools::TestsAllowed())
		{
			FBSNetRequests::Count(TEXT("bag.test_word"));
			FBSNetRequests::Refuse(Hero, KindTestStop, TEXT("a test's word, and this server was not started for tests: not heard"));
			return;
		}
		UBSItemSubsystem::TestStopInPurchase = FMath::Clamp(Args.Int(0), 0, 1000);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetBag: this server ends in the middle of the purchase %d from now (a test asked for it)"), UBSItemSubsystem::TestStopInPurchase);
	});
#endif

	FBSNetRequests::Handle(KindMove, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindMove, Hero, Args, Part, Bag, Number)) { return; }
		const int32 From = Args.Int(1, INDEX_NONE);
		const int32 To = Args.Int(2, INDEX_NONE);
		EBSItemResult Result = EBSItemResult::Empty;
		if (IsSlot(*Bag, From) && IsSlot(*Bag, To))
		{
			// Both slots must hold what his window showed in them (names 0 and 1).
			Result = HeldIn(*Bag, From) != Args.Name(0) || HeldIn(*Bag, To) != Args.Name(1) ? EBSItemResult::Changed
				: Bag->MoveSlot(From, To) ? EBSItemResult::Done : EBSItemResult::Empty;
		}
		Answer(KindMove, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindUse, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindUse, Hero, Args, Part, Bag, Number)) { return; }
		const int32 Slot = Args.Int(1, INDEX_NONE);
		const EBSItemResult Result = !IsSlot(*Bag, Slot) ? EBSItemResult::Empty : HeldIn(*Bag, Slot) != Args.Name(0) ? EBSItemResult::Changed : Bag->UseSlot(Slot);
		Answer(KindUse, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindEquip, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindEquip, Hero, Args, Part, Bag, Number)) { return; }
		const int32 Slot = Args.Int(1, INDEX_NONE);
		const EBSItemResult Result = !IsSlot(*Bag, Slot) ? EBSItemResult::Empty : HeldIn(*Bag, Slot) != Args.Name(0) ? EBSItemResult::Changed : Bag->EquipFromSlot(Slot);
		Answer(KindEquip, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindUnequip, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindUnequip, Hero, Args, Part, Bag, Number)) { return; }
		const int32 Place = Args.Int(1);
		const int32 To = Args.Int(2, INDEX_NONE);
		const bool bPlace = Place > static_cast<int32>(EBSEquipSlot::None) && Place < static_cast<int32>(EBSEquipSlot::Count);
		EBSItemResult Result = EBSItemResult::Empty;
		if (bPlace && IsSlot(*Bag, To, true))
		{
			// What he wears there must be what his window showed (name 0), before anything else: a piece taken off by a
			// change of the server's first is the quiet Changed, not Empty.
			const FName Worn = Bag->GetWorn(static_cast<EBSEquipSlot>(Place));
			Result = Worn != Args.Name(0) ? EBSItemResult::Changed : Worn.IsNone() ? EBSItemResult::Empty : Bag->Unequip(static_cast<EBSEquipSlot>(Place), To);
		}
		Answer(KindUnequip, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindDrop, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindDrop, Hero, Args, Part, Bag, Number)) { return; }
		const int32 Slot = Args.Int(1, INDEX_NONE);
		const int32 Many = Args.Int(2);
		EBSItemResult Result = EBSItemResult::Empty;
		if (IsSlot(*Bag, Slot) && Many > 0)
		{
			Result = HeldIn(*Bag, Slot) != Args.Name(0) ? EBSItemResult::Changed : Bag->RemoveFromSlot(Slot, Many) ? EBSItemResult::Done : EBSItemResult::Empty;
		}
		Answer(KindDrop, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindBuy, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindBuy, Hero, Args, Part, Bag, Number)) { return; }
		UBSItemSubsystem* Items = UBSItemSubsystem::Get(Hero);
		const FName NpcId = Args.Name(0);
		const FName ItemId = Args.Name(1);
		const int32 Many = Args.Int(1);
		EBSItemResult Result = !Items || !Items->IsVendor(NpcId, Hero) ? EBSItemResult::NotAVendor : CheckPerson(Hero, NpcId, EBSItemResult::NotAVendor);
		int32 Silver = 0;
		if (Result == EBSItemResult::Done)
		{
			Result = Items->BuyFor(*Bag, NpcId, ItemId, Many, &Silver);
		}
		if (Result == EBSItemResult::Done)
		{
			Part->NoteTraded(NpcId, ItemId, Many, Silver, true);
		}
		Answer(KindBuy, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindSell, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindSell, Hero, Args, Part, Bag, Number)) { return; }
		UBSItemSubsystem* Items = UBSItemSubsystem::Get(Hero);
		const FName NpcId = Args.Name(0);
		const int32 Slot = Args.Int(1, INDEX_NONE);
		const int32 Many = Args.Int(2, 0);
		EBSItemResult Result = !Items || !Items->IsVendor(NpcId, Hero) ? EBSItemResult::NotAVendor : CheckPerson(Hero, NpcId, EBSItemResult::NotAVendor);
		if (Result == EBSItemResult::Done && !IsSlot(*Bag, Slot))
		{
			Result = EBSItemResult::Empty;
		}
		else if (Result == EBSItemResult::Done && HeldIn(*Bag, Slot) != Args.Name(1))
		{
			Result = EBSItemResult::Changed;   // (name 1: what his window showed in the slot; first, so a slot emptied by a change of the server's is quiet)
		}
		else if (Result == EBSItemResult::Done && HeldIn(*Bag, Slot).IsNone())
		{
			Result = EBSItemResult::Empty;
		}
		else if (Result == EBSItemResult::Done && Many < 1)
		{
			// A count is always sent (his window sends the stack it shows for "all of it"): none, or one left out, is not
			// taken as single player's "the whole stack", which could sell what came into the slot after his click.
			Result = EBSItemResult::NoSuchItem;
		}
		else if (Result == EBSItemResult::Done && Many > Bag->ReadSlots()[Slot].Count)
		{
			Result = EBSItemResult::Changed;   // fewer there now than his window showed
		}
		FName ItemId;
		int32 Sold = 0;
		int32 Silver = 0;
		if (Result == EBSItemResult::Done)
		{
			ItemId = Bag->ReadSlots()[Slot].ItemId;
			Result = Items->SellFor(*Bag, NpcId, Slot, Many, &Sold, &Silver);
		}
		if (Result == EBSItemResult::Done)
		{
			Part->NoteTraded(NpcId, ItemId, Sold, Silver, false);
		}
		Answer(KindSell, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindLearn, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindLearn, Hero, Args, Part, Bag, Number)) { return; }
		UBSItemSubsystem* Items = UBSItemSubsystem::Get(Hero);
		UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
		const FName NpcId = Args.Name(0);
		const FName SkillId = Args.Name(1);
		EBSItemResult Result = !Items || !Unit || !Items->IsTrainer(NpcId) ? EBSItemResult::NotATrainer : CheckPerson(Hero, NpcId, EBSItemResult::NotATrainer);
		if (Result == EBSItemResult::Done && SkillId.IsNone())
		{
			// None: everything he can teach now (the window's "learn all"). The trainer's own answer first (another
			// class's trainer teaches him nothing: OtherClass, as the window says in single player); then nothing new
			// to learn is refused as not needed.
			TArray<FBSTrainerOffer> Offers;
			Result = Items->GetTrainerOffersFor(Unit, NpcId, Offers);
			if (Result == EBSItemResult::Done)
			{
				Result = Items->LearnAllFor(*Unit, Bag, NpcId) > 0 ? EBSItemResult::Done : EBSItemResult::NotNeeded;
			}
		}
		else if (Result == EBSItemResult::Done)
		{
			Result = Items->LearnFor(*Unit, Bag, NpcId, SkillId);
		}
		Answer(KindLearn, *Part, Number, Result, Hero);
	});

	FBSNetRequests::Handle(KindUndo, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		// The trainer undoes his level 6 choice for its silver (skills-001's rule, played for the hero who asked).
		UBSNetBagComponent* Part; UBSInventoryComponent* Bag; int32 Number;
		if (!Take(KindUndo, Hero, Args, Part, Bag, Number)) { return; }
		UBSItemSubsystem* Items = UBSItemSubsystem::Get(Hero);
		UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
		const FName NpcId = Args.Name(0);
		EBSItemResult Result = !Items || !Unit || !Items->IsTrainer(NpcId) ? EBSItemResult::NotATrainer : CheckPerson(Hero, NpcId, EBSItemResult::NotATrainer);
		int32 Cost = 0;
		FString BranchName;
		if (Result == EBSItemResult::Done && Items->GetUndoChoiceFor(Unit, NpcId, Cost, BranchName) && Unit->GetBranch() != Args.Name(1))
		{
			// The way his window showed as chosen (name 1) is not the one he holds here now: a choice made meanwhile is
			// not undone by a click that meant another. (With none chosen here, the rule's own answer follows.)
			Result = EBSItemResult::Changed;
		}
		int32 Silver = 0;
		if (Result == EBSItemResult::Done)
		{
			Result = Items->UndoChoiceFor(*Unit, Bag, NpcId, &Silver);
		}
		if (Result == EBSItemResult::Done)
		{
			Part->NoteUndone(NpcId, Silver, Number);
		}
		Answer(KindUndo, *Part, Number, Result, Hero);
	});
}
