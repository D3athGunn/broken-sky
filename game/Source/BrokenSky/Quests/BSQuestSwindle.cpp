// The swindler in Highcrown and the game's first choice (task quests-002, 6 Dec 2026, the swindler quest).
//
//   His table     A man sits at a shell game in Gate Court (ABSShellGame). Talked to, he offers a round for Stake
//                 silver: the camera cuts to the table, the cups are shuffled, "Choose a cup" stands on the screen until
//                 the hero chooses one (a click on it, or a key: UBSShellPick, quests-002-fix-1), and he loses, every
//                 time (the ball is under another cup). He says one of his losing lines. The silver lost there is
//                 counted from the first round on (UBSQuestSession::Tallies), so that one ending can pay it back.
//   The quest     Three townsfolk a few metres off call out to the hero and give the quest (quests.json): tell him you
//                 know he cheats. Accused (a talk objective), he says it is honest business and runs off along Flight,
//                 then stands panting where he gives out. Caught, he begs (a "choose" objective, the game's first
//                 choice): take his winnings (he pays at once, walks back to his table and is never talked to again) or
//                 call the watch (the watchman walks over from his post and stands with him, talking). Either way the
//                 hero goes back to the three: the quest's endings ("endings" in quests.json) pay food only, or every
//                 silver lost at his table, 20 more and a healing food.
//
// Where he is follows from the quest's progress (WantedSwindleState), so a save puts everyone where they belong; a
// change seen in play is walked or run. Single player, as every quest is in stage 1 (the quests' tick runs only where
// the local player's rules run).

#include "BSQuestSubsystem.h"
#include "BSHandWork.h"
#include "BSHeroCharacter.h"
#include "BSInventoryComponent.h"
#include "BSKeyMap.h"
#include "BSNet.h"
#include "BSCombatComponent.h"
#include "BSHeroMovementComponent.h"
#include "BSNetRequests.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSNpcTypes.h"
#include "BSQuestSettings.h"
#include "BSShellCheats.h"
#include "BSShellGame.h"
#include "BSShellPick.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FName SwindleChoose(TEXT("choose"));
	const FName SwindleKindNpc(TEXT("npc"));
	const FName SwindleTable(TEXT("shell_game"));
	const FName SwindleSitSeat(TEXT("sit_seat"));
	const FName SwindleLost(TEXT("shell_lost"));
	const FName SwindleBroke(TEXT("shell_broke"));
	const FName SwindleBusy(TEXT("busy"));
	const FName SwindleWatchTalk(TEXT("watch_talk"));
	/** The swindler sits this far behind the table's middle (his stool is 42.5 cm further back: ABSShellGame). */
	constexpr double SwindleSeatBack = 30.0;
	/** The round ends this long after the ball is shown, and the hero waits at most this long to be asked to pick. */
	constexpr double ShellLeaveAfter = 0.6;
	constexpr double ShellPickPatience = 45.0;
	/** A round needs the hero this near the swindler (the people's talk reach, 450 cm, and the table between them). */
	constexpr double ShellReach = 600.0;

	enum ESwindle : int32 { SwindleAtTable = 0, SwindleFled = 1, SwindleBribed = 2, SwindleHeld = 3 };

	const TCHAR* SwindleWord(int32 State)
	{
		switch (State)
		{
		case SwindleAtTable: return TEXT("table");
		case SwindleFled: return TEXT("fled");
		case SwindleBribed: return TEXT("bribed");
		case SwindleHeld: return TEXT("held");
		default: return TEXT("none");
		}
	}

	ACharacter* SwindleHero(const UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	FVector2D SwindleDir(float Yaw)
	{
		return FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
	}

	float SwindleYawTo(const FVector2D& From, const FVector2D& To)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)));
	}
}

// ------------------------------------------------------------------------------------------------ the choice

bool UBSQuestSubsystem::IsStepOffBranch(const FBSQuestSpec& Quest, const FBSQuestProgress* Progress, int32 StepIndex)
{
	return Quest.Steps.IsValidIndex(StepIndex) && !Quest.Steps[StepIndex].OnlyIf.IsNone() && (!Progress || Progress->Chosen != Quest.Steps[StepIndex].OnlyIf);
}

bool UBSQuestSubsystem::IsStepPassed(const FBSQuestSpec& Quest, const FBSQuestProgress& Progress, int32 StepIndex)
{
	if (!Quest.Steps.IsValidIndex(StepIndex))
	{
		return false;
	}
	if (IsStepOffBranch(Quest, &Progress, StepIndex))
	{
		return true;
	}
	for (const FBSQuestObjectiveSpec& Objective : Quest.Steps[StepIndex].Objectives)
	{
		if (Progress.Counts.FindRef(Objective.Id) < Objective.Count)
		{
			return false;
		}
	}
	return true;
}

bool UBSQuestSubsystem::OpenObjectiveChoice(FName NpcId, FString& OutText)
{
	// An open "choose" objective that asks this person: his question, and a button for each answer.
	const UBSQuestSession* Session = GetSession();
	if (!Session)
	{
		return false;
	}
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
			if (Objective->Type != SwindleChoose || Objective->TargetKind != SwindleKindNpc || Objective->TargetId != NpcId || Objective->Options.Num() == 0)
			{
				continue;
			}
			OpenDialog(EBSQuestDialogKind::Progress, *Quest, NpcId, Objective->Ask);
			// The answer decides the rewards (the quest's endings): the window shows none until then.
			Dialog.Rewards = FBSQuestRewards();
			Dialog.bChoice = true;
			Dialog.ChoiceFor = Objective->Id;
			Dialog.SubLine = BSLOC("Your choice");
			for (const FBSQuestOptionSpec& Option : Objective->Options)
			{
				Dialog.ChoiceIds.Add(Option.Id);
				Dialog.ChoiceLabels.Add(FBSText::Tr(Option.Label));
			}
			OutText = Objective->Ask;
			Note(FString::Printf(TEXT("%s %s: %s asks the hero to choose (%d answers)"), *QuestId.ToString(), *Objective->Id.ToString(), *NpcId.ToString(), Objective->Options.Num()));
			return true;
		}
	}
	return false;
}

bool UBSQuestSubsystem::ChooseFromDialog(int32 Index)
{
	// A window's button: the local player's own rules (stage 1: quests are single player's; online it goes to the server
	// with the quests' other requests).
	if (Dialog.Kind == EBSQuestDialogKind::None || !Dialog.bChoice || !Dialog.ChoiceIds.IsValidIndex(Index))
	{
		return false;
	}
	if (!FBSNet::RunsLocalPlayerRules(GetWorld()))
	{
		// Online the answer and the stake are the server's (online-a-001: ServeChoose, ServeShell).
		return FBSNet::IsJoinedClient(GetWorld()) && IsKindOpen(TEXT("swindle")) && ChooseOnline(Index);
	}
	const FName NpcId = Dialog.NpcId;
	// The swindler's table: a round, or he lets the hero walk on.
	if (Dialog.ChoiceFor == SwindleTable)
	{
		if (Index == 0)
		{
			return StartShellRound();
		}
		EndDialog();
		if (UBSNpcSubsystem* People = GetPeople())
		{
			People->EndTalk(true);
		}
		return true;
	}
	// A quest's choice. The window may be stale (the objective counted meanwhile): asked again, nothing happens.
	UBSQuestSession* Session = GetSession();
	const FBSQuestSpec* Quest = Data.Find(Dialog.QuestId);
	FBSQuestProgress* Progress = Session ? Session->Progress.Find(Dialog.QuestId) : nullptr;
	const FBSQuestObjectiveSpec* Objective = Quest ? Data.FindObjective(*Quest, Dialog.ChoiceFor) : nullptr;
	TArray<const FBSQuestObjectiveSpec*> Open;
	if (Quest && Progress)
	{
		GetOpenObjectives(*Quest, *Progress, Open);
	}
	if (!Objective || !Open.Contains(Objective) || !Objective->Options.IsValidIndex(Index))
	{
		Note(TEXT("the choice asked is no longer open: nothing is chosen"));
		EndDialog();
		return false;
	}
	const FBSQuestOptionSpec& Option = Objective->Options[Index];
	Progress->Chosen = Option.Id;
	Note(FString::Printf(TEXT("%s %s: the hero chooses \"%s\" (%s)"), *Quest->Id.ToString(), *Objective->Id.ToString(), *Option.Label, *Option.Id.ToString()));
	EndDialog();
	if (UBSNpcSubsystem* People = GetPeople(); People && !Option.Say.IsEmpty())
	{
		People->SayInParts(NpcId, FBSText::Tr(Option.Say));
	}
	// An answer's silver is paid once a game: given up and taken again, the quest asks again, but the purse he paid
	// from stays empty (the session's tally "paid.<quest>.<answer>", saved with the others).
	int32 Silver = Option.Silver;
	if (Silver > 0)
	{
		int32& Paid = Session->Tallies.FindOrAdd(FName(*FString::Printf(TEXT("paid.%s.%s"), *Quest->Id.ToString(), *Option.Id.ToString())));
		if (Paid > 0)
		{
			Note(FString::Printf(TEXT("%s: its %d silver was paid once already: not again"), *Option.Id.ToString(), Silver));
			Silver = 0;
		}
		Paid = 1;
	}
	GiveSilver(Silver);
	Advance(Quest->Id, Objective->Id, Objective->Count);
	// The talk ends with the answer (his words are said): he is free to talk to others, the watchman too.
	if (UBSNpcSubsystem* People = GetPeople(); People && People->GetTalkNpcId() == NpcId)
	{
		People->EndTalk(false);
	}
	AskSave(TEXT("a quest's choice"));
	return true;
}

// ------------------------------------------------------------------------------------------------ his talk

bool UBSQuestSubsystem::HandleSwindlerTalk(FName NpcId, FString& OutText)
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	if (Spec.Npc.IsNone() || NpcId != Spec.Npc)
	{
		return false;
	}
	UBSNpcSubsystem* People = GetPeople();
	if (!People)
	{
		return false;
	}
	const int32 State = SwindleShown;
	if (People->IsPersonGoing(NpcId) || SwindleArriving >= 0)
	{
		// On the run, or on his way back: he has no breath for talk.
		People->SayLine(NpcId, EBSNpcLineKind::React, SwindleBusy);
		OutText.Reset();
		return true;
	}
	if (State == SwindleHeld)
	{
		// With the watchman: he has his hands full.
		People->SayLine(NpcId, EBSNpcLineKind::React, SwindleWatchTalk);
		return true;
	}
	// Accused, or caught: the quest's own talk (HandleOpeningLine goes on).
	const UBSQuestSession* Session = GetSession();
	const FBSQuestProgress* Progress = Session ? Session->Progress.Find(Spec.Quest) : nullptr;
	const FBSQuestSpec* Quest = Data.Find(Spec.Quest);
	if (Progress && Quest)
	{
		TArray<const FBSQuestObjectiveSpec*> Open;
		GetOpenObjectives(*Quest, *Progress, Open);
		for (const FBSQuestObjectiveSpec* Objective : Open)
		{
			if (Objective->Id == Spec.AccuseObjective || Objective->Id == Spec.ChooseObjective)
			{
				return false;
			}
		}
	}
	if (State != SwindleAtTable)
	{
		return false;
	}
	// At his table: a round for the stake? (His greeting is his patter; the window says the rules.)
	Dialog = FBSQuestDialog();
	Dialog.Kind = EBSQuestDialogKind::Progress;
	Dialog.QuestId = NAME_None;
	Dialog.NpcId = NpcId;
	Dialog.NpcName = NpcName(NpcId);
	Dialog.Title = BSLOC("The Shell Game");
	Dialog.SubLine = BSFMT("{Stake} silver a round", { TEXT("Stake"), Spec.Stake });
	Dialog.Text = BSFMT("Three cups, one ball. Keep your eye on it, point to the right cup, and I pay you double: {Prize} silver. Nobody leaves my table poor. Well. Nobody leaves it rich.",
		{ TEXT("Prize"), Spec.Stake * 2 });
	Dialog.bChoice = true;
	Dialog.ChoiceFor = SwindleTable;
	Dialog.ChoiceIds = { TEXT("play"), TEXT("leave") };
	Dialog.ChoiceLabels = { BSFMT("Play: {Stake} silver", { TEXT("Stake"), Spec.Stake }), FString(BSLOC("Walk away")) };
	Note(FString::Printf(TEXT("%s offers a round of the shell game for %d silver"), *NpcId.ToString(), Spec.Stake));
	return false;   // his greeting is said; the window is open
}

// ------------------------------------------------------------------------------------------------ a round

namespace
{
	/** "Choose a cup", and how: the small line names the mouse and the player's own keys. */
	void ShowChooseLine(UBSUISubsystem* Interface)
	{
		Interface->ShowBanner(BSFMT("Click it, or press {One}, {Two} or {Three}", UBSKeyMap::Arg(Interface, TEXT("One"), EBSKey::Slot1, true),
			UBSKeyMap::Arg(Interface, TEXT("Two"), EBSKey::Slot2, true), UBSKeyMap::Arg(Interface, TEXT("Three"), EBSKey::Slot3, true)), BSLOC("Choose a cup"));
	}
}

void UBSQuestSubsystem::Deinitialize()
{
	// The world goes (a journey to another level, a disconnect) and no talk's end comes for a round that runs: its
	// layer and its keys do not stay over the next world's picture, and what the round took from its player and its
	// hero is given back the same way as at a round's end (the judge's reads: one clean-up for both ways out).
	bShellRound = false;
	GiveShellBack();
	Super::Deinitialize();
}

APlayerController* UBSQuestSubsystem::GetShellPlayer() const
{
	// A round's player is the one it began with, or nobody: never whoever is first in the world by now (the judge's
	// read). Only with no round running is it the world's first.
	if (bShellRound)
	{
		return ShellPlayer.Get();
	}
	const UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

void UBSQuestSubsystem::GiveShellBack()
{
	if (ShellPick)
	{
		ShellPick->Close();
	}
	// What the round changed is given back to the player and the hero it changed, if they are still there, and to
	// nobody else: not to whoever is first in the world now, nor to a hero made anew meanwhile (the judge's read).
	// Somebody whose own world is going (this one, at its end) goes with it and is left alone; one who went on to
	// another world gets his moves, his view and his body back there.
	auto Stays = [](const AActor* Who)
	{
		const UWorld* Its = Who ? Who->GetWorld() : nullptr;
		return Its && !Its->bIsTearingDown && !Who->IsActorBeingDestroyed();
	};
	ACharacter* Hero = ShellHero.Get();
	APlayerController* Controller = ShellPlayer.Get();
	ShellPlayer.Reset();
	ShellHero.Reset();
	if (Stays(Controller))
	{
		Controller->SetIgnoreMoveInput(false);
		// His view goes back to his body only while the table still has it: a view something else took meanwhile is
		// that one's and stays (the judge's fourth read).
		const AActor* Seen = Controller->GetViewTarget();
		if (Stays(Controller->GetPawn()) && (Seen == nullptr || Seen == ShellTable.Get()))
		{
			Controller->SetViewTarget(Controller->GetPawn());
		}
		if (Hero && Controller->GetPawn() == Hero)
		{
			Controller->SetControlRotation(ShellPrevControl);
		}
	}
	if (Stays(Hero))
	{
		Hero->SetActorHiddenInGame(bShellHeroWasHidden);
		// He faces the table as he did when the round began, whatever the turn keys did meanwhile.
		if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero); Body && ShellTable.IsValid())
		{
			Body->SetFacingYaw(ShellTable->GetPlayerYaw());
		}
	}
}

bool UBSQuestSubsystem::StartShellRound(bool bPaid)
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	UWorld* World = GetWorld();
	ABSShellGame* Game = ShellTable.Get();
	ACharacter* Hero = SwindleHero(World);
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	UBSInventoryComponent* Bag = GetBag();
	UBSNpcSubsystem* People = GetPeople();
	UBSQuestSession* Session = GetSession();
	if (!World || !Game || !Hero || !Controller || (!Bag && !bPaid) || !People || !Session || bShellRound || (!bPaid && !FBSNet::RunsLocalPlayerRules(World)))
	{
		return false;
	}
	// The window may be stale: still talking to him, he at his table (as shown and as the quest wants him, in case it
	// changed since the last tick), the hero at it (in three dimensions: not on a roof over him). (Online the server
	// looked at all of it before it took the stake: bPaid.)
	FVector At;
	if (!bPaid && (People->GetTalkNpcId() != Spec.Npc || SwindleShown != SwindleAtTable || WantedSwindleState() != SwindleAtTable || SwindleArriving >= 0
		|| !People->GetNpcLocation(Spec.Npc, At) || FVector::Dist(At, Hero->GetActorLocation()) > ShellReach))
	{
		Note(TEXT("a round asked of a window gone stale (the talk over, he away, or the hero out of reach): nothing paid"));
		EndDialog();
		return false;
	}
	EndDialog();
	// The choosing needs this player's own picture to put its layer into: without one nothing is paid and no round
	// begins (the judge's read: a stake down and no way to choose).
	const bool bOldRound = ABSShellGame::IsOldWay();
	if (!bOldRound && !UBSShellPick::CanOpenFor(Controller))
	{
		Note(TEXT("a round asked for a player with no picture of his own to choose in: nothing paid"));
		return false;
	}
	if (!bPaid && Bag->GetMoney() < Spec.Stake)
	{
		ShowError(BSFMT("You need {Stake} silver to play", { TEXT("Stake"), Spec.Stake }));
		People->SayLine(Spec.Npc, EBSNpcLineKind::React, SwindleBroke);
		return false;
	}
	// The mouse and the keys are the table's while the round runs (quests-002-fix-1): a click on a cup or a key chooses
	// it, Escape walks away, and nothing else hears them. (The old way, for the task's before film: none of it.) They
	// are put up before the stake goes down: if the layer does not lie in his picture then, nothing is paid (the
	// judge's third read: that the picture's client is there does not say the layer got into it).
	if (!bOldRound)
	{
		if (!ShellPick)
		{
			ShellPick = NewObject<UBSShellPick>(this);
			ShellPick->OnCup.BindUObject(this, &UBSQuestSubsystem::HandleShellCup);
			ShellPick->OnLeave.BindUObject(this, &UBSQuestSubsystem::HandleShellLeave);
		}
		ShellPick->Open(Controller, Game);
		if (!ShellPick->IsUp())
		{
			ShellPick->Close();
			Note(TEXT("the round's choosing layer did not get into the player's picture: nothing paid"));
			return false;
		}
	}
	if (!bPaid && !Bag->AddMoney(-Spec.Stake))
	{
		if (ShellPick)
		{
			ShellPick->Close();
		}
		ShowError(BSFMT("You need {Stake} silver to play", { TEXT("Stake"), Spec.Stake }));
		People->SayLine(Spec.Npc, EBSNpcLineKind::React, SwindleBroke);
		return false;
	}
	// The stake is lost the moment it is down: nobody wins at this table. (Online the server counted it: ServeShell.)
	if (!bPaid)
	{
		int32& Lost = Session->Tallies.FindOrAdd(Spec.Tally);
		Lost = static_cast<int32>(FMath::Min<int64>(static_cast<int64>(Lost) + Spec.Stake, UBSQuestSession::TallyMost));
	}
	Post(BSFMT("You put down {Stake} silver.", { TEXT("Stake"), Spec.Stake }));
	Note(FString::Printf(TEXT("a round of the shell game: the hero pays %d (the purse holds %d; lost at this table so far: %d)"), Spec.Stake, Bag ? Bag->GetMoney() : -1,
		Session ? Session->Tallies.FindRef(Spec.Tally) : 0));
	// The hero stands at the table's front, out of the picture; the camera cuts to the table.
	const double Half = Hero->GetSimpleCollisionHalfHeight();
	FVector Spot = Game->GetPlayerSpot();
	FVector Ground;
	if (People->FindGroundAt(FVector2D(Spot.X, Spot.Y), Ground))
	{
		Spot.Z = Ground.Z;
	}
	if (!bPaid)
	{
		// (Online the server set him there: his client is not to move him.)
		Hero->SetActorLocationAndRotation(Spot + FVector(0.0, 0.0, Half + 2.0), FRotator(0.f, Game->GetPlayerYaw(), 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	}
	// What the round changes, kept to give back: the camera's turn and whether the hero was shown.
	ShellPrevControl = Controller->GetControlRotation();
	bShellHeroWasHidden = Hero->IsHidden();
	Controller->SetControlRotation(FRotator(-10.f, Game->GetPlayerYaw(), 0.f));
	Hero->SetActorHiddenInGame(true);
	Controller->SetIgnoreMoveInput(true);
	Controller->SetViewTarget(Game);
	ShowRoundInterface(true);
	Game->StartRound();
	bShellRound = true;
	bShellRoundPaid = bPaid;
	ShellPlayer = Controller;
	ShellHero = Hero;
	bShellOldRound = bOldRound;
	bShellBannerShown = false;
	ShellOverAt = -1.0;
	ShellPickSince = -1.0;
	if (!bOldRound)
	{
		// Nothing of the interface lies over the cups: the windows a player may have open beside the talk are closed
		// (none can be opened while the round runs: its keys and its layer take every key and press).
		if (UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
		{
			for (const TCHAR* Window : { TEXT("bag"), TEXT("map"), TEXT("character"), TEXT("log"), TEXT("skills"), TEXT("menu"), TEXT("settings") })
			{
				Interface->SetWindowOpen(Window, false);
			}
		}
	}
	return true;
}

void UBSQuestSubsystem::HandleShellCup(int32 Slot)
{
	PickShell(Slot);
}

void UBSQuestSubsystem::HandleShellLeave()
{
	// Escape at the table: the talk with him ends, and with it the round (HandleTalkEnded), as the people's own Escape
	// did before the round's keys lay over it.
	UBSNpcSubsystem* People = GetPeople();
	if (People && People->GetTalkNpcId() == Settings->ShellGame.Npc)
	{
		People->EndTalk(false);
	}
	if (bShellRound)
	{
		EndShellRound(true);
	}
}

bool UBSQuestSubsystem::PickShell(int32 Slot)
{
	ABSShellGame* Game = ShellTable.Get();
	if (!bShellRound || !Game || !Game->Pick(Slot))
	{
		return false;
	}
	if (ACharacter* Hero = IBSHeroPawn::CharacterOf(GetShellPlayer() ? GetShellPlayer()->GetPawn() : nullptr))
	{
		UBSHandWorkSubsystem::Do(Hero, TEXT("shell_cup"), FBSHandPlace(Game->GetCupMiddle(Slot)));   // (he lifts it: AN)
	}
	Note(FString::Printf(TEXT("the hero picks cup %d of 3; the ball was under cup %d and is shown under cup %d"), Slot + 1, Game->GetBallSlotAtPick() + 1, Game->GetShownSlot() + 1));
	// Which cup he lifted, as he sees it (the judge's look of quests-002: in the reveal both cups stand up, and "Click a
	// cup" stayed on the screen). The cups' places on the screen: the one picked is left, middle or right of the others.
	// Only when all three cups are on the screen, apart, is it named; else the line says only that it was empty (the
	// judge's read: a cup that could not be placed must not read as "left").
	const APlayerController* Controller = GetShellPlayer();
	int32 ViewX = 0;
	int32 ViewY = 0;
	if (Controller)
	{
		Controller->GetViewportSize(ViewX, ViewY);
	}
	FVector2D OnScreen[3];
	bool bAllSeen = Controller && ViewX > 0 && ViewY > 0;
	for (int32 Cup = 0; Cup < 3 && bAllSeen; ++Cup)
	{
		bAllSeen = Controller->ProjectWorldLocationToScreen(Game->GetCupMiddle(Cup), OnScreen[Cup])
			&& OnScreen[Cup].X >= 0.0 && OnScreen[Cup].X <= ViewX && OnScreen[Cup].Y >= 0.0 && OnScreen[Cup].Y <= ViewY;
	}
	for (int32 Cup = 0; Cup < 3 && bAllSeen; ++Cup)
	{
		for (int32 Other = Cup + 1; Other < 3; ++Other)
		{
			bAllSeen = bAllSeen && FMath::Abs(OnScreen[Cup].X - OnScreen[Other].X) >= 4.0;
		}
	}
	int32 Left = 0;
	for (int32 Other = 0; Other < 3 && bAllSeen; ++Other)
	{
		Left += Other != Slot && OnScreen[Other].X < OnScreen[Slot].X ? 1 : 0;
	}
	Post(!bAllSeen ? FString(BSLOC("You lift a cup. Empty.")) : Left == 0 ? FString(BSLOC("You lift the left cup. Empty."))
		: Left == 1 ? FString(BSLOC("You lift the middle cup. Empty.")) : FString(BSLOC("You lift the right cup. Empty.")));
	if (UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
	{
		Interface->PlaySound(TEXT("click"));
		const FBSShellGameSpec& Spec = GetDefault<UBSQuestSettings>()->ShellGame;
		// "Choose a cup" was held until now: its time is done, and the round's own next line takes its place at once.
		Interface->LetBannerGo();
		Interface->ShowBanner(BSFMT("You lose {Stake} silver", { TEXT("Stake"), Spec.Stake }), BSLOC("Empty!"));
	}
	return true;
}

bool UBSQuestSubsystem::PickShellAtScreen(float X, float Y)
{
	ABSShellGame* Game = ShellTable.Get();
	const APlayerController* Controller = GetShellPlayer();
	const int32 Slot = Game ? Game->SlotAtScreen(Controller, X, Y) : INDEX_NONE;
	if (Slot != INDEX_NONE)
	{
		PickShell(Slot);
	}
	return true;   // a click during a round is the round's, even one beside the cups
}

void UBSQuestSubsystem::EndShellRound(bool bEarly)
{
	if (!bShellRound)
	{
		return;
	}
	bShellRound = false;
	if (bShellRoundPaid)
	{
		// Online: the server holds the round it took the stake for until it is told it is over (ServeShell, "end").
		bShellRoundPaid = false;
		FBSNetArgs Args;
		Args.AddInt(ShellPaidRound).AddName(TEXT("end"));
		AskKind(TEXT("quest.shell"), Args);
	}
	GiveShellBack();
	ShowRoundInterface(false);
	if (ABSShellGame* Game = ShellTable.Get())
	{
		Game->StopRound();
	}
	++ShellRounds;
	Note(FString::Printf(TEXT("the round of the shell game is over%s: %d rounds played, %d won, %d silver lost at this table"), bEarly ? TEXT(" (the hero walked away)") : TEXT(""),
		ShellRounds, ShellWins, GetTally(Settings->ShellGame.Tally)));
}

void UBSQuestSubsystem::ShowRoundInterface(bool bRound)
{
	// The table has the screen while a round runs: the bars, the frames, the map, the tracker and the prompt go (the
	// prompt is the action bar's); the chat, the banner and the bubbles stay, for his patter and the onlookers' words.
	UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Interface)
	{
		return;
	}
	if (bRound)
	{
		static const TCHAR* const Parts[] = { TEXT("player"), TEXT("target"), TEXT("party"), TEXT("blessings"), TEXT("minimap"), TEXT("actionbar"),
			TEXT("mountbar"), TEXT("tracker"), TEXT("menu"), TEXT("nameplates") };
		for (const TCHAR* Part : Parts)
		{
			if (Interface->IsPartVisible(Part) && !ShellHidParts.Contains(FName(Part)))
			{
				Interface->SetPartVisible(Part, false);
				ShellHidParts.Add(Part);
			}
		}
		return;
	}
	for (const FName& Part : ShellHidParts)
	{
		Interface->SetPartVisible(Part, true);
	}
	ShellGaveBackParts = ShellHidParts;
	ShellHidParts.Reset();
}

FString UBSQuestSubsystem::CheckShellRoundLeftNothing() const
{
	FString Left;
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (bShellRound)
	{
		Left += TEXT("a round still runs; ");
	}
	if (ShellPick && ShellPick->IsOpen())
	{
		Left += TEXT("the round's layer and keys are still up; ");
	}
	if (!Controller || !Pawn)
	{
		return Left + TEXT("no hero with a controller");
	}
	if (Controller->GetViewTarget() != Pawn)
	{
		Left += TEXT("the camera is not the hero's; ");
	}
	if (Controller->IsMoveInputIgnored())
	{
		Left += TEXT("the hero's moves are ignored; ");
	}
	if (Pawn->IsHidden())
	{
		Left += TEXT("the hero is hidden; ");
	}
	if (ShellHidParts.Num() > 0)
	{
		Left += FString::Printf(TEXT("%d parts of the bars still hidden; "), ShellHidParts.Num());
	}
	if (const UBSUISubsystem* Interface = UBSUISubsystem::Get(const_cast<UBSQuestSubsystem*>(this)))
	{
		for (const FName& Part : ShellGaveBackParts)
		{
			if (!Interface->IsPartVisible(Part))
			{
				Left += FString::Printf(TEXT("%s hidden; "), *Part.ToString());
			}
		}
	}
	return Left;
}

int32 UBSQuestSubsystem::GetTally(FName Tally) const
{
	const UBSQuestSession* Session = GetSession();
	return Session ? Session->Tallies.FindRef(Tally) : 0;
}

// ------------------------------------------------------------------------------------------------ where he is

FVector2D UBSQuestSubsystem::SwindlerHome() const
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	return Spec.Table - SwindleDir(Spec.Yaw) * SwindleSeatBack;
}

int32 UBSQuestSubsystem::WantedSwindleState() const
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	const UBSQuestSession* Session = GetSession();
	const FBSQuestProgress* Progress = Session ? Session->Progress.Find(Spec.Quest) : nullptr;
	if (!Progress)
	{
		return SwindleAtTable;
	}
	if (Progress->Chosen == Spec.BribeOption)
	{
		return SwindleBribed;
	}
	if (Progress->Chosen == Spec.WatchOption)
	{
		return SwindleHeld;
	}
	return Progress->Counts.FindRef(Spec.AccuseObjective) > 0 ? SwindleFled : SwindleAtTable;
}

FString UBSQuestSubsystem::GetSwindleState() const
{
	return SwindleWord(SwindleShown);
}

FString UBSQuestSubsystem::CheckSwindlePlace(bool& bOk) const
{
	// Where the bodies really are, against where his state puts them (a test's check): his place, his pose, whether he
	// talks; held, the watchman beside him. On the way somewhere, only that is said.
	bOk = true;
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	const UBSNpcSubsystem* People = GetPeople();
	if (!People || SwindleShown < 0)
	{
		bOk = false;
		return TEXT("not in the level");
	}
	if (SwindleArriving >= 0)
	{
		return FString::Printf(TEXT("on the way to %s"), SwindleWord(SwindleArriving));
	}
	const bool bAway = SwindleShown == SwindleFled || SwindleShown == SwindleHeld;
	const FVector2D Wanted = bAway && Spec.Flight.Num() > 0 ? Spec.Flight.Last() : SwindlerHome();
	const FName WantedPose = SwindleShown == SwindleFled ? FName(TEXT("held")) : (bAway ? FName(NAME_None) : SwindleSitSeat);
	FVector At;
	const bool bThere = People->GetNpcLocation(Spec.Npc, At);
	const double Off = bThere ? FVector2D::Distance(FVector2D(At.X, At.Y), Wanted) : -1.0;
	const FName Pose = People->GetPose(Spec.Npc);
	const bool bTalks = People->IsTalkable(Spec.Npc);
	FString Line = FString::Printf(TEXT("%s %.0f cm from his place, pose %s, %s"), SwindleWord(SwindleShown), Off, Pose.IsNone() ? TEXT("standing") : *Pose.ToString(),
		bTalks ? TEXT("talks") : TEXT("will not talk"));
	bOk = bThere && Off <= 80.0 && Pose == WantedPose && bTalks == (SwindleShown != SwindleBribed);
	if (SwindleShown == SwindleHeld && Spec.WatchWay.Num() > 0)
	{
		FVector Watch;
		const double WatchOff = People->GetNpcLocation(Spec.Watchman, Watch) ? FVector2D::Distance(FVector2D(Watch.X, Watch.Y), Spec.WatchWay.Last()) : -1.0;
		Line += FString::Printf(TEXT(", the watchman %.0f cm from his place beside him"), WatchOff);
		bOk = bOk && WatchOff >= 0.0 && WatchOff <= 80.0;
	}
	return Line;
}

void UBSQuestSubsystem::SpawnShellGame()
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	UWorld* World = GetWorld();
	UBSNpcSubsystem* People = GetPeople();
	FBSNpcSpec Swindler;
	// Seven looks for the ground, the waits between them twice as long each time (1, 2, 4, 8, 16, 32 s): the seventh comes
	// 63 s after the first, for the land to come in. Then it is said once, with the time it took, and the looks go on quietly
	// every 32 s, for land that comes in later (a part of the zone loaded when the player comes near). Before 9 Dec it
	// looked every frame and said so every frame.
	constexpr int32 MostLooks = 7;
	constexpr double QuietLook = 32.0;
	if (ShellTable.IsValid() || Now < ShellTableNextLook || Spec.Npc.IsNone() || !World || !People || !People->GetNpcSpec(Spec.Npc, Swindler))
	{
		return;
	}
	FVector Ground;
	ShellTableFirstLook = ShellTableFirstLook < 0.0 ? Now : ShellTableFirstLook;
	if (!People->FindGroundAt(Spec.Table, Ground))
	{
		if (ShellTableLooks >= MostLooks)
		{
			ShellTableNextLook = Now + QuietLook;
			return;
		}
		ShellTableNextLook = Now + FMath::Min(static_cast<double>(1 << ShellTableLooks), QuietLook);
		if (++ShellTableLooks >= MostLooks)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Quests: no ground under the shell game's table at x=%.0f y=%.0f in %d looks over %.0f s: none here yet; looking again every %.0f s without a word"),
				Spec.Table.X, Spec.Table.Y, MostLooks, Now - ShellTableFirstLook, QuietLook);
		}
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABSShellGame* Game = World->SpawnActor<ABSShellGame>(ABSShellGame::StaticClass(), Ground, FRotator(0.f, Spec.Yaw, 0.f), Params);
	if (!Game)
	{
		return;
	}
	Game->Setup(Spec.TableMesh, Spec.CupMesh, Spec.BallMesh, Spec.StoolMesh, Spec.ShuffleSeconds, 1729);
	Game->SetCupLook(Spec.CupWood, Spec.CupWoodSlot, Spec.CupOutline);
	ShellTable = Game;
	UBSShellCheats::RegisterWithCheatManagers();
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the shell game's table stands in %s at x=%.0f y=%.0f z=%.0f, %s at it"), TEXT("Gate Court"), Ground.X, Ground.Y, Ground.Z, *Swindler.Name);
}

void UBSQuestSubsystem::ShowSwindleState(int32 Wanted, bool bAtOnce)
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	UBSNpcSubsystem* People = GetPeople();
	if (!People)
	{
		return;
	}
	const FVector2D Home = SwindlerHome();
	const FVector2D FlightEnd = Spec.Flight.Num() > 0 ? Spec.Flight.Last() : Home;
	const bool bHasWatch = !Spec.Watchman.IsNone() && Spec.WatchWay.Num() > 0;
	const FVector2D Post = bHasWatch ? Spec.WatchWay[0] : FVector2D::ZeroVector;
	const FVector2D Beside = bHasWatch ? Spec.WatchWay.Last() : FVector2D::ZeroVector;
	const int32 Was = SwindleShown;
	SwindleShown = Wanted;
	SwindleArriving = -1;
	if (bShellRound && Wanted != SwindleAtTable)
	{
		EndShellRound(true);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the swindler goes from %s to %s%s"), SwindleWord(Was), SwindleWord(Wanted), bAtOnce ? TEXT(" (at once)") : TEXT(""));

	// The watchman is at his post, but when he holds the swindler.
	if (bHasWatch && Wanted != SwindleHeld)
	{
		People->SendPerson(Spec.Watchman, { Post }, Spec.WatchSpeed, SwindleYawTo(Post, Spec.Table), true);
		People->FacePointFor(Spec.Watchman, FVector::ZeroVector, 0.f);
	}
	switch (Wanted)
	{
	case SwindleAtTable:
	case SwindleBribed:
		People->SetTalkable(Spec.Npc, Wanted == SwindleAtTable);
		People->SetBarks(Spec.Npc, Wanted == SwindleAtTable);   // paid off, he sulks over his cups (the judge's look)
		People->FacePointFor(Spec.Npc, FVector::ZeroVector, 0.f);
		if (bAtOnce || Was == SwindleAtTable || Was == SwindleBribed)
		{
			People->SendPerson(Spec.Npc, { Home }, Spec.ReturnSpeed, Spec.Yaw, true);
			People->SetPose(Spec.Npc, SwindleSitSeat);
		}
		else
		{
			// He walks back to his table the way he ran, and sits down to his cups again: only the part he has run, from
			// the stretch he is on now (stopped half way, he does not run on to its next corner first).
			TArray<FVector2D> Run = { Home };
			Run.Append(Spec.Flight);
			FVector Now3;
			const FVector2D NowAt = People->GetNpcLocation(Spec.Npc, Now3) ? FVector2D(Now3.X, Now3.Y) : Run.Last();
			int32 OnStretch = Run.Num() - 2;
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Point = 0; Point + 1 < Run.Num(); ++Point)
			{
				const FVector Closest = FMath::ClosestPointOnSegment(FVector(NowAt, 0.0), FVector(Run[Point], 0.0), FVector(Run[Point + 1], 0.0));
				const double Distance = FVector2D::Distance(NowAt, FVector2D(Closest.X, Closest.Y));
				if (Distance < Nearest)
				{
					Nearest = Distance;
					OnStretch = Point;
				}
			}
			TArray<FVector2D> Back;
			for (int32 Point = FMath::Max(OnStretch, 0); Point >= 0; --Point)
			{
				Back.Add(Run[Point]);
			}
			// His patter waits until he sits at his table again (the arrival in UpdateSwindle; the judge's read).
			People->SetBarks(Spec.Npc, false);
			People->SetHeldClip(Spec.Npc, NAME_None);
			SwindleArriving = People->SendPerson(Spec.Npc, Back, Spec.ReturnSpeed, Spec.Yaw, false) ? Wanted : -1;
		}
		break;
	case SwindleFled:
		People->SetTalkable(Spec.Npc, true);
		People->SetBarks(Spec.Npc, false);   // no "Ten silver a go!" while he runs or pants
		if (bAtOnce)
		{
			People->SendPerson(Spec.Npc, { FlightEnd }, Spec.FlightSpeed, Spec.FlightEndYaw, true);
			People->SetHeldClip(Spec.Npc, Spec.PantClip);
		}
		else
		{
			SwindleArriving = People->SendPerson(Spec.Npc, Spec.Flight, Spec.FlightSpeed, Spec.FlightEndYaw, false) ? SwindleFled : -1;
		}
		break;
	case SwindleHeld:
	{
		People->SetTalkable(Spec.Npc, true);
		People->SetBarks(Spec.Npc, false);
		const float SwindlerYaw = bHasWatch ? SwindleYawTo(FlightEnd, Beside) : Spec.FlightEndYaw;
		People->SetHeldClip(Spec.Npc, NAME_None);
		People->SendPerson(Spec.Npc, { FlightEnd }, Spec.FlightSpeed, SwindlerYaw, true);
		if (!bHasWatch)
		{
			break;
		}
		if (bAtOnce)
		{
			People->SendPerson(Spec.Watchman, { Beside }, Spec.WatchSpeed, SwindleYawTo(Beside, FlightEnd), true);
			People->FacePointFor(Spec.Watchman, FVector(FlightEnd, 0.0), 1.e7f);
			People->FacePointFor(Spec.Npc, FVector(Beside, 0.0), 1.e7f);
		}
		else
		{
			// The watchman walks over from his post; the swindler, caught, watches him come.
			TArray<FVector2D> Way = Spec.WatchWay;
			SwindleArriving = People->SendPerson(Spec.Watchman, Way, Spec.WatchSpeed, SwindleYawTo(Beside, FlightEnd), false) ? SwindleHeld : -1;
		}
		break;
	}
	default:
		break;
	}
	Changed();
}

void UBSQuestSubsystem::UpdateSwindle(float DeltaTime)
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	UBSNpcSubsystem* People = GetPeople();
	if (Spec.Npc.IsNone() || !People || !People->IsRunning())
	{
		return;
	}
	if (!ShellTable.IsValid())
	{
		// A table gone in a round (the level torn down under it) ends the round first: the hero's controls and the bars back.
		EndShellRound(true);
		SpawnShellGame();
		if (!ShellTable.IsValid())
		{
			return;
		}
	}
	// Where he is follows the quest: a change seen in play is walked or run; the first look (a level, a save) puts him there.
	const int32 Wanted = WantedSwindleState();
	if (Wanted != SwindleShown)
	{
		const bool bLive = SwindleShown >= 0 && !(SwindleShown == SwindleAtTable && Wanted == SwindleBribed) && !(Wanted == SwindleAtTable && SwindleShown == SwindleBribed);
		const bool bRuns = SwindleShown == SwindleAtTable && Wanted == SwindleFled;
		const bool bFromFlight = SwindleShown == SwindleFled && (Wanted == SwindleBribed || Wanted == SwindleHeld || Wanted == SwindleAtTable);
		ShowSwindleState(Wanted, !(bLive && (bRuns || bFromFlight)));
	}
	// A move under way ends: he pants where he gave out, sits down to his cups again, or the watchman has come.
	if (SwindleArriving >= 0)
	{
		const FName Mover = SwindleArriving == SwindleHeld ? Spec.Watchman : Spec.Npc;
		if (!People->IsPersonGoing(Mover))
		{
			const int32 Arrived = SwindleArriving;
			SwindleArriving = -1;
			const FVector2D FlightEnd = Spec.Flight.Num() > 0 ? Spec.Flight.Last() : SwindlerHome();
			if (Arrived == SwindleFled)
			{
				People->SetHeldClip(Spec.Npc, Spec.PantClip);
			}
			else if (Arrived == SwindleHeld && Spec.WatchWay.Num() > 0)
			{
				const FVector2D Beside = Spec.WatchWay.Last();
				People->FacePointFor(Spec.Watchman, FVector(FlightEnd, 0.0), 1.e7f);
				People->FacePointFor(Spec.Npc, FVector(Beside, 0.0), 1.e7f);
				SwindleNextTalk = 0.0;
			}
			else
			{
				People->SetPose(Spec.Npc, SwindleSitSeat);
				People->SetBarks(Spec.Npc, Arrived == SwindleAtTable);
			}
			Changed();
		}
	}
	// Held by the watch, the two talk while the hero is near: a line each in turn, and a gesture with it.
	const ACharacter* Hero = SwindleHero(GetWorld());
	if (SwindleShown == SwindleHeld && SwindleArriving < 0 && Hero && Now >= SwindleNextTalk)
	{
		FVector At;
		if (People->GetNpcLocation(Spec.Npc, At) && FVector::Dist2D(At, Hero->GetActorLocation()) <= Spec.TalkHeard && People->GetTalkNpcId() != Spec.Npc)
		{
			const bool bWatch = (SwindleTalkTurn++ % 2) == 0;
			const FName Speaker = bWatch ? Spec.Watchman : Spec.Npc;
			People->SayLine(Speaker, EBSNpcLineKind::React, SwindleWatchTalk);
			People->PlayClip(Speaker, bWatch ? FName(TEXT("Point")) : FName(TEXT("Shrug")));
		}
		SwindleNextTalk = Now + Spec.TalkEvery;
	}

	// A round of the shell game.
	ABSShellGame* Game = ShellTable.Get();
	if (!bShellRound || !Game)
	{
		return;
	}
	// The round's player is gone (he left the game), he has another body than the one the round began with (or that
	// one is gone), or its choosing layer no longer lies in his picture (the picture was closed under it): the round
	// ends there, as when he walks away. Nothing waits for a choice nobody can make (the judge's reads).
	const bool bPlayerGone = !ShellPlayer.IsValid();
	const bool bBodyGone = !bPlayerGone && (!ShellHero.IsValid() || ShellPlayer->GetPawn() != ShellHero.Get());
	const bool bLayerGone = !bShellOldRound && !(ShellPick && ShellPick->IsUp());
	if (bPlayerGone || bBodyGone || bLayerGone)
	{
		Note(FString::Printf(TEXT("the round ends: %s"), bPlayerGone ? TEXT("its player is gone") : bBodyGone ? TEXT("its player no longer has the hero it began with")
			: TEXT("its choosing layer no longer lies in his picture")));
		EndShellRound(true);
		return;
	}
	const APlayerController* Controller = GetShellPlayer();
	// The round's own mouse and keys (quests-002-fix-1); the old way's round has none and is as it was before that task.
	const bool bHands = !bShellOldRound;
	if (bHands)
	{
		ShellPick->Update(DeltaTime);
	}
	if (Game->IsWaitingForPick())
	{
		UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
		if (!bShellBannerShown)
		{
			bShellBannerShown = true;
			ShellPickSince = Now;
			if (Interface && bHands)
			{
				ShowChooseLine(Interface);
			}
			else if (Interface)
			{
				Interface->ShowBanner(BSLOC("The Shell Game"), BSLOC("Click a cup"));
			}
			Note(FString::Printf(TEXT("the cups stop after %d swaps: the hero is to pick one"), Game->GetSwaps()));
		}
		if (bHands)
		{
			// The line stands until he has chosen ("Empty!" takes its place then). While it is held another banner waits
			// for it (UBSUISubsystem::HoldBanner; the judge's third read: banners one after another must not hide it for
			// the whole choice). Should the line be gone all the same, it is put back once no banner shows.
			if (Interface && !Interface->HoldBanner(BSLOC("Choose a cup")) && Interface->GetBannerShowing().IsEmpty())
			{
				ShowChooseLine(Interface);
			}
		}
		else
		{
			float MouseX = 0.f;
			float MouseY = 0.f;
			Game->SetLit(Controller && Controller->GetMousePosition(MouseX, MouseY) ? Game->SlotAtScreen(Controller, MouseX, MouseY) : INDEX_NONE);
		}
		if (bShellOldRound && ShellPickSince >= 0.0 && Now - ShellPickSince > ShellPickPatience)
		{
			// The old way only: nobody keeps a cup in the air all day, so he picked one for the hero. With the choosing
			// (quests-002-fix-1) the line stands until the player has chosen or walked away with Escape: nobody chooses
			// for him.
			PickShell(FMath::RandRange(0, 2));
		}
	}
	else if (Game->GetPhase() == EBSShellPhase::Over && ShellOverAt < 0.0)
	{
		ShellOverAt = Now + ShellLeaveAfter;
		People->SayLine(Spec.Npc, EBSNpcLineKind::React, SwindleLost);
		if (!Spec.Onlookers.IsNone())
		{
			People->SayLine(Spec.Onlookers, EBSNpcLineKind::React, SwindleLost);   // the nearest of them has a word for it too
		}
	}
	if (ShellOverAt >= 0.0 && Now >= ShellOverAt)
	{
		EndShellRound(false);
		// He offers another round at once: the window again.
		FString Unused;
		if (People->GetTalkNpcId() == Spec.Npc && HandleSwindlerTalk(Spec.Npc, Unused) == false && Dialog.bChoice)
		{
			AnnounceDialog();
		}
	}
}

// ------------------------------------------------------------------------------------------------ online (online-a-001)
//
// The swindler and his table are each player's own (game rule: a quest's change to the world is each player's): his
// client shows where the swindler is by his own book, and the other players see him by theirs. The server makes the
// quest's choice (ServeChoose) and takes the stake of a round (ServeShell) in his own book and bag; where the swindler
// stands for him it reads from his book too (PersonPlaceFor). The round itself (the cups, the pick, the loss) is his
// client's: nobody wins at this table, so the stake is all the server needs.

bool UBSQuestSubsystem::OpenSwindleOnline(FName NpcId, FString& OutText, bool& bOutResult)
{
	if (!IsKindOpen(TEXT("swindle")) || !EnsureData())
	{
		return false;
	}
	if (HandleSwindlerTalk(NpcId, OutText))
	{
		bOutResult = !OutText.IsEmpty();
		return true;
	}
	if (Dialog.bChoice && Dialog.ChoiceFor == SwindleTable && Dialog.NpcId == NpcId)
	{
		bOutResult = false;   // (his table's window is open, and his greeting is his patter, as in single player)
		return true;
	}
	if (OpenObjectiveChoice(NpcId, OutText))
	{
		bOutResult = !OutText.IsEmpty();
		return true;
	}
	return false;
}

bool UBSQuestSubsystem::ChooseOnline(int32 Index)
{
	UBSNpcSubsystem* People = GetPeople();
	if (Dialog.ChoiceFor == SwindleTable)
	{
		if (Index != 0)
		{
			EndDialog();
			if (People)
			{
				People->EndTalk(true);
			}
			return true;
		}
		// What his own client can look at before the stake goes down: the table, no round under way and none asked, a
		// picture to choose in. The stake, his place at the table and the swindler's being there are the server's.
		UWorld* World = GetWorld();
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (!ShellTable.IsValid() || bShellRound || ShellAskNo != 0 || !Controller || (!ABSShellGame::IsOldWay() && !UBSShellPick::CanOpenFor(Controller)))
		{
			Note(TEXT("a round asked with no table, a round under way or asked, or no picture to choose in: nothing asked"));
			EndDialog();
			return false;
		}
		FBSNetArgs Args;
		Args.AddName(TEXT("play"));
		ShellAskNo = AskKind(TEXT("quest.shell"), Args);
		EndDialog();
		return ShellAskNo != 0;
	}
	ChooseAskNpc = Dialog.NpcId;
	ChooseAskQuest = Dialog.QuestId;
	ChooseAskObjective = Dialog.ChoiceFor;
	ChooseAskOption = Dialog.ChoiceIds[Index];
	FBSNetArgs Args;
	Args.AddName(ChooseAskQuest).AddName(ChooseAskObjective).AddName(ChooseAskOption);
	ChooseAskNo = AskKind(TEXT("quest.choose"), Args);
	Note(FString::Printf(TEXT("%s %s: the answer %s is asked of the server"), *ChooseAskQuest.ToString(), *ChooseAskObjective.ToString(), *ChooseAskOption.ToString()));
	EndDialog();
	return ChooseAskNo != 0;
}

void UBSQuestSubsystem::HearSwindleOnline(const FBSQuestWord& Word)
{
	UBSNpcSubsystem* People = GetPeople();
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	const bool bOwnLine = Word.Thing == TEXT("TooFar") || Word.Thing == TEXT("Dead");   // (those two have their own red line)
	if (Word.Quest == TEXT("choose"))
	{
		if (Word.Ask == 0 || Word.Ask != ChooseAskNo)
		{
			return;
		}
		ChooseAskNo = 0;
		if (Word.Count <= 0)
		{
			if (!bOwnLine)
			{
				ShowError(BSLOC("That answer cannot be given now."));
			}
			return;
		}
		// His words for the answer, and the talk ends with them (as in single player).
		const FBSQuestSpec* Quest = Data.Find(ChooseAskQuest);
		const FBSQuestObjectiveSpec* Objective = Quest ? Data.FindObjective(*Quest, ChooseAskObjective) : nullptr;
		const FName Asked = ChooseAskOption;
		const FBSQuestOptionSpec* Option = Objective ? Objective->Options.FindByPredicate([Asked](const FBSQuestOptionSpec& Each) { return Each.Id == Asked; }) : nullptr;
		if (People && Option && !Option->Say.IsEmpty())
		{
			People->SayInParts(ChooseAskNpc, FBSText::Tr(Option->Say));
		}
		if (People && People->GetTalkNpcId() == ChooseAskNpc)
		{
			People->EndTalk(false);
		}
	}
	else if (Word.Quest == TEXT("shell"))
	{
		if (Word.Ask == 0 || Word.Ask != ShellAskNo)
		{
			return;
		}
		ShellAskNo = 0;
		if (Word.Count > 0)
		{
			ShellPaidRound = Word.Count;   // (the server's name for the round: its end says it)
			// (A round that cannot be shown here after all: the server keeps the stake's round for him, and his next ask at
			// the table is that round again, with no second stake.)
			if (!StartShellRound(true))
			{
				Note(TEXT("the round the server took the stake for cannot be shown here now: it is his again at his next ask"));
				ShowError(BSLOC("He has no round for you now."));
			}
		}
		else if (Word.Thing == TEXT("NoSilver"))
		{
			ShowError(BSFMT("You need {Stake} silver to play", { TEXT("Stake"), Spec.Stake }));
			if (People)
			{
				People->SayLine(Spec.Npc, EBSNpcLineKind::React, SwindleBroke);
			}
		}
		else if (!bOwnLine)
		{
			ShowError(BSLOC("He has no round for you now."));
		}
	}
}

bool UBSQuestSubsystem::PersonPlaceFor(FName NpcId, FVector& OutAt) const
{
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	const UBSNpcSubsystem* People = GetPeople();
	if (!People)
	{
		return false;
	}
	if (!Spec.Npc.IsNone() && NpcId == Spec.Npc)
	{
		// Where his book has the swindler: at his table, or where he gave out on his flight (and the watch holds him there).
		// Fled a moment ago, he is still on his way there, as his client shows him run: along the flight, at its speed, from
		// the time the server saw the accusation (WatchSwindler; the judge's first read of online-a-001, 9 Dec).
		const int32 State = WantedSwindleState();
		FVector2D Place = (State == SwindleFled || State == SwindleHeld) && Spec.Flight.Num() > 0 ? Spec.Flight.Last() : SwindlerHome();
		if (State == SwindleFled && Served && Spec.Flight.Num() > 0 && Spec.FlightSpeed > 0.f)
		{
			// (Accused since the watch last looked, this very tick: he is only setting off.)
			const double FledAt = Served->Kinds.SwindleSeen == SwindleFled ? Served->Kinds.SwindleFledAt : Now;
			double Left = FMath::Max(0.0, Now - FledAt) * Spec.FlightSpeed;
			FVector2D From = SwindlerHome();
			for (const FVector2D& To : Spec.Flight)
			{
				const double Leg = FVector2D::Distance(From, To);
				if (Left < Leg)
				{
					Place = From + (To - From) * (Leg > 0.0 ? Left / Leg : 1.0);
					break;
				}
				Left -= Leg;
				From = To;
			}
		}
		OutAt = FVector(Place.X, Place.Y, 0.0);
		FVector Ground;
		if (People->FindGroundAt(Place, Ground))
		{
			OutAt = Ground;
		}
		return true;
	}
	return People->GetNpcLocation(NpcId, OutAt);
}

bool UBSQuestSubsystem::ServeChoose(UBSQuestServed& For, FName QuestId, FName ObjectiveId, FName OptionId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const ACharacter* Hero = IBSHeroPawn::CharacterOf(For.Hero.Get());
	UBSQuestSession* Book = GetSession();
	if (!Hero || !Book || !For.Unit.IsValid() || !EnsureData() || !IsKindOpen(TEXT("swindle")))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// What the server has seen of his swindler, brought up to now before his place is judged (a plea in the same tick as
	// the accusation, or before the first watch of a hero who comes with him already gone: the judge's third read).
	WatchSwindler(For);
	if (For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	// The choice is an open objective of a quest in his book, and the answer one of its own.
	const FBSQuestSpec* Quest = Data.Find(QuestId);
	FBSQuestProgress* Progress = Quest && Book->AcceptOrder.Contains(QuestId) ? Book->Progress.Find(QuestId) : nullptr;
	const FBSQuestObjectiveSpec* Objective = Quest ? Data.FindObjective(*Quest, ObjectiveId) : nullptr;
	TArray<const FBSQuestObjectiveSpec*> Open;
	if (Progress)
	{
		GetOpenObjectives(*Quest, *Progress, Open);
	}
	if (!Objective || Objective->Type != SwindleChoose || !Open.Contains(Objective) || !WorksOnline(*Quest))
	{
		OutWhy = TEXT("NotWanted");
		return false;
	}
	const FBSQuestOptionSpec* Option = Objective->Options.FindByPredicate([OptionId](const FBSQuestOptionSpec& Each) { return Each.Id == OptionId; });
	if (!Option)
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// He stands by the one who asks it, where that one is for him (the swindler where his own quest put him).
	FVector At;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const double Reach = UBSNpcSettings::Get()->TalkRange * 1.5 + 200.0;
	if (Objective->TargetKind == SwindleKindNpc && !(PersonPlaceFor(Objective->TargetId, At) && FVector::Dist2D(At, Feet) <= Reach && FMath::Abs(At.Z - Feet.Z) <= 500.0))
	{
		OutWhy = TEXT("TooFar");
		return false;
	}
	// The answer, its silver and the tally that it was paid go with the step counted, or none of them does (the judge's
	// first read of online-a-001, 9 Dec).
	const FName WasChosen = Progress->Chosen;
	Progress->Chosen = Option->Id;
	Note(FString::Printf(TEXT("%s %s: the hero chooses \"%s\" (%s), by his request"), *QuestId.ToString(), *ObjectiveId.ToString(), *Option->Label, *Option->Id.ToString()));
	// An answer's silver is paid once a game, as in single player (the tally "paid.<quest>.<answer>").
	int32 Silver = Option->Silver;
	const FName PaidTally(*FString::Printf(TEXT("paid.%s.%s"), *QuestId.ToString(), *Option->Id.ToString()));
	const int32* PaidBefore = Book->Tallies.Find(PaidTally);
	const TOptional<int32> WasPaid = PaidBefore ? TOptional<int32>(*PaidBefore) : TOptional<int32>();
	if (Silver > 0)
	{
		int32& Paid = Book->Tallies.FindOrAdd(PaidTally);
		Silver = Paid > 0 ? 0 : Silver;
		Paid = 1;
	}
	// (The silver once the step counts: nothing to take back if it does not; the judge's second read, 9 Dec.)
	if (Advance(QuestId, ObjectiveId, Objective->Count))
	{
		GiveSilver(Silver);
		return true;
	}
	// Not counted after all: the answer and the tally are as they were.
	if (FBSQuestProgress* Again = Book->Progress.Find(QuestId))
	{
		Again->Chosen = WasChosen;
	}
	if (WasPaid.IsSet())
	{
		Book->Tallies.Add(PaidTally, WasPaid.GetValue());
	}
	else
	{
		Book->Tallies.Remove(PaidTally);
	}
	Note(FString::Printf(TEXT("%s %s: the answer %s was not counted: nothing of it stays"), *QuestId.ToString(), *ObjectiveId.ToString(), *Option->Id.ToString()));
	OutWhy = TEXT("NotWanted");
	return false;
}

bool UBSQuestSubsystem::ServeShell(UBSQuestServed& For, FName Verb, int32 Ask, int32 Round, int32& OutRound, FString& OutWhy)
{
	OutRound = 0;
	// A round he paid for and his client has not ended is his for at most so long (a client that never says it ended).
	constexpr double RoundHeldMost = 120.0;
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	const FBSShellGameSpec& Spec = Settings->ShellGame;
	ACharacter* Hero = IBSHeroPawn::CharacterOf(For.Hero.Get());
	UBSInventoryComponent* Bag = GetBag();
	UBSQuestSession* Book = GetSession();
	const UBSNpcSubsystem* People = GetPeople();
	if (!Hero || !Bag || !Book || !People || !For.Unit.IsValid() || Spec.Npc.IsNone() || (Verb != TEXT("play") && Verb != TEXT("end")) || !EnsureData() || !IsKindOpen(TEXT("swindle")))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// His client's round is over (a cup chosen, or he walked away): the next round takes a stake again. Only the round
	// it names, while it is held: a late end of an older round never ends a newer one (the judge's second read, 9 Dec).
	if (Verb == TEXT("end"))
	{
		if (For.Kinds.ShellStake > 0 && Now - For.Kinds.ShellAt >= RoundHeldMost)
		{
			For.Kinds.ShellStake = 0;   // held too long: let go
		}
		if (For.Kinds.ShellStake <= 0 || Round <= 0 || Round != For.Kinds.ShellRound)
		{
			OutWhy = TEXT("NoRound");
			return false;
		}
		For.Kinds.ShellStake = 0;
		OutRound = Round;
		Note(FString::Printf(TEXT("online: %s's round at the shell game is over"), *GetNameSafe(Hero)));
		FBSNetRequests::CountFor(TEXT("quest.shell_ended"), Hero);
		return true;
	}
	if (For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	// He sits at his table for this hero (not on the run, paid off, or held by the watch), and the hero stands at it.
	if (WantedSwindleState() != SwindleAtTable)
	{
		OutWhy = TEXT("NotThere");
		return false;
	}
	FVector At;
	if (!PersonPlaceFor(Spec.Npc, At) || FVector::Dist2D(At, Hero->GetActorLocation()) > ShellReach || FMath::Abs(At.Z - Hero->GetActorLocation().Z) > 400.0)
	{
		OutWhy = TEXT("TooFar");
		return false;
	}
	// His place at the table's front, where his client shows the round from (ABSShellGame::GetPlayerSpot): found before
	// anything is taken (the judge's first read of online-a-001, 9 Dec: no stake for a round that cannot be set).
	UBSHeroMovementComponent* Mover = Hero->FindComponentByClass<UBSHeroMovementComponent>();
	const FVector2D Front = Spec.Table + SwindleDir(Spec.Yaw) * 95.0;
	FVector Ground;
	if (!People->FindGroundAt(Front, Ground) || (FBSNet::IsServerCopyOfRemote(Hero) && !Mover))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	auto SetAtTable = [&]()
	{
		if (Mover && FBSNet::IsServerCopyOfRemote(Hero))
		{
			Mover->ServerPlace(Ground + FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight() + 2.0), FRotator::NormalizeAxis(Spec.Yaw + 180.f));
		}
	};
	// One round at a time: a round he paid for and his client has not ended yet (it could not show it, or the answer was
	// slow) is his again, with no second stake. A client that never says it ended loses its hold after a while.
	if (For.Kinds.ShellStake > 0 && Now - For.Kinds.ShellAt < RoundHeldMost)
	{
		OutRound = For.Kinds.ShellRound;
		Note(FString::Printf(TEXT("online: %s is at the shell game's round he paid for %.0f s ago: no second stake"), *GetNameSafe(Hero), Now - For.Kinds.ShellAt));
		SetAtTable();
		FBSNetRequests::CountFor(TEXT("quest.shell_resumed"), Hero);
		return true;
	}
	if (Bag->GetMoney() < Spec.Stake || !Bag->AddMoney(-Spec.Stake))
	{
		OutWhy = TEXT("NoSilver");
		return false;
	}
	int32& Lost = Book->Tallies.FindOrAdd(Spec.Tally);
	Lost = static_cast<int32>(FMath::Min<int64>(static_cast<int64>(Lost) + Spec.Stake, UBSQuestSession::TallyMost));
	For.Kinds.ShellStake = Spec.Stake;
	For.Kinds.ShellAt = Now;
	For.Kinds.ShellRound += 1;   // the server's own number for each paid round: an end of an older one never ends it
	OutRound = For.Kinds.ShellRound;
	Note(FString::Printf(TEXT("online: %s puts down %d silver at the shell game (the purse holds %d; lost at this table so far: %d)"), *GetNameSafe(Hero), Spec.Stake, Bag->GetMoney(), Lost));
	// He stands at the table's front.
	SetAtTable();
	FBSNetRequests::CountFor(TEXT("quest.shell_paid"), Hero);
	return true;
}

void UBSQuestSubsystem::WatchSwindler(UBSQuestServed& For)
{
	// His swindler begins to run when the server sees his accusation counted. A book that comes with him already fled
	// (a hero who joins later) has him where he gave out at once, as his client shows him.
	const int32 State = WantedSwindleState();
	if (State == SwindleFled && For.Kinds.SwindleSeen != SwindleFled)
	{
		For.Kinds.SwindleFledAt = For.Kinds.SwindleSeen < 0 ? -1.e9 : Now;
	}
	For.Kinds.SwindleSeen = State;
}
