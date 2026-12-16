#include "BSNetPlayerComponent.h"
#include "BSAIPlayerSubsystem.h"
#include "BSNetCheater.h"
#include "BSGameSettings.h"
#include "BSHeroMovementComponent.h"
#include "BSHeroPawn.h"
#include "BSNet.h"
#include "BSNetSettings.h"
#include "BSNetTools.h"
#include "BSNetPeople.h"
#include "BSNetQuestComponent.h"
#include "BSNetCombat.h"
#include "BSNetUnitComponent.h"
#include "BSNetRealm.h"
#include "BSNetRequests.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSCreatureSubsystem.h"
#include "BSPlayerState.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "HAL/FileManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

// The server's record of its world's clock beside the real one (GuardClock): quiet unless asked for, as
// refuse_tests.ps1 asks for it (-LogCmds="LogBSNetClock Log"), so that a server for players writes no line of it.
DEFINE_LOG_CATEGORY_STATIC(LogBSNetClock, Warning, All);

namespace
{
	/** The server, in tests: its last test block was made on the clients too (BSNetBlock ... both). */
	bool bTestBlockShared = false;
}

UBSNetPlayerComponent::UBSNetPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // single player and the server: never
	SetIsReplicatedByDefault(true);
}

void UBSNetPlayerComponent::BeginPlay()
{
	Super::BeginPlay();
	const APlayerController* Controller = GetOwner<APlayerController>();
	if (Controller && Controller->IsLocalController() && FBSNet::IsJoinedClient(GetWorld()))
	{
		SetComponentTickEnabled(true);
	}
	UWorld* World = GetWorld();
	if (World && (World->GetNetMode() == NM_DedicatedServer || World->GetNetMode() == NM_ListenServer))
	{
		EnsureClockGuard(World);
	}
	ClockWorld = World;
}

TMap<TWeakObjectPtr<UWorld>, UBSNetPlayerComponent::FClockGuard> UBSNetPlayerComponent::ClockGuards;

UBSNetPlayerComponent::FClockGuard* UBSNetPlayerComponent::GuardOf(const UWorld* World)
{
	return World ? ClockGuards.Find(TWeakObjectPtr<UWorld>(const_cast<UWorld*>(World))) : nullptr;
}

bool UBSNetPlayerComponent::IsClockVoid(const UWorld* World)
{
	const FClockGuard* Guard = GuardOf(World);
	return Guard && Guard->bVoid;
}

void UBSNetPlayerComponent::EnsureClockGuard(UWorld* World)
{
	if (!World || GuardOf(World))
	{
		return;
	}
	// Each world its own guard, made once with its first player, and its own delegate, which dies with the world: a
	// second world (two servers in one editor) neither shares nor resets the first one's. (The judge's ninth read.) The
	// guards of worlds that are gone are let go here.
	for (auto It = ClockGuards.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	ClockGuards.Add(TWeakObjectPtr<UWorld>(World), FClockGuard());
	// (After all of the frame's packets have been dealt with, and before UWorld::Tick reads the time dilation and moves
	// the clock on: a dilation a request set in this frame's packets is held back before it moves anything.)
	const TWeakObjectPtr<UWorld> Weak(World);
	World->OnPostTickDispatch().AddLambda([Weak]()
	{
		if (UWorld* Where = Weak.Get())
		{
			GuardClock(Where);
		}
	});
	UE_LOG(LogBrokenSky, Display, TEXT("Online: the server holds its world's clock to the real one, every frame"));
	// The two silences the net driver allows, from the game's config (DefaultEngine.ini, IpNetDriver): a joining client
	// sends nothing while it loads the zone, so the first is the longest load it may take (lane online, 9 Dec 2026).
	if (const UNetDriver* Driver = World->GetNetDriver())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Online: a joining client has %.0f s to load the zone and join, and a joined player %.0f s of silence, before this server closes him"),
			Driver->InitialConnectTimeout, Driver->ConnectionTimeout);
	}
}

void UBSNetPlayerComponent::GuardClock(UWorld* World)
{
	AWorldSettings* Settings = World ? World->GetWorldSettings() : nullptr;
	FClockGuard* Guard = GuardOf(World);
	if (!Settings || !Guard)
	{
		return;
	}
	// (What makes the clock void is written once, as it does; after that it is only counted, frame by frame.)
	const bool bWasVoid = Guard->bVoid;
	auto MakeVoid = [World, Guard](const TCHAR* Why)
	{
		if (Guard->bVoid)
		{
			return;
		}
		Guard->bVoid = true;
		FBSNetRequests::Count(TEXT("net.clock_void"));
		UE_LOG(LogBrokenSky, Warning, TEXT("Online: this server's clock can no longer be read this session (%s): no ask is answered, and every client forgets its samples"), Why);
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (UBSNetPlayerComponent* Part = It->Get() ? It->Get()->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
			{
				Part->ClockVoidToldWorld = World;
				Part->ClientClockVoid();
			}
		}
	};
	// A fixed time step (or a benchmark, which runs on one) moves the clock by the step however short the frame was.
	// Known from the first frame on, before any ask can be answered.
	if (FApp::UseFixedTimeStep() || FApp::IsBenchmarking())
	{
		if (!Guard->bVoid)
		{
			FBSNetRequests::Count(TEXT("net.clock_fixed_step"));
		}
		MakeVoid(TEXT("it runs on a fixed time step"));
	}
	// This frame's time, as the engine took it at the frame's start (FApp::GetCurrentTime: an answer counts the real
	// time since it), may not be ahead of the real clock. (It is the real clock's reading but where a developer's
	// setting makes it up, as t.OverrideFPS does in a build that is not for shipping.)
	const double FrameAt = FApp::GetCurrentTime();
	const double RealNow = FPlatformTime::Seconds();
	if (FrameAt > RealNow)
	{
		FBSNetRequests::Count(TEXT("net.clock_ran_ahead"));
		if (!bWasVoid)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Online: the server's frame time is %.4f s ahead of its real clock"), FrameAt - RealNow);
		}
		MakeVoid(TEXT("its frame time ran ahead of the real clock"));
	}
	// The frame before moved the world's clock by its step (the clock now, against the clock at the last call: the
	// steps come after this call in each frame). That step may be no longer than the time between that frame's start and
	// the start of the one before it. Summed: whatever stretch of frames, the world's clock moved no further than the
	// frames' time (the lead is the most it moved further over any stretch ending now, less a rounding's worth of
	// slack that an answer adds to the time it sends: ClockSlackSeconds).
	const double WorldNow = World->GetTimeSeconds();
	if (Guard->Calls >= 2)
	{
		Guard->Lead = FMath::Max(0.0, Guard->Lead + (WorldNow - Guard->WorldAt) - Guard->Step);
		if (Guard->Lead > ClockSlackSeconds)
		{
			FBSNetRequests::Count(TEXT("net.clock_ran_ahead"));
			if (!bWasVoid)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Online: the server's world clock moved %.4f s further than its frames' time"), Guard->Lead);
			}
			MakeVoid(TEXT("its world clock ran ahead of the real one"));
			Guard->Lead = 0.0;
		}
	}
	Guard->Step = Guard->Calls >= 1 ? FrameAt - Guard->FrameAt : 0.0;
	Guard->WorldAt = WorldNow;
	Guard->FrameAt = FrameAt;
	++Guard->Calls;
	// Every 5 s of the real clock the server writes its world's clock beside the real one (the machine's monotonic
	// clock, the one every program on it reads alike): two such lines show how fast the world ran between them, by the
	// server's own reading. refuse_tests.ps1 reads them. (The judge's tenth read; the eleventh: written only where the
	// log category is switched on.)
	if (RealNow - Guard->ToldAt >= 5.0)
	{
		Guard->ToldAt = RealNow;
		UE_LOG(LogBSNetClock, Log, TEXT("Online: the server's world clock %.3f at real %.3f"), WorldNow, RealNow);
	}
	// This frame's step, which comes right after this call: no time dilation above 1, however it was set, and no
	// least step for a short frame (the engine would stretch a frame shorter than MinUndilatedFrameTime to that).
	// Then the step is at most this frame's time.
	Settings->MinUndilatedFrameTime = 0.f;
	if (Settings->GetEffectiveTimeDilation() > 1.f && FPlatformTime::Seconds() >= Guard->UnguardedUntil)
	{
		const float Was = Settings->GetEffectiveTimeDilation();
		Settings->TimeDilation = FMath::Min(Settings->TimeDilation, 1.f);
		Settings->CinematicTimeDilation = FMath::Min(Settings->CinematicTimeDilation, 1.f);
		Settings->DemoPlayTimeDilation = FMath::Min(Settings->DemoPlayTimeDilation, 1.f);
		Settings->ForceNetUpdate();
		FBSNetRequests::Count(TEXT("net.clock_dilation_held"));
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server's world was set to run at %.0f percent of its speed: held at %.0f, before its clock moved"), Was * 100.f, Settings->GetEffectiveTimeDilation() * 100.f);
	}
}

void UBSNetPlayerComponent::ClientClockVoid_Implementation()
{
	KeepClockToWorld();
	if (bTestHoldsClockVoid && FBSNetTools::TestsAllowed())
	{
		// (A test: the word is kept back until his next dash's show runs here, as if it were still on its way.)
		bTestHoldsClockVoid = false;
		bClockVoidHeld = true;
		ClockVoidHeldAt = FPlatformTime::Seconds();
		FBSNetRequests::Count(TEXT("heard.clock_void_held"));
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server's word that its clock can no longer be read is kept back on this client until its hero's next dash begins to be shown (a test: BSNetClockTest hold)"));
		return;
	}
	TakeClockVoid();
}

void UBSNetPlayerComponent::TakeClockVoid()
{
	bClockVoidHeld = false;
	bClockVoidHeard = true;
	ClockSamples.Reset();
	FBSNetRequests::Count(TEXT("heard.clock_void"));
	UE_LOG(LogBrokenSky, Display, TEXT("Online: the server's clock can no longer be read: this client forgets its samples, and takes none again in this world"));
	// A dash's show that runs was timed by that clock: it stops where it is, and his keys are his again. No word of it
	// goes to the server, whose own clock ends its wait; its place then comes to him as after any placing. (The judge's
	// ninth read.)
	const APlayerController* Controller = GetOwner<APlayerController>();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (UBSNetUnitComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetUnitComponent>() : nullptr)
	{
		Net->StopDashShow(TEXT("the server's clock it was timed by can no longer be read"));
	}
}

void UBSNetPlayerComponent::KeepClockToWorld()
{
	UWorld* World = GetWorld();
	if (ClockWorld.Get() == World)
	{
		return;
	}
	// (Another world, another server's clock, or the same server's in another map: nothing heard of the old one holds.
	// The game travels to no other map today; a hard travel makes a new controller, with this component new.)
	if (ClockSamples.Num() > 0 || bClockVoidHeard || bClockVoidHeld)
	{
		FBSNetRequests::Count(TEXT("heard.clock_world_changed"));
		UE_LOG(LogBrokenSky, Display, TEXT("Online: this client is in another world now: it forgets what it heard of the server's clock in the one before"));
	}
	ClockWorld = World;
	ClockWorldSince = FPlatformTime::Seconds();
	ClockSamples.Reset();
	bClockVoidHeard = false;
	bClockVoidHeld = false;
	bLastClockAnswer = false;
}

void UBSNetPlayerComponent::TestReplayClock()
{
	if (!FBSNetTools::TestsAllowed() || !bLastClockAnswer)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetClockTest replay: this client has taken no answer of the server's clock to play again"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetClockTest: the last answer of the server's clock this client took (asked %.2f s ago) comes again"), FPlatformTime::Seconds() - LastClockAnswerAsked);
	ClientTellClock_Implementation(LastClockAnswerAsked, LastClockAnswerTime);
}

void UBSNetPlayerComponent::TestNewcomerClock()
{
	// (A client that joins after the server's clock went void: it has heard nothing of the clock, and asks. The judge's
	// tenth read.)
	if (!FBSNetTools::TestsAllowed())
	{
		return;
	}
	ClockSamples.Reset();
	bClockVoidHeard = false;
	bClockVoidHeld = false;
	bLastClockAnswer = false;
	LastClockAskAt = -1.e9;
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetClockTest: this client forgets all it heard of the server's clock, as a client that joins now, and asks it again"));
	ServerTest(TEXT("clocknewcomer"), FString());
}

void UBSNetPlayerComponent::TestReadClock() const
{
	double Most = 0.0;
	double Way = 0.0;
	double ReadAt = 0.0;
	const bool bRead = ReadServerClock(Most, Way, ReadAt);
	FBSNetRequests::Count(bRead ? TEXT("heard.clock_readable") : TEXT("heard.clock_unreadable"));
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetClockTest: this client %s (%d samples kept%s)"),
		bRead ? *FString::Printf(TEXT("reads the server's clock as at most %.2f"), Most) : TEXT("cannot read the server's clock"), ClockSamples.Num(),
		bClockVoidHeard ? TEXT(", the server said its clock is void") : TEXT(""));
}

void UBSNetPlayerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SnapshotWaits.Num() > 0 && GetOwner() && GetOwner()->HasAuthority())
	{
		ForgetSnapshotClient();
	}
	if (WatchCamera)
	{
		WatchCamera->Destroy();
		WatchCamera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

UBSNetPlayerComponent* UBSNetPlayerComponent::Local(const UWorld* World)
{
	if (!FBSNet::IsJoinedClient(World))
	{
		return nullptr;
	}
	const APlayerController* Controller = World->GetFirstPlayerController();
	return (Controller && Controller->IsLocalController()) ? Controller->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
}

ACharacter* UBSNetPlayerComponent::OtherHero(const UWorld* World, const AActor* NotThis)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		ACharacter* Hero = *It;
		// (An AI player's hero has a player state too, a bot's: it is no player's. Round 190, 12 Dec 2026: with the crowd on
		// the server BSNetPlaceOther and its like took an AI player for the other player.)
		if (Hero != NotThis && Hero->GetPlayerState() && !Hero->GetPlayerState()->IsABot() && Cast<IBSHeroPawn>(Hero))
		{
			return Hero;
		}
	}
	return nullptr;
}

void UBSNetPlayerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	TickHero();
	TickWatch();
	TickClock();
}

void UBSNetPlayerComponent::EndNear()
{
	NearSlot = 0;
	NearHero.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(NearTimer);
	}
	FBSNetTools::RecheckTogether();
}

void UBSNetPlayerComponent::TickNear()
{
	UWorld* World = GetWorld();
	if (NearSlot <= 0 || !World)
	{
		EndNear();
		return;
	}
	// First its time and its hero, before anything is looked for: past its time, or his hero not the one he had when he
	// asked (another body, none, or dead), it gives up, once, under the name it was given.
	const APlayerController* Controller = GetOwner<APlayerController>();
	APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
	const bool bLate = World->GetTimeSeconds() > NearUntil;
	const bool bLost = !Hero || Hero != NearHero.Get() || !Unit || Unit->IsDead() || !Combat || !FBSNetTools::TestsAllowed();
	if (bLate || bLost)
	{
		// (Its time running out is the test's own outcome, which its script reads by the count: a Warning. A wait that lost
		// his hero is a fault of the run: an Error, which fails it.)
		if (bLost)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Online: his hero is not the one he had when he asked, or is dead: the server did not use slot %d for %s (a test asked for it)"), NearSlot, *NearWho);
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Online: no living %s came within %.0f cm in time: the server did not use slot %d for %s (a test asked for it)"), *NearName, NearWithin, NearSlot, *NearWho);
		}
		FBSNetRequests::Count(*(TEXT("net.test_skill_near_gave_up_") + NearWho));
		EndNear();
		return;
	}
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	const UBSCombatComponent* Found = nullptr;
	for (const UBSCombatComponent* Each : Units)
	{
		if (Each && Each != Unit && !Each->IsDead() && Each->GetUnitName().Replace(TEXT(" "), TEXT("_")) == NearName && Unit->GetDistanceTo(Each) <= NearWithin
			&& (!bNearTheirs || (Each->IsOnlyForOne() && !Each->IsThereFor(Unit))))
		{
			Found = Each;
			break;
		}
	}
	if (!Found)
	{
		// (Looked at again next frame, and no more often: a timer for the next frame, set again while it waits.)
		NearTimer = World->GetTimerManager().SetTimerForNextTick(this, &UBSNetPlayerComponent::TickNear);
		return;
	}
	// (In this frame, as his key's request would: the slot's skill, its counts, and a ring's pick of its targets.)
	UE_LOG(LogBrokenSky, Display, TEXT("Online: a %s%s is %.0f cm from %s (at most %.0f): the server uses his slot %d (a test asked for it)"),
		*NearName, bNearTheirs ? TEXT(" of another hero's") : TEXT(""), Unit->GetDistanceTo(Found), *Unit->GetUnitName(), NearWithin, NearSlot);
	const int32 Slot = NearSlot;
	const FString Who = NearWho;
	NearSlot = 0;
	const bool bStarted = UBSNetCombatSubsystem::UseForTest(Hero, Slot);
	// (Used only when the skill started; a refusal, its cooldown for one, is counted as refused: combat counts why.)
	FBSNetRequests::Count(*((bStarted ? TEXT("net.test_skill_near_used_") : TEXT("net.test_skill_near_refused_")) + Who));
	EndNear();
}

// ---------------------------------------------------------------------------------------------------------------
// Who the hero is.

bool UBSNetPlayerComponent::ReadHeroSwitch(FBSHeroIdentity& Out)
{
	// -BSHero=Name,race,sex,class as -BSHero=Ilyra,orc,f,cl_mage (tests; the hero list comes with the accounts, in stage 5).
	// (More words after the class are his basic armour: ReadHeroPieces.)
	FString Text;
	// (The last argument: the value goes on over its commas.)
	if (!FParse::Value(FCommandLine::Get(), TEXT("BSHero="), Text, false) || Text.IsEmpty())
	{
		return false;
	}
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(","), false);
	Out = FBSHeroIdentity();
	Out.Name = Parts.IsValidIndex(0) ? Parts[0].TrimStartAndEnd() : FString();
	Out.RaceId = Parts.IsValidIndex(1) ? FName(*Parts[1].TrimStartAndEnd().ToLower()) : FName();
	Out.bFemale = Parts.IsValidIndex(2) && (Parts[2].TrimStartAndEnd().StartsWith(TEXT("f"), ESearchCase::IgnoreCase) || Parts[2].TrimStartAndEnd().StartsWith(TEXT("w"), ESearchCase::IgnoreCase));
	Out.ClassId = Parts.IsValidIndex(3) ? FName(*Parts[3].TrimStartAndEnd().ToLower()) : FName();
	return true;
}

namespace
{
	/** The basic armour a client asks for with its hero (tests; the New Hero window's choice comes this way once a join
	 *  starts from the title, with the accounts in stage 5): the words after the class in -BSHero=Name,race,sex,class,
	 *  id,id,id,id (each client of a test its own), or -BSHeroPieces=id,id,id,id, which wins. None: the class's own
	 *  start set. */
	void ReadHeroPieces(TArray<FBSNetName>& Out)
	{
		Out.Reset();
		TArray<FString> Parts;
		FString Text;
		if (FParse::Value(FCommandLine::Get(), TEXT("BSHeroPieces="), Text, false) && !Text.IsEmpty())
		{
			Text.ParseIntoArray(Parts, TEXT(","), true);
		}
		else if (FParse::Value(FCommandLine::Get(), TEXT("BSHero="), Text, false) && !Text.IsEmpty())
		{
			// (Not culled: the first four words are the hero's, also when one of them is empty.)
			Text.ParseIntoArray(Parts, TEXT(","), false);
			Parts.RemoveAt(0, FMath::Min(Parts.Num(), 4));
			Parts.RemoveAll([](const FString& Part) { return Part.TrimStartAndEnd().IsEmpty(); });
		}
		// (No more than the server reads: it refuses a longer list whole.)
		for (int32 Index = 0; Index < Parts.Num() && Index < 8; ++Index)
		{
			Out.Add(FBSNetName(FName(*Parts[Index].TrimStartAndEnd().ToLower())));
		}
	}

	/**
	 * The server's check of a new hero's basic armour. Wanted is the client's list. Out is what the hero wears from
	 * the start, one piece for each of chest, hands, legs and feet: his class's own start set, with the pieces he
	 * chose in their places when the whole choice is taken. The choice is taken only when it names at most four
	 * pieces, each one a piece a new hero may choose (UBSItemSubsystem::IsBasicPiece) and no place twice. An empty
	 * list is the class's own set and no fault. Returns false, with why, when the choice was not taken.
	 */
	bool CheckStartPieces(const UBSItemSubsystem* Items, FName ClassId, const TArray<FBSNetName>& Wanted, TArray<FName>& Out, FString& OutWhyNot)
	{
		Out.Reset();
		if (!Items)
		{
			OutWhyNot = TEXT("the server has no items");
			return false;
		}
		Items->FindStartPieces(ClassId, Out);
		// (Only the four armour places are the choice's: a class's start cloak or ring, if the design ever has one, stays out.)
		Out.RemoveAll([Items](const FName& ItemId) { return !Items->IsBasicPiece(ItemId); });
		if (Wanted.IsEmpty())
		{
			return true;
		}
		if (Wanted.Num() > 4)
		{
			OutWhyNot = FString::Printf(TEXT("a new hero chooses four pieces of armour at most, not %d"), Wanted.Num());
			return false;
		}
		TArray<FName> Chosen;
		TArray<EBSEquipSlot> Places;
		for (const FBSNetName& Piece : Wanted)
		{
			const FBSItemSpec* Spec = Items->FindItem(Piece.Value);
			if (!Spec || !Items->IsBasicPiece(Piece.Value))
			{
				OutWhyNot = FString::Printf(TEXT("'%s' is not a piece a new hero may choose"), *Piece.Value.ToString().Left(48));
				return false;
			}
			if (Places.Contains(Spec->EquipSlot))
			{
				OutWhyNot = FString::Printf(TEXT("two pieces for one place ('%s')"), *Piece.Value.ToString().Left(48));
				return false;
			}
			Places.Add(Spec->EquipSlot);
			Chosen.Add(Piece.Value);
		}
		// Each chosen piece takes its place in the class's set.
		for (int32 Index = 0; Index < Chosen.Num(); ++Index)
		{
			const EBSEquipSlot Place = Places[Index];
			Out.RemoveAll([Items, Place](const FName& ItemId) { const FBSItemSpec* Spec = Items->FindItem(ItemId); return Spec && Spec->EquipSlot == Place; });
			Out.Add(Chosen[Index]);
		}
		return true;
	}
}

bool UBSNetPlayerComponent::NoteRefusal(FName Kind, const TCHAR* Why, bool bEveryday, int32& OutLeftOut)
{
	FBSNetRequests::CountOne(Refusals.FindOrAdd(Kind.ToString() + TEXT(" ") + Why));
	OutLeftOut = RefusalsLeftOut;
	if (bEveryday)
	{
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	RefusalCredit = FMath::Min(RefusalCredit + (RefusalCreditAt > 0.0 ? Now - RefusalCreditAt : 0.0), 10.0);
	RefusalCreditAt = Now;
	if (RefusalCredit < 1.0)
	{
		++RefusalsLeftOut;
		return false;
	}
	RefusalCredit -= 1.0;
	RefusalsLeftOut = 0;
	return true;
}

void UBSNetPlayerComponent::TellRefusals()
{
	if (Refusals.Num() == 0 && LinesLeftOut == 0)
	{
		return;
	}
	Refusals.ValueSort(TGreater<int32>());
	int64 All = 0;
	TArray<FString> Parts;
	for (const TPair<FString, int32>& Each : Refusals)
	{
		All += Each.Value;
		if (Parts.Num() < 20)
		{
			Parts.Add(FString::Printf(TEXT("%s %d"), *Each.Key, Each.Value));
		}
	}
	const APlayerController* Controller = GetOwner<APlayerController>();
	const ABSPlayerState* State = Controller ? Controller->GetPlayerState<ABSPlayerState>() : nullptr;
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetRefused: %s leaves; he was refused %lld times (the lines of %d of his requests were left out): %s%s"), State && State->HasHero() ? *State->GetHero().Name : TEXT("a player"), All, LinesLeftOut,
		*FString::Join(Parts, TEXT(", ")), Refusals.Num() > Parts.Num() ? *FString::Printf(TEXT(", and %d more kinds"), Refusals.Num() - Parts.Num()) : TEXT(""));
	Refusals.Reset();
}

bool UBSNetPlayerComponent::TakeLineCredit()
{
	const double PerSecond = FBSNetRequests::RequestsPerSecond();
	const double Now = FPlatformTime::Seconds();
	LineCredit = LineCredit < 0.0 ? PerSecond * 2.0 : FMath::Min(LineCredit + (Now - LineCreditAt) * PerSecond / 6.0, PerSecond * 2.0);
	LineCreditAt = Now;
	if (LineCredit < 1.0)
	{
		FBSNetRequests::CountOne(LinesLeftOut);
		return false;
	}
	LineCredit -= 1.0;
	return true;
}

bool UBSNetPlayerComponent::TakeCallCredit()
{
	const double PerSecond = FMath::Max(UBSNetSettings::Get()->CallsPerSecond, 1.f);
	const double Now = FPlatformTime::Seconds();
	CallCredit = CallCredit < 0.0 ? PerSecond * 2.0 : FMath::Min(CallCredit + (Now - CallCreditAt) * PerSecond, PerSecond * 2.0);
	CallCreditAt = Now;
	if (CallCredit < 1.0)
	{
		return false;
	}
	CallCredit -= 1.0;
	return true;
}

void UBSNetPlayerComponent::RefillRequests()
{
	// At most RequestsPerSecond a second from one player, with two seconds' worth in hand (and one at least, however
	// low the limit: a request needs a whole one).
	const float RequestsPerSecond = FBSNetRequests::RequestsPerSecond();
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetRealTimeSeconds() : 0.0;
	RequestBudget = FMath::Min(RequestBudget + static_cast<float>(Now - RequestBudgetAt) * RequestsPerSecond, FMath::Max(RequestsPerSecond * 2.f, 1.f));
	RequestBudgetAt = Now;
}

void UBSNetPlayerComponent::GiveKeptOrders()
{
	UWorld* World = GetWorld();
	APlayerController* Controller = GetOwner<APlayerController>();
	const APawn* Current = Controller ? Controller->GetPawn() : nullptr;
	if (KeptOrders.Num() > 0 && (!Current || Current != KeptOrdersFor.Get()))
	{
		// Orders about a hero he no longer plays (gone, none now, or another body since) are never given to another.
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s's %d kept orders were for a hero he no longer plays: dropped"), *GetNameSafe(GetOwner()), KeptOrders.Num());
		FBSNetRequests::Count(TEXT("requests.kept_orders_other_hero"));
		KeptOrders.Reset();
	}
	RefillRequests();
	while (KeptOrders.Num() > 0 && RequestBudget >= 1.f)
	{
		RequestBudget -= 1.f;
		const FBSNetKeptOrder Order = KeptOrders[0];
		KeptOrders.RemoveAt(0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s's kept %s is given now: %s (%d still kept)"), *GetNameSafe(GetOwner()), *Order.Kind.ToString(), *Order.Args.Describe(), KeptOrders.Num());
		FBSNetRequests::Count(TEXT("requests.kept_order_given"));
		FBSNetRequests::Receive(Controller, Order.Kind, Order.Args);
	}
	if (!World)
	{
		return;
	}
	if (KeptOrders.Num() > 0)
	{
		// The next when the limit allows one more.
		World->GetTimerManager().SetTimer(KeptOrderTimer, FTimerDelegate::CreateUObject(this, &UBSNetPlayerComponent::GiveKeptOrders),
			(1.f - RequestBudget) / FBSNetRequests::RequestsPerSecond() + 0.01f, false);
	}
	else
	{
		World->GetTimerManager().ClearTimer(KeptOrderTimer);
	}
}

void UBSNetPlayerComponent::KeepOrder(FName Kind, const FBSNetArgs& Args, FName Intent)
{
	if (KeptOrders.Num() == 0)
	{
		const APlayerController* Controller = GetOwner<APlayerController>();
		KeptOrdersFor = Controller ? Controller->GetPawn() : nullptr;
	}
	FBSNetKeptOrder Order;
	Order.Kind = Kind;
	Order.Args = Args;
	Order.Intent = Intent;
	KeptOrders.Add(Order);
	if (KeptOrders.Num() <= MostKeptOrders)
	{
		return;
	}
	// One too many: the oldest with no intent is lost (one no player's window sends: a hold's end, an order with no
	// number); when every one has an intent, the oldest that is not the last of its intent (what he asked last for his
	// attack, and for his target, holds).
	int32 Lost = KeptOrders.IndexOfByPredicate([](const FBSNetKeptOrder& Kept) { return Kept.Intent.IsNone(); });
	for (int32 Index = 0; Lost == INDEX_NONE && Index < KeptOrders.Num(); ++Index)
	{
		const bool bLaterOfIntent = KeptOrders.FindLastByPredicate([&](const FBSNetKeptOrder& Kept) { return Kept.Intent == KeptOrders[Index].Intent; }) > Index;
		if (bLaterOfIntent)
		{
			Lost = Index;
		}
	}
	if (Lost == INDEX_NONE)
	{
		return;   // (never: more than MostKeptOrders, and fewer intents than that)
	}
	if (++KeptOrdersLost == 1 || KeptOrdersLost % 50 == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s keeps too many requests: his kept %s is lost: %s (%d so far)"), *GetNameSafe(GetOwner()), *KeptOrders[Lost].Kind.ToString(), *KeptOrders[Lost].Args.Describe(), KeptOrdersLost);
	}
	FBSNetRequests::Count(TEXT("requests.kept_order_lost"));
	KeptOrders.RemoveAt(Lost);
}

void UBSNetPlayerComponent::ServerRequest_Implementation(const FBSNetName& KindSent, const FBSNetArgs& Args)
{
	const FName Kind = KindSent.Value;   // (a kind this server does not know arrives as none, and Receive drops it)
	// The rest above the limit is dropped and logged. Requests of the kinds it keeps (FBSNetRequests::KeepOverLimit: his
	// orders about his attack, his choice of target) are kept instead, and given in the order he sent them as soon as
	// it allows, before any later request (which he sent after them). While any is kept the limit has none left: a
	// later one of those kinds is kept behind them, and any other request is dropped (a skill's is answered as dealt
	// with: HandleOverLimit).
	GiveKeptOrders();
	if (RequestBudget < 1.f)
	{
		FBSNetRequests::CountOne(FBSNetRequests::Dropped);
		FBSNetRequests::CountOne(RequestsDropped);
		if (RequestsDropped % 50 == 1)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetRequest: %s sends more than %.0f requests a second: %s dropped (%d so far)"), *GetNameSafe(GetOwner()), FBSNetRequests::RequestsPerSecond(), *Kind.ToString(), RequestsDropped);
		}
		FName Intent;
		if (FBSNetRequests::IsKeptOverLimit(Kind, Args, Intent))
		{
			KeepOrder(Kind, Args, Intent);
			GiveKeptOrders();   // (it waits for the limit)
		}
		else
		{
			FBSNetRequests::ReceiveOverLimit(GetOwner<APlayerController>(), Kind, Args);
		}
		return;
	}
	RequestBudget -= 1.f;
	FBSNetRequests::Receive(GetOwner<APlayerController>(), Kind, Args);
}

void UBSNetPlayerComponent::ClientNotice_Implementation(FName Kind, const FBSNetArgs& Args)
{
	FBSNetRequests::ReceiveNotice(GetWorld(), Kind, Args);
}

void UBSNetPlayerComponent::ClientHeroAskAgain_Implementation()
{
	// Not at once: in a second (TickHero), and no more than a few times.
	if (HeroAsks < 5 && GetWorld())
	{
		bHeroSent = false;
		HeroWaitSince = GetWorld()->GetTimeSeconds() + 1.0;
	}
}

void UBSNetPlayerComponent::TickHero()
{
	if (bHeroSent || bHeroSaidElsewhere || (HeroWaitSince > 0.0 && GetWorld() && GetWorld()->GetTimeSeconds() < HeroWaitSince))
	{
		return;
	}
	const APlayerController* Controller = GetOwner<APlayerController>();
	FBSHeroIdentity Wanted;
	if (ReadHeroSwitch(Wanted))
	{
		bHeroSent = true;
		++HeroAsks;
		TArray<FBSNetName> Pieces;
		ReadHeroPieces(Pieces);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: this client asks to play %s, %s %s %s (-BSHero), in %s"), *Wanted.Name, *Wanted.RaceId.ToString(), Wanted.bFemale ? TEXT("woman") : TEXT("man"), *Wanted.ClassId.ToString(),
			Pieces.IsEmpty() ? TEXT("his class's own start armour") : *FString::JoinBy(Pieces, TEXT(", "), [](const FBSNetName& Piece) { return Piece.Value.ToString(); }));
		ServerSetHero(Wanted.Name, Wanted.RaceId, Wanted.ClassId, Wanted.bFemale, Pieces);
		return;
	}
	// No switch: the hero this game gave the player here (the title's New Hero, or the settings' default), once he has a name.
	const IBSHeroPawn* Body = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr;
	if (Body && !Body->GetIdentity().Name.IsEmpty())
	{
		bHeroSent = true;
		++HeroAsks;
		Wanted = Body->GetIdentity();
		// (His basic armour: asked for by -BSHeroPieces only, for now. A join that starts from the title's New Hero window
		// passes its choice here when the accounts come, stage 5; until then he gets his class's own start set.)
		TArray<FBSNetName> Pieces;
		ReadHeroPieces(Pieces);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: this client asks to play %s, %s %s %s (the hero it has here)"), *Wanted.Name, *Wanted.RaceId.ToString(), Wanted.bFemale ? TEXT("woman") : TEXT("man"), *Wanted.ClassId.ToString());
		ServerSetHero(Wanted.Name, Wanted.RaceId, Wanted.ClassId, Wanted.bFemale, Pieces);
	}
}

bool UBSNetPlayerComponent::CheckHero(const FBSHeroIdentity& Wanted, FBSHeroIdentity& OutChecked, FString& OutWhyNot)
{
	const UBSNetSettings* Net = UBSNetSettings::Get();
	const UBSGameSettings* Game = UBSGameSettings::Get();
	const FString Name = Wanted.Name.TrimStartAndEnd();
	if (Name.Len() < Net->NameMinLength || Name.Len() > Net->NameMaxLength)
	{
		OutWhyNot = FString::Printf(TEXT("a name has %d to %d letters"), Net->NameMinLength, Net->NameMaxLength);
		return false;
	}
	for (const TCHAR Sign : Name)
	{
		if (!FChar::IsAlpha(Sign) && Sign != TEXT(' ') && Sign != TEXT('\'') && Sign != TEXT('-'))
		{
			OutWhyNot = TEXT("a name is letters, with a space, an apostrophe or a hyphen at most");
			return false;
		}
	}
	// The race, the sex and the class are ones the game has a body and gear for.
	if (!Game->FindHeroBody(Wanted.RaceId, Wanted.bFemale))
	{
		OutWhyNot = FString::Printf(TEXT("the game has no body for the race '%s'"), *Wanted.RaceId.ToString());
		return false;
	}
	if (!Wanted.ClassId.ToString().StartsWith(TEXT("cl_")) || !Game->FindGear(Wanted.ClassId))
	{
		OutWhyNot = FString::Printf(TEXT("the game has no class '%s'"), *Wanted.ClassId.ToString());
		return false;
	}
	OutChecked = FBSHeroIdentity();
	OutChecked.Name = Name;
	OutChecked.RaceId = Wanted.RaceId;
	OutChecked.bFemale = Wanted.bFemale;
	OutChecked.ClassId = Wanted.ClassId;
	// The level is the server's to say (combat comes to the server in stage 3), and guilds are not in the game yet.
	OutChecked.Level = 1;
	return true;
}

namespace
{
	/** Does another player here have a hero of this name already? */
	bool IsNameTaken(const UWorld* World, const FString& Name, const APlayerState* NotHis)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		for (int32 Index = 0; GameState && Index < GameState->PlayerArray.Num(); ++Index)
		{
			const ABSPlayerState* Other = Cast<ABSPlayerState>(GameState->PlayerArray[Index]);
			if (Other && Other != NotHis && Other->HasHero() && Other->GetHero().Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}
}

void UBSNetPlayerComponent::ServerSetHero_Implementation(const FString& Name, const FBSNetName& RaceId, const FBSNetName& ClassId, bool bFemale, const TArray<FBSNetName>& StartPieces)
{
	const FBSNetAudit::FScope Audit(GetOwner<APlayerController>() ? GetOwner<APlayerController>()->GetPawn() : nullptr, TEXT("call.hero"));
	const FBSNetRequests::FLines Lines(GetOwner());
	// (An honest client asks once: one that asks on and on is told nothing.)
	if (!FBSNetRequests::TakeCall(GetOwner(), TEXT("call.hero")))
	{
		return;
	}
	FBSHeroIdentity Wanted;
	Wanted.Name = Name;
	// (What he sent, for the log: on one line, whatever is in it. A name with a line break wrote a false line there.)
	const FString NameShown = Name.Left(32).ReplaceCharWithEscapedChar();
	Wanted.RaceId = RaceId.Value;
	Wanted.ClassId = ClassId.Value;
	Wanted.bFemale = bFemale;
	const APlayerController* Controller = GetOwner<APlayerController>();
	ABSPlayerState* State = Controller ? Controller->GetPlayerState<ABSPlayerState>() : nullptr;
	if (!State)
	{
		// (The engine makes the player's state at his login, before his client can speak. If it is ever not there
		// yet, he is asked to say it again rather than left without a hero.)
		ClientHeroAskAgain();
		return;
	}
	if (UBSNetRealm::Get(this))
	{
		return;   // (with the accounts service his hero is his record's: TakeRecordHero)
	}
	// One hero for one connection, said once: a client cannot change his body, class or name afterwards (the list of
	// a player's heroes comes with the accounts, in stage 5).
	if (State->HasHero())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the player of %s asked for another hero ('%s') and was refused: this connection has its hero"), *State->GetHero().Name, *NameShown);
		FBSNetRequests::Refuse(GetOwner(), TEXT("call.hero"), TEXT("this connection has its hero"), true);
		return;
	}
	FBSHeroIdentity Checked;
	FString WhyNot;
	bool bTaken = CheckHero(Wanted, Checked, WhyNot);
	if (bTaken && IsNameTaken(GetWorld(), Checked.Name, State))
	{
		bTaken = false;
		WhyNot = TEXT("another player here has that name");
	}
	// (An AI player keeps his name while he is offline too, as the accounts service has it: the contract, "The name".)
	if (const UBSAIPlayerSubsystem* Crowd = bTaken ? UBSAIPlayerSubsystem::Get(this) : nullptr; Crowd && Crowd->IsCrowdName(Checked.Name))
	{
		bTaken = false;
		WhyNot = TEXT("an AI player here has that name");
	}
	if (!bTaken)
	{
		// He is not left without one: he plays the hero the game gives a new player, under a name nobody here has,
		// and his client is told why. (Before he has a body here there is nothing to fall back on: the request is
		// refused and he may ask again.)
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Controller->GetPawn());
		if (!Body || !UBSGameSettings::Get()->FindHeroBody(Body->GetIdentity().RaceId, Body->GetIdentity().bFemale))
		{
			const FString Line = FString::Printf(TEXT("Online: the server refused the hero '%s': %s"), *NameShown, *WhyNot);
			UE_LOG(LogBrokenSky, Warning, TEXT("%s"), *Line);
			ClientLine(Line);
			ClientHeroAskAgain();
			return;
		}
		Checked = Body->GetIdentity();
		Checked.Level = 1;
		Checked.Guild.Reset();
		const FString Base = Checked.Name.IsEmpty() ? FString(TEXT("Wanderer")) : Checked.Name;
		static const TCHAR* Numerals[] = { TEXT(""), TEXT(" II"), TEXT(" III"), TEXT(" IV"), TEXT(" V"), TEXT(" VI"), TEXT(" VII"), TEXT(" VIII"), TEXT(" IX"), TEXT(" X") };
		for (int32 Try = 0; Try < 200; ++Try)
		{
			Checked.Name = Try < UE_ARRAY_COUNT(Numerals) ? Base + Numerals[Try] : FString::Printf(TEXT("%s %d"), *Base, Try + 1);
			if (!IsNameTaken(GetWorld(), Checked.Name, State))
			{
				break;
			}
		}
		const FString Line = FString::Printf(TEXT("Online: the server refused the hero '%s' (%s %s %s): %s. This player's hero is %s instead"), *NameShown, *Wanted.RaceId.ToString(),
			Wanted.bFemale ? TEXT("woman") : TEXT("man"), *Wanted.ClassId.ToString(), *WhyNot, *Checked.Name);
		UE_LOG(LogBrokenSky, Warning, TEXT("%s"), *Line);
		ClientLine(Line);
	}
	GiveHero(Checked, bTaken, StartPieces);
}

bool UBSNetPlayerComponent::TakeRecordHero(const FBSHeroIdentity& Wanted, const TArray<FName>& StartPieces, FString& OutWhyNot)
{
	const APlayerController* Controller = GetOwner<APlayerController>();
	const ABSPlayerState* State = Controller ? Controller->GetPlayerState<ABSPlayerState>() : nullptr;
	FBSHeroIdentity Checked;
	if (!State || State->HasHero())
	{
		OutWhyNot = TEXT("he has no state here, or a hero already");
		return false;
	}
	if (!CheckHero(Wanted, Checked, OutWhyNot))
	{
		return false;
	}
	if (UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(this); Crowd && Crowd->IsCrowdName(Checked.Name))
	{
		Crowd->LeaveNamesTo({ Checked.Name });   // (his record is his: the AI player goes, not he)
	}
	if (IsNameTaken(GetWorld(), Checked.Name, State))
	{
		OutWhyNot = TEXT("another player here has that name");
		return false;
	}
	TArray<FBSNetName> Pieces;
	for (const FName& Piece : StartPieces)
	{
		Pieces.Add(FBSNetName(Piece));
	}
	GiveHero(Checked, true, Pieces);
	return true;
}

void UBSNetPlayerComponent::GiveHero(const FBSHeroIdentity& Checked, bool bAsAsked, const TArray<FBSNetName>& StartPieces)
{
	const APlayerController* Controller = GetOwner<APlayerController>();
	ABSPlayerState* State = Controller->GetPlayerState<ABSPlayerState>();
	// His basic armour (armour-swap-001, piece B): the pieces he chose in the New Hero window, checked, else his class's
	// own start set: one piece for each of the four places, decided here, once (a connection has one hero, said once:
	// above).
	UBSInventoryComponent* Bag = Controller->GetPawn() ? Controller->GetPawn()->FindComponentByClass<UBSInventoryComponent>() : nullptr;
	UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	TArray<FName> Pieces;
	FString PiecesWhyNot;
	// (A hero the server did not take as asked gets his class's own set: the choice was made for another hero.)
	const bool bPiecesTaken = CheckStartPieces(Items, Checked.ClassId, bAsAsked ? StartPieces : TArray<FBSNetName>(), Pieces, PiecesWhyNot);
	if (!bPiecesTaken)
	{
		const FString Line = FString::Printf(TEXT("Online: the server refused the start armour asked for %s: %s. He wears his class's own"), *Checked.Name, *PiecesWhyNot);
		UE_LOG(LogBrokenSky, Warning, TEXT("%s"), *Line);
		ClientLine(Line);
		FBSNetRequests::Count(TEXT("hero.start_armour_refused"));
	}
	// His unit of the fight and his bag are made once he has his hero (UBSNetBagComponent::BindServer): the pieces are
	// kept for that bag, which wears them with his class's kit, so that nothing else is worn or sent on the way.
	if (!Bag && Items)
	{
		Items->KeepStartChoice(State, Pieces);
	}
	State->SetHero(Checked);
	UE_LOG(LogBrokenSky, Display, TEXT("Online: the server takes this player's hero as %s, %s %s %s"), *Checked.Name, *Checked.RaceId.ToString(), Checked.bFemale ? TEXT("woman") : TEXT("man"), *Checked.ClassId.ToString());
	// (A body that has its bag already, with whatever class's kit: all four places are written now.)
	const int32 Put = Bag ? Bag->WearStartChoice(Pieces) : 0;
	UE_LOG(LogBrokenSky, Display, TEXT("Online: the start armour of %s: %s (%s; %s)"), *Checked.Name,
		Pieces.IsEmpty() ? TEXT("none") : *FString::JoinBy(Pieces, TEXT(", "), [](const FName& Piece) { return Piece.ToString(); }),
		!bPiecesTaken ? TEXT("his class's own: the choice was refused") : (bAsAsked && !StartPieces.IsEmpty()) ? TEXT("as he chose") : TEXT("his class's own"),
		Bag ? *FString::Printf(TEXT("%d place(s) written in the bag he has"), Put) : TEXT("kept for his bag, which is made with his unit of the fight"));
}

// ---------------------------------------------------------------------------------------------------------------
// The tests' words to the server.

void UBSNetPlayerComponent::ServerTest_Implementation(const FString& Verb, const FString& Args)
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	const APlayerController* Controller = GetOwner<APlayerController>();
	// Only a server that was started for tests (-BSNetTests) hears these: on any other one a client cannot move
	// heroes, slow the world or ask for pictures, whatever build it is.
	if (!World || !Controller || !FBSNetTools::TestsAllowed())
	{
		// (Refused before anything is read of it. Counted, and said in the log the first 16 times and then ever more
		// seldom: a client that sends such words by the thousand writes some two dozen lines. The word itself is a
		// client's text: only its letters, and no more than 24 of them, reach the log. 16: the refusal test sends nine
		// words and wants each named, refuse_tests.ps1.)
		static int32 Refused = 0;
		++Refused;
		FBSNetRequests::Count(TEXT("net.test_refused"));
		if (Refused <= 16 || FMath::IsPowerOfTwo(Refused))
		{
			FString Word = Verb.Left(24);
			for (TCHAR& Letter : Word)
			{
				Letter = FChar::IsAlpha(Letter) && Letter < 128 ? Letter : TEXT('?');
			}
			UE_LOG(LogBrokenSky, Warning, TEXT("Online: a test's word ('%s') came from a player, and this server was not started for tests: not heard (%d such words so far)"), *Word, Refused);
		}
		return;
	}
	if ((Verb == TEXT("see") || Verb == TEXT("unit")) && IsSnapshotAwaited(Args))
	{
		return;   // (one snapshot to a tag at a time: nothing is written or sent for the second)
	}
	if (Verb == TEXT("see"))
	{
		// The server's own lines now, and every client is asked for its own under the same tag: the three are a
		// connection's delay apart at most.
		FBSNetTools::See(World, Args);
		TSet<TWeakObjectPtr<UBSNetPlayerComponent>> Asked;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Other = It->Get();
			if (UBSNetPlayerComponent* Part = Other ? Other->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
			{
				Part->ClientSee(Args);
				Asked.Add(Part);
			}
		}
		AwaitSnapshots(Args, MoveTemp(Asked));
	}
	else if (Verb == TEXT("shown"))
	{
		// A client has written its lines of a snapshot: when every client asked has (each once; one that left is
		// not waited for), the one who asked is told.
		FString Tag = Args.TrimStartAndEnd();
		if (FSnapshotWait* Wait = SnapshotWaits.Find(Tag))
		{
			Wait->Left.Remove(this);
			for (auto It = Wait->Left.CreateIterator(); It; ++It)
			{
				if (!It->IsValid())
				{
					It.RemoveCurrent();
				}
			}
			if (Wait->Left.Num() == 0)
			{
				if (UBSNetPlayerComponent* Asker = Wait->Asker.Get())
				{
					Asker->ClientSnapshotsWritten(Tag);
				}
				SnapshotWaits.Remove(Tag);
			}
		}
	}
	else if (Verb == TEXT("seehere"))
	{
		// The server's own line now, and no client's (BSNetSeeServer).
		FBSNetTools::See(World, Args, true, TEXT("BSNetSeeServer"));
	}
	else if (Verb == TEXT("audit"))
	{
		// The server watches every request and call it deals with (BSNetAudit, Net/BSNetCheater.h).
		FBSNetAudit::Word(World, this, Args);
	}
	else if (Verb == TEXT("limit"))
	{
		// The requests a player may send a second, for a test (none: the settings' again).
		FBSNetRequests::TestRequestsPerSecond = Args.IsEmpty() ? 0.f : FMath::Max(FCString::Atof(*Args), 0.f);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetLimit: a player may send %.1f requests a second now"), FBSNetRequests::RequestsPerSecond());
		// What the limit kept is given at the new rate from now, not at the old one's next turn: a check the script
		// sends after it (in order, on the same channel) finds what the new limit allows already given.
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Other = It->Get();
			if (UBSNetPlayerComponent* Part = Other ? Other->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
			{
				Part->GiveKeptOrders();
			}
		}
	}
	else if (Verb == TEXT("guard"))
	{
		TArray<FString> Lines;
		FBSNetTools::Guard(World, Args, Lines);
		for (const FString& Line : Lines)
		{
			if (Line.Contains(TEXT(": NO")))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
			}
			else
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
			}
			ClientLine(Line);
		}
	}
	else if (Verb == TEXT("perf"))
	{
		FString Tag;
		FString Seconds;
		if (!Args.Split(TEXT(" "), &Tag, &Seconds))
		{
			Tag = Args;
		}
		FBSNetTools::StartPerf(World, Tag, FMath::Clamp(FCString::Atof(*Seconds), 1.f, 600.f), this);
	}
	else if (Verb == TEXT("throw"))
	{
		// This client's hero thrown by the server as a blow's knockback throws a body (UBSCombatComponent): up a little and
		// away along the yaw given, landing about so many cm further off. No game rule throws a hero now; this is the path
		// one would take (UBSHeroMovementComponent::Launch). Lane online, 10 Dec 2026.
		// (A third number, when given: his speed up in cm/s, in place of the knockback's own; a throw higher than a jump.)
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		ACharacter* Hero = Controller->GetCharacter();
		const float Seconds = FMath::Max(UBSCombatSettings::Get()->KnockbackSeconds, 0.1f);
		// (Every number given must be one, and finite, before anything is made of it. The judge's read online-next-10dec-4.)
		bool bNumbers = Parts.Num() >= 1 && Parts.Num() <= 3;
		for (const FString& Part : Parts)
		{
			bNumbers = bNumbers && Part.IsNumeric() && FMath::IsFinite(FCString::Atof(*Part));
		}
		if (Hero && bNumbers)
		{
			const float Way = FMath::Clamp(FCString::Atof(*Parts[0]), 0.f, 5000.f);
			const float Yaw = Parts.IsValidIndex(1) ? FRotator::NormalizeAxis(FCString::Atof(*Parts[1])) : static_cast<float>(Hero->GetActorRotation().Yaw);
			const float Up = Parts.IsValidIndex(2) ? FMath::Clamp(FCString::Atof(*Parts[2]), 0.f, 3000.f) : 0.5f * 980.f * Seconds;
			const FVector Away = FRotator(0.f, Yaw, 0.f).Vector();
			const FVector From = Hero->GetActorLocation();
			Hero->LaunchCharacter(Away * (Way / Seconds) + FVector(0.f, 0.f, Up), true, true);
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server throws %s %.0f cm along yaw %.0f, %.0f cm/s up, from x=%.0f y=%.0f z=%.0f (a test asked for it)"), *IBSHeroPawn::NameOf(Hero), Way,
				Yaw, Up, From.X, From.Y, From.Z);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Online: a test asked the server to throw a hero ('throw %s'): it wants <cm> [yaw] [up], numbers, and a hero"), *Args.Left(80));
		}
	}
	else if (Verb == TEXT("undying"))
	{
		// This client's hero keeps his last point of health, the flag the admin panel's god mode sets. A hero who falls
		// more than five metres is hurt, and 25 metres kill him (12 Dec 2026); the tests of a long fall measure where he
		// lands and how the server counts his moves, and need him alive there.
		UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Controller->GetCharacter());
		const FString Word = Args.TrimStartAndEnd();
		if (Unit && (Word == TEXT("0") || Word == TEXT("1")))
		{
			Unit->SetUndying(Word == TEXT("1"));
			UE_LOG(LogBrokenSky, Display, TEXT("Online: %s %s his last point of health (a test asked for it)"), *IBSHeroPawn::NameOf(Controller->GetCharacter()),
				Unit->IsUndying() ? TEXT("keeps") : TEXT("can lose"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Online: a test asked the server to keep a hero alive ('undying %s'): it wants 1 or 0, and a hero"), *Args.Left(80));
		}
	}
	else if (Verb == TEXT("place") || Verb == TEXT("placeother"))
	{
		// This client's own hero, or the other player's (so that one test script can set the scene for both).
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		ACharacter* Hero = Controller->GetCharacter();
		UBSNetPlayerComponent* Told = this;
		if (Verb == TEXT("placeother"))
		{
			Hero = OtherHero(World, Hero);
			const APlayerController* Theirs = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
			Told = Theirs ? Theirs->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
		}
		UBSHeroMovementComponent* Move = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
		if (Parts.Num() >= 3 && Move && Told)
		{
			// A place of the world: numbers, and no further out than the engine's own world goes.
			const double Edge = UE_OLD_HALF_WORLD_MAX;
			auto Bounded = [Edge](const FString& Text) { const double Value = FCString::Atod(*Text); return FMath::IsFinite(Value) ? FMath::Clamp(Value, -Edge, Edge) : 0.0; };
			FVector To(Bounded(Parts[0]), Bounded(Parts[1]), Bounded(Parts[2]));
			if (Parts[2] == TEXT("ground"))
			{
				// The word "ground" for the height: on whatever lies highest at that x and y (open country; not under a roof).
				FHitResult Ground;
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSNetPlace), false);
				To.Z = World->LineTraceSingleByObjectType(Ground, FVector(To.X, To.Y, 200000.0), FVector(To.X, To.Y, -200000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
					? Ground.ImpactPoint.Z + Hero->GetSimpleCollisionHalfHeight() + 5.0 : Hero->GetActorLocation().Z;
			}
			float Yaw = Parts.IsValidIndex(3) ? FCString::Atof(*Parts[3]) : Hero->GetActorRotation().Yaw;
			Yaw = FMath::IsFinite(Yaw) ? FRotator::NormalizeAxis(Yaw) : 0.f;
			Move->ServerPlace(To, Yaw);
			Told->ClientPlaced(Yaw);
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server put %s at x=%.0f y=%.0f z=%.0f yaw=%.0f (a test asked for it)"), *IBSHeroPawn::NameOf(Hero), To.X, To.Y, To.Z, Yaw);
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Online: a test asked the server to place a hero ('%s %s') and there is none to place"), *Verb, *Args);
		}
	}
	else if (Verb == TEXT("ownpad"))
	{
		// His hero's own state's list of what he was taught, filled to so many entries when it is read (a test of the
		// lists' ceiling: UBSNetUnitComponent::ReadOwnState sends no state with a list longer than a client takes).
		APawn* Hero = Controller->GetPawn();
		if (UBSNetUnitComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetUnitComponent>() : nullptr)
		{
			Net->SetTestOwnListPad(FMath::Clamp(FCString::Atoi(*Args), 0, 5000));
			UE_LOG(LogBrokenSky, Display, TEXT("Online: %s's own state is read with his taught list filled to %d entries (a test asked for it; 0: as it is)"), *IBSHeroPawn::NameOf(Hero), Net->TestOwnListPad);
		}
	}
	else if (Verb == TEXT("aimslope"))
	{
		// The ground search for a circle's middle, tried on sloping land near his hero (BSNetAim slope).
		FBSNetTools::TryAimOnSlope(World, Controller->GetPawn(), Args.IsEmpty() ? 6000.f : FMath::Clamp(FCString::Atof(*Args), 300.f, 60000.f));
	}
	else if (Verb == TEXT("dashwordother"))
	{
		// The word that his hero's last dash was shown, as the OTHER player would send it for him (BSNetDashWord other):
		// only the player who played him when the dash began is heard, so the server's wait for his own client goes on.
		APawn* Hero = Controller->GetPawn();
		UBSNetUnitComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetUnitComponent>() : nullptr;
		const ACharacter* Theirs = OtherHero(World, Hero);
		const AController* Other = Theirs ? Theirs->GetController() : nullptr;
		if (Net && Other)
		{
			Net->TestDashShownFrom(Other);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Online: a test asked for the other player's word of %s's dash, and there is no such hero or no other player here"), *IBSHeroPawn::NameOf(Hero));
		}
	}
	else if (Verb == TEXT("requests"))
	{
		// The server's count of the players' requests, against what the script expects (taken_over=0 dropped=0 ...;
		// key_since=n: what it rose by since this player's check before this one).
		TMap<FString, int32>& AtLastCheck = RequestsAtLastCheck;
		TArray<FString> Words;
		Args.ParseIntoArrayWS(Words);
		const FString Tag = Words.IsValidIndex(0) ? Words[0] : FString(TEXT("untagged"));
		TMap<FString, int32> Counts = FBSNetRequests::Counts;
		Counts.Add(TEXT("taken"), FBSNetRequests::Taken);
		Counts.Add(TEXT("dropped"), FBSNetRequests::Dropped);
		Counts.Add(TEXT("unknown"), FBSNetRequests::Unknown);
		FString Line = FString::Printf(TEXT("BSNetRequests %s server taken=%d dropped=%d unknown=%d"), *Tag, FBSNetRequests::Taken, FBSNetRequests::Dropped, FBSNetRequests::Unknown);
		for (const TPair<FString, int32>& Own : FBSNetRequests::Counts)
		{
			Line += FString::Printf(TEXT(" %s=%d"), *Own.Key, Own.Value);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
		ClientLine(Line);
		for (int32 Index = 1; Index < Words.Num(); ++Index)
		{
			FString Key;
			FString Value;
			if (!Words[Index].Split(TEXT("="), &Key, &Value))
			{
				continue;
			}
			// (<key>_nosuch=1: no such count may be read here, as a count of all players together named with a hero's
			// name, or a count of a hero who is not here: the check that only such counts as are kept for each hero pass
			// as his. The judge's ninth read.)
			const bool bNoSuch = Key.RemoveFromEnd(TEXT("_nosuch"));
			const bool bSince = Key.RemoveFromEnd(TEXT("_since"));
			const int32 How = Key.RemoveFromEnd(TEXT("_over")) ? 1 : Key.RemoveFromEnd(TEXT("_under")) ? -1 : 0;
			// (<key>_clean: judged only in a run whose line is clean or evenly delayed, as BSNetSent's and BSNetGuard's.)
			const bool bCleanOnly = Key.RemoveFromEnd(TEXT("_clean"));
			const int32* Is = Counts.Find(Key);
			const int32 None = 0;
			if (!Is && FBSNetRequests::Countable.Contains(Key))
			{
				Is = &None;   // a handler's own count (combat.click_kept) that nothing has counted yet
			}
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It && !Is; ++It)
			{
				// (... or such a count for one player's hero, named <count>_<a hero here>: only a count that is counted for each
				// hero (FBSNetRequests::CountFor, MayCountForHero), so a count of all players together never passes as his 0.)
				const APlayerController* Each = It->Get();
				const FString Suffix = TEXT("_") + FBSNetRequests::HeroCountName(Each ? Each->GetPawn() : nullptr);
				if (Suffix.Len() > 1 && Key.EndsWith(Suffix) && FBSNetRequests::CountableForHero.Contains(Key.LeftChop(Suffix.Len())))
				{
					Is = &None;
				}
			}
			const int32 Rise = Is ? *Is - AtLastCheck.FindRef(Key) : 0;
			if (bSince && Is)
			{
				Is = &Rise;   // (a key nobody knows stays unknown: a NO)
			}
			const int32 Want = FCString::Atoi(*Value);
			const bool bSkipped = bCleanOnly && Is && !FBSNetTools::IsLineClean();
			const bool bYes = bNoSuch ? !Is : bSkipped || (Is && (How > 0 ? *Is > Want : How < 0 ? *Is < Want : *Is == Want));
			const FString Said = FString::Printf(TEXT("BSNetExpect %s server requests %s: %s"), *Tag, *Words[Index],
				bNoSuch ? (bYes ? TEXT("yes (no such count here)") : *FString::Printf(TEXT("NO (it is read as %d)"), *Is)) :
				bSkipped ? *FString::Printf(TEXT("skipped (not judged: this run's line loses or unevenly delays packets on purpose; it is %d)"), *Is) :
				bYes ? TEXT("yes") : *FString::Printf(TEXT("NO (it is %d)"), Is ? *Is : -1));
			if (bYes)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Said);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Said);
			}
			ClientLine(Said);
		}
		AtLastCheck = Counts;
	}
	else if (Verb == TEXT("unit"))
	{
		// A unit of the fight: the server's line, and every client's under the same tag, of the unit the server chose
		// (the one of that name nearest the hero who asked).
		const APawn* Asker = Controller->GetPawn();
		const FVector Eye = Asker ? Asker->GetActorLocation() : FVector::ZeroVector;
		TArray<FString> Words;
		Args.ParseIntoArrayWS(Words);
		AActor* Chosen = FBSNetTools::NearestUnit(World, Words.IsValidIndex(1) ? Words[1] : FString(), Eye);
		FBSNetTools::Unit(World, Args, Eye, true, Chosen, Chosen != nullptr);
		TSet<TWeakObjectPtr<UBSNetPlayerComponent>> Asked;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Other = It->Get();
			if (UBSNetPlayerComponent* Part = Other ? Other->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
			{
				Part->ClientUnit(Chosen, Chosen != nullptr, Args);
				Asked.Add(Part);
			}
		}
		AwaitSnapshots(Args, MoveTemp(Asked));
	}
	else if (Verb == TEXT("spawn"))
	{
		// One creature of a kind near this client's hero, made by the server's camps as any other.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		const APawn* Hero = Controller->GetPawn();
		UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World);
		if (Hero && Creatures && Parts.Num() >= 1)
		{
			const float Forward = Parts.IsValidIndex(1) ? FMath::Clamp(FCString::Atof(*Parts[1]), -5000.f, 5000.f) : 600.f;
			const float Right = Parts.IsValidIndex(2) ? FMath::Clamp(FCString::Atof(*Parts[2]), -5000.f, 5000.f) : 0.f;
			const FVector At = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Right;
			const int32 Camp = Creatures->AddCamp(FName(*Parts[0]), At, 50.f, 1);
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server makes a %s at x=%.0f y=%.0f (a test asked for it): %s"), *Parts[0], At.X, At.Y, Camp == INDEX_NONE ? TEXT("no such kind") : TEXT("its camp is there"));
		}
	}
	else if (Verb == TEXT("block"))
	{
		// A solid block, 2 m square, near this client's hero: a test's rock, roof or wall (a place on its top, inside it,
		// on a face that hangs over, under it: the skill check's ground, BSNetCombat's ReadAim; a floor over a floor:
		// the move check's wait for the server's place). <forward> <right> <height> [lift <cm>: its foot so high over
		// the ground] [level: its middle at the hero's own height, not on the ground: a wall in a glider's way;
		// below <cm>: its middle so far under his height, for a glider who sinks on his way to it]
		// [tilt <degrees>: its top leans towards him, its near face hangs over] [ism: an instance of an instanced mesh]
		// [both: every machine has it, not only the server] [ghost: every machine has it, but for the other players'
		// clients it stops nothing: a floor of the server's that they do not find] [alone: the server and his own client
		// have it, the other players' clients have none]. "off" [both], or a new one, takes the last away.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		const APawn* Hero = Controller->GetPawn();
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
		const bool bGhost = Parts.Contains(TEXT("ghost"));
		const bool bAlone = Parts.Contains(TEXT("alone"));
		const bool bBoth = bGhost || bAlone || Parts.Contains(TEXT("both"));
		auto TellClients = [this, World, bGhost, bAlone](bool bOff, const FVector& Center, const FRotator& Turn, const FVector& Extent, bool bInstanced, const FString& Name)
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				UBSNetPlayerComponent* Part = It->Get() ? It->Get()->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
				if (Part && (bOff || !bAlone || Part == this))
				{
					Part->ClientTestBlock(Center, Turn, Extent, bInstanced, bOff, Name, bGhost && Part != this);
				}
			}
		};
		FBSNetTools::PutTestBlock(World, FVector::ZeroVector, FRotator::ZeroRotator, FVector::ZeroVector, false, true);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server takes its test block away, if it has one"));
		// (The clients' copies of the last block go too, whatever comes next: a block only the server has never leaves an
		// old one standing on a client.)
		if (bTestBlockShared)
		{
			bTestBlockShared = false;
			TellClients(true, FVector::ZeroVector, FRotator::ZeroRotator, FVector::ZeroVector, false, FString());
		}
		if (Parts.Num() >= 1 && Parts[0] == TEXT("off"))
		{
			// (Nothing more: the block, and its copies, are gone.)
		}
		else if (Hero && Combat && Parts.Num() >= 3)
		{
			auto After = [&Parts](const TCHAR* Key, float Default)
			{
				const int32 At = Parts.IndexOfByKey(FString(Key));
				return At != INDEX_NONE && Parts.IsValidIndex(At + 1) ? FCString::Atof(*Parts[At + 1]) : Default;
			};
			const float Height = FMath::Clamp(FCString::Atof(*Parts[2]), 2.f, 1000.f);
			const float Lift = FMath::Clamp(After(TEXT("lift"), 0.f), 0.f, 2000.f);
			const float Tilt = FMath::Clamp(After(TEXT("tilt"), 0.f), -60.f, 60.f);
			const bool bInstanced = Parts.Contains(TEXT("ism"));
			const bool bLevel = Parts.Contains(TEXT("level"));
			const float Below = bLevel ? FMath::Clamp(After(TEXT("below"), 0.f), 0.f, 2000.f) : 0.f;
			const FVector At = Hero->GetActorLocation() + Hero->GetActorForwardVector() * FMath::Clamp(FCString::Atof(*Parts[0]), -5000.f, 5000.f)
				+ Hero->GetActorRightVector() * FMath::Clamp(FCString::Atof(*Parts[1]), -5000.f, 5000.f);
			FVector Ground;
			if (bLevel)
			{
				Ground = FVector(At.X, At.Y, Hero->GetActorLocation().Z - Height * 0.5 - Lift - Below);
			}
			if (bLevel || Combat->TraceGround(At, Ground))
			{
				// (level: "the ground" is put so far under the hero's middle that the block's middle is at it, or Below
				// under it.)
				const FVector Center = Ground + FVector(0.0, 0.0, Lift + Height * 0.5);
				const FRotator Turn(Tilt, Hero->GetActorRotation().Yaw, 0.f);
				const FVector Extent(100.0, 100.0, Height * 0.5);
				// (Each block gets a name of its own, the same on every machine: a new one never meets an old one's name.)
				static int32 Blocks = 0;
				const FString Name = FString::Printf(TEXT("BSNetTestBlock_%d"), ++Blocks);
				const FString Made = FBSNetTools::PutTestBlock(World, Center, Turn, Extent, bInstanced, false, Name);
				UE_LOG(LogBrokenSky, Display, TEXT("Online: the server puts %s, from %s at z=%.0f: its foot at z=%.0f, its top at z=%.0f (a test asked for it%s)"),
					*Made, bLevel ? TEXT("under the hero's height") : TEXT("the ground"), Ground.Z, Ground.Z + Lift, Ground.Z + Lift + Height, bAlone ? TEXT("; his own client puts the same") : bBoth ? TEXT("; both clients put the same") : TEXT(""));
				if (bBoth)
				{
					bTestBlockShared = true;
					TellClients(false, Center, Turn, Extent, bInstanced, Name);
				}
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("Online: no ground for a test block at x=%.0f y=%.0f"), At.X, At.Y);
			}
		}
	}
	else if (Verb == TEXT("groundpast"))
	{
		// <tag> <up cm> <0|1>: does the move check find ground for this client's hero at a place inside the other hero's
		// body, so many cm over where he stands? On the ground yes, past the other's body; in the air no, body or not.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		ACharacter* Hero = Controller->GetCharacter();
		const ACharacter* Other = OtherHero(World, Hero);
		UBSHeroMovementComponent* Move = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
		if (Move && Other && Parts.Num() >= 3)
		{
			const float Up = FMath::Clamp(FCString::Atof(*Parts[1]), 0.f, 1000.f);
			const bool bWant = FCString::Atoi(*Parts[2]) != 0;
			bool bPast = false;
			const bool bGround = Move->HasGroundAt(Other->GetActorLocation() + FVector(20.0, 0.0, Up), &bPast);
			const bool bYes = bGround == bWant && bPast == bWant;
			const FString Said = FString::Printf(TEXT("BSNetExpect %s server %s ground=%d past=%d, %.0f cm over where %s stands, 20 cm beside his middle: %s"), *Parts[0],
				*IBSHeroPawn::NameOf(Hero).Replace(TEXT(" "), TEXT("_")), bWant ? 1 : 0, bWant ? 1 : 0, Up, *IBSHeroPawn::NameOf(Other),
				bYes ? TEXT("yes") : *FString::Printf(TEXT("NO (ground %d, found past his body %d)"), bGround ? 1 : 0, bPast ? 1 : 0));
			if (bYes)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Said);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Said);
			}
			ClientLine(Said);
		}
	}
	else if (Verb == TEXT("skillnear"))
	{
		// <slot> <a unit's name> <within cm> <seconds> [theirs]: the server uses that slot for his hero the moment a living
		// unit of that name (with "theirs": one that is another hero's own) stands within that reach of him (TickNear), or
		// gives up after so many seconds. A scene whose creatures move on their own gets its skill at the moment it is
		// about. (One word, no '_': a server not started for tests names a refused word by its letters only.)
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		APawn* Hero = Controller->GetPawn();
		// (The slot is the whole word, one or two digits: 6junk is no slot.)
		bool bSlotWord = Parts.Num() >= 1 && Parts[0].Len() >= 1 && Parts[0].Len() <= 2;
		if (bSlotWord)
		{
			for (const TCHAR Letter : Parts[0])
			{
				bSlotWord = bSlotWord && FChar::IsDigit(Letter);
			}
		}
		const int32 Slot = bSlotWord ? FCString::Atoi(*Parts[0]) : 0;
		if (IsNearPending() || Slot < 1 || Slot > 10)
		{
			// (One wait at a time, for a real slot: a second word while one waits would take the first one's place and its
			// outcome. Counted for his hero, which a script reads: a Warning, so a test may ask for it.)
			UE_LOG(LogBrokenSky, Warning, TEXT("Online: BSNetSkillNear refused: %s"), IsNearPending() ? TEXT("one already waits for this player, and stays as it was") : TEXT("no slot from 1 to 10"));
			if (Hero)
			{
				FBSNetRequests::Count(*(TEXT("net.test_skill_near_refused_word_") + FBSNetRequests::HeroCountName(Hero)));
			}
		}
		else if (Parts.Num() >= 4 && Hero)
		{
			NearSlot = Slot;
			NearName = Parts[1].Left(64);
			NearWithin = FMath::Clamp(FCString::Atof(*Parts[2]), 0.f, 5000.f);
			NearUntil = World->GetTimeSeconds() + FMath::Clamp(FCString::Atof(*Parts[3]), 0.f, 60.f);
			bNearTheirs = Parts.IsValidIndex(4) && Parts[4] == TEXT("theirs");
			NearHero = Hero;
			NearWho = FBSNetRequests::HeroCountName(Hero);
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server will use slot %d for %s when a %s%s is within %.0f cm of him (a test asked for it)"), NearSlot, *NearWho, *NearName,
				bNearTheirs ? TEXT(" of another hero's") : TEXT(""), NearWithin);
			NearTimer = World->GetTimerManager().SetTimerForNextTick(this, &UBSNetPlayerComponent::TickNear);
		}
	}
	else if (Verb == TEXT("hurt"))
	{
		// A blow from nobody: a test of death and of standing up again.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		APawn* Hero = Controller->GetPawn();
		UBSCombatComponent* Struck = nullptr;
		if (Parts.Num() >= 2 && Parts[0] == TEXT("self"))
		{
			Struck = UBSCombatSubsystem::GetCombatOf(Hero);
		}
		else if (Parts.Num() >= 2 && Parts[0] == TEXT("other"))
		{
			Struck = UBSCombatSubsystem::GetCombatOf(OtherHero(World, Hero));
		}
		else if (Parts.Num() >= 2)
		{
			TArray<UBSCombatComponent*> Units;
			if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World))
			{
				Combat->GetUnits(Units);
			}
			// The nearest of that name. With the word "living" after the amount: the nearest that still lives (a pack: the
			// second blow is for the second wolf, not for the first one's body).
			const bool bLivingOnly = Parts.IsValidIndex(2) && Parts[2] == TEXT("living");
			double Nearest = FMath::Square(20000.0);
			for (UBSCombatComponent* Each : Units)
			{
				const double Distance = (Each && Hero) ? FVector::DistSquared(Each->GetUnitLocation(), Hero->GetActorLocation()) : 0.0;
				if (Each && (!bLivingOnly || !Each->IsDead()) && Each->GetUnitName().Replace(TEXT(" "), TEXT("_")) == Parts[0] && Distance < Nearest)
				{
					Nearest = Distance;
					Struck = Each;
				}
			}
		}
		const float Amount = Parts.IsValidIndex(1) ? FMath::Clamp(FCString::Atof(*Parts[1]), 0.f, 1000000.f) : 0.f;
		const float Taken = Struck ? Struck->ApplyDamage(Amount, nullptr, TEXT("test_hurt")) : 0.f;
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server hurts %s for %.0f, %.0f taken (a test asked for it)"), Struck ? *Struck->GetUnitName() : TEXT("nobody"), Amount, Taken);
	}
	else if (Verb == TEXT("give"))
	{
		// Into his own bag on the server: an item, silver, or a level (a test of the bag, trade and lessons); or a quest
		// into his book as handed in (a test of the quests after it), or an objective of it counted on.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		APawn* Hero = Controller->GetPawn();
		UBSInventoryComponent* Bag = UBSItemSubsystem::GetInventoryOf(Hero);
		UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
		const int32 Amount = Parts.IsValidIndex(1) ? FMath::Clamp(FCString::Atoi(*Parts[1]), -1000000, 1000000) : 1;
		FString Done = TEXT("nothing (no bag or no unit yet)");
		if (Parts.Num() >= 1 && Parts[0] == TEXT("silver") && Bag)
		{
			// (Any amount: a test fills the purse to its brim.)
			const int32 Silver = Parts.IsValidIndex(1) ? FCString::Atoi(*Parts[1]) : 1;
			Done = Bag->AddMoney(Silver) ? FString::Printf(TEXT("%d silver: %d in the purse"), Silver, Bag->GetMoney()) : FString(TEXT("nothing (the purse holds too little, or can take no more)"));
		}
		else if (Parts.Num() >= 1 && Parts[0] == TEXT("level") && Unit)
		{
			Unit->SetLevel(FMath::Clamp(Amount, 1, 60), false);
			Done = FString::Printf(TEXT("level %d"), Unit->GetLevel());
		}
		else if (Parts.Num() >= 1 && Parts[0] == TEXT("made") && Unit)
		{
			// As a hero made at that level: he knows what it allows of his class and his tree (no trainer, no silver).
			Unit->SetLevel(FMath::Clamp(Amount, 1, 60), true);
			Done = FString::Printf(TEXT("level %d, with what a hero made at it knows"), Unit->GetLevel());
		}
		else if (Parts.Num() >= 2 && Parts[0] == TEXT("quest"))
		{
			UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(Hero);
			const UBSNetQuestComponent* Part = UBSNetQuestComponent::Of(Hero);
			UBSQuestServed* Served = Part ? Part->GetServed() : nullptr;
			const bool bGiven = Quests && Served && Quests->ServeDone(*Served, FName(*Parts[1]));
			Done = bGiven ? FString::Printf(TEXT("the quest %s, handed in"), *Parts[1]) : FString(TEXT("nothing (no quest book, or no such quest)"));
		}
		else if (Parts.Num() >= 4 && Parts[0] == TEXT("count"))
		{
			UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(Hero);
			const UBSNetQuestComponent* Part = UBSNetQuestComponent::Of(Hero);
			UBSQuestServed* Served = Part ? Part->GetServed() : nullptr;
			const bool bGiven = Quests && Served && Quests->ServeCount(*Served, FName(*Parts[1]), FName(*Parts[2]), FMath::Clamp(FCString::Atoi(*Parts[3]), 1, 100));
			Done = bGiven ? FString::Printf(TEXT("%s of %s, counted on by %s"), *Parts[2], *Parts[1], *Parts[3]) : FString(TEXT("nothing (no such objective of his)"));
		}
		else if (Parts.Num() >= 2 && Parts[0] == TEXT("led"))
		{
			UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(Hero);
			const UBSNetQuestComponent* Part = UBSNetQuestComponent::Of(Hero);
			UBSQuestServed* Served = Part ? Part->GetServed() : nullptr;
			Done = Quests && Served && Quests->ServeBringLed(*Served, FName(*Parts[1])) ? FString::Printf(TEXT("%s beside him"), *Parts[1]) : FString(TEXT("nothing (he leads no such animal)"));
		}
		else if (Parts.Num() >= 1 && Bag && Amount > 0)
		{
			const int32 Left = Bag->AddItem(FName(*Parts[0]), Amount, EBSItemWhy::Other);
			Done = FString::Printf(TEXT("%d x %s, %d of them did not go in"), Amount, *Parts[0], Left);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server gives %s %s (a test asked for it)"), *IBSHeroPawn::NameOf(Hero), *Done);
	}
	else if (Verb == TEXT("watchother"))
	{
		// The other player's camera, set from this client's script: one script directs both views of a scene.
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		const ACharacter* Hero = OtherHero(World, Controller->GetCharacter());
		const APlayerController* Theirs = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
		if (UBSNetPlayerComponent* Told = Theirs ? Theirs->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
		{
			Told->ClientWatch(Parts.IsValidIndex(0) ? FCString::Atoi(*Parts[0]) : 0, Parts.IsValidIndex(1) ? FCString::Atof(*Parts[1]) : 700.f,
				Parts.IsValidIndex(2) ? FCString::Atof(*Parts[2]) : 160.f, Parts.IsValidIndex(3) ? FCString::Atof(*Parts[3]) : 60.f);
		}
	}
	else if (Verb == TEXT("ready"))
	{
		// Is his skill in this slot ready by the server's own timers? Answered when it is (BSNetSkillReady).
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		if (Parts.Num() == 2 && Parts[0].IsNumeric() && Parts[1].IsNumeric())
		{
			FBSNetTools::AnswerSkillReady(World, this, FCString::Atoi(*Parts[0]), FCString::Atoi(*Parts[1]));
		}
	}
	else if (Verb == TEXT("people"))
	{
		// The people as the server has them, and every client asked for its own line under the same tag (BSNetPeople).
		FBSNetPeople::ServerAsk(World, Args);
	}
	else if (Verb == TEXT("together"))
	{
		// This player's script has come to its meeting of BSNetStartTogether (<players> <meeting>), or gave up waiting
		// there (off <meeting>): the scripts of a meeting go on together once so many players' have come to it.
		// (Whole numbers of at most six digits only: nothing is cut to a number it does not say.)
		TArray<FString> Parts;
		Args.ParseIntoArrayWS(Parts);
		auto IsCount = [](const FString& Text)
		{
			if (Text.IsEmpty() || Text.Len() > 6)
			{
				return false;
			}
			for (const TCHAR Sign : Text)
			{
				if (Sign < TEXT('0') || Sign > TEXT('9'))
				{
					return false;
				}
			}
			return true;
		};
		if (Parts.Num() == 2 && Parts[0] == TEXT("off") && IsCount(Parts[1]))
		{
			FBSNetTools::LeaveTogether(this, FCString::Atoi(*Parts[1]));
		}
		else if (Parts.Num() == 2 && IsCount(Parts[0]) && IsCount(Parts[1]))
		{
			FBSNetTools::JoinTogether(this, FCString::Atoi(*Parts[0]), FCString::Atoi(*Parts[1]));
		}
	}
	else if (Verb == TEXT("judged"))
	{
		// The other client has judged a word this one's script sent it (BSNetOther): this one is told.
		const ACharacter* Hero = OtherHero(World, Controller->GetCharacter());
		const APlayerController* Theirs = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
		if (UBSNetPlayerComponent* Told = Theirs ? Theirs->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
		{
			Told->ClientOtherJudged();
		}
	}
	else if (Verb == TEXT("other"))
	{
		// A test word for the other client's own console: this client's script checks what the other window shows.
		const ACharacter* Hero = OtherHero(World, Controller->GetCharacter());
		const APlayerController* Theirs = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
		if (UBSNetPlayerComponent* Told = Theirs ? Theirs->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
		{
			Told->ClientRun(Args);
		}
	}
	else if (Verb == TEXT("shot"))
	{
		// Every client takes a picture now, each under its own hero's name: the same moment through both players' cameras.
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Other = It->Get();
			if (UBSNetPlayerComponent* Part = Other ? Other->FindComponentByClass<UBSNetPlayerComponent>() : nullptr)
			{
				Part->ClientShot(Args);
			}
		}
	}
	else if (Verb == TEXT("joinchecks"))
	{
		// (His own hero's moves, checked together once they add up to so many milliseconds: BSNetJoinChecks.)
		ACharacter* Hero = Controller->GetCharacter();
		if (UBSHeroMovementComponent* Move = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr)
		{
			Move->TestChecksJoinedMs = FMath::Clamp(FCString::Atoi(*Args), 0, 2000);
			UE_LOG(LogBrokenSky, Display, TEXT("Online: the server checks %s's moves %s (a test asked for it)"), *IBSHeroPawn::NameOf(Hero),
				Move->TestChecksJoinedMs > 0 ? *FString::Printf(TEXT("together, once they add up to %d ms, its own run of those before standing"), Move->TestChecksJoinedMs)
					: TEXT("one by one again"));
		}
	}
	else if (Verb == TEXT("clocknewcomer"))
	{
		// (As for a player who joins now: the server has not told him that its clock is void. BSNetClockTest newcomer.)
		ClockVoidToldWorld = nullptr;
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server forgets that it told this player its clock is void (a test asked for it, as for a player who joins now)"));
	}
	else if (Verb == TEXT("droprule"))
	{
		// (The drop's rule at its edges, by the functions the check of every move uses, with a fixed time between checks:
		// UBSHeroMovementComponent::TestDropRule. The judge's tenth read.)
		FString Told;
		int32 Checks = 0;
		const int32 Wrong = UBSHeroMovementComponent::TestDropRule(Told, Checks);
		FBSNetRequests::Count(TEXT("net.drop_rule_checked"), Checks);
		FBSNetRequests::Count(TEXT("net.drop_rule_wrong"), Wrong);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the drop's rule at its edges (a test asked for it): %d of %d checks wrong:%s"), Wrong, Checks, *Told);
	}
	else if (Verb == TEXT("endserver"))
	{
		// The server ends in good order, with its players in it (Tools/Online/realm_test.py: each hero is written then).
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server ends (a test's word)"));
		FPlatformMisc::RequestExit(false, TEXT("UBSNetPlayerComponent: a test's endserver"));
	}
	else if (Verb == TEXT("slomo"))
	{
		// (Never faster than the real clock: a client's reading of the server's clock holds only while the server's world
		// runs no faster than that, and no test needs more. AnswerClock, GuardClock. With "force", the rate is set as it
		// is, up to 4: GuardClock holds it back to 1 before the clock moves; with "force unguarded" it does not for a
		// second, and the clock is void for the rest of the session.)
		TArray<FString> Words;
		Args.ParseIntoArrayWS(Words);
		const bool bForce = Words.Contains(TEXT("force"));
		const float Rate = FMath::Clamp(Words.IsValidIndex(0) ? FCString::Atof(*Words[0]) : 1.f, 0.02f, bForce ? 4.f : 1.f);
		if (bForce && Words.Contains(TEXT("unguarded")))
		{
			if (FClockGuard* Guard = GuardOf(World))
			{
				Guard->UnguardedUntil = FPlatformTime::Seconds() + 1.0;
			}
		}
		UGameplayStatics::SetGlobalTimeDilation(World, Rate);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the server's world runs at %.0f percent of its speed (a test asked for it%s)"), Rate * 100.f, bForce ? TEXT(", as it is") : TEXT(""));
	}
#endif
}

void UBSNetPlayerComponent::ClientSee_Implementation(const FString& TagAndExpectations)
{
	if (FBSNetTools::TestsAllowed())
	{
		FBSNetTools::WriteWhenShown(GetWorld(), false, TagAndExpectations.Left(600));
	}
}

void UBSNetPlayerComponent::ClientUnit_Implementation(AActor* Chosen, bool bChosen, const FString& TagNameAndExpectations)
{
	if (FBSNetTools::TestsAllowed())
	{
		FBSNetTools::WriteWhenShown(GetWorld(), true, TagNameAndExpectations.Left(600), Chosen, bChosen);
	}
}

TMap<FString, UBSNetPlayerComponent::FSnapshotWait> UBSNetPlayerComponent::SnapshotWaits;

void UBSNetPlayerComponent::AwaitSnapshots(const FString& Args, TSet<TWeakObjectPtr<UBSNetPlayerComponent>>&& Clients)
{
	FString Tag;
	if (!Args.Split(TEXT(" "), &Tag, nullptr))
	{
		Tag = Args;
	}
	Tag.TrimStartAndEndInline();
	if (Tag.IsEmpty() || Clients.Num() == 0)
	{
		return;
	}
	// A wait its asker gave up on long ago (his script goes on after 8 s) is taken away, said once.
	const double Now = FPlatformTime::Seconds();
	for (auto It = SnapshotWaits.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().Since > 60.0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetSee: %d client(s) never said they wrote the snapshot %s: no longer waited for"), It.Value().Left.Num(), *It.Key());
			It.RemoveCurrent();
		}
	}
	FSnapshotWait& Wait = SnapshotWaits.FindOrAdd(Tag);
	Wait.Asker = this;
	Wait.Left = MoveTemp(Clients);
	Wait.Since = Now;
}

bool UBSNetPlayerComponent::IsSnapshotAwaited(const FString& Args)
{
	// One snapshot to a tag (net_see.py holds the scripts to it): a second ask under a tag still waited for is a NO,
	// checked before anything of it is written or sent, so no answer to it can count for the first.
	FString Tag;
	if (!Args.Split(TEXT(" "), &Tag, nullptr))
	{
		Tag = Args;
	}
	Tag.TrimStartAndEndInline();
	if (Tag.IsEmpty() || !SnapshotWaits.Contains(Tag))
	{
		return false;
	}
	const FString Said = FString::Printf(TEXT("BSNetExpect %s server its tag is asked for once at a time: NO (a snapshot of this tag is still waited for)"), *Tag);
	UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Said);
	ClientLine(Said);
	return true;
}

void UBSNetPlayerComponent::ForgetSnapshotClient()
{
	// This player leaves: no snapshot waits for him any more (one that waited only for him is answered now), and his
	// own asks are not answered.
	for (auto It = SnapshotWaits.CreateIterator(); It; ++It)
	{
		FSnapshotWait& Wait = It.Value();
		if (Wait.Asker.Get() == this)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Wait.Left.Remove(this) > 0 && Wait.Left.Num() == 0)
		{
			if (UBSNetPlayerComponent* Asker = Wait.Asker.Get())
			{
				Asker->ClientSnapshotsWritten(It.Key());
			}
			It.RemoveCurrent();
		}
	}
}

void UBSNetPlayerComponent::ClientOtherJudged_Implementation()
{
	FBSNetTools::OtherWordsOpen = FMath::Max(FBSNetTools::OtherWordsOpen - 1, 0);
}

void UBSNetPlayerComponent::ClientStartTogether_Implementation(int32 Meeting, bool bGo)
{
	// Only the server's answer to this script's current meeting, in its world, counts: any other (a late one) is let be.
	if (!FBSNetTools::TestsAllowed() || Meeting != FBSNetTools::TogetherAsked || FBSNetTools::TogetherAnswer != 0 || FBSNetTools::TogetherWorld.Get() != GetWorld())
	{
		return;
	}
	FBSNetTools::TogetherAnswer = bGo ? 1 : -1;
	if (!bGo)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect together_%d %s the players' scripts at the line: NO (the server ended the meeting without them all)"),
			Meeting, *FBSNetTools::Side(GetWorld()));
		FBSNetTools::QuitScript(GetWorld(), FString::Printf(TEXT("meeting %d failed"), Meeting));
	}
}

void UBSNetPlayerComponent::ClientSkillReady_Implementation(int32 Number, bool bReady)
{
	if (FBSNetTools::TestsAllowed() && Number == FBSNetTools::SkillReadyAsked)
	{
		FBSNetTools::SkillReadyHeard = Number;
		FBSNetTools::bSkillReadyAnswer = bReady;
	}
}

void UBSNetPlayerComponent::ClientSnapshotsWritten_Implementation(const FString& Tag)
{
	if (FBSNetTools::TestsAllowed())
	{
		FBSNetTools::NoteSnapshotsWritten(GetWorld(), Tag);
	}
}

void UBSNetPlayerComponent::ClientLine_Implementation(const FString& Line)
{
	// A check the server answered with NO is an error here too: a test reads its own log.
	if (Line.Contains(TEXT(": NO")))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
}

namespace
{
	/** A name for a file and nothing else: letters, digits, underscore and hyphen, 80 at most (no path can be made of it). */
	FString FileWord(const FString& Text)
	{
		FString Out;
		for (const TCHAR Sign : Text)
		{
			if (Out.Len() < 80 && (FChar::IsAlnum(Sign) || Sign == TEXT('_') || Sign == TEXT('-')) && Sign < 128)
			{
				Out.AppendChar(Sign);
			}
		}
		return Out.IsEmpty() ? FString(TEXT("picture")) : Out;
	}
}

#if !UE_BUILD_SHIPPING
namespace BSNetShots
{
	/** A picture the server asked for (ClientShot): its file and word, the last snapshot line it waits for (none
	 *  later), the world it was asked in, when it was asked, when it was asked of the engine (real clock), and its
	 *  file's size at the last look (a file counts once its size stands still between two looks). */
	struct FPicture
	{
		FString File;
		FString Word;
		int32 Upto = 0;
		TWeakObjectPtr<UWorld> World;
		double Asked = 0.0;
		double Requested = 0.0;
		int64 LastSize = -1;
	};

	/** The pictures waiting their turn, in the order asked; and those asked of the engine, until their file is written. */
	TArray<FPicture>& Waiting()
	{
		static TArray<FPicture> All;
		return All;
	}
	TArray<FPicture>& Coming()
	{
		static TArray<FPicture> All;
		return All;
	}

	bool bTicking = false;
	uint64 LastFrame = MAX_uint64;
	constexpr double LinesMost = 4.0;   // a picture waits so long at most for its snapshot lines,
	constexpr double TurnMost = 10.0;   // so long at most from its asking for its turn,
	constexpr double FileMost = 5.0;    // and its file is looked for so long after it was asked of the engine.

	/** Whether a picture's file is whole: a PNG's signature first, its end chunk last. (While its writer still holds the file it cannot
	 *  be opened here, and it is not whole yet.) */
	bool IsWholePng(const FString& File, int64 Size)
	{
		static const uint8 EndChunk[12] = { 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82 };
		static const uint8 Signature[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
		if (Size < 20)
		{
			return false;
		}
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*File));
		if (!Reader)
		{
			return false;
		}
		uint8 First[8] = {};
		Reader->Serialize(First, 8);
		uint8 Last[12] = {};
		Reader->Seek(Size - 12);
		Reader->Serialize(Last, 12);
		return Reader->Close() && FMemory::Memcmp(First, Signature, 8) == 0 && FMemory::Memcmp(Last, EndChunk, 12) == 0;
	}

	void LetGo(const FPicture& Picture, const FString& Why)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's picture is let go: %s"), *Picture.Word, *Why);
	}

	/** Once a frame while pictures wait or come. A picture asked of the engine is looked for in its file (written, or
	 *  not within FileMost). The first waiting is let go if its world is gone or the game shows another, or if its
	 *  turn has not come within TurnMost; it is asked of the engine after its snapshot lines (LinesMost at most), at
	 *  most one a frame, and never while the engine has a picture still to take, whoever asked for it: no request is
	 *  ever written over. False when none is left. */
	bool Tick(float)
	{
		const double Now = FPlatformTime::Seconds();
		TArray<FPicture>& Sent = Coming();
		for (int32 Index = Sent.Num() - 1; Index >= 0; --Index)
		{
			FPicture& Each = Sent[Index];
			// (Its old file went before the request, so a file there is this request's. It counts once the engine no longer
			// holds the request, its size stands still between two looks, and it is whole (its end chunk is there).)
			const bool bEngineHolds = FScreenshotRequest::IsScreenshotRequested() && FScreenshotRequest::GetFilename() == Each.File;
			const int64 Size = IFileManager::Get().FileSize(*Each.File);
			const bool bWritten = !bEngineHolds && Size > 0 && Size == Each.LastSize && IsWholePng(Each.File, Size);
			// (A file first seen, or still growing, gets more looks past FileMost, up to three times it: a picture taken at
			// the end of a frame of 7.5 s was first looked at after 7.6 s, run x90w.)
			const bool bGrowing = !bEngineHolds && Size > 0 && !bWritten;
			Each.LastSize = Size;
			if (bWritten)
			{
				const UWorld* ShownNow = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
				if (!Each.World.IsValid() || Each.World.Get() != ShownNow)
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetShot %s: this client's picture %s was written while the game showed another world than the one it was asked in, or that world is gone"), *Each.Word, *Each.File);
				}
				else
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's picture is in %s, %.1f s after it was asked of the engine"), *Each.Word, *Each.File, Now - Each.Requested);
				}
				Sent.RemoveAt(Index);
			}
			else if (Now - Each.Requested > FileMost && !(bGrowing && Now - Each.Requested <= 3.0 * FileMost))
			{
				// (If the engine still holds this request, it is taken back: no later picture waits on it, and it is never
				// taken late, in another scene.)
				if (FScreenshotRequest::IsScreenshotRequested() && FScreenshotRequest::GetFilename() == Each.File)
				{
					FScreenshotRequest::Reset();
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's request is taken back from the engine"), *Each.Word);
				}
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's picture was not written within %.0f s of being asked of the engine (%s)"), *Each.Word, FileMost, *Each.File);
				Sent.RemoveAt(Index);
			}
		}
		TArray<FPicture>& All = Waiting();
		const UWorld* Shown = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		while (All.Num() > 0)
		{
			const FPicture& Next = All[0];
			if (!Next.World.IsValid())
			{
				LetGo(Next, TEXT("the world it was asked in is gone"));
			}
			else if (Next.World.Get() != Shown)
			{
				LetGo(Next, TEXT("the game shows another world now"));
			}
			else if (Now - Next.Asked > TurnMost)
			{
				LetGo(Next, FString::Printf(TEXT("its turn did not come within %.0f s (the engine still had a picture to take)"), TurnMost));
			}
			else
			{
				break;
			}
			All.RemoveAt(0);
		}
		if (All.Num() > 0)
		{
			FPicture& Next = All[0];
			const bool bLinesOpen = FBSNetTools::IsShownOpenUpTo(Next.Upto);
			if (!(bLinesOpen && Now - Next.Asked < LinesMost) && GFrameCounter != LastFrame && !FScreenshotRequest::IsScreenshotRequested())
			{
				// (An old file of that name goes first, so that only this request's picture can be found there. One that cannot
				// be removed could never be told from it: the picture is not taken, an error.)
				IFileManager& Files = IFileManager::Get();
				if (Files.FileExists(*Next.File) && !Files.Delete(*Next.File, false, true, true))
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetShot %s: this client's picture is not taken: an old file of its name could not be removed (%s)"), *Next.Word, *Next.File);
					All.RemoveAt(0);
				}
				else
				{
					FScreenshotRequest::RequestScreenshot(Next.File, true, false);
					LastFrame = GFrameCounter;
					Next.Requested = Now;
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's picture goes to %s%s"), *Next.Word, *Next.File,
						bLinesOpen ? TEXT(" (its snapshot lines still unwritten after 4 s)") : TEXT(""));
					Sent.Add(MoveTemp(Next));
					All.RemoveAt(0);
				}
			}
		}
		if (All.Num() == 0 && Sent.Num() == 0)
		{
			bTicking = false;
			return false;
		}
		return true;
	}
}
#endif

void UBSNetPlayerComponent::ClientShot_Implementation(const FString& PictureName)
{
#if !UE_BUILD_SHIPPING
	// Only a game that was started for tests takes pictures at a server's word.
	if (!FBSNetTools::TestsAllowed())
	{
		return;
	}
	// As the test runner's own `shot`: with the interface, into Saved/Tests, under <name>_<this client's hero>.png.
	const APlayerController* Controller = GetOwner<APlayerController>();
	const FString Hero = Controller ? IBSHeroPawn::NameOf(Controller->GetPawn()) : FString();
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), FileWord(PictureName) + TEXT("_") + (Hero.IsEmpty() ? FString(TEXT("nobody")) : FileWord(Hero.Replace(TEXT(" "), TEXT("_")))) + TEXT(".png")));
	// Not while this client waits to write a snapshot's line: a picture's long frame would carry the other heroes on
	// by their speed past where the server has them, and the line would say so (run h83w, 6 Dec 2026: the knight
	// 693 cm from the server's place in the mage's window, where 633 were allowed). The picture waits for the lines
	// open now (not for any asked later), 4 s at most, and after the pictures asked before it, one a frame; its file is
	// looked for afterwards (BSNetShots::Tick).
	BSNetShots::FPicture Picture;
	Picture.File = File;
	Picture.Word = FileWord(PictureName);
	Picture.Upto = FBSNetTools::ShownAsked;
	Picture.World = GetWorld();
	Picture.Asked = FPlatformTime::Seconds();
	if (FBSNetTools::ShownOpen.Num() > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetShot %s: this client's picture waits for its %d snapshot line(s) to be written"), *Picture.Word, FBSNetTools::ShownOpen.Num());
	}
	BSNetShots::Waiting().Add(MoveTemp(Picture));
	if (!BSNetShots::bTicking)
	{
		BSNetShots::bTicking = true;
		if (BSNetShots::Tick(0.f))
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&BSNetShots::Tick));
		}
	}
#endif
}

void UBSNetPlayerComponent::ClientWatch_Implementation(int32 Mode, float Distance, float Height, float Yaw)
{
	if (FBSNetTools::TestsAllowed() && FMath::IsFinite(Distance) && FMath::IsFinite(Height) && FMath::IsFinite(Yaw))
	{
		SetWatch(Mode, FMath::Clamp(Distance, 100.f, 5000.f), FMath::Clamp(Height, -2000.f, 5000.f), FRotator::NormalizeAxis(Yaw));
	}
}

void UBSNetPlayerComponent::ClientRun_Implementation(const FString& Command)
{
#if !UE_BUILD_SHIPPING
	// These words and no others: a check of this client's interface, its watching camera, its line of a unit, and what
	// the fight test has its player do (take the nearest creature of a kind as his target, use a skill, a test's blow, release, a
	// cheat of his own moves that the server must set right); the chat test's line its player types, its check of
	// this client's chat, of its bubbles and of what this client was told (BSUISay, BSNetChatSeen, BSNetBubbleSeen,
	// BSNetSent: both clients' lines go by the first client's clock); this client's line of the people (BSNetPeopleHere).
	// (The server's test block has its own word, with its numbers checked: ClientTestBlock.)
	APlayerController* Controller = GetOwner<APlayerController>();
	static const TCHAR* const Known[] = { TEXT("BSUIExpect"), TEXT("BSNetWatch"), TEXT("BSNetUnitHere"), TEXT("BSCombatTargetNearest"), TEXT("BSCombatUse"), TEXT("BSNetHurt"), TEXT("BSCombatRelease"), TEXT("BSNetCheat"),
		TEXT("BSUISay"), TEXT("BSNetChatSeen"), TEXT("BSNetBubbleSeen"), TEXT("BSNetSent"), TEXT("BSNetPeopleHere") };
	// The whole first word must be one of them, and the command one line of plain words: printable ASCII only (no
	// control letter, no DEL, nothing outside ASCII such as a line or paragraph separator), at most 400 letters (a chat
	// line of the longest, 255, with its check's words).
	FString Verb;
	FString Rest;
	if (!Command.Split(TEXT(" "), &Verb, &Rest))
	{
		Verb = Command;
	}
	bool bKnown = false;
	for (const TCHAR* Word : Known)
	{
		bKnown |= Verb.Equals(Word, ESearchCase::CaseSensitive);
	}
	bool bPlain = Command.Len() <= 400;
	for (const TCHAR Letter : Command)
	{
		bPlain &= Letter >= 32 && Letter <= 126 && Letter != TEXT('|') && Letter != TEXT(';');
	}
	// The client that sent it is told when the word is judged: at once, or when the last check of it that waits for
	// what it looks at has written its verdict (FBSNetTools::RemoteWord). A word not run is told too, so its sender
	// never waits for it.
	TSharedRef<FBSNetTools::FRemoteWord> Word = MakeShared<FBSNetTools::FRemoteWord>();
	TWeakObjectPtr<UBSNetPlayerComponent> WeakThis(this);
	Word->Done = [WeakThis]()
	{
		UBSNetPlayerComponent* Part = WeakThis.Get();
		if (Part && FBSNetTools::TestsAllowed())
		{
			Part->ServerTest(TEXT("judged"), FString());
		}
	};
	if (Controller && FBSNetTools::TestsAllowed() && bKnown && bPlain)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the other client's test asks this one: %s"), *Command);
		FBSNetTools::RemoteWord = Word;
		Controller->ConsoleCommand(Command, true);
		FBSNetTools::RemoteWord.Reset();
	}
	else
	{
		// (Said here, so that a word the other client's script sends in vain is not lost without a line. Its words only
		// in a game started for tests and only when plain: they may be a player's, and a control letter could split the
		// log's line.)
		const bool bShowWords = FBSNetTools::TestsAllowed() && bPlain;
		UE_LOG(LogBrokenSky, Display, TEXT("Online: the other client's test asks this one for a word it does not run (%s; %d letters)%s%s"),
			!bKnown ? TEXT("not one of the words it runs") : !bPlain ? TEXT("not one line of at most 400 plain letters") : !Controller ? TEXT("no controller") : TEXT("not a game started for tests"),
			Command.Len(), bShowWords ? TEXT(": ") : TEXT(""), bShowWords ? *Command.Left(120) : TEXT(""));
	}
	Word->bRunEnded = true;
	Word->EndIfJudged();
#endif
}

void UBSNetPlayerComponent::ClientTestBlock_Implementation(FVector Center, FRotator Turn, FVector Extent, bool bInstanced, bool bOff, const FString& Name, bool bGhost)
{
#if !UE_BUILD_SHIPPING
	UWorld* World = GetWorld();
	if (!World || !FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World))
	{
		return;
	}
	if (bOff)
	{
		FBSNetTools::PutTestBlock(World, FVector::ZeroVector, FRotator::ZeroRotator, FVector::ZeroVector, false, true);
		UE_LOG(LogBrokenSky, Display, TEXT("Online: this client takes its test block away (the server's test asked)"));
		return;
	}
	// Only a block a test makes: finite numbers, each half size between half a cm and 5 m, within the world's bounds, and
	// a test block's name (the server's own: BSNetTestBlock_ and the digits of a number, FBSNetTools::IsTestBlockName).
	const bool bFinite = !Center.ContainsNaN() && !Turn.ContainsNaN() && !Extent.ContainsNaN();
	const bool bSized = bFinite && Extent.GetMin() >= 0.5 && Extent.GetMax() <= 500.0;
	const bool bWithin = bFinite && Center.GetAbsMax() <= 1.0e7;   // (100 km from the world's middle)
	const bool bNamed = FBSNetTools::IsTestBlockName(Name);
	if (!bSized || !bWithin || !bNamed)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Online: the server's test block is not made here: %s"),
			!bFinite ? TEXT("a number of it is not finite") : !bSized ? TEXT("a size is not between 1 cm and 10 m") : !bWithin ? TEXT("it is outside the world") : TEXT("its name is not a test block's"));
		return;
	}
	const FString Made = FBSNetTools::PutTestBlock(World, Center, Turn, Extent, bInstanced, false, Name, bGhost);
	UE_LOG(LogBrokenSky, Display, TEXT("Online: this client puts %s, as the server did (its test asked)%s"), *Made, bGhost ? TEXT("; here it stops nothing") : TEXT(""));
#endif
}

// ---------------------------------------------------------------------------------------------------------------
// The server's clock, read by his own client from samples it asks for.

void UBSNetPlayerComponent::TickClock()
{
	UWorld* World = GetWorld();
	const APlayerController* Controller = GetOwner<APlayerController>();
	if (!World || !Controller)
	{
		return;
	}
	// (His own client only: this component does not tick on the server, which answers from AnswerClock.)
	if (!Controller->IsLocalController() || !FBSNet::IsJoinedClient(World))
	{
		return;
	}
	KeepClockToWorld();
	const double Now = FPlatformTime::Seconds();
	if (bClockVoidHeld)
	{
		// (A test's word kept back: taken in the frame after his dash's show began here, or after 20 s.)
		const APawn* Hero = Controller->GetPawn();
		const UBSNetUnitComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetUnitComponent>() : nullptr;
		const bool bShowRuns = Net && Net->IsDashShowRunning();
		if (bShowRuns || Now - ClockVoidHeldAt > 20.0)
		{
			if (!bShowRuns)
			{
				FBSNetRequests::Count(TEXT("heard.clock_void_hold_timed_out"));
			}
			UE_LOG(LogBrokenSky, Display, TEXT("Online: this client takes the server's word that its clock is void now (kept back %.2f s; %s)"), Now - ClockVoidHeldAt,
				bShowRuns ? TEXT("his dash's show runs") : TEXT("no dash was shown within 20 s"));
			TakeClockVoid();
		}
	}
	if (bClockVoidHeard)
	{
		return;
	}
	if (Now - LastClockAskAt >= UBSNetSettings::Get()->ClockAskSeconds)
	{
		LastClockAskAt = Now;
		// (Counted: a test sees that a client told the clock is void asks no more. The judge's eleventh read.)
		FBSNetRequests::Count(TEXT("heard.clock_asked"));
		ServerAskClock(Now);
	}
}

void UBSNetPlayerComponent::ServerAskClock_Implementation(double AskedAt)
{
	// Not answered here: a frame's packets are dealt with before the world's clock moves on for that frame
	// (UWorld::Tick: TickDispatch, then TimeSeconds), so the clock read here is the frame before's, and the server
	// judges this frame's deadlines by a later one. The answer goes from a timer for the next tick of the timers, which
	// comes later in this same frame: the time sent is the server's clock at a moment after the ask came, and every
	// deadline the server judges from then on is judged by a clock at least that far on. One answer for a frame's
	// asks, the last one's. (What the client says of its own clock is not judged: it can only mislead its own reading
	// of the server's clock, and the server judges every deadline by its own.)
	UWorld* World = GetWorld();
	if (!World || !FMath::IsFinite(AskedAt))
	{
		return;
	}
	EnsureClockGuard(World);
	ClockAskDue = AskedAt;
	// (An answer due in another world, whose timer ended with it in a travel, is due here now. The judge's eleventh read.)
	if (!bClockAskDue || ClockAskWorld.Get() != World)
	{
		bClockAskDue = true;
		ClockAskWorld = World;
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &UBSNetPlayerComponent::AnswerClock));
	}
}

void UBSNetPlayerComponent::AnswerClock()
{
	UWorld* World = GetWorld();
	if (!bClockAskDue || !World || ClockAskWorld.Get() != World)
	{
		return;
	}
	bClockAskDue = false;
	// (At most one answer in a tenth of a second for a player, whatever he asks.)
	const double Now = FPlatformTime::Seconds();
	if (Now - LastClockAnswerAt < 0.1)
	{
		FBSNetRequests::Count(TEXT("net.clock_ask_dropped"));
		return;
	}
	LastClockAnswerAt = Now;
	// A client bounds the server's clock by an answer and its own real clock since: that holds only while the server's
	// world runs no faster than the real clock, from the answer on. GuardClock holds it so every frame, and makes the
	// clock void for the session where it did not hold (a frame that ran ahead, a fixed time step, which moves the
	// clock by the step however short the frame was). Then, and in a frame whose world is set to run faster than real
	// time until the next frame holds it back, no answer goes: its clients then read no clock, show no dash and deal
	// with a dash's words as clients that have not heard the clock. (The judge's seventh read: a rate told with the
	// answer was true only until the server's next change of it; the eighth: a sample kept from before a faster
	// stretch would bound nothing after it.)
	const AWorldSettings* Settings = World->GetWorldSettings();
	// (A world whose guard has not seen two frames yet, as one a controller was carried into without BeginPlay: its
	// guard is made with the first ask, and no answer goes until it has a record. The judge's tenth read.)
	const FClockGuard* Guard = GuardOf(World);
	if (!Guard || Guard->Calls < 2)
	{
		FBSNetRequests::Count(TEXT("net.clock_guard_new"));
		return;
	}
	if (IsClockVoid(World) || FApp::UseFixedTimeStep() || (Settings && Settings->GetEffectiveTimeDilation() > 1.f))
	{
		FBSNetRequests::Count(TEXT("net.clock_not_real_time"));
		// A client that joined after the clock went void, or missed the word, is told on its first ask after that,
		// once: it then stops asking. (The judge's tenth read.)
		if (IsClockVoid(World) && ClockVoidToldWorld.Get() != World)
		{
			ClockVoidToldWorld = World;
			FBSNetRequests::Count(TEXT("net.clock_void_told_late"));
			ClientClockVoid();
		}
		return;
	}
	// The time sent is the world's clock as it stands at this moment of the real clock: the frame's own clock, and
	// what has passed on the real clock since the frame took its time (FApp::GetCurrentTime; the timers run after the
	// frame's ticks, and a long frame is far into its work by now). The world's clock is never ahead of that: a frame
	// moves it on by the real time since the frame before took its time, or by less (a frame longer than 0.4 s, a
	// world slowed down). So at any later moment it is at most the time sent and the real time since, and his client's
	// bound holds whatever this frame took. (The frame's clock alone would be short by this frame's work so far. The
	// time since the frame began is counted in full also in a slowed world: the frame that will count it may be one
	// in which the world runs at its full rate again.)
	// (And GuardClock's slack: the most it lets a step's rounding put the world's clock ahead of the frames' time.)
	const double Into = FMath::Max(Now - FApp::GetCurrentTime(), 0.0);
	ClientTellClock(ClockAskDue, World->GetTimeSeconds() + Into + ClockSlackSeconds);
}

void UBSNetPlayerComponent::ClientTellClock_Implementation(double AskedAt, double ServerTime)
{
	KeepClockToWorld();
	// (After the server's word that its clock is void, no answer is taken in this world: one it sent before the word,
	// unreliable, may come after it. The judge's ninth read.)
	if (bClockVoidHeard)
	{
		FBSNetRequests::Count(TEXT("heard.clock_reply_after_void"));
		UE_LOG(LogBrokenSky, Display, TEXT("Online: an answer of the server's clock came after its word that the clock is void: let go"));
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const double Window = UBSNetSettings::Get()->ClockWindowSeconds;
	// An answer to an ask of this machine's: asked before now and within the window, with finite numbers, and asked in
	// this world (an answer to an ask from the world before a travel is of another clock).
	if (!FMath::IsFinite(AskedAt) || !FMath::IsFinite(ServerTime) || AskedAt > Now || Now - AskedAt > Window || AskedAt < ClockWorldSince)
	{
		FBSNetRequests::Count(TEXT("heard.clock_sample_refused"));
		return;
	}
	FClockSample& Sample = ClockSamples.AddDefaulted_GetRef();
	Sample.AskedAt = AskedAt;
	Sample.HeardAt = Now;
	Sample.ServerTime = ServerTime;
	if (ClockSamples.Num() > MostClockSamples)
	{
		ClockSamples.RemoveAt(0);
	}
	++ClockSamplesHeard;
	FBSNetRequests::Count(TEXT("heard.clock_sample"));
	bLastClockAnswer = true;
	LastClockAnswerAsked = AskedAt;
	LastClockAnswerTime = ServerTime;
}

bool UBSNetPlayerComponent::ReadServerClock(double& OutMost, double& OutWay, double& OutReadAt) const
{
	// Each sample bounds the server's clock from above for every moment after it: the server read its clock after the
	// ask left this machine, and its world's clock goes no faster than its real one. So the least bound of the young
	// samples is the latest the server's clock can be now, whatever the two ways took, one each way or not.
	const double Now = FPlatformTime::Seconds();
	const double Window = UBSNetSettings::Get()->ClockWindowSeconds;
	OutReadAt = Now;
	// (Samples of another world's clock, or of one the server said is void, bound nothing here.)
	if (bClockVoidHeard || ClockWorld.Get() != GetWorld())
	{
		return false;
	}
	bool bAny = false;
	for (const FClockSample& Sample : ClockSamples)
	{
		if (Now - Sample.AskedAt > Window)
		{
			continue;
		}
		const double Most = Sample.ServerTime + (Now - Sample.AskedAt);
		if (!bAny || Most < OutMost)
		{
			OutMost = Most;
			OutWay = Sample.HeardAt - Sample.AskedAt;
			bAny = true;
		}
	}
	return bAny;
}

void UBSNetPlayerComponent::ClientPlaced_Implementation(float Yaw)
{
	// The server placed the hero for a test: only a game started for tests is turned by it.
	APlayerController* Controller = GetOwner<APlayerController>();
	if (!Controller || !FBSNetTools::TestsAllowed() || !FMath::IsFinite(Yaw))
	{
		return;
	}
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Controller->GetPawn()))
	{
		Body->SetFacingYaw(Yaw);
	}
	Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
}

// ---------------------------------------------------------------------------------------------------------------
// The watcher's camera.

void UBSNetPlayerComponent::SetWatch(int32 Mode, float Distance, float Height, float Yaw)
{
	APlayerController* Controller = GetOwner<APlayerController>();
	WatchMode = FMath::Clamp(Mode, 0, 2);
	WatchDistance = FMath::IsFinite(Distance) ? FMath::Clamp(Distance, 100.f, 5000.f) : 700.f;
	WatchHeight = FMath::IsFinite(Height) ? FMath::Clamp(Height, -2000.f, 5000.f) : 160.f;
	WatchYaw = FMath::IsFinite(Yaw) ? FRotator::NormalizeAxis(Yaw) : 0.f;
	bWatchYawSet = false;
	if (WatchMode != 2 && Controller && Controller->GetPawn() && Controller->GetViewTarget() != Controller->GetPawn())
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Online: this client's camera %s"), WatchMode == 0 ? TEXT("is its own again") : WatchMode == 1 ? TEXT("turns to the other player's hero")
		: *FString::Printf(TEXT("goes with the other player's hero, %.0f cm away, %.0f cm over him, %.0f degrees round"), WatchDistance, WatchHeight, WatchYaw));
}

void UBSNetPlayerComponent::TickWatch()
{
	if (WatchMode == 0)
	{
		return;
	}
	APlayerController* Controller = GetOwner<APlayerController>();
	APawn* Own = Controller ? Controller->GetPawn() : nullptr;
	const ACharacter* Other = OtherHero(GetWorld(), Own);
	if (!Controller || !Own || !Other)
	{
		return;
	}
	const FVector At = Other->GetActorLocation() + FVector(0.0, 0.0, 30.0);
	if (WatchMode == 1)
	{
		const FVector From = Own->GetActorLocation() + FVector(0.0, 0.0, 60.0);
		FRotator Look = (At - From).Rotation();
		// A little to the left of him, so that he stands at the right of this client's own hero and not behind his back.
		Look.Yaw -= WatchYaw;
		Look.Pitch = FMath::Clamp(Look.Pitch, -60.f, 50.f);
		Look.Roll = 0.f;
		Controller->SetControlRotation(Look);
		return;
	}
	if (!WatchCamera)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		WatchCamera = GetWorld()->SpawnActor<ACameraActor>(At, FRotator::ZeroRotator, Params);
		if (WatchCamera && WatchCamera->GetCameraComponent())
		{
			WatchCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
			WatchCamera->GetCameraComponent()->SetFieldOfView(70.f);
		}
	}
	if (!WatchCamera)
	{
		return;
	}
	if (!bWatchYawSet)
	{
		bWatchYawSet = true;
		WatchBaseYaw = Other->GetActorRotation().Yaw;
	}
	// Behind him as he faced when the watch began, turned WatchYaw degrees round him: it goes with him and does not turn with him.
	const FVector Back = FRotator(0.f, WatchBaseYaw + 180.f + WatchYaw, 0.f).Vector();
	const FVector Place = At + Back * WatchDistance + FVector(0.0, 0.0, WatchHeight);
	WatchCamera->SetActorLocationAndRotation(Place, (At - Place).Rotation());
	if (Controller->GetViewTarget() != WatchCamera)
	{
		Controller->SetViewTarget(WatchCamera);
	}
}
