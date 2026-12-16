// A test command for the guild emblem (quests-002-fix-1, item 5): see BSEmblemCheats.h.

#include "BSEmblemCheats.h"
#include "BrokenSky.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSItemTypes.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "GameFramework/Character.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const FName EmblemId(TEXT("it_guild_emblem"));
	const FName TabardId(TEXT("it_guild_tabard"));

	/** One of the check's points: said, and an Error line when it is not so. */
	void EmblemSay(bool bYes, int32& Wrong, const FString& Line)
	{
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSEmblemExpect: yes, %s"), *Line);
		}
		else
		{
			++Wrong;
			UE_LOG(LogBrokenSky, Error, TEXT("BSEmblemExpect: NO, %s"), *Line);
		}
	}
}

void UBSEmblemCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSEmblemCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSEmblemCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	// The player's controller may have made its cheat manager already.
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

void UBSEmblemCheats::BSEmblemExpect(const FString& Guild, int32 Tabards, int32 Shown)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	const FBSItemSpec* Spec = Items ? Items->FindItem(EmblemId) : nullptr;
	if (!Bag || !Interface || !Spec)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmblemExpect: NO, %s"), !Spec ? TEXT("the design has no it_guild_emblem") : !Bag ? TEXT("the player has no inventory yet") : TEXT("there is no interface"));
		return;
	}
	int32 Wrong = 0;

	// 1. One emblem, in one slot.
	int32 SlotsWithIt = 0;
	for (const FBSBagSlot& Each : Bag->ReadSlots())
	{
		SlotsWithIt += Each.ItemId == EmblemId ? 1 : 0;
	}
	const int32 Slot = Bag->FindSlotOf(EmblemId);
	EmblemSay(Bag->CountOf(EmblemId) == 1 && SlotsWithIt == 1, Wrong,
		FString::Printf(TEXT("the bag holds %d of the emblem in %d slot(s) (asked: one in one), the first is slot %d"), Bag->CountOf(EmblemId), SlotsWithIt, Slot));

	// 2. Not clothing: no place on the body, wearing refused, the tabard's place empty, and so many tabards in the bag.
	const EBSItemResult Wear = Bag->CanWearItem(EmblemId);
	EmblemSay(Spec->EquipSlot == EBSEquipSlot::None && Wear == EBSItemResult::NotWearable && !Spec->bUsable, Wrong,
		FString::Printf(TEXT("the emblem has %s on the body, wearing it answers '%s', and a right click %s"),
			Spec->EquipSlot == EBSEquipSlot::None ? TEXT("no place") : TEXT("A PLACE"), *UBSInventoryComponent::ResultText(Wear), Spec->bUsable ? TEXT("USES IT") : TEXT("does nothing")));
	// (A hero from before this task may still have his tabard, in the bag or on him: Tabards counts both. Nothing else
	// may be in the tabard's place.)
	const FName WornTabard = Bag->GetWorn(EBSEquipSlot::Tabard);
	const int32 HasTabards = Bag->CountOf(TabardId) + (WornTabard == TabardId ? 1 : 0);
	EmblemSay((WornTabard.IsNone() || WornTabard == TabardId) && HasTabards == Tabards, Wrong,
		FString::Printf(TEXT("the tabard's place holds %s, and he has %d guild tabard(s), worn or in the bag (asked: %d)"), WornTabard.IsNone() ? TEXT("nothing") : *WornTabard.ToString(), HasTabards, Tabards));

	// 3. No trader takes it.
	EmblemSay(Items->GetSellPrice(EmblemId) == 0 && Spec->bKept, Wrong,
		FString::Printf(TEXT("a trader gives %d silver for the emblem (asked: nothing), and the bag %s it"), Items->GetSellPrice(EmblemId), Spec->bKept ? TEXT("keeps") : TEXT("DOES NOT KEEP")));

	// 4. It is not thrown away: the slot is asked to let it go, as a player's hand would ask.
	if (Slot != INDEX_NONE)
	{
		const bool bGone = Bag->RemoveFromSlot(Slot, 1);
		EmblemSay(!bGone && Bag->CountOf(EmblemId) == 1 && Bag->FindSlotOf(EmblemId) == Slot, Wrong,
			FString::Printf(TEXT("throwing the emblem out of slot %d was %s, and the bag holds %d of it"), Slot, bGone ? TEXT("DONE") : TEXT("refused"), Bag->CountOf(EmblemId)));
	}

	// 5. Its tooltip says whose banner he stands under: the interface's own tooltip, read line by line.
	const ACharacter* Hero = Interface->GetHero();
	const IBSHeroPawn* Pawn = Hero ? Cast<IBSHeroPawn>(Hero) : nullptr;
	const FString Has = Pawn ? Pawn->GetIdentity().Guild : FString();
	const FString Asked = Guild.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : Guild.Replace(TEXT("_"), TEXT(" "));
	EmblemSay(Has == Asked, Wrong, FString::Printf(TEXT("the hero's guild is '%s' (asked: '%s')"), *Has, *Asked));
	// The sentence it must say, word for word as the tooltip writes it (the judge's read: "names his guild" must not
	// pass on some other line, and "in no guild" not on a line that is missing).
	const FString Sentence = Has.IsEmpty() ? FString(BSLOC("You are in no guild now.")) : FString(BSFMT("You are a member of <{Guild}>.", { TEXT("Guild"), Has }));
	const FString Kept = BSLOC("Kept in your bag. It is not worn and cannot be thrown away.");
	// The guild's name as the test gave it, between the marks a guild's name wears: looked for in the tooltip's lines by
	// itself, apart from the sentence the game's own formatter makes (in no guild: no line names one).
	const FString Named = TEXT("<") + Asked + TEXT(">");
	auto Says = [&Sentence, &Kept, &Named, &Asked](const FBSUITooltip& Of, FString* OutSaid)
	{
		bool bSentence = false;
		bool bKeptLine = false;
		bool bNamed = false;
		bool bAnyName = false;
		for (const FBSUITooltipLine& Line : Of.Lines)
		{
			if (OutSaid)
			{
				*OutSaid += (OutSaid->IsEmpty() ? TEXT("") : TEXT(" | ")) + Line.Text;
			}
			bSentence |= Line.Text == Sentence;
			bKeptLine |= Line.Text == Kept;
			bNamed |= Line.Text.Contains(Named, ESearchCase::CaseSensitive);
			bAnyName |= Line.Text.Contains(TEXT("<"));
		}
		return bSentence && bKeptLine && (Asked.IsEmpty() ? !bAnyName : bNamed);
	};
	FBSUITooltip Tip;
	const bool bTip = Interface->BuildItemTooltipById(EmblemId, 1, Tip);
	FString Said;
	const bool bSays = Says(Tip, &Said);
	const bool bFact = Tip.HasFact(TEXT("emblem.guild")) && (Tip.FactOr(TEXT("emblem.guild")) > 0.5f) == !Has.IsEmpty();
	EmblemSay(bTip && bFact && bSays && !Tip.HasFact(TEXT("item.level")) && !Tip.HasFact(TEXT("price.sell")), Wrong,
		FString::Printf(TEXT("the tooltip '%s' %s '%s' and that it is kept; it has no item level and no price: %s"), *Tip.Title, bSays ? TEXT("says") : TEXT("DOES NOT SAY"), *Sentence, *Said));
	// The tooltip on the screen, when the pointer is on the emblem: the same sentence, now (it follows his guild while it is open).
	// (Shown 1: it must be there. With none on the screen, or another thing's, nothing was looked at: the judge's second read.)
	const FBSUITooltip* OnScreen = Interface->GetTooltip();
	const bool bEmblems = OnScreen && OnScreen->Title == Tip.Title;
	if (bEmblems || Shown != 0)
	{
		const bool bScreenSays = bEmblems && Says(*OnScreen, nullptr);
		EmblemSay(bScreenSays, Wrong, FString::Printf(TEXT("the tooltip on the screen %s '%s'"), !bEmblems ? TEXT("IS NOT THE EMBLEM'S (none, or another thing's), so it does not say") : bScreenSays ? TEXT("says") : TEXT("DOES NOT SAY"), *Sentence));
	}

	UE_LOG(LogBrokenSky, Display, TEXT("BSEmblemExpect %s %d %d: %s"), *Guild, Tabards, Shown, Wrong == 0 ? TEXT("all of it is so") : *FString::Printf(TEXT("%d point(s) are not so"), Wrong));
}

void UBSEmblemCheats::BSEmblemWorn(FName What)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	const UBSInventoryComponent* Bag = Items ? Items->GetPlayerInventory() : nullptr;
	const UEnum* Places = StaticEnum<EBSEquipSlot>();
	if (!Bag || !Places)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmblemWorn: NO, the player has no inventory yet"));
		return;
	}
	// Every place of the body by its name, and what is worn there.
	TMap<FString, FName> Now;
	FString Said;
	for (int32 Index = 0; Index < Places->NumEnums() - 1; ++Index)
	{
		const EBSEquipSlot Place = static_cast<EBSEquipSlot>(Places->GetValueByIndex(Index));
		if (Place == EBSEquipSlot::None)
		{
			continue;
		}
		const FName Worn = Bag->GetWorn(Place);
		Now.Add(Places->GetNameStringByIndex(Index), Worn);
		if (!Worn.IsNone())
		{
			Said += (Said.IsEmpty() ? TEXT("") : TEXT(", ")) + Places->GetNameStringByIndex(Index) + TEXT(" ") + Worn.ToString();
		}
	}
	static TMap<FString, FName> Kept;
	static bool bKeptOnce = false;
	if (What == TEXT("remember"))
	{
		Kept = Now;
		bKeptOnce = true;
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmblemWorn remember: %d places of the body, he wears: %s"), Now.Num(), Said.IsEmpty() ? TEXT("nothing") : *Said);
		return;
	}
	FString Differs;
	for (const TPair<FString, FName>& Each : Now)
	{
		const FName* Was = Kept.Find(Each.Key);
		if (!Was || *Was != Each.Value)
		{
			Differs += FString::Printf(TEXT("%s%s was %s and is %s"), Differs.IsEmpty() ? TEXT("") : TEXT("; "), *Each.Key, Was ? *Was->ToString() : TEXT("not remembered"), *Each.Value.ToString());
		}
	}
	const bool bSame = What == TEXT("same") && bKeptOnce && Differs.IsEmpty() && Now.Num() > 0;
	if (bSame)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSEmblemWorn same: yes, in all %d places of the body he wears what he wore: %s"), Now.Num(), Said.IsEmpty() ? TEXT("nothing") : *Said);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSEmblemWorn %s: NO, %s"), *What.ToString(), What != TEXT("same") ? TEXT("want 'remember' or 'same'") : !bKeptOnce ? TEXT("nothing was remembered") : *Differs);
	}
}
