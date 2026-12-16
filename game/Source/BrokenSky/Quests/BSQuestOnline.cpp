// The quests online (lane online, stage 3, part 3; task online-003). Single player comes here only for Tell and ShowWord:
// what the rules say, and how the player's window shows it.
//
// On a dedicated server the rules of single player run for each hero in his own book (UBSQuestServed): what he asks (a
// talk, an offer taken, a hand-in, a quest given up), a kill that is his and his loot. For the length of such a call
// UBSQuestSubsystem::Served is that hero, so "the player", his book and his bag are his. What the rules say goes into his
// Words as ids and numbers, never as text: his own client writes the lines from its own data, in its own language.
//
// On a client joined to a server nothing is counted. The book is the server's (ShowServerBook), and the log, the tracker,
// the marks over the people and the quest window read it as they read single player's. A window opens here at once from
// that book; what its buttons do, what a talk counts and the use of a thing are asked of the server
// (Net/BSNetQuestComponent.cpp).
//
// The things of the world (a mushroom to gather, a lamp to light) are each player's own: every client makes the bodies his
// hero needs, and the server keeps for each hero what he picked up and used. It knows where the things stand, not their bodies.

#include "BSPrice.h"
#include "BSQuestSubsystem.h"
#include "BSChatSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNpcSubsystem.h"
#include "BSQuestObject.h"
#include "BSQuestSettings.h"
#include "BSSpyglass.h"
#include "BSStableSubsystem.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace BSQuestOnlineLocal
{
	const FName Talk(TEXT("talk"));
	const FName Deliver(TEXT("deliver"));
	const FName Kill(TEXT("kill"));
	const FName Collect(TEXT("collect"));
	const FName KindCreature(TEXT("creature"));
	const FName KindObject(TEXT("object"));
	const FName Interact(TEXT("interact"));
	const FName Give(TEXT("give"));
	const FName Escort(TEXT("escort"));
	/** An animal brought home goes once its hero is this far from it, cm (its quest handed in). */
	constexpr double LedGoneDistance = 8000.0;
	/** The stable's animals a hero may choose for his mount: not online yet. */
	const FName PaddockMount(TEXT("ob_paddock_mount"));
	/** A hero's place here is a little behind his own client's, or ahead of it: what a thing's reach is given more, cm. */
	constexpr float UseSlack = 200.f;
	/** A thing picked up is back on his client a moment before the time is up here (his request came later), seconds. */
	constexpr double RespawnSlack = 1.0;
	/** A sight's request may come this much sooner than the lens's hold says (the two clocks tick apart), seconds. */
	constexpr double SightSlack = 0.25;
	/** A joined client: an answer that has not come in this time never will (his body changed on the way), seconds. */
	constexpr double AnswerPatience = 5.0;
}

// ------------------------------------------------------------------------------------------------ what the rules say

void UBSQuestSubsystem::Tell(EBSQuestWord Word, FName Quest, FName Thing, int32 Count)
{
	FBSQuestWord Said;
	Said.Word = Word;
	Said.Quest = Quest;
	Said.Thing = Thing;
	Said.Count = Count;
	if (Served)
	{
		Served->Words.Add(Said);
		return;
	}
	ShowWord(Said);
}

void UBSQuestSubsystem::ShowWord(const FBSQuestWord& Word)
{
	const FBSQuestSpec* Quest = Data.Find(Word.Quest);
	switch (Word.Word)
	{
	case EBSQuestWord::Accepted:
		if (Quest)
		{
			// A quest taken anew has its steps' own words to hear anew (given up and taken again, or reset by a test).
			for (const FBSQuestStepSpec& Step : Quest->Steps)
			{
				for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
				{
					SaidObjectiveLines.Remove(FName(*(Quest->Id.ToString() + TEXT(".") + Objective.Id.ToString())));
				}
			}
			Post(BSFMT("Quest accepted: {Quest}", { TEXT("Quest"), Quest->Title }));
		}
		break;
	case EBSQuestWord::AcceptedShown:
		if (Quest)
		{
			Toast(BSLOC("Quest accepted"), Quest->Title);
			OnQuestAccepted.Broadcast(Quest->Id);
		}
		break;
	case EBSQuestWord::Counted:
		if (const FBSQuestObjectiveSpec* Objective = Quest ? Data.FindObjective(*Quest, Word.Thing) : nullptr)
		{
			const FString Tracked = TrackerText(*Objective, Word.Count);
			if (Settings->bChatProgress)
			{
				Post(Word.Count >= Objective->Count && !Objective->Tracker.Contains(TEXT("{n}")) ? BSFMT("{Objective} (done)", FBSArg::Plain(TEXT("Objective"), Tracked)) : Tracked);
			}
			OnObjectiveProgress.Broadcast(Quest->Id, Word.Thing, Word.Count, Objective->Count);
		}
		break;
	case EBSQuestWord::Ready:
		if (Quest)
		{
			Post(BSFMT("{Quest}: done. Return to {Npc}.", { TEXT("Quest"), Quest->Title }, { TEXT("Npc"), NpcName(Quest->TurnIn) }));
			OnQuestReadyToTurnIn.Broadcast(Quest->Id);
		}
		break;
	case EBSQuestWord::StepOpened:
		SayOpenObjectiveLines(Word.Quest);
		break;
	case EBSQuestWord::Completed:
		if (Quest)
		{
			Post(BSFMT("Quest completed: {Quest}", { TEXT("Quest"), Quest->Title }));
		}
		break;
	case EBSQuestWord::CompletedShown:
		if (Quest)
		{
			Toast(BSLOC("Quest completed"), Quest->Title);
			OnQuestCompleted.Broadcast(Quest->Id);
		}
		break;
	case EBSQuestWord::Abandoned:
		if (Quest)
		{
			Post(BSFMT("Quest abandoned: {Quest}", { TEXT("Quest"), Quest->Title }));
			OnQuestAbandoned.Broadcast(Quest->Id);
		}
		break;
	case EBSQuestWord::Received:
		Post(Word.Count > 1 ? BSFMT("You receive: {Item} x{Count}.", { TEXT("Item"), Data.ItemName(Word.Thing) }, { TEXT("Count"), Word.Count })
			: BSFMT("You receive: {Item}.", { TEXT("Item"), Data.ItemName(Word.Thing) }));
		break;
	case EBSQuestWord::Silver:
		Post(BSFMT("You receive {Price}.", FBSPrice::Amount(Word.Count)));
		if (const UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
		{
			Interface->PlaySound(TEXT("coins"));
		}
		break;
	case EBSQuestWord::Title:
		if (const FBSQuestTitleSpec* Title = Data.Titles.Find(Word.Thing))
		{
			const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
			const FString Shown = FBSText::Tr(Title->ShownAs).Replace(TEXT("{name}"), Chat ? *Chat->GetPlayerIdentity().Name : TEXT(""));
			Post(BSFMT("You have earned a title: {Title}.", FBSArg::Plain(TEXT("Title"), Shown)));
			OnTitleEarned.Broadcast(Word.Thing, Shown);
		}
		break;
	case EBSQuestWord::LogFull:
		ShowError(BSLOC("Your quest log is full"));
		break;
	case EBSQuestWord::NotCarried:
		Post(BSFMT("You do not carry: {Item}.", { TEXT("Item"), Data.ItemName(Word.Thing) }));
		break;
	case EBSQuestWord::Kept:
		ShowError(FBSText::Tr(Settings->KeptItemText).Replace(TEXT("{item}"), *FBSText::Tr(Data.ItemName(Word.Thing))));
		break;
	case EBSQuestWord::ChooseOne:
		ShowError(BSFMT("Choose a reward: 1 to {Count}", { TEXT("Count"), Word.Count }));
		break;
	case EBSQuestWord::NeedItem:
		ShowError(BSFMT("You need: {Item}", { TEXT("Item"), Data.ItemName(Word.Thing) }));
		break;
	case EBSQuestWord::ThingUsed:
	case EBSQuestWord::ThingRefused:
		HearUse(Word.Thing, Word.Count, Word.Word == EBSQuestWord::ThingUsed, Word.Ask);
		break;
	case EBSQuestWord::Answered:
		HearAnswer(Word.Thing, Word.Count > 0, Word.Ask);
		break;
	case EBSQuestWord::Gave:
		// (The objective that took it names the person: a quest may ask two people for a thing each.)
		if (const FBSQuestObjectiveSpec* Took = Quest ? ObjectiveAtPlace(*Quest, Word.Count) : nullptr)
		{
			Post(BSFMT("You give {Npc}: {Item}.", { TEXT("Npc"), NpcName(Took->TargetId) }, { TEXT("Item"), Data.ItemName(Word.Thing) }));
		}
		break;
	case EBSQuestWord::NothingToGive:
		if (const FBSQuestObjectiveSpec* Asks = Quest ? Data.FindObjective(*Quest, Word.Thing) : nullptr)
		{
			ShowError(Asks->bHeals ? FString(BSLOC("You carry nothing that heals")) : BSFMT("You do not carry: {Item}.", { TEXT("Item"), Data.ItemName(Asks->Item) }));
		}
		break;
	case EBSQuestWord::Sight:
		for (int32 Index = 0; Quest && Index < Quest->Steps.Num(); ++Index)
		{
			for (const FBSQuestObjectiveSpec& Each : Quest->Steps[Index].Objectives)
			{
				const FBSQuestSight* Sight = Each.SightList.FindByPredicate([&Word](const FBSQuestSight& One) { return One.Id == Word.Thing; });
				if (Sight)
				{
					Post(BSFMT("Through the glass: {Sight}", { TEXT("Sight"), Sight->Text }));
				}
			}
		}
		break;
	case EBSQuestWord::LedStopped:
		if (const FBSQuestCreatureSpec* Creature = Data.Creatures.Find(Word.Thing))
		{
			Post(Word.Count > 0 ? BSFMT("{Creature} has stopped. It will not follow a rider: lead it on foot.", { TEXT("Creature"), Creature->Name })
				: BSFMT("{Creature} has stopped. Go back for it.", { TEXT("Creature"), Creature->Name }));
		}
		break;
	case EBSQuestWord::LedNews:
		if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this))
		{
			const FBSQuestCreatureSpec* Creature = Data.Creatures.Find(Word.Thing);
			Creatures->ShowFollowerNews(Word.Thing, Creature ? Creature->Name : Word.Thing.ToString(), static_cast<EBSFollowWay>(Word.Count));
		}
		break;
	case EBSQuestWord::LedLost:
		ShowLedLost(Word.Quest, Word.Thing);
		break;
	case EBSQuestWord::LedWontCome:
		ShowError(BSLOC("It will not come with you now"));
		break;
	case EBSQuestWord::AmbushSaid:
		if (const TArray<FBSQuestAmbushSpec>* Ambushes = CheatAmbushSpecs(Word.Quest))
		{
			const FBSQuestAmbushSpec* Ambush = Ambushes->FindByPredicate([&Word](const FBSQuestAmbushSpec& Each) { return Each.Id == Word.Thing; });
			if (Ambush)
			{
				Post(FBSText::Tr(Ambush->Say));
			}
		}
		break;
	case EBSQuestWord::PurseFull:
		ShowError(BSLOC("Your purse is full"));
		break;
	case EBSQuestWord::Refused:
		ShowError(Word.Thing == TEXT("Dead") ? BSLOC("You are dead") : BSLOC("You are too far away"));
		break;
	// (online-a-001, lane light: the last kinds of quest; BSQuestOnlineKinds.cpp)
	case EBSQuestWord::Said:
		SayKind(Word.Quest, Word.Thing, Word.Count);
		break;
	case EBSQuestWord::Own:
		HearOwn(Word);
		break;
	}
}

int32 UBSQuestSubsystem::PlaceOfObjective(const FBSQuestSpec& Quest, FName ObjectiveId)
{
	for (int32 Step = 0; Step < Quest.Steps.Num(); ++Step)
	{
		const int32 Index = Quest.Steps[Step].Objectives.IndexOfByPredicate([ObjectiveId](const FBSQuestObjectiveSpec& Each) { return Each.Id == ObjectiveId; });
		if (Index != INDEX_NONE)
		{
			return Step * 1000 + Index + 1;
		}
	}
	return 0;
}

const FBSQuestObjectiveSpec* UBSQuestSubsystem::ObjectiveAtPlace(const FBSQuestSpec& Quest, int32 Place)
{
	const int32 Step = Place / 1000;
	const int32 Index = Place % 1000 - 1;
	return Place > 0 && Quest.Steps.IsValidIndex(Step) && Quest.Steps[Step].Objectives.IsValidIndex(Index) ? &Quest.Steps[Step].Objectives[Index] : nullptr;
}

// ------------------------------------------------------------------------------------------------ what is online

bool UBSQuestSubsystem::WorksOnline(const FBSQuestSpec& Quest) const
{
	using namespace BSQuestOnlineLocal;
	// No answer of his parts its ways. A person gives it, or a thing of the bag starts it; a person takes it, or its chest ends it.
	// (online-a-001: a quest with endings is online once its choice is, IsKindOpen("swindle").)
	if (Quest.Steps.Num() == 0 || (Quest.Endings.Num() > 0 && !IsKindOpen(TEXT("swindle"))))
	{
		return false;
	}
	// (online-h: a board's notice starts its place's quest, once the boards are open online; the server takes it: ServeBoard.)
	bool bStarts = !Quest.Giver.IsNone() || (IsKindOpen(TEXT("board")) && Data.FindBoardOfQuest(Quest.Id));
	if (!bStarts)
	{
		for (const TPair<FName, FBSQuestItemInfo>& Item : Data.Items)
		{
			bStarts |= Item.Value.StartsQuest == Quest.Id;
		}
	}
	// (A chest pays its quest where it is opened: it is the one objective of the last step, or the quest is not online.)
	const FBSQuestStepSpec& Last = Quest.Steps.Last();
	const FBSQuestObjectSpec* LastChest = Last.Objectives.Num() == 1 ? Data.Objects.Find(Last.Objectives[0].TargetId) : nullptr;
	const bool bEnds = !Quest.TurnIn.IsNone() || (LastChest && LastChest->bLoot && Last.Objectives[0].Count == 1);
	if (!bStarts || !bEnds)
	{
		return false;
	}
	for (const FBSQuestStepSpec& Step : Quest.Steps)
	{
		for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
		{
			if (Objective.Type == Talk || Objective.Type == Deliver || Objective.Type == Give || Objective.Type == Kill || (Objective.Type == Collect && Objective.TargetKind == KindCreature))
			{
				continue;
			}
			// A creature to find and lead home.
			if ((Objective.Type == Interact || Objective.Type == Escort) && Objective.TargetKind == KindCreature && Data.Creatures.Contains(Objective.TargetId))
			{
				continue;
			}
			// (online-a-001, lane light) A seat and its tale, a guild's book, a mount to choose and ride, a glide, an answer.
			if (IsKindOnline(Quest, Objective))
			{
				continue;
			}
			// A thing to gather, to use or to look through: no seat yet.
			const FBSQuestObjectSpec* Object = Objective.TargetKind == KindObject && (Objective.Type == Collect || Objective.Type == Interact) ? Data.Objects.Find(Objective.TargetId) : nullptr;
			if (!Object || Object->Kind == TEXT("sit") || Objective.TargetId == PaddockMount)
			{
				return false;   // (the stable's animals to choose from are not online yet: ServeUse takes none)
			}
			if (Object->bLoot && !(&Step == &Last && Object == LastChest && Objective.Count == 1))
			{
				return false;   // (a chest in the middle of a quest, or one to open twice: ServeLoot pays the one that ends it, at one press)
			}
		}
	}
	return true;
}

// ------------------------------------------------------------------------------------------------ the server

void UBSQuestServed::HandleBagItemRemoved(FName ItemId, int32 Count)
{
	UBSQuestSubsystem* Rules = Quests.Get();
	if (Rules && Rules->FindServed(Hero.Get()) == this)
	{
		TGuardValue<UBSQuestServed*> Serving(Rules->Served, this);
		Rules->HandleBagItemRemoved(ItemId, Count);
	}
}

void UBSQuestServed::HandleLoot(UBSCombatComponent* For, FName ItemId, int32 Count)
{
	UBSQuestSubsystem* Rules = Quests.Get();
	if (Rules && Rules->FindServed(Hero.Get()) == this)
	{
		TGuardValue<UBSQuestServed*> Serving(Rules->Served, this);
		Rules->HandleLoot(For, ItemId, Count);
	}
}

void UBSQuestServed::HandleBagItemUsed(FName ItemId, int32 Slot)
{
	UBSQuestSubsystem* Rules = Quests.Get();
	if (Rules && Rules->FindServed(Hero.Get()) == this)
	{
		TGuardValue<UBSQuestServed*> Serving(Rules->Served, this);
		Rules->HandleBagItemUsed(ItemId, Slot);
	}
}

void UBSQuestServed::Bind(AActor* NewHero, UBSCombatComponent* NewUnit, UBSInventoryComponent* NewBag)
{
	if (UBSInventoryComponent* Old = Bag.Get())
	{
		Old->OnItemRemoved.RemoveDynamic(this, &UBSQuestServed::HandleBagItemRemoved);
		Old->OnItemUsed.RemoveDynamic(this, &UBSQuestServed::HandleBagItemUsed);
	}
	if (UBSCombatComponent* Old = Unit.Get())
	{
		Old->OnLootReceived.RemoveDynamic(this, &UBSQuestServed::HandleLoot);
	}
	Hero = NewHero;
	Unit = NewUnit;
	Bag = NewBag;
	if (NewBag)
	{
		NewBag->OnItemRemoved.AddDynamic(this, &UBSQuestServed::HandleBagItemRemoved);
		NewBag->OnItemUsed.AddDynamic(this, &UBSQuestServed::HandleBagItemUsed);
	}
	if (NewUnit)
	{
		NewUnit->OnLootReceived.AddDynamic(this, &UBSQuestServed::HandleLoot);
	}
}

UBSQuestServed* UBSQuestSubsystem::FindServed(const AActor* Hero) const
{
	const APawn* Body = Cast<APawn>(Hero);
	const AController* Player = Body ? Body->GetController() : nullptr;
	if (!Hero || !Player)
	{
		return nullptr;
	}
	// (The book bound to this body, kept by BindServed. His only while the body is: another player's controller in it
	// never finds the book, and a body nobody has finds none, so no word of its bag or its loot reaches a book either:
	// UBSQuestServed's handlers ask here. A book taken out of ServedHeroes is one whose player left: its Player no longer
	// matches.)
	const TWeakObjectPtr<UBSQuestServed>* Known = ServedIndex.Find(FObjectKey(Hero));
	UBSQuestServed* Each = Known ? Known->Get() : nullptr;
	return Each && Each->Hero.Get() == Hero && Each->Player.Get() == Player ? Each : nullptr;
}

void UBSQuestSubsystem::BindServed(UBSQuestServed& Each, AActor* Hero, UBSCombatComponent* Unit, UBSInventoryComponent* Bag)
{
	bServedGone |= !Each.Hero.IsValid() && !Each.Hero.IsExplicitlyNull();   // (a destroyed body's key cannot be made again: swept)
	const FObjectKey Old(Each.Hero.Get());
	if (const TWeakObjectPtr<UBSQuestServed>* Known = ServedIndex.Find(Old); Known && Known->Get() == &Each)
	{
		ServedIndex.Remove(Old);
	}
	Each.Bind(Hero, Unit, Bag);
	if (Hero)
	{
		ServedIndex.Add(FObjectKey(Hero), &Each);
	}
}

bool UBSQuestSubsystem::RideRightOf(const AActor* Hero, bool& bOutMay, FName& OutOwnMount) const
{
	// (A test's override, BSQuestRiding, is its own machine's player's: the server holds every hero to his book.)
	bOutMay = true;
	OutOwnMount = NAME_None;
	const UBSQuestSettings* Rules = UBSQuestSettings::Get();
	if (!Rules)
	{
		return false;
	}
	if (!Rules->bEnabled)
	{
		return true;
	}
	const UBSQuestServed* Each = FindServed(Hero);
	if (!Each || !Each->Book)
	{
		return false;
	}
	bOutMay = MayRideBy(*Each->Book);
	OutOwnMount = Each->Book->ChosenMount;
	return true;
}

UBSQuestServed* UBSQuestSubsystem::ServedFor(const UBSCombatComponent* Unit) const
{
	return Unit ? FindServed(Unit->GetOwner()) : nullptr;   // (nobody is served off a dedicated server)
}

UBSQuestServed* UBSQuestSubsystem::ServeHero(AActor* Hero)
{
	const UWorld* World = GetWorld();
	const APawn* Body = Cast<APawn>(Hero);
	AController* Player = Body ? Body->GetController() : nullptr;
	UBSQuestServed* Book = FindServed(Hero);
	if (!Player)
	{
		return Book;
	}
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
	UBSInventoryComponent* Bag = UBSItemSubsystem::GetInventoryOf(Hero);
	if (!Instance || !FBSNet::IsDedicatedServer(World) || !UBSQuestSettings::Get()->bEnabled || !Unit || !Bag || !EnsureData())
	{
		return nullptr;
	}
	if (Book && Book->Unit.Get() == Unit && Book->Bag.Get() == Bag)
	{
		return Book;
	}
	for (const TObjectPtr<UBSQuestServed>& Each : ServedHeroes)
	{
		if (Each && Each->Player.Get() == Player)
		{
			Book = Each;   // another body of his, or a new bag
		}
		else if (Each && Each->Hero.Get() == Hero)
		{
			// This body was another player's: the book stays with him. What he led went with this body, and its new
			// player must have none of it: the camps and their bodies go (found before, they are called again).
			DropLed(*Each, TEXT("its body is another player's now"));
			BindServed(*Each, nullptr, nullptr, nullptr);
		}
	}
	if (!Book)
	{
		Book = NewObject<UBSQuestServed>(this);
		// (The record is the game instance's kind of object, so it is made in it; it is no subsystem of it, and no save of
		// single player knows it. On a realm server it is read and written by BSQuestRealm.cpp.)
		Book->Book = NewObject<UBSQuestSession>(Instance);
		Book->Player = Player;
		Book->Quests = this;
		Book->Number = ++LastServedNumber;
		ServedHeroes.Add(Book);
	}
	if (Book->Hero.Get() != Hero)
	{
		// Another body of his: what he led followed the old one. It goes, and stands where it was lost to be called again.
		DropLed(*Book, TEXT("its player has another body"));
	}
	BindServed(*Book, Hero, Unit, Bag);
	Note(FString::Printf(TEXT("online: %s has a quest book here (%d players have one)"), *GetNameSafe(Hero), ServedHeroes.Num()));
	return Book;
}

void UBSQuestSubsystem::TickServer(float DeltaTime)
{
	if (!EnsureData())
	{
		return;
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!bCombatBound && Combat)
	{
		bCombatBound = true;
		Combat->OnUnitDied.AddDynamic(this, &UBSQuestSubsystem::HandleUnitDied);
		Combat->OnKillShared.AddUObject(this, &UBSQuestSubsystem::HandleKillShared);   // a party's shared kills (piece G)
		int32 Online = 0;
		for (const FBSQuestSpec& Quest : Data.Quests)
		{
			Online += WorksOnline(Quest) ? 1 : 0;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("Quests: online, %d of the design's %d quests can be played"), Online, Data.Quests.Num());
	}
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!bTradeBound && Items)
	{
		bTradeBound = true;
		Items->OnTraded.AddDynamic(this, &UBSQuestSubsystem::HandleTraded);
	}
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	if (!bFollowersBound && Creatures)
	{
		bFollowersBound = true;
		Creatures->OnFollowerNews.AddUObject(this, &UBSQuestSubsystem::HandleFollowerNews);
	}
	for (const TObjectPtr<UBSQuestServed>& Each : ServedHeroes)
	{
		const APawn* Body = Each ? Cast<APawn>(Each->Hero.Get()) : nullptr;
		if (Each && !Each->Player.IsValid())
		{
			DropLed(*Each, TEXT("its player left"));
		}
		else if (Each && ((Body && Body->GetController() != Each->Player.Get()) || (!Body && !Each->Hero.IsExplicitlyNull())))
		{
			// His hero is not his any more, though he is still here (another has it, or nobody, or it was destroyed and the
			// book's pointer to it went stale): what he led goes, his glass shuts, and the book lets the body go, once
			// (Bind to nobody makes the pointer null). With a body of his again the book is bound again (ServeHero). No
			// code of the game takes a living hero from a player today; this is for the day one does.
			DropLed(*Each, TEXT("his hero is not his any more"));
			CloseGlass(*Each);
			BindServed(*Each, nullptr, nullptr, nullptr);
		}
	}
	bServedGone |= ServedHeroes.RemoveAll([](const TObjectPtr<UBSQuestServed>& Each) { return !Each || !Each->Player.IsValid(); }) > 0;
	for (auto It = ServedIndex.CreateIterator(); bServedGone && It; ++It)
	{
		const UBSQuestServed* Each = It.Value().Get();
		if (!Each || !Each->Player.IsValid() || FObjectKey(Each->Hero.Get()) != It.Key())
		{
			It.RemoveCurrent();   // (a book gone, its player gone, or bound to another body since)
		}
	}
	bServedGone = false;
	PlaceThingsOnline();
	for (const TObjectPtr<UBSQuestServed>& Each : ServedHeroes)
	{
		if (Each)
		{
			// A glass he opened is shut the tick he is no longer at it (a step away, his death, another body).
			if (!Each->GlassQuest.IsNone() && !IsAtGlass(*Each))
			{
				CloseGlass(*Each);
			}
			UpdateLedOnServer(*Each, DeltaTime);
			WatchRecord(*Each);
		}
	}
	GiveQuestDrops();
}

// ------------------------------------------------------------------------------------------------ an animal to lead home

FName UBSQuestSubsystem::TagOf(FName QuestId, FName AmbushId) const
{
	// (One name for each ambush and each kind of animal, whoever plays: the player's number is the name's own number,
	// so the players who ever joined add nothing to the table of names. ".of" ends the name: an ambush's own number at
	// its end would be taken for that number.)
	const FName Tag = AmbushTag(QuestId, AmbushId);
	return Served ? FName(FName(*(Tag.ToString() + TEXT(".of"))), Served->Number + 1) : Tag;
}

FName UBSQuestSubsystem::LedTag(FName CreatureId) const
{
	return FName(FName(*(TEXT("led.") + CreatureId.ToString() + TEXT(".of"))), Served ? Served->Number + 1 : 0);
}

bool UBSQuestSubsystem::IsLedHandedIn(const FBSQuestThing& Thing) const
{
	// The quest it was brought home for, and no other that names its kind (an older hunt of the same animals).
	const UBSQuestSession* Session = GetSession();
	const FBSQuestProgress* Progress = Session && Thing.bDelivered ? Session->Progress.Find(Thing.DeliveredFor) : nullptr;
	return Progress && Progress->State == EBSQuestState::Done;
}

void UBSQuestSubsystem::UpdateLedOnServer(UBSQuestServed& For, float DeltaTime)
{
	// A book with no animal out and no ambush is looked at four times a second (nearly every book, nearly always).
	if (!For.bLedOut && Now < For.NextLedLook)
	{
		return;
	}
	For.NextLedLook = Now + 0.25;
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	const UBSNpcSubsystem* People = GetPeople();
	APawn* Hero = Cast<APawn>(For.Hero.Get());
	AController* Player = For.Player.Get();
	// (His body is another player's at this moment, and ServeHero has not heard of it yet: nothing is made for it and
	// nothing that is out is given it. What is out is sent to nobody meanwhile: ABSCreature::IsNetRelevantFor.)
	if (!Hero || !Player || Hero->GetController() != Player || !Creatures || !People)
	{
		return;
	}
	if (For.Led.Num() == 0)
	{
		For.Led = Things.FilterByPredicate([](const FBSQuestThing& Each) { return Each.bCreature; });
	}
	bool bAny = For.AmbushRuns.Num() > 0;
	for (FBSQuestThing& Thing : For.Led)
	{
		const bool bBelongs = CreatureBelongs(Thing.Id);
		if (!bBelongs && !Thing.bCampAdded)
		{
			continue;   // (nearly every animal of nearly every player)
		}
		const FName Tag = LedTag(Thing.Id);
		TArray<ABSCreature*> Bodies;
		Creatures->GetTaggedBodies(Tag, Bodies);
		ABSCreature* Body = Bodies.Num() > 0 ? Bodies[0] : nullptr;
		if (Body && Thing.Creature.Get() != Body && !Thing.bDelivered)
		{
			Thing.bFollowing = false;   // a new body, where it was lost: to be found, or called again
		}
		Thing.Creature = Body;
		if (Body)
		{
			Thing.Pos = Body->GetActorLocation();
			Thing.bGrounded = true;
		}
		const double Away = FVector::Dist2D(Thing.Pos, Hero->GetActorLocation());
		// Handed in, it stays at home until he has gone his way. Given up, it goes at once, at home too: taken again, the
		// quest has him find it where it was lost.
		const bool bStays = Thing.bDelivered && Body && Away <= BSQuestOnlineLocal::LedGoneDistance && IsLedHandedIn(Thing);
		if (!bBelongs && !bStays)
		{
			// Given up, or handed in and he has gone his way: it is where it was lost, for the next time.
			Creatures->RemoveTagged(Tag);
			const FVector2D At = People->DesignToLevel(Thing.DesignPos);
			Thing.Creature = nullptr;
			Thing.Pos = FVector(At.X, At.Y, 0.0);
			Thing.bGrounded = false;
			Thing.bFollowing = false;
			Thing.bDelivered = false;
			Thing.DeliveredFor = NAME_None;
			Thing.bCampAdded = false;
			continue;
		}
		if (bBelongs && Now >= Thing.NextCampTry && !Creatures->HasTagged(Tag) && Away <= Settings->ThingRadius)
		{
			// (No ground found, or no camp made: tried again a second later, whatever else of his keeps this look at
			// every frame. The time is set before the ground is looked for.)
			Thing.NextCampTry = Now + 1.0;
			Thing.bCampAdded = GroundThing(Thing) && Creatures->AddOnceCamp(Thing.Id, Thing.Pos, 50.f, 1, 0, Tag, 0.f, Hero, Player) != INDEX_NONE;
			if (Thing.bCampAdded)
			{
				Thing.NextCampTry = 0.0;
			}
		}
		if (Body)
		{
			Body->SetQuestHero(Hero, Player, Thing.bFollowing || Thing.bDelivered);
		}
		bAny |= Thing.bFollowing;
	}
	if (bAny)
	{
		UpdateFollowers(DeltaTime);
		UpdateAmbushes();
	}
	For.bLedOut = For.AmbushRuns.Num() > 0 || For.Led.ContainsByPredicate([](const FBSQuestThing& Each) { return Each.bCampAdded; });
}

void UBSQuestSubsystem::DropLed(UBSQuestServed& For, const TCHAR* Why)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	TArray<FName> Running;
	For.AmbushRuns.GetKeys(Running);
	for (const FName& QuestId : Running)
	{
		EndAmbushRun(QuestId, Why);
	}
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this);
	for (const FBSQuestThing& Thing : For.Led)
	{
		if (Creatures && Thing.bCampAdded)
		{
			Creatures->RemoveTagged(LedTag(Thing.Id));
		}
	}
	For.Led.Reset();
	For.bLedOut = false;
	For.NextLedLook = 0.0;
}

void UBSQuestSubsystem::HandleFollowerNews(const ABSCreature* Creature, const UBSCombatComponent* Leader, EBSFollowWay Way)
{
	UBSQuestServed* For = ServedFor(Leader);
	if (For && Creature)
	{
		TGuardValue<UBSQuestServed*> Serving(Served, For);
		Tell(EBSQuestWord::LedNews, NAME_None, Creature->GetCreatureId(), static_cast<int32>(Way));
	}
}

bool UBSQuestSubsystem::ServeLed(UBSQuestServed& For, FName CreatureId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const AActor* Hero = For.Hero.Get();
	FBSQuestThing* Thing = For.Led.FindByPredicate([CreatureId](const FBSQuestThing& Each) { return Each.Id == CreatureId; });
	const ABSCreature* Body = Thing ? Thing->Creature.Get() : nullptr;
	if (!Hero || !Body || !Body->GetCombat() || Body->GetCombat()->IsDead())
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	if (!For.Unit.IsValid() || For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	FName QuestId;
	bool bUsable = false;
	const FBSQuestObjectiveSpec* Objective = FindObjectiveFor(*Thing, QuestId, bUsable);
	if (!Objective || !bUsable)
	{
		OutWhy = TEXT("NotWanted");
		return false;
	}
	// (It walks about: as much again as a thing that stands still.)
	const double Slack = 2.0 * BSQuestOnlineLocal::UseSlack;
	if (FVector::Dist2D(Body->GetActorLocation(), Hero->GetActorLocation()) > UseRangeOf(CreatureId) + Slack
		|| FMath::Abs(Body->GetActorLocation().Z - Hero->GetActorLocation().Z) > Settings->UseHeight + Slack)
	{
		OutWhy = TEXT("TooFar");
		return false;
	}
	OutWhy = TEXT("WontCome");
	return UseLed(*Thing, QuestId, *Objective);
}

void UBSQuestSubsystem::FindOwnLed(FBSQuestThing& Thing, const ACharacter* Hero)
{
	// The one it had, while that is his and alive; else a look through the creatures this client was sent.
	ABSCreature* Own = Thing.Creature.Get();
	if (Own && !(Hero && Own->GetQuestHero() == Hero && Own->GetCombat() && !Own->GetCombat()->IsDead()))
	{
		Own = nullptr;
	}
	if (!Own && (CreatureBelongs(Thing.Id) || Thing.Creature.IsValid()))
	{
		for (TActorIterator<ABSCreature> It(GetWorld()); It && !Own; ++It)
		{
			if (It->GetCreatureId() == Thing.Id && Hero && It->GetQuestHero() == Hero && It->GetCombat() && !It->GetCombat()->IsDead())
			{
				Own = *It;
			}
		}
	}
	Thing.Creature = Own;
	if (Own)
	{
		Thing.Pos = Own->GetActorLocation();
		Thing.bGrounded = true;
		Thing.bFollowing = Own->IsQuestLed();
		Thing.PlayerDistance = static_cast<float>(FVector::Dist2D(Thing.Pos, Hero->GetActorLocation()));
	}
}

bool UBSQuestSubsystem::ServeTalk(UBSQuestServed& For, FName NpcId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const int32 Before = For.Words.Num();
	FString Said;   // (his own client says it: it has the same data)
	if (!CountTalk(NpcId, Said))
	{
		// No step of his asks for this person now, or he does not carry what it asks for (his client is told which).
		OutWhy = For.Words.Num() == Before ? TEXT("Nothing") : TEXT("NotCarried");
		return false;
	}
	return true;
}

bool UBSQuestSubsystem::ServeAccept(UBSQuestServed& For, FName QuestId, FName NpcId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	if (!Quest || Quest->Giver.IsNone() || Quest->Giver != NpcId)
	{
		OutWhy = TEXT("WrongPerson");
		return false;
	}
	if (GetQuestState(QuestId) != EBSQuestState::Available)
	{
		OutWhy = TEXT("NotOffered");   // taken or done already, a quest before it not done, his level, or not online yet
		return false;
	}
	if (!StartQuest(*Quest))
	{
		OutWhy = TEXT("LogFull");
		return false;
	}
	return true;
}

bool UBSQuestSubsystem::ServeTurnIn(UBSQuestServed& For, FName QuestId, FName NpcId, FName Reward, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	if (!Quest || Quest->TurnIn.IsNone() || Quest->TurnIn != NpcId)
	{
		OutWhy = TEXT("WrongPerson");
		return false;
	}
	if (GetQuestState(QuestId) != EBSQuestState::ReadyToTurnIn)
	{
		OutWhy = TEXT("NotReady");
		return false;
	}
	int32 Choice = INDEX_NONE;
	FBSQuestRewards Rewards;
	MakeRewards(*Quest, Rewards);
	if (!Reward.IsNone())
	{
		Choice = Rewards.ChooseOne.IndexOfByPredicate([Reward](const FBSQuestItemStack& Each) { return Each.ItemId == Reward; });
		if (Choice == INDEX_NONE)
		{
			OutWhy = TEXT("NoSuchReward");
			return false;
		}
	}
	if (!PayTurnIn(*Quest, NpcId, Choice, false))
	{
		OutWhy = PurseTakes(Rewards.Silver) ? TEXT("NoSuchReward") : TEXT("PurseFull");
		return false;
	}
	Changed();
	return true;
}

bool UBSQuestSubsystem::ServeAbandon(UBSQuestServed& For, FName QuestId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	if (!AbandonQuest(QuestId))
	{
		OutWhy = TEXT("NotInLog");
		return false;
	}
	return true;
}

bool UBSQuestSubsystem::ServeUse(UBSQuestServed& For, FName ObjectId, int32 Point, FString& OutWhy)
{
	using namespace BSQuestOnlineLocal;
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const AActor* Hero = For.Hero.Get();
	const int32 Index = FindThing(ObjectId, Point);
	if (Things.IsValidIndex(Index) && Things[Index].bCreature)
	{
		return ServeLed(For, ObjectId, OutWhy);
	}
	if (!Hero || !Things.IsValidIndex(Index) || Things[Index].Mark != INDEX_NONE || ObjectId == PaddockMount || !GroundThing(Things[Index]))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	if (!For.Unit.IsValid() || For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	// (A copy: what is gone for him is there for everybody else.)
	FBSQuestThing Mine = Things[Index];
	const FName Key = UsedKey(ObjectId, Point);
	Mine.GoneUntil = For.GoneUntil.FindRef(Key);
	FName QuestId;
	bool bUsable = false;
	const FBSQuestObjectiveSpec* Objective = FindObjectiveFor(Mine, QuestId, bUsable);
	const FBSQuestSpec* Quest = Objective ? Data.Find(QuestId) : nullptr;
	const FBSQuestObjectSpec* Object = Data.Objects.Find(ObjectId);
	if (!Quest || !bUsable || !WorksOnline(*Quest) || !Object || Object->bLoot || !IsUsedByKey(*Objective))
	{
		// No open step of his asks for it, or he has used or picked up this one; a chest has its own request, and so have
		// a seat, a guild's book and a mount's choice (online-a-001).
		OutWhy = TEXT("NotWanted");
		return false;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const double Flat = FVector::Dist2D(Mine.Pos, Feet);
	const double Up = Mine.Pos.Z - Feet.Z;
	const bool bNear = Flat <= UseRangeOf(ObjectId) + UseSlack && FMath::Abs(Up) <= Settings->UseHeight + UseSlack;
	// (From beneath as in single player: only what is too high to reach from where he stands, by half a metre either way.)
	const bool bBelow = Settings->UsedFromBelow.Contains(ObjectId) && Up > Settings->UseHeight - 50.0 && Flat <= Settings->UseFromBelowRange + UseSlack;
	if (!bNear && !bBelow)
	{
		OutWhy = TEXT("TooFar");
		return false;
	}
	if (Objective->SightList.Num() > 0)
	{
		// A glass: he looks through it from now (his client opens it with this answer). What he finds in it is asked for
		// sight by sight, and held to this opening (ServeSight).
		For.GlassQuest = QuestId;
		For.GlassObjective = Objective->Id;
		For.GlassObject = ObjectId;
		For.GlassPlace = Mine.Pos;
		For.GlassHero = For.Hero;
		For.GlassLast = Now;
		return true;
	}
	if (Objective->Type == Collect)
	{
		For.GoneUntil.Add(Key, Now + FMath::Max(0.0, RespawnSecondsOf(ObjectId) - RespawnSlack));
		return CountGathered(Mine, QuestId, *Objective);
	}
	if (!CountUsed(Mine, QuestId, *Objective))
	{
		OutWhy = TEXT("NotCarried");
		return false;
	}
	return true;
}

bool UBSQuestSubsystem::IsNearObject(const UBSQuestServed& For, FName ObjectId, FString& OutWhy)
{
	const AActor* Hero = For.Hero.Get();
	if (!Hero || !For.Unit.IsValid() || For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	OutWhy = TEXT("NoThing");
	for (FBSQuestThing& Thing : Things)
	{
		if (Thing.Id != ObjectId || Thing.Mark != INDEX_NONE || !GroundThing(Thing))
		{
			continue;
		}
		if (FVector::Dist2D(Thing.Pos, Feet) <= UseRangeOf(ObjectId) + BSQuestOnlineLocal::UseSlack && FMath::Abs(Thing.Pos.Z - Feet.Z) <= Settings->UseHeight + BSQuestOnlineLocal::UseSlack)
		{
			return true;
		}
		OutWhy = TEXT("TooFar");
	}
	return false;
}

void UBSQuestSubsystem::CloseGlass(UBSQuestServed& For)
{
	For.GlassQuest = NAME_None;
	For.GlassObjective = NAME_None;
	For.GlassObject = NAME_None;
	For.GlassHero = nullptr;
}

bool UBSQuestSubsystem::IsAtGlass(const UBSQuestServed& For) const
{
	// The opening is this body's, at this glass: another body of his, a step away or his death shuts it (TickServer
	// looks every tick, so an opening never outlives a walk away and back).
	const AActor* Hero = For.Hero.Get();
	if (For.GlassQuest.IsNone() || !Hero || For.GlassHero.Get() != Hero || !For.Unit.IsValid() || For.Unit->IsDead())
	{
		return false;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	return FVector::Dist2D(For.GlassPlace, Feet) <= UseRangeOf(For.GlassObject) + BSQuestOnlineLocal::UseSlack
		&& FMath::Abs(For.GlassPlace.Z - Feet.Z) <= Settings->UseHeight + BSQuestOnlineLocal::UseSlack;
}

bool UBSQuestSubsystem::ServeSight(UBSQuestServed& For, FName QuestId, FName ObjectiveId, FName SightId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	const FBSQuestObjectiveSpec* Objective = Quest && WorksOnline(*Quest) ? Data.FindObjective(*Quest, ObjectiveId) : nullptr;
	if (!Objective || IsSightFound(QuestId, ObjectiveId, SightId))
	{
		OutWhy = TEXT("NotWanted");
		return false;
	}
	if (!IsNearObject(For, Objective->TargetId, OutWhy))
	{
		// (Far from the glass this request names. The one he has open is shut only if he is not at that one: a request
		// that names another glass, far away, must not shut it. The judge's third read.)
		if (!IsAtGlass(For))
		{
			CloseGlass(For);
		}
		return false;
	}
	if (For.GlassQuest != QuestId || For.GlassObjective != ObjectiveId || !IsAtGlass(For))
	{
		OutWhy = TEXT("NotLooking");   // he has not opened this glass (a use of it, taken here), or left it since
		return false;
	}
	// The lens holds one sight at a time, each for its own time, before it counts: a sight is taken no sooner than that
	// time after the glass was opened or the sight before it was counted (one long wait is one hold, not three). Where
	// his camera looks only his own client knows; the server holds him to the body, the place, the opening and the time.
	if (Now - For.GlassLast < static_cast<double>(UBSSpyglassSettings::Get()->HoldSeconds) - BSQuestOnlineLocal::SightSlack)
	{
		OutWhy = TEXT("TooSoon");
		return false;
	}
	OutWhy = TEXT("NotWanted");   // (its step is not open, or the glass has no such sight)
	if (!CountSight(QuestId, ObjectiveId, SightId))
	{
		return false;
	}
	For.GlassLast = Now;
	return true;
}

bool UBSQuestSubsystem::ServeGive(UBSQuestServed& For, FName QuestId, FName NpcId, FName ItemId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	const EBSQuestState State = Quest && WorksOnline(*Quest) ? GetQuestState(QuestId) : EBSQuestState::Unavailable;
	const UBSQuestSession* Session = GetSession();
	const FBSQuestProgress* Progress = Session ? Session->Progress.Find(QuestId) : nullptr;
	// With the offer it is the first step's; later the step's he is at.
	const int32 Step = Progress ? Progress->Step : 0;
	const bool bMay = State == EBSQuestState::Active || (State == EBSQuestState::Available && Quest->Giver == NpcId);
	// The open objective of that person that takes this thing (a step may ask him for two things, each its own
	// objective). With none that takes it: one of his that is still open, so that the refusal names what he asks for.
	const FBSQuestObjectiveSpec* Objective = nullptr;
	bool bTakes = false;
	for (int32 Index = 0; bMay && !bTakes && Quest->Steps.IsValidIndex(Step) && Index < Quest->Steps[Step].Objectives.Num(); ++Index)
	{
		const FBSQuestObjectiveSpec& Each = Quest->Steps[Step].Objectives[Index];
		if (Each.Type != BSQuestOnlineLocal::Give || Each.TargetId != NpcId)
		{
			continue;
		}
		if (Progress && Progress->Counts.FindRef(Each.Id) >= Each.Count)
		{
			continue;   // (met already: it takes nothing more, and is nobody's fallback)
		}
		TArray<FBSQuestItemStack> Options;
		FindGiveOptions(Each, Options);
		bTakes = Options.ContainsByPredicate([ItemId](const FBSQuestItemStack& Stack) { return Stack.ItemId == ItemId; });
		if (bTakes || !Objective)
		{
			Objective = &Each;
		}
	}
	if (!Objective)
	{
		OutWhy = TEXT("NotWanted");
		return false;
	}
	OutWhy = TEXT("NotCarried");
	return GiveTo(*Quest, *Objective, NpcId, ItemId);
}

bool UBSQuestSubsystem::ServeLoot(UBSQuestServed& For, FName QuestId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	const UBSQuestSession* Session = GetSession();
	const FBSQuestProgress* Progress = Quest && WorksOnline(*Quest) && Session ? Session->Progress.Find(QuestId) : nullptr;
	// Its chest: the one objective of the last step, counted once (WorksOnline), and that step is his now, so taking all
	// makes the quest ready and pays it in this one call. A chest counted and not paid (ready: nothing of today's rules
	// leaves it so) is paid without being counted again, as single player's window does.
	const bool bUnderWay = Progress && Progress->State == EBSQuestState::Active && Progress->Step == Quest->Steps.Num() - 1;
	const bool bCounted = Progress && Progress->State == EBSQuestState::ReadyToTurnIn;
	const FBSQuestObjectiveSpec* Objective = (bUnderWay || bCounted) && Quest->Steps.Last().Objectives.Num() == 1 ? &Quest->Steps.Last().Objectives[0] : nullptr;
	const FBSQuestObjectSpec* Chest = Objective ? Data.Objects.Find(Objective->TargetId) : nullptr;
	if (!Chest || !Chest->bLoot)
	{
		OutWhy = TEXT("NotWanted");
		return false;
	}
	if (!IsNearObject(For, Objective->TargetId, OutWhy))
	{
		return false;
	}
	// Before anything is counted, all that the hand-in would refuse (the judge's read of 7 Dec: a chest counted and
	// not paid could never be opened again): the thing of its rewards made for his class, and room in his purse.
	// (A chest holds no choice: what it has for his class is among the rest, as in single player's window.)
	FBSQuestRewards Rewards;
	MakeRewards(*Quest, Rewards);
	if (Rewards.ChooseOne.Num() > 0 && !Rewards.ChooseOne.IsValidIndex(Rewards.SuggestedChoice))
	{
		OutWhy = TEXT("NoSuchReward");
		return false;
	}
	if (!PurseTakes(Rewards.Silver))
	{
		Tell(EBSQuestWord::PurseFull, QuestId);
		OutWhy = TEXT("PurseFull");
		return false;
	}
	const FBSQuestProgress Before = *Progress;
	const int32 WordsBefore = For.Words.Num();
	if (bUnderWay)
	{
		Advance(QuestId, Objective->Id, 1);
	}
	const int32 WordsCounted = For.Words.Num();
	OutWhy = TEXT("NotReady");
	const bool bPaid = PayTurnIn(*Quest, NAME_None, INDEX_NONE, true);
	if (!bPaid)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Quests: %s: its chest was counted and the quest not paid, though all it checks was checked before%s"), *QuestId.ToString(),
			bUnderWay ? TEXT(": the count is taken back") : TEXT(""));
		// (Never left counted and not paid: with its objective met the F key opens no chest, online or in single player,
		// so only a window still open could ask again. The count is taken back, and the chest is to be opened as before.)
		UBSQuestSession* Book = bUnderWay ? GetSession() : nullptr;
		if (FBSQuestProgress* Mine = Book ? Book->Progress.Find(QuestId) : nullptr)
		{
			*Mine = Before;
			// (What the count said, "counted" and "ready", goes with it: nothing was sent yet, for his client is told at
			// his hero's next tick. What the payment said in refusing stays.)
			For.Words.RemoveAt(WordsBefore, WordsCounted - WordsBefore);
		}
	}
	Changed();
	return bPaid;
}

EBSQuestState UBSQuestSubsystem::GetQuestStateFor(const AActor* Hero, FName QuestId)
{
	UBSQuestServed* Found = FindServed(Hero);
	if (!Found)
	{
		// (On a server a hero without a book has done nothing; elsewhere the one book is the player's.)
		return FBSNet::IsDedicatedServer(GetWorld()) ? EBSQuestState::Unavailable : GetQuestState(QuestId);
	}
	TGuardValue<UBSQuestServed*> Serving(Served, Found);
	return GetQuestState(QuestId);
}

void UBSQuestSubsystem::PlaceThingsOnline()
{
	const UBSNpcSubsystem* People = GetPeople();
	if (People && People->IsRunning() && ThingsSerial != People->GetFrameSerial())
	{
		RebuildThings();
	}
}

bool UBSQuestSubsystem::ServeDone(UBSQuestServed& For, FName QuestId)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	return CheatMarkDone(QuestId);
}

bool UBSQuestSubsystem::ServeBringLed(UBSQuestServed& For, FName CreatureId)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const ACharacter* Hero = LeadHero();
	return Hero && CheatMoveLed(CreatureId, Hero->GetActorLocation() + Hero->GetActorRightVector() * 150.0 - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight()));
}

bool UBSQuestSubsystem::ServeCount(UBSQuestServed& For, FName QuestId, FName ObjectiveId, int32 Amount)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	return CheatCount(QuestId, ObjectiveId, Amount);
}

// ------------------------------------------------------------------------------------------------ a joined client

void UBSQuestSubsystem::TickJoined()
{
	const UWorld* World = GetWorld();
	UBSNpcSubsystem* People = GetPeople();
	if (!bSeamsBound && People && EnsureData())
	{
		// The people ask the quests as in single player: what they open with, their marks, whom the talk key takes first.
		// (Not a told piece: those quests are not online yet.)
		bSeamsBound = true;
		People->OpeningLine.BindUObject(this, &UBSQuestSubsystem::HandleOpeningLine);
		People->MarkerQuery.BindUObject(this, &UBSQuestSubsystem::GetNpcMarker);
		People->WantedQuery.BindUObject(this, &UBSQuestSubsystem::IsNpcWanted);
		People->OnTalkStarted.AddDynamic(this, &UBSQuestSubsystem::HandleTalkStarted);
		People->OnTalkEnded.AddDynamic(this, &UBSQuestSubsystem::HandleTalkEnded);
		People->KeyOverride.BindUObject(this, &UBSQuestSubsystem::HandleUseKey);
		People->WorldClick.BindUObject(this, &UBSQuestSubsystem::HandleWorldClick);
	}
	// A chest's or a sight's request whose answer never came (the server had no book for his body at that moment): after
	// a while it holds nothing back. The chest may be asked again, and the sight is to be held in the lens again.
	if (LootAsk != 0 && Now - LootAskAt > BSQuestOnlineLocal::AnswerPatience)
	{
		LootAsk = 0;
	}
	for (auto It = AskedSights.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().At > BSQuestOnlineLocal::AnswerPatience)
		{
			const FAskedSight Lost = It.Value();
			It.RemoveCurrent();
			UnfindSight(Lost);
		}
	}
	// The things his quests ask for, near him, once the server's book is here.
	PlaceThingsOnline();
	if (JoinedBook && People && bWorldStatesPending)
	{
		bWorldStatesPending = false;   // (people started again begin with the design's states)
		ApplyWorldStates(true);
	}
	if (JoinedBook && Now >= NextThings)
	{
		NextThings = Now + 0.25;
		UpdateThings();
	}
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && HookedController.Get() != Controller)
	{
		HookInput(Controller);
	}
	// The line his own call says while he may not ride yet (single player's: UpdateRiding). Whether he may, and which
	// mount is his, the server sends with his hero (UBSNetHeroComponent's RideRight).
	const APawn* Body = Controller ? Controller->GetPawn() : nullptr;
	UBSMountComponent* Mount = Body ? Body->FindComponentByClass<UBSMountComponent>() : nullptr;   // a component, no Cast
	if (Mount && Settings && Mount->GetNotYetText() != Settings->NoMountYetText)
	{
		Mount->SetPlayerRiding(Mount->MayPlayerRide(), Mount->GetChosenOwnMount(), Settings->NoMountYetText);
	}
	// The marks over the people: a level gained opens a quest without any word of the quests'.
	if (People && People->IsRunning() && Now >= NextMarkers)
	{
		NextMarkers = Now + Settings->MarkerSeconds;
		People->RefreshMarkers();
		if (JoinedBook)
		{
			UpdateQuestStaging();   // (the wounded man lies until this player has helped him)
		}
	}
}

bool UBSQuestSubsystem::ShowServerBook(TFunctionRef<void(UBSQuestSession&)> Fill, const TArray<FBSQuestWord>& Words)
{
	const UWorld* World = GetWorld();
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	if (!Instance || !Settings || !FBSNet::IsJoinedClient(World) || !EnsureData())
	{
		return false;
	}
	if (!JoinedBook)
	{
		JoinedBook = NewObject<UBSQuestSession>(Instance);
	}
	UBSQuestSession* Mine = JoinedBook;
	Fill(*Mine);
	// (A sight the server counted is found in the open lens, whatever became of its answer: one whose mark was taken
	// back because the book's news was late has it again with that news. The judge's third read.)
	if (UBSSpyglassSubsystem* Glass = UBSSpyglassSubsystem::Get(this))
	{
		Glass->TakeFound();
	}
	ApplyWorldStates(true);   // what he changed in the world, for him alone: what the people say, the beacon's fire
	NeededFrame = 0;   // (the marks' list of this frame was the older book's)
	NextThings = 0.0;
	for (const FBSQuestWord& Word : Words)
	{
		if (Word.Word == EBSQuestWord::Counted)
		{
			if (FBSQuestProgress* Progress = Mine->Progress.Find(Word.Quest))
			{
				Progress->ChangedAt.Add(Word.Thing, static_cast<float>(Now));   // the tracker's line flashes
			}
		}
	}
	// The window he has open may be of a quest that is not so any more (a hand-in given up, an offer taken elsewhere).
	if (Dialog.Kind != EBSQuestDialogKind::None)
	{
		const EBSQuestState State = GetQuestState(Dialog.QuestId);
		// (A chest's window is a hand-in's kind, open while its quest is under way: news of anything else leaves it open,
		// and the news that the quest is done closes it.)
		const bool bStill = Dialog.Kind == EBSQuestDialogKind::Offer ? State == EBSQuestState::Available
			: Dialog.bLoot ? State == EBSQuestState::Active || State == EBSQuestState::ReadyToTurnIn
			: Dialog.Kind == EBSQuestDialogKind::TurnIn ? State == EBSQuestState::ReadyToTurnIn : State == EBSQuestState::Active;
		if (!bStill)
		{
			EndDialog();
		}
	}
	Changed();
	for (const FBSQuestWord& Word : Words)
	{
		ShowWord(Word);
	}
	return true;
}

bool UBSQuestSubsystem::OpenTalkOnline(FName NpcId, FString& OutText)
{
	const UBSQuestSession* Session = GetSession();
	AskedNpc = NAME_None;
	// What this talk counts: the server counts it. The person says the step's words at once, as in single player.
	bool bAsk = false;
	/** Something goes from hand to hand with it. */
	bool bHands = false;
	FString Said;
	const FBSQuestSpec* Completes = nullptr;
	for (const FName& QuestId : Session->AcceptOrder)
	{
		const FBSQuestSpec* Quest = Data.Find(QuestId);
		const FBSQuestProgress* Progress = Session->Progress.Find(QuestId);
		if (!Quest || !Progress)
		{
			continue;
		}
		TArray<const FBSQuestObjectiveSpec*> Open;
		GetOpenObjectives(*Quest, *Progress, Open);
		for (const FBSQuestObjectiveSpec* Objective : Open)
		{
			if (!ObjectiveIsPerson(*Objective, NpcId))
			{
				continue;
			}
			bAsk = true;
			const bool bCarried = Objective->Type != BSQuestOnlineLocal::Deliver || Objective->Item.IsNone() || GetItemCount(Objective->Item) > 0;
			bHands |= bCarried && ((Objective->Type == BSQuestOnlineLocal::Deliver && !Objective->Item.IsNone()) || !Objective->Gives.IsNone());
			if (bCarried && Said.IsEmpty())
			{
				Said = Objective->Say;
			}
		}
		if (!Completes && Quest->TurnIn == NpcId && TalkCompletes(*Quest, *Progress, NpcId))
		{
			Completes = Quest;
		}
	}
	const FBSQuestSpec* Ready = FindTurnIn(NpcId);
	if (bAsk)
	{
		FBSNetRequests::Send(GetWorld(), TEXT("quest.talk"), FBSNetArgs().AddName(NpcId).AddInt(++LastAsk));
		if (bHands)
		{
			HandTo(NpcId);
		}
		if (!Ready)
		{
			// What follows the count opens with the server's answer (HearAnswer): the hand-in this talk brings about, whose
			// thanks are said now, or after no words of a step, what the person offers next.
			AskedNpc = NpcId;
			AskedNo = LastAsk;
			AskedThanked = Completes ? Completes->Id : NAME_None;
			bAskedSaid = !Completes && !Said.IsEmpty();
			OutText = Completes ? CompletionTextOf(*Completes) : Said;
			TalkCountedNpc = NpcId;
			return !OutText.IsEmpty();
		}
	}
	if (Ready)
	{
		OutText = CompletionTextOf(*Ready);
		OpenDialog(EBSQuestDialogKind::TurnIn, *Ready, NpcId, OutText);
		return !OutText.IsEmpty();
	}
	return OpenWithBook(NpcId, OutText);
}

bool UBSQuestSubsystem::AskUse(FBSQuestThing& Thing, const FBSQuestObjectiveSpec& Objective)
{
	if (!FBSNetRequests::CanSend(GetWorld()) || !FBSNetRequests::Send(GetWorld(), TEXT("quest.use"), FBSNetArgs().AddName(Thing.Id).AddInt(Thing.Point).AddInt(++LastAsk)))
	{
		return false;
	}
	if (Objective.Type == BSQuestOnlineLocal::Collect)
	{
		Thing.Asked = LastAsk;
		Thing.GoneUntil = Now + RespawnSecondsOf(Thing.Id);   // (back at once if the server refuses: HearUse)
		TakeAway(Thing);
	}
	return true;
}

void UBSQuestSubsystem::HearUse(FName ObjectId, int32 Point, bool bDone, int32 Ask)
{
	const int32 Index = FindThing(ObjectId, Point);
	if (Things.IsValidIndex(Index) && Ask != 0 && Things[Index].Asked == Ask)
	{
		// (Only the refusal of the press that hid it shows it again: a late answer to an earlier one changes nothing.)
		if (!bDone)
		{
			Things[Index].GoneUntil = -1.e9;
			if (IsHandOnWayTo(ObjectId, Point) && HandsHold.Taken.IsValid() && !Things[Index].Actor.IsValid())
			{
				Things[Index].Actor = HandsHold.Taken;   // (his hand was not there yet: it simply stays)
				HandsHold.Taken = nullptr;
			}
		}
		Things[Index].Asked = 0;
	}
	NextThings = 0.0;
	if (bDone)
	{
		const FBSQuestFire* Fire = Settings->FindFire(ObjectId);
		if (Fire && !Fire->Line.IsEmpty())
		{
			Post(Fire->Line);
		}
		UBSStableSubsystem* Stable = Things.IsValidIndex(Index) && Things[Index].Animal != INDEX_NONE ? UBSStableSubsystem::Get(this) : nullptr;
		const APlayerController* Controller = Stable ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (ACharacter* Hero = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr)
		{
			Stable->Feed(Things[Index].Animal, Hero);
		}
		// A glass: the camera goes into it now, and the server counts what he finds from this opening.
		FName QuestId;
		bool bUsable = false;
		const FBSQuestObjectiveSpec* Objective = Things.IsValidIndex(Index) ? FindObjectiveFor(Things[Index], QuestId, bUsable) : nullptr;
		if (Objective && Objective->SightList.Num() > 0)
		{
			OpenGlass(Things[Index], QuestId, Objective->Id);
			return;
		}
		OnThingUsed.Broadcast(ObjectId, Point);
	}
}

void UBSQuestSubsystem::UnfindSight(const FAskedSight& Asked)
{
	// (The book came before this answer: a second ask of a sight the server has counted is refused too, and stays found.)
	UBSSpyglassSubsystem* Glass = UBSSpyglassSubsystem::Get(this);
	if (Glass && Asked.Opening == GlassOpening && !IsSightFound(Asked.Quest, Asked.Objective, Asked.Sight))
	{
		Glass->Unfind(Asked.Quest, Asked.Objective, Asked.Sight);
	}
}

void UBSQuestSubsystem::HearAnswer(FName NpcId, bool bDone, int32 Ask)
{
	// A chest's "take all" and a glass's sight have their own answers, each by its number.
	if (Ask != 0 && Ask == LootAsk)
	{
		LootAsk = 0;   // (done: the book's news closed its window. Refused: the window is there to press again.)
		return;
	}
	if (const FAskedSight* Found = AskedSights.Find(Ask))
	{
		const FAskedSight Asked = *Found;
		AskedSights.Remove(Ask);
		if (!bDone)
		{
			UnfindSight(Asked);   // not counted (he stepped away, or it came too soon): to be held in the lens again
		}
		return;
	}
	if (NpcId.IsNone() || AskedNpc != NpcId || AskedNo != Ask)
	{
		return;   // he has gone on to somebody else, or it answers what he asked before
	}
	const FName Thanked = AskedThanked;
	const bool bSaid = bAskedSaid;
	AskedNpc = NAME_None;
	AskedThanked = NAME_None;
	bAskedSaid = false;
	// A hand-in that is ready opens; after a step's own words no new offer does (as in single player).
	if (bDone && Dialog.Kind == EBSQuestDialogKind::None && (!bSaid || FindTurnIn(NpcId)))
	{
		OpenNextDialog(NpcId, Thanked);
	}
}
