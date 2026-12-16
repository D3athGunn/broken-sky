#include "CoreMinimal.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"
#include "BrokenSky.h"
#include "BSNet.h"
#include "BSCombatComponent.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSAIPlayerSubsystem.h"
#include "BSHeroMovementComponent.h"
#include "BSHeroPawn.h"
#include "BSNetCensus.h"
#include "BSNetRequests.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include <intrin.h>
#endif

/**
 * The load test's read-out of the server (online stage 4, piece J; Tools/Online/load/README.md, "The load test").
 *
 * BSNetPerf gives one line for a stretch of time. The load test wants the ticks themselves: where the slow ones come
 * from (the packets, the world, the actors, the sending, the garbage collection) and what the server sent in each. So
 * a server started with -BSLoadTicks=<file> writes one row for every tick of its world to that file, and every ten
 * seconds a line "BSLoadServer:" to its log. Tools/Online/load/load_table.py works the table out of both.
 *
 *   -BSLoadTicks=<file>                          the rows (comma-separated; the first line names the columns)
 *   -BSLoadFoes=<kind>:<count>,...@<x>,<y>       the crowded case's fight: those creatures stand at that place from the
 *                                                first player on, and get their health back when it falls under half, so
 *                                                the fight with everyone in it lasts as long as the run
 *
 * Both are read from the command line of a dedicated server only, and never in a shipping build. A server without
 * them binds nothing.
 *
 * The long run (piece V) reads two things more from the same switch. The line every ten seconds has the moves the server
 * took and refused since its start, of the heroes who have left as well. And whenever the realm has been empty for
 * LeftAfter seconds, before the first player and again after each time the last one left, it clears the memory and writes
 * a line "BSLoadLeft: round=<n>" with what is still here, and beside the ticks a file left_<n>.csv with how many objects
 * of each class there are: what grows from round to round stayed behind (Tools/Online/load/left_check.py). The line has
 * also the most there was of each while the players were here (most.<name>, looked at every second) and the chat lines
 * given out since the start, so that a visit in which nothing happened is not taken for one that left nothing.
 */
#if !UE_BUILD_SHIPPING
namespace
{
	const FName LoadPlace(TEXT("load_test"));

	struct FLoadRow
	{
		double Utc = 0.0;      // seconds since the day's start, UTC
		float TickMs = 0.f;    // the busy part: the world's tick from its start to its end
		float ReceiveMs = 0.f; // ... of it: the packets read and their calls run
		float BeforeMs = 0.f;  // ... then up to the actors' ticks
		float ActorsMs = 0.f;  // ... the actors' ticks, timers and what hangs on them
		float AfterMs = 0.f;   // ... after them: what is sent, and the garbage collection
		float GcMs = 0.f;      // ... of that, at most this for the clearing of memory: all after the packets went out, in a tick with a part of it
		float WorkMs = 0.f;    // of the tick: how long its thread really ran. The rest it waited: for another program, or for its own helpers
		int32 Collected = 0;   // a collection ended in this tick (it found what goes)
		float FrameMs = 0.f;   // from the tick before's start to this one's
		uint32 OutBytes = 0;   // sent and received since the row before, with each packet's headers
		uint32 InBytes = 0;
		int32 Players = 0;
	};

	struct FLoadServer
	{
		FString File;
		FString Foes;
		TWeakObjectPtr<UWorld> World;
		TArray<FLoadRow> Rows;
		double Start = 0.0;
		uint64 StartRan = 0;    // the thread's own cycles and the clock's, as the tick began
		uint64 StartClock = 0;
		double Received = 0.0;
		double Before = 0.0;
		double Actors = 0.0;
		double LastStart = 0.0;
		double Sent = 0.0;      // this tick's packets have gone out (0: not yet)
		bool bPurging = false;  // objects of a collection before were still to be destroyed then
		double GcStart = 0.0;   // the collection under way began (0: none is)
		double ClearBegan = 0.0; // a collection began in this tick
		bool bClearing = false; // a part of a collection ran in this tick
		int32 Collected = 0;
		double NextWrite = 0.0;
		double NextFoes = 0.0;
		uint32 LastOut = 0;
		uint32 LastIn = 0;
		double LastLineAt = 0.0;
		uint64 LineOut = 0;
		uint64 LineIn = 0;
		float LineWorst = 0.f;
		int32 LineTicks = 0;
		bool bFoesMade = false;
		bool bHeader = false;
		// the moves of the heroes who are here, as last read, and of everybody since the start
		TMap<TWeakObjectPtr<UBSHeroMovementComponent>, FIntPoint> Moves;
		int64 MovesTaken = 0;
		int64 MovesRefused = 0;
		// the empty realm: since when, whether its memory was cleared, and which count comes next
		TMap<FString, int32> Most;
		double NextMost = 0.0;
		double EmptySince = 0.0;
		double ClearedAt = 0.0;
		int32 CollectedAll = 0;
		int32 CollectedThen = 0;
		bool bLeftDue = true;
		int32 Round = 0;
	};
	FLoadServer GLoad;

	/** So long the realm is empty before what is still here is counted: the bodies of those who left are gone by then. */
	constexpr double LeftAfter = 10.0;

	/** The cycles this thread has really run, and the processor's clock, which goes at the same rate (as piece T's watch of the
	 *  world's tick reads them, AIPlayers/BSAIPlayerSubsystem.cpp). False where nobody says. */
	bool ReadCycles(uint64& OutRan, uint64& OutClock)
	{
#if PLATFORM_WINDOWS
		::ULONG64 Ran = 0;
		if (::QueryThreadCycleTime(::GetCurrentThread(), &Ran))
		{
			OutRan = Ran;
			OutClock = __rdtsc();
			return true;
		}
#endif
		return false;
	}

	double UtcSeconds()
	{
		return FDateTime::UtcNow().GetTimeOfDay().GetTotalSeconds();
	}

	void WriteRows()
	{
		FString Text;
		Text.Reserve(GLoad.Rows.Num() * 96 + 160);
		if (!GLoad.bHeader)
		{
			Text += TEXT("utc_s,tick_ms,receive_ms,before_ms,actors_ms,after_ms,gc_ms,frame_ms,out_bytes,in_bytes,players,collected,work_ms\n");
		}
		for (const FLoadRow& Row : GLoad.Rows)
		{
			Text += FString::Printf(TEXT("%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%d,%d,%.3f\n"), Row.Utc, Row.TickMs, Row.ReceiveMs, Row.BeforeMs, Row.ActorsMs, Row.AfterMs,
				Row.GcMs, Row.FrameMs, Row.OutBytes, Row.InBytes, Row.Players, Row.Collected, Row.WorkMs);
		}
		if (!FFileHelper::SaveStringToFile(Text, *GLoad.File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), GLoad.bHeader ? FILEWRITE_Append : FILEWRITE_None))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadServer: the rows could not be written to %s"), *GLoad.File);
		}
		GLoad.bHeader = true;
		GLoad.Rows.Reset();
	}

	/** Each player's hero: the moves the server took and refused since the last look, a tick ago (his own counts begin anew
	 *  with a new body, so the sums are kept here; the moves of the very tick in which a body goes are not in them). */
	void CountMoves(UWorld* World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Player = It->Get();
			const APawn* Hero = Player ? Player->GetPawn() : nullptr;
			UBSHeroMovementComponent* Movement = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
			if (!Movement)
			{
				continue;
			}
			FIntPoint& Last = GLoad.Moves.FindOrAdd(Movement, FIntPoint::ZeroValue);
			const FIntPoint Is(Movement->GetAccepted(), Movement->GetRefused());
			// (A count that went back was begun anew by a test's word: what it has now is new.)
			GLoad.MovesTaken += Is.X >= Last.X ? Is.X - Last.X : Is.X;
			GLoad.MovesRefused += Is.Y >= Last.Y ? Is.Y - Last.Y : Is.Y;
			Last = Is;
		}
		for (auto It = GLoad.Moves.CreateIterator(); It; ++It)
		{
			if (!It->Key.IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}

	/** Once a second while players are here: the most there is of what a visit leaves nothing of. */
	void LookAtMost(UWorld* World, double Now)
	{
		if (Now < GLoad.NextMost)
		{
			return;
		}
		GLoad.NextMost = Now + 1.0;
		const auto Note = [](const FString& Name, int32 Is)
		{
			int32& Most = GLoad.Most.FindOrAdd(Name);
			Most = FMath::Max(Most, Is);
		};
		for (const TPair<FString, int32>& Each : FBSNetCensus::Read(*World))
		{
			Note(Each.Key, Each.Value);
		}
		TSet<const APawn*> Owners;
		for (TActorIterator<ABSCreature> It(World); It; ++It)
		{
			if (It->IsQuestOwned() && It->GetQuestHero())
			{
				Owners.Add(It->GetQuestHero());
			}
		}
		Note(TEXT("quest_creature_owners"), Owners.Num());
		Note(TEXT("players"), World->GetNumPlayerControllers());
	}

	/** The realm is empty and its memory was cleared: what is still here, in a line and by class in a file. */
	void WriteLeft(UWorld* World)
	{
		const int32 Round = GLoad.Round++;
		const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(World);
		int32 Controllers = 0;
		for (TActorIterator<APlayerController> It(World); It; ++It)
		{
			++Controllers;
		}
		// Heroes the crowd does not know: a player's, or a body nobody has any more.
		int32 Heroes = 0;
		int32 CrowdBodies = 0;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			if (It->Implements<UBSHeroPawn>())
			{
				const bool bCrowd = Crowd && Crowd->GetIdOfHero(*It) != INDEX_NONE;
				++(bCrowd ? CrowdBodies : Heroes);
				if (!bCrowd)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSLoadLeft: round=%d a hero of no AI player is here: %s (%s), controller %s"), Round, *IBSHeroPawn::NameOf(*It), *It->GetName(), *GetNameSafe(It->GetController()));
				}
			}
		}
		int32 States = 0;
		for (TActorIterator<APlayerState> It(World); It; ++It)
		{
			States += It->IsABot() ? 0 : 1;
		}
		int32 QuestCreatures = 0;
		int32 CreaturesHere = 0;
		int32 GoneHarm = 0;
		for (TActorIterator<ABSCreature> It(World); It; ++It)
		{
			++CreaturesHere;
			QuestCreatures += It->IsQuestOwned() ? 1 : 0;
			GoneHarm += It->CountHarmOfGone();
		}
		TMap<FName, int32> ByClass;
		int32 Objects = 0;
		for (TObjectIterator<UObject> It; It; ++It)
		{
			++ByClass.FindOrAdd(It->GetClass()->GetFName());
			++Objects;
		}
		const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World);
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		FString Counts;
		for (const TPair<FString, int32>& Each : FBSNetCensus::Read(*World))
		{
			Counts += FString::Printf(TEXT(" %s=%d"), *Each.Key, Each.Value);
		}
		GLoad.Most.KeySort(TLess<FString>());
		for (const TPair<FString, int32>& Each : GLoad.Most)
		{
			Counts += FString::Printf(TEXT(" most.%s=%d"), *Each.Key, Each.Value);
		}
		GLoad.Most.Reset();
		for (const TCHAR* Channel : { TEXT("say"), TEXT("zone"), TEXT("party"), TEXT("whisper") })
		{
			const int32* Lines = FBSNetRequests::Counts.Find(FString::Printf(TEXT("chat.%s_lines"), Channel));
			Counts += FString::Printf(TEXT(" chat.%s_lines=%d"), Channel, Lines ? *Lines : 0);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadLeft: round=%d controllers=%d states=%d heroes=%d quest_creatures=%d gone_harm=%d camps=%d creatures=%d crowd=%d crowd_bodies=%d actors=%d objects=%d private_mb=%.1f%s"),
			Round, Controllers, States, Heroes, QuestCreatures, GoneHarm, Creatures ? Creatures->GetCampCount() : 0, CreaturesHere, Crowd ? Crowd->GetOnlineCount() : 0, CrowdBodies, World->GetActorCount(), Objects,
			Memory.UsedVirtual / 1048576.0, *Counts);
		ByClass.KeySort(FNameLexicalLess());
		FString Text = TEXT("class,count\n");
		for (const TPair<FName, int32>& Each : ByClass)
		{
			Text += FString::Printf(TEXT("%s,%d\n"), *Each.Key.ToString(), Each.Value);
		}
		// (ticks.csv's is left_<n>.csv, and ticks_<port>.csv's left_<port>_<n>.csv: servers side by side keep their own.)
		const FString File = FPaths::Combine(FPaths::GetPath(GLoad.File), FString::Printf(TEXT("%s_%02d.csv"), *FPaths::GetBaseFilename(GLoad.File).Replace(TEXT("ticks"), TEXT("left")), Round));
		if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadServer: the classes could not be written to %s"), *File);
		}
	}

	/** Each tick: an empty realm is counted once, LeftAfter seconds after the last player left (or the start). */
	void LookAtEmpty(UWorld* World, int32 Players, double Now)
	{
		if (Players > 0)
		{
			GLoad.EmptySince = GLoad.ClearedAt = 0.0;
			GLoad.bLeftDue = true;
			LookAtMost(World, Now);
			return;
		}
		if (!GLoad.bLeftDue)
		{
			return;
		}
		if (GLoad.EmptySince <= 0.0)
		{
			GLoad.EmptySince = Now;
		}
		// (Asked for when none is at work: one that had marked the last hero before he went would leave him for the next.)
		else if (GLoad.ClearedAt <= 0.0 && Now - GLoad.EmptySince >= LeftAfter && GLoad.GcStart <= 0.0 && !IsIncrementalPurgePending())
		{
			GLoad.ClearedAt = Now;
			GLoad.CollectedThen = GLoad.CollectedAll;
			GEngine->ForceGarbageCollection(true);
		}
		else if (GLoad.ClearedAt > 0.0 && Now - GLoad.ClearedAt >= 2.0 && GLoad.CollectedAll > GLoad.CollectedThen && GLoad.GcStart <= 0.0 && !IsIncrementalPurgePending())
		{
			GLoad.bLeftDue = false;
			WriteLeft(World);
		}
	}

	/** Every ten seconds, after a tick: what the realm holds now. */
	void WriteLine(UWorld* World, double Now)
	{
		int32 Tiers[3] = { 0, 0, 0 };
		int32 Dead = 0;
		for (TActorIterator<ABSCreature> It(World); It; ++It)
		{
			const UBSCombatComponent* Unit = It->GetCombat();
			if (Unit && Unit->IsDead())
			{
				++Dead;
				continue;
			}
			++Tiers[FMath::Clamp(It->GetTier(), 0, 2)];
		}
		const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(World);
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		const double Span = FMath::Max(Now - GLoad.LastLineAt, 0.001);
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadServer: players=%d crowd=%d creatures=%d awake=%d slow=%d asleep=%d dead=%d actors=%d ticks=%d worst_ms=%.2f out_bps=%.0f in_bps=%.0f working_mb=%.0f working_peak_mb=%.0f private_mb=%.0f private_peak_mb=%.0f moves=%lld refused=%lld"),
			World->GetNumPlayerControllers(), Crowd ? Crowd->GetOnlineCount() : 0, Tiers[0] + Tiers[1] + Tiers[2], Tiers[0], Tiers[1], Tiers[2], Dead, World->GetActorCount(), GLoad.LineTicks, GLoad.LineWorst,
			GLoad.LineOut / Span, GLoad.LineIn / Span, Memory.UsedPhysical / 1048576.0, Memory.PeakUsedPhysical / 1048576.0, Memory.UsedVirtual / 1048576.0, Memory.PeakUsedVirtual / 1048576.0,
			GLoad.MovesTaken, GLoad.MovesRefused);
		GLoad.LastLineAt = Now;
		GLoad.LineOut = 0;
		GLoad.LineIn = 0;
		GLoad.LineWorst = 0.f;
		GLoad.LineTicks = 0;
	}

	/** The crowded case's foes (-BSLoadFoes): made once the first player is there, as a test's creature is. */
	void MakeFoes(UWorld* World)
	{
		GLoad.bFoesMade = true;
		FString Kinds;
		FString At;
		FString X;
		FString Y;
		UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World);
		if (!Creatures || !GLoad.Foes.Split(TEXT("@"), &Kinds, &At) || !At.Split(TEXT(","), &X, &Y))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadServer: -BSLoadFoes=%s is not <kind>:<count>,...@<x>,<y>"), *GLoad.Foes);
			return;
		}
		FVector Centre(FCString::Atod(*X), FCString::Atod(*Y), 0.0);
		FHitResult Ground;
		if (World->LineTraceSingleByObjectType(Ground, FVector(Centre.X, Centre.Y, 200000.0), FVector(Centre.X, Centre.Y, -200000.0), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(BSLoadFoes), false)))
		{
			Centre.Z = Ground.ImpactPoint.Z;
		}
		TArray<FString> Each;
		Kinds.ParseIntoArray(Each, TEXT(","));
		for (const FString& One : Each)
		{
			FString Kind = One;
			FString Count = TEXT("1");
			One.Split(TEXT(":"), &Kind, &Count);
			const int32 Many = FMath::Clamp(FCString::Atoi(*Count), 1, 64);
			const int32 Camp = Creatures->AddCamp(FName(*Kind), Centre, Many > 1 ? 1200.f : 100.f, Many, LoadPlace);
			if (Camp == INDEX_NONE)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSLoadServer: no creature is of the kind %s: the fight goes on without it"), *Kind);
				continue;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadServer: %d x %s for the fight at %.0f,%.0f: their camp is there"), Many, *Kind, Centre.X, Centre.Y);
		}
	}

	/** Once a second: one of those foes under half its health gets it all back. */
	void KeepFoes(UWorld* World)
	{
		const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World);
		if (!Creatures)
		{
			return;
		}
		for (TActorIterator<ABSCreature> It(World); It; ++It)
		{
			UBSCombatComponent* Unit = It->GetCombat();
			const FBSCreatureCampState* Camp = Unit && !Unit->IsDead() && Unit->GetHealthShare() < 0.5f ? Creatures->FindCampOf(*It) : nullptr;
			if (Camp && Camp->Place == LoadPlace)
			{
				Unit->SetHealthForTest(Unit->GetMaxHealth());
			}
		}
	}

	bool IsMine(const UWorld* World)
	{
		return World && World == GLoad.World.Get();
	}

	void TickStart(UWorld* World, ELevelTick, float)
	{
		if (!GLoad.World.IsValid() && FBSNet::IsDedicatedServer(World) && World->GetNetDriver())
		{
			GLoad.World = World;
			GLoad.LastStart = 0.0;
			GLoad.LastLineAt = FPlatformTime::Seconds();
			GLoad.NextWrite = GLoad.LastLineAt + 10.0;
			const UNetDriver* Driver = World->GetNetDriver();
			GLoad.LastOut = Driver->OutTotalBytes;
			GLoad.LastIn = Driver->InTotalBytes;
			// (The first in line after the network's own read: the packets are read and their calls have run.)
			World->OnPostTickDispatch().AddLambda([]() { GLoad.Received = FPlatformTime::Seconds(); });
			World->OnPostTickFlush().AddLambda([]()
			{
				GLoad.Sent = FPlatformTime::Seconds();
				GLoad.bPurging = IsIncrementalPurgePending();
			});
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadServer: every tick of this server goes to %s"), *GLoad.File);
		}
		if (IsMine(World))
		{
			GLoad.Start = FPlatformTime::Seconds();
			if (!ReadCycles(GLoad.StartRan, GLoad.StartClock))
			{
				GLoad.StartClock = 0;
			}
			GLoad.Received = GLoad.Before = GLoad.Actors = GLoad.Start;
			GLoad.Sent = 0.0;
			GLoad.bPurging = false;
			GLoad.bClearing = GLoad.GcStart > 0.0;
			GLoad.ClearBegan = 0.0;
		}
	}

	void PreActors(UWorld* World, ELevelTick, float)
	{
		if (IsMine(World))
		{
			GLoad.Before = FPlatformTime::Seconds();
		}
	}

	void PostActors(UWorld* World, ELevelTick, float)
	{
		if (IsMine(World))
		{
			GLoad.Actors = FPlatformTime::Seconds();
		}
	}

	// A server spreads a collection over several ticks (DedicatedServerEngine.ini, online piece T), and then destroys what
	// goes a little in each tick. The engine says when a collection begins and when it has found what goes, not when a
	// tick's own part does. So a tick with a part of it has all its time after its packets went out counted as that: the
	// clearing of memory took that at most. (What else is in there takes a tenth of a millisecond or so in the other ticks.)
	void GcBegins()
	{
		GLoad.GcStart = GLoad.ClearBegan = FPlatformTime::Seconds();
		GLoad.bClearing = true;
	}

	void GcEnds()
	{
		GLoad.GcStart = 0.0;
		++GLoad.Collected;
		++GLoad.CollectedAll;
	}

	void TickEnd(UWorld* World, ELevelTick, float)
	{
		if (!IsMine(World) || GLoad.Start <= 0.0)
		{
			return;
		}
		const double Now = FPlatformTime::Seconds();
		FLoadRow& Row = GLoad.Rows.AddDefaulted_GetRef();
		Row.Utc = UtcSeconds();
		Row.TickMs = static_cast<float>((Now - GLoad.Start) * 1000.0);
		uint64 Ran = 0, Clock = 0;
		Row.WorkMs = GLoad.StartClock && ReadCycles(Ran, Clock) && Clock > GLoad.StartClock
			? Row.TickMs * static_cast<float>(FMath::Min(double(Ran - GLoad.StartRan) / double(Clock - GLoad.StartClock), 1.0)) : Row.TickMs;
		Row.ReceiveMs = static_cast<float>((GLoad.Received - GLoad.Start) * 1000.0);
		Row.BeforeMs = static_cast<float>((GLoad.Before - GLoad.Received) * 1000.0);
		Row.ActorsMs = static_cast<float>((GLoad.Actors - GLoad.Before) * 1000.0);
		Row.AfterMs = static_cast<float>((Now - GLoad.Actors) * 1000.0);
		Row.GcMs = GLoad.bClearing || GLoad.bPurging ? static_cast<float>((Now - FMath::Max(GLoad.Sent, GLoad.Actors)) * 1000.0) : 0.f;
		Row.Collected = GLoad.Collected;   // (with one that ended between two ticks)
		GLoad.Collected = 0;
		if (GLoad.ClearBegan > 0.0 && GLoad.ClearBegan < GLoad.Sent)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoadServer: a collection began before this tick's packets went out: gc_ms is too small"));
		}
		Row.FrameMs = GLoad.LastStart > 0.0 ? static_cast<float>((GLoad.Start - GLoad.LastStart) * 1000.0) : 0.f;
		GLoad.LastStart = GLoad.Start;
		if (const UNetDriver* Driver = World->GetNetDriver())
		{
			// (The driver's totals are 32 bits and go round: the difference of two reads is right all the same.)
			Row.OutBytes = Driver->OutTotalBytes - GLoad.LastOut;
			Row.InBytes = Driver->InTotalBytes - GLoad.LastIn;
			GLoad.LastOut = Driver->OutTotalBytes;
			GLoad.LastIn = Driver->InTotalBytes;
		}
		// (Players by their controllers: the AI players of the crowd have player states too.)
		Row.Players = World->GetNumPlayerControllers();
		GLoad.LineOut += Row.OutBytes;
		GLoad.LineIn += Row.InBytes;
		GLoad.LineWorst = FMath::Max(GLoad.LineWorst, Row.TickMs);
		++GLoad.LineTicks;
		const int32 Players = Row.Players;

		// What follows is the read-out's own work. It is after the tick's end, so no row counts it.
		CountMoves(World);
		LookAtEmpty(World, Players, Now);
		if (!GLoad.Foes.IsEmpty())
		{
			if (!GLoad.bFoesMade && Players > 0)
			{
				MakeFoes(World);
			}
			else if (GLoad.bFoesMade && Now >= GLoad.NextFoes)
			{
				GLoad.NextFoes = Now + 1.0;
				KeepFoes(World);
			}
		}
		if (Now >= GLoad.NextWrite)
		{
			GLoad.NextWrite = Now + 10.0;
			WriteLine(World, Now);
			WriteRows();
		}
	}

	FDelayedAutoRegisterHelper GBSNetLoadServer(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		if (!IsRunningDedicatedServer() || !FParse::Value(FCommandLine::Get(), TEXT("-BSLoadTicks="), GLoad.File) || GLoad.File.IsEmpty())
		{
			return;
		}
		// (Its commas are its own: the reader stops at a comma unless told not to.)
		FParse::Value(FCommandLine::Get(), TEXT("-BSLoadFoes="), GLoad.Foes, false);
		FWorldDelegates::OnWorldTickStart.AddStatic(&TickStart);
		FWorldDelegates::OnWorldPreActorTick.AddStatic(&PreActors);
		FWorldDelegates::OnWorldPostActorTick.AddStatic(&PostActors);
		FWorldDelegates::OnWorldTickEnd.AddStatic(&TickEnd);
		FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddStatic(&GcBegins);
		FCoreUObjectDelegates::GetPostGarbageCollect().AddStatic(&GcEnds);
		FCoreDelegates::OnEnginePreExit.AddLambda([]()
		{
			if (GLoad.Rows.Num() > 0)
			{
				WriteRows();
			}
		});
	});
}
#endif
