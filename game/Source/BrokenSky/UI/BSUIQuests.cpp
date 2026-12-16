// The interface's side of quests: whether a person's window is open, the marks and what is in reach, the sounds,
// and the state report (what a quest gives or takes is the quests' own business with the hero's inventory). The windows themselves read the quests lane's subsystem as they paint
// (SBSHudQuests.cpp).

#include "BSUISubsystem.h"
#include "BSUIIcons.h"
#include "BSUIMapSigns.h"
#include "BSUICost.h"
#include "BSUIProjector.h"
#include "BSCombatSubsystem.h"
#include "BSDemonSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSSaveSubsystem.h"
#include "BSQuestSubsystem.h"
#include "BSQuestTypes.h"
#include "BSRuneSubsystem.h"
#include "BSTravelSubsystem.h"
#include "BSNpcSubsystem.h"
#include "BSNpcCharacter.h"
#include "BSNpcTypes.h"
#include "BSNpcSettings.h"
#include "BSQuestSettings.h"
#include "BSSpyglass.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "SBSHud.h"
#include "BSUISettings.h"
#include "BrokenSky.h"
#include "BSText.h"
#include "BSKeyMap.h"

namespace
{
	/** What one gathering asks of the quests and the people, asked once: the marks, the boards and what is in reach are all
	 *  worked out in one go (UpdateQuests), and each used to ask for the whole list again. At any other time (the key's
	 *  press) OneGathering is empty, and the question is asked anew. Nothing in a gathering calls for another one: it
	 *  only reads, and writes the model. */
	struct FBSUIGathered
	{
		TArray<FBSQuestThingView> Things;
		TArray<FBSNpcPoint> People;
		bool bThings = false;
		bool bPeople = false;
	};
	FBSUIGathered* OneGathering = nullptr;

	const TArray<FBSQuestThingView>& ThingsNow(const UBSQuestSubsystem& Quests, FBSUIGathered& Own)
	{
		FBSUIGathered& Kept = OneGathering ? *OneGathering : Own;
		if (!Kept.bThings)
		{
			Quests.GetThings(Kept.Things);
			Kept.bThings = true;
		}
		return Kept.Things;
	}

	const TArray<FBSNpcPoint>& PeopleNow(const UBSNpcSubsystem& People, FBSUIGathered& Own)
	{
		FBSUIGathered& Kept = OneGathering ? *OneGathering : Own;
		if (!Kept.bPeople)
		{
			People.GetPeoplePoints(Kept.People);
			Kept.bPeople = true;
		}
		return Kept.People;
	}
}

void UBSUISubsystem::UpdateQuests()
{
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (Quests && BoundQuests.Get() != Quests)
	{
		// The sound lane's three: a quest taken, an objective's count moved, a quest handed in.
		Quests->OnQuestAccepted.AddDynamic(this, &UBSUISubsystem::HandleQuestAccepted);
		Quests->OnObjectiveProgress.AddDynamic(this, &UBSUISubsystem::HandleQuestObjective);
		Quests->OnQuestCompleted.AddDynamic(this, &UBSUISubsystem::HandleQuestCompleted);
		BoundQuests = Quests;
	}
	if (Model.Now - MarksGatheredAt > 0.25)
	{
		MarksGatheredAt = Model.Now;
		BSUI_COST("marks and what is in reach");
		FBSUIGathered Gathered;
		TGuardValue<FBSUIGathered*> Once(OneGathering, &Gathered);
		GatherQuestMarks(Quests);
		GatherRuneMarks();
		GatherTravelMarks();
		GatherReach(Quests);
	}
	OfferReachHint();
	// The first mount of his own (chosen at the paddock): which key calls it.
	const FName Mount = Quests && !Model.bTitle ? Quests->GetChosenMount() : LastChosenMount;
	if (Mount != LastChosenMount)
	{
		LastChosenMount = Mount;
		if (!Mount.IsNone())
		{
			ShowHelp(TEXT("mount"), BSFMT("A mount of your own. {Key} calls it and sends it off.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::Mount)), 8.f);
		}
	}
	UpdateGuild(Quests);
	UpdateDemon();
	const UBSSpyglassSubsystem* Glass = UBSSpyglassSubsystem::Get(this);
	const bool bGlass = Glass && Glass->IsOpen() && !Model.bTitle;
	if (bGlass != Model.bSpyglass)
	{
		Model.bSpyglass = bGlass;
		Model.SpyglassChanged = Model.Now;
	}
	const bool bMounts = Quests && Quests->HasMountChoice();
	if (bMounts != Model.bMountChoice)
	{
		Model.bMountChoice = bMounts;
		Model.MountChoiceChanged = Model.Now;
		PlaySound(bMounts ? TEXT("window_open") : TEXT("window_close"));
		UpdateEscapeKey();
	}
	const bool bBoard = Quests && Quests->IsBoardOpen();
	if (bBoard != Model.bBoardOpen)
	{
		Model.bBoardOpen = bBoard;
		Model.BoardChanged = Model.Now;
		PlaySound(bBoard ? TEXT("window_open") : TEXT("window_close"));
		UpdateEscapeKey();
	}
	const bool bDialog = Quests && Quests->HasDialog();
	if (bDialog != Model.bQuestDialog)
	{
		Model.bQuestDialog = bDialog;
		Model.QuestDialogChanged = Model.Now;
		if (bDialog)
		{
			// Whose talk it is: his trade may follow it (BSUITrade.cpp).
			FBSQuestDialog Dialog;
			DialogNpc = Quests->GetDialog(Dialog) ? Dialog.NpcId : FName();
		}
		PlaySound(bDialog ? TEXT("window_open") : TEXT("window_close"));
		if (UBSUISettings::Get()->bDebugLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Interface: a person's quest window %s"), bDialog ? TEXT("opens") : TEXT("closes"));
		}
		UpdateEscapeKey();
	}
	else if (bDialog)
	{
		// Another person's talk may take the window over without its closing between.
		FBSQuestDialog Dialog;
		if (Quests->GetDialog(Dialog) && Dialog.Kind != EBSQuestDialogKind::None)
		{
			DialogNpc = Dialog.NpcId;
		}
	}
	if (bDialog && !DialogNpc.IsNone())
	{
		// The person whose window is open has no bubble meanwhile: it would say the window's own words over his head
		// (polish-002, the judge's look at the hunter's quest). It is taken away, so it does not come back when the window
		// closes; what he says after that has its bubble as before.
		const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
		const AActor* Speaker = People ? People->FindNpc(DialogNpc) : nullptr;
		if (Speaker)
		{
			Model.Bubbles.RemoveAll([Speaker](const FBSUIBubble& Bubble) { return Bubble.Speaker.Get() == Speaker; });
		}
	}
}

void UBSUISubsystem::GatherQuestMarks(const UBSQuestSubsystem* Quests)
{
	Model.Marks.Reset();
	UnmarkedObjectives.Reset();
	static const FName Available(TEXT("marker_quest_available"));
	static const FName TurnIn(TEXT("marker_quest_turnin"));
	static const FName NoteTurnIn(TEXT("turnin"));
	static const FName NoteWaits(TEXT("waits"));
	static const FName StepSign(TEXT("marker_quest_step"));
	static const FName Later(TEXT("marker_quest_later"));
	// The quests in the log and the tracker's lines: what a mark's note says (the quest, the step, how far it is).
	TArray<FBSQuestLogEntry> Entries;
	TArray<FBSQuestTrackerLine> Tracker;
	if (Quests)
	{
		Quests->GetQuestLog(Entries);
		Quests->GetTrackerLines(Tracker);
	}
	// How far the quest is: its objectives done of all of them (nothing for a quest of one objective). A counting step's
	// own count is in the step's words already ("Sky Shards gathered: 0/5"): the note does not say it a second time.
	auto ProgressOf = [](const FBSQuestLogEntry& Entry)
	{
		int32 Count = 0;
		for (const FBSQuestObjectiveView& Each : Entry.Objectives)
		{
			Count += Each.bDone ? 1 : 0;
		}
		const int32 Total = Entry.Objectives.Num();
		return Total > 1 ? BSFMT("{Count} / {Total}", { TEXT("Count"), Count }, { TEXT("Total"), Total }) : FString();
	};
	// A note joins a mark: a quest's objective takes the place of the same quest's "waits"; the same quest and step are one note.
	auto AddNote = [](FBSUIMapMark& Mark, const FBSUIMapNote& Note)
	{
		for (FBSUIMapNote& Each : Mark.MoreNotes)
		{
			if (Each.QuestId == Note.QuestId && (Each.What == Note.What || Each.What == NoteWaits || Note.What == NoteWaits))
			{
				if (Note.What != NoteWaits)
				{
					Each = Note;
				}
				return;
			}
		}
		Mark.MoreNotes.Add(Note);
	};
	// While the marks are gathered every note is in MoreNotes; at the end the first moves to the mark's own fields.
	// The quests' steps that the list names but that are not yet to be done.
	TArray<TPair<FName, FName>, TInlineAllocator<8>> Coming;

	// The people who have work, wait for the hero to finish it, or take it in: the same marker their name plate carries.
	// What people offer besides quests, for the marks here and for the name plates (BSUIServices.cpp).
	GatherServices();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	FBSUIGathered Asked;
	static const TArray<FBSNpcPoint> Nobody;
	const TArray<FBSNpcPoint>& Points = People ? PeopleNow(*People, Asked) : Nobody;
	if (People)
	{
		for (const FBSNpcPoint& Point : Points)
		{
			// A person with a service (a trader, any trainer, the guild book) has a mark as a person with work has, in
			// the service's own picture; a trainer of another class too (his line says he is not the hero's).
			const FBSUIService* Service = Services.Find(Point.Id);
			if (Point.Marker.IsNone() && !Service)
			{
				continue;
			}
			FBSUIMapMark Mark;
			Mark.WorldZ = Point.Location.Z;
			Mark.World = FVector2f(static_cast<float>(Point.Location.X), static_cast<float>(Point.Location.Y));
			Mark.Name = Point.Name;
			Mark.Key = Point.Id;
			Mark.Person = Point.Id;
			Mark.Service = Service ? Service->Service : FName();
			if (!Point.Marker.IsNone())
			{
				// Work comes first: the quest's marker, and the service as the tooltip's last line, under the quest's notes
				// (GetMapTip). The quests give a marker to everyone who takes in a quest of the log
				// (UBSQuestSubsystem::GetNpcMarker), a trader and a trainer too.
				Mark.Piece = Point.Marker;
				Mark.Line = Point.Marker == Available ? FString(BSLOC("Has a quest for you")) : Point.Marker == TurnIn ? FString(BSLOC("Waits for you: a quest to hand in"))
					: Point.Marker == StepSign ? FString(BSLOC("A step of a quest of yours")) : Point.Marker == Later ? FString(BSLOC("Has a quest for you later"))
					: FString(BSLOC("Waits for a quest of yours"));
				// The service and what it means for this hero (a trainer's next skill, "Not your class."), as on his own mark.
				Mark.More = !Service ? FString() : Service->ForYou.IsEmpty() ? Service->Line : Service->Line + TEXT(" ") + Service->ForYou;
				// A trainer with a skill ready stays on the minimap's rim, with a quest's marker too.
				Mark.bChase = Point.Marker == TurnIn || (Service && Service->bReady);
				Mark.bTurnIn = Point.Marker == TurnIn;
				// Every quest of the hero's this person takes in: ready ones say where to go back to (the tracker's
				// "Return to Oswin"), the others that he waits for it.
				for (const FBSQuestLogEntry& Entry : Entries)
				{
					const bool bReady = Entry.State == EBSQuestState::ReadyToTurnIn;
					if (Entry.TurnInNpc != Point.Id || (!bReady && Entry.State != EBSQuestState::Active))
					{
						continue;
					}
					FBSUIMapNote Note;
					Note.QuestId = Entry.Id;
					Note.QuestTitle = Entry.Title;
					Note.Progress = ProgressOf(Entry);
					Note.What = bReady ? NoteTurnIn : NoteWaits;
					Note.bReady = bReady;
					// Ready: where to go back to, in the tracker's own words where it has a line for it.
					Note.Step = bReady ? BSFMT("Return to {Npc}", { TEXT("Npc"), Point.Name }) : FString(BSLOC("Waits for a quest of yours"));
					if (bReady)
					{
						for (const FBSQuestTrackerLine& Line : Tracker)
						{
							if (Line.QuestId == Entry.Id && !Line.bIsTitle)
							{
								Note.Step = Line.Text;
								break;
							}
						}
					}
					AddNote(Mark, Note);
				}
			}
			else
			{
				Mark.Kind = 2;
				Mark.Piece = Service->Piece;
				Mark.Line = Service->Line;
				Mark.More = Service->ForYou;
				// A trainer with something new to teach is worth the walk: his mark stays on the minimap's rim.
				Mark.bChase = Service->bReady;
			}
			Model.Marks.Add(MoveTemp(Mark));
		}
	}
	if (Quests)
	{
		// A village's notice board with a notice for the hero: the "!" of a quest to have, as a person's (board-001).
		for (const FBSQuestThingView& Board : ThingsNow(*Quests, Asked))
		{
			if (Board.Board.IsNone() || !Board.bBoardNotice)
			{
				continue;
			}
			FBSUIMapMark Mark;
			Mark.WorldZ = Board.Location.Z;
			Mark.World = FVector2f(static_cast<float>(Board.Location.X), static_cast<float>(Board.Location.Y));
			Mark.Piece = Available;
			Mark.Name = Board.Name;
			Mark.Line = BSLOC("Has a notice for you");
			Mark.Key = FName(Board.ObjectId, Board.Point + 1);
			Model.Marks.Add(MoveTemp(Mark));
		}
	}
	if (Quests)
	{
		// Where the open objectives are: one mark a place, named after the first objective there.
		static const FName Goal(TEXT("pip_quest"));
		auto AddGoal = [this, &AddNote](const FVector& Location, const FString& Name, const FString& Line, const FBSUIMapNote* Note, float Radius, FName PersonId, FName PinKey)
		{
			const FVector2f World(static_cast<float>(Location.X), static_cast<float>(Location.Y));
			// A person to serve, greet or talk to: that person's own mark, whoever stands beside him. A place or a thing: the
			// nearest quest's mark within five metres (two goals at one place, or a goal where a person has a quest's marker,
			// are one mark that carries every quest's note). A person's trade is no goal: the pin is drawn beside his disc.
			FBSUIMapMark* Join = nullptr;
			float Nearest = 500.f * 500.f;
			for (FBSUIMapMark& Mark : Model.Marks)
			{
				if (Mark.Kind >= 2)
				{
					continue;
				}
				if (!PersonId.IsNone())
				{
					if (Mark.Person == PersonId)
					{
						Join = &Mark;
						break;
					}
					continue;
				}
				const float Distance = FVector2f::DistSquared(Mark.World, World);
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Join = &Mark;
				}
			}
			if (!Join)
			{
				FBSUIMapMark Mark;
				Mark.World = World;
				Mark.WorldZ = Location.Z;
				Mark.Piece = Goal;
				Mark.Kind = 1;
				Mark.Name = Name;
				Mark.Line = Line;
				Mark.bChase = true;
				Mark.Person = PersonId;
				Mark.Key = PinKey;
				Join = &Model.Marks.Add_GetRef(MoveTemp(Mark));
			}
			else if (Join->Piece == Goal && !Join->Line.Contains(Line))
			{
				Join->Line += TEXT(", ") + Line;
			}
			if (Note)
			{
				AddNote(*Join, *Note);
				// The hero is after it now: it stays on the minimap's rim from afar.
				Join->bChase = true;
			}
			if (Radius > Join->Radius)
			{
				// The ground keeps its own middle, also where it shares a mark that stands a few metres off.
				Join->Radius = Radius;
				Join->Area = World;
			}
		};
		auto NoteOf = [&ProgressOf](const FBSQuestLogEntry& Entry, const FBSQuestObjectiveView& Objective)
		{
			FBSUIMapNote Note;
			Note.QuestId = Entry.Id;
			Note.QuestTitle = Entry.Title;
			Note.Step = Objective.Text;
			Note.Progress = ProgressOf(Entry);
			Note.What = Objective.Id;
			return Note;
		};
		// A goal stands where its place is; a person to serve, greet or talk to where the person stands now; a ground to
		// hunt or gather in is a circle as large as its place (places.json's radius_cm).
		static const FName PersonKind(TEXT("npc"));
		static const FName Kill(TEXT("kill"));
		static const FName Collect(TEXT("collect"));
		// What the list names already and comes after the step at hand ("Bring supper to Oswin at his stable (last)") has its
		// place on the maps too, in the quest's colour and as a smaller sign (icons-001; 14 Dec 2026: the minimap shows
		// where every quest wants the hero to go; of the supper's three places it showed two).
		const FBSQuestData& Data = Quests->GetData();
		for (const FBSQuestLogEntry& Entry : Entries)
		{
			const FBSQuestSpec* Spec = Data.Find(Entry.Id);
			for (const FBSQuestObjectiveView& Objective : Entry.Objectives)
			{
				if (Objective.bDone || (!Objective.bCurrent && (Entry.State != EBSQuestState::Active || Objective.Step <= Entry.CurrentStep)))
				{
					continue;
				}
				if (!Objective.bCurrent)
				{
					Coming.Emplace(Entry.Id, Objective.Id);
				}
				const FBSUIMapNote Note = NoteOf(Entry, Objective);
				const FBSQuestObjectiveSpec* ObjectiveSpec = Spec ? Data.FindObjective(*Spec, Objective.Id) : nullptr;
				const bool bPerson = ObjectiveSpec && ObjectiveSpec->TargetKind == PersonKind;
				const FBSNpcPoint* Person = bPerson ? Points.FindByPredicate([ObjectiveSpec](const FBSNpcPoint& Point) { return Point.Id == ObjectiveSpec->TargetId; }) : nullptr;
				if (Person)
				{
					// His own pin, where he has no quest's marker, is known apart from his trade's disc (the id with a number).
					AddGoal(Person->Location, Person->Name, Entry.Title, &Note, 0.f, Person->Id, FName(Person->Id, 1));
				}
				else if (Objective.bHasWhereLocation)
				{
					float Radius = 0.f;
					// (and a place the quest marks only roughly: quests-002's treasure, whose mound is found by looking)
					if (People && (Objective.Type == Kill || Objective.Type == Collect || Objective.bArea))
					{
						const FBSNpcPlace* Place = People->GetData().Places.Find(Objective.Where);
						Radius = Place ? Place->Radius : 0.f;
					}
					AddGoal(Objective.WhereLocation, Objective.WhereName.IsEmpty() ? Objective.Text : Objective.WhereName, Entry.Title, &Note, Radius, NAME_None,
						Objective.Where.IsNone() ? FName(Entry.Id, 1) : Objective.Where);
				}
			}
		}
		// The things a quest wants now (a shard to pick up, a lamp to light): each pin carries the note of the quest and
		// the objective that want it (the quests' own answer), so a click on it says what to do, and it goes with the step.
		for (const FBSQuestThingView& Thing : ThingsNow(*Quests, Asked))
		{
			// Only while it is there for this hero: a shard he picked up or a tuft he cut leaves the maps until it is back
			// for him (board-001, the screenshot 49: picked shards stayed on the minimap).
			if (!Thing.bWanted || Thing.bSpent)
			{
				continue;
			}
			const FName PinKey(Thing.ObjectId, Thing.Point + 1);
			const FBSQuestLogEntry* Entry = Entries.FindByPredicate([&Thing](const FBSQuestLogEntry& Each) { return Each.Id == Thing.WantedQuest; });
			const FBSQuestObjectiveView* Objective = Entry ? Entry->Objectives.FindByPredicate([&Thing](const FBSQuestObjectiveView& Each) { return Each.Id == Thing.WantedObjective; }) : nullptr;
			if (Objective)
			{
				const FBSUIMapNote Note = NoteOf(*Entry, *Objective);
				AddGoal(Thing.Location, Thing.Name, Entry->Title, &Note, 0.f, NAME_None, PinKey);
			}
			else
			{
				AddGoal(Thing.Location, Thing.Name, BSLOC("Wanted for a quest"), nullptr, 0.f, NAME_None, PinKey);
			}
		}
		// Every open objective has a mark that carries its note now (its person's, its place's or a thing's), or it is said:
		// once in the log as a warning, and to BSUIMarks every time.
		for (const FBSQuestLogEntry& Entry : Entries)
		{
			for (const FBSQuestObjectiveView& Objective : Entry.Objectives)
			{
				if (!Objective.bCurrent || Objective.bDone)
				{
					continue;
				}
				const FName QuestId = Entry.Id;
				const FName What = Objective.Id;
				const bool bMarked = Model.Marks.ContainsByPredicate([QuestId, What](const FBSUIMapMark& Mark)
				{
					return Mark.MoreNotes.ContainsByPredicate([QuestId, What](const FBSUIMapNote& Note) { return Note.QuestId == QuestId && Note.What == What; });
				});
				if (bMarked)
				{
					continue;
				}
				const FString Said = FString::Printf(TEXT("%s %s ('%s'): its person is not in this level, its place '%s' has no point here and no thing is wanted for it: no mark"),
					*QuestId.ToString(), *What.ToString(), *Objective.Text, *Objective.Where.ToString());
				UnmarkedObjectives.Add(Said);
				const FName Warned(*(QuestId.ToString() + TEXT(".") + What.ToString()));
				if (!WarnedUnmarked.Contains(Warned))
				{
					WarnedUnmarked.Add(Warned);
					UE_LOG(LogBrokenSky, Warning, TEXT("Interface: the maps cannot mark %s"), *Said);
				}
			}
		}
	}
	// Each mark's notes in order (a quest ready to hand in first), the first in the mark's own fields. The pinned note
	// stays while its mark still carries the quest's step it was pinned for, wherever that stands in the note now (another
	// quest of the same person may have come to stand first); when the step is done it goes, and does not come back.
	bool bPinnedThere = false;
	for (FBSUIMapMark& Mark : Model.Marks)
	{
		if (Mark.MoreNotes.Num() > 0)
		{
			auto Place = [&Coming](const FBSUIMapNote& Note) { return Note.bReady ? 0 : Note.What == NoteWaits || Coming.Contains(MakeTuple(Note.QuestId, Note.What)) ? 2 : 1; };
			Mark.MoreNotes.StableSort([&Place](const FBSUIMapNote& A, const FBSUIMapNote& B) { return Place(A) < Place(B); });
			const FBSUIMapNote& First = Mark.MoreNotes[0];
			Mark.QuestId = First.QuestId;
			Mark.QuestTitle = First.QuestTitle;
			Mark.Step = First.Step;
			Mark.Progress = First.Progress;
			Mark.NoteWhat = First.What;
			Mark.MoreNotes.RemoveAt(0);
		}
		// (A note pinned at the person who takes the quest in holds through the quest's own steps there: "waits for it",
		// then the supper to bring him, then "return to him" are the same quest's note at the same person.)
		bPinnedThere |= !PinnedMapMark.IsNone() && Mark.Key == PinnedMapMark
			&& (Mark.HasNote(PinnedQuest, PinnedWhat) || Mark.HasNote(PinnedQuest, NoteTurnIn) || (FBSUIMapMark::IsTakerNote(PinnedWhat) && Mark.HasQuest(PinnedQuest)));
	}
	if (!bPinnedThere)
	{
		PinnedMapMark = NAME_None;
	}
	// Each quest of the log in its own colour (icons-001), and each mark's sign: to hand in here before a step to do here,
	// and both before what the person has to offer or waits for.
	UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(this);
	if (Icons)
	{
		TArray<FName> InLog;
		for (const FBSQuestLogEntry& Entry : Entries)
		{
			InLog.Add(Entry.Id);
		}
		Icons->SetQuests(InLog);
	}
	static const FName Inactive(TEXT("marker_quest_inactive"));
	for (FBSUIMapMark& Mark : Model.Marks)
	{
		bool bHandIn = false;
		TArray<FName, TInlineAllocator<4>> Wanting;
		TArray<FName, TInlineAllocator<4>> Waiting;
		auto Read = [&](FName Quest, FName What)
		{
			if (What == NoteWaits || Coming.Contains(MakeTuple(Quest, What)))
			{
				Waiting.AddUnique(Quest);
			}
			else if (!Quest.IsNone())
			{
				bHandIn |= What == NoteTurnIn;
				Wanting.AddUnique(Quest);
			}
		};
		Read(Mark.QuestId, Mark.NoteWhat);
		for (const FBSUIMapNote& Note : Mark.MoreNotes)
		{
			Read(Note.QuestId, Note.What);
		}
		Mark.Sign = Mark.Kind >= 2 ? EBSUIMapSign::Service : bHandIn || Mark.Piece == TurnIn ? EBSUIMapSign::HandIn : Wanting.Num() > 0 || ((Mark.Kind == 1 || Mark.Piece == StepSign) && Waiting.IsEmpty()) ? EBSUIMapSign::Goal
			: Mark.Piece == Available ? EBSUIMapSign::Offer : Mark.Piece == Inactive || Waiting.Num() > 0 ? EBSUIMapSign::Waits : EBSUIMapSign::Later;
		Mark.Colours.Reset();
		for (const FName& Quest : Mark.Sign == EBSUIMapSign::Waits ? Waiting : Wanting)
		{
			Mark.Colours.Add(Icons ? Icons->QuestColour(Quest) : FLinearColor(1.f, 0.67f, 0.135f));
		}
	}
	// A tooltip made for a mark (GetMapTip) is made again after each gathering, and not in between.
	Model.Guide.Update(this, GetMapHero(), Model.HeroLocation.Z, Entries, Model.Marks);
	Model.Guide.Colour = Icons ? Icons->QuestColour(Model.Guide.Quest) : Model.Guide.Colour;
	++MarksSerial;
}

FVector2f UBSUISubsystem::GetMapHero() const
{
	return FVector2f(static_cast<float>(Model.HeroLocation.X), static_cast<float>(Model.HeroLocation.Y)) + DebugMapOffset;
}

bool UBSUISubsystem::GetMinimapMarkOffset(const FBSUIMapMark& Mark, FVector2f& OutOffset, float& OutSize, bool* bOutOnRim) const
{
	const float Radius = Style.IsValid() ? Style->Group(TEXT("hud.minimap")).Part(TEXT("map")).GetSize().X * 0.5f : 92.f;
	OutOffset = (Mark.World - GetMapHero()) / FMath::Max(Model.MinimapCmPerPixel, 1.f);
	OutSize = 1.f;
	if (bOutOnRim)
	{
		*bOutOnRim = false;
	}
	if (FBSUIMapSigns::HoldOnRim(OutOffset, Radius))
	{
		// What the hero is after stays on the rim, a little smaller, when it is farther than the minimap shows.
		if (!Mark.bChase)
		{
			return false;
		}
		OutSize = FBSUIMapSigns::RimSize;
		if (bOutOnRim)
		{
			*bOutOnRim = true;
		}
	}
	return true;
}

FVector2f UBSUISubsystem::GetMapPictureSize() const
{
	return Style.IsValid() ? Style->Group(TEXT("win.map")).Part(TEXT("map")).GetSize() : FVector2f(1216.f, 760.f);
}

int32 UBSUISubsystem::FindMapMarkAt(const FVector2f& AtPicture, float Within) const
{
	const FVector2f Size = GetMapPictureSize();
	// The picture as it is shown (zoomed and moved; task hud-001), the same as the map draws it: a mark outside is not there.
	const FMapView View = GetMapView();
	int32 Found = INDEX_NONE;
	float BestRank = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < Model.Marks.Num(); ++Index)
	{
		const FBSUIMapMark& Mark = Model.Marks[Index];
		const bool bDestination = Model.TravelSign.IsNone() && Model.Guide.Matches(Mark);
		const FVector2f At = View.ToShown(WorldToMapUV(bDestination ? Model.Guide.Goal : Mark.World, false)) * Size;
		if (At.X < 0.f || At.Y < 0.f || At.X > Size.X || At.Y > Size.Y)
		{
			continue;
		}
		// The reach is the true distance; within it a quest's mark wins over a trade's on the same spot (a vendor who is
		// also a quest's goal): for the ranking only, the other counts as 4 pixels farther.
		// On the map of a travel sign a destination within reach wins over every other mark, however near (travel-001).
		const float Distance = FVector2f::Distance(At, AtPicture);
		const float Rank = !Model.TravelSign.IsNone() ? Distance + (IsTravelMark(Mark) ? 0.f : 1000.f) : Distance + (Model.Guide.Matches(Mark) ? -14.f : (Mark.QuestId.IsNone() ? 4.f : 0.f));
		if (Distance <= Within && Rank < BestRank)
		{
			BestRank = Rank;
			Found = Index;
		}
	}
	return Found;
}

bool UBSUISubsystem::MakeMapNote(const FBSUIMapMark& Mark, FBSUITooltip& OutNote) const
{
	if (Mark.QuestId.IsNone())
	{
		return false;
	}
	OutNote = FBSUITooltip();
	OutNote.Key = Mark.Key;
	OutNote.Title = Mark.QuestTitle;
	OutNote.TitleColor = TEXT("item.quest");
	// Who or where, when the step does not say it ("Waits for a quest of yours", "Sweetgrass Bundles cut: 0/4").
	if (!Mark.Name.IsEmpty() && !Mark.Step.Contains(Mark.Name))
	{
		OutNote.Add(Mark.Name, TEXT("thread.300"));
	}
	OutNote.Add(Mark.Step, TEXT("ivory"));
	OutNote.Add(Mark.Progress, TEXT("ivory.dim"));
	// Every other quest at the same mark: its title in the quest's colour, its step, its progress.
	for (const FBSUIMapNote& Note : Mark.MoreNotes)
	{
		OutNote.Add(Note.QuestTitle, TEXT("item.quest"));
		OutNote.Add(Note.Step, TEXT("ivory"));
		OutNote.Add(Note.Progress, TEXT("ivory.dim"));
	}
	return true;
}

bool UBSUISubsystem::TrackQuest(FName Quest, FName Step, FName Mark)
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Quests || Quest.IsNone() || Step == TEXT("waits")) return false;
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	const FBSQuestLogEntry* Entry = Entries.FindByPredicate([Quest](const FBSQuestLogEntry& Row) { return Row.Id == Quest; });
	if (!Entry) return false;
	if (!Step.IsNone())
	{
		const bool bCurrent = Entry->State == EBSQuestState::ReadyToTurnIn ? Step == TEXT("turnin")
			: Entry->Objectives.ContainsByPredicate([Step](const FBSQuestObjectiveView& Objective)
			{ return Objective.bCurrent && !Objective.bDone && Objective.Id == Step; });
		if (!bCurrent) return false;
	}
	Model.Guide.Choose(Quest, Step, Mark);
	if (const UBSUIIconSubsystem* Icons = UBSUIIconSubsystem::Get(this))
	{
		Model.Guide.Colour = Icons->QuestColour(Quest);
	}
	Model.Guide.Update(this, GetMapHero(), Model.HeroLocation.Z, Entries, Model.Marks);
	if (!Model.Guide.bKnown || (Model.Guide.bRoute && !Model.Guide.bArrived && Model.Guide.Path.IsEmpty()))
	{
		AddChatLine(Model.Guide.Hint(), TEXT("chat.system"), false);
	}
	return true;
}

void UBSUISubsystem::TrackMarker(const FBSUIMapMark& Mark)
{
	if (Model.Guide.Matches(Mark) && TrackQuest(Model.Guide.Quest, Model.Guide.Step, Mark.Key)) return;
	if (TrackQuest(Mark.QuestId, Mark.NoteWhat, Mark.Key)) return;
	for (const FBSUIMapNote& Note : Mark.MoreNotes)
	{
		if (TrackQuest(Note.QuestId, Note.What, Mark.Key)) return;
	}
}

int32 UBSUISubsystem::ClickMap(int32 MarkIndex)
{
	const FBSUIMapMark* Mark = Model.Marks.IsValidIndex(MarkIndex) ? &Model.Marks[MarkIndex] : nullptr;
	// The map opened at a fast travel sign: a click on a destination travels there (travel-001).
	if (Mark && !Model.TravelSign.IsNone() && TravelToMark(*Mark))
	{
		return INDEX_NONE;
	}
	if (Mark && Model.TravelSign.IsNone()) TrackMarker(*Mark);
	// Only a quest's mark has a note to pin. The same mark again closes its note, as a click anywhere else does.
	const FName Key = Mark && !Mark->QuestId.IsNone() ? Mark->Key : NAME_None;
	PinnedMapMark = Key == PinnedMapMark ? FName() : Key;
	if (!PinnedMapMark.IsNone())
	{
		// What it was pinned for: the quest's step that stands first in the note now.
		PinnedQuest = Mark->QuestId;
		PinnedWhat = Mark->NoteWhat;
	}
	if (Settings && Settings->bDebugLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Interface: a click on the map %s"), PinnedMapMark.IsNone() ? TEXT("leaves no note") : *FString::Printf(TEXT("pins the note of '%s'"), *Mark->Name));
	}
	return PinnedMapMark.IsNone() ? INDEX_NONE : MarkIndex;
}

const FBSUITooltip& UBSUISubsystem::GetMapTip(const FBSUIMapMark& Mark) const
{
	if (Mark.Key.IsNone() || Mark.Key != MapTipKey || MapTipSerial != MarksSerial)
	{
		MapTipKey = Mark.Key;
		MapTipSerial = MarksSerial;
		if (!MakeMapNote(Mark, MapTip))
		{
			// No quest's mark: who it is and his trade, or the quest he has to offer.
			MapTip = FBSUITooltip();
			MapTip.Key = Mark.Key;
			MapTip.Title = Mark.Name;
			MapTip.TitleColor = Mark.Kind >= 2 ? FName(TEXT("thread.300")) : FName(TEXT("item.quest"));
			MapTip.Add(Mark.Line, TEXT("ivory.dim"));
		}
		// The last line: the service of a person whose quest has the mark, or what a service means for the hero now
		// (a trainer's next skill; task items-001).
		MapTip.Add(Mark.More, Mark.Kind >= 2 ? FName(TEXT("thread.300")) : FName(TEXT("ivory.dim")));
	}
	return MapTip;
}

const FBSUIMapMark* UBSUISubsystem::GetPinnedMapMark() const
{
	if (!Model.bMapOpen || PinnedMapMark.IsNone())
	{
		return nullptr;
	}
	const FName Pinned = PinnedMapMark;
	return Model.Marks.FindByPredicate([Pinned](const FBSUIMapMark& Mark) { return Mark.Key == Pinned; });
}

void UBSUISubsystem::GatherReach(const UBSQuestSubsystem* Quests)
{
	Reachables.Reset();
	const FString PromptBefore = Model.PromptText;
	Model.PromptText.Reset();
	Model.bPromptChosen = false;
	ChoiceKind = 0;
	ChoiceId = NAME_None;
	ChoicePoint = 0;
	const FVector Hero = Model.HeroLocation;
	const ACharacter* HeroBody = GetHero();
	const FVector Forward = HeroBody ? HeroBody->GetActorForwardVector() : FVector::ForwardVector;
	// One choice among everything in reach of F, people, things of a quest and seats together. First what the player chose with a click, while it is in reach:
	// the person in the target frame, or a thing he clicked. Then the one he faces and stands nearest to, what a quest
	// of the log wants counting as nearer (UBSNpcSubsystem::ReachScore). The prompt names the choice and F does it.
	// Until then a thing in reach came before any person, whoever was in the target frame.
	int32 BestRank = -1;
	double BestScore = TNumericLimits<double>::Max();
	bool bChosenThingInReach = false;
	auto Offer = [&](int32 Kind, FName Id, int32 Point, double Score, const FString& Words, bool bChosen)
	{
		// At the press of the key, what the prompt named comes before everything while it is in reach (Interact).
		const bool bKept = KeepKind != 0 && Kind == KeepKind && Id == KeepId && Point == KeepPoint;
		const int32 Rank = bKept ? 2 : bChosen ? 1 : 0;
		if (Rank > BestRank || (Rank == BestRank && Score < BestScore))
		{
			BestRank = Rank;
			BestScore = Score;
			ChoiceKind = Kind;
			ChoiceId = Id;
			ChoicePoint = Point;
			Model.PromptText = Words;
			Model.bPromptChosen = bChosen;
		}
	};
	FBSUIGathered Asked;
	if (Quests)
	{
		for (const FBSQuestThingView& Thing : ThingsNow(*Quests, Asked))
		{
			// Only what F would use now: a thing a quest wants is named when the hero stands in reach of it, not from afar.
			if (!Thing.bInReach)
			{
				continue;
			}
			Reachables.Add({ Thing.Location + FVector(0.0, 0.0, 60.0), Thing.Name, false, BSLOC("Right click to use") });
			// "Cut: sweetgrass", "Read: guild ledger"; a seat's name is its prompt already ("Sit"), and an animal of the
			// paddock has its own whole words ("Offer sweetgrass").
			const FString Words = !Thing.Prompt.IsEmpty() ? Thing.Prompt : (Thing.bSeat || Thing.Verb.IsEmpty()) ? Thing.Name : BSFMT("{Verb}: {Name}", FBSArg::Typed(TEXT("Verb"), Thing.Verb), { TEXT("Name"), Thing.Name });
			const bool bChosenThing = !Thing.bSeat && Thing.ObjectId == ChosenThing && Thing.Point == ChosenPoint;
			bChosenThingInReach |= bChosenThing;
			Offer(Thing.bSeat ? 3 : 2, Thing.ObjectId, Thing.Point, UBSNpcSubsystem::ReachScore(Hero, Forward, Thing.Location, Thing.bWanted ? 2 : 0), Words, bChosenThing);
		}
	}
	// Then the people near enough to talk to.
	if (const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this))
	{
		const float Range = UBSNpcSettings::Get()->TalkRange;
		const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
		for (const FBSNpcPoint& Point : PeopleNow(*People, Asked))
		{
			const float Distance = static_cast<float>(FVector::DistSquared2D(Point.Location, Hero));
			if (Distance > Range * Range)
			{
				continue;
			}
			// What a right click on him does: a vendor trades, the hero's own trainer trains, anyone else talks.
			const TCHAR* Hint = Items && Items->IsVendor(Point.Id) ? BSLOC("Right click to trade") : (Items && Items->IsTrainer(Point.Id) && CanTradeWith(Point.Id)) ? BSLOC("Right click to train") : BSLOC("Right click to talk");
			Reachables.Add({ Point.Location + FVector(0.0, 0.0, 110.0), Point.Name, true, Hint });
		}
		// The people's own choice among themselves (the one in the target frame, one a quest wants, the one he faces),
		// offered against the things by the same rule.
		FName PersonId;
		FString PersonName;
		FVector PersonAt;
		int32 Wanted = 0;
		double Score = 0.0;
		bool bTarget = false;
		if (People->GetTalkChoiceRated(PersonId, PersonName, PersonAt, Wanted, Score, bTarget))
		{
			// (A thing he clicked takes the key from the person in the target frame only while that thing is in reach.)
			Offer(1, PersonId, 0, Score, BSFMT("Talk to {Name}", { TEXT("Name"), PersonName }), bTarget && !bChosenThingInReach);
		}
	}
	// A rune stone in reach (runes-001): "Touch: rune stone", offered against the rest by the same rule; not to a dead
	// hero, whom the stone refuses.
	if (const UBSRuneSubsystem* Runes = (HeroBody && !Model.Player.bDead) ? UBSRuneSubsystem::Get(this) : nullptr)
	{
		double Score = 0.0;
		if (const FBSRuneStone* Stone = Runes->StoneInReach(HeroBody, &Score))
		{
			Offer(4, Stone->Id, 0, Score, BSFMT("{Verb}: {Name}", FBSArg::Typed(TEXT("Verb"), BSLOCX("Touch", "prompt")), { TEXT("Name"), BSLOC("rune stone") }), false);
		}
	}
	// A fast travel sign in reach (travel-001): "Fast travel", by the same rule; not to a dead hero, and not while his trip
	// is under way (the map closes at the click, and the prompt must not come back while the screen goes dark: the judge's
	// look at the trip's clip).
	if (const UBSTravelSubsystem* Travel = (HeroBody && !Model.Player.bDead && !UBSTravelSubsystem::IsTravelling(HeroBody)) ? UBSTravelSubsystem::Get(this) : nullptr)
	{
		double Score = 0.0;
		if (const FBSTravelDestination* Sign = Travel->SignInReach(HeroBody, &Score))
		{
			Offer(5, Sign->Id, 0, Score, BSLOC("Fast travel"), false);
		}
	}
	// The secret demon (demon-001): a red stone's "Press", the pentagram's "?" and, in its middle when all is ready,
	// "???", and the way back's "Return"; by the same rule, never to a dead hero.
	if (const UBSDemonSubsystem* Demon = (HeroBody && !Model.Player.bDead) ? UBSDemonSubsystem::Get(this) : nullptr)
	{
		FName DemonId;
		int32 DemonPoint = 0;
		FString DemonWords;
		double Score = 0.0;
		if (Demon->GetReach(HeroBody, DemonId, DemonPoint, DemonWords, Score))
		{
			Offer(6, DemonId, DemonPoint, Score, DemonWords, false);
		}
	}
	if (Model.PromptText != PromptBefore)
	{
		Model.PromptSince = Model.Now;
	}
	// No prompt while a window of a person or the paddock is open: the answer is on the screen already.
	if (Model.bQuestDialog || Model.bMountChoice || Model.bBoardOpen || Model.bGuildOpen || Model.bVendorOpen || Model.bTrainerOpen || Model.bDemonOpen)
	{
		Model.PromptText.Reset();
	}
}

void UBSUISubsystem::OfferReachHint()
{
	// The pointer over someone or something in reach says what a right click would do. The kit has one cursor,
	// so the hint is a small tooltip at the pointer.
	const APlayerController* Controller = BoundController.Get();
	if (!Controller || !Root.IsValid() || Reachables.Num() == 0 || Model.bQuestDialog || Model.bMountChoice || Model.bBoardOpen || Model.bGuildOpen || Model.bVendorOpen || Model.bTrainerOpen || Model.bDemonOpen || Model.bMapOpen || Model.bMenuOpen || Model.bSettingsOpen)
	{
		return;
	}
	const FVector2f Pointer = Root->AbsoluteToPicture(GetPointerAbsolute());
	const float Near = 46.f * Model.Scale;
	const FReachable* Under = nullptr;
	float Best = Near * Near;
	const FBSUIProjector Project(Controller);
	for (const FReachable& Each : Reachables)
	{
		FVector2D Screen;
		if (Project.ToScreen(Each.World, Screen))
		{
			const float Distance = FVector2f::DistSquared(FVector2f(Screen), Pointer);
			if (Distance < Best)
			{
				Best = Distance;
				Under = &Each;
			}
		}
	}
	if (Under)
	{
		FBSUITooltip Tip;
		Tip.Key = FName(*(TEXT("reach_") + Under->Name));
		Tip.Title = Under->Name;
		Tip.Add(Under->Hint, TEXT("ivory.dim"));
		OfferTooltip(Tip);
	}
}

bool UBSUISubsystem::CloseQuestDialog()
{
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	FBSQuestDialog Dialog;
	if (!Quests || !Quests->GetDialog(Dialog) || Dialog.Kind == EBSQuestDialogKind::None)
	{
		return false;
	}
	// As the N key does: an offer is declined (the person offers it again when asked), anything else only closes.
	if (Dialog.Kind == EBSQuestDialogKind::Offer)
	{
		Quests->DeclineOffer();
	}
	else
	{
		Quests->CloseDialog();
	}
	return true;
}

void UBSUISubsystem::HandleQuestAccepted(FName QuestId)
{
	PlaySound(TEXT("quest_accepted"));
	ShowHelp(TEXT("quest"), BSFMT("Your first task. {Key} opens the quest log.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::QuestLog)), 8.f);
	// Accepting a quest only accepts it.
	// Until then the trade of someone who also sells or teaches followed by itself when his window was gone. Now it
	// opens when it is asked for: by the window's own button, or by talking to him again (HandleTalkStarted).
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a quest accepted"));
	}
}

void UBSUISubsystem::HandleQuestObjective(FName QuestId, FName ObjectiveId, int32 Count, int32 Needed)
{
	ObjectiveFrame = GFrameCounter;
	// Several counts in one moment (a test, a pile picked up) sound once.
	if (Model.Now - LastObjectiveSound > 0.25)
	{
		LastObjectiveSound = Model.Now;
		PlaySound(TEXT("quest_objective"));
	}
}

void UBSUISubsystem::HandleQuestCompleted(FName QuestId)
{
	PlaySound(TEXT("quest_done"));
	// As after an accepted quest: handing one in opens no trade by itself.
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a quest handed in"));
	}
}

void UBSUISubsystem::LogQuestState() const
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Quests)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: quests: no quest subsystem in this world"));
		return;
	}
	FBSQuestDialog Dialog;
	FString Window = TEXT("closed");
	if (Quests->GetDialog(Dialog) && Dialog.Kind != EBSQuestDialogKind::None)
	{
		const TCHAR* Kind = Dialog.Kind == EBSQuestDialogKind::Offer ? TEXT("an offer") : Dialog.Kind == EBSQuestDialogKind::TurnIn ? TEXT("a hand-in") : TEXT("a reminder");
		Window = FString::Printf(TEXT("%s of '%s' from %s, %d objectives, rewards %d experience, %d silver, %d items, a choice of %d"), Kind, *Dialog.Title, *Dialog.NpcName,
			Dialog.Objectives.Num(), Dialog.Rewards.Experience, Dialog.Rewards.Silver, Dialog.Rewards.Items.Num(), Dialog.Rewards.ChooseOne.Num());
	}
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	FString Log;
	for (const FBSQuestLogEntry& Entry : Entries)
	{
		Log += FString::Printf(TEXT("%s'%s'%s"), Log.IsEmpty() ? TEXT("") : TEXT(", "), *Entry.Title, Entry.State == EBSQuestState::ReadyToTurnIn ? TEXT(" (ready)") : TEXT(""));
	}
	TArray<FBSQuestTrackerLine> Lines;
	int32 Folded = 0;
	Quests->GetTrackedLines(Lines, Folded);
	FString Tracker;
	for (const FBSQuestTrackerLine& Line : Lines)
	{
		Tracker += FString::Printf(TEXT("%s%s%s%s"), Tracker.IsEmpty() ? TEXT("") : TEXT(" | "), Line.bIsTitle ? TEXT("# ") : TEXT(""), *Line.Text, Line.bDone ? TEXT(" (done)") : TEXT(""));
	}
	if (Folded > 0)
	{
		Tracker += FString::Printf(TEXT(" | +%d more"), Folded);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: quests: a person's window %s; the log (%s) holds %d: %s"), *Window, Model.bLogOpen ? TEXT("open") : TEXT("closed"), Entries.Num(),
		Log.IsEmpty() ? TEXT("nothing") : *Log);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: tracker: %s"), Tracker.IsEmpty() ? TEXT("nothing") : *Tracker);
	FString Mounts;
	if (Quests->HasMountChoice())
	{
		TArray<FBSQuestMountChoice> Choices;
		Quests->GetMountChoices(Choices);
		for (const FBSQuestMountChoice& Choice : Choices)
		{
			Mounts += FString::Printf(TEXT("%s%s%s"), Mounts.IsEmpty() ? TEXT("") : TEXT(", "), *Choice.Name, Choice.bCurrent ? TEXT(" (his)") : Choice.bInStable ? TEXT(" (in the stable)") : TEXT(" (not yet)"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: in reach: F would '%s'; %d people and things a right click answers; the mount choice %s%s"),
		Model.PromptText.IsEmpty() ? TEXT("do nothing") : *Model.PromptText, Reachables.Num(), Quests->HasMountChoice() ? TEXT("open: ") : TEXT("closed"), *Mounts);
	FString Marks;
	int32 Givers = 0, HandIns = 0, Waiting = 0, Goals = 0;
	const FVector2f Hero(static_cast<float>(Model.HeroLocation.X), static_cast<float>(Model.HeroLocation.Y));
	FString Trades;
	int32 Vendors = 0, Trainers = 0, OtherServices = 0;
	static const FName TrainerService(TEXT("trainer"));
	static const FName TraderService(TEXT("trader"));
	for (const FBSUIMapMark& Mark : Model.Marks)
	{
		if (Mark.Kind >= 2)
		{
			(Mark.Service == TrainerService ? Trainers : Mark.Service == TraderService ? Vendors : OtherServices) += 1;
			if (Trades.Len() < 420)
			{
				Trades += FString::Printf(TEXT("%s%s '%s' %.0f m%s"), Trades.IsEmpty() ? TEXT("") : TEXT(", "), *Mark.Service.ToString(), *Mark.Name,
					FVector2f::Distance(Mark.World, Hero) / 100.f, Mark.bChase ? TEXT(" (kept on the rim)") : TEXT(""));
			}
			continue;
		}
		const FString Piece = Mark.Piece.ToString();
		(Piece.EndsWith(TEXT("available")) ? Givers : Piece.EndsWith(TEXT("turnin")) ? HandIns : Piece.EndsWith(TEXT("inactive")) ? Waiting : Goals) += 1;
		if (Marks.Len() < 420)
		{
			Marks += FString::Printf(TEXT("%s%s '%s' %.0f m"), Marks.IsEmpty() ? TEXT("") : TEXT(", "), *Piece.Replace(TEXT("marker_quest_"), TEXT("")).Replace(TEXT("pip_quest"), TEXT("goal")), *Mark.Name,
				FVector2f::Distance(Mark.World, Hero) / 100.f);
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: marks on the minimap and the map: %d with a quest, %d to hand in to, %d waiting, %d goals: %s"), Givers, HandIns, Waiting, Goals,
		Marks.IsEmpty() ? TEXT("none") : *Marks);
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: people with a service's mark on the minimap and the map: %d traders, %d trainers, %d others: %s"), Vendors, Trainers, OtherServices,
		Trades.IsEmpty() ? TEXT("none") : *Trades);
}
