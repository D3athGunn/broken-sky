// The quests' section of the save (agents/reports/SAVE.md, part 2): the log, the counters, what is done, the titles,
// what the quests unlocked (gliding), and the world's choices (the mount taken, the things used for good). What a
// quest handed over or paid is the inventory's to save (agents/reports/INVENTORY.md): it is in the bag and the purse.
//
// The session writes and reads plain state and knows nothing of the design's data; the world's quests subsystem
// sees that the session was restored (its serial moved), throws out what the design no longer has, puts every
// counter and state right against the data, and sets the world as that hero left it. Nothing here gives a reward,
// writes a chat line or fires a "something happened" delegate: the log is told to read itself again, once.

#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSSaveSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"

namespace
{
	const TCHAR* SaveStateWord(EBSQuestState State)
	{
		switch (State)
		{
		case EBSQuestState::Done: return TEXT("done");
		case EBSQuestState::ReadyToTurnIn: return TEXT("ready");
		default: return TEXT("active");
		}
	}

	EBSQuestState SaveStateOf(const FString& Word)
	{
		return Word == TEXT("done") ? EBSQuestState::Done : (Word == TEXT("ready") ? EBSQuestState::ReadyToTurnIn : EBSQuestState::Active);
	}

	TArray<TSharedPtr<FJsonValue>> NamesToJson(const TArray<FName>& Names)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FName& Name : Names)
		{
			Out.Add(MakeShared<FJsonValueString>(Name.ToString()));
		}
		return Out;
	}

	void JsonToStrings(const FJsonObject& In, const TCHAR* Field, TArray<FString>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (In.TryGetArrayField(Field, List) && List)
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				FString Text;
				if (Value.IsValid() && Value->TryGetString(Text) && !Text.IsEmpty())
				{
					Out.AddUnique(Text);
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the session

void UBSQuestSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// The frame first: it must be there to register with, and it outlives a level as this session does.
	if (UBSSaveSubsystem* Save = Collection.InitializeDependency<UBSSaveSubsystem>())
	{
		Save->RegisterSection(this, this, 300);
	}
}

void UBSQuestSession::Deinitialize()
{
	if (const UGameInstance* Instance = GetGameInstance())
	{
		if (UBSSaveSubsystem* Save = Instance->GetSubsystem<UBSSaveSubsystem>())
		{
			Save->UnregisterSection(this);
		}
	}
	Super::Deinitialize();
}

void UBSQuestSession::WriteSave(FJsonObject& Out) const
{
	// Every quest the hero ever took: its state, the step he is on, each objective's count.
	TArray<TSharedPtr<FJsonValue>> Quests;
	TArray<FName> Ids;
	Progress.GetKeys(Ids);
	Ids.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	for (const FName& Id : Ids)
	{
		const FBSQuestProgress& One = Progress[Id];
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("id"), Id.ToString());
		Row->SetStringField(TEXT("state"), SaveStateWord(One.State));
		Row->SetNumberField(TEXT("step"), One.Step);
		const TSharedRef<FJsonObject> Counts = MakeShared<FJsonObject>();
		for (const TPair<FName, int32>& Count : One.Counts)
		{
			Counts->SetNumberField(Count.Key.ToString(), Count.Value);
		}
		Row->SetObjectField(TEXT("counts"), Counts);
		if (One.Sights.Num() > 0)
		{
			// What he has seen through a spyglass, by objective and sight ("o2.beacon").
			TArray<FName> Seen = One.Sights.Array();
			Seen.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
			Row->SetArrayField(TEXT("sights"), NamesToJson(Seen));
		}
		if (!One.Chosen.IsNone())
		{
			Row->SetStringField(TEXT("chosen"), One.Chosen.ToString());
		}
		Quests.Add(MakeShared<FJsonValueObject>(Row));
	}
	Out.SetArrayField(TEXT("quests"), Quests);
	// The log's and the tracker's order.
	Out.SetArrayField(TEXT("order"), NamesToJson(AcceptOrder));

	// What a quest handed over or paid is in the hero's bag and purse: the inventory's part of the save (the section
	// "combat"), read before this one. Nothing of it is written here.
	Out.SetArrayField(TEXT("titles"), NamesToJson(Titles));
	TArray<TSharedPtr<FJsonValue>> UnlockList;
	for (const FString& Unlock : Unlocks)
	{
		UnlockList.Add(MakeShared<FJsonValueString>(Unlock));
	}
	Out.SetArrayField(TEXT("unlocks"), UnlockList);

	// The world's choices: things used for good (a lamp lit, the beacon), the mount taken at the paddock gate.
	TArray<FName> Used = UsedPoints.Array();
	Used.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	Out.SetArrayField(TEXT("used"), NamesToJson(Used));
	// Since 22 Nov 2026: the quest each point was used for ("ob_skysteps_lamp#2": "q_lamps_on_the_skysteps").
	TSharedRef<FJsonObject> UsedBy = MakeShared<FJsonObject>();
	for (const FName& Key : Used)
	{
		if (const FName* QuestId = UsedPointQuests.Find(Key))
		{
			UsedBy->SetStringField(Key.ToString(), QuestId->ToString());
		}
	}
	Out.SetObjectField(TEXT("used_by"), UsedBy);
	Out.SetStringField(TEXT("mount"), ChosenMount.IsNone() ? FString() : ChosenMount.ToString());
	// The session's tallies (quests-002: the silver lost at the swindler's table).
	TSharedRef<FJsonObject> TallyRow = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Tally : Tallies)
	{
		TallyRow->SetNumberField(Tally.Key.ToString(), Tally.Value);
	}
	Out.SetObjectField(TEXT("tallies"), TallyRow);

	// The villages' boards (board-001): the notices pinned in their places, which are taken (board-002), how many were
	// made and handed in.
	auto NoticeToJson = [](const FBSBoardNotice& Notice)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("task"), Notice.Task.ToString());
		Row->SetStringField(TEXT("reporter"), Notice.Reporter.ToString());
		Row->SetNumberField(TEXT("count"), Notice.Count);
		Row->SetNumberField(TEXT("level"), Notice.Level);
		Row->SetNumberField(TEXT("xp"), Notice.Experience);
		Row->SetNumberField(TEXT("silver"), Notice.Silver);
		Row->SetStringField(TEXT("accessory"), Notice.Accessory.IsNone() ? FString() : Notice.Accessory.ToString());
		Row->SetNumberField(TEXT("thanks"), Notice.Thanks);
		Row->SetBoolField(TEXT("taken"), Notice.bTaken);
		return MakeShared<FJsonValueObject>(Row);
	};
	TArray<FName> BoardIds;
	Boards.GetKeys(BoardIds);
	BoardIds.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	TArray<TSharedPtr<FJsonValue>> BoardList;
	for (const FName& Id : BoardIds)
	{
		const FBSBoardState& State = Boards[Id];
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("id"), Id.ToString());
		Row->SetNumberField(TEXT("made"), State.Made);
		Row->SetNumberField(TEXT("handed_in"), State.HandedIn);
		TArray<TSharedPtr<FJsonValue>> Offers;
		for (const FBSBoardNotice& Notice : State.Offers)
		{
			Offers.Add(NoticeToJson(Notice));
		}
		Row->SetArrayField(TEXT("offers"), Offers);
		TArray<TSharedPtr<FJsonValue>> Recent;
		for (const FName& Npc : State.Recent)
		{
			Recent.Add(MakeShared<FJsonValueString>(Npc.ToString()));
		}
		Row->SetArrayField(TEXT("recent"), Recent);
		BoardList.Add(MakeShared<FJsonValueObject>(Row));
	}
	Out.SetArrayField(TEXT("boards"), BoardList);
}

void UBSQuestSession::ReadSave(const FJsonObject& In, int32 SavedVersion)
{
	// Every field may be missing or of another type: what cannot be read keeps a new hero's value.
	Reset();
	const TArray<TSharedPtr<FJsonValue>>* Quests = nullptr;
	if (In.TryGetArrayField(TEXT("quests"), Quests) && Quests)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Quests)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			FString Id;
			if (!Value.IsValid() || !Value->TryGetObject(Row) || !Row || !(*Row)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
			{
				continue;
			}
			FBSQuestProgress One;
			FString State;
			(*Row)->TryGetStringField(TEXT("state"), State);
			One.State = SaveStateOf(State);
			double Step = 0.0;
			(*Row)->TryGetNumberField(TEXT("step"), Step);
			One.Step = FMath::Clamp(static_cast<int32>(Step), 0, 1000);
			const TSharedPtr<FJsonObject>* Counts = nullptr;
			if ((*Row)->TryGetObjectField(TEXT("counts"), Counts) && Counts)
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Count : (*Counts)->Values)
				{
					double Number = 0.0;
					if (Count.Value.IsValid() && Count.Value->TryGetNumber(Number))
					{
						One.Counts.Add(FName(*Count.Key), FMath::Clamp(static_cast<int32>(Number), 0, 100000));
					}
				}
			}
			TArray<FString> Seen;
			JsonToStrings(**Row, TEXT("sights"), Seen);
			for (const FString& Sight : Seen)
			{
				One.Sights.Add(FName(*Sight));
			}
			FString Chosen;
			if ((*Row)->TryGetStringField(TEXT("chosen"), Chosen) && !Chosen.IsEmpty())
			{
				One.Chosen = FName(*Chosen);
			}
			Progress.Add(FName(*Id), MoveTemp(One));
		}
	}
	TArray<FString> Words;
	JsonToStrings(In, TEXT("order"), Words);
	for (const FString& Word : Words)
	{
		AcceptOrder.AddUnique(FName(*Word));
	}
	// A file of version 1 also has "items" and "silver" here: copies of what the inventory holds in its own section
	// (the interface passed every one of them on into the bag). They are passed over, so nothing comes back twice.
	Words.Reset();
	JsonToStrings(In, TEXT("titles"), Words);
	for (const FString& Word : Words)
	{
		Titles.AddUnique(FName(*Word));
	}
	JsonToStrings(In, TEXT("unlocks"), Unlocks);
	Words.Reset();
	JsonToStrings(In, TEXT("used"), Words);
	for (const FString& Word : Words)
	{
		UsedPoints.Add(FName(*Word));
	}
	UsedPointQuests.Reset();
	const TSharedPtr<FJsonObject>* UsedBy = nullptr;
	if (In.TryGetObjectField(TEXT("used_by"), UsedBy) && UsedBy && UsedBy->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*UsedBy)->Values)
		{
			FString QuestWord;
			if (Pair.Value.IsValid() && Pair.Value->TryGetString(QuestWord) && UsedPoints.Contains(FName(*Pair.Key)))
			{
				UsedPointQuests.Add(FName(*Pair.Key), FName(*QuestWord));
			}
		}
	}
	FString Mount;
	In.TryGetStringField(TEXT("mount"), Mount);
	ChosenMount = Mount.IsEmpty() ? NAME_None : FName(*Mount);
	const TSharedPtr<FJsonObject>* TallyRow = nullptr;
	if (In.TryGetObjectField(TEXT("tallies"), TallyRow) && TallyRow && TallyRow->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*TallyRow)->Values)
		{
			double Number = 0.0;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Number))
			{
				Tallies.Add(FName(*Pair.Key), static_cast<int32>(FMath::Clamp(Number, 0.0, static_cast<double>(TallyMost))));
			}
		}
	}

	// The boards (board-001; a file from before has none: the boards pin their notices at once).
	auto NoticeOf = [](const FJsonObject& Row)
	{
		FBSBoardNotice Notice;
		FString Word;
		Notice.Task = Row.TryGetStringField(TEXT("task"), Word) && !Word.IsEmpty() ? FName(*Word) : NAME_None;
		Notice.Reporter = Row.TryGetStringField(TEXT("reporter"), Word) && !Word.IsEmpty() ? FName(*Word) : NAME_None;
		Notice.Accessory = Row.TryGetStringField(TEXT("accessory"), Word) && !Word.IsEmpty() ? FName(*Word) : NAME_None;
		double Number = 0.0;
		Notice.Count = Row.TryGetNumberField(TEXT("count"), Number) ? FMath::Clamp(static_cast<int32>(Number), 1, 100) : 1;
		Notice.Level = Row.TryGetNumberField(TEXT("level"), Number) ? FMath::Clamp(static_cast<int32>(Number), 1, 100) : 1;
		Notice.Experience = Row.TryGetNumberField(TEXT("xp"), Number) ? FMath::Clamp(static_cast<int32>(Number), 0, 1000000) : 0;
		Notice.Silver = Row.TryGetNumberField(TEXT("silver"), Number) ? FMath::Clamp(static_cast<int32>(Number), 0, 1000000) : 0;
		Notice.Thanks = Row.TryGetNumberField(TEXT("thanks"), Number) ? FMath::Clamp(static_cast<int32>(Number), 0, 1000) : 0;
		bool bTaken = false;
		Notice.bTaken = Notice.IsSet() && Row.TryGetBoolField(TEXT("taken"), bTaken) && bTaken;
		return Notice;
	};
	const TArray<TSharedPtr<FJsonValue>>* BoardList = nullptr;
	if (In.TryGetArrayField(TEXT("boards"), BoardList) && BoardList)
	{
		for (const TSharedPtr<FJsonValue>& Value : *BoardList)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			FString Id;
			if (!Value.IsValid() || !Value->TryGetObject(Row) || !Row || !(*Row)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
			{
				continue;
			}
			FBSBoardState State;
			double Number = 0.0;
			State.Made = (*Row)->TryGetNumberField(TEXT("made"), Number) ? FMath::Max(static_cast<int32>(Number), 0) : 0;
			State.HandedIn = (*Row)->TryGetNumberField(TEXT("handed_in"), Number) ? FMath::Max(static_cast<int32>(Number), 0) : 0;
			const TArray<TSharedPtr<FJsonValue>>* Offers = nullptr;
			if ((*Row)->TryGetArrayField(TEXT("offers"), Offers) && Offers)
			{
				for (const TSharedPtr<FJsonValue>& Offer : *Offers)
				{
					// Each in its place, an empty one too (a place is its quest: board-002); what cannot be read keeps its
					// place, empty, so that the places after it stay where they were.
					const TSharedPtr<FJsonObject>* OfferRow = nullptr;
					State.Offers.Add(Offer.IsValid() && Offer->TryGetObject(OfferRow) && OfferRow ? NoticeOf(**OfferRow) : FBSBoardNotice());
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Recent = nullptr;
			if ((*Row)->TryGetArrayField(TEXT("recent"), Recent) && Recent)
			{
				for (const TSharedPtr<FJsonValue>& Npc : *Recent)
				{
					FString Name;
					if (Npc.IsValid() && Npc->TryGetString(Name) && !Name.IsEmpty() && State.Recent.Num() < 3)
					{
						State.Recent.Add(FName(*Name));
					}
				}
			}
			// A save from before board-002 holds the one notice taken beside the three: it was the board's first quest
			// (q_board_dawnglade), which is its first place's now. It goes there, marked, in the place of its copy.
			const TSharedPtr<FJsonObject>* Taken = nullptr;
			if ((*Row)->TryGetObjectField(TEXT("taken"), Taken) && Taken)
			{
				FBSBoardNotice Old = NoticeOf(**Taken);
				if (Old.IsSet())
				{
					Old.bTaken = true;
					const int32 Copy = State.Offers.IndexOfByPredicate([&Old](const FBSBoardNotice& Each) { return Each.Task == Old.Task && Each.Reporter == Old.Reporter; });
					if (Copy != INDEX_NONE)
					{
						State.Offers.RemoveAt(Copy);
					}
					else if (State.Offers.Num() >= 3)
					{
						State.Offers.RemoveAt(0);
					}
					State.Offers.Insert(Old, 0);
				}
			}
			State.Offers.SetNum(FMath::Min(State.Offers.Num(), 3));
			Boards.Add(FName(*Id), MoveTemp(State));
		}
	}

	++RestoreSerial;
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the save's section (version %d) is read: %d quests, %d in the log, %d titles, %d unlocked (%s), %d things used for good, mount %s%s"),
		SavedVersion, Progress.Num(), AcceptOrder.Num(), Titles.Num(), Unlocks.Num(), Unlocks.Num() > 0 ? *FString::Join(Unlocks, TEXT(", ")) : TEXT("nothing"), UsedPoints.Num(),
		ChosenMount.IsNone() ? TEXT("none") : *ChosenMount.ToString(),
		SavedVersion < 2 ? TEXT("; its items and silver are passed over: the inventory's section has them") : TEXT(""));
}

void UBSQuestSession::ResetSave()
{
	Reset();
	++RestoreSerial;
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the session is as a new hero's (no quest taken, no title, nothing unlocked, no mount chosen)"));
}

// ------------------------------------------------------------------------------------------------ the world's side

void UBSQuestSubsystem::AskSave(const TCHAR* Why) const
{
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		if (!Save->IsLoading())
		{
			Save->RequestSave(Why);
		}
	}
}

void UBSQuestSubsystem::ApplyWorldStates(bool bSwitchOff)
{
	UBSNpcSubsystem* People = GetPeople();
	const UBSQuestSession* Session = GetSession();
	if (!People || !Session || !EnsureData())
	{
		return;
	}
	// What the hero changed in the world: a quest handed in that changes it, a thing used for good that does.
	TSet<FName> All;
	TSet<FName> On;
	for (const FBSQuestSpec& Quest : Data.Quests)
	{
		if (!Quest.WorldChange.IsNone())
		{
			All.Add(Quest.WorldChange);
			const FBSQuestProgress* Progress = Session->Progress.Find(Quest.Id);
			if (Progress && Progress->State == EBSQuestState::Done)
			{
				On.Add(Quest.WorldChange);
			}
		}
	}
	for (const TPair<FName, FBSQuestObjectSpec>& Object : Data.Objects)
	{
		if (!Object.Value.WorldChange.IsNone())
		{
			All.Add(Object.Value.WorldChange);
			for (int32 Point = 0; Point < FMath::Max(Object.Value.Points.Num(), 1); ++Point)
			{
				if (Session->UsedPoints.Contains(UsedKey(Object.Key, Point)))
				{
					On.Add(Object.Value.WorldChange);
				}
			}
		}
	}
	for (const FName& State : All)
	{
		const bool bOn = On.Contains(State);
		if ((bOn || bSwitchOff) && People->HasWorldState(State) != bOn)
		{
			People->SetWorldState(State, bOn);
		}
	}
	// A state and its opposite (the beacon lit or dark, the lamb home or missing): the people's settings.
	for (const TPair<FName, FName>& Pair : People->GetOppositeStates())
	{
		if (All.Contains(Pair.Key))
		{
			const bool bOpposite = !On.Contains(Pair.Key);
			if ((!bOpposite || bSwitchOff) && People->HasWorldState(Pair.Value) != bOpposite)
			{
				People->SetWorldState(Pair.Value, bOpposite);
			}
		}
	}
}

void UBSQuestSubsystem::AfterRestore(UBSQuestSession& Session, bool bFromSave)
{
	if (!EnsureData())
	{
		return;
	}
	// The boards' quests first: a notice taken has its step again before the counts are held against it (board-001).
	SyncBoards();
	HoldToDesign(Session);

	// The world as that hero left it: nothing open on the screen, every thing placed again (a lamp he lit is spent
	// by the session's list, a lamb he was leading stands where the design loses it), the world's states set.
	Declined.Reset();
	EndDialog();
	CloseMountChoice();
	CloseGuildLedger();
	ThingsSerial = INDEX_NONE;
	WalkThing = INDEX_NONE;
	TestFight = FTestFight();
	// The glider: lent, his or neither, as the restored log says; the next look sets it and says nothing.
	GliderTold = -1;
	bPracticeInAir = false;
	bPracticeAirborne = false;
	bPracticeOpen = false;
	bLandedShort = false;
	bWorldStatesPending = true;
	bWorldStatesOff = bFromSave;
	// What the hero has done already counts for the log's open objectives on the next frame (CreditStates), and the
	// wait against guild hopping is kept in memory only: a loaded or new hero starts without it (task items-001).
	bCreditStatesPending = true;
	GuildRejoinAt = -1.e9;
	if (bFromSave)
	{
		Note(FString::Printf(TEXT("the session was restored: %d quests known, %d in the log, %d done"), Session.Progress.Num(), Session.AcceptOrder.Num(), GetCompletedCount()));
	}
	Changed();
}

void UBSQuestSubsystem::HoldToDesign(UBSQuestSession& Session)
{
	// The design may have changed since the file was written: a quest, an objective or an item it no longer has is
	// dropped and said once; every count is held inside its objective, and step and state follow from the counts.
	TArray<FString> Dropped;
	for (auto It = Session.Progress.CreateIterator(); It; ++It)
	{
		const FBSQuestSpec* Quest = Data.Find(It.Key());
		if (!Quest)
		{
			Dropped.Add(It.Key().ToString());
			It.RemoveCurrent();
			continue;
		}
		FBSQuestProgress& Progress = It.Value();
		for (auto Count = Progress.Counts.CreateIterator(); Count; ++Count)
		{
			const FBSQuestObjectiveSpec* Objective = Data.FindObjective(*Quest, Count.Key());
			if (!Objective)
			{
				Dropped.Add(It.Key().ToString() + TEXT(" ") + Count.Key().ToString());
				Count.RemoveCurrent();
				continue;
			}
			Count.Value() = FMath::Clamp(Count.Value(), 0, Objective->Count);
		}
		// A choice counted without one of its answers (a file from before the answer, or a broken one) is asked again:
		// else both branches would count as passed and the quest could be handed in past them.
		for (const FBSQuestStepSpec& Step : Quest->Steps)
		{
			for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
			{
				if (Objective.Options.Num() > 0 && Progress.Counts.FindRef(Objective.Id) > 0
					&& !Objective.Options.ContainsByPredicate([&Progress](const FBSQuestOptionSpec& Option) { return Option.Id == Progress.Chosen; }))
				{
					Dropped.Add(It.Key().ToString() + TEXT(" ") + Objective.Id.ToString() + TEXT(" (no answer: asked again)"));
					Progress.Counts.Remove(Objective.Id);
					Progress.Chosen = NAME_None;
				}
				// An answer counted whose silver was paid: its mark is kept, also from a file written before the mark
				// existed, so that given up and taken again it pays nothing (ChooseFromDialog; the judge's read).
				else if (Objective.Options.Num() > 0 && Progress.Counts.FindRef(Objective.Id) > 0)
				{
					const FBSQuestOptionSpec* Answer = Objective.Options.FindByPredicate([&Progress](const FBSQuestOptionSpec& Option) { return Option.Id == Progress.Chosen; });
					if (Answer && Answer->Silver > 0)
					{
						int32& Paid = Session.Tallies.FindOrAdd(FName(*FString::Printf(TEXT("paid.%s.%s"), *It.Key().ToString(), *Answer->Id.ToString())));
						Paid = FMath::Max(Paid, 1);
					}
				}
			}
		}
		Progress.ChangedAt.Reset();
		if (Progress.State == EBSQuestState::Done)
		{
			Progress.Step = Quest->Steps.Num();
			continue;
		}
		Progress.Step = 0;
		while (Quest->Steps.IsValidIndex(Progress.Step) && IsStepPassed(*Quest, Progress, Progress.Step))
		{
			++Progress.Step;
		}
		Progress.State = Progress.Step >= Quest->Steps.Num() ? EBSQuestState::ReadyToTurnIn : EBSQuestState::Active;
	}
	ReconcileUsedPoints(Session);
	// The log's order: the quests still open, each once, those the order forgot at its end.
	Session.AcceptOrder.RemoveAll([&Session](const FName& Id)
	{
		const FBSQuestProgress* Progress = Session.Progress.Find(Id);
		return !Progress || Progress->State == EBSQuestState::Done;
	});
	for (const FBSQuestSpec& Quest : Data.Quests)
	{
		const FBSQuestProgress* Progress = Session.Progress.Find(Quest.Id);
		if (Progress && Progress->State != EBSQuestState::Done)
		{
			Session.AcceptOrder.AddUnique(Quest.Id);
		}
	}
	for (auto It = Session.Titles.CreateIterator(); It; ++It)
	{
		if (!Data.Titles.Contains(*It))
		{
			Dropped.Add(It->ToString());
			It.RemoveCurrent();
		}
	}
	if (Dropped.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the save names %d things the design no longer has; they are dropped: %s"), Dropped.Num(), *FString::Join(Dropped, TEXT(", ")));
	}
}
