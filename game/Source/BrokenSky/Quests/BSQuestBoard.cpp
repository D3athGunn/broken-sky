// The villages' notice boards (task board-001, 2 Dec 2026): three notices pinned on each, made from the board's
// tasks in design/board.json, the hero's level and some chance; done, and handed in to the villager each names.
// Since board-002 the hero may take all three, one by one or at once; a notice taken stays in its
// place, marked; the one he hands in or gives up gets a new notice in its place at once, and the other two stay his.
// Each place of a board is a quest of its own (FBSBoardSpec::QuestIds, FBSQuestData::BoardQuests): the log, the
// tracker, the markers, the counting and the hand-in are the quests' own; only the taking and the end are here.
// Two notices the hero holds never name the same creature, thing or person (FindHeldLike): nothing is counted twice.

#include "BSQuestSubsystem.h"
#include "BSQuestSettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNpcSubsystem.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** Tests (online piece RR): started with -BSBoardAsServer, single player draws its notices as a server does, from a new hero's
	 *  first ones on, so that a test can lay both games side by side with the same notices on the boards. */
	bool DrawsAsServer()
	{
#if BS_PUBLIC_BUILD // piece L: no test switches in a public build
		return false;
#else
		static const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("BSBoardAsServer"));
		return bAsked;
#endif
	}

	const FName BoardHunt(TEXT("hunt"));
	const FName BoardGather(TEXT("gather"));
	const FName BoardDeliver(TEXT("deliver"));
	const FName BoardRegion(TEXT("board"));

	/** A number rounded to a step (35 to the nearest 5), never under the step. */
	int32 RoundTo(float Value, int32 Step)
	{
		Step = FMath::Max(Step, 1);
		return FMath::Max(Step, FMath::RoundToInt32(Value / static_cast<float>(Step)) * Step);
	}
}

const FBSBoardState* UBSQuestSubsystem::GetBoardState(FName BoardId) const
{
	const UBSQuestSession* Session = GetSession();
	return Session ? Session->Boards.Find(BoardId) : nullptr;
}

FString UBSQuestSubsystem::GetOpenBoardName() const
{
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	return Board ? FBSText::Tr(Board->Name) : FString();
}

bool UBSQuestSubsystem::BoardHasNoticeFor(FName BoardId) const
{
	const FBSBoardState* State = GetBoardState(BoardId);
	const FBSBoardSpec* Board = State && Settings && Settings->bEnabled ? Data.FindBoard(BoardId) : nullptr;
	if (!Board)
	{
		return false;
	}
	for (int32 Place = 0; Place < State->Offers.Num(); ++Place)
	{
		const FBSBoardNotice& Notice = State->Offers[Place];
		const FBSBoardTaskSpec* Task = Notice.IsSet() && !Notice.bTaken ? Data.FindBoardTask(*Board, Notice.Task) : nullptr;
		if (!Task)
		{
			continue;
		}
		if (!FindHeldLike(*Board, *Task, Board->Id, Place))
		{
			return true;
		}
		// It names what a notice he holds names; opening the board gives it a new one if the board has another task
		// (OpenBoard), so the "!" says so already.
		FRandomStream Random = BoardRandom(*Board, *State);
		int32 Score = 0;
		if (ChooseBoardTask(*Board, *State, Place, Notice.Task, Random, Score) && Score < LikeHeldScore)
		{
			return true;
		}
	}
	return false;
}

bool UBSQuestSubsystem::BoardTasksMeet(const FBSBoardTaskSpec& A, const FBSBoardTaskSpec& B) const
{
	// What a task counts or goes to: its creature (and those that count as it), its thing and the item it gives, its person.
	// A parcel or a note to carry is not among them: each carrying notice hands over its own and takes back only its own
	// (TakeQuestItems), so two may carry the same kind of parcel.
	auto Names = [this](const FBSBoardTaskSpec& Task, TArray<FName>& Out)
	{
		Out.Add(Task.Target);
		Out.Append(Task.AlsoCounts);
		if (Task.Kind == BoardGather)
		{
			const FBSQuestObjectSpec* Object = Data.Objects.Find(Task.Target);
			if (Object && !Object->Gives.IsNone())
			{
				Out.Add(Object->Gives);
			}
		}
	};
	TArray<FName> Of, Other;
	Names(A, Of);
	Names(B, Other);
	return Of.ContainsByPredicate([&Other](FName Name) { return !Name.IsNone() && Other.Contains(Name); });
}

const FBSBoardNotice* UBSQuestSubsystem::FindHeldLike(const FBSBoardSpec& Board, const FBSBoardTaskSpec& Task, FName SkipBoard, int32 SkipPlace) const
{
	const UBSQuestSession* Session = GetSession();
	if (!Session)
	{
		return nullptr;
	}
	for (const FBSBoardSpec& Other : Data.Boards)
	{
		const FBSBoardState* State = Session->Boards.Find(Other.Id);
		for (int32 Place = 0; State && Place < State->Offers.Num(); ++Place)
		{
			const FBSBoardNotice& Held = State->Offers[Place];
			if (!Held.bTaken || (Other.Id == SkipBoard && Place == SkipPlace))
			{
				continue;
			}
			const FBSBoardTaskSpec* HeldTask = Data.FindBoardTask(Other, Held.Task);
			if (HeldTask && BoardTasksMeet(Task, *HeldTask))
			{
				return &Held;
			}
		}
	}
	return nullptr;
}

FRandomStream UBSQuestSubsystem::BoardRandom(const FBSBoardSpec& Board, const FBSBoardState& State) const
{
	// A server's: the board's id by its letters (online-h). A name's own hash is its place in this program's table of names,
	// which differs from one start to the next as names come in another order (a server's requests), and so did the
	// notices. Single player keeps its own draw as it was.
	// (Unsigned: the same bits as before, and no overflow of a signed number after some 20,000 hand-ins.)
	const uint32 Seed = (Served || DrawsAsServer()) ? GetTypeHash(Board.Id.ToString()) : GetTypeHash(Board.Id);
	return FRandomStream(static_cast<int32>(Seed ^ (static_cast<uint32>(State.Made) * 7919u + static_cast<uint32>(State.HandedIn) * 104729u)));
}

void UBSQuestSubsystem::OpenBoard(FName BoardId, const FVector& At)
{
	// A board's notices are made and kept where the game's rules run (the quests' session, saved with the hero). Online
	// (online-h) they are the server's, each hero's own in his own book: it pins them for him, and checks the taking, the
	// count and the hand-in (ServeBoard). A joined client's window shows his notices as the server told them (his own
	// state, BSQuestOnlineKinds.cpp) and asks the server to pin them for his level.
	const bool bJoined = FBSNet::IsJoinedClient(GetWorld()) && IsKindOpen(TEXT("board"));
	BoardShownId = NAME_None;   // (a click asks for what this window draws, never what a window before it drew)
	BoardAsksOpen.Reset();      // (and only this window's asks are answered with a line)
	if (!FBSNet::RunsWorldRules(GetWorld()) && !bJoined)
	{
		return;
	}
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(BoardId) : nullptr;
	if (!Session || !Board)
	{
		return;
	}
	if (bJoined)
	{
		AskBoard(TEXT("open"), BoardId, INDEX_NONE, NAME_None, 0);
	}
	else
	{
		RefreshBoard(*Board, Session->Boards.FindOrAdd(BoardId));
	}
	EndDialog();
	CloseMountChoice();
	OpenBoardId = BoardId;
	OpenBoardAt = At;
	BoardChangedAt = Now;
	const FBSBoardState* State = Session->Boards.Find(BoardId);
	Note(FString::Printf(TEXT("the board %s is open: %s%s"), *BoardId.ToString(), State ? *DescribeBoardPlaces(*State) : TEXT("no notices yet"), bJoined ? TEXT(" (the server is asked)") : TEXT("")));
	Changed();
}

void UBSQuestSubsystem::RefreshBoard(const FBSBoardSpec& Board, FBSBoardState& State)
{
	if (!State.Offers.ContainsByPredicate([](const FBSBoardNotice& Notice) { return Notice.IsSet(); }))
	{
		PinBoardNotices(Board, State);
	}
	else
	{
		// A free notice pinned for another level (the hero has gained one since) gives way to one of his level; so does a
		// free one that names what a notice he has taken since (of another board) names, where the board has another task.
		const int32 Level = FMath::Max(PlayerLevel(), 1);
		State.Offers.SetNum(FBSBoardSpec::Places);
		FRandomStream Random = BoardRandom(Board, State);
		for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
		{
			const FBSBoardNotice Notice = State.Offers[Place];
			if (Notice.bTaken)
			{
				continue;
			}
			const FBSBoardTaskSpec* Task = Notice.IsSet() ? Data.FindBoardTask(Board, Notice.Task) : nullptr;
			int32 Score = 0;
			const bool bLike = Task && FindHeldLike(Board, *Task, Board.Id, Place) && ChooseBoardTask(Board, State, Place, Notice.Task, Random, Score) && Score < LikeHeldScore;
			if (!Task || Notice.Level != Level || bLike)
			{
				PinBoardPlace(Board, State, Place, Notice.Task, Random);
			}
		}
	}
}

void UBSQuestSubsystem::CloseBoard()
{
	if (OpenBoardId.IsNone())
	{
		return;
	}
	OpenBoardId = NAME_None;
	BoardShownId = NAME_None;
	BoardAsksOpen.Reset();
	BoardChangedAt = Now;
	Changed();
}

void UBSQuestSubsystem::CheatPinBoard(FName BoardId)
{
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(BoardId) : nullptr;
	if (Session && Board)
	{
		PinBoardNotices(*Board, Session->Boards.FindOrAdd(BoardId));
		Changed();
	}
}

FBSBoardNotice UBSQuestSubsystem::MakeBoardNotice(const FBSBoardSpec& Board, const FBSBoardTaskSpec& Task, FBSBoardState& State, const TArray<FName>& Taken,
	FRandomStream& Random) const
{
	FBSBoardNotice Notice;
	Notice.Task = Task.Id;
	Notice.Level = FMath::Max(PlayerLevel(), 1);
	Notice.Count = Random.RandRange(Task.MinCount, Task.MaxCount);
	// Somebody of the village the other notices do not name, and not the one the parcel is for.
	TArray<FName> Free = Board.Reporters.FilterByPredicate([&Taken, &Task](FName Npc) { return !Taken.Contains(Npc) && Npc != Task.Target; });
	if (Free.Num() == 0)
	{
		Free = Board.Reporters;
	}
	Notice.Reporter = Free[Random.RandRange(0, Free.Num() - 1)];
	Notice.Thanks = Random.RandRange(0, 99);

	// The reward: a share of what the hero's level asks for the next, and a little silver; both times the kind's factor, and a
	// hunt's by how many it asks against the middle of its range (ten boars pay more than five).
	const FBSBoardRewardSpec& Rule = Data.BoardReward;
	const float Middle = 0.5f * static_cast<float>(Task.MinCount + Task.MaxCount);
	const float CountFactor = Task.MaxCount > Task.MinCount && Middle > 0.f ? static_cast<float>(Notice.Count) / Middle : 1.f;
	const float Factor = (Rule.KindFactor.Contains(Task.Kind) ? Rule.KindFactor[Task.Kind] : 1.f) * CountFactor;
	const UBSCombatComponent* Player = GetPlayerCombat();
	int32 LevelNeed = Player ? Player->GetExperienceForNextLevel() : 0;
	if (!Player)
	{
		// No hero's body to ask (yet): the curve's step at the hero's level.
		UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
		LevelNeed = Combat ? Combat->GetData().XpForNextLevel(Notice.Level) : 100;
	}
	// At the top level there is no next one: no experience is offered, since none would be given (GiveExperience).
	Notice.Experience = LevelNeed > 0 ? RoundTo(Rule.ExperienceShare * static_cast<float>(LevelNeed) * Factor, Rule.ExperienceRound) : 0;
	Notice.Silver = FMath::Max(1, FMath::RoundToInt32((Rule.SilverBase + Rule.SilverPerLevel * static_cast<float>(Notice.Level)) * Factor));

	// Now and then an accessory of acc-001's: of the hero's level or a few below it, plain mostly, a finer one seldom (a plain one
	// when no finer one is of the level).
	++State.Made;
	// (A server's: the next of its count over every hero's notices, never the same as another's; online-h.)
	Notice.Number = Served ? NextServedNumber() : State.Made;
	if (State.Made % Rule.AccessoryEvery == 0)
	{
		const bool bFine = (State.Made / Rule.AccessoryEvery) % Rule.RareEvery == 0;
		static const FName Accessory(TEXT("accessory"));
		TArray<FName> Pick;
		TArray<FName> Plain;
		for (const TPair<FName, FBSQuestItemInfo>& Item : Data.Items)
		{
			const FBSQuestItemInfo& Info = Item.Value;
			const int32 Tier = FMath::Max(Info.Tier, 1);
			if (Info.Kind == Accessory && Info.Level <= Notice.Level && Info.Level >= Notice.Level - Rule.AccessoryLevelsBelow
				&& Tier <= Rule.AccessoryTopTier && GivesToPlayer(Item.Key))
			{
				(Tier > 1 ? Pick : Plain).Add(Item.Key);
			}
		}
		if (!bFine || Pick.Num() == 0)
		{
			Pick = MoveTemp(Plain);
		}
		Pick.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
		if (Pick.Num() > 0)
		{
			Notice.Accessory = Pick[Random.RandRange(0, Pick.Num() - 1)];
		}
	}
	return Notice;
}

FString UBSQuestSubsystem::DescribeBoardPlaces(const FBSBoardState& State)
{
	TArray<FString> Said;
	for (int32 Place = 0; Place < State.Offers.Num(); ++Place)
	{
		const FBSBoardNotice& Notice = State.Offers[Place];
		Said.Add(!Notice.IsSet() ? FString::Printf(TEXT("%d: none"), Place + 1)
			: FString::Printf(TEXT("%d: %s x%d to %s (%d experience, %d silver%s%s)%s"), Place + 1, *Notice.Task.ToString(), Notice.Count, *Notice.Reporter.ToString(),
				Notice.Experience, Notice.Silver, Notice.Accessory.IsNone() ? TEXT("") : TEXT(", "), Notice.Accessory.IsNone() ? TEXT("") : *Notice.Accessory.ToString(),
				Notice.bTaken ? TEXT(" TAKEN") : TEXT("")));
	}
	return FString::Join(Said, TEXT("; "));
}

void UBSQuestSubsystem::PinBoardNotices(const FBSBoardSpec& Board, FBSBoardState& State)
{
	// Every free place anew; a notice taken stays where it is.
	State.Offers.SetNum(FBSBoardSpec::Places);
	for (FBSBoardNotice& Notice : State.Offers)
	{
		if (!Notice.bTaken)
		{
			Notice = FBSBoardNotice();
		}
	}
	FRandomStream Random = BoardRandom(Board, State);
	for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
	{
		if (!State.Offers[Place].IsSet())
		{
			PinBoardPlace(Board, State, Place, NAME_None, Random);
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Board %s: its free places pinned for a level %d hero (%d notices made so far): %s"), *Board.Id.ToString(), FMath::Max(PlayerLevel(), 1),
		State.Made, *DescribeBoardPlaces(State));
}

const FBSBoardTaskSpec* UBSQuestSubsystem::ChooseBoardTask(const FBSBoardSpec& Board, const FBSBoardState& State, int32 Place, FName Instead, FRandomStream& Random,
	int32& OutScore) const
{
	// Each task the board has is weighed; the lightest are drawn from. Never one the board shows in another place, nor one
	// that names the same creature, thing or person as such a notice. Heaviest: one that names what a notice the hero holds
	// of another board names (only when the board has nothing else). Then a kind the other places show already (each kind
	// once where the board has it), then the task this notice replaces, then how far it is from the hero's level: a hunt
	// of creatures two under to one over his, a thing to gather or carry on ground at most one over his.
	const int32 Level = FMath::Max(PlayerLevel(), 1);
	TArray<const FBSBoardTaskSpec*> Others;
	for (int32 Other = 0; Other < State.Offers.Num(); ++Other)
	{
		const FBSBoardTaskSpec* Task = Other != Place && State.Offers[Other].IsSet() ? Data.FindBoardTask(Board, State.Offers[Other].Task) : nullptr;
		if (Task)
		{
			Others.Add(Task);
		}
	}
	TArray<const FBSBoardTaskSpec*> Choice;
	OutScore = MAX_int32;
	for (const FBSBoardTaskSpec& Task : Board.Tasks)
	{
		if (Others.ContainsByPredicate([this, &Task](const FBSBoardTaskSpec* Other) { return Other->Id == Task.Id || BoardTasksMeet(Task, *Other); }))
		{
			continue;
		}
		int32 Score = 0;
		if (FindHeldLike(Board, Task, Board.Id, Place))
		{
			Score += LikeHeldScore;
		}
		if (Others.ContainsByPredicate([&Task](const FBSBoardTaskSpec* Other) { return Other->Kind == Task.Kind; }))
		{
			Score += 100;
		}
		if (Task.Id == Instead)
		{
			Score += 3;
		}
		const bool bHunt = Task.Kind == BoardHunt;
		const int32 Off = Task.Level > Level + 1 ? Task.Level - (Level + 1) : bHunt && Task.Level < Level - 2 ? (Level - 2) - Task.Level : 0;
		Score += FMath::Min(Off, 50);
		if (Score < OutScore)
		{
			OutScore = Score;
			Choice.Reset();
		}
		if (Score == OutScore)
		{
			Choice.Add(&Task);
		}
	}
	return Choice.Num() > 0 ? Choice[Random.RandRange(0, Choice.Num() - 1)] : nullptr;
}

void UBSQuestSubsystem::PinBoardPlace(const FBSBoardSpec& Board, FBSBoardState& State, int32 Place, FName Instead, FRandomStream& Random)
{
	State.Offers.SetNum(FMath::Max(State.Offers.Num(), FBSBoardSpec::Places));
	if (!State.Offers.IsValidIndex(Place) || State.Offers[Place].bTaken)
	{
		return;
	}
	int32 Score = 0;
	const FBSBoardTaskSpec* Task = ChooseBoardTask(Board, State, Place, Instead, Random, Score);
	if (!Task)
	{
		State.Offers[Place] = FBSBoardNotice();
		UE_LOG(LogBrokenSky, Warning, TEXT("Board %s: no task for place %d (every task is in another place)"), *Board.Id.ToString(), Place + 1);
		if (Served)
		{
			Served->bBoardsPinned = false;   // (no task may hang there for him yet: PinServedBoards tries again; online-h)
		}
		return;
	}
	// Somebody of the village whom no other place names, and nobody who has just thanked the hero for one.
	TArray<FName> Busy = State.Recent;
	for (int32 Other = 0; Other < State.Offers.Num(); ++Other)
	{
		if (Other != Place && State.Offers[Other].IsSet())
		{
			Busy.AddUnique(State.Offers[Other].Reporter);
		}
	}
	State.Offers[Place] = MakeBoardNotice(Board, *Task, State, Busy, Random);
	if (Score >= LikeHeldScore)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Board %s: place %d has %s, which names what a notice the hero holds names: the board has no other task; it waits until that one is done"),
			*Board.Id.ToString(), Place + 1, *Task->Id.ToString());
	}
}

void UBSQuestSubsystem::FillBoardQuest(const FBSBoardSpec& Board, int32 Place, const FBSBoardNotice& Notice)
{
	const int32* Index = Board.QuestIds.IsValidIndex(Place) ? Data.BoardQuestIndex.Find(Board.QuestIds[Place]) : nullptr;
	const FBSBoardTaskSpec* Task = Data.FindBoardTask(Board, Notice.Task);
	if (!Index || !Task)
	{
		return;
	}
	if (!Served && FBSNet::IsDedicatedServer(GetWorld()))
	{
		// (A server fills only a hero's own copy: the data's is every hero's, and stays as the data made it.)
		UE_LOG(LogBrokenSky, Error, TEXT("Quests: board %s place %d filled on the server for no hero (online-h): left as it is"), *Board.Id.ToString(), Place + 1);
		return;
	}
	// Online, each hero's own (online-h): the served hero's copy of the boards' quests, made from the data's the first time.
	if (Served && Served->BoardQuests.Num() != Data.BoardQuests.Num())
	{
		Served->BoardQuests = Data.BoardQuests;
	}
	FBSQuestSpec& Quest = Served ? Served->BoardQuests[*Index] : Data.BoardQuests[*Index];
	Quest.Title = Task->Title;
	Quest.Region = BoardRegion;
	Quest.Level = Notice.Level;
	Quest.Giver = NAME_None;
	Quest.TurnIn = Notice.Reporter;
	Quest.Experience = Notice.Experience;
	Quest.Silver = Notice.Silver;
	Quest.RewardItems.Reset();
	if (!Notice.Accessory.IsNone())
	{
		Quest.RewardItems.Add({ Notice.Accessory, 1 });
	}
	Quest.ChooseOne.Reset();
	Quest.AcceptItems.Reset();
	Quest.OfferText = Task->Notice;
	Quest.LogText = Task->Notice;
	Quest.ProgressText = !Task->Progress.IsEmpty() ? Task->Progress : FString(BSLOC("The notice is still on the board. I will be glad when it is done."));
	const TArray<FString>* Thanks = Data.BoardThanks.Find(Notice.Reporter);
	Quest.CompletionText = Thanks && Thanks->Num() > 0 ? (*Thanks)[Notice.Thanks % Thanks->Num()] : FString(BSLOC("Done, and well done. Thank you."));

	FBSQuestObjectiveSpec Objective;
	Objective.Id = FName(TEXT("o1"));
	Objective.Count = Notice.Count;
	Objective.Tracker = Task->Line;
	Objective.Where = Task->Place;
	if (Task->Kind == BoardHunt)
	{
		Objective.Type = FName(TEXT("kill"));
		Objective.TargetKind = FName(TEXT("creature"));
		Objective.AlsoCounts = Task->AlsoCounts;
	}
	else if (Task->Kind == BoardGather)
	{
		Objective.Type = FName(TEXT("collect"));
		Objective.TargetKind = FName(TEXT("object"));
		const FBSQuestObjectSpec* Object = Data.Objects.Find(Task->Target);
		Objective.Item = Object ? Object->Gives : NAME_None;
	}
	else
	{
		Objective.Type = FName(TEXT("deliver"));
		Objective.TargetKind = FName(TEXT("npc"));
		Objective.Item = Task->Item;
		Objective.Count = 1;
		if (!Task->Item.IsNone())
		{
			Quest.AcceptItems.Add({ Task->Item, 1 });
		}
	}
	Objective.TargetId = Task->Target;
	Objective.Say = Task->Say;
	FBSQuestStepSpec Step;
	Step.Id = FName(TEXT("s1"));
	Step.Objectives.Add(MoveTemp(Objective));
	Quest.Steps.Reset();
	Quest.Steps.Add(MoveTemp(Step));
	// What points into the steps is gathered anew (the persons a step asks for).
	NeededFrame = 0;
}

void UBSQuestSubsystem::MakeBoardView(const FBSBoardSpec& Board, const FBSBoardNotice& Notice, FBSBoardNoticeView& Out) const
{
	const FBSBoardTaskSpec* Task = Data.FindBoardTask(Board, Notice.Task);
	if (!Task)
	{
		return;
	}
	Out.Kind = Task->Kind;
	Out.Task = Task->Id;
	Out.Target = Task->Target;
	Out.Title = FBSText::Tr(Task->Title);
	Out.Notice = FBSText::Tr(Task->Notice);
	const int32 Count = Task->Kind == BoardDeliver ? 1 : Notice.Count;
	Out.Line = FBSText::Tr(Task->Line).Replace(TEXT("{n}"), TEXT("0")).Replace(TEXT("{total}"), *FString::FromInt(Count));
	Out.Reporter = Notice.Reporter;
	FBSNpcSpec Spec;
	FVector Unused;
	FString PlaceName;
	const UBSNpcSubsystem* People = GetPeople();
	const bool bPlace = People && People->GetNpcSpec(Notice.Reporter, Spec) && !Spec.PlaceId.IsNone() && People->GetPlaceLocation(Spec.PlaceId, Unused, PlaceName) && !PlaceName.IsEmpty();
	// One errand: the task, "then" whom to report to (a carry notice's own person is not the one who pays, bag-001).
	Out.Report = bPlace ? BSFMT("Then report to {Npc} ({Place})", FBSArg::Plain(TEXT("Npc"), NpcName(Notice.Reporter)), { TEXT("Place"), PlaceName })
		: BSFMT("Then report to {Npc}", FBSArg::Plain(TEXT("Npc"), NpcName(Notice.Reporter)));
	Out.Experience = Notice.Experience;
	Out.Silver = Notice.Silver;
	Out.Accessory = Notice.Accessory;
	Out.AccessoryName = Notice.Accessory.IsNone() ? FString() : FBSText::Tr(Data.ItemName(Notice.Accessory));
	Out.Reward = Notice.Accessory.IsNone() ? BSFMT("{Experience} experience and {Silver} silver", { TEXT("Experience"), Notice.Experience }, { TEXT("Silver"), Notice.Silver })
		: BSFMT("{Experience} experience, {Silver} silver and {Item}", { TEXT("Experience"), Notice.Experience }, { TEXT("Silver"), Notice.Silver }, { TEXT("Item"), Data.ItemName(Notice.Accessory) });
}

void UBSQuestSubsystem::GetBoardNotices(TArray<FBSBoardNoticeView>& Out) const
{
	Out.Reset();
	// A joined client: what the window draws now is what a click of it asks for (AskBoardNotices; online-h). A drawing
	// of nothing leaves nothing to ask for.
	const bool bShown = FBSNet::IsJoinedClient(GetWorld());
	if (bShown)
	{
		BoardShownId = NAME_None;
	}
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	const FBSBoardState* State = GetBoardState(OpenBoardId);
	if (!Board || !State)
	{
		return;
	}
	if (bShown)
	{
		BoardShownId = Board->Id;
		BoardShown = State->Offers;
		BoardShownMade = State->Made;
		BoardShownMask = 0;
	}
	for (int32 Place = 0; Place < State->Offers.Num(); ++Place)
	{
		const FBSBoardNotice& Notice = State->Offers[Place];
		const FBSBoardTaskSpec* Task = Notice.IsSet() ? Data.FindBoardTask(*Board, Notice.Task) : nullptr;
		if (!Task)
		{
			continue;
		}
		FBSBoardNoticeView& View = Out.AddDefaulted_GetRef();
		MakeBoardView(*Board, Notice, View);
		View.Place = Place;
		View.bTaken = Notice.bTaken;
		View.bLikeHeld = !Notice.bTaken && FindHeldLike(*Board, *Task, Board->Id, Place) != nullptr;
		View.bMayTake = !Notice.bTaken && !View.bLikeHeld;
		BoardShownMask |= bShown && View.bMayTake && Place < 31 ? (1 << Place) : 0;
	}
}

bool UBSQuestSubsystem::TakeBoardNotice(int32 Index)
{
	if (FBSNet::IsJoinedClient(GetWorld()) && IsKindOpen(TEXT("board")))
	{
		// The server takes it (ServeBoard). One place, and a place of the board (INDEX_NONE is "Take all"'s).
		return Index >= 0 && Index < FBSBoardSpec::Places && AskBoardNotices(Index) > 0;
	}
	if (!FBSNet::RunsWorldRules(GetWorld()))
	{
		return false;
	}
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	FBSBoardState* State = Session ? Session->Boards.Find(OpenBoardId) : nullptr;
	if (!Board || !State || !State->Offers.IsValidIndex(Index) || !State->Offers[Index].IsSet() || !Board->QuestIds.IsValidIndex(Index))
	{
		return false;
	}
	const FBSBoardNotice Notice = State->Offers[Index];
	const FBSBoardTaskSpec* Task = Data.FindBoardTask(*Board, Notice.Task);
	if (!Task)
	{
		return false;
	}
	if (Notice.bTaken)
	{
		Tell(EBSQuestWord::Said, TEXT("board.taken"));
		return false;
	}
	const int32 Level = FMath::Max(PlayerLevel(), 1);
	if (Notice.Level != Level)
	{
		// Pinned for another level (he rose with the window open): the free places get notices of his level, to choose from again.
		FRandomStream Random = BoardRandom(*Board, *State);
		for (int32 Place = 0; Place < State->Offers.Num(); ++Place)
		{
			if (!State->Offers[Place].bTaken && State->Offers[Place].Level != Level)
			{
				PinBoardPlace(*Board, *State, Place, State->Offers[Place].Task, Random);
			}
		}
		BoardChangedAt = Now;
		Tell(EBSQuestWord::Said, TEXT("board.level"));
		Changed();
		return false;
	}
	if (FindHeldLike(*Board, *Task, Board->Id, Index))
	{
		Tell(EBSQuestWord::Said, TEXT("board.like"));
		return false;
	}
	const FName QuestId = Board->QuestIds[Index];
	FillBoardQuest(*Board, Index, Notice);
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	Session->Progress.Remove(QuestId);
	Session->AcceptOrder.Remove(QuestId);
	// Marked before the quest starts, so that nothing the start sets off finds its quest in the log and its place free.
	State->Offers[Index].bTaken = true;
	if (!Quest || !StartQuest(*Quest))
	{
		State->Offers[Index].bTaken = false;
		return false;
	}
	Note(FString::Printf(TEXT("board %s: notice %d taken: %s x%d, report to %s, %d experience, %d silver%s%s (quest %s)"), *Board->Id.ToString(), Index + 1, *Notice.Task.ToString(),
		Notice.Count, *Notice.Reporter.ToString(), Notice.Experience, Notice.Silver, Notice.Accessory.IsNone() ? TEXT("") : TEXT(", "),
		Notice.Accessory.IsNone() ? TEXT("") : *Notice.Accessory.ToString(), *QuestId.ToString()));
	BoardChangedAt = Now;
	AskSave(TEXT("a notice taken from a board"));
	Changed();
	return true;
}

int32 UBSQuestSubsystem::TakeAllBoardNotices()
{
	if (FBSNet::IsJoinedClient(GetWorld()) && IsKindOpen(TEXT("board")))
	{
		return AskBoardNotices(INDEX_NONE);   // the server takes them (ServeBoard); here: how many were free to ask for
	}
	// Every free place in turn, each looked at again when its turn comes: one taken may make the next name the same (a save
	// of before board-002); that one is passed over and the next still taken.
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	const UBSQuestSession* Session = GetSession();
	const FBSBoardState* Start = Session ? Session->Boards.Find(OpenBoardId) : nullptr;
	const int32 Places = Start ? Start->Offers.Num() : 0;
	int32 Taken = 0;
	bool bAny = false;
	for (int32 Place = 0; Board && Place < Places; ++Place)
	{
		const FBSBoardState* State = Session->Boards.Find(OpenBoardId);
		const FBSBoardNotice* Notice = State && State->Offers.IsValidIndex(Place) ? &State->Offers[Place] : nullptr;
		const FBSBoardTaskSpec* Task = Notice && Notice->IsSet() && !Notice->bTaken ? Data.FindBoardTask(*Board, Notice->Task) : nullptr;
		// (TakeAllMask: every place, but on a server for a joined client's "Take all", only those his window showed he may
		// take; online-h.)
		if (!Task || (Served && Place < 31 && (TakeAllMask & (1 << Place)) == 0) || FindHeldLike(*Board, *Task, Board->Id, Place))
		{
			continue;
		}
		bAny = true;
		if (!TakeBoardNotice(Place))
		{
			// His log is full, or the notices were pinned anew for his level: what it said in red stands; he chooses again.
			break;
		}
		++Taken;
	}
	if (!bAny)
	{
		Tell(EBSQuestWord::Said, TEXT("board.none"));
	}
	Note(FString::Printf(TEXT("board %s: Take all: %d of %d notices taken"), *OpenBoardId.ToString(), Taken, Places));
	return Taken;
}

int64 UBSQuestSubsystem::TotalExperience() const
{
	const UBSCombatComponent* Player = GetPlayerCombat();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Player || !Combat)
	{
		return 0;
	}
	int64 Total = Player->GetExperience();
	const TArray<int32>& Curve = Combat->GetData().XpToNext;
	for (int32 Level = 1; Level < Player->GetLevel() && Curve.IsValidIndex(Level - 1); ++Level)
	{
		Total += Curve[Level - 1];
	}
	return Total;
}

int64 UBSQuestSubsystem::PurseSilver() const
{
	const UBSInventoryComponent* Bag = GetBag();
	return Bag ? Bag->GetMoney() : 0;
}

int32 UBSQuestSubsystem::BagAccessories() const
{
	const UBSInventoryComponent* Bag = GetBag();
	return Bag && !LastBoardPaid.Accessory.IsNone() ? Bag->CountOf(LastBoardPaid.Accessory) : 0;
}

void UBSQuestSubsystem::BoardHandedIn(const FBSQuestSpec& Quest)
{
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = Data.FindBoardOfQuest(Quest.Id);
	FBSBoardState* State = Session && Board ? Session->Boards.Find(Board->Id) : nullptr;
	const int32 Place = Board ? Board->PlaceOfQuest(Quest.Id) : INDEX_NONE;
	if (!Session || !Board || !State || Place == INDEX_NONE)
	{
		return;
	}
	// Not done for good: the notice is off the board, and its place's quest is free for the next.
	Session->Progress.Remove(Quest.Id);
	Session->AcceptOrder.Remove(Quest.Id);
	++State->HandedIn;
	State->Offers.SetNum(FMath::Max(State->Offers.Num(), FBSBoardSpec::Places));
	const FBSBoardNotice Done = State->Offers[Place];
	State->Offers[Place] = FBSBoardNotice();
	State->Recent.Remove(Done.Reporter);
	State->Recent.Add(Done.Reporter);
	if (State->Recent.Num() > 3)
	{
		State->Recent.RemoveAt(0);
	}
	// A new notice in its place at once; the other two stay as they are (board-002).
	FRandomStream Random = BoardRandom(*Board, *State);
	PinBoardPlace(*Board, *State, Place, Done.Task, Random);
	Note(FString::Printf(TEXT("board %s: %s handed in to %s (number %d); a new notice in place %d: %s"), *Board->Id.ToString(), *Done.Task.ToString(), *Done.Reporter.ToString(),
		State->HandedIn, Place + 1, *DescribeBoardPlaces(*State)));
	AskSave(TEXT("a board's notice handed in"));
}

void UBSQuestSubsystem::BoardGivenUp(FName QuestId)
{
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = Data.FindBoardOfQuest(QuestId);
	FBSBoardState* State = Session && Board ? Session->Boards.Find(Board->Id) : nullptr;
	const int32 Place = Board ? Board->PlaceOfQuest(QuestId) : INDEX_NONE;
	if (!State || Place == INDEX_NONE)
	{
		return;
	}
	// Given up from the log (board-002): its place gets a new notice too. On a server only a notice he took, never a free
	// one (online-h); single player as before.
	State->Offers.SetNum(FMath::Max(State->Offers.Num(), FBSBoardSpec::Places));
	if (Served && (!State->Offers[Place].IsSet() || !State->Offers[Place].bTaken))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Board %s: %s given up, but its place %d holds no notice he took: left as it is"), *Board->Id.ToString(), *QuestId.ToString(), Place + 1);
		return;
	}
	const FBSBoardNotice Dropped = State->Offers[Place];
	State->Offers[Place] = FBSBoardNotice();
	FRandomStream Random = BoardRandom(*Board, *State);
	PinBoardPlace(*Board, *State, Place, Dropped.Task, Random);
	Note(FString::Printf(TEXT("board %s: %s given up; a new notice in place %d: %s"), *Board->Id.ToString(), *Dropped.Task.ToString(), Place + 1, *DescribeBoardPlaces(*State)));
	AskSave(TEXT("a board's notice given up"));
}

void UBSQuestSubsystem::SyncBoards()
{
	UBSQuestSession* Session = GetSession();
	if (!Session || !EnsureData())
	{
		return;
	}
	for (const FBSBoardSpec& Board : Data.Boards)
	{
		FBSBoardState& State = Session->Boards.FindOrAdd(Board.Id);
		// A notice of a task or for a villager the board no longer has (the data changed since the save) cannot be done.
		auto Stale = [this, &Board](const FBSBoardNotice& Notice) { return !Data.FindBoardTask(Board, Notice.Task) || !Board.Reporters.Contains(Notice.Reporter); };
		bool bEmpty = State.Offers.Num() < FBSBoardSpec::Places;
		State.Offers.SetNum(FBSBoardSpec::Places);
		for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
		{
			const FName QuestId = Board.QuestIds.IsValidIndex(Place) ? Board.QuestIds[Place] : NAME_None;
			FBSBoardNotice& Notice = State.Offers[Place];
			const bool bStale = Notice.IsSet() && Stale(Notice);
			if (Notice.bTaken && bStale)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Board %s: the notice taken in place %d (%s, to %s) is no task or villager of the board any more; it is dropped"), *Board.Id.ToString(),
					Place + 1, *Notice.Task.ToString(), *Notice.Reporter.ToString());
				Notice = FBSBoardNotice();
				Session->Progress.Remove(QuestId);
				Session->AcceptOrder.Remove(QuestId);
			}
			const FBSQuestProgress* Progress = Session->Progress.Find(QuestId);
			if (Progress && Progress->State == EBSQuestState::Done)
			{
				// Saved between the payment and the board's own end: the notice was handed in (counted as BoardHandedIn does).
				Session->Progress.Remove(QuestId);
				Session->AcceptOrder.Remove(QuestId);
				if (Notice.IsSet())
				{
					++State.HandedIn;
					State.Recent.Remove(Notice.Reporter);
					State.Recent.Add(Notice.Reporter);
					while (State.Recent.Num() > 3)
					{
						State.Recent.RemoveAt(0);
					}
				}
				Notice = FBSBoardNotice();
			}
			if (Notice.bTaken)
			{
				FillBoardQuest(Board, Place, Notice);
				if (!Session->Progress.Contains(QuestId))
				{
					Notice.bTaken = false;   // its quest left the log (an older save): the notice is free again
				}
			}
			else if (Session->Progress.Contains(QuestId))
			{
				Session->Progress.Remove(QuestId);
				Session->AcceptOrder.Remove(QuestId);
			}
			if (!Notice.bTaken && Notice.IsSet() && Stale(Notice))
			{
				Notice = FBSBoardNotice();
			}
			bEmpty |= !Notice.IsSet();
		}
		if (bEmpty)
		{
			// Pinned for the hero's level: not while a save is being read or before the hero has a body (the level is
			// his saved one only then); the tick pins them a frame later (bBoardsPending).
			if (GetPlayerCombat() && !bRestoring)
			{
				FRandomStream Random = BoardRandom(Board, State);
				for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
				{
					if (!State.Offers[Place].IsSet())
					{
						PinBoardPlace(Board, State, Place, NAME_None, Random);
					}
				}
			}
			else
			{
				bBoardsPending = true;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ online (online-h)
//
// Each player's own notices (piece H, lane light, 10 Dec 2026). Online the server keeps every hero's boards in his own book
// (UBSQuestServed::Book, as single player keeps them in the save's session), pins them for his level, and fills each
// place's quest from his own notice into his own copy of the boards' quests (UBSQuestServed::BoardQuests, which
// FBSQuestData::Find finds while the rules act for him): two heroes at one board each see, take, count and hand in only
// their own. His client is told his notices with his own state (BSQuestOnlineKinds.cpp: OwnBoard) and asks for the
// taking ("quest.board"); the count and the hand-in are the quests' own requests, as for any quest.

int32 UBSQuestSubsystem::NextServedNumber() const
{
	// (Above 0 always: after the last int32 it starts again at 1, long after any notice of those first numbers is gone.)
	ServedNoticeNumber = ServedNoticeNumber < MAX_int32 ? ServedNoticeNumber + 1 : 1;
	return ServedNoticeNumber;
}

// "Take all" online names the places it may take by a bit for each (BoardShownMask, TakeAllMask).
static_assert(FBSBoardSpec::Places <= 31, "a board's places must fit the bits of one int32");

int32 UBSQuestSubsystem::AskBoard(const TCHAR* Verb, FName BoardId, int32 Place, FName Task, int32 Number)
{
	FBSNetArgs Args;
	Args.AddName(FName(Verb)).AddName(BoardId).AddName(Task).AddInt(Place).AddInt(Number);
	const int32 Asked = AskKind(TEXT("quest.board"), Args);
	if (Asked != 0)
	{
		BoardAsksOpen.Add(Asked);
		BoardLastAskNumber = Number;
	}
	// ("all" carries the places' bits where "take" carries the place.)
	const bool bAll = FCString::Strcmp(Verb, TEXT("all")) == 0;
	Note(FString::Printf(TEXT("board %s: %s%s asked of the server%s"), *BoardId.ToString(), Verb,
		bAll ? *FString::Printf(TEXT(" (the board as made to %d, the places' bits 0x%x)"), Number, static_cast<uint32>(Place))
			: Place == INDEX_NONE ? TEXT("")
			: *FString::Printf(TEXT(" notice %lld (%s, number %d)"), static_cast<int64>(Place) + 1, *Task.ToString(), Number),
		Asked ? TEXT("") : TEXT(" (not sent)")));
	return Asked;
}

int32 UBSQuestSubsystem::AskBoardNotices(int32 Index)
{
	// The notice in place Index of the open board, or every free one (INDEX_NONE), as the server told them. Each one's
	// quest is filled here from its notice, so that the log, the tracker and the server's words have its title and its
	// step at once; the server fills its own from the same notice. What single player says before taking is said here.
	const UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	const FBSBoardState* State = Session && Board ? Session->Boards.Find(OpenBoardId) : nullptr;
	if (!State)
	{
		return 0;
	}
	// The notices as his window last drew them (the server's word may have come since): only what he saw is asked for.
	// Nothing drawn since this window opened: no click is his yet. (A test word draws first: GetBoardNotices.)
	if (BoardShownId != OpenBoardId)
	{
		Note(FString::Printf(TEXT("board %s: a take before the window drew its notices: nothing asked"), *OpenBoardId.ToString()));
		return 0;
	}
	const TArray<FBSBoardNotice>& Shown = BoardShown;
	if (Index != INDEX_NONE && Shown.IsValidIndex(Index) && Shown[Index].bTaken)
	{
		SayKind(TEXT("board.taken"), NAME_None, 0);
		return 0;
	}
	// One notice, drawn as one he may not take (he holds its like): what single player says, and nothing asked. Only the
	// places the window drew as his to take are ever asked for, one or all (BoardShownMask).
	const auto DrawnMay = [this](int32 Place) { return Place >= 0 && Place < 31 && (BoardShownMask & (1 << Place)) != 0; };
	if (Index != INDEX_NONE && Shown.IsValidIndex(Index) && Shown[Index].IsSet() && !DrawnMay(Index))
	{
		SayKind(TEXT("board.like"), NAME_None, 0);
		return 0;
	}
	int32 Free = 0;
	for (int32 Place = 0; Place < Shown.Num(); ++Place)
	{
		const FBSBoardNotice& Notice = Shown[Place];
		const bool bMay = DrawnMay(Place) && (Index == INDEX_NONE || Place == Index);
		if (bMay && Notice.IsSet() && !Notice.bTaken && Board->QuestIds.IsValidIndex(Place))
		{
			// Its quest is filled here only while the notice he saw is still the one his state has in that place. A word
			// from the server since may have put another there: then the ask still names the one he saw, the server
			// refuses it (NotYours), and nothing of the old notice is written into his quest.
			const bool bStill = State->Offers.IsValidIndex(Place) && State->Offers[Place].Number == Notice.Number && State->Offers[Place].Task == Notice.Task;
			if (bStill)
			{
				FillBoardQuest(*Board, Place, Notice);
			}
			++Free;
		}
	}
	if (Free == 0)
	{
		SayKind(TEXT("board.none"), NAME_None, 0);
		return 0;
	}
	// "take" names the notice he saw (its task and number); "all" the board as he saw it (its count of notices made, and
	// the places it showed he may take, a bit for each, in the place's stead).
	const FName Task = Index == INDEX_NONE ? NAME_None : Shown[Index].Task;
	const int32 Number = Index == INDEX_NONE ? BoardShownMade : Shown[Index].Number;
	return AskBoard(Index == INDEX_NONE ? TEXT("all") : TEXT("take"), OpenBoardId, Index == INDEX_NONE ? BoardShownMask : Index, Task, Number) != 0 ? Free : 0;
}

int32 UBSQuestSubsystem::CheatClickUndrawn(int32 Place, int32 LikePlace, FString& OutSaid)
{
	UBSQuestSession* Session = GetSession();
	FBSBoardState* State = Session ? Session->Boards.Find(OpenBoardId) : nullptr;
	if (!FBSNet::IsJoinedClient(GetWorld()) || !State || Place == LikePlace || !State->Offers.IsValidIndex(Place) || !State->Offers.IsValidIndex(LikePlace)
		|| !State->Offers[Place].IsSet() || State->Offers[Place].bTaken || !State->Offers[LikePlace].bTaken)
	{
		OutSaid = TEXT("no open board here with a free notice in the place and a taken one in the other");
		return -1;
	}
	auto ViewOf = [Place](const TArray<FBSBoardNoticeView>& Drawn) { return Drawn.FindByPredicate([Place](const FBSBoardNoticeView& Each) { return Each.Place == Place; }); };
	// First as it is: his to take.
	TArray<FBSBoardNoticeView> Drawn;
	GetBoardNotices(Drawn);
	const FBSBoardNoticeView* First = ViewOf(Drawn);
	if (!First || !First->bMayTake)
	{
		OutSaid = FString::Printf(TEXT("notice %d is not drawn as his to take before the like is set"), Place + 1);
		return -1;
	}
	// Drawn while the taken notice asks for the same (on this machine alone), then set back without drawing again.
	const FBSBoardNotice Seen = State->Offers[Place];
	const FName Was = State->Offers[LikePlace].Task;
	State->Offers[LikePlace].Task = State->Offers[Place].Task;
	GetBoardNotices(Drawn);
	State->Offers[LikePlace].Task = Was;
	const FBSBoardNoticeView* Like = ViewOf(Drawn);
	const bool bDrawnLike = Like && Like->bLikeHeld && !Like->bMayTake;
	const int32 AsksBefore = BoardAsksOpen.Num();
	const int32 ToldBefore = ErrorsShown;
	const bool bQueued = TakeBoardNotice(Place);
	const int32 Asked = BoardAsksOpen.Num() - AsksBefore;
	const int32 Told = ErrorsShown - ToldBefore;
	const bool bStillFree = State->Offers.IsValidIndex(Place) && State->Offers[Place].Number == Seen.Number && !State->Offers[Place].bTaken;
	// (Its words: the like line of the string tables, as SayKind tells it, and nothing else.)
	const bool bLikeLine = LastErrorShown == BSLOC("A notice you hold asks for the same. Finish it first");
	OutSaid = FString::Printf(TEXT("notice %d drawn as his to take, then (notice %d asking for the same) as %s; clicked with notice %d as it was again, nothing drawn since: %s, %d ask(s) sent, %d refusal(s) told (the last: \"%s\"), the notice %s"),
		Place + 1, LikePlace + 1, bDrawnLike ? TEXT("one he holds the like of, not his to take") : Like ? TEXT("still his to take (the like was not drawn)") : TEXT("missing"), LikePlace + 1,
		bQueued ? TEXT("a request queued") : TEXT("nothing queued"), Asked, Told, *LastErrorShown, bStillFree ? TEXT("still free") : TEXT("changed"));
	return bDrawnLike && bStillFree && Told == 1 && bLikeLine ? Asked + (bQueued ? 1 : 0) : -1;
}

bool UBSQuestSubsystem::CheatClickStale(int32 Place, FString& OutSaid)
{
	UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(OpenBoardId) : nullptr;
	FBSBoardState* State = Session && Board ? Session->Boards.Find(OpenBoardId) : nullptr;
	if (!FBSNet::IsJoinedClient(GetWorld()) || !State || !State->Offers.IsValidIndex(Place) || !State->Offers[Place].IsSet() || State->Offers[Place].bTaken
		|| !Board->QuestIds.IsValidIndex(Place))
	{
		OutSaid = TEXT("no open board here with a free notice in that place");
		return false;
	}
	TArray<FBSBoardNoticeView> Drawn;
	GetBoardNotices(Drawn);
	const FBSBoardNoticeView* View = Drawn.FindByPredicate([Place](const FBSBoardNoticeView& Each) { return Each.Place == Place; });
	if (!View || !View->bMayTake)
	{
		OutSaid = FString::Printf(TEXT("notice %d is not drawn as his to take"), Place + 1);
		return false;
	}
	// Another notice in its place since the drawing: the same task, another number, another reporter (one of the other
	// places', or a person of the board's), its quest filled from it.
	const FBSBoardNotice Seen = State->Offers[Place];
	FBSBoardNotice Other = Seen;
	Other.Number = Seen.Number + 100000;
	for (const FBSBoardNotice& Each : State->Offers)
	{
		if (Each.IsSet() && Each.Reporter != Seen.Reporter)
		{
			Other.Reporter = Each.Reporter;
			break;
		}
	}
	if (Other.Reporter == Seen.Reporter)
	{
		OutSaid = TEXT("no other reporter on this board to put in the notice's stead");
		return false;
	}
	State->Offers[Place] = Other;
	FillBoardQuest(*Board, Place, Other);
	const int32 AsksBefore = BoardAsksOpen.Num();
	const bool bQueued = TakeBoardNotice(Place);
	const bool bAsked = BoardAsksOpen.Num() > AsksBefore;
	const FBSQuestSpec* Quest = Data.Find(Board->QuestIds[Place]);
	const FName TurnIn = Quest ? Quest->TurnIn : NAME_None;
	State->Offers[Place] = Seen;   // (as the server has it: his own state's next word says so too)
	if (!bAsked)
	{
		FillBoardQuest(*Board, Place, Seen);   // (nothing asked: his quest of that place as the notice he has)
	}
	const bool bOk = bQueued && bAsked && BoardLastAskNumber == Seen.Number && TurnIn == Other.Reporter;
	OutSaid = FString::Printf(TEXT("notice %d drawn (number %d, to %s); then notice number %d to %s in its place; clicked with nothing drawn since: %s, the ask names number %d, his quest names %s"),
		Place + 1, Seen.Number, *Seen.Reporter.ToString(), Other.Number, *Other.Reporter.ToString(), bAsked ? TEXT("asked") : TEXT("nothing asked"),
		bAsked ? BoardLastAskNumber : 0, *TurnIn.ToString());
	return bOk;
}

int32 UBSQuestSubsystem::CheatAskBoard(FName Verb, FName BoardId, int32 Place, FName Task, FString& OutSaid)
{
	const int32 Index = Place - 1;
	const UBSQuestSession* Session = GetSession();
	const FBSBoardSpec* Board = EnsureData() ? Data.FindBoard(BoardId) : nullptr;
	const FBSBoardState* State = Session && Board ? Session->Boards.Find(BoardId) : nullptr;
	const FBSBoardNotice* Notice = State && State->Offers.IsValidIndex(Index) && State->Offers[Index].IsSet() ? &State->Offers[Index] : nullptr;
	if (!Board || !FBSNet::IsJoinedClient(GetWorld()))
	{
		OutSaid = Board ? TEXT("only a joined client sends it") : TEXT("no such board");
		return 0;
	}
	if (Verb == TEXT("open") || Verb == TEXT("all") || Verb == TEXT("allold") || Verb == TEXT("allmask"))
	{
		// (allold: "all" for the board as it was one notice ago, as a request sent before the last pin arrives; allmask:
		// "all" for the places of the bits of Place only, as a window that showed only those; "all": every place.)
		const int32 Made = State ? State->Made - (Verb == TEXT("allold") ? 1 : 0) : 0;
		const int32 Mask = Verb == TEXT("allmask") ? Place : INDEX_NONE;
		// (Each free notice it asks for has its quest filled here first, as the window's ask does, so that the server's
		// "quest accepted" names its title.)
		for (int32 Each = 0; Verb != TEXT("open") && State && Each < State->Offers.Num() && Each < 31; ++Each)
		{
			const FBSBoardNotice& Free = State->Offers[Each];
			if (Free.IsSet() && !Free.bTaken && Board->QuestIds.IsValidIndex(Each) && (Mask & (1 << Each)) != 0)
			{
				FillBoardQuest(*Board, Each, Free);
			}
		}
		OutSaid = FString::Printf(TEXT("%s asked (the board as made to %d, the places' bits %d)"), *Verb.ToString(), Made, Mask);
		return AskBoard(Verb == TEXT("open") ? TEXT("open") : TEXT("all"), BoardId, Mask, NAME_None, Made);
	}
	if (Verb == TEXT("thing"))
	{
		// Before the thing Task's point Place (from 1), facing it, as a player walks up to it: a BSQuestUse then uses it.
		FVector At;
		FVector Stand;
		float Yaw = 0.f;
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
		if (Hero && GetThingLocation(Task, Place - 1, At))
		{
			// (On its far side as he comes, looking back at it: the near side of the meadow's third patch is a slope the
			// server's guard refuses to stand on, its far side is not.)
			const float Toward = (Hero->GetActorLocation() - At).Rotation().Yaw;
			if (FindStandBeside(At, 150.f, Toward, Stand, Yaw))
			{
				const FString Word = FString::Printf(TEXT("BSNetPlace %.0f %.0f ground %.0f"), Stand.X, Stand.Y, Yaw);
				Controller->ConsoleCommand(Word);
				OutSaid = FString::Printf(TEXT("%s, before %s #%d"), *Word, *Task.ToString(), Place);
				return 1;
			}
		}
		OutSaid = FString::Printf(TEXT("no place to stand before %s #%d"), *Task.ToString(), Place);
		return 0;
	}
	if (Verb == TEXT("keep") && Notice)
	{
		// (A notice he holds, kept to be asked for again once it is gone: "takekept".)
		BoardKept = *Notice;
		OutSaid = FString::Printf(TEXT("kept: place %d, %s number %d"), Place, *Notice->Task.ToString(), Notice->Number);
		return 1;
	}
	if (Verb == TEXT("takekept"))
	{
		// The kept notice's number with the task of his notice there now: only the number can tell the server it is gone.
		if (BoardKept.Number <= 0 || !Notice)
		{
			OutSaid = TEXT("no notice was kept, or none is there now");
			return 0;
		}
		OutSaid = FString::Printf(TEXT("take asked of the kept notice's number %d (it was %s) with the task of his notice there now: place %d, %s number %d"), BoardKept.Number,
			*BoardKept.Task.ToString(), Place, *Notice->Task.ToString(), Notice->Number);
		return AskBoard(TEXT("take"), BoardId, Index, Notice->Task, BoardKept.Number);
	}
	if (Verb == TEXT("take") && Task == TEXT("others") && Notice)
	{
		// His own notice's place and task with every number near its own, his not among them: the server gives each notice
		// a number of its own over every hero's, so another hero's notice of the same task in the same place is one of them.
		int32 Asked = 0;
		for (int32 Offset = -3; Offset <= 3; ++Offset)
		{
			Asked += Offset != 0 && AskBoard(TEXT("take"), BoardId, Index, Notice->Task, Notice->Number + Offset) != 0 ? 1 : 0;
		}
		OutSaid = FString::Printf(TEXT("take asked %d times: place %d, %s, the numbers %d to %d but his own %d"), Asked, Place, *Notice->Task.ToString(), Notice->Number - 3, Notice->Number + 3, Notice->Number);
		return Asked;
	}
	if (Verb == TEXT("take"))
	{
		FName Asked = Task;
		if (Task == TEXT("mine"))
		{
			Asked = Notice ? Notice->Task : NAME_None;
		}
		else if (Task == TEXT("notmine"))
		{
			Asked = NAME_None;
			for (const FBSBoardTaskSpec& Each : Board->Tasks)
			{
				if (!Notice || Each.Id != Notice->Task)
				{
					Asked = Each.Id;
					break;
				}
			}
		}
		// (oldnumber: his own notice there, by the number of the notice before it, as a request sent before a new pin.)
		const int32 Number = Notice ? Notice->Number - (Task == TEXT("oldnumber") ? 1 : 0) : 0;
		Asked = Task == TEXT("oldnumber") && Notice ? Notice->Task : Asked;
		OutSaid = FString::Printf(TEXT("take asked: place %d, %s number %d (his notice there: %s number %d%s)"), Place, *Asked.ToString(), Number,
			Notice ? *Notice->Task.ToString() : TEXT("none"), Notice ? Notice->Number : 0, Notice && Notice->bTaken ? TEXT(", taken") : TEXT(""));
		return AskBoard(TEXT("take"), BoardId, Index, Asked, Number);
	}
	if (Verb == TEXT("talk") && Notice)
	{
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const FString Word = FString::Printf(TEXT("BSNpcTalk %s"), *Notice->Reporter.ToString());
		if (Controller)
		{
			Controller->ConsoleCommand(Word);
		}
		OutSaid = Word;
		return Controller ? 1 : 0;
	}
	if ((Verb == TEXT("turnin") || Verb == TEXT("goto")) && Notice && Board->QuestIds.IsValidIndex(Index))
	{
		if (Verb == TEXT("turnin"))
		{
			const FName QuestId = Board->QuestIds[Index];
			const bool bSent = FBSNetRequests::Send(GetWorld(), TEXT("quest.turnin"), FBSNetArgs().AddName(QuestId).AddName(Notice->Reporter).AddName(NAME_None).AddInt(++LastAsk));
			OutSaid = FString::Printf(TEXT("%s handed in to %s asked (its state here: %s)"), *QuestId.ToString(), *Notice->Reporter.ToString(), *UEnum::GetValueAsString(GetQuestState(QuestId)));
			return bSent ? LastAsk : 0;
		}
		FVector At;
		const UBSNpcSubsystem* People = GetPeople();
		const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
		FVector Stand;
		float Yaw = 0.f;
		// 250 cm before the person on the side he comes from, or the first side round him with ground to stand on (never
		// the fountain's rim), facing him. At the height of the floor found there, not "ground": that is the highest
		// surface, and a person under a roof (Bolka at his forge) would have him put on the roof.
		if (People && Hero && People->GetNpcLocation(Notice->Reporter, At) && FindStandBeside(At, 250.f, (At - Hero->GetActorLocation()).Rotation().Yaw, Stand, Yaw))
		{
			const FString Word = FString::Printf(TEXT("BSNetPlace %.0f %.0f %.0f %.0f"), Stand.X, Stand.Y, Stand.Z + Hero->GetSimpleCollisionHalfHeight() + 5.0, Yaw);
			const_cast<APlayerController*>(Controller)->ConsoleCommand(Word);
			OutSaid = FString::Printf(TEXT("%s, before %s"), *Word, *Notice->Reporter.ToString());
			return 1;
		}
	}
	OutSaid = TEXT("no notice there, or no such word");
	return 0;
}

bool UBSQuestSubsystem::IsAtBoard(const UBSQuestServed& For, const FBSBoardSpec& Board, FString& OutWhy)
{
	const AActor* Hero = For.Hero.Get();
	if (!Hero || !For.Unit.IsValid() || For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	// As near as the board's window stays open in single player (BoardWindowRange), and the slack a request has for the
	// server's place of him.
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const double Reach = Settings->BoardWindowRange + 200.0;
	double Nearest = -1.0;
	double Up = 0.0;
	for (FBSQuestThing& Thing : Things)
	{
		// (On the ground first: a server places the things with no body, at the design's height until then.)
		if (Thing.bCreature || Thing.Id != Board.Object || !GroundThing(Thing))
		{
			continue;
		}
		if (FVector::DistSquared2D(Thing.Pos, Feet) <= FMath::Square(Reach) && FMath::Abs(Thing.Pos.Z - Feet.Z) <= 500.0)
		{
			return true;
		}
		const double Apart = FVector::Dist2D(Thing.Pos, Feet);
		if (Nearest < 0.0 || Apart < Nearest)
		{
			Nearest = Apart;
			Up = Thing.Pos.Z - Feet.Z;
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: %s is %.0f cm from the board %s, %.0f cm below it (within %.0f, and 500 up or down, is near): too far"), *GetNameSafe(Hero), Nearest,
		*Board.Id.ToString(), Up, Reach);
	OutWhy = TEXT("TooFar");
	return false;
}

bool UBSQuestSubsystem::ServeBoard(UBSQuestServed& For, FName Verb, FName BoardId, int32 Place, FName Task, int32 Number, int32& OutCount, FString& OutWhy)
{
	OutCount = 0;
	const FBSBoardSpec* Board = EnsureData() && IsKindOpen(TEXT("board")) ? Data.FindBoard(BoardId) : nullptr;
	UBSQuestSession* Session = For.Book;
	if (!Board || !Session)
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// Every board of his pinned first, once (a request may come before the tick has pinned them).
	PinServedBoards(For);
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	if (!IsAtBoard(For, *Board, OutWhy))
	{
		return false;
	}
	// His notices, pinned for his level as the board's window does in single player when it opens.
	FBSBoardState& State = Session->Boards.FindOrAdd(Board->Id);
	if (Verb == TEXT("open") || !State.Offers.ContainsByPredicate([](const FBSBoardNotice& Notice) { return Notice.IsSet(); }))
	{
		const int32 MadeBefore = State.Made;
		RefreshBoard(*Board, State);
		if (State.Made != MadeBefore)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Quests: %s's board %s pinned anew for level %d: %s"), *GetNameSafe(For.Hero.Get()), *Board->Id.ToString(), PlayerLevel(), *DescribeBoardPlaces(State));
		}
		Changed();
	}
	if (Verb == TEXT("open"))
	{
		return true;
	}
	TGuardValue<FName> Open(OpenBoardId, Board->Id);
	if (Verb == TEXT("all"))
	{
		// Every free notice of the board as his window showed it: none pinned since (its count of notices made then).
		if (Number != State.Made)
		{
			OutWhy = TEXT("NotYours");
			return false;
		}
		// Only the places his window showed he may take (Place: a bit for each); a place that became free to take since (he
		// gave up a notice like it on another board) waits for his next look. (What it passes over, it says why through his
		// client, as single player says it.)
		TGuardValue<int32> Mask(TakeAllMask, Place);
		OutCount = TakeAllBoardNotices();
		OutWhy = OutCount > 0 ? FString() : FString(TEXT("NoneFree"));
		return OutCount > 0;
	}
	if (Verb != TEXT("take"))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// The notice his window showed in that place (its task and its number; every notice on a server has a number of its
	// own, never 0), or none of his: another hero's, or one pinned there since he looked, even of the same task.
	if (Number <= 0 || !State.Offers.IsValidIndex(Place) || !State.Offers[Place].IsSet() || State.Offers[Place].Task != Task || State.Offers[Place].Number != Number)
	{
		// Whose notice it names, if another hero's (for the log, and counted when it is his notice in the same place and of
		// the same task: the test's proof that two heroes' notices never share a number). At most a few dozen notices for
		// each request, and the requests are limited (UBSNetSettings::RequestsPerSecond).
		FString Whose;
		bool bTheirsHere = false;
		for (const TObjectPtr<UBSQuestServed>& Other : ServedHeroes)
		{
			const FBSBoardState* Theirs = Other && Other != &For && Other->Book ? Other->Book->Boards.Find(Board->Id) : nullptr;
			for (int32 Each = 0; Theirs && Each < Theirs->Offers.Num() && Number > 0; ++Each)
			{
				if (Theirs->Offers[Each].Number == Number)
				{
					Whose = FString::Printf(TEXT("; it is the number of %s's notice in place %d (%s)"), *GetNameSafe(Other->Hero.Get()), Each + 1, *Theirs->Offers[Each].Task.ToString());
					bTheirsHere |= Each == Place && Theirs->Offers[Each].Task == Task;
				}
			}
		}
		if (bTheirsHere)
		{
			FBSNetRequests::CountFor(TEXT("quest.board_theirs"), For.Hero.Get());
		}
		const FBSBoardNotice* Mine = State.Offers.IsValidIndex(Place) ? &State.Offers[Place] : nullptr;
		UE_LOG(LogBrokenSky, Display, TEXT("Quests: %s asked for notice %lld of %s, %s number %d: his there is %s number %d%s"), *GetNameSafe(For.Hero.Get()), static_cast<int64>(Place) + 1, *Board->Id.ToString(),
			*Task.ToString(), Number, Mine && Mine->IsSet() ? *Mine->Task.ToString() : TEXT("none"), Mine ? Mine->Number : 0, *Whose);
		OutWhy = TEXT("NotYours");
		return false;
	}
	if (State.Offers[Place].bTaken)
	{
		OutWhy = TEXT("Taken");
		return false;
	}
	if (!TakeBoardNotice(Place))
	{
		// (Pinned for another level, a notice he holds asks for the same, or his log is full: its line went to his client.)
		OutWhy = TEXT("NotNow");
		return false;
	}
	OutCount = 1;
	return true;
}

void UBSQuestSubsystem::PinServedBoards(UBSQuestServed& For)
{
	// A hero new to the server: every board gets his notices at once, as a world's start does in single player
	// (SyncBoards), so that a board with a notice for him has its "!" before he opens it. SyncBoards also fills the quest
	// of every notice he holds into his own copy (a book that comes with notices: the server's saved heroes, stage 5).
	// Once for each hero, when he has a body (his level). A board left with a place no task may fill for him yet (each
	// asks what a notice he holds asks) is tried again in 10 s, not every tick; his request at it pins what it can.
	if (!IsKindOpen(TEXT("board")) || !For.Book || For.bBoardsPinned || Now < For.BoardsPinAgain || !For.Unit.IsValid() || !EnsureData())
	{
		return;
	}
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const bool bFirst = !For.bBoardsNumbered;
	auto Sign = [&For]()
	{
		uint32 Sum = 0;
		for (const TPair<FName, FBSBoardState>& Each : For.Book->Boards)
		{
			Sum = HashCombine(HashCombine(Sum, GetTypeHash(Each.Value.Made)), GetTypeHash(Each.Value.HandedIn));
			for (const FBSBoardNotice& Notice : Each.Value.Offers)
			{
				Sum = HashCombine(HashCombine(Sum, GetTypeHash(Notice.Number)), GetTypeHash(Notice.bTaken ? 1 : 0));
			}
		}
		return Sum;
	};
	const uint32 Before = Sign();
	// A book that comes with notices (read from a file, or of another server's): at his first pin every notice gets a
	// number of this server's own count, before his client is told any; numbers are not saved.
	for (TPair<FName, FBSBoardState>& Each : For.Book->Boards)
	{
		for (FBSBoardNotice& Notice : Each.Value.Offers)
		{
			Notice.Number = Notice.IsSet() && (bFirst || Notice.Number <= 0) ? NextServedNumber() : Notice.Number;
		}
	}
	For.bBoardsNumbered = true;
	SyncBoards();
	bool bAll = true;
	for (const FBSBoardSpec& Board : Data.Boards)
	{
		const FBSBoardState* State = For.Book->Boards.Find(Board.Id);
		bAll &= State && !State->Offers.ContainsByPredicate([](const FBSBoardNotice& Notice) { return !Notice.IsSet(); });
	}
	For.bBoardsPinned = bAll;
	For.BoardsPinAgain = bAll ? 0.0 : Now + 10.0;
	// (SyncBoards may mend what the counts do not show: his own state is looked at again either way, and sent if it moved.)
	Changed();
	if (!bFirst && Sign() == Before)
	{
		return;
	}
	const FBSBoardState* Dawnglade = Data.Boards.Num() > 0 ? For.Book->Boards.Find(Data.Boards[0].Id) : nullptr;
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: %s's notices pinned on %d boards at level %d%s; %s: %s"), *GetNameSafe(For.Hero.Get()), For.Book->Boards.Num(), PlayerLevel(),
		bAll ? TEXT("") : TEXT(" (a board has an empty place: tried again in 10 s)"), Data.Boards.Num() > 0 ? *Data.Boards[0].Id.ToString() : TEXT("-"),
		Dawnglade ? *DescribeBoardPlaces(*Dawnglade) : TEXT("-"));
}

bool UBSQuestSubsystem::CheatHandOver(FName QuestId, FName ObjectiveId)
{
	const FBSQuestSpec* Quest = EnsureData() ? Data.Find(QuestId) : nullptr;
	const FBSQuestObjectiveSpec* Objective = Quest ? Data.FindObjective(*Quest, ObjectiveId) : nullptr;
	if (!Objective || GetQuestState(QuestId) != EBSQuestState::Active || (!Objective->Item.IsNone() && !TakeItem(Objective->Item, 1)))
	{
		return false;
	}
	return Advance(QuestId, ObjectiveId, 1);
}

bool UBSQuestSubsystem::GetBoardQuestGoal(FName QuestId, FVector& OutWhere) const
{
	const UBSQuestSession* Session = GetSession();
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	const FBSQuestProgress* Progress = Session ? Session->Progress.Find(QuestId) : nullptr;
	const UBSNpcSubsystem* People = GetPeople();
	if (!Quest || !Progress || !People)
	{
		return false;
	}
	if (Progress->State == EBSQuestState::Active)
	{
		TArray<const FBSQuestObjectiveSpec*> Open;
		GetOpenObjectives(*Quest, *Progress, Open);
		for (const FBSQuestObjectiveSpec* Objective : Open)
		{
			FString Unused;
			if (Objective->TargetKind == FName(TEXT("npc")) ? People->GetNpcLocation(Objective->TargetId, OutWhere)
				: !Objective->Where.IsNone() && People->GetPlaceLocation(Objective->Where, OutWhere, Unused))
			{
				return true;
			}
		}
	}
	return People->GetNpcLocation(Quest->TurnIn, OutWhere);
}

void UBSQuestSubsystem::GetTrackedLines(TArray<FBSQuestTrackerLine>& OutLines, int32& OutFolded) const
{
	TArray<FBSQuestTrackerLine> All;
	GetTrackerLines(All);
	OutLines.Reset();
	OutFolded = 0;
	TArray<FName> Story;
	TArray<FName> Notices;
	for (const FBSQuestTrackerLine& Line : All)
	{
		if (Line.bIsTitle)
		{
			(IsBoardQuest(Line.QuestId) ? Notices : Story).Add(Line.QuestId);
		}
	}
	// The notices nearest the hero first: looked at again every two seconds, or when a notice came or went.
	TArray<FName> Kept = TrackedNoticeOrder.FilterByPredicate([&Notices](FName Id) { return Notices.Contains(Id); });
	if (Now - TrackedOrderAt > 2.0 || Kept.Num() != Notices.Num())
	{
		const UBSCombatComponent* Player = GetPlayerCombat();
		const AActor* Hero = Player ? Player->GetOwner() : nullptr;
		TMap<FName, double> Apart;
		for (const FName& Id : Notices)
		{
			FVector Where;
			Apart.Add(Id, Hero && GetBoardQuestGoal(Id, Where) ? FVector::DistSquared2D(Hero->GetActorLocation(), Where) : TNumericLimits<double>::Max());
		}
		Kept = Notices;
		Kept.StableSort([&Apart](FName A, FName B) { return Apart[A] < Apart[B]; });
		TrackedNoticeOrder = Kept;
		TrackedOrderAt = Now;
	}
	TArray<FName> Shown;
	for (const FName& Id : Story)
	{
		if (Shown.Num() < MaxTrackedQuests)
		{
			Shown.Add(Id);
		}
	}
	int32 NoticesShown = 0;
	for (const FName& Id : Kept)
	{
		if (Shown.Num() < MaxTrackedQuests && NoticesShown < MaxTrackedNotices)
		{
			Shown.Add(Id);
			++NoticesShown;
		}
	}
	OutFolded = Story.Num() + Notices.Num() - Shown.Num();
	for (const FName& Id : Shown)
	{
		for (const FBSQuestTrackerLine& Line : All)
		{
			if (Line.QuestId == Id)
			{
				OutLines.Add(Line);
			}
		}
	}
}
