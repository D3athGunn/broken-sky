// The tests' words for the AI players who fill a real player's party (piece Z of the online plan, lane gear, 12 Dec 2026;
// what they do there is BSAIPlayerPartyOnline.cpp, who is in which party Party/BSPartySubsystem.cpp). The tests are
// Tools/Tests/online_party_fill_a.txt and _b.txt, and online_party_join_a.txt and online_party_realm_a.txt with their _b.txt
// and _c.txt. None of the words is in a public build, and a server that was not started for tests does not hear the one
// request among them.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerSettings.h"

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build

#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "BSNet.h"
#include "BSNetPartyComponent.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSPartyQuestion.h"
#include "BSPartySubsystem.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

// (Named apart from the other files' own, with which a unity build may join this one.)
namespace BSAIPartyTest
{
	const FName AskKind(TEXT("aiplayers.party_test"));

	/** The AI players this client's script has asked into its party, by the script's own numbers for them. */
	TMap<int32, FString> Asked;

	/** The AI players the word "units" last found with a unit of combat here, in whoever's party ("again" asks the first,
	 *  "mine" calls him by a number), and all it ever found. */
	TArray<FString> LastUnits;
	TSet<FString> EverUnits;
	/** This client's copy of each one's unit as "units" last saw it ("fresh": another was made since). */
	TMap<FString, TWeakObjectPtr<const UBSCombatComponent>> LastCopies;

	struct FBotHere
	{
		ACharacter* Hero = nullptr;
		FString Name;
		/** This client's copy of his unit of combat (only one who fills a player's party has any). */
		const UBSCombatComponent* Unit = nullptr;
	};

	TArray<FBotHere> BotsHere(const UWorld* World)
	{
		TArray<FBotHere> Bots;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			if (State && State->IsABot() && Cast<IBSHeroPawn>(*It))
			{
				Bots.Add({ *It, IBSHeroPawn::NameOf(*It), UBSCombatSubsystem::GetCombatOf(*It) });
			}
		}
		return Bots;
	}

	const FBSNetPartyMember* FrameOf(const UWorld* World, const FString& Name)
	{
		const FBSNetPartyState* Party = UBSPartySubsystem::LocalParty(World);
		return Party ? Party->Members.FindByPredicate([&Name](const FBSNetPartyMember& Each) { return Each.Name == Name; }) : nullptr;
	}

	/** What is so now for this word, and whether it is what the script wants. */
	bool Look(const UWorld* World, const FString& What, const TArray<FString>& Args, FString& OutIs)
	{
		const TArray<FBotHere> Bots = BotsHere(World);
		OutIs.Reset();
		if (What == TEXT("units"))
		{
			// The AI players this client has a unit of combat for: those of players' parties, and nobody else.
			int32 Units = 0;
			// ("again": each of them was seen with a unit here before, and is alive with the one he has now. "fresh": and the copy
			// he has is not the one this word last saw of the same man, which is gone.)
			const bool bFresh = Args.IsValidIndex(2) && Args[2] == TEXT("fresh");
			const bool bAgain = bFresh || (Args.IsValidIndex(2) && Args[2] == TEXT("again"));
			// ("dead": each of them lies dead here.)
			const bool bDead = Args.IsValidIndex(2) && Args[2] == TEXT("dead");
			bool bKnown = true;
			for (const FBotHere& Bot : Bots)
			{
				Units += Bot.Unit ? 1 : 0;
				bKnown &= !Bot.Unit || (bDead ? Bot.Unit->IsDead() : EverUnits.Contains(Bot.Name) && !Bot.Unit->IsDead() && Bot.Unit->GetHealth() > 0.f);
				bKnown &= !Bot.Unit || !bFresh || (LastUnits.Contains(Bot.Name) && !LastCopies.FindRef(Bot.Name).IsValid());
				OutIs += Bot.Unit ? FString::Printf(TEXT(" %s %.0f/%.0f"), *Bot.Name, Bot.Unit->GetHealth(), Bot.Unit->GetMaxHealth()) : FString();
			}
			OutIs = FString::Printf(TEXT("%d of %d AI players here:%s%s"), Units, Bots.Num(), *OutIs, bDead ? (bKnown ? TEXT(", dead") : TEXT(", NOT all dead")) : bAgain ? (bKnown ? (bFresh ? TEXT(", seen before and alive, the old copy gone") : TEXT(", seen before and alive")) : TEXT(", NOT all as asked")) : TEXT(""));
			if (Units != FCString::Atoi(*Args[1]) || ((bAgain || bDead) && !bKnown))
			{
				return false;
			}
			if (Units > 0)
			{
				LastUnits.Reset();
				for (const FBotHere& Bot : Bots)
				{
					if (Bot.Unit)
					{
						LastUnits.Add(Bot.Name);
						LastCopies.Add(Bot.Name, Bot.Unit);
					}
				}
				LastUnits.Sort();
				EverUnits.Append(LastUnits);
			}
			return true;
		}
		if (What == TEXT("fights"))
		{
			// One of them fights: in combat, with a foe, and the foe hurt and in combat too.
			for (const FBotHere& Bot : Bots)
			{
				const UBSCombatComponent* Foe = Bot.Unit ? Bot.Unit->GetTarget() : nullptr;
				if (Foe && Bot.Unit->IsInCombat() && Foe->IsInCombat() && Foe->GetHealth() < Foe->GetMaxHealth())
				{
					OutIs = FString::Printf(TEXT("%s fights %s (%.0f/%.0f)"), *Bot.Name, *Foe->GetUnitName(), Foe->GetHealth(), Foe->GetMaxHealth());
					return true;
				}
			}
			OutIs = TEXT("none of them fights");
			return false;
		}
		const FString Name = Asked.FindRef(FCString::Atoi(*Args[1]));
		const FBSNetPartyMember* Frame = Name.IsEmpty() ? nullptr : FrameOf(World, Name);
		const FBotHere* Bot = Bots.FindByPredicate([&Name](const FBotHere& Each) { return Each.Name == Name; });
		const APlayerController* Own = World->GetFirstPlayerController();
		const APawn* Hero = Own ? Own->GetPawn() : nullptr;
		const double Metres = Bot && Hero ? FVector::Dist2D(Bot->Hero->GetActorLocation(), Hero->GetActorLocation()) / 100.0 : -1.0;
		OutIs = FString::Printf(TEXT("%s: %s, %s, %.1f m from this hero"), Name.IsEmpty() ? TEXT("nobody") : *Name,
			Frame ? *FString::Printf(TEXT("a frame with %.0f/%.0f%s"), Frame->Health, Frame->MaxHealth, Frame->bDead ? TEXT(" dead") : TEXT("")) : TEXT("no frame"),
			Bot && Bot->Unit ? *FString::Printf(TEXT("a unit with %.0f/%.0f%s"), Bot->Unit->GetHealth(), Bot->Unit->GetMaxHealth(), Bot->Unit->IsDead() ? TEXT(" dead") : TEXT("")) : TEXT("no unit"), Metres);
		if (Name.IsEmpty())
		{
			return false;
		}
		if (What == TEXT("in"))
		{
			return Frame && Frame->MaxHealth > 0.f && Frame->Health > 0.f && Bot && Bot->Unit && !Bot->Unit->IsDead() && Bot->Unit->GetHealth() > 0.f;
		}
		if (What == TEXT("out"))
		{
			return !Frame && !(Bot && Bot->Unit);
		}
		if (What == TEXT("near"))
		{
			return Frame && Metres >= 0.0 && Metres <= FCString::Atof(*Args[2]);
		}
		if (What == TEXT("dead"))
		{
			return Frame && Frame->bDead && Bot && Bot->Unit && Bot->Unit->IsDead();
		}
		return false;
	}

	/** BSAINetParty <word> ...: the first line says what each does. */
	void Command(const TArray<FString>& Args, UWorld* World)
	{
		const FString What = Args.Num() > 0 ? Args[0] : FString();
		static const TMap<FString, int32> Words = { { TEXT("invite"), 2 }, { TEXT("again"), 2 }, { TEXT("in"), 2 }, { TEXT("out"), 2 }, { TEXT("near"), 3 }, { TEXT("dead"), 2 }, { TEXT("units"), 2 }, { TEXT("fights"), 1 },
			{ TEXT("here"), 1 }, { TEXT("fall"), 2 }, { TEXT("mine"), 2 }, { TEXT("strike"), 3 }, { TEXT("dealt"), 2 }, { TEXT("regrant"), 2 }, { TEXT("online"), 2 }, { TEXT("realm"), 2 } };
		const int32* Want = Words.Find(What);
		APlayerController* Own = World ? World->GetFirstPlayerController() : nullptr;
		if (!Want || Args.Num() < *Want || !Own || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetParty: want invite <n> | again <n> | mine <n> | in <n> [seconds] | out <n> | near <n> <metres> [seconds] | dead <n> | units <count> [again, fresh or dead] | fights [seconds] | here | fall <n> | strike <n> <near, far or second> | dealt <n> | regrant <n> | online <count> [seconds] | realm <players>, on a client joined to a server started for tests"));
			return;
		}
		if (What == TEXT("invite"))
		{
			// The nearest AI player not asked before, by his name, as a player asks.
			const APawn* Hero = Own->GetPawn();
			const FBotHere* Best = nullptr;
			double Nearest = FMath::Square(15000.0);
			const TArray<FBotHere> Bots = BotsHere(World);
			for (const FBotHere& Bot : Bots)
			{
				const double Square = Hero ? FVector::DistSquared2D(Bot.Hero->GetActorLocation(), Hero->GetActorLocation()) : TNumericLimits<double>::Max();
				if (Square < Nearest && !Asked.FindKey(Bot.Name))
				{
					Nearest = Square;
					Best = &Bot;
				}
			}
			UE_CLOG(!Best, LogBrokenSky, Error, TEXT("BSAINetParty invite %s: NO, no AI player within 150 m of this hero (%d here)"), *Args[1], Bots.Num());
			if (Best)
			{
				Asked.Add(FCString::Atoi(*Args[1]), Best->Name);
				UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty invite %s: yes, %s, %.1f m away"), *Args[1], *Best->Name, FMath::Sqrt(Nearest) / 100.0);
				Own->ConsoleCommand(FString::Printf(TEXT("BSUISay \"/invite %s\""), *Best->Name));
			}
			return;
		}
		if (What == TEXT("again"))
		{
			// One who was in another's party: he is asked into this client's, by his name.
			UE_CLOG(LastUnits.Num() == 0, LogBrokenSky, Error, TEXT("BSAINetParty again %s: NO, this client has seen nobody in a party (units first)"), *Args[1]);
			if (LastUnits.Num() > 0)
			{
				Asked.Add(FCString::Atoi(*Args[1]), LastUnits[0]);
				UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty again %s: yes, %s"), *Args[1], *LastUnits[0]);
				Own->ConsoleCommand(FString::Printf(TEXT("BSUISay \"/invite %s\""), *LastUnits[0]));
			}
			return;
		}
		if (What == TEXT("mine"))
		{
			// The one of another's party who is in this client's now (its leader left): a number for him, nobody is asked.
			UE_CLOG(LastUnits.Num() != 1, LogBrokenSky, Error, TEXT("BSAINetParty mine %s: NO, this client last saw %d in a party, not one (units 1 first)"), *Args[1], LastUnits.Num());
			if (LastUnits.Num() == 1)
			{
				Asked.Add(FCString::Atoi(*Args[1]), LastUnits[0]);
				UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty mine %s: yes, %s"), *Args[1], *LastUnits[0]);
			}
			return;
		}
		if (What == TEXT("online") || What == TEXT("realm"))
		{
			FBSNetRequests::Send(World, AskKind, FBSNetArgs().SetText(What + TEXT("|") + Args[1] + TEXT(" ") + (Args.IsValidIndex(2) ? Args[2] : FString())));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty %s: a test's word to the server"), *FString::Join(Args, TEXT(" ")));
			return;
		}
		if (What == TEXT("here") || What == TEXT("fall") || What == TEXT("strike") || What == TEXT("dealt") || What == TEXT("regrant"))
		{
			FString Name = What == TEXT("here") ? FString() : Asked.FindRef(FCString::Atoi(*Args[1]));
			Name += What == TEXT("strike") ? TEXT("|") + Args[2] : FString();
			FBSNetRequests::Send(World, AskKind, FBSNetArgs().SetText(What + TEXT("|") + Name));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty %s %s: a test's word to the server"), *What, *Name);
			return;
		}
		const int32 SecondsAt = What == TEXT("near") ? 3 : What == TEXT("in") ? 2 : What == TEXT("fights") ? 1 : INDEX_NONE;
		const float Seconds = Args.IsValidIndex(SecondsAt) ? FMath::Clamp(FCString::Atof(*Args[SecondsAt]), 1.f, 90.f) : 8.f;
		const TWeakObjectPtr<UWorld> Weak(World);
		const double Began = FPlatformTime::Seconds();
		const FString Line = FString::Join(Args, TEXT(" "));
		TSharedRef<bool> bDone = MakeShared<bool>(false);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, What, Args, Line, Began, Seconds, bDone](float)
		{
			const UWorld* Here = Weak.Get();
			FString Is = TEXT("no world");
			const bool bYes = Here && Look(Here, What, Args, Is);
			const double After = FPlatformTime::Seconds() - Began;
			if (!bYes && Here && After < Seconds)
			{
				return true;
			}
			UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetParty %s: yes after %.1f s, %s"), *Line, After, *Is);
			UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetParty %s: NO after %.1f s, %s"), *Line, After, *Is);
			*bDone = true;
			return false;
		}));
		if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Own))
		{
			Keys->HoldTestUntil([bDone]() { return *bDone; }, 0.f, Seconds + 2.f, FString::Printf(TEXT("BSAINetParty %s"), *Line));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GParty(TEXT("BSAINetParty"),
		TEXT("BSAINetParty invite <n> | again <n> | mine <n> | in <n> [seconds] | out <n> | near <n> <metres> [seconds] | dead <n> | units <count> [again, fresh or dead] | fights [seconds] | here | fall <n> | strike <n> <near, far or second> | dealt <n> | regrant <n> | online <count> [seconds] | realm <players>: the AI players in this client's party (tests): asks the nearest by his name and calls him <n>; asks the first of those last seen with a unit here, in whoever's party; calls the one last seen with a unit <n>; he has a frame and a unit of combat here; he has neither; he stands near; he lies dead; so many AI players have a unit here; one of them fights; the server puts them beside their leader; it strikes him dead; he strikes a creature dead there, near the players, far from all of them or near the second only; he has dealt damage since this was last asked; his unit is taken and another given at once; so many AI players are online on the server; its realm is for so many players from now on."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Command));
}

void UBSAIPlayerSubsystem::RegisterPartyTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FBSNetRequests::Handle(BSAIPartyTest::AskKind, [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSAIPlayerSubsystem* Self = From ? Get(From) : nullptr;
		if (!Self || !Hero || !FBSNetTools::TestsAllowed())
		{
			FBSNetRequests::Refuse(From, BSAIPartyTest::AskKind, TEXT("a test's word, and this server was not started for tests: not heard"));
			return;
		}
		FString What;
		FString Name;
		Args.Text.Left(200).Split(TEXT("|"), &What, &Name);
		if (What == TEXT("online") || What == TEXT("realm"))
		{
			Self->RunRealmTest(*Hero, What, Name);
			return;
		}
		Self->RunPartyTest(*Hero, What, Name);
	});
}

void UBSAIPlayerSubsystem::RunPartyTest(const APawn& Asker, const FString& What, const FString& Name)
{
	const FHeroParty* Its = HeroParties.FindByPredicate([&Asker](const FHeroParty& Each) { return Each.Heroes.ContainsByPredicate([&Asker](const TWeakObjectPtr<APawn>& Hero) { return Hero.Get() == &Asker; }); });
	int32 Done = 0;
	if (Its && What == TEXT("strike"))
	{
		FString Who;
		FString Where;
		Name.Split(TEXT("|"), &Who, &Where);
		const int32* Id = Its->Party.Members.FindByPredicate([this, &Who](int32 Each) { return Players[Each].Entry.Identity.Name == Who; });
		FString Said = TEXT("he is not in this party");
		const bool bYes = Id && StrikeForTest(*Its, Players[*Id], Where, Said);
		// (Counted too, here and below: the script asks for the count, so a word the server never heard fails it.)
		FBSNetRequests::CountFor(*FString::Printf(TEXT("party_test.strike_%s%s"), *Where, bYes ? TEXT("") : TEXT("_NO")), &Asker);
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetParty server strike %s %s: yes, %s"), *Who, *Where, *Said);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetParty server strike %s %s: NO, %s"), *Who, *Where, *Said);
		return;
	}
	if (Its)
	{
		const FHeroPartyScope Scope(*this, Its->Id);
		if (What == TEXT("here"))
		{
			Done = BringPartyHere();
		}
		const int32 Place = PlayerParty.Members.IndexOfByPredicate([this, &Name](int32 Id) { return Players[Id].Entry.Identity.Name == Name; });
		if (What == TEXT("fall") && Place != INDEX_NONE)
		{
			Done = SetMemberHealth(Place + 1, 0.f) ? 1 : 0;
		}
		if (What == TEXT("dealt") && Place != INDEX_NONE)
		{
			FBSAIPlayer& P = Players[PlayerParty.Members[Place]];
			Done = FMath::CeilToInt32(P.FightDealt);
			P.FightDealt = 0.f;
		}
		if (What == TEXT("regrant") && Place != INDEX_NONE)
		{
			// Within one frame: no client is ever sent that he had none.
			FBSAIPlayer& P = Players[PlayerParty.Members[Place]];
			DropMemberUnit(P);
			Done = EnsureMemberUnit(P) ? 1 : 0;
		}
	}
	FBSNetRequests::CountFor(*FString::Printf(TEXT("party_test.%s%s"), *What, Done > 0 ? TEXT("") : TEXT("_NO")), &Asker);
	UE_CLOG(Done > 0, LogBrokenSky, Display, TEXT("BSAINetParty server %s %s: yes (%d); %s"), *What, *Name, Done, *ServerPartySummary());
	UE_CLOG(Done <= 0, LogBrokenSky, Error, TEXT("BSAINetParty server %s %s: NO; %s"), *What, *Name, *ServerPartySummary());
}

void UBSAIPlayerSubsystem::RunRealmTest(const APawn& Asker, const FString& What, const FString& Text)
{
	FString First;
	FString Second;
	if (!Text.Split(TEXT(" "), &First, &Second))
	{
		First = Text;
	}
	const int32 Count = FCString::Atoi(*First);
	if (What == TEXT("realm"))
	{
		const int32 Before = Settings->RealmPlayers;
		GetMutableDefault<UBSAIPlayerSettings>()->RealmPlayers = FMath::Clamp(Count, 1, 100);
		FBSNetRequests::CountFor(TEXT("party_test.realm"), &Asker);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetParty server realm: for %d players from now on (%d before)"), Settings->RealmPlayers, Before);
		return;
	}
	// So many are online, within so many seconds: looked at until it is so. (Those on their way out are online still.)
	const double Began = FPlatformTime::Seconds();
	const double For = FMath::Clamp(FCString::Atof(*Second), 1.f, 90.f);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Count, Began, For, ForWhom = TWeakObjectPtr<const APawn>(&Asker)](float)
	{
		const double After = FPlatformTime::Seconds() - Began;
		FString Who;
		int32 Here = 0;
		for (const FBSAIPlayer& P : Players)
		{
			Here += P.bOnline ? 1 : 0;
			Who += P.bOnline ? FString::Printf(TEXT(" %s%s"), *P.Entry.Identity.Name, P.bInPlayerParty ? TEXT(" (in a party)") : TEXT("")) : FString();
		}
		const bool bYes = Here == Count && OnlineCount == Here;
		if (!bYes && After < For)
		{
			return true;
		}
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetParty server online %d: yes after %.1f s:%s"), Count, After, *Who);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetParty server online %d: NO, %d (its own count %d) after %.1f s:%s"), Count, Here, OnlineCount, After, *Who);
		FBSNetRequests::CountFor(*FString::Printf(TEXT("party_test.online_%d%s"), Count, bYes ? TEXT("") : TEXT("_NO")), ForWhom.Get());
		return false;
	}), 0.1f);
}

bool UBSAIPlayerSubsystem::StrikeForTest(const FHeroParty& Its, FBSAIPlayer& Member, const FString& Where, FString& OutSaid)
{
	UBSCombatComponent* Striker = Member.Unit.Get();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const APawn* Leader = Its.Heroes.Num() > 0 ? Its.Heroes[0].Get() : nullptr;
	const APawn* Second = Its.Heroes.Num() > 1 ? Its.Heroes[1].Get() : nullptr;
	const bool bFar = Where == TEXT("far");
	const bool bSecond = Where == TEXT("second");
	if (!Striker || !Striker->GetOwner() || !Combat || !Leader || !Second)
	{
		OutSaid = TEXT("he has no unit of combat, or the party no two players with heroes");
		return false;
	}
	// Every player's hero, what he has learned so far, and how many creatures are his kills (the server's count for tests).
	struct FLearner
	{
		const UBSCombatComponent* Hero = nullptr;
		int32 Before = 0;
		int32 Kills = 0;
	};
	auto KillsOf = [](const UBSCombatComponent* Hero) { return FBSNetRequests::Counts.FindRef(TEXT("combat.kills_") + FBSNetRequests::HeroCountName(Hero->GetOwner())); };
	TArray<FLearner> Heroes;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (const UBSCombatComponent* Hero = Controller ? UBSCombatSubsystem::GetCombatOf(Controller->GetPawn()) : nullptr)
		{
			Heroes.Add({ Hero, Hero->GetExperience(), KillsOf(Hero) });
		}
	}
	// The creature: the nearest to the leader (for "second", to the second player) that nobody has struck, half as near as a
	// kill is shared. For "far" it is put away first (a server has no creatures where no player is).
	const double Share = FBSPartyQuestion::KillShareRadius();
	const FVector Middle = bSecond ? Second->GetActorLocation() : Leader->GetActorLocation();
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	UBSCombatComponent* Foe = nullptr;
	double Nearest = FMath::Square(Share * 0.5);
	for (UBSCombatComponent* Unit : Units)
	{
		const FBSCreatureSpec* Creature = Unit ? Unit->GetCreatureSpec() : nullptr;
		const double Square = Unit ? FVector::DistSquared2D(Unit->GetUnitLocation(), Middle) : 0.0;
		if (Creature && Creature->Experience > 0 && !Unit->IsDead() && !Unit->GetTagger() && Unit->GetOwner() && Square < Nearest)
		{
			Nearest = Square;
			Foe = Unit;
		}
	}
	if (!Foe)
	{
		OutSaid = FString::Printf(TEXT("no living creature there among %d units"), Units.Num());
		return false;
	}
	if (bFar)
	{
		Foe->GetOwner()->SetActorLocation(Foe->GetOwner()->GetActorLocation() + FVector(0.0, Share * 2.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	}
	// He strikes from beside it in each case, and stands where he stood again after: his own distance must count for nothing.
	const FVector Stood = Striker->GetOwner()->GetActorLocation();
	Striker->GetOwner()->SetActorLocation(Foe->GetOwner()->GetActorLocation() + FVector(150.0, 0.0, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	const FVector Place = Foe->GetUnitLocation();
	const FString FoeName = Foe->GetUnitName();
	const double His = FVector::Dist2D(Striker->GetUnitLocation(), Place);
	const int32 HeHad = Striker->GetExperience();
	// (The first blow makes it his, the second kills it.)
	Foe->ApplyDamage(1.f, Striker, TEXT("a_tests_hand"));
	const bool bHisFirst = Foe->GetTagger() == Striker && !Foe->IsDead();
	Foe->ApplyDamage(Foe->GetMaxHealth() * 10.f, Striker, TEXT("a_tests_hand"));
	const bool bDead = Foe->IsDead();
	Striker->GetOwner()->SetActorLocation(Stood, false, nullptr, ETeleportType::TeleportPhysics);
	// Whose kill it must be: near, the leader's, and each of the party's players learns of it; second, the second one's (his
	// level says what he learns: at 12 nothing of a creature of level 1), and nobody else learns; far, nobody's at all.
	bool bRight = bDead && bHisFirst && His < Share * 0.1 && Striker->GetExperience() == HeHad;   // (he takes nothing)
	FString Who;
	int32 OfThem = 0;
	for (const FLearner& Each : Heroes)
	{
		OfThem += (Each.Hero->GetOwner() == Leader || Each.Hero->GetOwner() == Second) ? 1 : 0;
		const int32 More = Each.Hero->GetExperience() - Each.Before;
		const double Apart = FVector::Dist2D(Each.Hero->GetUnitLocation(), Place);
		const int32 Kills = KillsOf(Each.Hero) - Each.Kills;
		const bool bOwner = Each.Hero->GetOwner() == (bFar ? nullptr : bSecond ? Second : Leader);
		const bool bNear = !bFar && (bOwner || !bSecond);
		bRight &= Kills == (bOwner ? 1 : 0) && (bNear ? Apart < Share : Apart > Share * 1.2) && (bSecond && bOwner ? More >= 0 : (More > 0) == bNear);
		Who += FString::Printf(TEXT("; %s, %.0f m away, %+d experience, %d kill"), *Each.Hero->GetUnitName(), Apart / 100.0, More, Kills);
	}
	OutSaid = FString::Printf(TEXT("%s, %.0f m from him, %s, is %s%s"), *FoeName, His / 100.0, bHisFirst ? TEXT("struck by him first") : TEXT("NOT his first"), bDead ? TEXT("dead") : TEXT("alive still"), *Who);
	return bRight && OfThem == 2;
}

#endif
