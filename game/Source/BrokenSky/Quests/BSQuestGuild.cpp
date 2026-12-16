// The guild book's rules on the quests' side (task items-001, 3 Dec 2026; the rules were set by the lane's agent and are
// written on the wiki page ai-players, "The guild book"): who may join or found a guild and when, where the guild quest
// is to be had, the wait against guild hopping, the book opened by its keeper, and what a hero has done already that a
// newly opened objective counts at once. The window itself is the interface's (UI/BSUIGuild.cpp, UI/SBSHudGuild.cpp).

#include "BSQuestSubsystem.h"
#include "BSAIPlayerData.h"
#include "BSAIPlayerSubsystem.h"
#include "BSCombatComponent.h"
#include "BSHeroCharacter.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNpcData.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FName GuildObjective(TEXT("guild"));
	const FName MountObjective(TEXT("choose_mount"));
	const FName InteractObjective(TEXT("interact"));

	ACharacter* GuildHero(const UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	const UBSQuestSettings* GuildSettings(const UBSQuestSettings* Kept)
	{
		return Kept ? Kept : UBSQuestSettings::Get();
	}
}

FString UBSQuestSubsystem::GuildQuestHint() const
{
	const UBSQuestSettings* Rules = GuildSettings(Settings);
	if (!Rules->bEnabled || Rules->GuildQuest.IsNone())
	{
		return FString();   // quests off, or no guild quest set: the book is not held shut by a quest
	}
	// The quest set and not to be read (the data did not load, or the design lacks it): nobody signs until it is.
	const FBSQuestSpec* Quest = EnsureData() ? Data.Find(Rules->GuildQuest) : nullptr;
	if (!Quest)
	{
		return BSLOC("The ledger cannot be signed now.");
	}
	const EBSQuestState State = GetQuestState(Quest->Id);
	if (State == EBSQuestState::Active || State == EBSQuestState::ReadyToTurnIn || State == EBSQuestState::Done)
	{
		return FString();
	}
	// Who gives it and where she stands, from the data.
	const FString Giver = NpcName(Quest->Giver);
	FString Place;
	if (const UBSNpcSubsystem* People = GetPeople())
	{
		FBSNpcSpec Spec;
		FVector Middle;
		if (People->GetNpcSpec(Quest->Giver, Spec) && !Spec.PlaceId.IsNone())
		{
			People->GetPlaceLocation(Spec.PlaceId, Middle, Place);
		}
	}
	// What it waits for first: an earlier quest, then a level.
	for (const FName& Before : Quest->PrerequisiteQuests)
	{
		if (GetQuestState(Before) != EBSQuestState::Done)
		{
			const FBSQuestSpec* First = Data.Find(Before);
			return BSFMT("To sign the guild book you need the quest {Quest} from {Giver}. She gives it once {First} is done.",
				{ TEXT("Quest"), Quest->Title }, { TEXT("Giver"), Giver }, { TEXT("First"), First ? First->Title : Before.ToString() });
		}
	}
	if (Quest->MinLevel > PlayerLevel())
	{
		return BSFMT("To sign the guild book you need the quest {Quest} from {Giver}. She gives it at level {Level}.",
			{ TEXT("Quest"), Quest->Title }, { TEXT("Giver"), Giver }, { TEXT("Level"), Quest->MinLevel });
	}
	if (Place.IsEmpty())
	{
		return BSFMT("To sign the guild book, first take the quest {Quest} from {Giver}.", { TEXT("Quest"), Quest->Title }, { TEXT("Giver"), Giver });
	}
	return BSFMT("To sign the guild book, first take the quest {Quest} from {Giver} at {Place}.",
		{ TEXT("Quest"), Quest->Title }, { TEXT("Giver"), Giver }, { TEXT("Place"), Place });
}

double UBSQuestSubsystem::GetGuildWaitLeft() const
{
	return FMath::Max(0.0, GuildRejoinAt - Now);
}

bool UBSQuestSubsystem::MayJoinGuild(FString& OutWhy) const
{
	OutWhy.Reset();
	// Online (online-a-001): a joined client asks its own book and the wait the server told it, and the server signs
	// him in by the same rules in his own book (ServeGuild). A server has no hero of its own to ask for.
	const UWorld* World = GetWorld();
	if ((FBSNet::IsDedicatedServer(World) && !Served) || (FBSNet::IsJoinedClient(World) && !IsKindOpen(TEXT("guild"))))
	{
		OutWhy = BSLOC("The guild book cannot be signed here.");
		return false;
	}
	OutWhy = GuildQuestHint();
	if (!OutWhy.IsEmpty())
	{
		return false;
	}
	const double Left = Served ? FMath::Max(0.0, Served->Kinds.GuildRejoinAt - Now) : GetGuildWaitLeft();
	if (Left > 0.0)
	{
		OutWhy = BSFMT("You left a guild a moment ago. You may sign again in {Seconds} {Seconds}|plural(one=second,other=seconds).",
			FBSArg::Count(TEXT("Seconds"), FMath::Max(1, FMath::CeilToInt(Left))));
		return false;
	}
	return true;
}

void UBSQuestSubsystem::NoteGuildLeft()
{
	const UBSQuestSettings* Rules = GuildSettings(Settings);
	const float Wait = GuildRejoinOverride >= 0.f ? GuildRejoinOverride : Rules->GuildRejoinSeconds;
	if (Served)
	{
		Served->Kinds.GuildRejoinAt = Now + Wait;   // (each hero's own wait; his client is told it with his own state)
		return;
	}
	GuildRejoinAt = Now + Wait;
	Note(FString::Printf(TEXT("the hero left a guild: no join, founding or switch for %.0f s"), Wait));
}

void UBSQuestSubsystem::OpenGuildBookAt(const FVector& At)
{
	const UWorld* World = GetWorld();
	if (!FBSNet::RunsWorldRules(World) && !(FBSNet::IsJoinedClient(World) && IsKindOpen(TEXT("guild"))))
	{
		return;
	}
	GuildLedgerAt = At;
	bGuildLedger = true;
	Note(FString::Printf(TEXT("the guild book is opened by its keeper at x=%.0f y=%.0f"), At.X, At.Y));
}

bool UBSQuestSubsystem::OffersGuildBook(FName NpcId) const
{
	const UBSQuestSettings* Rules = GuildSettings(Settings);
	const UBSNpcSubsystem* People = GetPeople();
	return People && !NpcId.IsNone() && !Rules->GuildBookService.IsNone() && People->HasService(NpcId, Rules->GuildBookService);
}

void UBSQuestSubsystem::WatchGuild()
{
	if (bCreditsHeld)
	{
		return;
	}
	const ACharacter* Hero = GuildHero(GetWorld());
	const FString Guild = Hero ? Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild : FString();
	if (Guild == SeenGuild)
	{
		return;
	}
	SeenGuild = Guild;
	UBSQuestSession* Session = GetSession();
	if (Guild.IsEmpty() || !Session)
	{
		return;
	}
	const TArray<FName> Order = Session->AcceptOrder;
	for (const FName& QuestId : Order)
	{
		CreditStates(QuestId);
	}
}

void UBSQuestSubsystem::CreditStates(FName QuestId)
{
	if (bCreditsHeld || Served)   // (on a server: the deeds counted here, a guild, a mount, a seat, are not online yet)
	{
		return;
	}
	UBSQuestSession* Session = GetSession();
	const FBSQuestSpec* Quest = EnsureData() ? Data.Find(QuestId) : nullptr;
	const FBSQuestProgress* Progress = Quest && Session ? Session->Progress.Find(QuestId) : nullptr;
	if (!Progress || Progress->State != EBSQuestState::Active)
	{
		return;
	}
	const ACharacter* Hero = GuildHero(GetWorld());
	TArray<const FBSQuestObjectiveSpec*> Open;
	GetOpenObjectives(*Quest, *Progress, Open);
	for (const FBSQuestObjectiveSpec* Objective : Open)
	{
		const int32 Left = Objective->Count - Progress->Counts.FindRef(Objective->Id);
		if (Left <= 0)
		{
			continue;
		}
		// In a guild already (asked in on the road, a save from before game rule): the step is his.
		if (Objective->Type == GuildObjective && Hero && !Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild.IsEmpty())
		{
			Note(FString::Printf(TEXT("%s %s: the hero stands under the banner of %s already: counted"), *QuestId.ToString(), *Objective->Id.ToString(),
				*Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild));
			Advance(QuestId, Objective->Id, Left);   // (a step that opens asks here again, through Advance)
			CreditStates(QuestId);   // another objective of the same step may be his already too
			return;
		}
		// A mount of his own already (the quest given up after the choice and taken again): the choice is made.
		if (Objective->Type == MountObjective && !Session->ChosenMount.IsNone())
		{
			Note(FString::Printf(TEXT("%s %s: the hero has a mount of his own already (%s): counted"), *QuestId.ToString(), *Objective->Id.ToString(),
				*Session->ChosenMount.ToString()));
			Advance(QuestId, Objective->Id, Left);
			CreditStates(QuestId);
			return;
		}
		// Seated in the very chair the objective names (he sat down, then took the quest from where he sits).
		if (Objective->Type == InteractObjective && IsPlayerSeated() && Seats.IsValidIndex(SeatIndex) && Seats[SeatIndex].On == Objective->TargetId)
		{
			Note(FString::Printf(TEXT("%s %s: the hero sits in %s already: counted"), *QuestId.ToString(), *Objective->Id.ToString(), *Objective->TargetId.ToString()));
			SeatQuest = QuestId;
			SeatObjective = Objective->Id;
			CountSeat();
			return;
		}
	}
}

// ------------------------------------------------------------------------------------------------ online (online-a-001)

bool UBSQuestSubsystem::AskGuild(FName Verb, const FString& Name)
{
	if (!FBSNet::IsJoinedClient(GetWorld()))
	{
		return false;
	}
	const ACharacter* Hero = GuildHero(GetWorld());
	FBSNetArgs Args;
	Args.AddName(Verb);
	Args.SetText(Name);
	GuildAskNo = AskKind(TEXT("quest.guild"), Args);
	GuildAskVerb = Verb;
	GuildAskName = Name;
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	GuildAskWas = Body ? Body->GetIdentity().Guild : FString();
	return true;   // (sent or not: a joined client never signs anybody in by itself)
}

bool UBSQuestSubsystem::IsGuildOfDesign(const FString& Name) const
{
	const UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	return AI && !Name.IsEmpty() && AI->GetGuilds().ContainsByPredicate([&Name](const FBSAIGuildSpec& Each) { return Each.Name.Equals(Name, ESearchCase::IgnoreCase); });
}

bool UBSQuestSubsystem::IsAtGuildBook(const UBSQuestServed& For, FString& OutWhy)
{
	const AActor* Hero = For.Hero.Get();
	const UBSNpcSubsystem* People = GetPeople();
	if (!Hero || !People)
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// As near as the book's window stays open in single player (UBSUISubsystem::IsAtGuildLedger), and the slack a
	// request has for the server's place of him.
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const double Reach = UBSNpcSettings::Get()->TalkRange * 1.5 + 200.0;
	for (FBSQuestThing& Thing : Things)
	{
		if (!Thing.bCreature && Thing.Mark == INDEX_NONE && IsLedger(Thing) && !Data.FindBoardOfObject(Thing.Id) && GroundThing(Thing)
			&& FVector::DistSquared2D(Thing.Pos, Feet) <= FMath::Square(Reach) && FMath::Abs(Thing.Pos.Z - Feet.Z) <= 500.0)
		{
			return true;
		}
	}
	for (const FBSNpcSpec& Person : People->GetData().Npcs)
	{
		FVector At;
		if (OffersGuildBook(Person.Id) && People->GetNpcLocation(Person.Id, At) && FVector::DistSquared2D(At, Feet) <= FMath::Square(Reach) && FMath::Abs(At.Z - Feet.Z) <= 500.0)
		{
			return true;
		}
	}
	OutWhy = TEXT("TooFar");
	return false;
}

bool UBSQuestSubsystem::IsGuildName(const FString& Name)
{
	bool bGood = Name.Len() >= 3 && Name.Len() <= 24 && Name == Name.TrimStartAndEnd() && !Name.Contains(TEXT("  "));
	for (const TCHAR Character : Name)
	{
		bGood &= FChar::IsAlpha(Character) || Character == TEXT(' ');
	}
	return bGood;
}

bool UBSQuestSubsystem::ServeGuild(UBSQuestServed& For, FName Verb, const FString& Asked, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	ACharacter* Hero = IBSHeroPawn::CharacterOf(For.Hero.Get());
	IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	const UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	if (!Body || !AI || !For.Unit.IsValid() || !EnsureData())
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	if (For.Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	if (!IsAtGuildBook(For, OutWhy))
	{
		return false;
	}
	const FString Was = Body->GetIdentity().Guild;
	const FString Name = Asked.TrimStartAndEnd();
	// The guilds of the design, which the ledger lists; a guild a player founded is his alone, and closes with him.
	const TArray<FBSAIGuildSpec>& Guilds = AI->GetGuilds();
	auto OfDesign = [&Guilds](const FString& Which) -> const FBSAIGuildSpec*
	{
		return Which.IsEmpty() ? nullptr : Guilds.FindByPredicate([&Which](const FBSAIGuildSpec& Each) { return Each.Name.Equals(Which, ESearchCase::IgnoreCase); });
	};
	// His guild is part of who he is: the player's state carries it to every machine (FBSNet::ShareIdentity), with the
	// rest of his identity as his body has it now.
	auto SetGuild = [Body, Hero, &For](const FString& To)
	{
		Body->EditIdentity().Guild = To;
		FBSNet::ShareIdentity(Hero);
		For.bRecordLook = true;
	};
	if (Verb == TEXT("sign"))
	{
		// He came to the ledger under a banner already: the step that asks for a guild counts (as in single player).
		if (Was.IsEmpty())
		{
			OutWhy = TEXT("NoGuild");
			return false;
		}
		NoteGuildJoined();
		return true;
	}
	if (Verb == TEXT("leave"))
	{
		if (Was.IsEmpty())
		{
			OutWhy = TEXT("NoGuild");
			return false;
		}
		SetGuild(FString());
		NoteGuildLeft();
		Note(FString::Printf(TEXT("online: %s left <%s> in the guild book%s"), *GetNameSafe(Hero), *Was, OfDesign(Was) ? TEXT("") : TEXT("; the guild he founded is closed")));
		return true;
	}
	// To sign, to found and to switch: the guild quest is in his book or done, and no leave of his is too fresh.
	FString WhyNot;
	if (!MayJoinGuild(WhyNot))
	{
		OutWhy = GuildQuestHint().IsEmpty() ? TEXT("Wait") : TEXT("NoQuest");
		return false;
	}
	if (Verb == TEXT("join") || Verb == TEXT("switch"))
	{
		const FBSAIGuildSpec* To = OfDesign(Name);
		if ((Verb == TEXT("join")) != Was.IsEmpty())
		{
			OutWhy = Was.IsEmpty() ? TEXT("NoGuild") : TEXT("InGuild");
			return false;
		}
		if (!To || To->Name.Equals(Was, ESearchCase::IgnoreCase))
		{
			OutWhy = TEXT("NoSuchGuild");
			return false;
		}
		SetGuild(To->Name);
		if (!Was.IsEmpty())
		{
			NoteGuildLeft();   // a switch is a leave: the wait begins
		}
		NoteGuildJoined();
		Note(FString::Printf(TEXT("online: %s signed under <%s> in the guild book%s"), *GetNameSafe(Hero), *To->Name, Was.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (from <%s>)"), *Was)));
		return true;
	}
	if (Verb == TEXT("found"))
	{
		if (!Was.IsEmpty())
		{
			OutWhy = TEXT("InGuild");
			return false;
		}
		// The name as the book's window takes it.
		if (Name != Asked || !IsGuildName(Name))
		{
			OutWhy = TEXT("BadName");
			return false;
		}
		// Not a name of the ledger, and not one another player stands under now.
		bool bTaken = OfDesign(Name) != nullptr;
		for (const TObjectPtr<UBSQuestServed>& Other : ServedHeroes)
		{
			const IBSHeroPawn* Theirs = Other && Other != &For ? Cast<IBSHeroPawn>(Other->Hero.Get()) : nullptr;
			bTaken |= Theirs && Theirs->GetIdentity().Guild.Equals(Name, ESearchCase::IgnoreCase);
		}
		if (bTaken)
		{
			OutWhy = TEXT("NameTaken");
			return false;
		}
		SetGuild(Name);
		NoteGuildJoined();
		Note(FString::Printf(TEXT("online: %s founded <%s> at the ledger"), *GetNameSafe(Hero), *Name));
		return true;
	}
	OutWhy = TEXT("NoThing");
	return false;
}
