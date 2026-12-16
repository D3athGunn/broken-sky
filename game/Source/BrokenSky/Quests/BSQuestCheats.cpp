#include "BSQuestCheats.h"
#include "BSHeroCharacter.h"
#include "BSNpcSubsystem.h"
#include "BSNpcCharacter.h"
#include "Misc/App.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "BSQuestSubsystem.h"
#include "BSNet.h"
#include "BSMountComponent.h"
#include "BSQuestObject.h"
#include "BSBeaconEye.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
#include "EngineUtils.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCombatSettings.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSQuestSettings.h"
#include "BSShellGame.h"
#include "BSStableSubsystem.h"
#include "BSUISubsystem.h"
#include "BSChatSubsystem.h"
#include "BSAIPlayerSubsystem.h"
#include "BSPlayerKeys.h"
#include "BSActionAnimator.h"
#include "BSNetSeatComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BrokenSky.h"

void UBSQuestCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSQuestCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSQuestCheats>(Manager));
		}
	}));
}

UBSQuestSubsystem* UBSQuestCheats::GetQuests() const
{
	return UBSQuestSubsystem::Get(this);
}

FName UBSQuestCheats::QuestId(const FString& Word) const
{
	const FString Lower = Word.TrimStartAndEnd().ToLower();
	return FName(*(Lower.StartsWith(TEXT("q_")) ? Lower : FString(TEXT("q_")) + Lower));
}

void UBSQuestCheats::BSQuestStatus(int32 Everything)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->LogStatus(Everything != 0);
	}
}

void UBSQuestCheats::BSQuestLogDump()
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLogDump: %d quests in the log"), Entries.Num());
	for (const FBSQuestLogEntry& Entry : Entries)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLogDump %s | %s (level %d, %s) | from %s, hand in to %s | %s"), *Entry.Id.ToString(), *Entry.Title, Entry.Level, *Entry.Region.ToString(),
			*Entry.GiverName, *Entry.TurnInName, *Entry.Text);
		for (const FBSQuestObjectiveView& Objective : Entry.Objectives)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLogDump     %s %s%s%s | at %s%s"), *Objective.Id.ToString(), *Objective.Text, Objective.bDone ? TEXT(" [done]") : TEXT(""),
				Objective.bCurrent ? TEXT(" [open]") : TEXT(""), Objective.WhereName.IsEmpty() ? *Objective.Where.ToString() : *Objective.WhereName,
				Objective.bHasWhereLocation ? *FString::Printf(TEXT(" (x=%.0f y=%.0f here)"), Objective.WhereLocation.X, Objective.WhereLocation.Y) : TEXT(""));
		}
		FString Rewards = FString::Printf(TEXT("%d experience, %d silver"), Entry.Rewards.Experience, Entry.Rewards.Silver);
		for (const FBSQuestItemStack& Item : Entry.Rewards.Items)
		{
			Rewards += FString::Printf(TEXT(", %s x%d"), *Item.Name, Item.Count);
		}
		for (int32 Index = 0; Index < Entry.Rewards.ChooseOne.Num(); ++Index)
		{
			Rewards += FString::Printf(TEXT("%s%s%s"), Index == 0 ? TEXT("; one of: ") : TEXT(", "), *Entry.Rewards.ChooseOne[Index].Name, Index == Entry.Rewards.SuggestedChoice ? TEXT(" (suggested)") : TEXT(""));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLogDump     rewards: %s"), *Rewards);
	}
}

void UBSQuestCheats::BSQuestYes()
{
	UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestDialog Dialog;
	if (!Quests || !Quests->GetDialog(Dialog))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestYes: no window is open: nothing happens"));
		return;
	}
	const bool bOk = Dialog.Kind == EBSQuestDialogKind::Offer ? Quests->AcceptOffer() : (Dialog.Kind == EBSQuestDialogKind::TurnIn ? Quests->CompleteTurnIn(-1)
		: (Dialog.bMountChoice ? Quests->OpenMountChoiceFromDialog() : false));
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestYes: %s %s: %s"), Dialog.Kind == EBSQuestDialogKind::Offer ? TEXT("accept") : (Dialog.Kind == EBSQuestDialogKind::TurnIn ? TEXT("hand in")
		: (Dialog.bMountChoice ? TEXT("choose a mount, offered in the reminder of") : TEXT("a reminder of"))),
		*Dialog.QuestId.ToString(), bOk ? TEXT("done") : TEXT("nothing to do, or refused"));
}

void UBSQuestCheats::BSQuestNo()
{
	UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestDialog Dialog;
	if (!Quests || !Quests->GetDialog(Dialog))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestNo: no window is open: nothing happens"));
		return;
	}
	if (Dialog.Kind == EBSQuestDialogKind::Offer)
	{
		Quests->DeclineOffer();
	}
	else
	{
		Quests->CloseDialog();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestNo: %s of %s"), Dialog.Kind == EBSQuestDialogKind::Offer ? TEXT("declined the offer") : TEXT("closed the window"), *Dialog.QuestId.ToString());
}

void UBSQuestCheats::BSQuestAccept()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->AcceptOffer();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestAccept: %s"), bOk ? TEXT("accepted") : TEXT("no offer is open, or refused"));
	}
}

void UBSQuestCheats::BSQuestHandOver(FName Item)
{
	UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestDialog Dialog;
	if (!Quests || !Quests->GetDialog(Dialog))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSQuestHandOver: no window is open"));
		return;
	}
	FString Listed;
	for (const FBSQuestItemStack& Stack : Dialog.GiveOptions)
	{
		Listed += FString::Printf(TEXT(" %s x%d"), *Stack.ItemId.ToString(), Stack.Count);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestHandOver: the window of %s asks for a thing: %s; it lists:%s"), *Dialog.NpcId.ToString(),
		Dialog.bGives ? TEXT("yes") : TEXT("no"), Listed.IsEmpty() ? TEXT(" nothing") : *Listed);
	const bool bOk = Quests->GiveFromDialog(Item);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestHandOver %s: %s"), *Item.ToString(), bOk ? TEXT("given") : TEXT("not given"));
}

void UBSQuestCheats::BSQuestDecline()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->DeclineOffer();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestDecline: %s"), bOk ? TEXT("declined") : TEXT("no offer is open"));
	}
}

void UBSQuestCheats::BSQuestComplete(int32 Choice)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->CompleteTurnIn(Choice - 1);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestComplete %d: %s"), Choice, bOk ? TEXT("handed in") : TEXT("no turn-in is open, or the choice is out of range"));
	}
}

void UBSQuestCheats::BSQuestAbandon(const FString& Quest)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->AbandonQuest(QuestId(Quest));
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestAbandon %s: %s"), *QuestId(Quest).ToString(), bOk ? TEXT("given up") : TEXT("not in the log"));
	}
}

void UBSQuestCheats::BSQuestAbandonOld(const FString& Quest)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const FName Id = Quest.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? NAME_None : QuestId(Quest);
		const bool bOk = Quests->AbandonQuestAsOldBuild(Id);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestAbandonOld %s: %s"), Id.IsNone() ? TEXT("none") : *Id.ToString(),
			bOk ? TEXT("given up as an old build did; which quest used each point is forgotten") : TEXT("not in the log"));
	}
}

void UBSQuestCheats::BSQuestCount(const FString& Quest, FName Objective, int32 Amount)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->CheatCount(QuestId(Quest), Objective, Amount);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestCount %s %s %d: %s"), *QuestId(Quest).ToString(), *Objective.ToString(), Amount,
			bOk ? TEXT("counted by the test command") : TEXT("not counted (not active, no such objective, or met already)"));
	}
}

void UBSQuestCheats::BSQuestFinish(const FString& Quest)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->CheatFinish(QuestId(Quest));
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFinish %s: %s"), *QuestId(Quest).ToString(), bOk ? TEXT("every objective met by the test command") : TEXT("not in the log, or nothing left to count"));
	}
}

void UBSQuestCheats::BSQuestStart(const FString& Quest)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->CheatStart(QuestId(Quest));
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestStart %s: %s"), *QuestId(Quest).ToString(), bOk ? TEXT("in the log by the test command") : TEXT("no such quest, or it is in the log or done already"));
	}
}

void UBSQuestCheats::BSQuestShow(const FString& Quest, const FString& Which)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Number = Which == TEXT("offer") ? 1 : Which == TEXT("reminder") ? 2 : Which == TEXT("handin") ? 3 : 0;
		const bool bOk = Quests->CheatShowDialog(QuestId(Quest), Number);
		if (bOk)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestShow %s %s: %s"), *QuestId(Quest).ToString(), *Which, Number > 0 ? TEXT("its window is open by the test command") : TEXT("the window is closed"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestShow %s: NO SUCH QUEST"), *QuestId(Quest).ToString());
		}
	}
}

void UBSQuestCheats::BSQuestExpectGlow(FName Object, int32 Least, int32 Most)
{
	int32 Bodies = 0;
	int32 Glowing = 0;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ABSQuestObject> It(World); It; ++It)
		{
			if (It->GetObjectId() == Object)
			{
				++Bodies;
				Glowing += It->IsNeedGlowing() ? 1 : 0;
			}
		}
	}
	if (Glowing >= Least && Glowing <= Most)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectGlow %s %d %d: yes (%d of its %d bodies in the level glow)"), *Object.ToString(), Least, Most, Glowing, Bodies);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGlow %s %d %d: NO, %d of its %d bodies in the level glow"), *Object.ToString(), Least, Most, Glowing, Bodies);
	}
}

void UBSQuestCheats::BSQuestExpectBodies(FName Object, int32 Least, int32 Most)
{
	int32 Bodies = 0;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ABSQuestObject> It(World); It; ++It)
		{
			Bodies += It->GetObjectId() == Object ? 1 : 0;
		}
	}
	if (Bodies >= Least && Bodies <= Most)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectBodies %s %d %d: yes (%d bodies in the level)"), *Object.ToString(), Least, Most, Bodies);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectBodies %s %d %d: NO, %d bodies in the level"), *Object.ToString(), Least, Most, Bodies);
	}
}

void UBSQuestCheats::BSQuestReset()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->CheatReset();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestReset: every quest, item, coin and title forgotten"));
	}
}

void UBSQuestCheats::BSQuestHoldCredits(int32 On)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->CheatHoldCredits(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestHoldCredits: deeds done already are %s"), On != 0 ? TEXT("not counted (as before task items-001), to write an old save") : TEXT("counted again"));
	}
}

void UBSQuestCheats::BSQuestExpect(const FString& Quest, const FString& State)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	static const TCHAR* Words[] = { TEXT("unavailable"), TEXT("available"), TEXT("active"), TEXT("ready"), TEXT("done") };
	const int32 Is = static_cast<int32>(Quests->GetQuestState(QuestId(Quest)));
	if (State.Equals(Words[Is], ESearchCase::IgnoreCase))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpect %s %s: yes"), *QuestId(Quest).ToString(), *State);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpect %s %s: NO, it is %s"), *QuestId(Quest).ToString(), *State, Words[Is]);
	}
}

void UBSQuestCheats::BSQuestExpectUsed(FName Object, int32 Point, int32 Used)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const bool bUsed = Quests && Quests->IsPointUsed(Object, Point);
	if (Quests && bUsed == (Used != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectUsed %s %d %d: yes"), *Object.ToString(), Point, Used);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectUsed %s %d %d: NO, it is %s"), *Object.ToString(), Point, Used, bUsed ? TEXT("used") : TEXT("not used"));
	}
}

void UBSQuestCheats::BSQuestExpectHeroStill()
{
	const APlayerController* Player = GetPlayerController();
	const ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetPawn()) : nullptr;
	const UAnimInstance* Anim = Hero && Hero->GetMesh() ? Hero->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectHeroStill: the player has no hero body"));
		return;
	}
	const UAnimMontage* Playing = Anim->GetCurrentActiveMontage();
	if (!Playing)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectHeroStill: yes, the hero plays no clip"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectHeroStill: NO, the hero plays %s"), *Playing->GetName());
	}
}

void UBSQuestCheats::BSQuestAnswer(int32 Answer)
{
	UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestDialog Dialog;
	if (!Quests || !Quests->GetDialog(Dialog) || !Dialog.bChoice)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestAnswer %d: no window asks a choice"), Answer);
		return;
	}
	const FString Label = Dialog.ChoiceLabels.IsValidIndex(Answer - 1) ? Dialog.ChoiceLabels[Answer - 1] : FString(TEXT("?"));
	const bool bDone = Quests->ChooseFromDialog(Answer - 1);
	if (bDone)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestAnswer %d (\"%s\", for %s): %s"), Answer, *Label, *Dialog.ChoiceFor.ToString(), bDone ? TEXT("chosen") : TEXT("NOT chosen"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestAnswer %d (\"%s\", for %s): %s"), Answer, *Label, *Dialog.ChoiceFor.ToString(), bDone ? TEXT("chosen") : TEXT("NOT chosen"));
	}
}

void UBSQuestCheats::BSShellPlay()
{
	UBSQuestSubsystem* Quests = GetQuests();
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(GetWorld());
	const UBSQuestSettings* Settings = GetDefault<UBSQuestSettings>();
	if (!Quests || !People)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellPlay: no quests"));
		return;
	}
	FBSQuestDialog Dialog;
	if (!Quests->GetDialog(Dialog) || Dialog.ChoiceFor != FName(TEXT("shell_game")))
	{
		ABSNpcCharacter* Swindler = People->FindNpc(Settings->ShellGame.Npc);
		if (!Swindler || !People->TalkTo(Swindler))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSShellPlay: %s cannot be talked to here"), *Settings->ShellGame.Npc.ToString());
			return;
		}
	}
	if (!Quests->GetDialog(Dialog) || Dialog.ChoiceFor != FName(TEXT("shell_game")))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellPlay: %s offers no round"), *Settings->ShellGame.Npc.ToString());
		return;
	}
	const bool bPlays = Quests->ChooseFromDialog(0);
	if (bPlays)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellPlay: %s"), bPlays ? TEXT("a round begins") : TEXT("NO round"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellPlay: %s"), bPlays ? TEXT("a round begins") : TEXT("NO round"));
	}
}

void UBSQuestCheats::BSShellPick(int32 Slot)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const bool bPicked = Quests && Quests->PickShell(Slot - 1);
	if (bPicked)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellPick %d: %s"), Slot, bPicked ? TEXT("picked") : TEXT("NOT picked: no round waits for it"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellPick %d: %s"), Slot, bPicked ? TEXT("picked") : TEXT("NOT picked: no round waits for it"));
	}
}

void UBSQuestCheats::BSShellStatus()
{
	UBSQuestSubsystem* Quests = GetQuests();
	const ABSShellGame* Game = Quests ? Quests->GetShellGame() : nullptr;
	const UBSQuestSettings* Settings = GetDefault<UBSQuestSettings>();
	if (!Game)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellStatus: no table in this level"));
		return;
	}
	static const TCHAR* Phases[] = { TEXT("idle"), TEXT("placing"), TEXT("shuffling"), TEXT("picking"), TEXT("revealing"), TEXT("over") };
	UE_LOG(LogBrokenSky, Display, TEXT("BSShellStatus: %s, %d swaps; picked cup %d, the ball was under cup %d and is shown under cup %d; %d rounds played, the swindler %s; %d silver lost at the table"),
		Phases[static_cast<int32>(Game->GetPhase())], Game->GetSwaps(), Game->GetPickedSlot() + 1, Game->GetBallSlotAtPick() + 1, Game->GetShownSlot() + 1, Quests->GetShellRounds(),
		*Quests->GetSwindleState(), Quests->GetTally(Settings->ShellGame.Tally));
}

void UBSQuestCheats::BSShellExpect(int32 Rounds, int32 Lost)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const UBSQuestSettings* Settings = GetDefault<UBSQuestSettings>();
	const int32 Played = Quests ? Quests->GetShellRounds() : -1;
	const int32 Tally = Quests ? Quests->GetTally(Settings->ShellGame.Tally) : -1;
	const bool bYes = Played == Rounds && Tally == Lost;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellExpect %d rounds, %d silver lost: %s (%d rounds, %d lost)"), Rounds, Lost, bYes ? TEXT("yes") : TEXT("NO"), Played, Tally);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpect %d rounds, %d silver lost: %s (%d rounds, %d lost)"), Rounds, Lost, bYes ? TEXT("yes") : TEXT("NO"), Played, Tally);
	}
}

void UBSQuestCheats::BSSwindleExpect(const FString& State)
{
	// His state, and his body where that state puts it, in its pose (not checked while he is on his way).
	const UBSQuestSubsystem* Quests = GetQuests();
	const FString Now = Quests ? Quests->GetSwindleState() : FString(TEXT("no quests"));
	bool bPlaced = false;
	const FString Place = Quests ? Quests->CheckSwindlePlace(bPlaced) : FString();
	const bool bYes = Now.Equals(State, ESearchCase::IgnoreCase) && bPlaced;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwindleExpect %s: yes (%s; %s)"), *State, *Now, *Place);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwindleExpect %s: NO (%s; %s)"), *State, *Now, *Place);
	}
}

void UBSQuestCheats::BSShellClick(int32 Slot)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	const APlayerController* Controller = GetPlayerController();
	FVector2D OnScreen;
	if (!Game || !Controller || Slot < 1 || Slot > 3 || !Controller->ProjectWorldLocationToScreen(Game->GetCupMiddle(Slot - 1), OnScreen))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellClick %d: no table, no cup %d or not on the screen"), Slot, Slot);
		return;
	}
	const int32 Found = Game->SlotAtScreen(Controller, OnScreen.X, OnScreen.Y);
	const bool bWaited = Game->IsWaitingForPick();
	Quests->PickShellAtScreen(OnScreen.X, OnScreen.Y);
	// The click counts only if it is the pick: the cups waited for it, and now the cup clicked is the one lifted, in the
	// reveal (the judge's read: a click while they shuffle must not pass).
	const bool bYes = Found == Slot - 1 && bWaited && Game->GetPhase() == EBSShellPhase::Revealing && Game->GetPickedSlot() == Slot - 1;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellClick %d: clicked at %.0f, %.0f on the screen: the table finds cup %d, and it is lifted"), Slot, OnScreen.X, OnScreen.Y, Found + 1);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellClick %d: clicked at %.0f, %.0f on the screen: the table finds %d (it waited for a pick: %d; lifted: %d)"), Slot, OnScreen.X,
			OnScreen.Y, Found + 1, bWaited ? 1 : 0, Game->GetPickedSlot() + 1);
	}
}

void UBSQuestCheats::BSShellExpectIdle()
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const FString Left = Quests ? Quests->CheckShellRoundLeftNothing() : FString(TEXT("no quests"));
	if (Left.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShellExpectIdle: yes, no round, the hero's camera, moves, body and bars are back"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectIdle: NO: %s"), *Left);
	}
}

void UBSQuestCheats::BSShellWait(float Most)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Quests || !Keys)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellWait: no quests or no script here"));
		return;
	}
	const TWeakObjectPtr<const UBSQuestSubsystem> WeakQuests(Quests);
	auto There = [WeakQuests]()
	{
		return !WeakQuests.IsValid() || !WeakQuests->GetSwindleState().Equals(TEXT("none"));
	};
	Keys->HoldTestUntil(There, 0.01f, FMath::Max(Most, 1.f), TEXT("the swindler and his table in the level"),
		[Most]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSShellWait: the swindler is not in the level within %.0f s (the script went on): FAIL"), Most);
		});
	UE_LOG(LogBrokenSky, Display, TEXT("BSShellWait: the swindler now: %s"), *Quests->GetSwindleState());
}

void UBSQuestCheats::BSQuestExpectCount(const FString& Quest, FName Objective, int32 Count)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestLogEntry Entry;
	if (!Quests || !Quests->GetQuest(QuestId(Quest), Entry))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectCount %s: no such quest"), *QuestId(Quest).ToString());
		return;
	}
	for (const FBSQuestObjectiveView& View : Entry.Objectives)
	{
		if (View.Id == Objective)
		{
			if (View.Count == Count)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectCount %s %s %d: yes"), *Entry.Id.ToString(), *Objective.ToString(), Count);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectCount %s %s %d: NO, it is %d of %d"), *Entry.Id.ToString(), *Objective.ToString(), Count, View.Count, View.Needed);
			}
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectCount %s: no objective %s"), *Entry.Id.ToString(), *Objective.ToString());
}

void UBSQuestCheats::BSQuestObjects(int32 Everything)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->LogThings(Everything != 0);
	}
}

void UBSQuestCheats::BSQuestGoto(FName Object, int32 Point, float Distance, float Yaw)
{
	UBSQuestSubsystem* Quests = GetQuests();
	APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	FVector At;
	if (!Quests || !Hero || !Quests->GetThingLocation(Object, Point - 1, At))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSQuestGoto: no thing %s #%d in the level (or no ground under it, or no hero)"), *Object.ToString(), Point);
		return;
	}
	// Behind it along the yaw, looking at it, on the ground there; if a hero cannot stand on that side (a rock face, a
	// drop), on the first of the other seven sides where he can, as a player would walk round it.
	FVector Where;
	const float Asked = FRotator::NormalizeAxis(Yaw);
	bool bStands = Quests->FindStandBeside(At, Distance, Asked, Where, Yaw);
	// No ground that far on any side (a cliff's edge, a crag): nearer, halving the distance down to 3 m (board-001).
	for (float Nearer = Distance * 0.5f; !bStands && Nearer >= 300.f; Nearer *= 0.5f)
	{
		Yaw = Asked;
		bStands = Quests->FindStandBeside(At, Nearer, Asked, Where, Yaw);
		if (bStands)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGoto: no place to stand %.0f cm from %s #%d; %.0f cm from it instead"), Distance, *Object.ToString(), Point, Nearer);
			Distance = Nearer;
		}
	}
	if (!bStands)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestGoto: NO PLACE TO STAND %.0f cm from %s #%d on any of eight sides (x=%.0f y=%.0f z=%.0f): too steep, or more than 2 m above or below it"), Distance, *Object.ToString(), Point, At.X, At.Y, At.Z);
	}
	else if (!FMath::IsNearlyEqual(Yaw, Asked, 0.5f))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGoto: a hero cannot stand on the side asked for (%.0f degrees) of %s #%d; he looks along %.0f degrees instead"), Asked, *Object.ToString(), Point, Yaw);
	}
	Where.Z += Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.0;
	Hero->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
	Hero->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGoto: the hero stands %.0f cm from %s #%d, looking along %.0f degrees at it (x=%.0f y=%.0f z=%.0f)"), Distance, *Object.ToString(), Point, Yaw, At.X, At.Y, At.Z);
}

void UBSQuestCheats::BSQuestSeats()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->LogSeats();
	}
}

void UBSQuestCheats::BSQuestSeatGoto(FName Seat, float Distance)
{
	UBSQuestSubsystem* Quests = GetQuests();
	APlayerController* Controller = GetPlayerController();
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	FVector Stand;
	float SeatYaw = 0.f;
	// A thing's id (fountain_seat, bench_2) stands for its first spot nobody is on.
	if (Quests && !Quests->GetSeatPoint(Seat, Stand, SeatYaw))
	{
		const FName Free = Quests->FindFreeSeatOn(Seat);
		if (!Free.IsNone())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestSeatGoto: the first free spot of %s is %s"), *Seat.ToString(), *Free.ToString());
			Seat = Free;
		}
	}
	if (!Quests || !Hero || !Quests->GetSeatPoint(Seat, Stand, SeatYaw))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestSeatGoto: NO SEAT %s in this level (or no ground at it, or no hero)"), *Seat.ToString());
		return;
	}
	Quests->StandUp(true);
	// In front of the seat, looking back at it.
	const float Radians = FMath::DegreesToRadians(SeatYaw);
	FVector Where = Stand + FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0.0) * Distance;
	Where.Z = Stand.Z + Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 30.0;
	const float Yaw = FRotator::NormalizeAxis(SeatYaw + 180.f);
	Hero->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
	Hero->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestSeatGoto: the hero stands %.0f cm in front of the seat %s, looking at it along %.0f degrees (its point x=%.0f y=%.0f z=%.0f)"), Distance, *Seat.ToString(), Yaw, Stand.X, Stand.Y, Stand.Z);
}

void UBSQuestCheats::BSQuestSeatClick()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bTook = Quests->ClickOfferedSeat();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestSeatClick: %s"), bTook ? TEXT("the click seats him") : TEXT("no seat took the click (none is offered, or another thing is under it)"));
	}
}

void UBSQuestCheats::BSQuestExpectSeated(FName Seat)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const FName On = Quests->IsPlayerSeated() ? Quests->GetPlayerSeat() : FName();
	const FName Wanted = Seat == TEXT("none") ? FName() : Seat;
	// A thing's id is met by any of its spots.
	if (On == Wanted || (!On.IsNone() && Quests->GetPlayerSeatThing() == Wanted))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectSeated %s: yes"), *Seat.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSeated %s: NO, he %s"), *Seat.ToString(), On.IsNone() ? (Quests->GetPlayerSeat().IsNone() ? TEXT("stands") : TEXT("is not seated yet (on his way, or rising)")) : *FString::Printf(TEXT("is seated on %s"), *On.ToString()));
	}
}

void UBSQuestCheats::BSQuestExpectGuildOf(const FString& Who, const FString& Guild)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGuildOf %s %s: NO, no world"), *Who, *Guild);
		return;
	}
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const FString Wanted = Guild == TEXT("none") ? FString() : Guild.Replace(TEXT("_"), TEXT(" "));
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(*It);
		if (!Hero || !Hero->GetIdentity().Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			continue;
		}
		const FString Is = Hero->GetIdentity().Guild;
		if (Is.Equals(Wanted, ESearchCase::IgnoreCase))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectGuildOf %s %s: yes"), *Who, *Guild);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGuildOf %s %s: NO, %s here"), *Who, *Guild, Is.IsEmpty() ? TEXT("under no guild") : *FString::Printf(TEXT("under <%s>"), *Is));
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGuildOf %s %s: NO, no hero of that name here"), *Who, *Guild);
}

void UBSQuestCheats::BSQuestExpectSeatTaken(FName Seat, int32 Taken)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const bool bTaken = Quests->IsSeatTaken(Seat);
	if (bTaken == (Taken != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectSeatTaken %s %d: yes"), *Seat.ToString(), Taken);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSeatTaken %s %d: NO, it is %s"), *Seat.ToString(), Taken, bTaken ? TEXT("taken") : TEXT("free"));
	}
}

void UBSQuestCheats::BSQuestUse()
{
	UBSQuestSubsystem* Quests = GetQuests();
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (!Quests)
	{
		return;
	}
	// The key itself, as a player presses it: the interface's one choice among everything in reach (since 2 Dec 2026
	// a thing no longer comes before every person: what he chose, then what a quest wants, then what he faces).
	if (People)
	{
		const bool bDone = People->PressTalkKey();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestUse: %s"), bDone ? TEXT("the key did what the prompt said") : TEXT("nobody and nothing in reach"));
		return;
	}
	const bool bUsed = Quests->UseNearest();
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestUse: no people on this level; %s"), bUsed ? TEXT("a thing in reach took the key") : TEXT("nothing in reach"));
}

void UBSQuestCheats::BSQuestUseAt(FName Object, int32 Point)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->UseThingByName(Object, Point - 1);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestUseAt %s #%d: %s"), *Object.ToString(), Point, bOk ? TEXT("used") : TEXT("not used (no quest wants it, it is not there, too far, or something is missing)"));
	}
}

void UBSQuestCheats::BSQuestChoose(int32 Number)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bOk = Quests->ChooseMount(Number - 1);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestChoose %d: %s; the hero's mount: %s"), Number, bOk ? TEXT("taken") : TEXT("not taken (no choice is open, no such number, or not in the stable)"),
			Quests->GetChosenMount().IsNone() ? TEXT("none chosen") : *Quests->GetChosenMount().ToString());
	}
}

void UBSQuestCheats::BSQuestGive(FName Item, int32 Count)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->CheatGive(Item, Count);
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestGive %s %d: the hero has %d in his bag, by the test command"), *Item.ToString(), Count, Quests->GetItemCount(Item));
	}
}

void UBSQuestCheats::BSQuestExpectItem(FName Item, int32 Count)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Held = Quests->GetItemCount(Item);
		if (Held == Count)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectItem %s %d: yes"), *Item.ToString(), Count);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectItem %s %d: NO, the hero has %d in his bag"), *Item.ToString(), Count, Held);
		}
	}
}

void UBSQuestCheats::BSQuestExpectNeeded(FName Item, int32 Count)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Needed = Quests->GetItemNeeded(Item);
		if (Needed == Count)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectNeeded %s %d: yes"), *Item.ToString(), Count);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectNeeded %s %d: NO, the quests of the log need %d"), *Item.ToString(), Count, Needed);
		}
	}
}

void UBSQuestCheats::BSQuestExpectMark(FName Object, int32 Poles, int32 Named, int32 Goal)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		FVector First;
		bool bNamed = false, bGoal = false;
		const int32 Bodies = Quests->GetMarkBodies(Object, First, bNamed, bGoal);
		const APlayerController* Controller = GetPlayerController();
		const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
		const FString Where = FString::Printf(TEXT("the first stands at x=%.0f y=%.0f z=%.0f, %.0f m from the hero; its name %s, a goal of its own on the map: %s"), First.X, First.Y, First.Z,
			Hero ? FVector::Dist2D(Hero->GetActorLocation(), First) / 100.0 : 0.0, bNamed ? TEXT("shows") : TEXT("is hidden"), bGoal ? TEXT("yes") : TEXT("no"));
		if (Bodies == Poles && bNamed == (Named != 0) && bGoal == (Goal != 0))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectMark %s %d %d %d: yes (%s)"), *Object.ToString(), Poles, Named, Goal, *Where);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectMark %s %d %d %d: NO, %d of its poles have a body in the level; %s"), *Object.ToString(), Poles, Named, Goal, Bodies, *Where);
		}
	}
}

void UBSQuestCheats::BSQuestExpectSaying(FName SequenceId)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const FName Is = People ? People->GetSequenceId() : FName();
	if (Is == SequenceId)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectSaying %s: yes"), *SequenceId.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSaying %s: NO, %s is being spoken"), *SequenceId.ToString(), Is.IsNone() ? TEXT("nothing") : *Is.ToString());
	}
}

void UBSQuestCheats::BSQuestLedHere(FName Creature, float Forward)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Quests || !Pawn || !Quests->CheatMoveLed(Creature, Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * Forward))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestLedHere %s: NO, the quests know no living body of it"), *Creature.ToString());
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLedHere %s: it is %.0f cm ahead of the hero"), *Creature.ToString(), Forward);
}

void UBSQuestCheats::BSQuestExpectLed(FName Creature, int32 Alive, int32 Following)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	bool bAlive = false;
	bool bFollowing = false;
	float Health = 0.f;
	if (!Quests || !Quests->CheatLedState(Creature, bAlive, bFollowing, Health))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectLed %s: NO, the quests know no creature of that id to find and lead"), *Creature.ToString());
		return;
	}
	if (bAlive == (Alive != 0) && bFollowing == (Following != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectLed %s %d %d: yes (health %.0f)"), *Creature.ToString(), Alive, Following, Health);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectLed %s %d %d: NO, it is %s and %s (health %.0f)"), *Creature.ToString(), Alive, Following, bAlive ? TEXT("alive") : TEXT("without a living body"),
			bFollowing ? TEXT("follows") : TEXT("does not follow"), Health);
	}
}

void UBSQuestCheats::BSQuestExpectAmbushes(const FString& Quest, int32 Sprung)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const FName Id = QuestId(Quest);
	bool bEnded = false;
	const FBSQuestAmbushRun* Run = Quests ? Quests->CheatAmbushRun(Id, bEnded) : nullptr;
	const TArray<FBSQuestAmbushSpec>* Specs = Quests ? Quests->CheatAmbushSpecs(Id) : nullptr;
	if (!Run || !Specs)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAmbushes %s %d: NO, %s"), *Id.ToString(), Sprung, !Specs ? TEXT("the quest has no ambushes") : TEXT("it has led nothing yet"));
		return;
	}
	float Widest = 0.f;
	int32 Bodies = 0;
	for (int32 Index = 0; Index < Specs->Num(); ++Index)
	{
		Widest = FMath::Max(Widest, (*Specs)[Index].LairRadius);
		Bodies += Index < Run->Sprung ? (*Specs)[Index].Count : 0;   // (none passed by: those that came out are the first)
	}
	const float Sliver = UBSCombatSettings::Get()->PreySliver;
	TArray<FString> Wrong;
	if (Run->Sprung != Sprung)
	{
		Wrong.Add(FString::Printf(TEXT("%d came out"), Run->Sprung));
	}
	if (Run->Live != INDEX_NONE)
	{
		Wrong.Add(FString::Printf(TEXT("ambush %d is still out"), Run->Live + 1));
	}
	if (Run->FarthestBirth > Widest + 300.f)
	{
		Wrong.Add(FString::Printf(TEXT("one first stood %.0f cm from its lair's middle"), Run->FarthestBirth));
	}
	if (Run->Strays > 0)
	{
		Wrong.Add(FString::Printf(TEXT("%d of their kind that were none of theirs came near"), Run->Strays));
	}
	if (Run->TakenAlive > 0)
	{
		Wrong.Add(FString::Printf(TEXT("%d were still alive when the run ended, and taken away"), Run->TakenAlive));
	}
	if (Run->Passed > 0)
	{
		Wrong.Add(FString::Printf(TEXT("%d were passed by"), Run->Passed));
	}
	if (Run->Born != Bodies)
	{
		Wrong.Add(FString::Printf(TEXT("%d bodies stood in the world, not %d"), Run->Born, Bodies));
	}
	if (Run->Empty > 0)
	{
		Wrong.Add(FString::Printf(TEXT("%d ended with no body in the world"), Run->Empty));
	}
	if (Run->LowestShare <= 0.f || Run->LowestShare < Sliver - 0.005f)
	{
		Wrong.Add(FString::Printf(TEXT("the creature led fell below its sliver of %.0f%%"), Sliver * 100.f));
	}
	const FString Numbers = FString::Printf(TEXT("%d of %d came out (%d passed by, %d ended empty), %d bodies stood, the farthest first stood %.0f cm from its lair, %d strays, the led creature's lowest health %.0f%% (%s)"),
		Run->Sprung, Specs->Num(), Run->Passed, Run->Empty, Run->Born, Run->FarthestBirth, Run->Strays, Run->LowestShare * 100.f, bEnded ? TEXT("the run that ended last") : TEXT("the run now"));
	if (Wrong.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectAmbushes %s %d: yes: %s"), *Id.ToString(), Sprung, *Numbers);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAmbushes %s %d: NO, %s: %s"), *Id.ToString(), Sprung, *FString::Join(Wrong, TEXT("; ")), *Numbers);
	}
}

void UBSQuestCheats::BSQuestExpectHeld(FName SequenceId, int32 Held)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const FName Is = People ? People->GetSequenceId() : FName();
	const bool bHeld = People && People->IsSequenceHeld();
	if (Is == SequenceId && bHeld == (Held != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectHeld %s %d: yes"), *SequenceId.ToString(), Held);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectHeld %s %d: NO, %s is being spoken and it %s"), *SequenceId.ToString(), Held, Is.IsNone() ? TEXT("nothing") : *Is.ToString(),
			bHeld ? TEXT("waits") : TEXT("does not wait"));
	}
}

void UBSQuestCheats::BSQuestExpectAt(float X, float Y, float WithinMetres, float FeetZ)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const ACharacter* Pawn = Controller ? Controller->GetCharacter() : nullptr;
	if (!People || !Pawn)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAt: NO, no hero or no people"));
		return;
	}
	const FVector2D Level = People->DesignToLevel(FVector2D(X, Y));
	const FVector At = Pawn->GetActorLocation();
	const double Metres = FVector2D::Distance(Level, FVector2D(At.X, At.Y)) / 100.0;
	const double Feet = At.Z - Pawn->GetSimpleCollisionHalfHeight();
	const bool bAsked = FeetZ > -999999.f;
	const bool bOnGround = Pawn->GetCharacterMovement() && Pawn->GetCharacterMovement()->IsMovingOnGround();
	if (Metres <= WithinMetres && (!bAsked || (bOnGround && FMath::Abs(Feet - FeetZ) <= 150.0)))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectAt %.0f %.0f %.0f: yes, %.1f m from it, his feet at z=%.0f, %s"), X, Y, WithinMetres, Metres, Feet, bOnGround ? TEXT("on the ground") : TEXT("in the air"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAt %.0f %.0f %.0f: NO, the hero is %.1f m from it, at x=%.0f y=%.0f, his feet at z=%.0f, %s"), X, Y, WithinMetres, Metres, At.X, At.Y, Feet,
			bOnGround ? TEXT("on the ground") : TEXT("in the air"));
	}
}

void UBSQuestCheats::BSQuestRiding(int32 May)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->SetRidingOverride(FMath::Clamp(May, -1, 1));
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestRiding %d: %s"), May, May < 0 ? TEXT("as the quests say") : May > 0 ? TEXT("the player may call a mount") : TEXT("the player may not call a mount"));
	}
}

void UBSQuestCheats::BSQuestExpectRiding(int32 May)
{
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const UBSMountComponent* Mount = Pawn ? Pawn->FindComponentByClass<UBSMountComponent>() : nullptr;
	if (!Mount)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectRiding %d: NO, no hero"), May);
		return;
	}
	if (Mount->MayPlayerRide() == (May != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectRiding %d: yes (his mount would be %s)"), May, *Mount->GetOwnMountId().ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectRiding %d: NO, he %s"), May, Mount->MayPlayerRide() ? TEXT("may call a mount") : TEXT("may not call a mount yet"));
	}
}

void UBSQuestCheats::BSQuestExpectGate(FName Object, int32 Point)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	FName At;
	int32 AtPoint = 0;
	bool bShown = false;
	FString What;
	const bool bStands = Quests->GetGate(At, AtPoint, bShown, What);
	const bool bNone = Object == TEXT("none");
	const bool bOk = bNone ? !bStands : (bStands && bShown && At == Object && AtPoint == Point - 1);
	const FString Is = bStands ? FString::Printf(TEXT("at %s #%d: %s"), *At.ToString(), AtPoint + 1, *What) : FString(TEXT("no gate stands"));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectGate %s %d: yes, %s"), *Object.ToString(), Point, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGate %s %d: NO, %s"), *Object.ToString(), Point, *Is);
	}
}

void UBSQuestCheats::BSQuestExpectMountOffer(int32 Offered)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	FBSQuestDialog Dialog;
	const bool bOpen = Quests && Quests->GetDialog(Dialog);
	const bool bIs = bOpen && Dialog.bMountChoice;
	// (A window must be open either way: with none open, "no offer" would be true of anything.)
	if (bOpen && bIs == (Offered != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectMountOffer %d: yes (%s)"), Offered, *Dialog.NpcId.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectMountOffer %d: NO, %s"), Offered, bOpen ? *FString::Printf(TEXT("%s's window %s"), *Dialog.NpcId.ToString(), bIs ? TEXT("offers the choice") : TEXT("does not offer it")) : TEXT("no window is open"));
	}
}

void UBSQuestCheats::BSQuestExpectMount(FName MountId)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const FName Is = Quests->GetChosenMount();
		const bool bSame = Is == MountId || (Is.IsNone() && MountId == TEXT("none"));
		if (bSame)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectMount %s: yes"), *MountId.ToString());
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectMount %s: NO, it is %s"), *MountId.ToString(), Is.IsNone() ? TEXT("none") : *Is.ToString());
		}
	}
}

void UBSQuestCheats::BSQuestFight(FName Creature, int32 Count, float Seconds, float X, float Y)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const FVector2D Towards(X, Y);
		Quests->StartTestFight(Creature, Count, Seconds, (X != 0.f || Y != 0.f) ? &Towards : nullptr);
	}
}

void UBSQuestCheats::BSQuestClear(float X, float Y, float Radius, float Seconds, float RestUnder, int32 MayDie, int32 Goal)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->StartTestClear(FVector2D(X, Y), Radius, Seconds, RestUnder / 100.f, FMath::Clamp(MayDie, 0, 2), Goal);
	}
}

void UBSQuestCheats::BSQuestClearFor(const FString& Quest, float X, float Y, float Radius, float Seconds, float RestUnder, int32 Goal)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->StartTestClear(FVector2D(X, Y), FMath::Max(Radius, 1.f), Seconds, RestUnder / 100.f, 0, FMath::Max(Goal, 0));
		Quests->SetTestClearUntil(QuestId(Quest));
	}
}

void UBSQuestCheats::BSQuestExpectLevel(int32 Level)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetWorld());
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Quests || !Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectLevel %d: NO, no hero"), Level);
		return;
	}
	int32 Low = 0;
	int32 High = 0;
	Quests->GetTestLevels(Low, High);
	const bool bRight = Player->GetLevel() == Level && (Low == 0 || (Low == Level && High == Level));
	const FString Told = FString::Printf(TEXT("BSQuestExpectLevel %d: %s (he is level %d now; through the last camp's fight %s)"), Level, bRight ? TEXT("yes") : TEXT("NO"), Player->GetLevel(),
		Low == 0 ? TEXT("none ran") : *FString::Printf(TEXT("from level %d to level %d"), Low, High));
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
	}
}

void UBSQuestCheats::BSQuestExpectAtOnce(int32 Least)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Most = Quests->GetTestMostAtHim();
		if (Most >= Least)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectAtOnce %d: yes (at most %d fought him at once in the last camp's fight)"), Least, Most);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAtOnce %d: NO (at most %d fought him at once in the last camp's fight)"), Least, Most);
		}
	}
}

void UBSQuestCheats::BSQuestExpectCame(FName Creature, int32 Came)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const bool bCame = Quests->GetTestCame(Creature);
		if (bCame == (Came != 0))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectCame %s %d: yes (%s came at him in the last camp's fight)"), *Creature.ToString(), Came, bCame ? TEXT("one of the kind") : TEXT("none of the kind"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectCame %s %d: NO (%s came at him in the last camp's fight)"), *Creature.ToString(), Came, bCame ? TEXT("one of the kind") : TEXT("none of the kind"));
		}
	}
}

void UBSQuestCheats::BSQuestExpectTells(FName Ability, int32 Least)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const FIntPoint Tells = Quests->GetWatchedTells(Ability);
		const FIntPoint Hurt = Quests->GetWatchedHurt(Ability);
		const bool bRight = Tells.X >= FMath::Max(Least, 1) && Tells.Y == Tells.X;
		const FString Told = FString::Printf(TEXT("BSQuestExpectTells %s %d: %s (since the watch began: %d of its casts began with him in its reach and came to their blow, %d of them stepped out of by the hands; it struck him %d times)"),
			*Ability.ToString(), Least, bRight ? TEXT("yes") : TEXT("NO"), Tells.X, Tells.Y, Hurt.X);
		if (bRight)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
		}
	}
}

void UBSQuestCheats::BSQuestExpectWhere(const FString& Quest, FName Objective, FName Wanted, float Within)
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const FName Id = QuestId(Quest);
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	for (const FBSQuestLogEntry& Entry : Entries)
	{
		if (Entry.Id != Id)
		{
			continue;
		}
		for (const FBSQuestObjectiveView& View : Entry.Objectives)
		{
			if (View.Id != Objective)
			{
				continue;
			}
			if (!View.bCurrent || View.bDone || !View.bHasWhereLocation)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWhere %s %s: NO (the tracker reads '%s'; %s)"), *Id.ToString(), *Objective.ToString(), *View.Text,
					View.bDone ? TEXT("it is done, so it has no mark") : !View.bCurrent ? TEXT("it is not the open step, so it has no mark") : TEXT("its place has no point on this level: no mark on the map"));
				return;
			}
			// What it asks for: the nearest living creature of the kind, or the thing where it stands.
			FVector At = FVector::ZeroVector;
			bool bFound = false;
			FString What;
			if (const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(this))
			{
				if (const ABSCreature* Beast = Creatures->FindNearestOfKind(Wanted, View.WhereLocation, 30000.f))
				{
					At = Beast->GetActorLocation();
					bFound = true;
					What = TEXT("the nearest living ") + Wanted.ToString() + TEXT(" stands");
				}
			}
			if (!bFound && Quests->GetThingLocation(Wanted, 0, At))
			{
				bFound = true;
				What = Wanted.ToString() + TEXT(" stands");
			}
			const float Away = bFound ? static_cast<float>(FVector::Dist2D(At, View.WhereLocation)) : -1.f;
			const FString Told = FString::Printf(TEXT("the tracker reads '%s'; its mark '%s' is at x=%.0f y=%.0f; %s"), *View.Text, *View.WhereName, View.WhereLocation.X, View.WhereLocation.Y,
				bFound ? *FString::Printf(TEXT("%s %.0f cm from the mark across, at x=%.0f y=%.0f z=%.0f"), *What, Away, At.X, At.Y, At.Z)
					: *FString::Printf(TEXT("no living %s with a body within 300 m of the mark, and no such thing"), *Wanted.ToString()));
			if (bFound && Away <= Within)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectWhere %s %s within %.0f cm: yes (%s)"), *Id.ToString(), *Objective.ToString(), Within, *Told);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWhere %s %s within %.0f cm: NO (%s)"), *Id.ToString(), *Objective.ToString(), Within, *Told);
			}
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWhere %s %s: NO (the quest is not in the log, or it has no such objective)"), *Id.ToString(), *Objective.ToString());
}

void UBSQuestCheats::BSQuestRound(const FString& Name)
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestRound: %s"), *Name);
}

void UBSQuestCheats::BSQuestFresh()
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetWorld());
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestFresh: no hero"));
		return;
	}
	const int32 Had = Player->GetExperience();
	Player->RestoreState(0, 1.f);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestFresh: the hero is level %d %s with %d experience (he had %d) and %.0f of %.0f health"), Player->GetLevel(), *Player->GetClassId().ToString(), Player->GetExperience(), Had,
		Player->GetHealth(), Player->GetMaxHealth());
}

void UBSQuestCheats::BSQuestExpectFire(FName Object, int32 Burning)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const APlayerController* Controller = World->GetFirstPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	for (TActorIterator<ABSQuestObject> It(World); It; ++It)
	{
		if (It->GetObjectId() != Object)
		{
			continue;
		}
		const bool bWanted = Burning != 0;
		// Not a flag alone: the stand-in's pieces themselves, made, in the world and shown (or, dark, none shown).
		FString Pieces;
		const bool bShown = It->IsFireShown(Pieces);
		const bool bRight = bWanted ? (It->IsBurning() && bShown) : (!It->IsBurning() && !bShown);
		const FString Told = FString::Printf(TEXT("BSQuestExpectFire %s %d: %s (%s: %s; it stands at x=%.0f y=%.0f z=%.0f, %.0f m from the hero across and %.0f m above his feet)"), *Object.ToString(), Burning,
			bRight ? TEXT("yes") : TEXT("NO"), It->IsBurning() ? TEXT("its fire burns") : TEXT("it is dark"), *Pieces, It->GetActorLocation().X, It->GetActorLocation().Y, It->GetActorLocation().Z,
			Hero ? FVector::Dist2D(Hero->GetActorLocation(), It->GetActorLocation()) / 100.0 : 0.0, Hero ? (It->GetActorLocation().Z - Hero->GetActorLocation().Z) / 100.0 + 0.9 : 0.0);
		if (bRight)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectFire %s %d: NO, the thing is not in the level (too far from the hero, or no such thing)"), *Object.ToString(), Burning);
}

namespace
{
	/** The level's watching eye (fx-003: the beacon's), if a thing has one now. */
	UBSBeaconEyeComponent* FindBeaconEye(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<ABSQuestObject> It(World); It; ++It)
		{
			if (UBSBeaconEyeComponent* Eye = It->GetEye())
			{
				return Eye;
			}
		}
		return nullptr;
	}
}

void UBSQuestCheats::BSBeaconEye()
{
	const UBSBeaconEyeComponent* Eye = FindBeaconEye(GetWorld());
	if (!Eye)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEye: no eye in the level (the beacon is too far from the hero)"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEye: %s"), *Eye->Describe());
}

void UBSQuestCheats::BSBeaconEyeLook(float Seconds)
{
	if (UBSBeaconEyeComponent* Eye = FindBeaconEye(GetWorld()))
	{
		Eye->LookAtPlayer(Seconds, false);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEyeLook: %s"), Seconds > 0.f ? *FString::Printf(TEXT("it looks at the player for %.1f s"), Seconds) : TEXT("it looks round again"));
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeLook: NO, there is no eye in the level"));
}

void UBSQuestCheats::BSBeaconEyeShow(int32 On)
{
	if (UBSBeaconEyeComponent* Eye = FindBeaconEye(GetWorld()))
	{
		Eye->SetShown(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEyeShow: %s"), On != 0 ? TEXT("the eye is shown") : TEXT("the eye is hidden and still"));
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeShow: NO, there is no eye in the level"));
}

void UBSQuestCheats::BSBeaconEyeMark()
{
	if (const UBSBeaconEyeComponent* Eye = FindBeaconEye(GetWorld()))
	{
		EyeMark = {Eye, Eye->GetBlinks(), Eye->GetLooks(), Eye->GetPlayerLooks(), Eye->GetThingLooks(), Eye->GetNarrows()};
		UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEyeMark: %s"), *Eye->Describe());
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeMark: NO, there is no eye in the level"));
}

void UBSQuestCheats::BSBeaconEyeExpect(const FString& What, float AtLeast)
{
	const UBSBeaconEyeComponent* Eye = FindBeaconEye(GetWorld());
	if (!Eye)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeExpect %s: NO, there is no eye in the level"), *What);
		return;
	}
	bool bRight = false;
	FString Got;
	const int32 Need = FMath::CeilToInt(AtLeast);
	if (EyeMark.Eye.Get() != Eye)
	{
		EyeMark = {Eye};
	}
	auto Count = [&](int32 Now, int32 Then)
	{
		Got = FString::Printf(TEXT("%d since the mark (at least %d wanted)"), Now - Then, Need);
		bRight = Now - Then >= Need;
	};
	if (What == TEXT("awake") || What == TEXT("asleep"))
	{
		FString Pieces;
		const bool bShown = Eye->IsShown(Pieces);
		bRight = What == TEXT("awake") ? (Eye->IsAwake() && bShown) : (!Eye->IsAwake() && Pieces.Contains(TEXT("not as it should be: nothing")));
		Got = Pieces;
	}
	else if (What == TEXT("blinks")) { Count(Eye->GetBlinks(), EyeMark.Blinks); }
	else if (What == TEXT("looks")) { Count(Eye->GetLooks(), EyeMark.Looks); }
	else if (What == TEXT("player")) { Count(Eye->GetPlayerLooks(), EyeMark.Player); }
	else if (What == TEXT("things")) { Count(Eye->GetThingLooks(), EyeMark.Things); }
	else if (What == TEXT("narrows")) { Count(Eye->GetNarrows(), EyeMark.Narrows); }
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeExpect %s: NO, no such check (awake, asleep, blinks, looks, player, things, narrows)"), *What);
		return;
	}
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBeaconEyeExpect %s: yes, %s | %s"), *What, *Got, *Eye->Describe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBeaconEyeExpect %s: NO, %s | %s"), *What, *Got, *Eye->Describe());
	}
}

void UBSQuestCheats::BSQuestWalkXY(float X, float Y, float StopDistance, float Seconds)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->StartTestWalkXY(FVector2D(X, Y), StopDistance, Seconds);
	}
}

void UBSQuestCheats::BSQuestShotWhen(const FString& What, const FString& Name)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->AddTestShot(What, Name);
	}
}

void UBSQuestCheats::BSQuestExpectShots()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->LogTestShots();
	}
}

void UBSQuestCheats::BSQuestHurtWatch()
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->StartHurtWatch();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestHurtWatch: what strikes the hero is counted from now"));
	}
}

void UBSQuestCheats::BSQuestExpectHurt(FName Skill, int32 Least, int32 Most)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const FIntPoint Hurt = Quests->GetWatchedHurt(Skill);
		if (Hurt.X >= Least && Hurt.X <= Most)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectHurt %s %d to %d: yes (it struck the hero %d times, for %d in all)"), *Skill.ToString(), Least, Most, Hurt.X, Hurt.Y);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectHurt %s %d to %d: NO (it struck the hero %d times, for %d in all)"), *Skill.ToString(), Least, Most, Hurt.X, Hurt.Y);
		}
	}
}

void UBSQuestCheats::BSQuestExpectDodges(int32 Least)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Dodges = Quests->GetTestDodges();
		if (Dodges >= Least)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectDodges %d: yes (the hero stepped out of %d tells)"), Least, Dodges);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectDodges %d: NO (the hero stepped out of %d tells)"), Least, Dodges);
		}
	}
}

void UBSQuestCheats::BSQuestDone(const FString& Quest)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		if (Quests->GetQuestState(QuestId(Quest)) == EBSQuestState::Done)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestDone %s: it is handed in already, nothing to do"), *QuestId(Quest).ToString());
			return;
		}
		const bool bOk = Quests->CheatMarkDone(QuestId(Quest));
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestDone %s: %s"), *QuestId(Quest).ToString(), bOk ? TEXT("counts as handed in, by the test command") : TEXT("no such quest"));
	}
}

void UBSQuestCheats::BSQuestExpectSilver(int32 Silver)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		const int32 Held = Quests->GetSilver();
		if (Held == Silver)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectSilver %d: yes"), Silver);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSilver %d: NO, the purse holds %d"), Silver, Held);
		}
	}
}

void UBSQuestCheats::BSQuestExpectTitles(int32 Count)
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		TArray<FString> Titles;
		Quests->GetTitles(Titles);
		if (Titles.Num() == Count)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectTitles %d: yes (%s)"), Count, Titles.Num() > 0 ? *FString::Join(Titles, TEXT(", ")) : TEXT("none"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectTitles %d: NO, the hero has %d (%s)"), Count, Titles.Num(), Titles.Num() > 0 ? *FString::Join(Titles, TEXT(", ")) : TEXT("none"));
		}
	}
}

void UBSQuestCheats::BSQuestExpectWorld(FName State, int32 On)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (!People)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWorld %s: NO, the level has no people"), *State.ToString());
		return;
	}
	const bool bHas = People->HasWorldState(State);
	if (bHas == (On != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectWorld %s %d: yes"), *State.ToString(), On);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWorld %s %d: NO, it is %s"), *State.ToString(), On, bHas ? TEXT("on") : TEXT("off"));
	}
}

void UBSQuestCheats::BSQuestExpectReach(FName Object, int32 Point)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	FVector At;
	if (!Quests || !Hero || !Quests->GetThingLocation(Object, Point - 1, At))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectReach %s #%d: NO, no such thing in the level, or no ground under it"), *Object.ToString(), Point);
		return;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	if (Quests->IsInUseReach(At, Hero))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectReach %s #%d: yes (%.0f cm across, %.0f cm in height)"), *Object.ToString(), Point, FVector::Dist2D(At, Feet), At.Z - Feet.Z);
	}
	else if (Quests->IsUsedFromBelow(Object, At, Hero))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectReach %s #%d: yes, FROM BELOW (it stands %.0f cm over the hero's feet, %.0f cm across from him, where he cannot climb: the settings' UsedFromBelow)"), *Object.ToString(), Point,
			At.Z - Feet.Z, FVector::Dist2D(At, Feet));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectReach %s #%d: NO, the hero is %.0f cm across and %.0f cm in height from it (x=%.0f y=%.0f z=%.0f; he stands at x=%.0f y=%.0f z=%.0f)"), *Object.ToString(), Point,
			FVector::Dist2D(At, Feet), At.Z - Feet.Z, At.X, At.Y, At.Z, Feet.X, Feet.Y, Feet.Z);
	}
}

void UBSQuestCheats::BSQuestWalkTo(FName Object, int32 Point, float StopDistance)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		if (!Quests->StartTestWalk(Object, Point - 1, StopDistance))
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSQuestWalkTo: no thing %s #%d in the level"), *Object.ToString(), Point);
		}
	}
}

void UBSQuestCheats::BSQuestMarkers()
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (!Quests || !People)
	{
		return;
	}
	TArray<FBSNpcPoint> Points;
	People->GetPeoplePoints(Points);
	FString Line;
	int32 Count = 0;
	for (const FBSNpcPoint& Point : Points)
	{
		const FName Marker = Quests->GetNpcMarker(Point.Id);
		if (!Marker.IsNone())
		{
			++Count;
			Line += FString::Printf(TEXT("%s%s=%s%s"), Line.IsEmpty() ? TEXT("") : TEXT(" "), *Point.Id.ToString(), *Marker.ToString().Replace(TEXT("marker_quest_"), TEXT("")),
				Point.Body ? (Point.Marker == Marker ? TEXT("") : TEXT("(BODY SHOWS ANOTHER)")) : TEXT("(no body)"));
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestMarkers: %d of %d people in the level have a marker: %s"), Count, Points.Num(), Line.IsEmpty() ? TEXT("none") : *Line);
}

void UBSQuestCheats::BSQuestLog(int32 On)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->SetLogEvents(On != 0);
	}
}

void UBSQuestCheats::BSQuestKeyInAir(FName Key, float MinHeight, float Seconds)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		const FKey Pressed(Key);
		if (!Pressed.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestKeyInAir: '%s' is not a key"), *Key.ToString());
			return;
		}
		Quests->StartTestKeyInAir(Pressed, MinHeight, Seconds);
	}
}

void UBSQuestCheats::BSQuestGlide()
{
	if (const UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->LogGlide();
	}
}

// ------------------------------------------------------------------------------------------------ what the player is shown (the comb, 22 Nov 2026)

namespace
{
	FString ShortWords(const FString& Text)
	{
		return Text.Len() > 70 ? Text.Left(70) + TEXT("...") : Text;
	}

	/** Words as a person says them: the design's text with {player} filled in by whatever name stands there. */
	bool SameWords(const FString& Said, const FString& Design)
	{
		if (Said == Design)
		{
			return true;
		}
		TArray<FString> Pieces;
		Design.ParseIntoArray(Pieces, TEXT("{player}"), false);
		if (Pieces.Num() < 2)
		{
			return false;
		}
		int32 From = 0;
		for (const FString& Piece : Pieces)
		{
			const int32 At = Piece.IsEmpty() ? From : Said.Find(Piece, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE)
			{
				return false;
			}
			From = At + Piece.Len();
		}
		return true;
	}
}

void UBSQuestCheats::BSQuestCheckAllShown(int32 Old)
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestCheckAllShown: no quests"));
		return;
	}
	const bool bOld = Old != 0;
	const TCHAR* Rule = bOld ? TEXT("old rule") : TEXT("rule now");
	Quests->CheatOldShownRule(bOld);
	int32 Steps = 0;
	int32 Differ = 0;
	int32 Checked = 0;
	TArray<FName> Ids;
	for (const FBSQuestSpec& Spec : Quests->GetData().Quests)
	{
		Ids.Add(Spec.Id);
	}
	for (const FName& Id : Ids)
	{
		const FBSQuestSpec* Spec = Quests->GetData().Find(Id);
		if (!Spec || Spec->Steps.Num() == 0)
		{
			continue;
		}
		Quests->CheatReset();
		if (!Quests->CheatStart(Id))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSQuestCheckAllShown %s: NO, the test command could not take it"), *Id.ToString());
			++Differ;
			continue;
		}
		++Checked;
		// Each step in turn: read both, then meet every objective of the step at hand (the next step comes).
		for (int32 Guard = 0; Guard <= Spec->Steps.Num() && Quests->GetQuestState(Id) == EBSQuestState::Active; ++Guard)
		{
			FBSQuestLogEntry Entry;
			Quests->GetQuest(Id, Entry);
			const int32 Step = Entry.CurrentStep;
			TArray<FBSQuestTrackerLine> Lines;
			Quests->GetTrackerLines(Lines);
			TArray<FBSQuestLogEntry> Entries;
			Quests->GetQuestLog(Entries);
			const FBSQuestLogEntry* Logged = Entries.FindByPredicate([Id](const FBSQuestLogEntry& E) { return E.Id == Id; });
			TArray<FString> TrackerToDo;
			TArray<FString> LogToDo;
			TArray<FName> TrackerIds;
			TArray<FName> LogIds;
			for (const FBSQuestTrackerLine& Line : Lines)
			{
				if (Line.QuestId == Id && !Line.bIsTitle && !Line.bDone)
				{
					TrackerToDo.Add(Line.Text);
					TrackerIds.Add(Line.ObjectiveId);
				}
			}
			if (Logged)
			{
				for (const FBSQuestObjectiveView& View : Logged->Objectives)
				{
					if (!View.bDone)
					{
						LogToDo.Add(View.Text);
						LogIds.Add(View.Id);
					}
				}
			}
			const bool bSame = Logged && TrackerIds == LogIds;
			++Steps;
			Differ += bSame ? 0 : 1;
			const FString Said = FString::Printf(TEXT("BSQuestCheckAllShown %s step %d of %d (%s): tracker [%s] log [%s]"), *Id.ToString(), Step + 1, Spec->Steps.Num(), Rule,
				*FString::Join(TrackerToDo, TEXT(" / ")), *FString::Join(LogToDo, TEXT(" / ")));
			if (bSame)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s: the same"), *Said);
			}
			else if (bOld)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s: DIFFER"), *Said);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, they differ"), *Said);
			}
			if (!Spec->Steps.IsValidIndex(Step))
			{
				break;
			}
			for (const FBSQuestObjectiveSpec& Objective : Spec->Steps[Step].Objectives)
			{
				Quests->CheatCount(Id, Objective.Id, Objective.Count);
			}
			FBSQuestLogEntry After;
			Quests->GetQuest(Id, After);
			if (After.State == EBSQuestState::Active && After.CurrentStep == Step)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSQuestCheckAllShown %s: NO, step %d did not end when the test command met its objectives"), *Id.ToString(), Step + 1);
				++Differ;
				break;
			}
		}
	}
	Quests->CheatReset();
	Quests->CheatOldShownRule(false);
	if (bOld || Differ == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestCheckAllShown (%s): %d quests, %d steps, %d where the tracker and the log differ"), Rule, Checked, Steps, Differ);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestCheckAllShown (%s): NO, %d quests, %d steps, %d where the tracker and the log differ"), Rule, Checked, Steps, Differ);
	}
}

void UBSQuestCheats::BSQuestExpectShown(const FString& Quest, const FString& Wanted)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FName Id = QuestId(Quest);
	const FBSQuestSpec* Spec = Quests ? Quests->GetData().Find(Id) : nullptr;
	if (!Spec)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectShown %s: NO, no such quest"), *Id.ToString());
		return;
	}
	const UBSQuestSettings* QuestSettings = GetDefault<UBSQuestSettings>();
	static const TCHAR* Words[] = { TEXT("unavailable"), TEXT("available"), TEXT("active"), TEXT("ready"), TEXT("done") };
	const EBSQuestState State = Quests->GetQuestState(Id);
	const FString Is = Words[FMath::Clamp(static_cast<int32>(State), 0, 4)];
	TArray<FString> Wrong;
	TArray<FString> Seen;
	if (!Wanted.IsEmpty() && !Wanted.Equals(TEXT("any"), ESearchCase::IgnoreCase) && !Wanted.Equals(Is, ESearchCase::IgnoreCase))
	{
		Wrong.Add(FString::Printf(TEXT("it is %s, not %s"), *Is, *Wanted));
	}

	// 1. The person's window and the words said in it.
	FBSQuestDialog Dialog;
	if (Quests->GetDialog(Dialog) && Dialog.QuestId == Id)
	{
		const bool bOffer = Dialog.Kind == EBSQuestDialogKind::Offer;
		const bool bProgress = Dialog.Kind == EBSQuestDialogKind::Progress;
		const TCHAR* Kind = bOffer ? TEXT("offer") : bProgress ? TEXT("reminder") : TEXT("hand-in");
		const FString& Design = bOffer ? Spec->OfferText : bProgress ? Spec->ProgressText : Spec->CompletionText;
		const EBSQuestState KindState = bOffer ? EBSQuestState::Available : bProgress ? EBSQuestState::Active : EBSQuestState::ReadyToTurnIn;
		if (State != KindState)
		{
			Wrong.Add(FString::Printf(TEXT("%s's window is the %s while the quest is %s"), *Dialog.NpcName, Kind, *Is));
		}
		if (!SameWords(Dialog.Text, Design))
		{
			Wrong.Add(FString::Printf(TEXT("the %s's words are not the design's: '%s'"), Kind, *ShortWords(Dialog.Text)));
		}
		if (Dialog.Title != Spec->Title)
		{
			Wrong.Add(FString::Printf(TEXT("the window's title is '%s'"), *Dialog.Title));
		}
		const FBSQuestRewards& Rewards = Dialog.Rewards;
		// What the design gives this hero: a thing made for another class is not his (weapons-001), and a choice of one is a gift.
		int32 SpecItems = 0;
		int32 SpecChoice = 0;
		for (const FBSQuestItemSpec& Item : UBSQuestSubsystem::RewardItemsOf(*Spec))
		{
			SpecItems += Quests->GivesToPlayer(Item.Item) ? 1 : 0;
		}
		for (const FName& Item : Spec->ChooseOne)
		{
			SpecChoice += Quests->GivesToPlayer(Item) ? 1 : 0;
		}
		if (SpecChoice == 1)
		{
			SpecChoice = 0;
			++SpecItems;
		}
		if (Rewards.Experience != Spec->Experience || Rewards.Silver != Spec->Silver || Rewards.Items.Num() != SpecItems
			|| Rewards.ChooseOne.Num() != SpecChoice)
		{
			Wrong.Add(FString::Printf(TEXT("the window's rewards are %d experience, %d silver, %d things and a choice of %d; the design's %d, %d, %d, %d"),
				Rewards.Experience, Rewards.Silver, Rewards.Items.Num(), Rewards.ChooseOne.Num(), Spec->Experience, Spec->Silver, SpecItems, SpecChoice));
		}
		Seen.Add(FString::Printf(TEXT("%s's window: the %s, '%s'"), *Dialog.NpcName, Kind, *ShortWords(Dialog.Text)));
	}
	else if (Quests->GetDialog(Dialog))
	{
		Seen.Add(FString::Printf(TEXT("the window open is another quest's (%s)"), *Dialog.QuestId.ToString()));
	}

	// 2. The tracker.
	FBSQuestLogEntry Entry;
	Quests->GetQuest(Id, Entry);
	TArray<FBSQuestTrackerLine> Lines;
	Quests->GetTrackerLines(Lines);
	const TArray<FBSQuestTrackerLine> Ours = Lines.FilterByPredicate([Id](const FBSQuestTrackerLine& Line) { return Line.QuestId == Id; });
	const bool bInLog = State == EBSQuestState::Active || State == EBSQuestState::ReadyToTurnIn;
	FString Tracked;
	for (const FBSQuestTrackerLine& Line : Ours)
	{
		Tracked += FString::Printf(TEXT("%s%s%s%s"), Tracked.IsEmpty() ? TEXT("") : TEXT(" | "), Line.bIsTitle ? TEXT("# ") : TEXT(""), *Line.Text, Line.bDone ? TEXT(" (done)") : TEXT(""));
	}
	if (!bInLog)
	{
		if (Ours.Num() > 0)
		{
			Wrong.Add(FString::Printf(TEXT("the tracker shows it while it is %s: %s"), *Is, *Tracked));
		}
	}
	else if (Ours.Num() == 0 || !Ours[0].bIsTitle || Ours[0].Text != Spec->Title)
	{
		Wrong.Add(FString::Printf(TEXT("the tracker has no title line '%s': %s"), *Spec->Title, Tracked.IsEmpty() ? TEXT("nothing") : *Tracked));
	}
	else if (State == EBSQuestState::ReadyToTurnIn)
	{
		if (Ours.Num() != 2 || !Ours[1].Text.StartsWith(TEXT("Return to ")) || Entry.TurnInName.IsEmpty() || !Ours[1].Text.Contains(Entry.TurnInName))
		{
			Wrong.Add(FString::Printf(TEXT("ready, and the tracker does not send him to %s: %s"), *Entry.TurnInName, *Tracked));
		}
		Seen.Add(FString::Printf(TEXT("tracker: %s"), *Tracked));
	}
	else
	{
		// The steps it shows (board-001): the step at hand, and a later one that shows from the start. Each of their
		// objectives once, its count the log's, its words the design's tracker.
		const int32 Step = Entry.CurrentStep;
		const bool bOldRule = Quests->IsOldShownRule();
		auto IsTracked = [Spec, Step, bOldRule](int32 StepIndex)
		{
			return StepIndex == Step || (!bOldRule && StepIndex > Step && Spec->Steps.IsValidIndex(StepIndex) && Spec->Steps[StepIndex].bShownEarly);
		};
		int32 TrackedObjectives = 0;
		for (int32 StepIndex = 0; StepIndex < Spec->Steps.Num(); ++StepIndex)
		{
			TrackedObjectives += IsTracked(StepIndex) ? Spec->Steps[StepIndex].Objectives.Num() : 0;
		}
		for (int32 Index = 1; Index < Ours.Num(); ++Index)
		{
			int32 Its = INDEX_NONE;
			const FBSQuestObjectiveSpec* Objective = Quests->GetData().FindObjective(*Spec, Ours[Index].ObjectiveId, &Its);
			if (!Objective)
			{
				Wrong.Add(FString::Printf(TEXT("the tracker's line '%s' is no objective of the quest"), *Ours[Index].Text));
				continue;
			}
			if (Ours.FilterByPredicate([&Ours, Index](const FBSQuestTrackerLine& Line) { return Line.ObjectiveId == Ours[Index].ObjectiveId; }).Num() > 1)
			{
				Wrong.Add(FString::Printf(TEXT("the tracker shows '%s' more than once"), *Ours[Index].Text));
			}
			if (!IsTracked(Its))
			{
				Wrong.Add(FString::Printf(TEXT("the tracker shows '%s' of step %d while step %d is at hand"), *Ours[Index].Text, Its + 1, Step + 1));
			}
			const FBSQuestObjectiveView* View = Entry.Objectives.FindByPredicate([Objective](const FBSQuestObjectiveView& V) { return V.Id == Objective->Id; });
			const int32 Count = View ? View->Count : 0;
			const FString Design = Objective->Tracker.Contains(TEXT("{n}")) ? Objective->Tracker.Replace(TEXT("{n}"), *FString::FromInt(Count)).Replace(TEXT("{total}"), *FString::FromInt(Objective->Count))
				: Objective->Count > 1 ? FString::Printf(TEXT("%s: %d/%d"), *Objective->Tracker, Count, Objective->Count) : Objective->Tracker;
			// A glide landed short reads "Reach Dawnglade" by the design's own rule.
			if (Ours[Index].Text != Design && !(Objective->Type == FName(TEXT("glide")) && Count < Objective->Count))
			{
				Wrong.Add(FString::Printf(TEXT("the tracker says '%s' where the design says '%s'"), *Ours[Index].Text, *Design));
			}
			if (Ours[Index].bDone != (Count >= Objective->Count))
			{
				Wrong.Add(FString::Printf(TEXT("the tracker's '%s' is %s at %d of %d"), *Ours[Index].Text, Ours[Index].bDone ? TEXT("marked done") : TEXT("not marked done"), Count, Objective->Count));
			}
		}
		if (Ours.Num() < 2)
		{
			Wrong.Add(TEXT("the tracker has the title and no objective"));
		}
		else if (Ours.Num() - 1 != TrackedObjectives)
		{
			Wrong.Add(FString::Printf(TEXT("the tracker has %d objective lines at step %d, where the steps it shows have %d objectives"), Ours.Num() - 1, Step + 1, TrackedObjectives));
		}
		Seen.Add(FString::Printf(TEXT("tracker: %s"), *Tracked));
	}

	// 3. The quest log.
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	const FBSQuestLogEntry* Logged = Entries.FindByPredicate([Id](const FBSQuestLogEntry& E) { return E.Id == Id; });
	if (!bInLog)
	{
		if (Logged)
		{
			Wrong.Add(FString::Printf(TEXT("the log holds it while it is %s"), *Is));
		}
	}
	else if (!Logged)
	{
		Wrong.Add(TEXT("the log does not hold it"));
	}
	else
	{
		// The log lists the steps that have come and those shown from the start (board-001); all of them once it is ready.
		int32 Objectives = 0;
		for (int32 StepIndex = 0; StepIndex < Spec->Steps.Num(); ++StepIndex)
		{
			const bool bShown = Quests->IsOldShownRule() || State == EBSQuestState::ReadyToTurnIn || StepIndex <= Entry.CurrentStep || Spec->Steps[StepIndex].bShownEarly;
			Objectives += bShown ? Spec->Steps[StepIndex].Objectives.Num() : 0;
		}
		if (Logged->Text != Spec->LogText || Logged->Title != Spec->Title || Logged->Objectives.Num() != Objectives || Logged->GiverName.IsEmpty() || Logged->TurnInName.IsEmpty())
		{
			Wrong.Add(FString::Printf(TEXT("the log's entry is not the design's (title '%s', %d of %d objectives, giver '%s', hand-in '%s', its words '%s')"), *Logged->Title,
				Logged->Objectives.Num(), Objectives, *Logged->GiverName, *Logged->TurnInName, *ShortWords(Logged->Text)));
		}
		// What is left to do reads the same in both: the tracker's lines not done are the log's objectives not done.
		if (State == EBSQuestState::Active)
		{
			TArray<FName> TrackerToDo;
			TArray<FName> LogToDo;
			for (const FBSQuestTrackerLine& Line : Ours)
			{
				if (!Line.bIsTitle && !Line.bDone)
				{
					TrackerToDo.Add(Line.ObjectiveId);
				}
			}
			for (const FBSQuestObjectiveView& View : Logged->Objectives)
			{
				if (!View.bDone)
				{
					LogToDo.Add(View.Id);
				}
			}
			const TArray<FName> OnlyTracker = TrackerToDo.FilterByPredicate([&LogToDo](FName Each) { return !LogToDo.Contains(Each); });
			const TArray<FName> OnlyLog = LogToDo.FilterByPredicate([&TrackerToDo](FName Each) { return !TrackerToDo.Contains(Each); });
			auto Join = [](const TArray<FName>& Names) { FString Out; for (const FName& Each : Names) { Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + Each.ToString(); } return Out; };
			if (OnlyTracker.Num() > 0 || OnlyLog.Num() > 0)
			{
				Wrong.Add(FString::Printf(TEXT("the log and the tracker differ: only the tracker [%s], only the log [%s]"), *Join(OnlyTracker), *Join(OnlyLog)));
			}
		}
		Seen.Add(FString::Printf(TEXT("log: '%s', %d objectives"), *ShortWords(Logged->Text), Logged->Objectives.Num()));
	}

	// 4. The marks over the giver and over the one who takes it in.
	const FName GiverMark = Quests->GetNpcMarker(Spec->Giver);
	const FName TakerMark = Quests->GetNpcMarker(Spec->TurnIn);
	auto MarkWord = [](FName Mark) { return Mark.IsNone() ? FString(TEXT("no mark")) : Mark.ToString().Replace(TEXT("marker_quest_"), TEXT("")); };
	auto OtherOffer = [Quests, Spec](FName Npc)
	{
		for (const FBSQuestSpec& Other : Quests->GetData().Quests)
		{
			if (Other.Id != Spec->Id && Other.Giver == Npc && Quests->GetQuestState(Other.Id) == EBSQuestState::Available)
			{
				return true;
			}
		}
		return false;
	};
	switch (State)
	{
	case EBSQuestState::Available:
		if (GiverMark != QuestSettings->MarkerAvailable && GiverMark != QuestSettings->MarkerTurnIn)
		{
			Wrong.Add(FString::Printf(TEXT("offered, and %s shows %s"), *Spec->Giver.ToString(), *MarkWord(GiverMark)));
		}
		break;
	case EBSQuestState::Active:
		if (TakerMark.IsNone())
		{
			Wrong.Add(FString::Printf(TEXT("taken, and %s, who takes it in, shows no mark"), *Spec->TurnIn.ToString()));
		}
		break;
	case EBSQuestState::ReadyToTurnIn:
		if (TakerMark != QuestSettings->MarkerTurnIn)
		{
			Wrong.Add(FString::Printf(TEXT("ready, and %s shows %s, not the hand-in's mark"), *Spec->TurnIn.ToString(), *MarkWord(TakerMark)));
		}
		break;
	default:
		if (GiverMark == QuestSettings->MarkerAvailable && !OtherOffer(Spec->Giver))
		{
			Wrong.Add(FString::Printf(TEXT("%s, and %s shows a quest to give with nothing else to give"), *Is, *Spec->Giver.ToString()));
		}
		break;
	}
	Seen.Add(FString::Printf(TEXT("marks: %s %s, %s %s"), *Spec->Giver.ToString(), *MarkWord(GiverMark), *Spec->TurnIn.ToString(), *MarkWord(TakerMark)));

	// 5. The map: a mark where each open objective is (a goal's pin, or the quest's marker of a person standing there).
	if (const UBSUISubsystem* Interface = UBSUISubsystem::Get(this))
	{
		int32 Pins = 0;
		for (const FBSQuestObjectiveView& View : Entry.Objectives)
		{
			if (!bInLog || !View.bCurrent || View.bDone || !View.bHasWhereLocation)
			{
				continue;
			}
			// Where the objective's mark must stand: at its place. Since light-004 (2 Dec 2026) the maps put the goal of a
			// person to serve, greet or talk to where that person stands now, not at the place's middle (Tobin stands 7 m
			// from the Old Wheel's point, Hobrek 22 m from the Sixth Chair's): where the person is in this level, there and
			// nowhere else.
			FVector2f MarkAt(static_cast<float>(View.WhereLocation.X), static_cast<float>(View.WhereLocation.Y));
			if (const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this))
			{
				static const FName PersonKind(TEXT("npc"));
				const FBSQuestObjectiveSpec* ObjectiveSpec = Quests->GetData().FindObjective(*Spec, View.Id);
				if (ObjectiveSpec && ObjectiveSpec->TargetKind == PersonKind)
				{
					TArray<FBSNpcPoint> Points;
					People->GetPeoplePoints(Points);
					if (const FBSNpcPoint* Person = Points.FindByPredicate([ObjectiveSpec](const FBSNpcPoint& Point) { return Point.Id == ObjectiveSpec->TargetId; }))
					{
						MarkAt = FVector2f(static_cast<float>(Person->Location.X), static_cast<float>(Person->Location.Y));
					}
				}
			}
			// The quest's own: a mark within five metres that carries this quest's objective in its note. (The interface
			// makes one mark of a goal within five metres of a person's quest marker, as the ledger beside Yrvane at the
			// Bannerhouse; that mark carries the note then.) A neighbour's marker, another quest's pin or a mark that only
			// names the place is not it.
			const FName QuestId = Spec->Id;
			const FName ObjectiveId = View.Id;
			const bool bMarked = Interface->GetModel().Marks.ContainsByPredicate([MarkAt, QuestId, ObjectiveId](const FBSUIMapMark& Mark)
			{
				return FVector2f::DistSquared(Mark.World, MarkAt) < 500.f * 500.f && Mark.HasNote(QuestId, ObjectiveId);
			});
			if (bMarked)
			{
				++Pins;
			}
			else
			{
				Wrong.Add(FString::Printf(TEXT("no mark on the map at %s (%s) for '%s'"), *View.WhereName, *View.Where.ToString(), *View.Text));
			}
		}
		// A quest not in the log (given up, or done) leaves no pin of its own.
		if (!bInLog)
		{
			for (const FBSUIMapMark& Mark : Interface->GetModel().Marks)
			{
				if ((Mark.Kind == 1 && Mark.Line.Contains(Spec->Title)) || Mark.HasQuest(Spec->Id))
				{
					Wrong.Add(FString::Printf(TEXT("a pin of the quest stays on the map at x=%.0f y=%.0f ('%s')"), Mark.World.X, Mark.World.Y, *Mark.Name));
				}
			}
		}
		Seen.Add(FString::Printf(TEXT("map: %d marks of its open objectives"), Pins));
	}
	else
	{
		Wrong.Add(TEXT("there is no interface to read"));
	}

	// 6. Handed in: the quests it leads to.
	if (State == EBSQuestState::Done)
	{
		for (const FName& Next : Spec->LeadsTo)
		{
			const FBSQuestSpec* Later = Quests->GetData().Find(Next);
			if (!Later)
			{
				continue;
			}
			const EBSQuestState LaterState = Quests->GetQuestState(Next);
			const FName Mark = Quests->GetNpcMarker(Later->Giver);
			if (LaterState == EBSQuestState::Available && Mark != QuestSettings->MarkerAvailable && Mark != QuestSettings->MarkerTurnIn)
			{
				Wrong.Add(FString::Printf(TEXT("'%s' is to be had and %s shows %s"), *Later->Title, *Later->Giver.ToString(), *MarkWord(Mark)));
			}
			Seen.Add(FString::Printf(TEXT("next: '%s' (%s) %s"), *Later->Title, *Later->Giver.ToString(), Words[FMath::Clamp(static_cast<int32>(LaterState), 0, 4)]));
		}
	}

	const FString Told = FString::Join(Seen, TEXT("; "));
	if (Wrong.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectShown %s %s: yes; %s"), *Id.ToString(), *Is, *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectShown %s %s: NO, %s; seen: %s"), *Id.ToString(), *Is, *FString::Join(Wrong, TEXT("; ")), *Told);
	}
}

void UBSQuestCheats::BSQuestExpectGreeted(FName Npc, FName When)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	FBSNpcSpec Who;
	if (!People || !Chat || !People->GetNpcSpec(Npc, Who))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectGreeted %s %s: NO, no such person"), *Npc.ToString(), *When.ToString());
		return;
	}
	const FBSChatMessage* Last = nullptr;
	for (const FBSChatMessage& Each : Chat->GetHistory())
	{
		Last = Each.Sender.Name == Who.Name && Each.Channel == EBSChatChannel::Say ? &Each : Last;
	}
	const TArray<FBSNpcLine>* Lines = People->GetData().LinesByNpc.Find(Npc);
	const FBSNpcLine* Line = Last && Lines ? Lines->FindByPredicate([Last](const FBSNpcLine& Each)
	{
		return Each.Kind == EBSNpcLineKind::Greeting && SameWords(Last->Text, Each.Text);
	}) : nullptr;
	const FString Told = FString::Printf(TEXT("BSQuestExpectGreeted %s %s: %s (%s)"), *Npc.ToString(), *When.ToString(), Line && Line->When == When ? TEXT("yes") : TEXT("NO"),
		Line ? *Line->Id.ToString() : Last ? TEXT("his last line is no greeting of his own") : TEXT("he has said nothing"));
	if (Line && Line->When == When)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
	}
}

void UBSQuestCheats::BSQuestExpectAnimals(FName Creature, int32 Count, float Within)
{
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	int32 Has = 0;
	double Nearest = -1.0;
	for (TActorIterator<ABSCreature> It(GetWorld()); It; ++It)
	{
		if (It->GetCreatureId() != Creature || !It->GetCombat() || It->GetCombat()->IsDead())
		{
			continue;
		}
		const double Away = Hero ? FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation()) : 0.0;
		Nearest = Nearest < 0.0 ? Away : FMath::Min(Nearest, Away);
		Has += Within <= 0.f || Away <= Within ? 1 : 0;
	}
	const FString Where = Within > 0.f ? FString::Printf(TEXT(" within %.0f cm"), Within) : FString();
	if (Has == Count)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectAnimals %s %d%s: yes (the nearest %.0f cm from the hero)"), *Creature.ToString(), Count, *Where, Nearest);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAnimals %s %d%s: NO, there are %d (the nearest %.0f cm from the hero)"), *Creature.ToString(), Count, *Where, Has, Nearest);
	}
}

void UBSQuestCheats::BSQuestMarkWalk(FName Creature)
{
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	WalkAnimal = nullptr;
	bWalkMarked = false;
	double Nearest = 0.0;
	for (TActorIterator<ABSCreature> It(GetWorld()); Hero && It; ++It)
	{
		const double Away = FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation());
		if (It->GetCreatureId() == Creature && It->GetCombat() && !It->GetCombat()->IsDead() && (!WalkAnimal.IsValid() || Away < Nearest))
		{
			WalkAnimal = *It;
			Nearest = Away;
		}
	}
	if (ABSCreature* Animal = WalkAnimal.Get())
	{
		bWalkMarked = true;
		WalkAnimalAt = Animal->GetActorLocation();
		WalkHeroAt = Hero->GetActorLocation();
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestMarkWalk %s: marked, %.0f cm from the hero"), *Creature.ToString(), Nearest);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestMarkWalk %s: NO, %s"), *Creature.ToString(), Hero ? TEXT("no living creature of that kind here") : TEXT("no hero"));
	}
}

void UBSQuestCheats::BSQuestExpectWalked(FName Creature, float HeroCm, float AnimalCm, float Within)
{
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const ABSCreature* Animal = WalkAnimal.Get();
	if (!Hero || !bWalkMarked || !Animal || Animal->GetCreatureId() != Creature || !Animal->GetCombat() || Animal->GetCombat()->IsDead())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWalked %s: NO, %s"), *Creature.ToString(), !Hero ? TEXT("no hero") : !bWalkMarked ? TEXT("no mark (BSQuestMarkWalk)") : TEXT("the marked creature is gone or dead"));
		return;
	}
	const double HeroWent = FVector::Dist2D(Hero->GetActorLocation(), WalkHeroAt);
	const double AnimalWent = FVector::Dist2D(Animal->GetActorLocation(), WalkAnimalAt);
	const double Apart = FVector::Dist2D(Animal->GetActorLocation(), Hero->GetActorLocation());
	const bool bYes = HeroWent >= HeroCm && AnimalWent >= AnimalCm && Apart <= Within;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectWalked %s: yes, the hero went %.0f cm (at least %.0f), it went %.0f cm (at least %.0f) and is %.0f cm from him (at most %.0f)"),
			*Creature.ToString(), HeroWent, HeroCm, AnimalWent, AnimalCm, Apart, Within);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectWalked %s: NO, the hero went %.0f cm (at least %.0f), it went %.0f cm (at least %.0f) and is %.0f cm from him (at most %.0f)"),
			*Creature.ToString(), HeroWent, HeroCm, AnimalWent, AnimalCm, Apart, Within);
	}
}

void UBSQuestCheats::BSQuestExpectAnimalsHurt(FName Creature, int32 Hurt, int32 Whole, float Within, int32 Other, int32 Aimed)
{
	const APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetWorld());
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const UBSCombatComponent* Target = Player ? Player->GetTarget() : nullptr;
	int32 HurtNotAimed = 0;
	// From whom the distance is taken: this player's hero, or the other player's hero nearest him.
	const APawn* From = Hero;
	if (Other != 0)
	{
		From = nullptr;
		double Nearest = 0.0;
		for (TActorIterator<ABSHeroCharacter> It(GetWorld()); Hero && It; ++It)
		{
			const double Away = FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation());
			if (*It != Hero && (!From || Away < Nearest))
			{
				From = *It;
				Nearest = Away;
			}
		}
	}
	if (!Hero || !From)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAnimalsHurt %s: NO, %s"), *Creature.ToString(), Hero ? TEXT("no other player's hero here") : TEXT("no hero"));
		return;
	}
	int32 HasHurt = 0;
	int32 HasWhole = 0;
	FString Each;
	for (TActorIterator<ABSCreature> It(GetWorld()); It; ++It)
	{
		const UBSCombatComponent* Unit = It->GetCombat();
		if (It->GetCreatureId() != Creature || !Unit || Unit->IsDead())
		{
			continue;
		}
		const double Away = FVector::Dist2D(It->GetActorLocation(), From->GetActorLocation());
		const bool bHurt = Unit->GetHealth() < Unit->GetMaxHealth() - 0.5f;
		HasHurt += bHurt ? 1 : 0;
		HasWhole += !bHurt && (Within <= 0.f || Away <= Within) ? 1 : 0;
		HurtNotAimed += bHurt && Unit != Target ? 1 : 0;
		Each += FString::Printf(TEXT("%s%.0f of %.0f at %.0f cm%s"), Each.IsEmpty() ? TEXT("") : TEXT("; "), Unit->GetHealth(), Unit->GetMaxHealth(), Away,
			Unit == Target ? TEXT(", his target") : TEXT(""));
	}
	const FString Where = Within > 0.f ? FString::Printf(TEXT(" within %.0f cm of %s"), Within, Other != 0 ? TEXT("the other hero") : TEXT("the hero")) : FString();
	// (Aimed: his target is a living one of that kind, and no hurt one is another.)
	const bool bAimedRight = Aimed == 0 || (Target && Target->GetCreatureId() == Creature && !Target->IsDead() && HurtNotAimed == 0);
	const FString Aim = Aimed == 0 ? FString() : FString::Printf(TEXT(", his target %s, %d hurt that are not it"), Target ? *Target->GetUnitName() : TEXT("none"), HurtNotAimed);
	if (HasHurt == Hurt && HasWhole >= Whole && bAimedRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectAnimalsHurt %s: yes, %d hurt and %d whole%s%s (%s)"), *Creature.ToString(), HasHurt, HasWhole, *Where, *Aim, *Each);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectAnimalsHurt %s: NO, %d hurt (wanted %d) and %d whole%s (wanted at least %d)%s (%s)"), *Creature.ToString(), HasHurt, Hurt, HasWhole, *Where, Whole, *Aim, *Each);
	}
}

void UBSQuestCheats::BSQuestExpectPose(FName Npc, FName Pose)
{
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const FName Has = People ? People->GetPose(Npc) : FName(TEXT("nobody"));
	if (Has == Pose)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectPose %s %s: yes"), *Npc.ToString(), *Pose.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectPose %s %s: NO, it is %s"), *Npc.ToString(), *Pose.ToString(), *Has.ToString());
	}
}

void UBSQuestCheats::BSQuestExpectSaid(FName Npc, const FString& Quest, const FString& Which)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	const FName Id = QuestId(Quest);
	const FBSQuestSpec* Spec = Quests ? Quests->GetData().Find(Id) : nullptr;
	const FName Person = Npc.ToString().StartsWith(TEXT("npc_")) ? Npc : FName(*(TEXT("npc_") + Npc.ToString()));
	FBSNpcSpec Who;
	if (!Spec || !People || !Chat || !People->GetNpcSpec(Person, Who))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSaid %s %s %s: NO, no such person or quest"), *Person.ToString(), *Id.ToString(), *Which);
		return;
	}
	// The reviewer (22 Nov 2026): an old line of the speaker, or a window of another quest, or a literal {player} passed.
	// Now: a line said since the check before; at an offer, a reminder or a hand-in the window open is that quest's, of
	// that person and of that kind; the design's words with the hero's own name in them.
	const TArray<FBSChatMessage>& History = Chat->GetHistory();
	const int32 SeenBefore = SaidSeenId;
	const FBSChatMessage* Last = nullptr;
	for (int32 Index = History.Num() - 1; Index >= 0 && !Last; --Index)
	{
		if (History[Index].Id > SeenBefore && History[Index].Sender.Name == Who.Name && History[Index].Channel == EBSChatChannel::Say)
		{
			Last = &History[Index];
		}
	}
	SaidSeenId = History.Num() > 0 ? FMath::Max(SaidSeenId, History.Last().Id) : SaidSeenId;
	const FString Said = Last ? Last->Text : FString();
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	const FString HeroName = Hero && !Cast<IBSHeroPawn>(Hero)->GetIdentity().Name.IsEmpty() ? Cast<IBSHeroPawn>(Hero)->GetIdentity().Name : FString(TEXT("friend"));   // as the people fill it
	bool bRight = false;
	FString Why;
	if (Which.Equals(TEXT("greeting"), ESearchCase::IgnoreCase))
	{
		bRight = Last && !SameWords(Said, Spec->OfferText) && !SameWords(Said, Spec->ProgressText) && !SameWords(Said, Spec->CompletionText);
	}
	else
	{
		const bool bOffer = Which.Equals(TEXT("offer"), ESearchCase::IgnoreCase);
		const bool bProgress = Which.Equals(TEXT("progress"), ESearchCase::IgnoreCase);
		const FString& Design = bOffer ? Spec->OfferText : bProgress ? Spec->ProgressText : Spec->CompletionText;
		const EBSQuestDialogKind Kind = bOffer ? EBSQuestDialogKind::Offer : bProgress ? EBSQuestDialogKind::Progress : EBSQuestDialogKind::TurnIn;
		FBSQuestDialog Dialog;
		const bool bWindow = Quests->GetDialog(Dialog);
		const FString Filled = Design.Replace(TEXT("{player}"), *HeroName);
		if (!bWindow || Dialog.QuestId != Id || Dialog.NpcId != Person || Dialog.Kind != Kind)
		{
			Why = bWindow ? FString::Printf(TEXT("the window open is %s's of %s (kind %d), not %s's %s"), *Dialog.NpcId.ToString(), *Dialog.QuestId.ToString(),
				static_cast<int32>(Dialog.Kind), *Person.ToString(), *Which) : FString(TEXT("no quest window is open"));
		}
		else if (Said.Contains(TEXT("{")))
		{
			Why = TEXT("the line is not filled in");
		}
		else
		{
			bRight = Last && Said == Filled;
		}
	}
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectSaid %s %s %s: yes; %s said '%s'"), *Person.ToString(), *Id.ToString(), *Which, *Who.Name, *ShortWords(Said));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSaid %s %s %s: NO, %s%s's last line since the check before is '%s'"), *Person.ToString(), *Id.ToString(), *Which,
			Why.IsEmpty() ? TEXT("") : *(Why + TEXT("; ")), *Who.Name, Last ? *ShortWords(Said) : TEXT("(nothing)"));
	}
}

void UBSQuestCheats::BSQuestExpectSpent(FName Object, int32 Point, int32 Spent)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	UWorld* World = GetWorld();
	if (!Quests || !World)
	{
		return;
	}
	TArray<FBSQuestThingView> Views;
	Quests->GetThings(Views);
	const FBSQuestThingView* View = Views.FindByPredicate([Object, Point](const FBSQuestThingView& V) { return V.ObjectId == Object && V.Point + 1 == Point; });
	if (!View)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectSpent %s %d %d: NO, no such point of a thing"), *Object.ToString(), Point, Spent);
		return;
	}
	// Its body, if it is in the level now (a thing is made only within a radius of the hero).
	const ABSQuestObject* Body = nullptr;
	for (TActorIterator<ABSQuestObject> It(World); It; ++It)
	{
		if (It->GetObjectId() == Object && FVector::Dist2D(It->GetActorLocation(), View->Location) < 200.0)
		{
			Body = *It;
			break;
		}
	}
	const bool bWanted = Spent != 0;
	// The reviewer (22 Nov 2026): an absent body passed, and a spent mesh that did not load left the dark one shown.
	const UBSQuestSettings* QuestSettings = GetDefault<UBSQuestSettings>();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const double HeroDistance = Hero ? FVector::Dist2D(Hero->GetActorLocation(), View->Location) : 1.0e9;
	const bool bMustBeMade = HeroDistance < QuestSettings->ThingRadius * 0.8;
	const FBSQuestObjectMesh* Row = QuestSettings->ObjectMeshes.FindByPredicate([Object](const FBSQuestObjectMesh& R) { return R.Object == Object; });
	bool bMeshRight = true;
	FString MeshWord;
	if (Body && Row && !Row->SpentMesh.IsNull())
	{
		const UStaticMesh* Shown = Body->GetShownMesh();
		const FSoftObjectPath Expected = bWanted ? Row->SpentMesh : Row->Mesh;
		bMeshRight = Shown && FSoftObjectPath(Shown) == Expected;
		MeshWord = FString::Printf(TEXT("; it shows %s, %s wanted"), Shown ? *Shown->GetName() : TEXT("no mesh"), *Expected.GetAssetName());
	}
	const bool bRight = View->bSpent == bWanted && (Body ? Body->IsSpent() == bWanted && bMeshRight : !bMustBeMade);
	const FString Told = FString::Printf(TEXT("BSQuestExpectSpent %s %d %d: %s (the quests record it %s; its body %s%s; it stands at x=%.0f y=%.0f, %.0f m from the hero)"), *Object.ToString(), Point, Spent,
		bRight ? TEXT("yes") : TEXT("NO"), View->bSpent ? TEXT("spent") : TEXT("not spent"),
		Body ? (Body->IsSpent() ? TEXT("shows it spent") : TEXT("shows it not spent")) : bMustBeMade ? TEXT("is missing, though he is near enough for it to be made") : TEXT("is not in the level now (he is far)"),
		*MeshWord, View->Location.X, View->Location.Y, HeroDistance / 100.0);
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
	}
}

namespace
{
	/** The record of one point of a thing (1 for the first), a mark's poles apart. */
	const FBSQuestThing* ThingRecordOf(const UBSQuestSubsystem* Quests, FName Object, int32 Point)
	{
		if (Quests)
		{
			for (const FBSQuestThing& One : Quests->GetThingRecords())
			{
				if (One.Id == Object && One.Point + 1 == Point && One.Mark == INDEX_NONE)
				{
					return &One;
				}
			}
		}
		return nullptr;
	}
}

void UBSQuestCheats::BSQuestExpectBody(FName Object, int32 Point, const FString& Kind)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectBody %s %d %s: NO, no quests in this world"), *Object.ToString(), Point, *Kind);
		return;
	}
	// level, or level=<the mesh the model must be>
	FString LevelMesh;
	const bool bLevel = Kind.Equals(TEXT("level"), ESearchCase::IgnoreCase) || Kind.Split(TEXT("level="), nullptr, &LevelMesh, ESearchCase::IgnoreCase);
	const bool bOwn = Kind.Equals(TEXT("own"), ESearchCase::IgnoreCase);
	// The body of this very point's record: not the nearest body of the same thing.
	const FBSQuestThing* Thing = ThingRecordOf(Quests, Object, Point);
	const ABSQuestObject* Body = Thing ? Thing->Actor.Get() : nullptr;
	if (!Thing || !Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectBody %s %d %s: NO, %s"), *Object.ToString(), Point, *Kind,
			Thing ? TEXT("the thing is not made in the level now (the hero is far from it, or no ground was found under it)") : TEXT("no such point of a thing"));
		return;
	}
	FBox Box(ForceInit);
	const bool bOwnBody = Body->GetBodyBox(Box);
	const UStaticMesh* Shown = bOwnBody ? Body->GetShownMesh() : nullptr;
	const bool bOwnMesh = bOwnBody && Body->HasOwnMesh() && Shown;
	const bool bIsModel = Thing->bHasModel && Thing->Model.IsValid() && Body->IsModelOfLevel();
	const UStaticMeshComponent* ModelPiece = bIsModel ? Cast<UStaticMeshComponent>(Thing->Model.Get()) : nullptr;
	const FString ModelMesh = ModelPiece && ModelPiece->GetStaticMesh() ? ModelPiece->GetStaticMesh()->GetName() : FString();
	// level: a model of the level and nothing of its own (level=<mesh>: and that model's mesh is this one). own: the
	// mesh of its row (a plain stand-in is not it). Any other word is a mesh's name: its own mesh must be that one.
	const bool bRight = bLevel ? bIsModel && !bOwnBody && (LevelMesh.IsEmpty() || ModelMesh.Equals(LevelMesh, ESearchCase::IgnoreCase))
		: bOwn ? bOwnMesh && !bIsModel : bOwnMesh && !bIsModel && Shown->GetName().Equals(Kind, ESearchCase::IgnoreCase);
	const FString Told = FString::Printf(TEXT("BSQuestExpectBody %s %d %s: %s (it %s; it %s; it stands at x=%.0f y=%.0f z=%.0f)"), *Object.ToString(), Point, *Kind, bRight ? TEXT("yes") : TEXT("NO"),
		bIsModel ? *FString::Printf(TEXT("is a model of the level, %s"), ModelMesh.IsEmpty() ? TEXT("of no known mesh") : *ModelMesh) : TEXT("is no model of the level"),
		bOwnBody ? *FString::Printf(TEXT("shows a body of its own, %s"), bOwnMesh ? *Shown->GetName() : TEXT("a plain stand-in")) : TEXT("shows no body of its own"),
		Thing->Pos.X, Thing->Pos.Y, Thing->Pos.Z);
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
	}
}

void UBSQuestCheats::BSQuestExpectThingAt(FName Object, int32 Point, float X, float Y, float Within)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const FBSQuestThing* Thing = ThingRecordOf(Quests, Object, Point);
	const ABSQuestObject* Body = Thing ? Thing->Actor.Get() : nullptr;
	if (!Thing || !Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectThingAt %s %d: NO, %s"), *Object.ToString(), Point,
			!Quests ? TEXT("no quests in this world") : Thing ? TEXT("the thing is not made in the level now (the hero is far from it, or no ground was found under it)") : TEXT("no such point of a thing"));
		return;
	}
	const double Off = FVector2D::Distance(FVector2D(Body->GetActorLocation().X, Body->GetActorLocation().Y), FVector2D(X, Y));
	if (Off <= Within)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectThingAt %s %d: yes, it stands %.0f cm from x=%.0f y=%.0f (at x=%.0f y=%.0f z=%.0f; %.0f allowed)"), *Object.ToString(), Point, Off, X, Y,
			Body->GetActorLocation().X, Body->GetActorLocation().Y, Body->GetActorLocation().Z, Within);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectThingAt %s %d: NO, it stands %.0f cm from x=%.0f y=%.0f (at x=%.0f y=%.0f z=%.0f; %.0f allowed)"), *Object.ToString(), Point, Off, X, Y,
			Body->GetActorLocation().X, Body->GetActorLocation().Y, Body->GetActorLocation().Z, Within);
	}
}

void UBSQuestCheats::BSQuestExpectClick(FName Object, int32 Point, int32 Chosen)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const APlayerController* Controller = GetPlayerController();
	const FBSQuestThing* Thing = ThingRecordOf(Quests, Object, Point);
	const ABSQuestObject* Body = Thing ? Thing->Actor.Get() : nullptr;
	FVector2D At = FVector2D::ZeroVector;
	int32 Width = 0, Height = 0;
	if (Controller)
	{
		Controller->GetViewportSize(Width, Height);
	}
	// The place a player would click: on the screen, inside the window (a projection also answers for a point beside it).
	const bool bOnScreen = Body && Controller && Controller->ProjectWorldLocationToScreen(Body->GetActorLocation() + FVector(0.0, 0.0, 50.0), At)
		&& At.X >= 0.0 && At.Y >= 0.0 && At.X < Width && At.Y < Height;
	if (!Thing || !Body || !bOnScreen)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectClick %s %d %d: NO, %s"), *Object.ToString(), Point, Chosen,
			!Quests ? TEXT("no quests in this world") : !Thing ? TEXT("no such point of a thing") : !Body ? TEXT("the thing is not made in the level now") : TEXT("its place is not inside the window: turn the camera to it"));
		return;
	}
	FName Found;
	int32 FoundPoint = INDEX_NONE;
	const bool bFound = Quests->FindThingAtScreen(static_cast<float>(At.X), static_cast<float>(At.Y), Found, FoundPoint);
	const bool bThis = bFound && Found == Object && FoundPoint + 1 == Point;
	const FString Told = FString::Printf(TEXT("BSQuestExpectClick %s %d %d: %s, a click at %.0f, %.0f of the screen (%d x %d) chooses %s"), *Object.ToString(), Point, Chosen,
		bThis == (Chosen != 0) ? TEXT("yes") : TEXT("NO"), At.X, At.Y, Width, Height,
		bFound ? *FString::Printf(TEXT("%s #%d"), *Found.ToString(), FoundPoint + 1) : TEXT("nothing (no step wants it now, or something hides it from the camera)"));
	if (bThis == (Chosen != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Told);
	}
}

void UBSQuestCheats::BSQuestExpectNothingAt(float X, float Y, float Radius, FName Mesh)
{
	UWorld* World = GetWorld();
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!World || !Quests)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectNothingAt %.0f %.0f %.0f: NO, no world or no quests"), X, Y, Radius);
		return;
	}
	const FVector2D At(X, Y);
	FString Seen;
	int32 Count = 0;
	// A thing of the quests whose record or whose body stands there (both are looked at: a body may stand away from
	// its record), and so what the pointer or F could take there.
	for (const FBSQuestThing& One : Quests->GetThingRecords())
	{
		if (One.bCreature || One.Animal != INDEX_NONE)
		{
			continue;
		}
		const ABSQuestObject* Body = One.Actor.Get();
		const bool bRecord = FVector2D::Distance(FVector2D(One.Pos.X, One.Pos.Y), At) <= Radius;
		const bool bBody = Body && FVector2D::Distance(FVector2D(Body->GetActorLocation().X, Body->GetActorLocation().Y), At) <= Radius;
		if (bRecord || bBody)
		{
			++Count;
			Seen += FString::Printf(TEXT("%sthe thing %s #%d (%s) at x=%.0f y=%.0f"), Seen.IsEmpty() ? TEXT("") : TEXT("; "), *One.Id.ToString(), One.Point + 1,
				bRecord && bBody ? TEXT("its record and its body") : bRecord ? TEXT("its record") : TEXT("its body"),
				bBody ? Body->GetActorLocation().X : One.Pos.X, bBody ? Body->GetActorLocation().Y : One.Pos.Y);
		}
	}
	// A model with that mesh that shows there, whoever made it (a leaf that blocks nothing is found by no trace): a
	// component of its own by its mesh's middle, and each of a component's many instances by its own.
	for (TObjectIterator<UStaticMeshComponent> It; It && !Mesh.IsNone(); ++It)
	{
		const UStaticMeshComponent* Piece = *It;
		const UStaticMesh* Its = Piece->GetWorld() == World && Piece->IsRegistered() && Piece->IsVisible() ? Piece->GetStaticMesh() : nullptr;
		if (!Its || Its->GetFName() != Mesh)
		{
			continue;
		}
		const FBox Own = Its->GetBoundingBox();
		auto Look = [&](const FTransform& ToWorld, int32 Instance)
		{
			const FVector Middle = Own.TransformBy(ToWorld).GetCenter();
			if (FVector2D::Distance(FVector2D(Middle.X, Middle.Y), At) <= Radius)
			{
				++Count;
				Seen += FString::Printf(TEXT("%sa model %s of %s%s at x=%.0f y=%.0f"), Seen.IsEmpty() ? TEXT("") : TEXT("; "), *Mesh.ToString(), *GetNameSafe(Piece->GetOwner()),
					Instance == INDEX_NONE ? TEXT("") : *FString::Printf(TEXT(" (instance %d)"), Instance), Middle.X, Middle.Y);
			}
		};
		if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Piece))
		{
			for (int32 Instance = 0; Instance < Many->GetInstanceCount(); ++Instance)
			{
				FTransform ToWorld;
				if (Many->GetInstanceTransform(Instance, ToWorld, true))
				{
					Look(ToWorld, Instance);
				}
			}
		}
		else
		{
			Look(Piece->GetComponentTransform(), INDEX_NONE);
		}
	}
	if (Count == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectNothingAt %.0f %.0f %.0f: yes, no thing of the quests%s stands there"), X, Y, Radius,
			Mesh.IsNone() ? TEXT("") : *FString::Printf(TEXT(" and no model %s"), *Mesh.ToString()));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectNothingAt %.0f %.0f %.0f: NO, %d there: %s"), X, Y, Radius, Count, *Seen);
	}
}

void UBSQuestCheats::BSQuestLeaveChoice()
{
	UBSQuestSubsystem* Quests = GetQuests();
	const bool bWas = Quests && Quests->HasMountChoice();
	if (Quests)
	{
		Quests->CloseMountChoice();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestLeaveChoice: %s"), !Quests ? TEXT("no quests in this world") : bWas ? TEXT("the list of the mounts is shut; nothing is chosen") : TEXT("no list was open: nothing happens"));
}

void UBSQuestCheats::BSQuestExpectMountChoice(int32 Open)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const bool bOpen = Quests && Quests->HasMountChoice();
	if (Quests && bOpen == (Open != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectMountChoice %d: yes, the list of the mounts is %s"), Open, bOpen ? TEXT("open") : TEXT("shut"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectMountChoice %d: NO, %s"), Open, !Quests ? TEXT("no quests in this world") : bOpen ? TEXT("the list of the mounts is open") : TEXT("the list of the mounts is shut"));
	}
}

// ------------------------------------------------------------------------------------------------ the guild book (task items-001)

void UBSQuestCheats::BSGuildState()
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Quests || !Interface)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildState: no quests or no interface"));
		return;
	}
	const FBSUIModel& Model = Interface->GetModel();
	FString Why;
	const bool bMay = Quests->MayJoinGuild(Why);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGuildState: book %s | hero's guild '%s' | may sign %d (%s) | wait left %.1f s | asks %d | chosen %d | error '%s'"),
		Model.bGuildOpen ? TEXT("open") : TEXT("closed"), *Model.GuildCurrent, bMay ? 1 : 0, *Why, Quests->GetGuildWaitLeft(), Interface->GetGuildAsk(),
		Model.GuildSelected, *Model.GuildError);
	for (const FBSUIGuildRow& Row : Model.GuildRows)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGuildState:   %s%s, %d members"), *Row.Name, Row.bCurrent ? TEXT(" (his)") : TEXT(""), Row.Members);
	}
}

void UBSQuestCheats::BSGuildExpect(const FString& What, const FString& Value)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Quests || !Interface)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildExpect %s %s: no quests or no interface"), *What, *Value);
		return;
	}
	FString Why;
	const bool bMay = Quests->MayJoinGuild(Why);
	const FString Wanted = Value.Replace(TEXT("_"), TEXT(" "));
	FString Is;
	bool bYes = false;
	if (What == TEXT("ask"))
	{
		const int32 Ask = Interface->GetGuildAsk();
		Is = Ask == 1 ? TEXT("leave") : Ask == 2 ? TEXT("switch") : TEXT("none");
		bYes = Is == Value;
	}
	else if (What == TEXT("mayjoin"))
	{
		Is = bMay ? TEXT("yes") : TEXT("no");
		bYes = Is == Value;
	}
	else if (What == TEXT("wait"))
	{
		Is = Quests->GetGuildWaitLeft() > 0.0 ? TEXT("yes") : TEXT("no");
		bYes = Is == Value;
	}
	else if (What == TEXT("gate"))
	{
		Is = Why.IsEmpty() ? TEXT("none") : Why;
		bYes = Value == TEXT("none") ? Why.IsEmpty() : Why.Contains(Wanted);
	}
	else if (What == TEXT("chat"))
	{
		// The chat's newest line says these words (a refusal of an invitation says why, as the book's gate does).
		const TArray<FBSUIChatLine>& Lines = Interface->GetChat().Lines;
		Is = Lines.Num() > 0 ? Lines.Last().Body : FString(TEXT("(no line)"));
		bYes = Lines.Num() > 0 && Is.Contains(Wanted);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildExpect: no such word '%s' (ask, mayjoin, wait, gate, chat)"), *What);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGuildExpect %s %s: yes (%s)"), *What, *Value, *Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildExpect %s %s: NO, it is '%s'"), *What, *Value, *Is);
	}
}

void UBSQuestCheats::BSGuildExpectMembers(const FString& Guild, int32 Count)
{
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	const FString Name = Guild.Replace(TEXT("_"), TEXT(" "));
	if (Interface)
	{
		for (const FBSUIGuildRow& Row : Interface->GetModel().GuildRows)
		{
			if (Row.Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				if (Row.Members == Count)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSGuildExpectMembers %s %d: yes"), *Name, Count);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSGuildExpectMembers %s %d: NO, the book shows %d"), *Name, Count, Row.Members);
				}
				return;
			}
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSGuildExpectMembers %s %d: NO, the book shows no such guild (is it open?)"), *Name, Count);
}

void UBSQuestCheats::BSGuildRejoinSeconds(float Seconds)
{
	if (UBSQuestSubsystem* Quests = GetQuests())
	{
		Quests->SetGuildRejoinOverride(Seconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSGuildRejoinSeconds: the wait after a leave is %s in this session"),
			Seconds >= 0.f ? *FString::Printf(TEXT("%.0f s"), Seconds) : TEXT("the settings' again"));
	}
}

void UBSQuestCheats::BSGuildPress(const FString& What, const FString& Value)
{
	UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Interface || !Interface->GetModel().bGuildOpen)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildPress %s %s: NO, the guild book's window is not open"), *What, *Value);
		return;
	}
	const FString Words = Value.Replace(TEXT("_"), TEXT(" "));
	bool bDone = true;
	if (What == TEXT("pick"))
	{
		const TArray<FBSUIGuildRow>& Rows = Interface->GetModel().GuildRows;
		const int32 Row = Rows.IndexOfByPredicate([&Words](const FBSUIGuildRow& Each) { return Each.Name.Equals(Words, ESearchCase::IgnoreCase); });
		bDone = Row != INDEX_NONE;
		if (bDone)
		{
			Interface->SelectGuild(Row);
		}
	}
	else if (What == TEXT("type"))
	{
		Interface->SetGuildNameFocus(true);
		for (const TCHAR Character : Words)
		{
			Interface->TypeGuildName(Character);
		}
	}
	else if (What == TEXT("join"))
	{
		bDone = Interface->JoinGuild();
	}
	else if (What == TEXT("found"))
	{
		bDone = Interface->FoundGuild();
	}
	else if (What == TEXT("leave"))
	{
		bDone = Interface->LeaveGuild();
	}
	else if (What == TEXT("switch"))
	{
		bDone = Interface->SwitchGuild();
	}
	else if (What == TEXT("close"))
	{
		Interface->CloseGuild();
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildPress: no such word '%s' (pick, type, join, found, leave, switch, close)"), *What);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGuildPress %s %s: %s%s"), *What, *Value, bDone ? TEXT("done") : TEXT("nothing done"),
		Interface->GetModel().GuildError.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (the book says: %s)"), *Interface->GetModel().GuildError));
}

void UBSQuestCheats::BSGuildBookButton()
{
	UBSQuestSubsystem* Quests = GetQuests();
	UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	FBSQuestDialog Dialog;
	if (!Quests || !Interface || !Quests->GetDialog(Dialog) || Dialog.Kind == EBSQuestDialogKind::None)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildBookButton: NO, no window of a person is open"));
		return;
	}
	if (!Interface->OffersGuildBook(Dialog.NpcId))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildBookButton: NO, %s's window has no guild book"), *Dialog.NpcId.ToString());
		return;
	}
	// The button as the window draws it (SBSHudQuests.cpp: the full width, 44 to 8 pixels over the foot's buttons, which
	// stand 68 pixels over the window's foot), clicked through Slate as a player clicks it: BSUIExpect guild open after it
	// tells whether it was there and did open the book.
	const FVector2f Size = Interface->GetModel().QuestWindowSize;
	APlayerController* Controller = GetPlayerController();
	if (Size.Y <= 120.f || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildBookButton: NO, %s's window is not drawn yet"), *Dialog.NpcId.ToString());
		return;
	}
	const float ShareY = (Size.Y - 68.f - 26.f) / Size.Y;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGuildBookButton: %s's window offers the book; its button clicked at 0.5, %.3f of the window"), *Dialog.NpcId.ToString(), ShareY);
	Controller->ConsoleCommand(FString::Printf(TEXT("BSUIClick quest 0.5 %.4f"), ShareY));
}

void UBSQuestCheats::BSQuestExpectStepSaid(FName Npc, const FString& Quest, FName Objective)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	const FName Id = QuestId(Quest);
	const FBSQuestSpec* Spec = Quests ? Quests->GetData().Find(Id) : nullptr;
	const FName Person = Npc.ToString().StartsWith(TEXT("npc_")) ? Npc : FName(*(TEXT("npc_") + Npc.ToString()));
	FBSNpcSpec Who;
	const FBSQuestObjectiveSpec* Step = nullptr;
	if (Spec)
	{
		for (const FBSQuestStepSpec& Each : Spec->Steps)
		{
			for (const FBSQuestObjectiveSpec& Candidate : Each.Objectives)
			{
				if (Candidate.Id == Objective)
				{
					Step = &Candidate;
				}
			}
		}
	}
	if (!Spec || !Step || Step->Say.IsEmpty() || !People || !Chat || !People->GetNpcSpec(Person, Who))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectStepSaid %s %s %s: NO, no such person, quest or objective with a line"), *Person.ToString(), *Id.ToString(), *Objective.ToString());
		return;
	}
	// Her lines in the Say channel since the check before (the same count as BSQuestExpectSaid's). A long line is said
	// in parts: the parts of this talk are put together in order and must make the design's whole line (the judge's
	// read of 3 Dec: an end alone, with its beginning missing, is no match). Her newest single line may match too.
	const TArray<FBSChatMessage>& History = Chat->GetHistory();
	const FBSChatMessage* Last = nullptr;
	FString Together;
	for (int32 Index = 0; Index < History.Num(); ++Index)
	{
		if (History[Index].Id > SaidSeenId && History[Index].Sender.Name == Who.Name && History[Index].Channel == EBSChatChannel::Say)
		{
			Last = &History[Index];
			Together += (Together.IsEmpty() ? TEXT("") : TEXT(" ")) + History[Index].Text;
		}
	}
	SaidSeenId = History.Num() > 0 ? FMath::Max(SaidSeenId, History.Last().Id) : SaidSeenId;
	const FString Said = Last ? Last->Text : FString();
	bool bRight = Last && SameWords(Said, Step->Say);
	if (Last && !bRight)
	{
		// The parts: from each of her lines of this talk on, the rest together (lines of an earlier greeting come first).
		FString Tail = Together;
		while (!bRight && !Tail.IsEmpty())
		{
			bRight = SameWords(Tail, Step->Say);
			int32 Cut = INDEX_NONE;
			if (!bRight && !Tail.FindChar(TEXT(' '), Cut))
			{
				break;
			}
			Tail = bRight ? Tail : Tail.Mid(Cut + 1);
		}
	}
	if (bRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestExpectStepSaid %s %s %s: yes; %s said '%s'"), *Person.ToString(), *Id.ToString(), *Objective.ToString(), *Who.Name, *ShortWords(Said));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectStepSaid %s %s %s: NO, %s's last line since the check before is '%s', the step's is '%s'"), *Person.ToString(), *Id.ToString(),
			*Objective.ToString(), *Who.Name, Last ? *ShortWords(Said) : TEXT("(nothing)"), *ShortWords(Step->Say));
	}
}

void UBSQuestCheats::BSGuildInvite()
{
	UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	const bool bAsked = AI && AI->GuildInviteNow();
	if (bAsked)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGuildInvite: a guild's invitation waits for /accept guild"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGuildInvite: NO, no AI player of a guild is online to ask"));
	}
}

// ------------------------------------------------------------------------------------------------ the notice boards (board-001)

void UBSQuestCheats::BSBoardStatus(FName Board)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardSpec* Spec = Quests ? Quests->GetData().FindBoard(Board) : nullptr;
	const FBSBoardState* State = Quests ? Quests->GetBoardState(Board) : nullptr;
	if (!Spec || !State)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardStatus %s: no such board, or nothing pinned on it yet"), *Board.ToString());
		return;
	}
	const int32 Taken = State->Offers.FilterByPredicate([](const FBSBoardNotice& Notice) { return Notice.bTaken; }).Num();
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardStatus %s: %d places, %d taken, %d made, %d handed in"), *Board.ToString(), State->Offers.Num(), Taken, State->Made, State->HandedIn);
	for (int32 Index = 0; Index < State->Offers.Num(); ++Index)
	{
		const FBSBoardNotice& Notice = State->Offers[Index];
		const FBSBoardTaskSpec* Task = Quests->GetData().FindBoardTask(*Spec, Notice.Task);
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardStatus %s #%d: %s %s x%d, report to %s, %d experience, %d silver%s%s (level %d)%s"), *Board.ToString(), Index + 1,
			Task ? *Task->Kind.ToString() : TEXT("?"), *Notice.Task.ToString(), Notice.Count, *Notice.Reporter.ToString(), Notice.Experience, Notice.Silver,
			Notice.Accessory.IsNone() ? TEXT("") : TEXT(", "), Notice.Accessory.IsNone() ? TEXT("") : *Notice.Accessory.ToString(), Notice.Level,
			Notice.bTaken ? *FString::Printf(TEXT(", TAKEN: %s"), Spec->QuestIds.IsValidIndex(Index) ? *Spec->QuestIds[Index].ToString() : TEXT("?")) : TEXT(", free"));
	}
}

namespace
{
	/** One notice in one line, every number of it. */
	/** bNumbers: with its number (online, where the server gives it; single player's are not saved, and come back 0). */
	FString DescribeNotice(const FBSBoardNotice& Each, bool bNumbers = false)
	{
		return FString::Printf(TEXT("%s x%d to %s, level %d, %d xp, %d silver, %s, thanks %d%s%s"), *Each.Task.ToString(), Each.Count, *Each.Reporter.ToString(), Each.Level,
			Each.Experience, Each.Silver, *Each.Accessory.ToString(), Each.Thanks, Each.bTaken ? TEXT(", taken") : TEXT(""),
			bNumbers ? *FString::Printf(TEXT(", number %d"), Each.Number) : TEXT(""));
	}

	/** A board's state in one line, every number of it: what a save must give back. With the quests: each taken notice's
	 *  count and its quest's state too. */
	FString DescribeBoard(const FBSBoardState& State, const UBSQuestSubsystem* Quests = nullptr, const FBSBoardSpec* Spec = nullptr)
	{
		TArray<FString> Offers;
		for (int32 Place = 0; Place < State.Offers.Num(); ++Place)
		{
			const FBSBoardNotice& Each = State.Offers[Place];
			FString One = DescribeNotice(Each, Quests && FBSNet::IsJoinedClient(Quests->GetWorld()));
			if (Each.bTaken && Quests && Spec && Spec->QuestIds.IsValidIndex(Place))
			{
				FBSQuestLogEntry Entry;
				const FName QuestId = Spec->QuestIds[Place];
				One += Quests->GetQuest(QuestId, Entry) && Entry.Objectives.Num() > 0
					? FString::Printf(TEXT(", %s %d/%d, state %d"), *QuestId.ToString(), Entry.Objectives[0].Count, Entry.Objectives[0].Needed, static_cast<int32>(Entry.State))
					: FString::Printf(TEXT(", %s NOT in the log"), *QuestId.ToString());
			}
			Offers.Add(One);
		}
		TArray<FString> Recent;
		for (const FName& Npc : State.Recent)
		{
			Recent.Add(Npc.ToString());
		}
		return FString::Printf(TEXT("made %d, handed in %d; places: %s; last thanked: %s"), State.Made, State.HandedIn, *FString::Join(Offers, TEXT(" | ")),
			*FString::Join(Recent, TEXT(", ")));
	}

	TMap<FName, FString> RememberedBoards;
	TMap<FName, TArray<FBSBoardNotice>> RememberedPlaces;

	/** The taken notice a test means (BSBoardWork's Which), and its board and place. */
	bool FindTakenNotice(const UBSQuestSubsystem* Quests, FName Which, const FBSBoardSpec*& OutBoard, int32& OutPlace)
	{
		const FString Word = Which.IsNone() ? FString() : Which.ToString();
		const int32 WantedPlace = Word.IsNumeric() ? FCString::Atoi(*Word) - 1 : INDEX_NONE;
		for (const FBSBoardSpec& Board : Quests->GetData().Boards)
		{
			const FBSBoardState* State = Quests->GetBoardState(Board.Id);
			for (int32 Place = 0; State && Place < State->Offers.Num(); ++Place)
			{
				const FBSBoardNotice& Notice = State->Offers[Place];
				const FBSBoardTaskSpec* Task = Notice.bTaken ? Quests->GetData().FindBoardTask(Board, Notice.Task) : nullptr;
				if (!Task || !Board.QuestIds.IsValidIndex(Place))
				{
					continue;
				}
				const bool bReady = Quests->GetQuestState(Board.QuestIds[Place]) == EBSQuestState::ReadyToTurnIn;
				if (Word.IsEmpty() || (WantedPlace != INDEX_NONE && WantedPlace == Place) || Task->Kind == Which || (Word == TEXT("ready") && bReady))
				{
					OutBoard = &Board;
					OutPlace = Place;
					return true;
				}
			}
		}
		return false;
	}
}

void UBSQuestCheats::BSBoardRemember(FName Board)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardState* State = Quests ? Quests->GetBoardState(Board) : nullptr;
	if (!State)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardRemember %s: no such board, or nothing pinned on it yet"), *Board.ToString());
		return;
	}
	RememberedBoards.Add(Board, DescribeBoard(*State, Quests, Quests->GetData().FindBoard(Board)));
	RememberedPlaces.Add(Board, State->Offers);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardRemember %s: %s"), *Board.ToString(), *RememberedBoards[Board]);
}

void UBSQuestCheats::BSBoardExpectSame(FName Board)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardState* State = Quests ? Quests->GetBoardState(Board) : nullptr;
	const FString* Kept = RememberedBoards.Find(Board);
	const FString Now = State ? DescribeBoard(*State, Quests, Quests->GetData().FindBoard(Board)) : FString(TEXT("no board"));
	if (Kept && *Kept == Now)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectSame %s: yes, as kept: %s"), *Board.ToString(), *Now);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectSame %s: NO; kept: %s; now: %s"), *Board.ToString(), Kept ? **Kept : TEXT("nothing"), *Now);
	}
}

void UBSQuestCheats::BSBoardExpectNotice(FName Board, int32 Wanted)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const bool bHas = Quests && Quests->BoardHasNoticeFor(Board);
	if (bHas == (Wanted != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectNotice %s %d: yes, the board %s for the hero"), *Board.ToString(), Wanted, bHas ? TEXT("has a notice") : TEXT("has no notice"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectNotice %s %d: NO, the board %s for the hero"), *Board.ToString(), Wanted, bHas ? TEXT("has a notice") : TEXT("has no notice"));
	}
}

void UBSQuestCheats::BSBoardTake(FName Kind)
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests || !Quests->IsBoardOpen())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardTake %s: NO, no board is open"), *Kind.ToString());
		return;
	}
	TArray<FBSBoardNoticeView> Notices;
	Quests->GetBoardNotices(Notices);
	// (Kind "1" to "3" on a joined client: the notice in that place, whatever its kind; online-h.)
	const int32 Place = !FBSNet::IsJoinedClient(Quests->GetWorld()) ? INDEX_NONE : Kind == TEXT("1") ? 0 : Kind == TEXT("2") ? 1 : Kind == TEXT("3") ? 2 : INDEX_NONE;
	for (const FBSBoardNoticeView& Notice : Notices)
	{
		if ((Place == INDEX_NONE ? Notice.Kind == Kind : Notice.Place == Place) && !Notice.bTaken)
		{
			const bool bOk = Quests->TakeBoardNotice(Notice.Place);
			UE_LOG(LogBrokenSky, Display, TEXT("BSBoardTake %s: notice %d, \"%s\" (%s), to %s: %s"), *Kind.ToString(), Notice.Place + 1, *Notice.Title,
				*Notice.Line, *Notice.Reporter.ToString(), bOk ? TEXT("taken") : TEXT("NOT taken"));
			if (!bOk)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSBoardTake %s: NO, the board would not give its notice"), *Kind.ToString());
			}
			return;
		}
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSBoardTake %s: NO, the open board has no free notice of that kind"), *Kind.ToString());
}

void UBSQuestCheats::BSBoardTakeAll(int32 Wanted)
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests || !Quests->IsBoardOpen())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardTakeAll: NO, no board is open"));
		return;
	}
	// (Read as a window draws it first: a joined client asks for what was drawn; online-h.)
	if (FBSNet::IsJoinedClient(Quests->GetWorld()))
	{
		TArray<FBSBoardNoticeView> Notices;
		Quests->GetBoardNotices(Notices);
	}
	const int32 Taken = Quests->TakeAllBoardNotices();
	const bool bOk = Wanted < 0 || Taken == Wanted;
	if (bOk)
	{
		const FBSBoardState* State = Quests->GetBoardState(Quests->GetOpenBoard());
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardTakeAll: %d notices taken; %s"), Taken, State ? *UBSQuestSubsystem::DescribeBoardPlaces(*State) : TEXT("the board has no places"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardTakeAll: NO, %d notices taken, %d wanted"), Taken, Wanted);
	}
}

void UBSQuestCheats::BSBoardAsk(FName Verb, FName Board, int32 Place, FName Task)
{
	UBSQuestSubsystem* Quests = GetQuests();
	FString Said;
	const int32 Asked = Quests ? Quests->CheatAskBoard(Verb, Board, Place, Task, Said) : 0;
	if (Asked == 0)
	{
		// (Every word sends something, or keeps a notice: a test that asked for nothing has gone wrong.)
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardAsk %s %s %d %s: NO, nothing sent: %s"), *Verb.ToString(), *Board.ToString(), Place, *Task.ToString(), *Said);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardAsk %s %s %d %s: %s"), *Verb.ToString(), *Board.ToString(), Place, *Task.ToString(), *Said);
}

void UBSQuestCheats::BSBoardGoto(FName Who, float Distance, FName Which)
{
	UBSQuestSubsystem* Quests = GetQuests();
	UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const FBSBoardSpec* Board = nullptr;
	int32 Place = INDEX_NONE;
	if (!Quests || !People || !FindTakenNotice(Quests, Which, Board, Place))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardGoto %s %s: NO, no such board's notice is taken"), *Who.ToString(), *Which.ToString());
		return;
	}
	const FBSBoardNotice& Notice = Quests->GetBoardState(Board->Id)->Offers[Place];
	const FBSBoardTaskSpec* Task = Quests->GetData().FindBoardTask(*Board, Notice.Task);
	const FName NpcId = Who == FName(TEXT("target")) ? (Task ? Task->Target : NAME_None) : Notice.Reporter;
	const bool bOk = !NpcId.IsNone() && People->PutPlayerAt(NpcId, Distance);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardGoto %s %s: %s (%s, place %d) %s"), *Who.ToString(), *Which.ToString(), *NpcId.ToString(), *Notice.Task.ToString(), Place + 1,
		bOk ? TEXT("- the hero stands before them") : TEXT("- NOT reached"));
	if (!bOk)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardGoto %s: NO, could not put the hero at %s"), *Who.ToString(), *NpcId.ToString());
	}
}

void UBSQuestCheats::BSBoardWork(FName Which, int32 Amount)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardSpec* Board = nullptr;
	int32 Place = INDEX_NONE;
	if (!Quests || !FindTakenNotice(Quests, Which, Board, Place))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardWork %s: NO, no such board's notice is taken"), *Which.ToString());
		return;
	}
	const FBSBoardNotice& Notice = Quests->GetBoardState(Board->Id)->Offers[Place];
	const FName QuestId = Board->QuestIds[Place];
	if (Quests->GetQuestState(QuestId) == EBSQuestState::ReadyToTurnIn)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardWork %s: %s %s (place %d) is done already, ready to hand in"), *Which.ToString(), *QuestId.ToString(), *Notice.Task.ToString(), Place + 1);
		return;
	}
	const FBSBoardTaskSpec* Task = Quests->GetData().FindBoardTask(*Board, Notice.Task);
	const bool bCarry = Task && Task->Kind == FName(TEXT("deliver"));
	const bool bOk = bCarry ? Quests->CheatHandOver(QuestId, FName(TEXT("o1"))) : Quests->CheatCount(QuestId, FName(TEXT("o1")), Amount > 0 ? Amount : Notice.Count);
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardWork %s: %s %s x%d (place %d) %s"), *Which.ToString(), *QuestId.ToString(), *Notice.Task.ToString(), bCarry ? 1 : Amount > 0 ? Amount : Notice.Count,
		Place + 1, bOk ? (bCarry ? TEXT("its parcel handed over by the test's hands") : TEXT("counted by the test's hands")) : TEXT("NOT counted"));
	if (!bOk)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardWork %s: NO, %s was not counted (done already, or its parcel is not in the bag)"), *Which.ToString(), *QuestId.ToString());
	}
}

void UBSQuestCheats::BSBoardExpectCount(FName Which, int32 Count)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardSpec* Board = nullptr;
	int32 Place = INDEX_NONE;
	if (!Quests || !FindTakenNotice(Quests, Which, Board, Place))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectCount %s %d: NO, no such board's notice is taken"), *Which.ToString(), Count);
		return;
	}
	FBSQuestLogEntry Entry;
	const int32 Has = Quests->GetQuest(Board->QuestIds[Place], Entry) && Entry.Objectives.Num() > 0 ? Entry.Objectives[0].Count : -1;
	if (Has == Count)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectCount %s %d: yes (%s)"), *Which.ToString(), Count, *Board->QuestIds[Place].ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectCount %s %d: NO, %s has %d"), *Which.ToString(), Count, *Board->QuestIds[Place].ToString(), Has);
	}
}

void UBSQuestCheats::BSBoardWaitTaken(FName Board, int32 Taken, float Most)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Quests || !Keys)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardWaitTaken %s: no quests or no script here"), *Board.ToString());
		return;
	}
	const TWeakObjectPtr<const UBSQuestSubsystem> WeakQuests(Quests);
	auto CountTaken = [WeakQuests, Board]()
	{
		const FBSBoardState* State = WeakQuests.IsValid() ? WeakQuests->GetBoardState(Board) : nullptr;
		return State ? State->Offers.FilterByPredicate([](const FBSBoardNotice& Notice) { return Notice.IsSet() && Notice.bTaken; }).Num() : -1;
	};
	auto There = [WeakQuests, CountTaken, Taken]()
	{
		return !WeakQuests.IsValid() || CountTaken() == Taken;
	};
	Keys->HoldTestUntil(There, 0.01f, FMath::Max(Most, 1.f), FString::Printf(TEXT("%d notices taken on %s"), Taken, *Board.ToString()),
		[Board, Taken, Most, CountTaken]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSBoardWaitTaken %s: NO, not %d taken within %.0f s (%d now; the script went on)"), *Board.ToString(), Taken, Most, CountTaken());
		});
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardWaitTaken %s: waiting for %d taken (%d now)"), *Board.ToString(), Taken, CountTaken());
}

void UBSQuestCheats::BSBoardClickUndrawn(int32 Place, int32 LikePlace)
{
	UBSQuestSubsystem* Quests = GetQuests();
	FString Said;
	const int32 Sent = Quests ? Quests->CheatClickUndrawn(Place - 1, LikePlace - 1, Said) : -1;
	if (Sent == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardClickUndrawn %d %d: yes, %s"), Place, LikePlace, *Said);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardClickUndrawn %d %d: NO, %s"), Place, LikePlace, Quests ? *Said : TEXT("no quests here"));
	}
}

void UBSQuestCheats::BSBoardClickStale(int32 Place)
{
	UBSQuestSubsystem* Quests = GetQuests();
	FString Said;
	if (Quests && Quests->CheatClickStale(Place - 1, Said))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardClickStale %d: yes, %s"), Place, *Said);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardClickStale %d: NO, %s"), Place, Quests ? *Said : TEXT("no quests here"));
	}
}

namespace
{
	/** A hero of this name on this machine (his own or another player's), or none. */
	const ACharacter* SeatTestHero(const UWorld* World, const FString& Name)
	{
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(*It);
			if (Pawn && Pawn->GetIdentity().Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** BSSeatRememberRest: the height of a hero's body in his capsule before he sat (X), and of the place the movement's
	 *  smoothing brings it to (Y), as this machine measured them. */
	TMap<FString, FVector2D> SeatTestRests;

	/** BSSeatRememberRest, for BSSeatExpectFeet: his body's whole place in his capsule, and how high the lower of his toes was
	 *  over the ground under him. */
	struct FSeatTestFeet
	{
		FVector Body = FVector::ZeroVector;
		double Left = 0.0;
		double Right = 0.0;
		double Lower() const { return FMath::Min(Left, Right); }
		double Capsule = 0.0;
	};
	TMap<FString, FSeatTestFeet> SeatTestFeet;
	/** BSSeatWatchRide: the heroes whose looks have not ended yet. */
	TSet<FString> SeatTestWatched;

	/** Measured now: false when there is no ground under him or his toes, or no body with toes. */
	bool SeatTestMeasureFeet(const ACharacter* Hero, FSeatTestFeet& Out)
	{
		const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
		if (!Mesh || Mesh->GetBoneIndex(TEXT("LeftToeBase")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("RightToeBase")) == INDEX_NONE)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BSSeatTestFeet), false, Hero);
		// How high a point is over the ground under it (each toe its own: the lane is not flat).
		auto Over = [Hero, &Params](const FVector& At, double& Height)
		{
			FHitResult Hit;
			if (!Hero->GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 40.0), At - FVector(0.0, 0.0, 300.0), ECC_Pawn, Params))
			{
				return false;
			}
			Height = At.Z - Hit.ImpactPoint.Z;
			return true;
		};
		if (!Over(Mesh->GetBoneLocation(TEXT("LeftToeBase")), Out.Left) || !Over(Mesh->GetBoneLocation(TEXT("RightToeBase")), Out.Right)
			|| !Over(Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight()), Out.Capsule))
		{
			return false;
		}
		Out.Body = Mesh->GetRelativeLocation();
		return true;
	}

	/** The clip the whole body plays now (the last action asked for on its slot) and how far it has run, or none. */
	FString SeatTestPlaying(const ACharacter* Hero, double& OutAt)
	{
		const UAnimInstance* Anim = Hero && Hero->GetMesh() ? Hero->GetMesh()->GetAnimInstance() : nullptr;
		const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		if (!Montage || Montage->SlotAnimTracks.IsEmpty() || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
		{
			return FString();
		}
		OutAt = Anim->Montage_GetPosition(Montage);
		return GetNameSafe(Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference());   // (an action's montage holds its one clip)
	}

	/** His body sits on his mount's own body. */
	bool SeatTestInSaddle(const ACharacter* Hero)
	{
		const UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
		return Mount && Mount->GetState() != EBSMountState::OnFoot && Mount->GetMountMesh() && Hero->GetMesh()->GetAttachParent() == Mount->GetMountMesh();
	}

	const TCHAR* SeatTestClip(const IBSActionAnimator* Anim)
	{
		return Anim->IsActionPlaying(TEXT("SitSeat")) ? TEXT("SitSeat") : Anim->IsActionPlaying(TEXT("SitSeatDown")) ? TEXT("SitSeatDown") : Anim->IsActionPlaying(TEXT("SitSeatUp")) ? TEXT("SitSeatUp") : nullptr;
	}
}

void UBSQuestCheats::BSSeatRememberRest(const FString& Who, int32 Anew)
{
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	if (Anew != 0)
	{
		SeatTestRests.Remove(Name.ToLower());
		SeatTestFeet.Remove(Name.ToLower());
	}
	const ACharacter* Hero = GetWorld() ? SeatTestHero(GetWorld(), Name) : nullptr;
	if (!Hero || !Hero->GetMesh() || Hero->GetMesh()->GetAttachParent() != Hero->GetRootComponent())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatRememberRest %s: NO, no hero of that name on his own feet here"), *Who);
		return;
	}
	const FVector2D Rest(Hero->GetMesh()->GetRelativeLocation().Z, Hero->GetBaseTranslationOffset().Z);
	const FVector2D* First = SeatTestRests.Find(Name.ToLower());
	if (First && (FMath::Abs(First->X - Rest.X) > 0.05 || FMath::Abs(First->Y - Rest.Y) > 0.05))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatRememberRest %s: NO, his body is %.2f cm from his capsule's middle, the smoothing's rest %.2f; at the first measure %.2f and %.2f"), *Who, Rest.X, Rest.Y, First->X, First->Y);
		return;
	}
	SeatTestRests.Add(Name.ToLower(), Rest);
	FSeatTestFeet Feet;
	const bool bFeet = SeatTestMeasureFeet(Hero, Feet);
	if (bFeet && !SeatTestFeet.Contains(Name.ToLower()))
	{
		SeatTestFeet.Add(Name.ToLower(), Feet);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSeatRememberRest %s: his body is %.2f cm from his capsule's middle, the smoothing's rest %.2f%s"), *Who, Rest.X, Rest.Y,
		bFeet ? *FString::Printf(TEXT("; the lower of his toes %.2f cm over the ground, his capsule %.2f"), Feet.Lower(), Feet.Capsule) : TEXT("; his feet could not be measured"));
}

void UBSQuestCheats::BSSeatWatchRide(const FString& Who, float Seconds, FName MountId)
{
	const FString Words = FString::Printf(TEXT("BSSeatWatchRide %s"), *Who);
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const FString Key = Name.ToLower();
	if (!GetWorld() || !SeatTestHero(GetWorld(), Name) || MountId.IsNone() || SeatTestWatched.Contains(Key))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Words, MountId.IsNone() ? TEXT("which mount? (Who Seconds Mount)") : SeatTestWatched.Contains(Key) ? TEXT("he is watched already: that ride has not ended") : TEXT("no hero of that name here"));
		return;
	}
	struct FLooks
	{
		int32 Climb = 0;
		int32 ClimbBare = 0;
		int32 Ride = 0;
		int32 Off = 0;
		int32 Loose = 0;       // (his body did not hang on the mount)
		int32 Other = 0;       // (another mount than the one asked for)
		double Worst = 0.0;
		FVector WorstAt = FVector::ZeroVector;
		FString Clip;
		FString Bare;          // (the first look without it: how far up he was, and what played)
		double ClipFrom = 0.0;
		double ClipTo = 0.0;
		double Asked = 0.0;
		double MountedAt = -1.0;
		TWeakObjectPtr<USkeletalMeshComponent> Posed;    // (the body asked to be posed unseen, and what it was set to before)
		EVisibilityBasedAnimTickOption PosedBefore = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	};
	const TSharedRef<FLooks> Looks = MakeShared<FLooks>();
	Looks->Asked = GetWorld()->GetTimeSeconds();
	SeatTestWatched.Add(Key);
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	// (Once a frame, when every actor and the quests have had their turn: what is drawn. With bs.OldWay.SeatMount 1 every
	// look is a NO: the looks come after the seat's own tick.)
	const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
	*Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda([WeakWorld, Name, Key, Words, Seconds, MountId, Looks, Handle](UWorld* World, ELevelTick, float)
	{
		if (World != WeakWorld.Get() && WeakWorld.IsValid())
		{
			return;   // (another world's frame)
		}
		// (Taken off last of all, and by a copy of the handle: with it goes everything this keeps.)
		const FDelegateHandle Own = *Handle;
		if (!WeakWorld.IsValid())
		{
			SeatTestWatched.Remove(Key);
			FWorldDelegates::OnWorldPostActorTick.Remove(Own);
			return;
		}
		const double Now = World->GetTimeSeconds();
		const ACharacter* Hero = SeatTestHero(World, Name);
		if (USkeletalMeshComponent* Body = Hero ? Hero->GetMesh() : nullptr; Body && !FApp::CanEverRender()
			&& Body->VisibilityBasedAnimTickOption > EVisibilityBasedAnimTickOption::AlwaysTickPose)
		{
			// (A window that draws nothing sees nobody, and another player's body nobody sees is not posed, FBSAnimCost:
			// the one who is watched is posed here as he is where he is seen, until the watch ends.)
			Looks->Posed = Body;
			Looks->PosedBefore = Body->VisibilityBasedAnimTickOption;
			Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
		}
		const UBSMountComponent* Mount = Hero && Hero->GetMesh() ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
		const EBSMountState State = Mount ? Mount->GetState() : EBSMountState::OnFoot;
		const bool bRides = State == EBSMountState::GettingOn || State == EBSMountState::Mounted;
		if (bRides)
		{
			++Looks->Ride;
			Looks->Loose += SeatTestInSaddle(Hero) ? 0 : 1;
			Looks->Other += Mount->GetSpec().Id == MountId ? 0 : 1;
			const FVector Place = Hero->GetMesh()->GetRelativeLocation();
			const double Far = FVector::Dist(Place, Mount->GetSpec().RiderLocation);
			Looks->Off += Far > 0.1 ? 1 : 0;
			if (Far > Looks->Worst)
			{
				Looks->Worst = Far;
				Looks->WorstAt = Place;
			}
		}
		if (State == EBSMountState::GettingOn && Mount->GetSeatAlpha() < 0.75f)
		{
			double At = 0.0;
			const FString Clip = SeatTestPlaying(Hero, At);
			const bool bClimbs = Clip.Contains(TEXT("MountUp"));
			// (It begins a few frames after the call and fades out from 0.79 of the way up; between the two every look must
			// have it, and it must run on. Another's body may be posed less often than every frame.)
			const bool bBack = bClimbs && !Looks->Clip.IsEmpty() && At < Looks->ClipTo - 0.001;
			if (bClimbs)
			{
				Looks->ClipFrom = Looks->Clip.IsEmpty() ? At : Looks->ClipFrom;
				Looks->ClipTo = At;
				Looks->Clip = Clip;
			}
			if (bBack || (!bClimbs && (!Looks->Clip.IsEmpty() || Mount->GetSeatAlpha() > 0.15f)))
			{
				if (Looks->ClimbBare == 0)
				{
					Looks->Bare = FString::Printf(TEXT("; the first at look %d, %.2f of the way up, %s"), Looks->Climb, Mount->GetSeatAlpha(), bBack ? TEXT("it began again") : Clip.IsEmpty() ? TEXT("nothing playing") : *Clip);
				}
				++Looks->ClimbBare;
			}
			++Looks->Climb;
		}
		if (State == EBSMountState::Mounted && Looks->MountedAt < 0.0)
		{
			Looks->MountedAt = Now;
		}
		const bool bRefused = Seconds <= 0.f;
		// (Over a slow line the server's no may come when he has sat up already, 0.7 s after his call: he still has to be off it.)
		const bool bWhole = bRefused ? Looks->Ride > 0 && State == EBSMountState::OnFoot
			: State == EBSMountState::Mounted && Now - Looks->MountedAt >= Seconds;
		if (Hero && !bWhole && (bRides || Looks->Ride == 0 || (bRefused && State != EBSMountState::OnFoot)) && Now - Looks->Asked < 20.0 + Seconds)
		{
			return;
		}
		if (USkeletalMeshComponent* Body = Looks->Posed.Get())
		{
			Body->VisibilityBasedAnimTickOption = Looks->PosedBefore;
		}
		const FString Said = FString::Printf(TEXT("%s%s: %d looks on it (%d on another, %d not hanging on it), %d of them with his body off the rider's place (at most %.1f cm, at %s); %d looks climbing on, %d without the clip (%s from %.2f s to %.2f%s)"),
			*MountId.ToString(), bWhole ? (!bRefused ? TEXT("") : Looks->MountedAt < 0.0 ? TEXT(", and off it again before he sat up") : TEXT(", and off it again after he had sat up")) : TEXT(", NOT to the end asked for"), Looks->Ride, Looks->Other, Looks->Loose, Looks->Off, Looks->Worst, *Looks->WorstAt.ToCompactString(),
			Looks->Climb, Looks->ClimbBare, Looks->Clip.IsEmpty() ? TEXT("never seen") : *Looks->Clip, Looks->ClipFrom, Looks->ClipTo, *Looks->Bare);
		const bool bClip = bRefused || (Looks->Climb > 3 && Looks->ClimbBare == 0 && Looks->ClipTo - Looks->ClipFrom > 0.3);
		if (bWhole && Looks->Off == 0 && Looks->Loose == 0 && Looks->Other == 0 && (bRefused || Looks->Ride > 10) && bClip)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Words, *Said);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Words, *Said);
		}
		SeatTestWatched.Remove(Key);
		FWorldDelegates::OnWorldPostActorTick.Remove(Own);
	});
}

void UBSQuestCheats::BSSeatExpectBody(const FString& Who, float Most)
{
	SeatExpectOnFeet(TEXT("BSSeatExpectBody"), Who, Most, false);
}

void UBSQuestCheats::BSSeatExpectFeet(const FString& Who, float Most)
{
	SeatExpectOnFeet(TEXT("BSSeatExpectFeet"), Who, Most, true);
}

void UBSQuestCheats::SeatExpectOnFeet(const TCHAR* Word, const FString& Who, float Most, bool bFeet)
{
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	const FString Words = FString::Printf(TEXT("%s %s"), Word, *Who);
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const FString Key = Name.ToLower();
	const FSeatTestFeet* Known = SeatTestFeet.Find(Key);
	if (!Keys || !GetWorld() || !Known)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Words, Known ? TEXT("no script here") : TEXT("he was never measured (BSSeatRememberRest)"));
		return;
	}
	const FSeatTestFeet First = *Known;
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	auto Look = [WeakWorld, Name, Key, First, bFeet](FString& Said)
	{
		const ACharacter* Hero = WeakWorld.IsValid() ? SeatTestHero(WeakWorld.Get(), Name) : nullptr;
		if (!Hero || !Hero->GetMesh() || Hero->GetMesh()->GetAttachParent() != Hero->GetRootComponent())
		{
			Said = TEXT("he is not on his own feet here");
			return false;
		}
		if (SeatTestWatched.Contains(Key))
		{
			Said = TEXT("the looks at his ride (BSSeatWatchRide) have not ended");
			return false;
		}
		const FVector Moved = Hero->GetMesh()->GetRelativeLocation() - First.Body;
		Said = FString::Printf(TEXT("his body %.2f cm from where it was before he sat (%s)"), Moved.Size(), *Moved.ToCompactString());
		const bool bBody = Moved.GetAbsMax() < 0.05;
		if (!bFeet)
		{
			// (Wherever the mount set him down: the edge of a step has no one ground to measure his feet on.)
			const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
			const bool bOwn = Hero->IsLocallyControlled();
			const float Floor = Move->CurrentFloor.GetDistanceToFloor();
			Said += Move->MovementMode != MOVE_Walking ? FString(TEXT(", and he does not walk")) : bOwn ? FString::Printf(TEXT(", his capsule %.2f over its floor%s"), Floor, Move->CurrentFloor.IsWalkableFloor() ? TEXT("") : TEXT(" (no floor)")) : FString(TEXT(", walking"));
			return bBody && Move->MovementMode == MOVE_Walking && (!bOwn || (Move->CurrentFloor.IsWalkableFloor() && Floor < 3.f));
		}
		FSeatTestFeet Feet;
		if (!SeatTestMeasureFeet(Hero, Feet))
		{
			Said += TEXT(", and there is no ground under him");
			return false;
		}
		Said += FString::Printf(TEXT(", his toes %.2f and %.2f cm over the ground (%.2f and %.2f then), his capsule %.2f (%.2f then)"),
			Feet.Left, Feet.Right, First.Left, First.Right, Feet.Capsule, First.Capsule);
		return bBody && FMath::Abs(Feet.Lower() - First.Lower()) < 1.0 && FMath::Abs(Feet.Left - First.Left) < 2.0 && FMath::Abs(Feet.Right - First.Right) < 2.0 && FMath::Abs(Feet.Capsule) < 3.0;
	};
	// (And he stays so: a look that is right for one frame of a body still moving says nothing.)
	const TSharedRef<double> RightSince = MakeShared<double>(-1.0);
	Keys->HoldTestUntil([Look, Words, WeakWorld, RightSince]()
		{
			FString Said;
			if (!Look(Said))
			{
				*RightSince = -1.0;
				return false;
			}
			const double Now = WeakWorld->GetTimeSeconds();
			if (*RightSince < 0.0)
			{
				*RightSince = Now;
			}
			if (Now - *RightSince < 0.3)
			{
				return false;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Words, *Said);
			return true;
		}, 0.01f, FMath::Max(Most, 1.f), FString::Printf(TEXT("%s on his feet"), *Name),
		[Look, Words, Most]()
		{
			FString Said;
			Look(Said);
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO within %.0f s, %s (the script went on)"), *Words, Most, *Said);
		});
}

void UBSQuestCheats::BSSeatExpectSitDown(const FString& Who, float Most)
{
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	const FString Words = FString::Printf(TEXT("BSSeatExpectSitDown %s"), *Who);
	if (!Keys || !GetWorld())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, no script here"), *Words);
		return;
	}
	struct FLooks
	{
		int32 Down = 0;
		int32 DownBare = 0;
		int32 Loop = 0;
		int32 LoopBare = 0;
		double BareSince = 0.0;
		double LongestBare = 0.0;
		double SeatedSince = 0.0;
	};
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	const TSharedRef<FLooks> Looks = MakeShared<FLooks>();
	auto Said = [Looks]()
	{
		return FString::Printf(TEXT("%d looks sitting down (%d without its clip), %d seated (%d without the loop), the longest gap %.2f s"), Looks->Down, Looks->DownBare, Looks->Loop, Looks->LoopBare, Looks->LongestBare);
	};
	Keys->HoldTestUntil([WeakWorld, Name, Words, Looks, Said]()
		{
			const ACharacter* Hero = WeakWorld.IsValid() ? SeatTestHero(WeakWorld.Get(), Name) : nullptr;
			const IBSActionAnimator* Anim = Hero && Hero->GetMesh() ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
			const UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(Hero);
			if (!Anim || !Seen)
			{
				return false;   // (he has not sat yet)
			}
			const double Now = WeakWorld->GetTimeSeconds();
			const FString Phase = Seen->ShownWord();
			const bool bDown = Phase == TEXT("sitting down");
			const bool bLoop = Phase == TEXT("seated");
			if (!bDown && !bLoop)
			{
				return false;
			}
			const bool bPlays = Anim->IsActionPlaying(bDown ? FName(TEXT("SitSeatDown")) : FName(TEXT("SitSeat")));
			++(bDown ? Looks->Down : Looks->Loop);
			if (bPlays)
			{
				Looks->BareSince = 0.0;
			}
			else
			{
				++(bDown ? Looks->DownBare : Looks->LoopBare);
				Looks->BareSince = Looks->BareSince > 0.0 ? Looks->BareSince : Now;
				Looks->LongestBare = FMath::Max(Looks->LongestBare, Now - Looks->BareSince);
			}
			if (bDown)
			{
				return false;
			}
			Looks->SeatedSince = Looks->SeatedSince > 0.0 ? Looks->SeatedSince : Now;
			if (Now - Looks->SeatedSince < 1.0)
			{
				return false;
			}
			if (Looks->Down > 0 && Looks->LongestBare <= 0.1)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Words, *Said());
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Words, *Said());
			}
			return true;
		}, 0.001f, FMath::Max(Most, 1.f), FString::Printf(TEXT("%s sitting down"), *Name),
		[Words, Said]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the looks did not end: %s"), *Words, *Said());
		});
}

void UBSQuestCheats::BSSeatExpectTaken(const FString& Who, const FString& Phase, float Seconds)
{
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	const FString Words = FString::Printf(TEXT("BSSeatExpectTaken %s %s"), *Who, *Phase);
	if (!Keys || !GetWorld())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, no script here"), *Words);
		return;
	}
	struct FLooks
	{
		FString Last = TEXT("no seat");
		FString LastClip = TEXT("no seat clip");
		int32 Before = 0;
		int32 InSaddle = 0;
		double LastAt = 0.0;
		double Since = 0.0;
	};
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const FString Want = Phase.Replace(TEXT("_"), TEXT(" "));
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	const TSharedRef<FLooks> Looks = MakeShared<FLooks>();
	Keys->HoldTestUntil([WeakWorld, Name, Want, Words, Seconds, Looks]()
		{
			const ACharacter* Hero = WeakWorld.IsValid() ? SeatTestHero(WeakWorld.Get(), Name) : nullptr;
			const IBSActionAnimator* Anim = Hero && Hero->GetMesh() ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
			const UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(Hero);
			if (!Anim || !Seen)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, no hero with a seat and a body to look at"), *Words);
				return true;
			}
			const TCHAR* Playing = SeatTestClip(Anim);
			const double Now = WeakWorld->GetTimeSeconds();
			if (!SeatTestInSaddle(Hero))
			{
				if (Looks->InSaddle > 0)
				{
					UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, off the mount again after %d looks"), *Words, Looks->InSaddle);
					return true;
				}
				// (The word that he is off the seat may come a moment before the mount: the phase that counts is the last
				// one he was shown on the seat in, and the mount has to follow it at once.)
				const FString Phase = Seen->ShownWord();
				if (Phase == TEXT("sitting down") || Phase == TEXT("seated") || Phase == TEXT("getting up"))
				{
					Looks->Last = Phase;
					Looks->LastAt = Now;
					Looks->LastClip = Playing ? Playing : TEXT("no seat clip");
				}
				++Looks->Before;
				return false;
			}
			if (Looks->InSaddle++ == 0)
			{
				Looks->Since = Now;
				if (Looks->Last != Want || Now - Looks->LastAt > 1.0)
				{
					UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, he was shown %s (%s) last, %.2f s before the mount took him"), *Words, *Looks->Last, *Looks->LastClip, Now - Looks->LastAt);
					return true;
				}
				return false;
			}
			if (Playing)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s in the saddle at look %d, %.2f s after the mount"), *Words, Playing, Looks->InSaddle, Now - Looks->Since);
				return true;
			}
			if (Now - Looks->Since < Seconds)
			{
				return false;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, shown %s (%s) until %.2f s before the mount took him (%d looks), then no seat clip on his body in the saddle in %d looks over %.1f s"), *Words, *Looks->Last, *Looks->LastClip,
				Looks->Since - Looks->LastAt, Looks->Before, Looks->InSaddle - 1, Now - Looks->Since);
			return true;
		}, 0.001f, Seconds + 10.f, FString::Printf(TEXT("%s taken by a mount"), *Name),
		[Words, Looks]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, the looks did not end (%d before a mount, %d in the saddle)"), *Words, Looks->Before, Looks->InSaddle);
		});
}

void UBSQuestCheats::BSSeatExpectPhase(FName Phase, float Most, FName MountId)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	const FString Words = FString::Printf(TEXT("BSSeatExpectPhase %s"), *Phase.ToString());
	const bool bAsked = Phase == TEXT("asked");
	const EBSSeatPhase Wanted = Phase == TEXT("walking") ? EBSSeatPhase::Walking : bAsked || Phase == TEXT("easing") ? EBSSeatPhase::Easing : Phase == TEXT("down") ? EBSSeatPhase::GoingDown
		: Phase == TEXT("seated") ? EBSSeatPhase::Seated : Phase == TEXT("rising") ? EBSSeatPhase::Rising : EBSSeatPhase::None;
	if (!Quests || !Keys || Wanted == EBSSeatPhase::None)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), *Words, Wanted == EBSSeatPhase::None ? TEXT("no such phase") : TEXT("no quests or no script here"));
		return;
	}
	const TWeakObjectPtr<const UBSQuestSubsystem> WeakQuests(Quests);
	const TWeakObjectPtr<APlayerController> WeakController(GetPlayerController());
	Keys->HoldTestUntil([WeakQuests, WeakController, Wanted, bAsked, MountId, Words]()
		{
			if (!WeakQuests.IsValid() || !WeakController.IsValid() || WeakQuests->GetPlayerSeatPhase() != Wanted || (bAsked && !WeakQuests->IsPlayerSeatAwaited()))
			{
				return false;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes%s"), *Words, MountId.IsNone() ? TEXT("") : *FString::Printf(TEXT(", and he calls %s now"), *MountId.ToString()));
			if (!MountId.IsNone())
			{
				WeakController->ConsoleCommand(FString::Printf(TEXT("BSMount %s"), *MountId.ToString()));
			}
			return true;
		}, 0.01f, FMath::Max(Most, 1.f), Words,
		[Words, Most]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, not within %.0f s (the script went on)"), *Words, Most);
		});
}

void UBSQuestCheats::BSSeatExpectClip(const FString& Who, FName Clip, float Most)
{
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Keys || !GetWorld())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatExpectClip %s %s: NO, no script here"), *Who, *Clip.ToString());
		return;
	}
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	const FString Words = FString::Printf(TEXT("BSSeatExpectClip %s %s"), *Who, *Clip.ToString());
	Keys->HoldTestUntil([WeakWorld, Name, Clip, Words]()
		{
			const ACharacter* Hero = WeakWorld.IsValid() ? SeatTestHero(WeakWorld.Get(), Name) : nullptr;
			const IBSActionAnimator* Anim = Hero && Hero->GetMesh() ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
			if (!Anim || !Anim->IsActionPlaying(Clip))
			{
				return false;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, the clip plays on his body now"), *Words);
			return true;
		}, 0.01f, FMath::Max(Most, 1.f), Words,
		[Words, Most]()
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, not seen playing within %.0f s (the script went on)"), *Words, Most);
		});
}

void UBSQuestCheats::BSSeatExpectSeen(const FString& Who, FName Seat, FName How, float Most, float Lift)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(GetPlayerController());
	if (!Quests || !Keys || !GetWorld())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatExpectSeen %s %s: NO, no quests or no script here"), *Who, *Seat.ToString());
		return;
	}
	const FString Name = Who.Replace(TEXT("_"), TEXT(" "));
	const bool bWantGone = Seat == TEXT("gone");
	const bool bWantMounted = Seat == TEXT("mounted");
	const bool bWantSeated = !bWantGone && !bWantMounted && Seat != TEXT("none");
	const TWeakObjectPtr<const UBSQuestSubsystem> WeakQuests(Quests);
	const TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
	auto WayWord = [](EBSSeatShownWay Way)
	{
		return Way == EBSSeatShownWay::Down ? TEXT("down") : Way == EBSSeatShownWay::Loop ? TEXT("loop") : Way == EBSSeatShownWay::Rise ? TEXT("rise") : Way == EBSSeatShownWay::Stop ? TEXT("stop") : TEXT("none");
	};
	// What this machine shows of him now: true when it is what the script wants; Said: the words of it.
	auto Look = [WeakQuests, WeakWorld, Name, Seat, How, Lift, bWantGone, bWantMounted, bWantSeated, WayWord](FString& Said)
	{
		UWorld* World = WeakWorld.Get();
		if (!World || !WeakQuests.IsValid())
		{
			Said = TEXT("no world here");
			return false;
		}
		const ACharacter* Hero = SeatTestHero(World, Name);
		if (bWantGone || !Hero)
		{
			Said = Hero ? FString::Printf(TEXT("%s is still on this machine"), *Name) : FString::Printf(TEXT("no hero named %s on this machine"), *Name);
			return bWantGone && !Hero;
		}
		const UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(Hero);
		const USkeletalMeshComponent* Mesh = Hero->GetMesh();
		const IBSActionAnimator* Anim = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
		if (!Mesh || !Anim)
		{
			Said = FString::Printf(TEXT("%s has no body or no animation here yet"), *Name);
			return false;
		}
		const FName On = Seen ? Seen->GetShownSeat() : NAME_None;
		const bool bLoop = Anim->IsActionPlaying(TEXT("SitSeat"));
		const bool bSitClip = SeatTestClip(Anim) != nullptr;
		// (Raised from where his body rests on his capsule without a seat.)
		const double Raised = Mesh->GetRelativeLocation().Z - (Seen ? Seen->GetRestOffset().Z : Hero->GetBaseTranslationOffset().Z);
		const FString Began = Seen ? WayWord(Seen->GetBegunWith()) : TEXT("none");
		const FString Ended = Seen ? WayWord(Seen->GetEndedWith()) : TEXT("none");
		const FVector Foot = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
		const bool bInSaddle = SeatTestInSaddle(Hero);
		const FVector2D* Rest = SeatTestRests.Find(Name.ToLower());
		const double FromRest = Rest ? Mesh->GetRelativeLocation().Z - Rest->X : 0.0;
		const double BaseFromRest = Rest ? Hero->GetBaseTranslationOffset().Z - Rest->Y : 0.0;
		if (!bWantSeated)
		{
			// On his feet his body is where this machine measured it before he sat (BSSeatRememberRest), and where the
			// movement's smoothing would bring it; in the saddle it is the mount's to place.
			const FString Body = bInSaddle ? FString(TEXT("his body in a saddle"))
				: FString::Printf(TEXT("his body raised %.1f cm%s"), Raised, Rest ? *FString::Printf(TEXT(" (%.1f cm from its place before he sat, the smoothing's rest %.1f)"), FromRest, BaseFromRest) : TEXT(""));
			Said = FString::Printf(TEXT("%s seen %s, a seat clip %s, %s, the last seat ended with %s"), *Name, On.IsNone() ? TEXT("on no seat") : *FString::Printf(TEXT("on %s"), *On.ToString()),
				bSitClip ? TEXT("playing") : TEXT("not playing"), *Body, *Ended);
			// (A body never measured here proves nothing about its height; and a seat the server still has him on, not shown
			// yet, is a seat: but for the switch that shows no seats, whose whole point that is.)
			const bool bBody = bWantMounted ? bInSaddle : (Rest && Mesh->GetAttachParent() == Hero->GetRootComponent() && FMath::Abs(Raised) < 0.05 && FMath::Abs(FromRest) < 0.05 && FMath::Abs(BaseFromRest) < 0.05);
			const IConsoleVariable* OldWay = IConsoleManager::Get().FindConsoleVariable(TEXT("bs.OldWay.SeatsSeen"));
			const bool bServerOff = !Seen || Seen->GetSeat().IsNone();
			if (!bServerOff)
			{
				Said += FString::Printf(TEXT(", the server has him on %s"), *Seen->GetSeat().ToString());
			}
			return On.IsNone() && !bSitClip && bBody && (bServerOff || (OldWay && OldWay->GetInt() != 0)) && (How.IsNone() || How == FName(*Ended));
		}
		const FBSQuestSeat* Shown = WeakQuests->GetSeats().FindByPredicate([On](const FBSQuestSeat& Each) { return Each.Id == On; });
		if (!Shown || (Shown->Id != Seat && Shown->On != Seat))
		{
			Said = FString::Printf(TEXT("%s seen %s"), *Name, On.IsNone() ? TEXT("on no seat") : *FString::Printf(TEXT("on %s"), *On.ToString()));
			return false;
		}
		const double Off = FVector::Dist2D(Foot, Shown->Stand);
		const double Up = Foot.Z - Shown->Stand.Z;
		// The lift his own client gives him on this seat (UpdateSeat), from this machine's seat and this copy's legs; and,
		// when the script names it, the lift his own machine measured (BSSeatExpectOwnLift there).
		const UBSQuestSettings* Settings = UBSQuestSettings::Get();
		const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
		const double Wanted = (Shown->SeatHeight - Settings->SeatClipHeight * (Pawn ? Pawn->GetStrideScale() : 1.f)) * Settings->SeatFitShare;
		const bool bNamed = Lift > -999.f;
		Said = FString::Printf(TEXT("%s seen on %s, begun with %s, his feet %.0f cm from the seat's point and %.0f cm above it%s, his body raised %.1f cm (his own client's lift there %.1f%s), the seat's loop %s"),
			*Name, *On.ToString(), *Began, Off, Up, Shown->bGrounded ? TEXT("") : TEXT(" (the seat not grounded here)"), Raised, Wanted,
			bNamed ? *FString::Printf(TEXT(", the script's %.1f"), Lift) : TEXT(""), bLoop ? TEXT("playing") : TEXT("not playing"))
			+ (Rest ? FString::Printf(TEXT("; %.1f cm from its place before he sat, the smoothing's rest %.1f"), FromRest, BaseFromRest) : FString());
		// (Against this machine's own measure of him before he sat, when it has one: the mesh and the smoothing's rest each.)
		const bool bMeasured = !Rest || (FMath::Abs(FromRest - Wanted) < 0.5 && FMath::Abs(BaseFromRest - Wanted) < 0.05);
		return bLoop && Shown->bGrounded && Off <= 40.0 && FMath::Abs(Up) <= 30.0 && FMath::Abs(Raised - Wanted) < 0.5 && bMeasured && (!bNamed || FMath::Abs(Raised - Lift) < 0.5)
			&& (How.IsNone() || How == FName(*Began));
	};
	const FString Words = FString::Printf(TEXT("BSSeatExpectSeen %s %s%s"), *Who, *Seat.ToString(), How.IsNone() ? TEXT("") : *FString::Printf(TEXT(" %s"), *How.ToString()));
	auto There = [Look, Words]()
	{
		FString Said;
		if (!Look(Said))
		{
			return false;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), *Words, *Said);
		return true;
	};
	Keys->HoldTestUntil(There, 0.01f, FMath::Max(Most, 1.f), FString::Printf(TEXT("%s seen %s"), *Name, *Seat.ToString()),
		[Look, Words, Most]()
		{
			FString Said;
			Look(Said);
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO within %.0f s: %s (the script went on)"), *Words, Most, *Said);
		});
}

void UBSQuestCheats::BSSeatExpectOwnLift(float Lift)
{
	// His own machine: how far his own client raises his body on the seat he sits on (UpdateSeat), against the script's.
	const UBSQuestSubsystem* Quests = GetQuests();
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Quests || !Hero || !Hero->GetMesh() || !Quests->IsPlayerSeated())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatExpectOwnLift %.1f: NO, his hero is not seated here"), Lift);
		return;
	}
	const double Raised = Hero->GetMesh()->GetRelativeLocation().Z - Hero->GetBaseTranslationOffset().Z;
	if (FMath::Abs(Raised - Lift) < 0.5)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSeatExpectOwnLift %.1f: yes, his own body raised %.1f cm on %s"), Lift, Raised, *Quests->GetPlayerSeat().ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSeatExpectOwnLift %.1f: NO, his own body raised %.1f cm on %s"), Lift, Raised, *Quests->GetPlayerSeat().ToString());
	}
}

void UBSQuestCheats::BSBoardExpectShown(FName Board, int32 Taken)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FBSQuestData* Data = Quests ? &Quests->GetData() : nullptr;
	const FBSBoardSpec* Spec = Data ? Data->FindBoard(Board) : nullptr;
	const FBSBoardState* State = Quests ? Quests->GetBoardState(Board) : nullptr;
	if (!Spec || !State)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectShown %s: NO, no such board, or nothing pinned on it"), *Board.ToString());
		return;
	}
	TArray<FString> Faults;
	TArray<FString> Said;
	int32 Shown = 0, Held = 0;
	for (int32 Place = 0; Place < State->Offers.Num(); ++Place)
	{
		const FBSBoardNotice& Notice = State->Offers[Place];
		const FBSBoardTaskSpec* Task = Notice.IsSet() ? Data->FindBoardTask(*Spec, Notice.Task) : nullptr;
		if (!Task)
		{
			Faults.Add(FString::Printf(TEXT("place %d has no notice"), Place + 1));
			continue;
		}
		++Shown;
		for (int32 Other = Place + 1; Other < State->Offers.Num(); ++Other)
		{
			const FBSBoardTaskSpec* OtherTask = State->Offers[Other].IsSet() ? Data->FindBoardTask(*Spec, State->Offers[Other].Task) : nullptr;
			if (OtherTask && (OtherTask->Id == Task->Id || Quests->BoardTasksMeet(*Task, *OtherTask)))
			{
				Faults.Add(FString::Printf(TEXT("places %d and %d are one task or name the same (%s, %s)"), Place + 1, Other + 1, *Task->Id.ToString(), *OtherTask->Id.ToString()));
			}
			if (State->Offers[Other].IsSet() && State->Offers[Other].Reporter == Notice.Reporter)
			{
				Faults.Add(FString::Printf(TEXT("places %d and %d name the same person to report to (%s)"), Place + 1, Other + 1, *Notice.Reporter.ToString()));
			}
		}
		const FName QuestId = Spec->QuestIds.IsValidIndex(Place) ? Spec->QuestIds[Place] : NAME_None;
		const EBSQuestState QuestState = Quests->GetQuestState(QuestId);
		const FBSBoardNotice* Like = Quests->FindHeldLike(*Spec, *Task, Spec->Id, Place);
		if (Notice.bTaken)
		{
			++Held;
			FBSQuestLogEntry Entry;
			const bool bInLog = Quests->GetQuest(QuestId, Entry);
			const bool bRight = bInLog && (QuestState == EBSQuestState::Active || QuestState == EBSQuestState::ReadyToTurnIn) && Entry.TurnInNpc == Notice.Reporter
				&& Entry.Objectives.Num() == 1 && Entry.Objectives[0].Needed == (Task->Kind == FName(TEXT("deliver")) ? 1 : Notice.Count);
			if (!bRight)
			{
				Faults.Add(FString::Printf(TEXT("place %d is taken and its quest %s is not in the log as the notice says"), Place + 1, *QuestId.ToString()));
			}
			if (Like)
			{
				Faults.Add(FString::Printf(TEXT("place %d (%s) and another notice the hero holds (%s) name the same"), Place + 1, *Task->Id.ToString(), *Like->Task.ToString()));
			}
		}
		else
		{
			if (QuestState != EBSQuestState::Unavailable && QuestState != EBSQuestState::Available)
			{
				Faults.Add(FString::Printf(TEXT("place %d is free and its quest %s is in the log"), Place + 1, *QuestId.ToString()));
			}
			if (Like)
			{
				// Only where the board has nothing else to pin there: then it waits, and the window says so.
				int32 Score = 0;
				const FBSBoardTaskSpec* Other = Quests->CheatChooseBoardTask(*Spec, *State, Place, Score);
				if (Other && Score < UBSQuestSubsystem::LikeHeldScore)
				{
					Faults.Add(FString::Printf(TEXT("place %d (%s) names what a notice the hero holds names (%s), and the board has another task (%s)"), Place + 1,
						*Task->Id.ToString(), *Like->Task.ToString(), *Other->Id.ToString()));
				}
				else
				{
					Said.Add(FString::Printf(TEXT("place %d waits: it names what %s names, and the board has no other task"), Place + 1, *Like->Task.ToString()));
				}
			}
		}
	}
	if (Shown != FBSBoardSpec::Places)
	{
		Faults.Add(FString::Printf(TEXT("%d notices shown, not %d"), Shown, FBSBoardSpec::Places));
	}
	if (Taken >= 0 && Held != Taken)
	{
		Faults.Add(FString::Printf(TEXT("%d taken, not %d"), Held, Taken));
	}
	const FString Line = FString::Printf(TEXT("%d shown, %d taken: %s%s%s"), Shown, Held, *UBSQuestSubsystem::DescribeBoardPlaces(*State), Said.Num() > 0 ? TEXT("; ") : TEXT(""),
		*FString::Join(Said, TEXT("; ")));
	if (Faults.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectShown %s %d: yes, %s"), *Board.ToString(), Taken, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectShown %s %d: NO, %s; %s"), *Board.ToString(), Taken, *FString::Join(Faults, TEXT("; ")), *Line);
	}
}

void UBSQuestCheats::BSBoardExpectOneNew(FName Board)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const FBSBoardSpec* Spec = Quests ? Quests->GetData().FindBoard(Board) : nullptr;
	const FBSBoardState* State = Quests ? Quests->GetBoardState(Board) : nullptr;
	const TArray<FBSBoardNotice>* Kept = RememberedPlaces.Find(Board);
	if (!Spec || !State || !Kept)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectOneNew %s: NO, no such board, or none kept by BSBoardRemember"), *Board.ToString());
		return;
	}
	TArray<FString> Faults;
	TArray<int32> Changed;
	for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
	{
		const bool bNumbers = FBSNet::IsJoinedClient(Quests->GetWorld());
		const FString Was = Kept->IsValidIndex(Place) ? DescribeNotice((*Kept)[Place], bNumbers) : FString();
		const FString Is = State->Offers.IsValidIndex(Place) ? DescribeNotice(State->Offers[Place], bNumbers) : FString();
		if (Was != Is)
		{
			Changed.Add(Place);
		}
	}
	FString Line;
	if (Changed.Num() != 1)
	{
		Faults.Add(FString::Printf(TEXT("%d places changed, not one"), Changed.Num()));
	}
	else if (!Kept->IsValidIndex(Changed[0]) || !State->Offers.IsValidIndex(Changed[0]))
	{
		Faults.Add(FString::Printf(TEXT("place %d is missing before or now"), Changed[0] + 1));
	}
	else
	{
		const int32 Place = Changed[0];
		const FBSBoardNotice& Old = (*Kept)[Place];
		const FBSBoardNotice& New = State->Offers[Place];
		if (!Old.bTaken)
		{
			Faults.Add(FString::Printf(TEXT("place %d changed, and its notice was not taken"), Place + 1));
		}
		if (!New.IsSet() || New.bTaken)
		{
			Faults.Add(FString::Printf(TEXT("place %d has no free notice now"), Place + 1));
		}
		if (FBSNet::IsJoinedClient(Quests->GetWorld()) && (New.Number <= 0 || New.Number == Old.Number))
		{
			// (Online the new notice has a number of its own from the server: never 0, never the one handed in.)
			Faults.Add(FString::Printf(TEXT("place %d's new notice has the number %d (the one handed in: %d)"), Place + 1, New.Number, Old.Number));
		}
		if (New.Task == Old.Task)
		{
			// The same task again only where no other may hang there now.
			FBSBoardState Without = *State;
			int32 Score = 0;
			const FBSBoardTaskSpec* Other = nullptr;
			for (int32 Try = 0; Try < 8 && (!Other || Other->Id == Old.Task); ++Try)
			{
				Other = Quests->CheatChooseBoardTask(*Spec, Without, Place, Score, Try);
			}
			if (Other && Other->Id != Old.Task)
			{
				Faults.Add(FString::Printf(TEXT("place %d has the same task again (%s), and %s might have hung there"), Place + 1, *New.Task.ToString(), *Other->Id.ToString()));
			}
		}
		Line = FString::Printf(TEXT("place %d: %s -> %s"), Place + 1, *Old.Task.ToString(), *New.Task.ToString());
	}
	if (Faults.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectOneNew %s: yes, %s; the other two as they were"), *Board.ToString(), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectOneNew %s: NO, %s; %s; now %s"), *Board.ToString(), *FString::Join(Faults, TEXT("; ")), *Line,
			*UBSQuestSubsystem::DescribeBoardPlaces(*State));
	}
}

void UBSQuestCheats::BSBoardExpectTracker(int32 Wanted, int32 WantedNotices, int32 WantedFolded)
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	TArray<FBSQuestTrackerLine> Lines;
	int32 Folded = 0;
	Quests->GetTrackedLines(Lines, Folded);
	int32 Titles = 0, Notices = 0;
	TArray<FString> Said;
	for (const FBSQuestTrackerLine& Line : Lines)
	{
		if (Line.bIsTitle)
		{
			++Titles;
			Notices += Quests->IsBoardQuest(Line.QuestId) ? 1 : 0;
			Said.Add(FString::Printf(TEXT("%s (%s)"), *Line.Text, *Line.QuestId.ToString()));
		}
	}
	// What the player sees: the tracker as it was drawn (it folds whole quests too when their rows do not fit); every quest
	// of the log is either drawn or folded.
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	const FIntVector Drawn = UI ? UI->GetTrackerDrawn() : FIntVector(-1, -1, -1);
	TArray<FBSQuestLogEntry> Entries;
	Quests->GetQuestLog(Entries);
	const bool bWhole = Drawn.X >= 0 && Drawn.X + Drawn.Z == Entries.Num() && Drawn.X <= Titles && Drawn.Y <= Notices;
	const bool bOk = bWhole && (Wanted < 0 || Drawn.X == Wanted) && (WantedNotices < 0 || Drawn.Y == WantedNotices) && (WantedFolded < 0 || Drawn.Z == WantedFolded);
	const FString Line = FString::Printf(TEXT("drawn: %d quests, %d of them notices, %d folded, of %d in the log; the rule's choice (GetTrackedLines): %d quests, %d notices, %d folded: %s"),
		Drawn.X, Drawn.Y, Drawn.Z, Entries.Num(), Titles, Notices, Folded, *FString::Join(Said, TEXT(", ")));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectTracker %d %d %d: yes, %s"), Wanted, WantedNotices, WantedFolded, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectTracker %d %d %d: NO, %s"), Wanted, WantedNotices, WantedFolded, *Line);
	}
}

void UBSQuestCheats::BSBoardExpectPaid(int32 InRow)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const UBSQuestSubsystem::FBSBoardPaid& Paid = Quests->GetLastBoardPaid();
	if (Paid.QuestId.IsNone())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardExpectPaid: NO, no board's notice has been handed in"));
		return;
	}
	const int64 Gained = Paid.TotalAfter - Paid.TotalBefore;
	const int64 WantedExperience = FMath::RoundToInt32(Paid.OfferedExperience * Paid.QuestFactor);
	const int64 GainedSilver = Paid.SilverAfter - Paid.SilverBefore;
	const int32 GainedAccessories = Paid.AccessoriesAfter - Paid.AccessoriesBefore;
	const bool bExperience = Gained == WantedExperience && Paid.Experience == Paid.OfferedExperience;
	const bool bSilver = GainedSilver == Paid.OfferedSilver && Paid.Silver == Paid.OfferedSilver;
	const bool bAccessory = Paid.Accessory == Paid.OfferedAccessory && GainedAccessories == (Paid.OfferedAccessory.IsNone() ? 0 : 1);
	// In a row of notices taken one at a time (board-001's checks): no kind and no person twice. Not when the hero holds
	// all three and each is replaced by its own kind (InRow 0, board-002).
	const bool bNewKind = InRow == 0 || !BoardKindsPaid.Contains(Paid.Kind);
	const bool bNewPerson = InRow == 0 || !BoardPeoplePaid.Contains(Paid.Reporter);
	BoardKindsPaid.Add(Paid.Kind);
	BoardPeoplePaid.Add(Paid.Reporter);
	const bool bOk = bExperience && bSilver && bAccessory && bNewKind && bNewPerson;
	const FString Line = FString::Printf(TEXT("BSBoardExpectPaid #%d: %s (%s) handed in to %s: experience offered %d, gained %lld (x%.2f worn gear: %lld) %s; silver offered %d, gained %lld %s; accessory offered %s, %d into the bag %s; kind %s, person %s: %s"),
		BoardKindsPaid.Num(), *Paid.Task.ToString(), *Paid.Kind.ToString(), *Paid.Reporter.ToString(), Paid.OfferedExperience, Gained, Paid.QuestFactor, WantedExperience,
		bExperience ? TEXT("right") : TEXT("WRONG"), Paid.OfferedSilver, GainedSilver, bSilver ? TEXT("right") : TEXT("WRONG"),
		Paid.OfferedAccessory.IsNone() ? TEXT("none") : *Paid.OfferedAccessory.ToString(), GainedAccessories, bAccessory ? TEXT("right") : TEXT("WRONG"),
		bNewKind ? TEXT("new") : TEXT("REPEATED"), bNewPerson ? TEXT("new") : TEXT("REPEATED"), bOk ? TEXT("yes") : TEXT("NO"));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
	TArray<FString> Kinds;
	TArray<FString> People;
	for (int32 Index = 0; Index < BoardKindsPaid.Num(); ++Index)
	{
		Kinds.Add(BoardKindsPaid[Index].ToString());
		People.Add(BoardPeoplePaid[Index].ToString());
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardExpectPaid so far: %d notices in a row; kinds [%s]; people [%s]"), BoardKindsPaid.Num(), *FString::Join(Kinds, TEXT(", ")),
		*FString::Join(People, TEXT(", ")));
}

void UBSQuestCheats::BSBoardMarkers(float LimitCm)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const UWorld* World = GetWorld();
	if (!Quests || !UI || !Hero || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSBoardMarkers: no quests, no interface or no hero"));
		return;
	}
	// The level's own boards, found without the game's rule: every model whose mesh is named a notice board.
	struct FModel { FBox Box; FString Mesh; bool bHasBoard = false; };
	TArray<FModel> Models;
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		const UStaticMeshComponent* Component = *It;
		const UStaticMesh* Mesh = Component->GetWorld() == World && Component->IsRegistered() ? Component->GetStaticMesh() : nullptr;
		if (!Mesh || !Mesh->GetName().Contains(TEXT("NoticeBoard")))
		{
			continue;
		}
		if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Component))
		{
			for (int32 Instance = 0; Instance < Many->GetInstanceCount(); ++Instance)
			{
				FTransform ToWorld;
				if (Many->GetInstanceTransform(Instance, ToWorld, true))
				{
					Models.Add(FModel{ Mesh->GetBoundingBox().TransformBy(ToWorld), Mesh->GetName() });
				}
			}
		}
		else if (Component->IsVisible())
		{
			Models.Add(FModel{ Mesh->GetBoundingBox().TransformBy(Component->GetComponentTransform()), Mesh->GetName() });
		}
	}
	const FBSQuestData& Data = Quests->GetData();
	int32 Near = 0, Passed = 0;
	for (const FBSQuestThing& Thing : Quests->GetThingRecords())
	{
		const FBSBoardSpec* Board = Data.FindBoardOfObject(Thing.Id);
		if (!Board)
		{
			continue;
		}
		const FString Key = FString::Printf(TEXT("%s #%d"), *Thing.Id.ToString(), Thing.Point + 1);
		// Which model is this board's: the nearest to where the thing stands (or is to stand).
		FModel* Own = nullptr;
		double OwnApart = 0.0;
		for (FModel& Model : Models)
		{
			const FVector Middle = Model.Box.GetCenter();
			const double Apart = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Thing.Pos.X, Thing.Pos.Y));
			if (!Own || Apart < OwnApart)
			{
				Own = &Model;
				OwnApart = Apart;
			}
		}
		const ABSQuestObject* Actor = Thing.Actor.Get();
		if (!Actor)
		{
			// Too far for a body: only whether a model stands near its point is known. Not a result.
			if (Own && OwnApart < 3000.0)
			{
				Own->bHasBoard = true;
			}
			continue;
		}
		++Near;
		FBSNameplateInfo Plate;
		const bool bNamed = Actor->GetNameplateInfo(Plate);
		const bool bNotice = Quests->BoardHasNoticeFor(Board->Id);
		float Alpha = 0.f;
		int32 Why = 5;
		FBox2f Drawn(ForceInit);
		UI->GetPlateShown(Actor, Alpha, Why, Drawn);
		bool bMapMark = false;
		for (const FBSUIMapMark& Mark : UI->GetModel().Marks)
		{
			bMapMark |= FVector2f::Distance(Mark.World, FVector2f(static_cast<float>(Thing.Pos.X), static_cast<float>(Thing.Pos.Y))) < 150.f && Mark.Name == Board->Name;
		}
		const double Metres = FVector::Dist(Hero->GetActorLocation(), Actor->GetActorLocation()) / 100.0;
		FString Fault;
		double Across = -1.0, OverRoof = 0.0;
		if (!Own || OwnApart > 600.0)
		{
			Fault = TEXT("no board's model stands within 6 m of its name");
		}
		else
		{
			Own->bHasBoard = true;
			const FVector Middle = Own->Box.GetCenter();
			Across = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Plate.WorldLocation.X, Plate.WorldLocation.Y));
			OverRoof = Plate.WorldLocation.Z - Own->Box.Max.Z;
			if (!bNamed)
			{
				Fault = TEXT("it has no name");
			}
			else if (Across > LimitCm)
			{
				Fault = TEXT("its name is off the board's middle");
			}
			else if (OverRoof < 5.0 || OverRoof > 60.0)
			{
				Fault = TEXT("its name is not a little above the roof");
			}
		}
		if (Fault.IsEmpty() && bNotice != !Plate.Marker.IsNone())
		{
			Fault = bNotice ? TEXT("it has a notice for the hero and no \"!\"") : TEXT("it has a \"!\" and no notice for the hero");
		}
		if (Fault.IsEmpty() && bNotice != bMapMark)
		{
			Fault = bNotice ? TEXT("the map has no mark for it") : TEXT("the map marks it and it has no notice");
		}
		// A board that cannot be seen from here is no result of this look: its name's point outside the picture, or the
		// world between the camera and it. Its own model does not count as the world: a name its own board hid was
		// Highcrown's fault.
		bool bInView = true;
		if (Fault.IsEmpty() && Alpha < 0.5f)
		{
			int32 Wide = 0, High = 0;
			Controller->GetViewportSize(Wide, High);
			FVector2D Pixel;
			const bool bInPicture = Controller->ProjectWorldLocationToScreen(Plate.WorldLocation, Pixel, false) && Pixel.X > 0.0 && Pixel.Y > 0.0 && Pixel.X < Wide && Pixel.Y < High;
			FVector Eye;
			FRotator Facing;
			Controller->GetPlayerViewPoint(Eye, Facing);
			FCollisionQueryParams Query(SCENE_QUERY_STAT(BSBoardMarkers), true);
			Query.AddIgnoredActor(Hero);
			Query.AddIgnoredActor(Actor);
			if (const UPrimitiveComponent* OwnModel = Plate.OwnModel.Get())
			{
				Query.AddIgnoredComponent(OwnModel);
			}
			FHitResult Hit;
			const bool bBehind = World->LineTraceSingleByChannel(Hit, Eye, Plate.WorldLocation, ECC_Visibility, Query);
			bInView = bInPicture && !bBehind;
			if (!bInView)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSBoardMarkers: not in view %s (%s) from %.1f m: %s. No result of this look"), *Key, *Board->Name, Metres,
					!bInPicture ? TEXT("its name's point is outside the picture") : *FString::Printf(TEXT("%s stands between the camera and it"), *GetNameSafe(Hit.GetActor())));
				continue;
			}
		}
		if (Fault.IsEmpty() && Alpha < 0.5f)
		{
			static const TCHAR* Words[] = { TEXT("it is fading in"), TEXT("a speech bubble lies over it"), TEXT("the place's title lies over it"), TEXT("nearer names lie over it"),
				TEXT("the world hides it"), TEXT("it has no plate in the picture"), TEXT("it lies over the player's hero"), TEXT("an open window lies over it") };
			Fault = FString::Printf(TEXT("its name is not drawn: %s"), Words[FMath::Clamp(Why, 0, 7)]);
		}
		const bool bPass = Fault.IsEmpty();
		Passed += bPass ? 1 : 0;
		bool& bEver = BoardMarkerResults.FindOrAdd(Key, true);
		bEver = bEver && bPass;
		UE_LOG(LogBrokenSky, Display, TEXT("BSBoardMarkers: %s %s (%s, %s) from %.1f m: the name hangs %.0f cm off the middle of its model %s and %.0f cm over its roof; the thing stands %.0f cm from the design's point; \"!\" %s, drawn %.0f percent, the map's mark %s: %s%s"),
			bPass ? TEXT("PASS") : TEXT("FAIL"), *Key, *Board->Id.ToString(), *Board->Name, Metres, Across, Own ? *Own->Mesh : TEXT("(none)"), OverRoof, Thing.MovedBy,
			Plate.Marker.IsNone() ? TEXT("no") : TEXT("yes"), Alpha * 100.f, bMapMark ? TEXT("yes") : TEXT("no"), bPass ? TEXT("centred and shown") : *Fault,
			bNotice ? TEXT("") : TEXT(" (no notice for this hero now)"));
	}
	int32 Alone = 0;
	for (const FModel& Model : Models)
	{
		const FVector Middle = Model.Box.GetCenter();
		if (!Model.bHasBoard && FVector::Dist2D(Middle, Hero->GetActorLocation()) < 15000.0)
		{
			++Alone;
			BoardModelsAlone.Add(FString::Printf(TEXT("%s at x=%.0f y=%.0f"), *Model.Mesh, Middle.X, Middle.Y));
			UE_LOG(LogBrokenSky, Display, TEXT("BSBoardMarkers: FAIL a board's model with no board: %s at x=%.0f y=%.0f z=%.0f (%.0f m from the hero): no name, no \"!\", no notices"),
				*Model.Mesh, Middle.X, Middle.Y, Model.Box.Min.Z, FVector::Dist2D(Middle, Hero->GetActorLocation()) / 100.0);
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSBoardMarkers: %d boards near the hero, %d pass; %d board models in the level, %d of them within 150 m with no board; %d of %d models of removed boards put away by the game"),
		Near, Passed, Models.Num(), Alone, Quests->GetGoneBoardsPutAway(), Data.BoardsGone.Num());
}

void UBSQuestCheats::BSBoardMarkersReport()
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const FBSQuestData& Data = Quests->GetData();
	int32 Boards = 0, Passed = 0;
	FString Bad;
	for (const FBSQuestThing& Thing : Quests->GetThingRecords())
	{
		if (!Data.FindBoardOfObject(Thing.Id))
		{
			continue;
		}
		++Boards;
		const FString Key = FString::Printf(TEXT("%s #%d"), *Thing.Id.ToString(), Thing.Point + 1);
		const bool* Result = BoardMarkerResults.Find(Key);
		if (Result && *Result)
		{
			++Passed;
		}
		else
		{
			Bad += FString::Printf(TEXT("%s%s (%s)"), Bad.IsEmpty() ? TEXT("") : TEXT(", "), *Key, Result ? TEXT("failed") : TEXT("never looked at"));
		}
	}
	FString Alone;
	for (const FString& Model : BoardModelsAlone)
	{
		Alone += (Alone.IsEmpty() ? TEXT("") : TEXT("; ")) + Model;
	}
	const bool bGood = Boards > 0 && Passed == Boards && BoardModelsAlone.IsEmpty();
	const FString Line = FString::Printf(TEXT("BSBoardMarkersReport: %d notice boards in the data, %d with a name and a \"!\" that show, centred over the board; not so: %s; board models with no board: %s; models of removed boards the game put away: %d of %d"),
		Boards, Passed, Bad.IsEmpty() ? TEXT("none") : *Bad, Alone.IsEmpty() ? TEXT("none") : *Alone, Quests->GetGoneBoardsPutAway(), Data.BoardsGone.Num());
	if (bGood)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: PASS"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: FAIL"), *Line);
	}
}

/** A thing's name in the things' check: its id and point, and "middle" for a landing ring's middle (it shares point 0). */
static FString ThingMarkerKey(const FBSQuestThing& Thing)
{
	const UBSQuestSettings* Settings = UBSQuestSettings::Get();
	const bool bMiddle = Settings && Settings->Marks.IsValidIndex(Thing.Mark) && Settings->Marks[Thing.Mark].bMiddle && Thing.Point == 0;
	return bMiddle ? FString::Printf(TEXT("%s middle"), *Thing.Id.ToString()) : FString::Printf(TEXT("%s #%d"), *Thing.Id.ToString(), Thing.Point + 1);
}

void UBSQuestCheats::BSThingMarkers(float LimitCm)
{
	UBSQuestSubsystem* Quests = GetQuests();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!Quests || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSThingMarkers: no quests or no hero"));
		return;
	}
	const FBSQuestData& Data = Quests->GetData();
	const UBSStableSubsystem* Stable = UBSStableSubsystem::Get(this);
	int32 Near = 0, Passed = 0;
	for (const FBSQuestThing& Thing : Quests->GetThingRecords())
	{
		const ABSQuestObject* Actor = Thing.Actor.Get();
		// (A creature of a quest is combat's own body with a plate like any creature's: the plates' check has it.)
		if (!Actor || Thing.bCreature || Data.FindBoardOfObject(Thing.Id))
		{
			continue;
		}
		++Near;
		// (A landing ring's middle is point 0 of its row beside the poles, and its thing may have another row with a
		// point 0 of its own: First Wind's has the Practice Step's pole. The middle is told apart by its name.)
		const FString Key = ThingMarkerKey(Thing);
		const FVector Name = Actor->GetNamePoint();
		FBSNameplateInfo Plate;
		const bool bNamed = Actor->GetNameplateInfo(Plate);
		FString Kind, Fault;
		double Across = 0.0, Over = 0.0, Pivot = 0.0;
		FBox Box(ForceInit);
		if (Thing.Animal != INDEX_NONE)
		{
			// The stable's animal is the body: the name stands over where its hooves stand.
			Kind = TEXT("one of the stable's animals");
			FBSStableAnimalView View;
			if (Stable && Stable->GetAnimal(Thing.Animal, View) && View.bThere)
			{
				Across = FVector2D::Distance(FVector2D(View.Feet.X, View.Feet.Y), FVector2D(Name.X, Name.Y));
				Over = Name.Z - View.Feet.Z;
			}
			else
			{
				Fault = TEXT("its animal is not there");
			}
		}
		else if (const AActor* Ring = Actor->GetCompanion())
		{
			// A landing ring's middle (lap-001): its body is the ring of light that lies about it on the grass. The name
			// hangs over the ring's own middle, as high as the settings say (no top to hang 30 cm over).
			Kind = TEXT("the middle of a landing ring: its ring of light");
			Across = FVector2D::Distance(FVector2D(Ring->GetActorLocation().X, Ring->GetActorLocation().Y), FVector2D(Name.X, Name.Y));
			Over = Name.Z - Ring->GetActorLocation().Z;
		}
		else if (Thing.bHasModel)
		{
			// A model of the level is its body (the paddock's own gate, paddock-fence-001): the name hangs over that
			// model's middle, 30 cm over its top, as over a body of its own.
			Kind = TEXT("a model of the level");
			Box = Thing.ModelBox;
			const FVector Middle = Box.GetCenter();
			Across = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Name.X, Name.Y));
			Over = Name.Z - Box.Max.Z;
			Pivot = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Actor->GetActorLocation().X, Actor->GetActorLocation().Y));
		}
		else if (Actor->GetBodyBox(Box))
		{
			Kind = Thing.Mark != INDEX_NONE ? TEXT("a mark: its pole and banner") : Actor->HasOwnMesh() ? TEXT("its own mesh") : TEXT("a plain stand-in");
			const FVector Middle = Box.GetCenter();
			Across = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Name.X, Name.Y));
			Over = Name.Z - Box.Max.Z;
			// Where its name hung until hud-001: over its place, which is its mesh's pivot.
			Pivot = FVector2D::Distance(FVector2D(Middle.X, Middle.Y), FVector2D(Actor->GetActorLocation().X, Actor->GetActorLocation().Y));
		}
		else
		{
			Kind = TEXT("a name with no body of its own");
			// One that should have a body (its own mesh, a mark's pole) and has no box is not known to be right.
			if (Actor->HasOwnMesh() || Thing.Mark != INDEX_NONE)
			{
				Fault = TEXT("its body has no box to measure");
			}
		}
		if (Fault.IsEmpty() && Across > LimitCm)
		{
			Fault = TEXT("its name is off its body's middle");
		}
		// The same way over its top for every thing with a body: its own mesh, a mark, a still stand-in (one that turns
		// keeps its own height over its axis). The 30 is the rule's own number, written here apart from the game's.
		const double RuleOverTop = 30.0;
		if (Fault.IsEmpty() && Box.IsValid && Thing.Animal == INDEX_NONE && !Actor->TurnsAsStandIn() && FMath::Abs(Over - RuleOverTop) > LimitCm)
		{
			Fault = FString::Printf(TEXT("its name is not %.0f cm over its top"), RuleOverTop);
		}
		// A thing with no body of its own that the game moved stands beside what the level shows there.
		if (Fault.IsEmpty() && Thing.MovedBy > LimitCm && !Thing.bHasModel && !Actor->GetBodyBox(Box))
		{
			Fault = TEXT("the game moved it from the design's point, and the level's model stays there");
		}
		const bool bPass = Fault.IsEmpty();
		Passed += bPass ? 1 : 0;
		FString& Worst = ThingMarkerResults.FindOrAdd(Key);
		if (!bPass)
		{
			Worst = FString::Printf(TEXT("%s (%.0f cm off, moved %.0f cm)"), *Fault, Across, Thing.MovedBy);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSThingMarkers: %s %s (%s; %s): the name's point hangs %.0f cm off the middle of its body and %.0f cm over %s (its pivot, where the name hung until hud-001, stands %.0f cm off the middle); the game moved it %.0f cm from the design's point; a name now: %s%s%s"),
			bPass ? TEXT("PASS") : TEXT("FAIL"), *Key, *Actor->GetName(), *Kind, Across, Over, Thing.Animal != INDEX_NONE ? TEXT("its hooves") : TEXT("its top"), Pivot, Thing.MovedBy,
			bNamed ? TEXT("yes") : TEXT("no, no quest wants it"), bNamed && !Plate.Marker.IsNone() ? TEXT(", with a marker") : TEXT(""), bPass ? TEXT("") : *(TEXT(": ") + Fault));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSThingMarkers: %d things with a body near the hero (notice boards apart), %d pass"), Near, Passed);
}

void UBSQuestCheats::BSThingMarkersReport()
{
	UBSQuestSubsystem* Quests = GetQuests();
	if (!Quests)
	{
		return;
	}
	const FBSQuestData& Data = Quests->GetData();
	int32 Things = 0, Seen = 0;
	FString Bad, Unseen;
	for (const FBSQuestThing& Thing : Quests->GetThingRecords())
	{
		if (Thing.bCreature || Data.FindBoardOfObject(Thing.Id))
		{
			continue;
		}
		++Things;
		const FString Key = ThingMarkerKey(Thing);
		if (const FString* Result = ThingMarkerResults.Find(Key))
		{
			++Seen;
			if (!Result->IsEmpty())
			{
				Bad += FString::Printf(TEXT("%s%s: %s"), Bad.IsEmpty() ? TEXT("") : TEXT("; "), *Key, **Result);
			}
		}
		else
		{
			Unseen += (Unseen.IsEmpty() ? TEXT("") : TEXT(", ")) + Key;
		}
	}
	const FString Line = FString::Printf(TEXT("BSThingMarkersReport: %d things of the quests in the level (notice boards and creatures apart), %d of them had a body at a look; off: %s; never had a body at a look: %s"),
		Things, Seen, Bad.IsEmpty() ? TEXT("none") : *Bad, Unseen.IsEmpty() ? TEXT("none") : *Unseen);
	// Every thing must have been looked at: one that never had a body at a look is not known to be right.
	if (Bad.IsEmpty() && Unseen.IsEmpty() && Seen > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s: PASS"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s: FAIL"), *Line);
	}
}

void UBSQuestCheats::BSQuestExpectThingMark(FName Object)
{
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	int32 Bodies = 0, Marked = 0, Glowing = 0;
	float Nearest = -1.f;
	float ShownFrom = 0.f;   // the farthest a marked body's marker shows, in m
	TArray<FVector2f> Places;
	if (const UWorld* World = GetWorld())
	{
		for (TActorIterator<ABSQuestObject> It(World); It; ++It)
		{
			if (It->GetObjectId() != Object)
			{
				continue;
			}
			++Bodies;
			Glowing += It->IsNeedGlowing() ? 1 : 0;
			FBSNameplateInfo Plate;
			if (!It->GetNeedMarker().IsNone() && It->GetNameplateInfo(Plate) && !Plate.Marker.IsNone())
			{
				++Marked;
				ShownFrom = FMath::Max(ShownFrom, Plate.VisibleDistance / 100.f);
			}
			const FVector At = It->GetActorLocation();
			Places.Add(FVector2f(static_cast<float>(At.X), static_cast<float>(At.Y)));
			if (Hero)
			{
				const float Metres = static_cast<float>(FVector::Dist(At, Hero->GetActorLocation())) / 100.f;
				Nearest = Nearest < 0.f ? Metres : FMath::Min(Nearest, Metres);
			}
		}
	}
	bool bMapMark = false;
	if (UI)
	{
		for (const FBSUIMapMark& Mark : UI->GetModel().Marks)
		{
			for (const FVector2f& Place : Places)
			{
				bMapMark |= Mark.Kind < 2 && FVector2f::Distance(Mark.World, Place) <= 4000.f;
			}
		}
	}
	// A mark of a glide (banner poles: the Practice Step, the Leap, the Landing Green) is its own marker: its name stands
	// over its first pole while the objective is open, shown as far as MarkNameDistance (80 m).
	FVector FirstPole;
	bool bPoleNamed = false, bPoleGoal = false;
	const UBSQuestSubsystem* Quests = GetQuests();
	const int32 Poles = Quests ? Quests->GetMarkBodies(Object, FirstPole, bPoleNamed, bPoleGoal) : 0;
	const UBSQuestSettings* Settings = UBSQuestSettings::Get();
	const bool bPoleSeen = Poles > 0 && bPoleNamed && Settings && Settings->MarkNameDistance >= 5000.f;
	// A thing to use: its marker shows from 50 m at least; a thing to gather: it glows (the glow is seen from afar).
	const bool bOk = Bodies > 0 && (Glowing > 0 || (Marked > 0 && ShownFrom >= 50.f) || bPoleSeen) && (bMapMark || bPoleGoal);
	const FString Line = FString::Printf(TEXT("BSQuestExpectThingMark %s: %d bodies, the nearest %.0f m away; %d marked (the marker shows from %.0f m), %d glow, %d banner poles (the name over the first %s); a map mark by it: %s: %s"),
		*Object.ToString(), Bodies, Nearest, Marked, ShownFrom, Glowing, Poles, bPoleSeen ? TEXT("shows from 80 m") : TEXT("does not show"),
		bMapMark || bPoleGoal ? TEXT("yes") : TEXT("NONE"), bOk ? TEXT("yes") : TEXT("NO"));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}

void UBSQuestCheats::BSQuestExpectPersonMark(FName Npc, FName Wanted)
{
	const UBSQuestSubsystem* Quests = GetQuests();
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	const UBSQuestSettings* Settings = UBSQuestSettings::Get();
	APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!Quests || !People || !Settings || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSQuestExpectPersonMark %s: NO, no quests, people or hero here"), *Npc.ToString());
		return;
	}
	const FName Marker = Wanted == FName(TEXT("available")) ? Settings->MarkerAvailable : Wanted == FName(TEXT("turnin")) ? Settings->MarkerTurnIn
		: Wanted == FName(TEXT("inactive")) ? Settings->MarkerInactive : Wanted == FName(TEXT("step")) ? Settings->MarkerStep : NAME_None;
	const int32 Index = People->FindPersonByWord(Npc.ToString());
	const FBSNpcPerson* Person = People->GetPeople().IsValidIndex(Index) ? &People->GetPeople()[Index] : nullptr;
	const AActor* Body = Person ? Person->Body.Get() : nullptr;
	const float Metres = Body ? FVector::Dist(Body->GetActorLocation(), Hero->GetActorLocation()) / 100.f : -1.f;
	const FName Given = Quests->GetNpcMarker(Npc);
	bool bMapMark = false;
	if (UI)
	{
		for (const FBSUIMapMark& Mark : UI->GetModel().Marks)
		{
			bMapMark |= Mark.Person == Npc && Mark.Piece == Given && !Given.IsNone();
		}
	}
	const bool bOk = Body && !Given.IsNone() && (Marker.IsNone() || Given == Marker) && bMapMark;
	const FString Line = FString::Printf(TEXT("BSQuestExpectPersonMark %s %s: body %s%s, marker %s, map mark %s: %s"), *Npc.ToString(), *Wanted.ToString(),
		Body ? TEXT("yes at ") : TEXT("NONE"), Body ? *FString::Printf(TEXT("%.0f m"), Metres) : TEXT(""), Given.IsNone() ? TEXT("NONE") : *Given.ToString(),
		bMapMark ? TEXT("yes") : TEXT("NONE"), bOk ? TEXT("yes") : TEXT("NO"));
	if (bOk)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}
