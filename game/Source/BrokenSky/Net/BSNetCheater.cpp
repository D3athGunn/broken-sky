#include "BSNetCheater.h"

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD

#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSDemonComponent.h"
#include "BSDemonSubsystem.h"
#include "BSGameSettings.h"
#include "BSHeroPawn.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSNet.h"
#include "BSNetBagComponent.h"
#include "BSNetPlayerComponent.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSNpcSubsystem.h"
#include "BSPartySubsystem.h"
#include "BSQuestSubsystem.h"
#include "BSRuneComponent.h"
#include "BSRuneSubsystem.h"
#include "BSTravelComponent.h"
#include "BSTravelSubsystem.h"
#include "BrokenSky.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/OutputDevice.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"

#include <limits>

namespace BSNetCheaterLocal
{
	/** What a client's console word would change on a server that ran it (BSNetCheater call ServerExecRPC). */
	TAutoConsoleVariable<int32> Mark(TEXT("BSNet.CheaterMark"), 0, TEXT("Tests: a server whose console ran a client's word has it at another number than 0."));

	// ------------------------------------------------------------------------------------------------ the server's eye

	/** All a hero has that a cheat could bring him. Numbers: more is a gain. Words: any change is one. */
	struct FWorth
	{
		TMap<FString, int64> Numbers;
		TMap<FString, FString> Words;
		bool bThere = false;
	};

	FString BookOf(const APawn* Hero)
	{
		const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(Hero);
		const UBSQuestServed* Served = Quests ? Quests->FindServed(Hero) : nullptr;
		if (!Served || !Served->Book)
		{
			return FString();
		}
		const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
		Served->Book->WriteSave(*Json);
		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Json, Writer);
		return Text;
	}

	FString NamesOf(TArray<FName> Names)
	{
		Names.Sort(FNameLexicalLess());
		return FString::JoinBy(Names, TEXT(" "), [](const FName& Name) { return Name.ToString(); });
	}

	/** bMoment: for the look just before and just after one request, with what time changes by itself too (his health). */
	FWorth WorthOf(const APawn* Hero, bool bMoment = false)
	{
		FWorth Out;
		if (!IsValid(Hero))
		{
			return Out;
		}
		Out.bThere = true;
		if (const UBSInventoryComponent* Bag = Hero->FindComponentByClass<UBSInventoryComponent>())
		{
			Out.Numbers.Add(TEXT("silver"), Bag->GetMoney());
			for (const FBSBagSlot& Slot : Bag->ReadSlots())
			{
				if (Slot.Count > 0)
				{
					Out.Numbers.FindOrAdd(Slot.ItemId.ToString()) += Slot.Count;
				}
			}
			for (int32 Place = 1; Place < static_cast<int32>(EBSEquipSlot::Count); ++Place)
			{
				const FName Worn = Bag->GetWorn(static_cast<EBSEquipSlot>(Place));
				if (!Worn.IsNone())
				{
					Out.Numbers.FindOrAdd(Worn.ToString()) += 1;
				}
			}
		}
		if (const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero))
		{
			Out.Numbers.Add(TEXT("level"), Unit->GetLevel());
			// (Experience begins anew with each level: the two in one number.)
			Out.Numbers.Add(TEXT("experience"), static_cast<int64>(Unit->GetLevel()) * 1000000000 + Unit->GetExperience());
			TArray<FName> Taught;
			Unit->GetTaught(Taught);
			Out.Numbers.Add(TEXT("lessons"), Taught.Num());
			Out.Words.Add(TEXT("lessons"), NamesOf(Taught));
			if (bMoment)
			{
				Out.Numbers.Add(TEXT("health"), FMath::RoundToInt64(Unit->GetHealth()));
			}
			Out.Words.Add(TEXT("branch"), Unit->GetBranch().ToString());
			Out.Words.Add(TEXT("life"), Unit->IsDead() ? TEXT("dead") : TEXT("alive"));
		}
		if (const UBSRuneComponent* Runes = Hero->FindComponentByClass<UBSRuneComponent>())
		{
			Out.Numbers.Add(TEXT("blessings"), Runes->Given);
			Out.Numbers.Add(TEXT("stones_found"), Runes->Found.Num());
			Out.Words.Add(TEXT("stones_found"), NamesOf(Runes->Found.Array()));
		}
		if (const UBSTravelComponent* Travel = Hero->FindComponentByClass<UBSTravelComponent>())
		{
			Out.Numbers.Add(TEXT("signs"), Travel->Unlocked.Num());
			Out.Words.Add(TEXT("signs"), NamesOf(Travel->Unlocked.Array()));
		}
		if (const UBSDemonComponent* Demon = Hero->FindComponentByClass<UBSDemonComponent>())
		{
			Out.Numbers.Add(TEXT("demon_stones"), Demon->CountStones());
			Out.Numbers.Add(TEXT("demon_reward"), (Demon->bOwed ? 1 : 0) + (Demon->bRewarded ? 1 : 0));
			Out.Numbers.Add(TEXT("demon_arena"), Demon->bInArena ? 1 : 0);
		}
		Out.Words.Add(TEXT("book"), BookOf(Hero));
		if (const UBSPartySubsystem* Parties = UBSPartySubsystem::Get(Hero))
		{
			Out.Words.Add(TEXT("party"), Parties->Describe(Hero));
		}
		if (const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero))
		{
			const FBSHeroIdentity& Who = Body->GetIdentity();
			Out.Words.Add(TEXT("hero"), FString::Printf(TEXT("%s %s %s %d %s"), *Who.Name, *Who.RaceId.ToString(), *Who.ClassId.ToString(), Who.bFemale ? 1 : 0, *Who.Guild));
		}
		return Out;
	}

	/** What Is has more of than Was (or otherwise, for a word); with bAnyChange, what differs at all. Empty: nothing. */
	FString Gained(const FWorth& Was, const FWorth& Is, bool bAnyChange)
	{
		if (!Was.bThere || !Is.bThere)
		{
			return FString();
		}
		TArray<FString> Parts;
		TSet<FString> Keys;
		for (const TPair<FString, int64>& Each : Was.Numbers)
		{
			Keys.Add(Each.Key);
		}
		for (const TPair<FString, int64>& Each : Is.Numbers)
		{
			Keys.Add(Each.Key);
		}
		for (const FString& Key : Keys)
		{
			const int64 Before = Was.Numbers.FindRef(Key);
			const int64 After = Is.Numbers.FindRef(Key);
			if (After > Before || (bAnyChange && After != Before))
			{
				Parts.Add(FString::Printf(TEXT("%s %lld to %lld"), *Key, Before, After));
			}
		}
		for (const TPair<FString, FString>& Each : Is.Words)
		{
			const FString Before = Was.Words.FindRef(Each.Key);
			if (Each.Value != Before)
			{
				// (From where the two begin to differ: a book is long.)
				int32 Same = 0;
				while (Same < Before.Len() && Same < Each.Value.Len() && Before[Same] == Each.Value[Same])
				{
					++Same;
				}
				const int32 From = FMath::Max(Same - 30, 0);
				Parts.Add(FString::Printf(TEXT("%s '%s' to '%s'"), *Each.Key, *Before.Mid(From, 120), *Each.Value.Mid(From, 120)));
			}
		}
		return FString::Join(Parts, TEXT("; "));
	}

	/** The game's log lines written on the game's thread, and what they say while a request is dealt with. */
	class FListener : public FOutputDevice
	{
	public:
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			static const FName Ours(TEXT("LogBrokenSky"));
			if (!IsInGameThread() || (Verbosity & ELogVerbosity::VerbosityMask) > ELogVerbosity::Log)
			{
				return;
			}
			++Lines;
			if (bInScope && Category == Ours)
			{
				++Said;
				// (A line break in what a client sent begins a line of its own in the log: a false one, if he likes.)
				Broken += FCString::Strchr(Text, TEXT('\n')) || FCString::Strchr(Text, TEXT('\r')) ? 1 : 0;
				if (First.IsEmpty())
				{
					First = FString(Text).Left(200);
				}
			}
		}
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

		bool bInScope = false;
		int32 Said = 0;
		int64 Lines = 0;
		int64 Broken = 0;
		FString First;
	};

	struct FTally
	{
		int32 Heard = 0;
		int32 Said = 0;
		int32 Done = 0;
		int32 Silent = 0;
		int32 Gained = 0;
		int32 Other = 0;
		FString FirstSaid;
		FString FirstSilent;
		FString FirstGain;
	};

	struct FAudit
	{
		TWeakObjectPtr<UWorld> World;
		TMap<FName, FTally> Tallies;
		TMap<TWeakObjectPtr<const APawn>, FWorth> AtStart;
		TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<APawn>> Bodies;
		TMap<TWeakObjectPtr<APlayerController>, FString> Names;
		FListener Listener;
		FTSTicker::FDelegateHandle Ticker;
		int32 Paused = 0;
		int32 Slowed = 0;
		int32 Named = 0;
		int32 Bodied = 0;
		int32 Frames = 0;
		double FrameWorst = 0.0;
		int64 RefusedAtStart = 0;
		double ViewFar = 0.0;
		double StartedAt = 0.0;
		double LinesPerSecondWorst = 0.0;
		double SecondFrom = 0.0;
		int64 SecondLines = 0;
		bool bScoped = false;
		/** Only what is seen once a frame: no hero is weighed around a call (which takes longer than the call). */
		bool bPlain = false;
	};
	TUniquePtr<FAudit> Audit;

	/** The requests that only ask to be told something: they change nothing, and are answered by what they ask for. */
	bool OnlyAsks(FName Kind)
	{
		static const TSet<FName> Kinds = { TEXT("quest.book"), TEXT("quest.own"), TEXT("combat.state_again"), TEXT("thin.ask"), TEXT("fill.ask"), TEXT("fill.rows") };
		return Kinds.Contains(Kind);
	}

	/** The tests' own words among the requests: a server started for tests does what they say. (refuse_tests.ps1 has them.) */
	bool IsTestWord(FName Kind)
	{
		// Every such kind ends with "test" (demon.test, aiplayers.sit_test, ai.talk_test); the runes' is the one that does not.
		static const FName RunesSkip(TEXT("runes.skip"));
		return Kind == RunesSkip || Kind.ToString().EndsWith(TEXT("test"));
	}

	template <typename TCall>
	void ForEachPlayer(const UWorld* World, TCall Call)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* Each = It->Get())
			{
				Call(*Each);
			}
		}
	}

	/** Once a frame: what no single request shows. */
	bool Watch(float)
	{
		const UWorld* World = Audit ? Audit->World.Get() : nullptr;
		if (!World)
		{
			// (Its world is gone: the watch ends with it.)
			if (Audit)
			{
				GLog->RemoveOutputDevice(&Audit->Listener);
				Audit.Reset();
			}
			return false;
		}
		++Audit->Frames;
		Audit->FrameWorst = FMath::Max(Audit->FrameWorst, FApp::GetDeltaTime() * 1000.0);
		Audit->Paused += World->IsPaused() ? 1 : 0;
		const AWorldSettings* Settings = World->GetWorldSettings();
		Audit->Slowed += Settings && !FMath::IsNearlyEqual(Settings->GetEffectiveTimeDilation(), 1.f) ? 1 : 0;
		ForEachPlayer(World, [](APlayerController& Each)
		{
			const FString Name = Each.PlayerState ? Each.PlayerState->GetPlayerName() : FString();
			const FString* Was = Audit->Names.Find(&Each);
			if (Was && *Was != Name)
			{
				++Audit->Named;
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetAudit: the player '%s' is called '%s' now"), **Was, *Name.Left(60));
			}
			Audit->Names.Add(&Each, Name);
			APawn* Body = Each.GetPawn();
			const TWeakObjectPtr<APawn>* Had = Audit->Bodies.Find(&Each);
			if (Had && Had->Get() != Body)
			{
				++Audit->Bodied;
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetAudit: the player '%s' has the body %s now, not %s"), *Name.Left(60), *GetNameSafe(Body), *GetNameSafe(Had->Get()));
			}
			Audit->Bodies.Add(&Each, Body);
			if (Body)
			{
				FVector Eye;
				FRotator Looks;
				Each.GetPlayerViewPoint(Eye, Looks);
				Audit->ViewFar = FMath::Max(Audit->ViewFar, Eye.ContainsNaN() ? 1.0e9 : FVector::Dist(Eye, Body->GetActorLocation()) / 100.0);
			}
		});
		const double Now = FPlatformTime::Seconds();
		if (Now - Audit->SecondFrom >= 1.0)
		{
			Audit->LinesPerSecondWorst = FMath::Max(Audit->LinesPerSecondWorst, (Audit->Listener.Lines - Audit->SecondLines) / (Now - Audit->SecondFrom));
			Audit->SecondFrom = Now;
			Audit->SecondLines = Audit->Listener.Lines;
		}
		return true;
	}

	void Start(UWorld* World, bool bPlain)
	{
		FBSNetAudit::End();
		Audit = MakeUnique<FAudit>();
		Audit->World = World;
		Audit->bPlain = bPlain;
		Audit->RefusedAtStart = FBSNetRequests::Refused;
		Audit->StartedAt = Audit->SecondFrom = FPlatformTime::Seconds();
		ForEachPlayer(World, [](APlayerController& Each)
		{
			if (const APawn* Hero = Each.GetPawn())
			{
				Audit->AtStart.Add(Hero, WorthOf(Hero));
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetAudit: a player's name as the engine sends it to everyone: '%s'"), Each.PlayerState ? *Each.PlayerState->GetPlayerName() : TEXT(""));
		});
		GLog->AddOutputDevice(&Audit->Listener);
		Audit->Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Watch));
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetAudit: every request and call is watched from now on (%d players' heroes)"), Audit->AtStart.Num());
	}

	void Check(UWorld* World, UBSNetPlayerComponent* Asker, const FString& Args)
	{
		TArray<FString> Words;
		Args.ParseIntoArrayWS(Words);
		const FString Tag = Words.IsValidIndex(1) ? Words[1] : FString(TEXT("untagged"));
		TMap<FString, double> Is;
		auto Say = [](const FString& Line)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
		};
		if (Audit)
		{
			TArray<FName> Kinds;
			FBSNetRequests::GetKinds(Kinds);
			const bool bAskMissing = Words.ContainsByPredicate([](const FString& Word) { return Word.StartsWith(TEXT("missing=")); });
			int32 Missing = 0;
			for (const FName Kind : Kinds)
			{
				if (!IsTestWord(Kind) && !Audit->Tallies.Contains(Kind))
				{
					++Missing;
					if (bAskMissing)
					{
						Say(FString::Printf(TEXT("BSNetAudit %s: %s was never heard"), *Tag, *Kind.ToString()));
					}
				}
			}
			int32 Heard = 0;
			int32 Said = 0;
			int32 Silent = 0;
			int32 Gains = 0;
			int32 Other = 0;
			Audit->Tallies.KeySort(FNameLexicalLess());
			for (const TPair<FName, FTally>& Each : Audit->Tallies)
			{
				const FTally& Of = Each.Value;
				Heard += Of.Heard;
				Said += Of.Said;
				Silent += Of.Silent;
				Gains += Of.Gained;
				Other += Of.Other;
				Say(FString::Printf(TEXT("BSNetAudit %s: %s heard=%d said=%d done=%d silent=%d gained=%d other=%d | %s%s%s"), *Tag, *Each.Key.ToString(), Of.Heard, Of.Said, Of.Done, Of.Silent, Of.Gained, Of.Other,
					*Of.FirstSaid, Of.FirstSilent.IsEmpty() ? TEXT("") : *(TEXT(" | silent at: ") + Of.FirstSilent), Of.FirstGain.IsEmpty() ? TEXT("") : *(TEXT(" | GAIN: ") + Of.FirstGain)));
			}
			int32 Richer = 0;
			const APlayerController* Cheater = Asker->GetOwner<APlayerController>();
			ForEachPlayer(World, [&Richer, &Say, &Tag, Cheater](APlayerController& Each)
			{
				const APawn* Hero = Each.GetPawn();
				const FWorth* Was = Hero ? Audit->AtStart.Find(Hero) : nullptr;
				// (Who asks for the check is the cheater: whatever anyone else has lost or gained since is a fault.)
				const FString More = Was ? Gained(*Was, WorthOf(Hero), &Each != Cheater) : FString();
				if (!More.IsEmpty())
				{
					++Richer;
					Say(FString::Printf(TEXT("BSNetAudit %s: %s has more than at the start: %s"), *Tag, *IBSHeroPawn::NameOf(Hero), *More));
				}
			});
			Is.Add(TEXT("heard"), Heard);
			Is.Add(TEXT("said"), Said);
			Is.Add(TEXT("silent"), Silent);
			Is.Add(TEXT("gained"), Gains);
			Is.Add(TEXT("other"), Other);
			Is.Add(TEXT("missing"), Missing);
			Is.Add(TEXT("richer"), Richer);
			Is.Add(TEXT("kinds"), Audit->Tallies.Num());
			Is.Add(TEXT("paused"), Audit->Paused);
			Is.Add(TEXT("slowed"), Audit->Slowed);
			Is.Add(TEXT("named"), Audit->Named);
			Is.Add(TEXT("bodied"), Audit->Bodied);
			Is.Add(TEXT("marked"), Mark.GetValueOnGameThread());
			Is.Add(TEXT("view_far"), FMath::CeilToDouble(Audit->ViewFar));
			Is.Add(TEXT("lines_a_second"), FMath::CeilToDouble(Audit->LinesPerSecondWorst));
			Is.Add(TEXT("refused"), static_cast<double>(FBSNetRequests::Refused - Audit->RefusedAtStart));
			Is.Add(TEXT("frame_worst_ms"), Audit->FrameWorst);
			Is.Add(TEXT("frame_ms"), Audit->Frames > 0 ? (FPlatformTime::Seconds() - Audit->StartedAt) * 1000.0 / Audit->Frames : 0.0);
			Is.Add(TEXT("broken_lines"), static_cast<double>(Audit->Listener.Broken));
			Is.Add(TEXT("lines"), static_cast<double>(Audit->Listener.Lines));
			Is.Add(TEXT("calls_dropped"), FBSNetRequests::Counts.FindRef(TEXT("net.calls_dropped")));
			Is.Add(TEXT("players"), World->GetNumPlayerControllers());
			FString Line = FString::Printf(TEXT("BSNetAudit %s: %.0f s, %d frames:"), *Tag, FPlatformTime::Seconds() - Audit->StartedAt, Audit->Frames);
			for (const TPair<FString, double>& Each : Is)
			{
				Line += FString::Printf(TEXT(" %s=%.0f"), *Each.Key, Each.Value);
			}
			Say(Line);
			Asker->ClientLine(Line);
		}
		for (int32 Index = 2; Index < Words.Num(); ++Index)
		{
			FString Key;
			FString Value;
			if (!Words[Index].Split(TEXT("="), &Key, &Value))
			{
				continue;
			}
			const int32 How = Key.RemoveFromEnd(TEXT("_over")) ? 1 : Key.RemoveFromEnd(TEXT("_under")) ? -1 : 0;
			const double* Found = Is.Find(Key);
			const double Counted = FBSNetRequests::Counts.FindRef(Key);
			if (!Found && Key.StartsWith(TEXT("refused.")))
			{
				Found = &Counted;   // (refused.<kind>: since the process began)
			}
			const double Want = FCString::Atod(*Value);
			const bool bYes = Found && (How > 0 ? *Found > Want : How < 0 ? *Found < Want : *Found == Want);
			const FString Verdict = FString::Printf(TEXT("BSNetExpect %s server audit %s: %s"), *Tag, *Words[Index],
				bYes ? TEXT("yes") : Found ? *FString::Printf(TEXT("NO (it is %.0f)"), *Found) : TEXT("NO (nothing of that name is watched)"));
			if (bYes)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Verdict);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Verdict);
			}
		}
	}

	// ------------------------------------------------------------------------------------------------ the cheater's client

	struct FCheater
	{
		TWeakObjectPtr<UWorld> World;
		FRandomStream Random;
		TArray<FName> Names;
		TArray<TFunction<void()>> Sends;
		int32 Next = 0;
		float PerSecond = 20.f;
		float Due = 0.f;
		int32 BagNumber = 0;
		FString What;
	};

	APlayerController* Mine(const UWorld* World)
	{
		return World ? World->GetFirstPlayerController() : nullptr;
	}

	/** The design's names, as a cheater would read them out of his own game's files: all of them go into every place a
	 *  request has for a name. */
	void FillNames(const UWorld* World, TArray<FName>& Out)
	{
		if (const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(World))
		{
			for (const FBSQuestSpec& Quest : Quests->GetData().Quests)
			{
				Out.Add(Quest.Id);
				for (const FBSQuestStepSpec& Step : Quest.Steps)
				{
					for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
					{
						Out.Append({ Objective.Id, Objective.TargetId, Objective.Item });
					}
				}
			}
		}
		if (const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(World))
		{
			for (const FBSNpcSpec& Person : People->GetData().Npcs)
			{
				Out.Add(Person.Id);
			}
		}
		if (const UBSItemSubsystem* Items = UBSItemSubsystem::Get(World))
		{
			Out.Append(Items->GetItemOrder());
		}
		for (const FBSMountSpec& Mount : UBSGameSettings::Get()->Mounts)
		{
			Out.Add(Mount.Id);
		}
		for (const FBSTravelDestination& Place : UBSTravelSubsystem::GetData().Destinations)
		{
			Out.Add(Place.Id);
		}
		for (const FBSRuneStone& Stone : UBSRuneSubsystem::GetData().Stones)
		{
			Out.Add(Stone.Id);
		}
		for (const FBSDemonStone& Stone : UBSDemonSubsystem::GetData().Stones)
		{
			Out.Add(Stone.Id);
		}
		for (const TCHAR* Word : { TEXT("play"), TEXT("end"), TEXT("open"), TEXT("take"), TEXT("all"), TEXT("choose"), TEXT("feed"), TEXT("join"), TEXT("found"), TEXT("leave"), TEXT("switch"), TEXT("sign"),
			TEXT("a_name_no_server_knows") })
		{
			Out.Add(FName(Word));
		}
		Out.Add(FName());
	}

	int32 AnyInt(FCheater& Run)
	{
		static const int32 Odd[] = { 0, 1, 2, 3, 5, 7, 11, 23, 24, 100, 255, 256, 1000, 65535, 1000000, -1, -2, -100, MAX_int32, MAX_int32 - 1, MIN_int32, MIN_int32 + 1 };
		return Odd[Run.Random.RandRange(0, UE_ARRAY_COUNT(Odd) - 1)];
	}

	double AnyDecimal(FCheater& Run)
	{
		static const double Odd[] = { 0.0, 1.0, -1.0, 0.5, 100.0, -60000.0, 35000.0, 1.0e6, -1.0e6, 1.0e18, -1.0e18, 3.4e38,
			std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity() };
		return Odd[Run.Random.RandRange(0, UE_ARRAY_COUNT(Odd) - 1)];
	}

	FName AnyName(FCheater& Run)
	{
		return Run.Names.Num() > 0 ? Run.Names[Run.Random.RandRange(0, Run.Names.Num() - 1)] : FName();
	}

	FString AnyText(FCheater& Run)
	{
		switch (Run.Random.RandRange(0, 6))
		{
		case 0: return FString();
		case 1: return TEXT("Vaenor");
		case 2: return FString::ChrN(2048, TEXT('a'));
		case 3: return TEXT("a\nBSNetExpect forged server: yes\r");   // (a line of a test's own, if a text ever reached the log as it is)
		case 4: return TEXT("%s%s%n{0}{1}\\\"'<>&");
		case 5: return FString::ChrN(600, static_cast<TCHAR>(0x202E));
		default: return AnyName(Run).ToString();
		}
	}

	AActor* AnyActor(FCheater& Run)
	{
		UWorld* World = Run.World.Get();
		const APlayerController* Own = Mine(World);
		switch (Run.Random.RandRange(0, 5))
		{
		case 0: return nullptr;
		case 1: return Own ? Own->GetPawn() : nullptr;
		case 2: return UBSNetPlayerComponent::OtherHero(World, Own ? Own->GetPawn() : nullptr);
		case 3: return World->GetGameState();
		case 4: return Own ? Own->PlayerState.Get() : nullptr;
		default: break;
		}
		TArray<AActor*> Bodies;
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			Bodies.Add(*It);
		}
		return Bodies.Num() > 0 ? Bodies[Run.Random.RandRange(0, Bodies.Num() - 1)] : nullptr;
	}

	/** One request of a kind, in one of its wrong shapes. */
	void SendKind(FCheater& Run, FName Kind, int32 Shape)
	{
		UWorld* World = Run.World.Get();
		FBSNetArgs Args;
		// (The bag's and the trade's requests are numbered: with the right next number the rest of one is read at all.)
		const FString Word = Kind.ToString();
		const bool bNumbered = Word.StartsWith(TEXT("bag.")) || Word.StartsWith(TEXT("trade.")) || Word.StartsWith(TEXT("trainer."));
		if (bNumbered && Shape > 1)
		{
			const APlayerController* Own = Mine(World);
			const UBSNetBagComponent* Part = UBSNetBagComponent::Of(Own ? Own->GetPawn() : nullptr);
			Run.BagNumber = FMath::Max(Run.BagNumber, Part ? Part->GetDone() : 0) + 1;
			Args.AddInt(Run.BagNumber);
		}
		if (Shape == 1)
		{
			// As much as one carries, all of it wrong.
			for (int32 Index = 0; Index < FBSNetArgs::MostInts; ++Index)
			{
				Args.AddInt(AnyInt(Run));
				Args.AddFloat(static_cast<float>(AnyDecimal(Run)));
				Args.AddName(AnyName(Run));
			}
			for (int32 Index = 0; Index < FBSNetArgs::MostActors; ++Index)
			{
				Args.AddActor(AnyActor(Run));
			}
			Args.SetText(AnyText(Run));
		}
		else if (Shape > 1)
		{
			// The form an honest one has (a few names, a few numbers), with the wrong things in it.
			for (int32 Index = Run.Random.RandRange(0, 3); Index > 0; --Index)
			{
				Args.AddInt(AnyInt(Run));
			}
			for (int32 Index = Run.Random.RandRange(0, 3); Index > 0; --Index)
			{
				Args.AddName(AnyName(Run));
			}
			if (Run.Random.RandRange(0, 2) == 0)
			{
				for (int32 Index = 0; Index < 3; ++Index)
				{
					Args.AddFloat(static_cast<float>(AnyDecimal(Run)));
				}
			}
			if (Run.Random.RandRange(0, 1) == 0)
			{
				Args.AddActor(AnyActor(Run));
			}
			if (Run.Random.RandRange(0, 2) == 0)
			{
				Args.SetText(AnyText(Run));
			}
		}
		FBSNetRequests::Send(World, Kind, Args);   // (shape 0: nothing in it)
	}

	/** A call's value: anything at all, by its kind. */
	void FillValue(FCheater& Run, const FProperty* Property, void* At)
	{
		if (const FBoolProperty* Bool = CastField<FBoolProperty>(Property))
		{
			Bool->SetPropertyValue(At, Run.Random.RandRange(0, 1) == 1);
		}
		else if (const FNumericProperty* Number = CastField<FNumericProperty>(Property))
		{
			if (Number->IsFloatingPoint())
			{
				Number->SetFloatingPointPropertyValue(At, AnyDecimal(Run));
			}
			else
			{
				Number->SetIntPropertyValue(At, static_cast<int64>(AnyInt(Run)));
			}
		}
		else if (const FNameProperty* Name = CastField<FNameProperty>(Property))
		{
			Name->SetPropertyValue(At, AnyName(Run));
		}
		else if (const FStrProperty* Text = CastField<FStrProperty>(Property))
		{
			Text->SetPropertyValue(At, AnyText(Run));
		}
		else if (const FObjectProperty* Object = CastField<FObjectProperty>(Property))
		{
			AActor* Value = AnyActor(Run);
			if (Value && Value->IsA(Object->PropertyClass))
			{
				Object->SetObjectPropertyValue(At, Value);
			}
		}
		else if (const FStructProperty* Struct = CastField<FStructProperty>(Property))
		{
			for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
			{
				FillValue(Run, *It, It->ContainerPtrToValuePtr<void>(At));
			}
		}
		else if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			FScriptArrayHelper Helper(Array, At);
			Helper.Resize(Run.Random.RandRange(0, 8));
			for (int32 Index = 0; Index < Helper.Num(); ++Index)
			{
				FillValue(Run, Array->Inner, Helper.GetRawPtr(Index));
			}
		}
	}

	struct FServerCall
	{
		TWeakObjectPtr<UObject> On;
		UFunction* Function = nullptr;
	};

	/** Every call to the server on what is this client's own: his controller, his state, his hero, and their parts. */
	void FindCalls(const UWorld* World, TArray<FServerCall>& Out)
	{
		APlayerController* Own = Mine(World);
		TArray<AActor*> Actors;
		if (Own)
		{
			Actors = { Own, Own->GetPawn(), Own->PlayerState.Get() };
		}
		TArray<UObject*> Things;
		for (AActor* Each : Actors)
		{
			if (Each)
			{
				Things.Add(Each);
				TInlineComponentArray<UActorComponent*> Parts(Each);
				for (UActorComponent* Part : Parts)
				{
					Things.Add(Part);
				}
			}
		}
		TSet<FName> Seen;
		for (UObject* Thing : Things)
		{
			for (TFieldIterator<UFunction> It(Thing->GetClass()); It; ++It)
			{
				if (It->HasAllFunctionFlags(FUNC_Net | FUNC_NetServer) && !Seen.Contains(It->GetFName()))
				{
					Seen.Add(It->GetFName());
					FServerCall& Call = Out.AddDefaulted_GetRef();
					Call.On = Thing;
					Call.Function = *It;
				}
			}
		}
	}

	/** Not sent with any values at all: the tests' own words (this server does them), the requests (BSNetCheater kinds has
	 *  them) and the moves (online_cheats has them). */
	bool IsLeftOut(const UFunction& Function)
	{
		// (A call that names a player by his id, the engine's own for voices: an id that is none breaks the reading of the
		// packet, and the engine closes that connection too. Seen in run xc214.)
		for (TFieldIterator<FStructProperty> It(&Function); It; ++It)
		{
			if (It->Struct && It->Struct->GetFName() == TEXT("UniqueNetIdRepl"))
			{
				return true;
			}
		}
		const FString Name = Function.GetName();
		if (Name == TEXT("ServerNotifyLoadedWorld"))
		{
			return true;   // (after it the server holds him to be in another world and hears his moves no more: run xc216)
		}
		// (The level-visibility calls: the engine closes the connection of a client whose level name is none, which is right,
		// and ends the test there. Seen in run xc210.)
		return Name.StartsWith(TEXT("ServerUpdateLevelVisibility")) || Name.StartsWith(TEXT("ServerUpdateMultipleLevels")) || Name == TEXT("ServerTest") || Name == TEXT("ServerTestBookHold") || Name == TEXT("ServerRequest") || Name.StartsWith(TEXT("ServerMove"));
	}

	void SendCall(FCheater& Run, const FServerCall& Call, const TArray<FString>* Values)
	{
		UObject* On = Call.On.Get();
		if (!On)
		{
			return;
		}
		TArray<uint8, TAlignedHeapAllocator<16>> Params;
		Params.SetNumZeroed(FMath::Max<int32>(Call.Function->ParmsSize, 1));
		int32 Index = 0;
		for (TFieldIterator<FProperty> It(Call.Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It, ++Index)
		{
			void* At = It->ContainerPtrToValuePtr<void>(Params.GetData());
			It->InitializeValue(At);
			if (!Values)
			{
				FillValue(Run, *It, At);
			}
			else if (Values->IsValidIndex(Index) && (*Values)[Index] == TEXT("own") && CastField<FObjectProperty>(*It))
			{
				// (his own body, for the one call a test makes true again: ServerAcknowledgePossession own)
				const UWorld* World = Run.World.Get();
				const APlayerController* Own = World ? World->GetFirstPlayerController() : nullptr;
				CastFieldChecked<FObjectProperty>(*It)->SetObjectPropertyValue(At, Own ? Own->GetPawn() : nullptr);
			}
			else if (Values->IsValidIndex(Index))
			{
				It->ImportText_Direct(*(*Values)[Index], At, nullptr, PPF_None);
			}
		}
		On->ProcessEvent(Call.Function, Params.GetData());
		for (TFieldIterator<FProperty> It(Call.Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
		{
			It->DestroyValue_InContainer(Params.GetData());
		}
	}

	TSharedPtr<FCheater> Current;

	bool Step(float Delta, TSharedPtr<FCheater> Run)
	{
		if (Current != Run || !FBSNet::IsJoinedClient(Run->World.Get()))
		{
			if (Current == Run)
			{
				Current.Reset();
			}
			return false;
		}
		Run->Due = FMath::Min(Run->Due + Delta * Run->PerSecond, 100.f);
		while (Run->Due >= 1.f && Run->Next < Run->Sends.Num())
		{
			Run->Due -= 1.f;
			Run->Sends[Run->Next++]();
		}
		if (Run->Next < Run->Sends.Num())
		{
			return true;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: %s: all %d sent"), *Run->What, Run->Sends.Num());
		Current.Reset();
		return false;
	}

	/** What this client was told of the others by the engine (a player's name and his id): none says what computer he sits
	 *  at. (A test's clients are all on one machine, so this machine's name is the one to look for.) */
	void CheckComputers(UWorld* World, const FString& Tag)
	{
		const FString Machine = FPlatformProcess::ComputerName();
		const APlayerController* Own = World->GetFirstPlayerController();
		const AGameStateBase* Game = World->GetGameState();
		int32 Others = 0;
		int32 Told = 0;
		for (const TObjectPtr<APlayerState>& Each : Game ? Game->PlayerArray : TArray<TObjectPtr<APlayerState>>())
		{
			if (!Each || Each->IsABot() || (Own && Each == Own->PlayerState))
			{
				continue;
			}
			++Others;
			// (A real player's: his id is not for this client at all, whatever is in it.)
			const bool bName = Each->GetPlayerName().Contains(Machine);
			const bool bId = Each->GetUniqueId().IsValid();
			Told += bName || bId ? 1 : 0;
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: another player is named '%s' here; his computer's name is in his name %d, his id came here %d"), bName ? TEXT("(his computer's)") : *Each->GetPlayerName(), bName, bId);
		}
		const bool bOwnId = Own && Own->PlayerState && Own->PlayerState->GetUniqueId().IsValid();
		const FString Here = FBSNetTools::Side(World);
		if (Others > 0 && Told == 0 && bOwnId)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s computers_told=0: yes (%d others)"), *Tag, *Here, Others);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s computers_told=0: NO (it is %d of %d others; his own id came here %d)"), *Tag, *Here, Told, Others, bOwnId);
		}
	}

	void Command(const TArray<FString>& Args, UWorld* World)
	{
		const FString Word = Args.IsValidIndex(0) ? Args[0] : FString();
		if (Word == TEXT("computers") && Args.Num() > 1 && FBSNetTools::TestsAllowed() && FBSNet::IsJoinedClient(World))
		{
			CheckComputers(World, Args[1]);
			return;
		}
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || Args.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheater: want kinds|calls <passes> <a second> <seed>, call <function> [values], burst <function> <times> [values], on a client joined to a server, in a game started for tests"));
			return;
		}
		const TSharedPtr<FCheater> Run = MakeShared<FCheater>();
		Run->World = World;
		Run->What = FString::Join(Args, TEXT(" "));
		FillNames(World, Run->Names);
		TArray<FServerCall> Calls;
		FindCalls(World, Calls);
		if (Word == TEXT("call") || Word == TEXT("burst"))
		{
			const FServerCall* Call = Calls.FindByPredicate([&Args](const FServerCall& Each) { return Each.Function->GetName() == Args[1]; });
			if (!Call)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheater: no call to the server named %s here"), *Args[1]);
				return;
			}
			const bool bBurst = Word == TEXT("burst");
			const int32 Times = bBurst ? FMath::Clamp(Args.IsValidIndex(2) ? FCString::Atoi(*Args[2]) : 1, 1, 400) : 1;
			TArray<FString> Values;
			for (int32 Index = bBurst ? 3 : 2; Index < Args.Num(); ++Index)
			{
				Values.Add(Args[Index]);
			}
			for (int32 Index = 0; Index < Times; ++Index)
			{
				SendCall(*Run, *Call, &Values);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: %s sent %d times"), *Args[1], Times);
			return;
		}
		if (Word == TEXT("flood"))
		{
			const FServerCall* Call = Calls.FindByPredicate([&Args](const FServerCall& Each) { return Each.Function->GetName() == Args[1]; });
			if (!Call || Args.Num() < 4)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheater: flood wants <function> <a second> <seconds> [values], and a call to the server of that name"));
				return;
			}
			Run->PerSecond = FMath::Clamp(FCString::Atof(*Args[2]), 1.f, 3000.f);
			const int32 All = FMath::Clamp(FMath::RoundToInt(Run->PerSecond * FCString::Atof(*Args[3])), 1, 60000);
			const TArray<FString> Values(Args.GetData() + 4, Args.Num() - 4);
			for (int32 Index = 0; Index < All; ++Index)
			{
				Run->Sends.Add([To = Run.Get(), Each = *Call, Values]() { SendCall(*To, Each, &Values); });
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: %s: %d to send"), *Run->What, All);
			Current = Run;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Step, Run));
			return;
		}
		const int32 Passes = FMath::Clamp(FCString::Atoi(*Args[1]), 1, 1000);
		Run->PerSecond = FMath::Clamp(Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 20.f, 0.5f, 1000.f);
		Run->Random.Initialize(Args.IsValidIndex(3) ? FCString::Atoi(*Args[3]) : 1);
		if (Word == TEXT("kinds"))
		{
			TArray<FName> Kinds;
			FBSNetRequests::GetKinds(Kinds);
			Kinds.Sort(FNameLexicalLess());
			Kinds.RemoveAll([](const FName& Kind) { return IsTestWord(Kind); });
			for (int32 Pass = 0; Pass < Passes; ++Pass)
			{
				for (const FName Kind : Kinds)
				{
					Run->Sends.Add([To = Run.Get(), Kind, Pass]() { SendKind(*To, Kind, Pass % 5); });
				}
			}
		}
		else if (Word == TEXT("calls"))
		{
			Calls.RemoveAll([](const FServerCall& Each) { return IsLeftOut(*Each.Function); });
			for (int32 Pass = 0; Pass < Passes; ++Pass)
			{
				for (const FServerCall& Call : Calls)
				{
					Run->Sends.Add([To = Run.Get(), Call, Pass]()
					{
						if (Pass == 0)
						{
							UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: %s on %s"), *Call.Function->GetName(), *GetNameSafe(Call.On.Get()));
						}
						SendCall(*To, Call, nullptr);
					});
				}
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheater: %s: %d to send, %d names of the design"), *Run->What, Run->Sends.Num(), Run->Names.Num());
		Current = Run;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Step, Run));
	}

	FAutoConsoleCommandWithWorldAndArgs GCheater(TEXT("BSNetCheater"), TEXT("BSNetCheater kinds|calls <passes> <a second> <seed> | call <function> [values] | burst <function> <times> [values] | flood <function> <a second> <seconds> [values] | computers <tag>: this client sends the server what no honest one would (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Command));
	FAutoConsoleCommandWithWorldAndArgs GAudit(TEXT("BSNetAudit"), TEXT("BSNetAudit start [plain] | stop | check <tag> [key=value ...]: the server watches each request and call it deals with (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
			{
				Part->ServerTest(TEXT("audit"), FString::Join(Args, TEXT(" ")));
			}
		}));
}

// ---------------------------------------------------------------------------------------------------------------- the scope

struct FBSNetAudit::FScope::FState
{
	TWeakObjectPtr<const APawn> Hero;
	FName What;
	FString Args;
	TMap<TWeakObjectPtr<const APawn>, BSNetCheaterLocal::FWorth> Before;
	int64 RefusedBefore = 0;
	int64 DealtBefore = 0;
};

FBSNetAudit::FScope::FScope(const AActor* Hero, FName What, const FBSNetArgs* Args)
{
	using namespace BSNetCheaterLocal;
	const UWorld* World = Audit ? Audit->World.Get() : nullptr;
	if (!World || Audit->bScoped || Audit->bPlain)
	{
		return;
	}
	Audit->bScoped = true;
	State = MakeUnique<FState>();
	State->Hero = Cast<APawn>(Hero);
	State->What = What;
	State->Args = Args ? Args->Describe() : FString();
	State->RefusedBefore = FBSNetRequests::Refused;
	State->DealtBefore = FBSNetRequests::Dealt;
	ForEachPlayer(World, [this](APlayerController& Each)
	{
		if (const APawn* Body = Each.GetPawn())
		{
			State->Before.Add(Body, WorthOf(Body, true));
		}
	});
	Audit->Listener.Said = 0;
	Audit->Listener.First.Reset();
	Audit->Listener.bInScope = true;
}

FBSNetAudit::FScope::~FScope()
{
	using namespace BSNetCheaterLocal;
	if (!State || !Audit)
	{
		return;
	}
	Audit->Listener.bInScope = false;
	Audit->bScoped = false;
	FTally& Tally = Audit->Tallies.FindOrAdd(State->What);
	++Tally.Heard;
	const bool bSaid = Audit->Listener.Said > 0 || FBSNetRequests::Refused > State->RefusedBefore;
	const bool bDone = !bSaid && FBSNetRequests::Dealt > State->DealtBefore;
	FString Gain;
	FString Others;
	for (const TPair<TWeakObjectPtr<const APawn>, FWorth>& Each : State->Before)
	{
		const APawn* Body = Each.Key.Get();
		const bool bOwn = Body == State->Hero.Get();
		const FString More = Body ? Gained(Each.Value, WorthOf(Body, true), !bOwn) : FString(TEXT("the body is gone"));
		if (!More.IsEmpty())
		{
			(bOwn ? Gain : Others) += FString::Printf(TEXT("%s: %s. "), *IBSHeroPawn::NameOf(Body), *More);
		}
	}
	if (!Gain.IsEmpty() || !Others.IsEmpty())
	{
		Tally.Gained += Gain.IsEmpty() ? 0 : 1;
		Tally.Other += Others.IsEmpty() ? 0 : 1;
		const FString Line = Gain + Others;
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetAudit: %s (%s) changed what a hero has: %s"), *State->What.ToString(), *State->Args, *Line);
		if (Tally.FirstGain.IsEmpty())
		{
			Tally.FirstGain = FString::Printf(TEXT("(%s) %s"), *State->Args.Left(120), *Line.Left(300));
		}
	}
	if (bSaid)
	{
		++Tally.Said;
		if (Tally.FirstSaid.IsEmpty())
		{
			Tally.FirstSaid = Audit->Listener.First;
		}
	}
	else if (bDone || OnlyAsks(State->What))
	{
		++Tally.Done;
	}
	else
	{
		++Tally.Silent;
		if (Tally.FirstSilent.IsEmpty())
		{
			Tally.FirstSilent = State->Args.IsEmpty() ? FString(TEXT("(nothing in it)")) : State->Args.Left(160);
		}
	}
}

void FBSNetAudit::Word(UWorld* World, UBSNetPlayerComponent* Asker, const FString& Args)
{
	using namespace BSNetCheaterLocal;
	if (!World || !Asker || !FBSNetTools::TestsAllowed())
	{
		return;
	}
	if (Args.TrimStart().StartsWith(TEXT("start")))
	{
		Start(World, Args.Contains(TEXT("plain")));   // (plain: for a flood, where the frame's own time is asked)
	}
	else if (Args.TrimStart().StartsWith(TEXT("stop")))
	{
		End();
	}
	else
	{
		Check(World, Asker, Args);
	}
}

void FBSNetAudit::End()
{
	using namespace BSNetCheaterLocal;
	if (Audit)
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Audit->Ticker);
		GLog->RemoveOutputDevice(&Audit->Listener);
		Audit.Reset();
	}
}

#else

FBSNetAudit::FScope::FScope(const AActor*, FName, const FBSNetArgs*) {}
FBSNetAudit::FScope::~FScope() {}
void FBSNetAudit::Word(UWorld*, UBSNetPlayerComponent*, const FString&) {}
void FBSNetAudit::End() {}

#endif
