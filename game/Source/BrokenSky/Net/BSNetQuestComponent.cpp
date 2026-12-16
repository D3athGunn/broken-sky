// A hero's quests online (stage 3, part 3; task online-003): his requests on the server, and what his own client is told.
// The rules run in Quests/BSQuestOnline.cpp.

#include "BSNetQuestComponent.h"
#include "BSNet.h"
#include "BSHeroPawn.h"
#include "BSNetBag.h"
#include "BSNetRequests.h"
#include "BSQuestSettings.h"
#include "BrokenSky.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace BSNetQuestLocal
{
	const FName KindTalk(TEXT("quest.talk"));
	const FName KindAccept(TEXT("quest.accept"));
	const FName KindTurnIn(TEXT("quest.turnin"));
	const FName KindAbandon(TEXT("quest.abandon"));
	const FName KindUse(TEXT("quest.use"));
	const FName KindBook(TEXT("quest.book"));
	const FName KindSight(TEXT("quest.sight"));
	const FName KindGive(TEXT("quest.give"));
	const FName KindLoot(TEXT("quest.loot"));
	// The last kinds of quest (online-a-001, lane light): their rules are in Quests/BSQuestOnlineKinds.cpp and each
	// kind's own file. Every one of these requests carries its number as its first whole number.
	const FName KindSit(TEXT("quest.sit"));
	const FName KindHeard(TEXT("quest.heard"));
	const FName KindStand(TEXT("quest.stand"));
	const FName KindOwn(TEXT("quest.own"));
	const FName KindGuild(TEXT("quest.guild"));
	const FName KindMount(TEXT("quest.mount"));
	const FName KindChoose(TEXT("quest.choose"));
	const FName KindShell(TEXT("quest.shell"));
	// A village's board (online-h, lane light): each hero's own notices; the rule is in Quests/BSQuestBoard.cpp.
	const FName KindBoard(TEXT("quest.board"));

	/** What every request needs: his quests here. */
	bool Take(FName Kind, APawn* Hero, UBSNetQuestComponent*& OutPart, UBSQuestServed*& OutServed, UBSQuestSubsystem*& OutQuests)
	{
		OutPart = UBSNetQuestComponent::Of(Hero);
		OutServed = OutPart ? OutPart->GetServed() : nullptr;
		OutQuests = UBSQuestSubsystem::Get(Hero);
		if (!OutServed || !OutQuests || !UBSQuestSettings::Get()->bEnabled || OutServed->Player.Get() != Hero->GetController() || !OutServed->Unit.IsValid() || !OutServed->Bag.IsValid())
		{
			// (His client asks only once the server's first word of his book has come, so this is no honest player's.)
			FBSNetRequests::Count(TEXT("quest.no_book"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetQuests: %s from %s, who has no quest book here: not taken"), *Kind.ToString(), *GetNameSafe(Hero));
			return false;
		}
		return true;
	}

	/** The end of every request: counted, for him too, and a refusal written down. */
	bool End(FName Kind, const APawn* Hero, bool bDone, const FString& Why, FName About)
	{
		if (bDone)
		{
			FBSNetRequests::CountFor(*FString::Printf(TEXT("%s_done"), *Kind.ToString()), Hero);
			return true;
		}
		FBSNetRequests::CountFor(TEXT("quest.refused"), Hero);
		FBSNetRequests::CountFor(*FString::Printf(TEXT("quest.refused_%s"), *Why), Hero);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetQuests: %s's %s (%s) is refused: %s"), *GetNameSafe(Hero), *Kind.ToString(), *About.ToString(), *Why);
		return false;
	}

	/** The person is there, he is alive, and the person is within his reach by the server's places. */
	bool IsPersonInReach(const APawn* Hero, FName NpcId, FString& OutWhy)
	{
		const EBSItemResult Near = FBSNetBag::CheckPerson(Hero, NpcId, EBSItemResult::Empty);
		OutWhy = Near == EBSItemResult::Empty ? FString(TEXT("NoPerson")) : FBSNetBag::ResultWord(Near);
		return Near == EBSItemResult::Done;
	}

	const TCHAR* StateLetter(EBSQuestState State)
	{
		return State == EBSQuestState::Active ? TEXT("a") : State == EBSQuestState::ReadyToTurnIn ? TEXT("r") : State == EBSQuestState::Done ? TEXT("d") : TEXT("x");
	}

	FBSNetQuestRow MakeRow(FName QuestId, const FBSQuestProgress& Progress)
	{
		FBSNetQuestRow Row;
		Row.Quest = QuestId;
		Row.State = Progress.State;
		Row.Step = Progress.Step;
		for (const TPair<FName, int32>& Count : Progress.Counts)
		{
			Row.Counts.Add({ Count.Key, Count.Value });
		}
		Row.Sights = Progress.Sights.Array();
		return Row;
	}

	bool IsSame(const FBSNetQuestRow& A, const FBSNetQuestRow& B)
	{
		// (Sights are only ever added while a quest is in the book, so their number tells.)
		if (A.State != B.State || A.Step != B.Step || A.Counts.Num() != B.Counts.Num() || A.Sights.Num() != B.Sights.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Counts.Num(); ++Index)
		{
			if (A.Counts[Index].Objective != B.Counts[Index].Objective || A.Counts[Index].Count != B.Counts[Index].Count)
			{
				return false;
			}
		}
		return true;
	}
}

UBSNetQuestComponent::UBSNetQuestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UBSNetQuestComponent* UBSNetQuestComponent::Of(const AActor* Hero)
{
	return Hero ? Hero->FindComponentByClass<UBSNetQuestComponent>() : nullptr;
}

void UBSNetQuestComponent::BeginPlay()
{
	Super::BeginPlay();
	if (FBSNet::IsSinglePlayer(GetWorld()))
	{
		SetComponentTickEnabled(false);   // single player: the quests are the player's own, as they always were
		return;
	}
	if (FBSNet::IsClientsOwnActor(GetOwner()))
	{
		// A person's body this client made for itself (BSNet.h, IsClientsOwnActor): nothing of it is sent or heard.
		SetComponentTickEnabled(false);
		FBSNetRequests::Count(TEXT("heard.own_body_part_off"));
		return;
	}
	RegisterOnce();
}

UBSQuestServed* UBSNetQuestComponent::GetServed() const
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	return Quests ? Quests->FindServed(GetOwner()) : nullptr;
}

void UBSNetQuestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Hero = Cast<APawn>(GetOwner());
	if (FBSNet::IsDedicatedServer(GetWorld()))
	{
		// (A hero nobody plays from afar has no book.)
		const APlayerController* Player = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
		if (!Player || !Player->GetNetConnection())
		{
			return;
		}
		const double Now = GetWorld()->GetTimeSeconds();
		if (!Mine.IsValid() || Mine->Player.Get() != Player || Now >= NextLook)
		{
			UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
			Mine = Quests ? Quests->ServeHero(GetOwner()) : nullptr;
			NextLook = Now + 0.5;
		}
		UBSQuestServed* Served = Mine.Get();
		if (Served && (Served->bChanged || Served->Words.Num() > 0 || Told.Get() != Player || Served->Teller.Get() != this))
		{
			TellClient(*Served);
		}
	}
	else
	{
		// Once for each copy of his hero this client makes: what an older copy was told went with it.
		if (!bAskedBook && Hero && FBSNet::IsOwnHeroOnClient(Hero) && Hero->IsLocallyControlled() && FBSNetRequests::CanSend(GetWorld()))
		{
			bAskedBook = FBSNetRequests::Send(GetWorld(), BSNetQuestLocal::KindBook, FBSNetArgs());
		}
		if (Waiting.Num() > 0)
		{
			ShowWaiting();
		}
	}
}

void UBSNetQuestComponent::Answer(FName NpcId, bool bDone, int32 Ask)
{
	if (UBSQuestServed* Served = GetServed())
	{
		FBSQuestWord Word;
		Word.Word = EBSQuestWord::Answered;
		Word.Thing = NpcId;
		Word.Count = bDone ? 1 : 0;
		Word.Ask = Ask;
		Served->Words.Add(Word);
	}
}

void UBSNetQuestComponent::TellWhy(const FString& Why)
{
	UBSQuestServed* Served = Why == TEXT("TooFar") || Why == TEXT("Dead") ? GetServed() : nullptr;
	if (Served)
	{
		FBSQuestWord Word;
		Word.Word = EBSQuestWord::Refused;
		Word.Thing = FName(*Why);
		Served->Words.Add(Word);
	}
}

void UBSNetQuestComponent::AnswerUse(FName ObjectId, int32 Point, bool bDone, int32 Ask)
{
	if (UBSQuestServed* Served = GetServed())
	{
		FBSQuestWord Word;
		Word.Word = bDone ? EBSQuestWord::ThingUsed : EBSQuestWord::ThingRefused;
		Word.Thing = ObjectId;
		Word.Count = Point;
		Word.Ask = Ask;
		Served->Words.Add(Word);
	}
}

void UBSNetQuestComponent::TellClient(UBSQuestServed& Served)
{
	using namespace BSNetQuestLocal;
	const APawn* Hero = Cast<APawn>(GetOwner());
	const AController* Player = Hero ? Hero->GetController() : nullptr;
	if (!Player || !Served.Book)
	{
		return;
	}
	FBSNetQuestNews News;
	// The whole book to a player this component has not told, and after another body of his told him.
	News.bWhole = Told.Get() != Player || Served.Teller.Get() != this;
	if (News.bWhole)
	{
		ToldRows.Reset();
		Told = Player;
		Served.Teller = this;
	}
	for (const TPair<FName, FBSQuestProgress>& Each : Served.Book->Progress)
	{
		const FBSNetQuestRow Row = MakeRow(Each.Key, Each.Value);
		const FBSNetQuestRow* Before = ToldRows.Find(Each.Key);
		if (!Before || !IsSame(*Before, Row))
		{
			News.Rows.Add(Row);
			ToldRows.Add(Each.Key, Row);
		}
	}
	for (auto It = ToldRows.CreateIterator(); It; ++It)
	{
		if (!Served.Book->Progress.Contains(It.Key()))
		{
			FBSNetQuestRow& Gone = News.Rows.AddDefaulted_GetRef();
			Gone.Quest = It.Key();
			Gone.bGone = true;
			It.RemoveCurrent();
		}
	}
	News.Order = Served.Book->AcceptOrder;
	News.Titles = Served.Book->Titles;
	News.Unlocks = Served.Book->Unlocks;
	News.UsedPoints = Served.Book->UsedPoints.Array();
	News.Words = MoveTemp(Served.Words);
	Served.Words.Reset();
	Served.bChanged = false;
	ClientNews(News);
}

void UBSNetQuestComponent::ClientNews_Implementation(const FBSNetQuestNews& News)
{
	Waiting.Add(News);
	ShowWaiting();
}

void UBSNetQuestComponent::ShowWaiting()
{
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	const APawn* Hero = Cast<APawn>(GetOwner());
	if (!Quests || !Hero || !FBSNet::IsOwnHeroOnClient(Hero) || !Hero->IsLocallyControlled())
	{
		return;   // (his controller comes to this machine apart from his hero: shown when both are here)
	}
	while (Waiting.Num() > 0)
	{
		const FBSNetQuestNews News = Waiting[0];
		const bool bShown = Quests->ShowServerBook([&News](UBSQuestSession& Book)
		{
			if (News.bWhole)
			{
				Book.Reset();
			}
			for (const FBSNetQuestRow& Row : News.Rows)
			{
				if (Row.bGone)
				{
					Book.Progress.Remove(Row.Quest);
					continue;
				}
				FBSQuestProgress& Progress = Book.Progress.FindOrAdd(Row.Quest);
				Progress.State = Row.State;
				Progress.Step = Row.Step;
				Progress.Counts.Reset();
				for (const FBSNetQuestCount& Count : Row.Counts)
				{
					Progress.Counts.Add(Count.Objective, Count.Count);
				}
				Progress.Sights = TSet<FName>(Row.Sights);
			}
			Book.AcceptOrder = News.Order;
			Book.Titles = News.Titles;
			Book.Unlocks = News.Unlocks;
			Book.UsedPoints = TSet<FName>(News.UsedPoints);
		}, News.Words);
		if (!bShown)
		{
			return;   // (nothing of it was taken: the next frame asks again, in the server's order)
		}
		Waiting.RemoveAt(0);
	}
}

FString UBSNetQuestComponent::DescribeState() const
{
	using namespace BSNetQuestLocal;
	const APawn* Hero = Cast<APawn>(GetOwner());
	const bool bServer = FBSNet::IsDedicatedServer(GetWorld());
	if (!bServer && !(Hero && FBSNet::IsOwnHeroOnClient(Hero)))
	{
		return TEXT("quests=na qlog=na");
	}
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	const UBSQuestServed* Served = bServer ? GetServed() : nullptr;
	const UBSQuestSession* Book = bServer ? (Served ? Served->Book.Get() : nullptr) : (Quests ? Quests->GetShownBook() : nullptr);
	if (!Book)
	{
		return TEXT("quests=wait qlog=wait");
	}
	TArray<FName> Ids;
	Book->Progress.GetKeys(Ids);
	Ids.Sort(FNameLexicalLess());
	TArray<FString> Parts;
	for (const FName& Id : Ids)
	{
		const FBSQuestProgress& Progress = Book->Progress[Id];
		TArray<FName> Objectives;
		Progress.Counts.GetKeys(Objectives);
		Objectives.Sort(FNameLexicalLess());
		TArray<FString> Counts;
		for (const FName& Objective : Objectives)
		{
			Counts.Add(FString::Printf(TEXT("%s.%d"), *Objective.ToString(), Progress.Counts[Objective]));
		}
		Parts.Add(FString::Printf(TEXT("%s:%s:%d:%s"), *Id.ToString(), StateLetter(Progress.State), Progress.Step, Counts.Num() > 0 ? *FString::Join(Counts, TEXT("+")) : TEXT("-")));
	}
	TArray<FString> Log;
	for (const FName& Id : Book->AcceptOrder)
	{
		Log.Add(Id.ToString());
	}
	return FString::Printf(TEXT("quests=%s qlog=%s"), Parts.Num() > 0 ? *FString::Join(Parts, TEXT(",")) : TEXT("none"), Log.Num() > 0 ? *FString::Join(Log, TEXT(",")) : TEXT("none"));
}

void UBSNetQuestComponent::RegisterOnce()
{
	using namespace BSNetQuestLocal;
	static bool bHandled = false;
	if (bHandled)
	{
		return;
	}
	bHandled = true;

	FBSNetRequests::MayCount({ TEXT("quest.no_book") });
	FBSNetRequests::MayCountForHero({ TEXT("quest.talk_done"), TEXT("quest.accept_done"), TEXT("quest.turnin_done"), TEXT("quest.abandon_done"), TEXT("quest.use_done"), TEXT("quest.sight_done"), TEXT("quest.give_done"), TEXT("quest.loot_done"), TEXT("quest.refused"), TEXT("quest.refused_PurseFull"), TEXT("quest.refused_WontCome"), TEXT("quest.refused_NotLooking"), TEXT("quest.refused_TooSoon"),
		TEXT("quest.refused_NoPerson"), TEXT("quest.refused_Dead"), TEXT("quest.refused_TooFar"), TEXT("quest.refused_Nothing"), TEXT("quest.refused_WrongPerson"),
		TEXT("quest.refused_NotOffered"), TEXT("quest.refused_LogFull"), TEXT("quest.refused_NotReady"), TEXT("quest.refused_NoSuchReward"), TEXT("quest.refused_NotInLog"),
		TEXT("quest.refused_NoThing"), TEXT("quest.refused_NotWanted"), TEXT("quest.refused_NotCarried") });

	// A talk with a person a step of his asks for: what it counts, and what he brings.
	FBSNetRequests::Handle(KindTalk, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindTalk, Hero, Part, Served, Quests)) { return; }
		const FName NpcId = Args.Name(0);
		FString Why;
		const bool bDone = IsPersonInReach(Hero, NpcId, Why) && Quests->ServeTalk(*Served, NpcId, Why);
		Part->TellWhy(Why);
		Part->Answer(NpcId, End(KindTalk, Hero, bDone, Why, NpcId), Args.Int(0, 0));
	});

	// An offer taken (name 0: the quest, 1: who gives it).
	FBSNetRequests::Handle(KindAccept, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindAccept, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = IsPersonInReach(Hero, Args.Name(1), Why) && Quests->ServeAccept(*Served, Args.Name(0), Args.Name(1), Why);
		Part->TellWhy(Why);
		End(KindAccept, Hero, bDone, Why, Args.Name(0));
	});

	// A hand-in (name 0: the quest, 1: who takes it, 2: the reward he chose, where there is a choice).
	FBSNetRequests::Handle(KindTurnIn, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindTurnIn, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = IsPersonInReach(Hero, Args.Name(1), Why) && Quests->ServeTurnIn(*Served, Args.Name(0), Args.Name(1), Args.Name(2), Why);
		Part->TellWhy(Why);
		Part->Answer(Args.Name(1), End(KindTurnIn, Hero, bDone, Why, Args.Name(0)), Args.Int(0, 0));
	});

	// His client made its copy of his hero: the whole book, please.
	FBSNetRequests::Handle(KindBook, [](APlayerController*, APawn* Hero, const FBSNetArgs&)
	{
		if (UBSNetQuestComponent* Part = UBSNetQuestComponent::Of(Hero))
		{
			Part->TellAgain();
		}
	});

	// A thing gathered or used (name 0: the object, int 0: its point, from 0).
	FBSNetRequests::Handle(KindUse, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindUse, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const int32 Point = Args.Int(0, INDEX_NONE);
		const bool bDone = Quests->ServeUse(*Served, Args.Name(0), Point, Why);
		Part->TellWhy(Why);
		Part->AnswerUse(Args.Name(0), Point, End(KindUse, Hero, bDone, Why, Args.Name(0)), Args.Int(1, 0));
	});

	// A sight found through a glass (name 0: the quest, 1: the objective, 2: the sight).
	FBSNetRequests::Handle(KindSight, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindSight, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = Quests->ServeSight(*Served, Args.Name(0), Args.Name(1), Args.Name(2), Why);
		Part->TellWhy(bDone ? FString() : Why);
		Part->Answer(Args.Name(2), End(KindSight, Hero, bDone, Why, Args.Name(2)), Args.Int(0, 0));
	});

	// What a person asks for in a quest's window (name 0: the quest, 1: the person, 2: the thing of his bag).
	FBSNetRequests::Handle(KindGive, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindGive, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = IsPersonInReach(Hero, Args.Name(1), Why) && Quests->ServeGive(*Served, Args.Name(0), Args.Name(1), Args.Name(2), Why);
		Part->TellWhy(bDone ? FString() : Why);
		Part->Answer(Args.Name(1), End(KindGive, Hero, bDone, Why, Args.Name(0)), Args.Int(0, 0));
	});

	// All that a quest's chest holds (name 0: the quest).
	FBSNetRequests::Handle(KindLoot, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindLoot, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = Quests->ServeLoot(*Served, Args.Name(0), Why);
		Part->TellWhy(bDone ? FString() : Why);
		Part->Answer(Args.Name(0), End(KindLoot, Hero, bDone, Why, Args.Name(0)), Args.Int(0, 0));
	});

	// A quest of his log given up, wherever he is.
	FBSNetRequests::Handle(KindAbandon, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindAbandon, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = Quests->ServeAbandon(*Served, Args.Name(0), Why);
		End(KindAbandon, Hero, bDone, Why, Args.Name(0));
	});

	// ---- the last kinds of quest (online-a-001, lane light). The answer to each is a word among his book's news
	// (EBSQuestWord::Own: what he asked, what of or why not, done or refused, the request's number).
	FBSNetRequests::MayCountForHero({ TEXT("quest.sit_done"), TEXT("quest.heard_done"), TEXT("quest.refused_CannotSit"), TEXT("quest.refused_Taken"), TEXT("quest.refused_NotTold"),
		TEXT("quest.guild_done"), TEXT("quest.refused_NoGuild"), TEXT("quest.refused_InGuild"), TEXT("quest.refused_NoSuchGuild"), TEXT("quest.refused_NoQuest"), TEXT("quest.refused_Wait"),
		TEXT("quest.refused_BadName"), TEXT("quest.refused_NameTaken"),
		TEXT("quest.glide_jump"), TEXT("quest.glide_jump_far"), TEXT("quest.glide_practice"), TEXT("quest.glide_practice_not"), TEXT("quest.glide_practice_low"), TEXT("quest.glide_rift"), TEXT("quest.glide_landing"),
		TEXT("quest.mount_done"), TEXT("quest.mount_chosen"), TEXT("quest.mount_fed"), TEXT("quest.mount_ride"), TEXT("quest.refused_NotInStable"), TEXT("quest.refused_Busy"),
		TEXT("quest.choose_done"), TEXT("quest.shell_done"), TEXT("quest.shell_paid"), TEXT("quest.refused_NotThere"), TEXT("quest.refused_NoSilver"),
		TEXT("quest.shell_resumed"), TEXT("quest.shell_ended"), TEXT("quest.refused_NoRound"), TEXT("quest.refused_NoGrass"),
		TEXT("quest.stand_done"),
		TEXT("quest.board_done"), TEXT("quest.refused_NotYours"), TEXT("quest.refused_NotNow"), TEXT("quest.refused_NoneFree"), TEXT("quest.board_theirs") });

	// A seat his client walked him to (name 0: the seat): the server sets him on its point, and counts the quest that
	// asks him to sit there.
	FBSNetRequests::Handle(KindSit, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindSit, Hero, Part, Served, Quests)) { return; }
		FString Why;
		FName Counted;
		const bool bDone = End(KindSit, Hero, Quests->ServeSit(*Served, Args.Name(0), Counted, Why), Why, Args.Name(0));
		Part->TellWhy(Why);
		Quests->AnswerOwn(*Served, TEXT("sit"), bDone ? Counted : FName(*Why), bDone ? 1 : 0, Args.Int(0, 0));
	});

	// A told piece his client heard to its end (name 0: the piece): counted if he was in earshot of its teller that long.
	FBSNetRequests::Handle(KindHeard, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindHeard, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = End(KindHeard, Hero, Quests->ServeHeard(*Served, Args.Name(0), Why), Why, Args.Name(0));
		Quests->AnswerOwn(*Served, TEXT("heard"), bDone ? Args.Name(0) : FName(*Why), bDone ? 1 : 0, Args.Int(0, 0));
	});

	// He got up from the seat the server gave him (name 0: the seat). No answer: his client has already let go of it.
	FBSNetRequests::Handle(KindStand, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindStand, Hero, Part, Served, Quests)) { return; }
		FString Why;
		End(KindStand, Hero, Quests->ServeStand(*Served, Args.Name(0), Why), Why, Args.Name(0));
	});

	// The guild book (name 0: "join", "found", "leave", "switch" or "sign"; the text: the guild's name). He stands at a
	// ledger or beside the book's keeper, the guild quest is in his book, and no leave of his is too fresh.
	FBSNetRequests::Handle(KindGuild, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindGuild, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		const FString Was = Body ? Body->GetIdentity().Guild : FString();
		const bool bDone = End(KindGuild, Hero, Quests->ServeGuild(*Served, Args.Name(0), Args.Text, Why), Why, Args.Name(0));
		Part->TellWhy(Why);
		// (2: the guild he left was his own founding, which nobody else is under: it is closed.)
		const bool bClosed = bDone && !Was.IsEmpty() && Body && Body->GetIdentity().Guild != Was && !Quests->IsGuildOfDesign(Was);
		Quests->AnswerOwn(*Served, TEXT("guild"), bDone ? Args.Name(0) : FName(*Why), bDone ? (bClosed ? 2 : 1) : 0, Args.Int(0, 0));
	});

	// The mount (name 0: "choose" at the paddock's gate, "feed" an animal of the paddock the quest's grass is held out
	// to, "take" an animal after the quest; name 1: the mount, or the animal's row of the stable).
	FBSNetRequests::Handle(KindMount, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindMount, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = End(KindMount, Hero, Quests->ServeMount(*Served, Args.Name(0), Args.Name(1), Why), Why, Args.Name(1));
		Part->TellWhy(Why);
		Quests->AnswerOwn(*Served, TEXT("mount"), bDone ? Args.Name(0) : FName(*Why), bDone ? 1 : 0, Args.Int(0, 0));
	});

	// The answer to a quest's choice (names: the quest, the objective, the answer), given to the person who asks it.
	FBSNetRequests::Handle(KindChoose, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindChoose, Hero, Part, Served, Quests)) { return; }
		FString Why;
		const bool bDone = End(KindChoose, Hero, Quests->ServeChoose(*Served, Args.Name(0), Args.Name(1), Args.Name(2), Why), Why, Args.Name(2));
		Part->TellWhy(Why);
		Quests->AnswerOwn(*Served, TEXT("choose"), bDone ? Args.Name(2) : FName(*Why), bDone ? 1 : 0, Args.Int(0, 0));
	});

	// A round at the swindler's table (name 0: "play"): the stake is taken and he is set at the table; "end": his
	// client's round is over.
	FBSNetRequests::Handle(KindShell, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindShell, Hero, Part, Served, Quests)) { return; }
		FString Why;
		// (Int 1, with "end": the round it ends, as the answer to its "play" named it. The answer's count: that name.)
		int32 Round = 0;
		const bool bDone = End(KindShell, Hero, Quests->ServeShell(*Served, Args.Name(0), Args.Int(0, 0), Args.Int(1, 0), Round, Why), Why, Args.Name(0));
		Part->TellWhy(Why);
		Quests->AnswerOwn(*Served, TEXT("shell"), bDone ? Args.Name(0) : FName(*Why), bDone ? FMath::Max(1, Round) : 0, Args.Int(0, 0));
	});

	// A village's board (name 0: "open", "take" or "all"; name 1: the board; name 2, with "take": the task of the notice
	// his window showed; int 1: its place; int 2: the notice's number, or with "all" the board's count of notices made as
	// his window showed it). He stands at the board, alive; "take" names a notice of his own that he has not taken
	// (another's, or one pinned there since, is not his). Count: the notices taken ("open": 1).
	FBSNetRequests::Handle(KindBoard, [](APlayerController*, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindBoard, Hero, Part, Served, Quests)) { return; }
		FString Why;
		int32 Count = 0;
		const bool bDone = End(KindBoard, Hero, Quests->ServeBoard(*Served, Args.Name(0), Args.Name(1), Args.Int(1, INDEX_NONE), Args.Name(2), Args.Int(2, 0), Count, Why), Why, Args.Name(0));
		Part->TellWhy(Why);
		Quests->AnswerOwn(*Served, TEXT("board"), bDone ? Args.Name(0) : FName(*Why), bDone ? FMath::Max(1, Count) : 0, Args.Int(0, 0));
	});

	// His client has not heard his own state yet (the mount he chose, his boards' notices, ...): all of it, please.
	FBSNetRequests::Handle(KindOwn, [](APlayerController*, APawn* Hero, const FBSNetArgs&)
	{
		UBSNetQuestComponent* Part; UBSQuestServed* Served; UBSQuestSubsystem* Quests;
		if (!Take(KindOwn, Hero, Part, Served, Quests)) { return; }
		Quests->ServeOwn(*Served);
	});
	// ... and that state, as a client hears it.
	FBSNetRequests::HandleNotice(KindOwn, [](UWorld* World, const FBSNetArgs& Args)
	{
		if (UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(World))
		{
			Quests->HearOwnState(Args);
		}
	});
}
