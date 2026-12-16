// The last kinds of quest online: the seats and their tale, the guild's book, the mount to choose and ride, the two glides, the
// villages' boards, the quest with two endings and the swindler's table. Each kind's rule is in its own file
// (BSQuestSeats.cpp, BSQuestGuild.cpp, BSQuestThings.cpp, BSQuestGlide.cpp, BSQuestBoard.cpp, BSQuestSwindle.cpp);
// here is what they share:
//
//   - which of them is open online (IsKindOnline: WorksOnline asks; a kind stays shut until its test has passed);
//   - the lines these rules say (EBSQuestWord::Said, SayKind): at once in single player, through his client online;
//   - the server's answer to a request of these kinds (EBSQuestWord::Own, AnswerOwn, HearOwn);
//   - each hero's own state besides the book's news, told to his client alone by notices ("quest.own"): the mount he
//     chose, the answer he gave to a quest's choice, his boards' notices, the tallies, the guild's wait. The book's
//     news (lane online's) carries none of it; the two travel apart, so the client keeps this state beside its book
//     and writes it in whenever the two differ (a whole book's news empties the book, and it is written in again);
//   - the server's look at each hero every tick (his seat, his glide, his ride, the grass he offers), and the joined
//     client's own tick of these kinds.
//
// A quest's change to the world is each player's own: nothing here moves or hides a thing of the world
// for anybody else. Part of UBSQuestSubsystem.

#include "BSQuestSubsystem.h"
#include "BSCombatComponent.h"
#include "BSHeroPawn.h"
#include "BSKeyMap.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace BSQuestKindsLocal
{
	const FName KindOwn(TEXT("quest.own"));
	/** What a notice of a hero's own state holds (its first whole number). */
	enum : int32
	{
		OwnBegin = 0,
		/** Name 0: the mount he chose. */
		OwnMount = 1,
		/** Name 0: a quest, name 1: the answer he gave to its choice. */
		OwnChosen = 2,
		/** One place of a board. Names: the board, the task, the reporter, the accessory. Numbers after the first: the
		 *  place, the count, the level, the experience, the silver, the thanks, taken, pinned so far, handed in so far. */
		OwnBoard = 3,
		/** Name 0: a tally, number 1: its value. */
		OwnTally = 4,
		/** Decimal 0: the seconds until a guild takes him again. */
		OwnGuildWait = 5,
		OwnEnd = 9,
	};

	const FName Listen(TEXT("listen"));
	const FName Interact(TEXT("interact"));
	const FName Collect(TEXT("collect"));
	const FName KindObject(TEXT("object"));
	const FName KindScene(TEXT("scene"));
	const FString KindSit(TEXT("sit"));
	const FName Guild(TEXT("guild"));
	const FName Glide(TEXT("glide"));
	const FString KindJump(TEXT("jump"));
	const FName KindChooseMount(TEXT("choose_mount"));
	// The verbs of these requests, made here so that the server's names know them: a name of a request that the
	// receiving machine has never made arrives as none (FBSNetName).
	const FName VerbFeed(TEXT("feed"));
	const FName VerbTake(TEXT("take"));
	const FName VerbChoose(TEXT("choose"));
	const FName VerbPlay(TEXT("play"));
	const FName VerbSign(TEXT("sign"));
	const FName VerbJoin(TEXT("join"));
	const FName VerbFound(TEXT("found"));
	const FName VerbLeave(TEXT("leave"));
	const FName VerbSwitch(TEXT("switch"));
	const FName Ride(TEXT("ride"));
	const FName Choose(TEXT("choose"));
	const FName KindNpc(TEXT("npc"));

	// What is open online. A kind is switched on when its two-script test has passed its three ways; until then every
	// quest that has an objective of it stays shut there (GetQuestState says Unavailable), never half open.
	constexpr bool bSeatsOnline = true;
	constexpr bool bGuildOnline = true;
	constexpr bool bMountOnline = true;
	constexpr bool bGlideOnline = true;
	constexpr bool bBoardOnline = true;   // (online-h, lane light, 10 Dec 2026: ServeBoard, BSQuestBoard.cpp)
	constexpr bool bSwindleOnline = true;
}

// ------------------------------------------------------------------------------------------------ what is online

bool UBSQuestSubsystem::IsKindOnline(const FBSQuestSpec& Quest, const FBSQuestObjectiveSpec& Objective) const
{
	using namespace BSQuestKindsLocal;
	const FBSQuestObjectSpec* Object = Objective.TargetKind == KindObject ? Data.Objects.Find(Objective.TargetId) : nullptr;
	// A seat to sit in (the sixth chair), and the told piece it opens.
	if (bSeatsOnline)
	{
		if (Objective.Type == Listen)
		{
			return true;
		}
		if (Objective.Type == Interact && Object && Object->Kind == KindSit)
		{
			return true;
		}
	}
	// The guild's book: a signature at the ledger.
	if (bGuildOnline && Objective.Type == Guild)
	{
		return true;
	}
	// The mount: chosen at the paddock (ServeMount), and the lap's posts ridden past in the saddle (WatchRide).
	if (bMountOnline && (Objective.Type == KindChooseMount || Objective.Type == Ride))
	{
		return true;
	}
	// The quest's choice a person asks (the swindler's plea), whose answer parts the quest's ways and its endings.
	if (bSwindleOnline && Objective.Type == Choose && Objective.TargetKind == KindNpc)
	{
		return true;
	}
	// The glides: the jump from the Leap, the practice glide and the landing at home, which the server sees (WatchGlide).
	if (bGlideOnline && (Objective.Type == Glide || (Object && Object->Kind == KindJump)))
	{
		return true;
	}
	return false;
}

bool UBSQuestSubsystem::IsKindOpen(FName Kind) const
{
	using namespace BSQuestKindsLocal;
	return Kind == TEXT("seats") ? bSeatsOnline : Kind == TEXT("guild") ? bGuildOnline : Kind == TEXT("mount") ? bMountOnline : Kind == TEXT("glide") ? bGlideOnline
		: Kind == TEXT("board") ? bBoardOnline : Kind == TEXT("swindle") ? bSwindleOnline : false;
}

bool UBSQuestSubsystem::UseKindOnline(int32 Index, const FBSQuestObjectiveSpec* Objective, bool bUsable, FName QuestId, bool& bOutDone)
{
	using namespace BSQuestKindsLocal;
	bOutDone = false;
	if (!Things.IsValidIndex(Index))
	{
		return false;
	}
	FBSQuestThing& Thing = Things[Index];
	const FBSQuestObjectSpec* Object = Data.Objects.Find(Thing.Id);
	const bool bWanted = Objective && bUsable;
	// A seat a quest has him sit in: his client walks him there and asks the server when he is at it (UpdateSeat).
	if (bSeatsOnline && bWanted && Object && Object->Kind == KindSit && Settings->bSeats)
	{
		const FName SeatId = Thing.Point == 0 ? Thing.Id : FName(*FString::Printf(TEXT("%s_%d"), *Thing.Id.ToString(), Thing.Point + 1));
		const int32 Seat = FindSeatIndex(SeatId);
		bOutDone = Seats.IsValidIndex(Seat) && BeginSeat(Seat, QuestId, Objective->Id);
		return true;
	}
	// The paddock's gate: the choice's window opens here, with Oswin's words for the paddock, and the server makes the
	// choice (ChooseMount asks it). After the quest the gate changes the mount, as in single player.
	if (bMountOnline && ((bWanted && Objective->Type == KindChooseMount) || (!bWanted && IsGateAfterQuest(Thing))))
	{
		if (const FBSQuestSpec* Quest = bWanted ? Data.Find(QuestId) : nullptr)
		{
			SayObjectiveLine(*Quest, *Objective);
		}
		OpenMountChoice();
		bOutDone = bMountChoice;
		return true;
	}
	// The guild's book: its window opens here, and the server signs (AskGuild). One who comes to it under a banner
	// already has the step counted, as in single player.
	if (bGuildOnline && ((bWanted && Objective->Type == Guild) || (!bWanted && IsLedger(Thing) && !Data.FindBoardOfObject(Thing.Id))))
	{
		GuildLedgerAt = Thing.Pos;
		bGuildLedger = true;
		const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		const IBSHeroPawn* Hero = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr;
		if (bWanted && Hero && !Hero->GetIdentity().Guild.IsEmpty())
		{
			AskGuild(TEXT("sign"), Hero->GetIdentity().Guild);
		}
		bOutDone = true;
		return true;
	}
	// A village's board: its window shows his own notices, as the server told them, and asks it to pin them for him
	// (online-h). The taking is asked from the window (AskBoardNotices).
	if (bBoardOnline && !bWanted)
	{
		if (const FBSBoardSpec* Board = Data.FindBoardOfObject(Thing.Id))
		{
			OpenBoard(Board->Id, Thing.Pos);
			bOutDone = true;
			return true;
		}
	}
	return false;
}

bool UBSQuestSubsystem::IsUsedByKey(const FBSQuestObjectiveSpec& Objective) const
{
	using namespace BSQuestKindsLocal;
	// (quest.use counts a thing gathered or a plain thing used. A seat is sat in, by the server's own placing: ServeSit.
	// A guild's book is signed and a mount is chosen by their own requests: their objectives are no "interact".)
	const FBSQuestObjectSpec* Object = Data.Objects.Find(Objective.TargetId);
	return (Objective.Type == Collect || Objective.Type == Interact) && !(Object && (Object->Kind == KindSit || Object->Kind == KindJump));
}

// ------------------------------------------------------------------------------------------------ what these rules say

void UBSQuestSubsystem::SayKind(FName Line, FName Thing, int32 Count)
{
	if (Line == TEXT("seat.cannot"))
	{
		ShowError(Settings->CannotSitText);
	}
	else if (Line == TEXT("seat.taken"))
	{
		ShowError(Settings->SeatTakenText);
	}
	else if (Line == TEXT("glide.outside"))
	{
		FVector Middle;
		FString PlaceName = Thing.ToString();
		if (const UBSNpcSubsystem* People = GetPeople())
		{
			People->GetPlaceLocation(Thing, Middle, PlaceName);
		}
		Post(BSFMT("You came down outside {Place}. Climb back to the Leap and try again.", { TEXT("Place"), PlaceName }));
	}
	else if (Line == TEXT("glide.short"))
	{
		bLandedShort = true;   // (the tracker reads "Reach Dawnglade" until he is there)
		Post(BSLOC("The Landing Green is still ahead. Walk or ride the rest of the way to Dawnglade."));
		OnQuestLogChanged.Broadcast();
	}
	else if (Line == TEXT("glide.rift"))
	{
		Post(Settings->RiftReturnText);
		Toast(Settings->RiftReturnHead, Settings->RiftReturnLine);
	}
	else if (Line == TEXT("mount.taken"))
	{
		// The server made the choice (Thing: the mount; Count 1: it ate the grass from his hand). His own state brings it.
		bOffering = false;
		OfferMount = NAME_None;
		OfferSession = nullptr;
		CloseMountChoice();
		SayMountTaken(Thing, Count == 1);
	}
	else if (Line == TEXT("mount.uneaten"))
	{
		// The server did not give the mount when the animal had eaten (he went away, died, or the step was gone).
		bOffering = false;
		OfferMount = NAME_None;
		OfferSession = nullptr;
		ShowError(BSLOC("The paddock cannot give you a mount now."));
	}
	else if (Line == TEXT("mount.ride"))
	{
		Post(BSFMT("The lap is ridden: call your mount ({Key}) and ride through the gate again.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::Mount)));
	}
	else if (Line == TEXT("board.taken"))
	{
		// A board's lines (online-h: said by the server's rules through his client, as single player says them).
		ShowError(BSLOC("You have taken this notice already"));
	}
	else if (Line == TEXT("board.level"))
	{
		ShowError(BSLOC("New notices are pinned for your level"));
	}
	else if (Line == TEXT("board.like"))
	{
		ShowError(BSLOC("A notice you hold asks for the same. Finish it first"));
	}
	else if (Line == TEXT("board.none"))
	{
		ShowError(BSLOC("There is no notice here you may take"));
	}
	else if (Line == TEXT("guild.refused"))
	{
		// Why the server did not sign (Thing): the book's own lines, as its window says them in single player.
		FString Why;
		if (Thing == TEXT("NoQuest"))
		{
			Why = GuildQuestHint();
		}
		else if (Thing == TEXT("Wait"))
		{
			MayJoinGuild(Why);
		}
		else if (Thing == TEXT("NameTaken"))
		{
			Why = BSFMT("{Guild} is in the ledger already: sign under its banner.", { TEXT("Guild"), GuildAskName.TrimStartAndEnd() });
		}
		else if (Thing == TEXT("BadName"))
		{
			Why = BSLOC("A guild's name has 3 to 24 letters and spaces.");
		}
		ShowError(Why.IsEmpty() ? FString(BSLOC("The ledger cannot be signed now.")) : Why);
	}
	else
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: no line '%s' (%s, %d): nothing is said"), *Line.ToString(), *Thing.ToString(), Count);
	}
}

// ------------------------------------------------------------------------------------------------ requests and answers

int32 UBSQuestSubsystem::AskKind(const TCHAR* Kind, FBSNetArgs& Args)
{
	const UWorld* World = GetWorld();
	if (!FBSNetRequests::CanSend(World))
	{
		return 0;
	}
	// (The request's number is its first whole number, whatever else it carries.)
	Args.Ints.Insert(++LastAsk, 0);
	return FBSNetRequests::Send(World, Kind, Args) ? LastAsk : 0;
}

void UBSQuestSubsystem::AnswerOwn(UBSQuestServed& For, FName What, FName Thing, int32 Count, int32 Ask)
{
	FBSQuestWord Word;
	Word.Word = EBSQuestWord::Own;
	Word.Quest = What;
	Word.Thing = Thing;
	Word.Count = Count;
	Word.Ask = Ask;
	For.Words.Add(Word);
}

void UBSQuestSubsystem::HearOwn(const FBSQuestWord& Word)
{
	const FName What = Word.Quest;
	if (What == TEXT("sit"))
	{
		// The server set him on the seat (Thing: the quest it counted, whose tale begins once he is seated), or refused.
		// (Only an answer to a request of this sitting starts its tale: to his sitting down, or to his asking again as he sits,
		// late or not. An answer from a seat he has left has a lower number and starts none; the judge's reads, 9 Dec.)
		const bool bMine = Word.Ask != 0 && Word.Ask == SeatAsk;
		const bool bThisSitting = Word.Ask != 0 && SeatFirstAsk != 0 && Word.Ask >= SeatFirstAsk;
		if (bMine)
		{
			SeatAsk = 0;
			if (Word.Count > 0)
			{
				bSeatGranted = true;
			}
			else
			{
				EndSeat(false);
			}
		}
		if (bThisSitting && Word.Count > 0 && !Word.Thing.IsNone() && SeatPhase != EBSSeatPhase::None)
		{
			SeatQuest = Word.Thing;
			SeatNextAsk = 0.0;
		}
	}
	else if (What == TEXT("guild"))
	{
		// The book's answer (Thing: why not; Count 2: the guild he left was his own founding, and is closed).
		if (Word.Ask == 0 || Word.Ask != GuildAskNo)
		{
			return;
		}
		GuildAskNo = 0;
		const FString Name = GuildAskName.TrimStartAndEnd();
		if (Word.Count <= 0)
		{
			if (Word.Thing != TEXT("TooFar") && Word.Thing != TEXT("Dead"))   // (those two have their own red line)
			{
				SayKind(TEXT("guild.refused"), Word.Thing, 0);
			}
		}
		else if (GuildAskVerb == TEXT("join"))
		{
			Post(BSFMT("You have joined <{Guild}>.", { TEXT("Guild"), Name }));
		}
		else if (GuildAskVerb == TEXT("found"))
		{
			Post(BSFMT("You have founded <{Guild}>.", FBSArg::Plain(TEXT("Guild"), Name)));
		}
		else if (GuildAskVerb == TEXT("leave"))
		{
			Post(Word.Count == 2
				? BSFMT("You have left <{Guild}>. Nobody is under its banner now: it is closed, and its name is free again.", FBSArg::Typed(TEXT("Guild"), GuildAskWas))
				: BSFMT("You have left <{Guild}>.", { TEXT("Guild"), GuildAskWas }));
		}
		else if (GuildAskVerb == TEXT("switch"))
		{
			Post(Word.Count == 2
				? BSFMT("You have left <{Old}>, which is closed now, and joined <{Guild}>.", FBSArg::Typed(TEXT("Old"), GuildAskWas), { TEXT("Guild"), Name })
				: BSFMT("You have left <{Old}> and joined <{Guild}>.", { TEXT("Old"), GuildAskWas }, { TEXT("Guild"), Name }));
		}
	}
	else if (What == TEXT("mount"))
	{
		// The mount's answer: done (the choice is made, or the grass is held out), or refused (Thing: why).
		if (Word.Ask == 0 || Word.Ask != MountAskNo)
		{
			return;
		}
		MountAskNo = 0;
		if (Word.Count <= 0)
		{
			bOffering = false;
			OfferMount = NAME_None;
			OfferSession = nullptr;
			if (Word.Thing == TEXT("NotInStable"))
			{
				ShowError(BSLOC("That mount is not in the stable yet."));
			}
			else if (Word.Thing != TEXT("TooFar") && Word.Thing != TEXT("Dead"))   // (those two have their own red line)
			{
				ShowError(BSLOC("The paddock cannot give you a mount now."));
			}
		}
	}
	else if (What == TEXT("choose") || What == TEXT("shell"))
	{
		HearSwindleOnline(Word);
	}
	else if (What == TEXT("board"))
	{
		// The board's answer (online-h): done (Count: the notices taken), or refused (Thing: why). A refusal whose line
		// the rules said already (his level, a notice like it, a full log, none free), or that has its own (too far, dead),
		// says nothing more. The notices themselves come with his own state.
		// (Only an answer to an ask of the window that is open; each said once.)
		if (Word.Ask == 0 || BoardAsksOpen.RemoveSingleSwap(Word.Ask) == 0)
		{
			return;
		}
		if (Word.Count <= 0 && Word.Thing == TEXT("Taken"))
		{
			SayKind(TEXT("board.taken"), NAME_None, 0);
		}
		else if (Word.Count <= 0 && Word.Thing == TEXT("NotYours"))
		{
			SayKind(TEXT("board.none"), NAME_None, 0);
		}
		BoardChangedAt = Now;
		Changed();
	}
	else if (What == TEXT("heard"))
	{
		// Counted, or not yet (Thing: why). "Too soon" is asked again in a while, a few times; anything else is final. Only
		// an answer to a request for the tale he waits on is taken, late or not: one about an older tale never ends it.
		if (Word.Ask == 0 || HeardFirstAsk == 0 || Word.Ask < HeardFirstAsk)
		{
			return;
		}
		// (A success, late or not, ends it; a refusal only when it answers the last request: the judge's third read, 9 Dec.)
		const bool bLast = Word.Ask == HeardLastAsk;
		if (Word.Count > 0 || (bLast && (Word.Thing != TEXT("TooSoon") || HeardAsks >= 15)))
		{
			HeardTale = NAME_None;
			HeardFirstAsk = 0;
			HeardLastAsk = 0;
		}
	}
}

bool UBSQuestSubsystem::AskMount(const TCHAR* Verb, FName What)
{
	FBSNetArgs Args;
	Args.AddName(FName(Verb)).AddName(What);
	MountAskNo = AskKind(TEXT("quest.mount"), Args);
	Note(FString::Printf(TEXT("the mount: %s %s asked of the server%s"), Verb, *What.ToString(), MountAskNo ? TEXT("") : TEXT(" (not sent)")));
	return MountAskNo != 0;
}

// ------------------------------------------------------------------------------------------------ a hero's own state

uint32 UBSQuestSubsystem::OwnStateHash(const UBSQuestServed& For) const
{
	const UBSQuestSession* Book = For.Book;
	if (!Book)
	{
		return 0;
	}
	// (Each map's rows are summed, so the order they are kept in does not tell.)
	uint32 Sum = 0;
	for (const TPair<FName, FBSQuestProgress>& Each : Book->Progress)
	{
		if (!Each.Value.Chosen.IsNone())
		{
			Sum += HashCombine(GetTypeHash(Each.Key), GetTypeHash(Each.Value.Chosen));
		}
	}
	for (const TPair<FName, FBSBoardState>& Each : Book->Boards)
	{
		uint32 Board = HashCombine(GetTypeHash(Each.Key), GetTypeHash(Each.Value.Made * 1000 + Each.Value.HandedIn));
		for (int32 Place = 0; Place < Each.Value.Offers.Num(); ++Place)
		{
			const FBSBoardNotice& Notice = Each.Value.Offers[Place];
			uint32 Row = HashCombine(GetTypeHash(Place), GetTypeHash(Notice.Task));
			Row = HashCombine(Row, GetTypeHash(Notice.Reporter));
			Row = HashCombine(Row, GetTypeHash(Notice.Accessory));
			Row = HashCombine(Row, GetTypeHash(Notice.Count * 7 + Notice.Level * 131 + Notice.Thanks * 1009 + (Notice.bTaken ? 3 : 0)));
			Row = HashCombine(Row, GetTypeHash(Notice.Number));
			Row = HashCombine(Row, GetTypeHash(Notice.Experience * 31 + Notice.Silver));
			Board += Row;
		}
		Sum += Board;
	}
	for (const TPair<FName, int32>& Each : Book->Tallies)
	{
		Sum += HashCombine(GetTypeHash(Each.Key), GetTypeHash(Each.Value));
	}
	uint32 Hash = HashCombine(GetTypeHash(Book->ChosenMount), Sum);
	Hash = HashCombine(Hash, GetTypeHash(For.Kinds.GuildRejoinAt));
	Hash = HashCombine(Hash, GetTypeHash(For.bBoardsNumbered ? 1 : 0));   // (his notices are sent only once numbered)
	return Hash == 0 ? 1 : Hash;   // (0 is "nothing told yet")
}

void UBSQuestSubsystem::TellOwnState(UBSQuestServed& For)
{
	using namespace BSQuestKindsLocal;
	const AActor* Hero = For.Hero.Get();
	const UBSQuestSession* Book = For.Book;
	if (!Hero || !Book)
	{
		return;
	}
	FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnBegin));
	if (!Book->ChosenMount.IsNone())
	{
		FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnMount).AddName(Book->ChosenMount));
	}
	for (const TPair<FName, FBSQuestProgress>& Each : Book->Progress)
	{
		if (!Each.Value.Chosen.IsNone())
		{
			FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnChosen).AddName(Each.Key).AddName(Each.Value.Chosen));
		}
	}
	// (His notices only once his first pin has given them this server's numbers: PinServedBoards.)
	for (const TPair<FName, FBSBoardState>& Each : Book->Boards)
	{
		for (int32 Place = 0; For.bBoardsNumbered && Place < Each.Value.Offers.Num(); ++Place)
		{
			const FBSBoardNotice& Notice = Each.Value.Offers[Place];
			if (Notice.IsSet())
			{
				FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnBoard).AddName(Each.Key).AddName(Notice.Task).AddName(Notice.Reporter).AddName(Notice.Accessory)
					.AddInt(Place).AddInt(Notice.Count).AddInt(Notice.Level).AddInt(Notice.Experience).AddInt(Notice.Silver).AddInt(Notice.Thanks).AddInt(Notice.bTaken ? 1 : 0)
					.AddInt(Each.Value.Made).AddInt(Each.Value.HandedIn).AddInt(Notice.Number));
			}
		}
	}
	for (const TPair<FName, int32>& Each : Book->Tallies)
	{
		FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnTally).AddName(Each.Key).AddInt(Each.Value));
	}
	FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnGuildWait).AddFloat(static_cast<float>(FMath::Max(For.Kinds.GuildRejoinAt - Now, 0.0))));
	FBSNetRequests::NotifyHero(Hero, KindOwn, FBSNetArgs().AddInt(OwnEnd));
}

void UBSQuestSubsystem::ServeOwn(UBSQuestServed& For)
{
	For.Kinds.OwnTold = 0;   // (the next look tells it all)
	For.Kinds.NextOwnLook = 0.0;
}

void UBSQuestSubsystem::HearOwnState(const FBSNetArgs& Args)
{
	using namespace BSQuestKindsLocal;
	if (!FBSNet::IsJoinedClient(GetWorld()))
	{
		return;
	}
	switch (Args.Int(0, -1))
	{
	case OwnBegin:
		OwnComing = FOwnState();
		break;
	case OwnMount:
		OwnComing.Mount = Args.Name(0);
		break;
	case OwnChosen:
		if (!Args.Name(0).IsNone())
		{
			OwnComing.Chosen.Add(Args.Name(0), Args.Name(1));
		}
		break;
	case OwnBoard:
	{
		const int32 Place = Args.Int(1, -1);
		if (Args.Name(0).IsNone() || Place < 0 || Place >= 8)
		{
			break;
		}
		FBSBoardState& Board = OwnComing.Boards.FindOrAdd(Args.Name(0));
		if (Board.Offers.Num() <= Place)
		{
			Board.Offers.SetNum(Place + 1);
		}
		FBSBoardNotice& Notice = Board.Offers[Place];
		Notice.Task = Args.Name(1);
		Notice.Reporter = Args.Name(2);
		Notice.Accessory = Args.Name(3);
		Notice.Count = Args.Int(2, 1);
		Notice.Level = Args.Int(3, 1);
		Notice.Experience = Args.Int(4, 0);
		Notice.Silver = Args.Int(5, 0);
		Notice.Thanks = Args.Int(6, 0);
		Notice.bTaken = Args.Int(7, 0) != 0;
		Board.Made = Args.Int(8, 0);
		Board.HandedIn = Args.Int(9, 0);
		Notice.Number = Args.Int(10, 0);   // (what a take names: online-h)
		break;
	}
	case OwnTally:
		// (A tally this machine has no name for is the server's own count: a payment made once.)
		if (!Args.Name(0).IsNone())
		{
			OwnComing.Tallies.Add(Args.Name(0), Args.Int(1, 0));
		}
		break;
	case OwnGuildWait:
		GuildRejoinAt = Args.Float(0, 0.f) > 0.f ? Now + Args.Float(0, 0.f) : -1.e9;
		break;
	case OwnEnd:
	{
		const int32 Serial = OwnKept.Serial + 1;
		OwnKept = MoveTemp(OwnComing);
		OwnKept.bTold = true;
		OwnKept.Serial = Serial;
		OwnComing = FOwnState();
		break;
	}
	default:
		break;
	}
}

void UBSQuestSubsystem::ApplyOwnState()
{
	UBSQuestSession* Book = JoinedBook;
	if (!Book || !OwnKept.bTold)
	{
		return;
	}
	bool bNew = false;
	if (Book->ChosenMount != OwnKept.Mount)
	{
		Book->ChosenMount = OwnKept.Mount;
		bNew = true;
	}
	for (TPair<FName, FBSQuestProgress>& Each : Book->Progress)
	{
		const FName Chosen = OwnKept.Chosen.FindRef(Each.Key);
		if (Each.Value.Chosen != Chosen)
		{
			Each.Value.Chosen = Chosen;
			bNew = true;
		}
	}
	// (A whole book's news emptied the boards and the tallies: fewer rows than were told.)
	if (OwnApplied != OwnKept.Serial || Book->Boards.Num() != OwnKept.Boards.Num() || Book->Tallies.Num() != OwnKept.Tallies.Num())
	{
		OwnApplied = OwnKept.Serial;
		Book->Boards = OwnKept.Boards;
		Book->Tallies = OwnKept.Tallies;
		bNew = true;
		// Each notice he has taken: its place's quest as the notice says it, for his log, tracker and markers (online-h).
		for (const FBSBoardSpec& Board : Data.Boards)
		{
			const FBSBoardState* State = Book->Boards.Find(Board.Id);
			for (int32 Place = 0; State && Place < State->Offers.Num(); ++Place)
			{
				if (State->Offers[Place].bTaken && State->Offers[Place].IsSet())
				{
					FillBoardQuest(Board, Place, State->Offers[Place]);
				}
			}
		}
		BoardChangedAt = Now;
	}
	if (bNew)
	{
		NextThings = 0.0;
		NextMarkers = 0.0;
		Changed();
	}
}

// ------------------------------------------------------------------------------------------------ every tick

void UBSQuestSubsystem::TickServerKinds(float DeltaTime)
{
	if (!EnsureData())
	{
		return;
	}
	for (const TObjectPtr<UBSQuestServed>& Each : ServedHeroes)
	{
		if (!Each || !Each->Book || !Each->Hero.IsValid() || !Each->Unit.IsValid())
		{
			continue;
		}
		PinServedBoards(*Each);
		TGuardValue<UBSQuestServed*> Serving(Served, Each.Get());
		WatchSeat(*Each);
		WatchTale(*Each, DeltaTime);
		WatchGlide(*Each);
		WatchOffer(*Each);
		WatchRide(*Each);
		WatchSwindler(*Each);
		// His own state, four times a second: all of it again whenever any of it changed.
		if (Now >= Each->Kinds.NextOwnLook)
		{
			Each->Kinds.NextOwnLook = Now + 0.25;
			const uint32 Is = OwnStateHash(*Each);
			if (Is != Each->Kinds.OwnTold)
			{
				Each->Kinds.OwnTold = Is;
				TellOwnState(*Each);
			}
		}
	}
}

void UBSQuestSubsystem::TickJoinedKinds(float DeltaTime)
{
	const UWorld* World = GetWorld();
	UBSNpcSubsystem* People = GetPeople();
	if (!bSceneBoundOnline && People && EnsureData())
	{
		// A told piece is his client's own (each client runs the people itself): heard to its end, the server is asked.
		bSceneBoundOnline = true;
		People->OnSceneFinished.AddUObject(this, &UBSQuestSubsystem::HandleSceneFinished);
	}
	if (!JoinedBook)
	{
		return;
	}
	// His own state: asked for until the server has told it once (it tells it by itself whenever it changes).
	if (!OwnKept.bTold && Now >= NextOwnAsk && FBSNetRequests::CanSend(World))
	{
		NextOwnAsk = Now + 3.0;
		FBSNetRequests::Send(World, BSQuestKindsLocal::KindOwn, FBSNetArgs());
	}
	ApplyOwnState();
	if (People && People->IsRunning())
	{
		UpdateSeat(DeltaTime);
	}
	// The glider lent for First Wind's lesson is his client's to lend (the server lets every hero glide); the glides
	// themselves the server sees and counts (WatchGlide).
	if (BSQuestKindsLocal::bGlideOnline)
	{
		UpdateGlide();
	}
	// The mount he chose is the one his key calls: the server sends it with his right to ride, both from his book, with
	// his hero (UBSNetHeroComponent's RideRight; lane online, 12 Dec 2026), and holds his own call to both (ServerMount).
	// The gate of light at the next post of the lap: his client's own, from his book (the server counts the posts).
	if (BSQuestKindsLocal::bMountOnline && People && People->IsRunning() && Now >= NextGateOnline)
	{
		NextGateOnline = Now + 0.25;
		UpdateGate();
	}
	// The swindler is where this player's own quest has him, and his table's round is played here (the stake is the
	// server's: ServeShell).
	if (BSQuestKindsLocal::bSwindleOnline && People && People->IsRunning())
	{
		UpdateSwindle(DeltaTime);
	}
	// A test's hands and legs (BSQuestClear, BSQuestWalkTo, BSQuestWalkXY, BSQuestKeyInAir, BSQuestShotWhen): the hero's own
	// movement input and his own skills, as a player's keys give them. His moves and his asks go to the server as any
	// player's do (the lap's test rides the gates so: online_mount; a whole first hour: Tools/Online/realm_hour_test.py).
	UpdateTestFight(DeltaTime);
	UpdateTestWalk(DeltaTime);
	UpdateTestKey();
	UpdateTestShots();
	UpdateTestWalkXY(DeltaTime);
	// The grass held out to an animal: the server's word ends it ("mount.taken" or a refusal); if none comes, it ends.
	if (bOffering && Now >= OfferDoneAt + 5.0)
	{
		bOffering = false;
		OfferMount = NAME_None;
		OfferSession = nullptr;
	}
	if (!HeardTale.IsNone() && Now >= NextHeardAsk)
	{
		NextHeardAsk = Now + 2.0;
		++HeardAsks;
		FBSNetArgs Args;
		Args.AddName(HeardTale);
		const int32 Asked = AskKind(TEXT("quest.heard"), Args);
		HeardFirstAsk = HeardFirstAsk == 0 ? Asked : HeardFirstAsk;
		HeardLastAsk = Asked != 0 ? Asked : HeardLastAsk;
	}
}
