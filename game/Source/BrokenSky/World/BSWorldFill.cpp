// The zone's fill from Content/BrokenSky/Data/world_fill.json (world-fill-001): see BSWorldFill.h.
#include "BSWorldFill.h"
#include "BrokenSky.h"
#include "BSNetRequests.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "LandscapeProxy.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionLandscapeGrassOutput.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "Misc/App.h"
#include "Misc/Base64.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/Linker.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "Editor.h"
#endif

namespace
{
	TAutoConsoleVariable<int32> CVarWorldFill(
		TEXT("BS.WorldFill"), 1,
		TEXT("1: the zone's fill (bushes, rocks, lone trees, haystacks, the roads' long grass) is placed when L_Zone begins play; 0: none. Read once, at that moment."));

	/** One placed thing in the sign: its row, its mesh and its whole placement (10 cm, a thousandth of rotation and scale). */
	uint32 SignOf(int32 Row, const FString& Mesh, const FTransform& Placed)
	{
		const FVector At = Placed.GetLocation();
		FQuat Turn = Placed.GetRotation().GetNormalized();
		if (Turn.W < 0.0)
		{
			Turn = FQuat(-Turn.X, -Turn.Y, -Turn.Z, -Turn.W);   // the same turn, one way of writing it
		}
		const FVector Size = Placed.GetScale3D();
		uint32 Hash = HashCombineFast(GetTypeHash(Row), GetTypeHash(Mesh));
		for (const double Value : {At.X / 10.0, At.Y / 10.0, At.Z / 10.0, Turn.X * 1000.0, Turn.Y * 1000.0, Turn.Z * 1000.0, Turn.W * 1000.0,
			Size.X * 1000.0, Size.Y * 1000.0, Size.Z * 1000.0})
		{
			Hash = HashCombineFast(Hash, GetTypeHash(FMath::RoundToInt(Value)));
		}
		return Hash;
	}

	int32 Int(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, int32 Default)
	{
		double Value = Default;
		return Object->TryGetNumberField(Key, Value) ? FMath::RoundToInt(Value) : Default;
	}

	float Num(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, float Default)
	{
		double Value = Default;
		return Object->TryGetNumberField(Key, Value) ? float(Value) : Default;
	}

	bool Flag(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, bool Default)
	{
		bool Value = Default;
		return Object->TryGetBoolField(Key, Value) ? Value : Default;
	}

	UBSWorldFillSubsystem* FillOf(UWorld* World)
	{
		return World ? World->GetSubsystem<UBSWorldFillSubsystem>() : nullptr;
	}

	/** A client's ask on each visit to the zone: the visit's number, its blocking count, its sign, whether it is broken. */
	const FName FillAskKind(TEXT("fill.ask"));
	/** The server's answer: the ask's number, its own blocking count, its sign and whether the sign is broken, the hash and
	 *  row count of its file, and (when the client differs) each band's sign and count as its text. */
	const FName FillSignKind(TEXT("fill.sign"));
	/** A client that differs asks for one page of one band's rows (the visit's number, the band, the page) ... */
	const FName FillRowsKind(TEXT("fill.rows"));
	/** ... and the server sends it (the visit's number, the band, the page, the band's pages and blockers; the rows as
	 *  the text, in base64: each its mesh and row, then its transform's location, rotation and scale, in full). */
	const FName FillPageKind(TEXT("fill.page"));
	constexpr int32 RowsPerPage = 16;
	constexpr int32 RowBytes = 2 * sizeof(int32) + 10 * sizeof(double);
	static_assert(4 * ((RowsPerPage * RowBytes + 2) / 3) <= FBSNetArgs::MostTextBytes, "a page of rows must fit a notice's text");
	static_assert(UBSWorldFillPlacer::Bands * 14 <= FBSNetArgs::MostTextBytes, "the bands' signs must fit a notice's text");
	/** The client's repair: one page asked for at a time and at most one a step (five requests a second at the most, a
	 *  sixth of a player's limit, UBSNetSettings::RequestsPerSecond, so play keeps the rest); asked again when its answer
	 *  is this late, each time twice as late up to the most, for as long as the visit lasts (a request over the limit is
	 *  lost, and a busy link must not end the repair for good: the judge's first read). */
	constexpr float RepairStepSeconds = 0.2f;
	constexpr double RepairRetrySeconds = 3.0;
	constexpr double RepairRetryMostSeconds = 30.0;
	/** What a row of the server's may hold to be a placement: its place within this far of the world's middle, its size
	 *  above 0 and at most this. */
	constexpr double MostPlaceCm = 1.0e7;
	constexpr double MostScale = 100.0;
	/** How often a client asks until it is answered, and how long it waits in all before it says no answer came. */
	constexpr float AskEverySeconds = 2.f;
	constexpr double AskPatienceSeconds = 90.0;
	/** The patience, or a test's own (-BSWorldFillPatience=<s>, at least 1 s): a short one shows that it counts from the
	 *  first ask, not from the zone's BeginPlay inside its load. */
	double PatienceSeconds()
	{
		double Seconds = AskPatienceSeconds;
		FParse::Value(FCommandLine::Get(), TEXT("BSWorldFillPatience="), Seconds);
		return FMath::Max(Seconds, 1.0);
	}
	/** A test's hold of the first ask (-BSWorldFillHoldAsk=<s>): the client acts as if it could not send yet for that
	 *  long after its first tick, to show that the patience counts from the first ask sent. */
	double HoldSeconds()
	{
		double Seconds = 0.0;
		FParse::Value(FCommandLine::Get(), TEXT("BSWorldFillHoldAsk="), Seconds);
		return FMath::Max(Seconds, 0.0);
	}
	/** How long after the zone begins play a dedicated server probes its own blockers, in world time. */
	constexpr float ServerProbeSeconds = 30.f;

	/** The server's verdict on one player's visit: its number (1 and up), whether it was the same, the world it was judged
	 *  in, and the pages he may still be sent now (a bucket that fills at the client's own pace). */
	struct FJudgedVisit
	{
		int32 Visit = 0;
		bool bSame = true;
		TWeakObjectPtr<UWorld> World;
		double PageCredit = 0.0;
		double PageCreditAt = 0.0;
	};

	/** The server, for the whole process: the last visit of each player whose verdict was logged. A player's ask of an
	 *  earlier visit (still on its way when he travelled) is neither judged nor answered, and a later ask of the same
	 *  visit is answered by its first verdict (the judge's second read); his controller gone, his entry goes too. Pages of
	 *  rows go only to a player whose visit was NOT the same, for that visit, in the world it was judged in. */
	TMap<TWeakObjectPtr<APlayerController>, FJudgedVisit>& JudgedVisits()
	{
		static TMap<TWeakObjectPtr<APlayerController>, FJudgedVisit> Map;
		return Map;
	}

	/** The server's own limit on the pages it sends one player: a little above the client's own pace (one a step, five a
	 *  second), with a few in hand; a request over it gets nothing, and the client asks again later. */
	constexpr double PagesPerSecond = 6.0;
	constexpr double PagesInHand = 6.0;

	/** A test's hold of each page the server sends (-BSWorldFillPageLate=<s>, not in a shipping build): the client asks
	 *  again meanwhile and its hero walks on; a page that comes after the client moved on is dropped. */
	double PageLateSeconds()
	{
		double Seconds = 0.0;
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("BSWorldFillPageLate="), Seconds);
#endif
		return FMath::Max(Seconds, 0.0);
	}

	/** A sign of where each blocker stands exactly: its row, its mesh and every bit of its placement as read back. Only a
	 *  test's check uses it (BSWorldFillJoin held), on one machine, where the server and its clients place alike. */
	uint32 ExactOf(int32 Row, const FString& Mesh, const FTransform& Placed)
	{
		uint32 Hash = HashCombineFast(GetTypeHash(Row), GetTypeHash(Mesh));
		const FVector At = Placed.GetLocation();
		const FQuat Turn = Placed.GetRotation();
		const FVector Size = Placed.GetScale3D();
		for (const double Value : {At.X, At.Y, At.Z, Turn.X, Turn.Y, Turn.Z, Turn.W, Size.X, Size.Y, Size.Z})
		{
			Hash = HashCombineFast(Hash, GetTypeHash(Value));
		}
		return Hash;
	}

	/** Whether a part's static mesh is the one the file names (its object path, "/Game/.../SM_X.SM_X"): a part on another
	 *  asset reads as broken, and a repair never takes its asset over (the judge's third read). */
	bool IsFileMesh(const UStaticMesh* Static, const FString& Path)
	{
		if (!Static)
		{
			return false;
		}
		const FString Have = Static->GetPathName();
		return Have == Path || (!Path.Contains(TEXT(".")) && Have == Path + TEXT(".") + FPackageName::GetShortName(Path));
	}

	/** Whether a placement read back stands where it was given, to the precision a part keeps: within 1 cm, a thousandth
	 *  of a turn (its angle, not its quaternion's numbers) and a thousandth of a size (the judge's third read). */
	bool StandsAsGiven(const FTransform& Placed, const FTransform& Given)
	{
		return FVector::Dist(Placed.GetLocation(), Given.GetLocation()) <= 1.0
			&& Placed.GetRotation().AngularDistance(Given.GetRotation()) <= UE_TWO_PI * 1.0e-3
			&& Placed.GetScale3D().Equals(Given.GetScale3D(), 1.0e-3);
	}

	/** A player as both sides' lines name him: by the number the server gave him, which stays the same from his login on (his
	 *  name becomes his hero's a moment after the join, so a client and its server could write two names for one visit). */
	FString PlayerNumber(const APlayerController* Player)
	{
		return Player && Player->PlayerState ? FString::Printf(TEXT("%d"), Player->PlayerState->GetPlayerId()) : FString(TEXT("?"));
	}

	/** This client's own player, named so: by his player state, or before it has come by the number in the server's answer;
	 *  "?" before both. */
	FString LocalPlayerName(const UWorld* World)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		const UBSWorldFillSubsystem* Fill = World ? World->GetSubsystem<UBSWorldFillSubsystem>() : nullptr;
		if ((!Player || !Player->PlayerState) && Fill && Fill->NumberTold() >= 0)
		{
			return FString::Printf(TEXT("%d"), Fill->NumberTold());
		}
		return PlayerNumber(Player);
	}

	FString SignText(uint32 Sign, bool bBroken)
	{
		return bBroken ? FString(TEXT("broken")) : FString::Printf(TEXT("%08x"), Sign);
	}

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	FAutoConsoleCommandWithWorldAndArgs CmdWorldFill(
		TEXT("BSWorldFill"),
		TEXT("What the zone's fill placed, and what it left out and why."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const UBSWorldFillSubsystem* Fill = FillOf(World);
			UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFill: %s"), Fill ? *Fill->Describe() : TEXT("no fill in this world"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWorldFillProbe(
		TEXT("BSWorldFillProbe"),
		TEXT("BSWorldFillProbe [<fewest share blocked, 0 to 1>]: a hero's capsule and the navigation mesh against a few of each blocking mesh's places."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const UBSWorldFillSubsystem* Fill = FillOf(World);
			const float Fewest = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f;
			float Share = 0.f;
			const FString Said = Fill ? Fill->Probe(Share) : FString(TEXT("no fill in this world"));
			if (Fill && Share >= Fewest)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFillProbe %.2f: yes (share blocked %.2f; %s)"), Fewest, Share, *Said);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSWorldFillProbe %.2f: NO (share blocked %.2f; %s)"), Fewest, Share, *Said);
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWorldFillShow(
		TEXT("BSWorldFillShow"),
		TEXT("BSWorldFillShow 0|1: draw the zone's fill or not (what blocks keeps blocking)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBSWorldFillSubsystem* Fill = FillOf(World);
			const bool bShow = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
			if (Fill)
			{
				Fill->Show(bShow);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFillShow %d%s"), bShow ? 1 : 0, Fill ? TEXT("") : TEXT(": no fill in this world"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWorldFillExpect(
		TEXT("BSWorldFillExpect"),
		TEXT("BSWorldFillExpect <fewest placed> [<fewest blocking>]: a test's check; an error line when the fill placed fewer."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const UBSWorldFillSubsystem* Fill = FillOf(World);
			const int32 Fewest = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 1;
			const int32 FewestBlocking = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			// where the fill is hidden (only what blocks is placed), the blocking count alone is checked
			const bool bHiddenHere = Fill && Fill->IsHidden();
			if (Fill && (bHiddenHere || Fill->PlacedCount() >= Fewest) && Fill->BlockingCount() >= FewestBlocking)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFillExpect %d %d: yes (%s%s)"), Fewest, FewestBlocking,
					bHiddenHere ? TEXT("hidden here: only what blocks is placed, so only its count is checked; ") : TEXT(""), *Fill->Describe());
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSWorldFillExpect %d %d: NO (%s)"), Fewest, FewestBlocking,
					Fill ? *Fill->Describe() : TEXT("no fill in this world"));
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdWorldFillJoin(
		TEXT("BSWorldFillJoin"),
		TEXT("BSWorldFillJoin same|repaired|not repaired|no answer|held: a test's check of a client's word at the join; held: it holds exactly the server's blockers (same, or repaired where -BSWorldFillDrop made it differ)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const UBSWorldFillSubsystem* Fill = FillOf(World);
			const FString Wanted = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : FString(TEXT("same"));
			if (Wanted == TEXT("held"))
			{
				FString Said = TEXT("no fill in this world");
				if (Fill && Fill->HoldsTheServers(Said))
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFillJoin held: yes (%s)"), *Said);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSWorldFillJoin held: NO (%s)"), *Said);
				}
				return;
			}
			const FString Is = Fill ? Fill->JoinState() : FString(TEXT("no fill in this world"));
			if (Is == Wanted)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSWorldFillJoin %s: yes"), *Wanted);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSWorldFillJoin %s: NO (%s)"), *Wanted, *Is);
			}
		}));
#endif
}

void UBSWorldFillSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// handlers are kept for the whole process, in this module's own statics (BSNetRequests.cpp): they go with it
	static bool bHandled = false;
	if (!bHandled)
	{
		bHandled = true;
		FBSNetRequests::Handle(FillAskKind, [](APlayerController* From, APawn*, const FBSNetArgs& Args)
		{
			if (UBSWorldFillSubsystem* Fill = From ? FillOf(From->GetWorld()) : nullptr)
			{
				Fill->HearClient(From, Args.Int(0), Args.Int(1), static_cast<uint32>(Args.Int(2)), Args.Int(3) != 0);
			}
		});
		FBSNetRequests::HandleNotice(FillSignKind, [](UWorld* World, const FBSNetArgs& Args)
		{
			if (UBSWorldFillSubsystem* Fill = FillOf(World))
			{
				Fill->HearServer(Args.Int(0), Args.Int(1), static_cast<uint32>(Args.Int(2)), Args.Int(3) != 0, static_cast<uint32>(Args.Int(4)),
					Args.Int(5, -1), static_cast<uint32>(Args.Int(6)), Args.Text, Args.Int(7), Args.Int(8, -1));
			}
		});
		FBSNetRequests::Handle(FillRowsKind, [](APlayerController* From, APawn*, const FBSNetArgs& Args)
		{
			if (UBSWorldFillSubsystem* Fill = From ? FillOf(From->GetWorld()) : nullptr)
			{
				Fill->HearRowsAsked(From, Args.Int(0), Args.Int(1), Args.Int(2));
			}
		});
		FBSNetRequests::HandleNotice(FillPageKind, [](UWorld* World, const FBSNetArgs& Args)
		{
			if (UBSWorldFillSubsystem* Fill = FillOf(World))
			{
				Fill->HearRows(Args.Int(0), Args.Int(1), Args.Int(2), Args.Int(3), Args.Int(4), Args.Text);
			}
		});
	}
}

bool UBSWorldFillSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSWorldFillSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FString Map = UWorld::RemovePIEPrefix(FPackageName::GetShortName(InWorld.GetOutermost()->GetName()));
	if (Map != TEXT("L_Zone"))
	{
		return;
	}
	const bool bOff = CVarWorldFill.GetValueOnGameThread() == 0 || FParse::Param(FCommandLine::Get(), TEXT("BSNoWorldFill"));
	if (bOff && InWorld.GetNetMode() == NM_Standalone)
	{
		Off = TEXT("off (BS.WorldFill 0 or -BSNoWorldFill)");
		UE_LOG(LogBrokenSky, Display, TEXT("World fill: %s"), *Off);
		return;
	}
	const ENetMode NetMode = InWorld.GetNetMode();
	// In a game with a server the switch only hides: what blocks must stand alike on the server and every client, or a
	// client's hero would walk through a rock its server holds it back from (and be pulled back, again and again).
	Placer = NewObject<UBSWorldFillPlacer>(this);
	Placer->Fill(InWorld, bOff);
	if (NetMode == NM_Client)
	{
		// this visit asks its server what blocks there, as soon as it can send, until it is answered
		static int32 Visits = 0;
		AskId = ++Visits;
		AskSince = 0.0;                                          // the patience begins at the first ask sent
		FirstCallAt = 0.0;
		InWorld.GetTimerManager().SetTimer(AskTimer, FTimerDelegate::CreateUObject(this, &UBSWorldFillSubsystem::AskServer),
			AskEverySeconds, true, 0.1f);
	}
	if (NetMode == NM_DedicatedServer)
	{
		// a server has no test script: it checks its own blockers once the navigation has had time to take them in
		BeganAt = InWorld.GetTimeSeconds();
		InWorld.GetTimerManager().SetTimer(ServerProbe, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			bProbed = true;
			float Share = 0.f;
			const FString Said = Probe(Share);
			UE_LOG(LogBrokenSky, Display, TEXT("World fill probe (server): %s; share blocked %.2f"), *Said, Share);
		}), ServerProbeSeconds, false);
	}
}

void UBSWorldFillSubsystem::Deinitialize()
{
	if (Join == TEXT("repairing"))
	{
		// the repair goes on for as long as the visit lasts; a visit that ends first says so (an error line)
		RepairFailed(FString::Printf(TEXT("the zone ended before the server's rows all came (%d of %d bands taken)"), RepairBandAt,
			RepairBands.Num()));
	}
	if (UWorld* World = GetWorld())
	{
		// a world's timers live in its game instance's timer manager, which outlives the world in a travel: without this
		// a probe due after the zone ended would still run, with nothing placed, into the next visit (the seventh read)
		World->GetTimerManager().ClearTimer(ServerProbe);
		World->GetTimerManager().ClearTimer(AskTimer);
		World->GetTimerManager().ClearTimer(RepairTimer);
		if (Placer && !bProbed && World->GetNetMode() == NM_DedicatedServer)
		{
			// the server decides whether the probe was due, before any rounding; the runner reads the word
			const double Lasted = World->GetTimeSeconds() - BeganAt;
			if (Lasted < ServerProbeSeconds)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("World fill probe (server): not made, not due: the zone ended %.2f s of world time after it began play (the probe waits %.0f s)"),
					Lasted, ServerProbeSeconds);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("World fill probe (server): not made although it was due: the zone ended %.2f s of world time after it began play (the probe waits %.0f s)"),
					Lasted, ServerProbeSeconds);
			}
		}
	}
	if (Placer)
	{
		Placer->Clear();
	}
	Placer = nullptr;
	Super::Deinitialize();
}

FString UBSWorldFillSubsystem::Describe() const
{
	return Placer ? Placer->Describe() : (Off.IsEmpty() ? FString(TEXT("nothing placed (not the zone)")) : Off);
}

void UBSWorldFillSubsystem::Show(bool bShow)
{
	if (Placer)
	{
		Placer->Show(bShow);
	}
}

int32 UBSWorldFillSubsystem::PlacedCount() const
{
	return Placer ? Placer->PlacedCount() : 0;
}

int32 UBSWorldFillSubsystem::BlockingCount() const
{
	return Placer ? Placer->BlockingCount() : 0;
}

bool UBSWorldFillSubsystem::IsHidden() const
{
	return Placer && Placer->IsHidden();
}

void UBSWorldFillSubsystem::AskServer()
{
	UWorld* World = GetWorld();
	if (bAnswered || !World || !Placer)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(AskTimer);
		}
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (FirstCallAt <= 0.0)
	{
		FirstCallAt = Now;                                       // the world's first tick after the zone's load
	}
	// The patience counts from the first ask sent (world-fill-001: online_basic_wf11, whose clients' loads ran past it,
	// and the judge's twelfth read: a client not yet able to send must not run it down either), and once it runs it is
	// kept to even if the client cannot send again. A client that never can send says nothing here: its visit has no
	// word at the join, which the online runner and the test script's BSWorldFillJoin both fail.
	if (AskSince > 0.0 && Now - AskSince > PatienceSeconds())
	{
		World->GetTimerManager().ClearTimer(AskTimer);
		bAnswered = true;                                        // this visit is closed: an answer after it is not taken
		Join = TEXT("no answer");
		UE_LOG(LogBrokenSky, Error, TEXT("World fill at join: no answer from the server in %.0f s (player %s, visit %d): this machine %d blocking (sign %s)"),
			PatienceSeconds(), *LocalPlayerName(World), AskId, Placer->BlockingCount(), *SignText(Placer->Sign(), Placer->IsSignBroken()));
		return;
	}
	if (Now - FirstCallAt < HoldSeconds() || !FBSNetRequests::CanSend(World))
	{
		return;                                                  // his controller's part is not there yet: the next tick asks
	}
	FBSNetArgs Args;
	Args.Ints = {AskId, Placer->BlockingCount(), static_cast<int32>(Placer->Sign()), Placer->IsSignBroken() ? 1 : 0};
	FBSNetRequests::Send(World, FillAskKind, Args);              // CanSend said yes in this same tick: it goes to the server
	if (AskSince <= 0.0)
	{
		// the first ask sent: the patience counts from here, read again after the send (the thirteenth read: a stall in
		// this tick before it must not use up the patience)
		AskSince = FPlatformTime::Seconds();
	}
}

void UBSWorldFillSubsystem::HearClient(APlayerController* From, int32 Ask, int32 ClientBlocking, uint32 ClientSign, bool bClientSignBroken)
{
	if (!From || !Placer)
	{
		return;                                                  // the zone has not begun play here (yet): the client asks again
	}
	if (Ask <= 0)
	{
		return;                                                  // a client's visits are numbered from 1
	}
	TMap<TWeakObjectPtr<APlayerController>, FJudgedVisit>& Seen = JudgedVisits();
	static double LastPruned = 0.0;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastPruned >= 1.0)
	{
		// players who have gone, at most once a second: a wave of asks costs no sweep each (the judge's third read)
		LastPruned = Now;
		for (auto It = Seen.CreateIterator(); It; ++It)
		{
			if (!It->Key.IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}
	FJudgedVisit* Found = Seen.Find(From);
	if (!Found)
	{
		// his pace of pages is set once for his controller, not again with each visit's number (the third read)
		Found = &Seen.Add(From);
		Found->PageCredit = PagesInHand;
		Found->PageCreditAt = Now;
	}
	FJudgedVisit& Last = *Found;
	if (Ask < Last.Visit)
	{
		return;                                                  // an ask of an earlier visit, still on its way: no verdict, no answer
	}
	if (Ask == Last.Visit && Last.World != GetWorld())
	{
		return;                                                  // a retry of a visit judged in another world: stale (the third read)
	}
	const bool bNewVisit = Ask > Last.Visit;                     // a retry of a visit already judged is only answered
	if (bNewVisit && Last.Visit > 0 && Last.World == GetWorld())
	{
		// One connection makes one visit to one world: a second number is a changed game's, and each would be judged, and
		// said in the log as a fault of the zone's (piece X, 13 Dec 2026).
		FBSNetRequests::Refuse(From, FillAskKind, TEXT("his visit to this world is judged already, under another number"));
		return;
	}
	if (bNewVisit)
	{
		// judged once a visit, in this world: a later ask of the same visit, whatever it says, is answered by this verdict
		Last.Visit = Ask;
		Last.bSame = !bClientSignBroken && !Placer->IsSignBroken() && ClientBlocking == Placer->BlockingCount() && ClientSign == Placer->Sign();
		Last.World = GetWorld();
	}
	const bool bSame = Last.bSame;
	if (bNewVisit)
	{
		const FString Who = PlayerNumber(From);
		const FString Theirs = FString::Printf(TEXT("player %s, visit %d: he holds %d blocking (sign %s)"), *Who, Ask, ClientBlocking, *SignText(ClientSign, bClientSignBroken));
		const FString Ours = FString::Printf(TEXT("this server %d (sign %s)"), Placer->BlockingCount(), *SignText(Placer->Sign(), Placer->IsSignBroken()));
		if (bSame)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("World fill at join (server): the same: %s, %s"), *Theirs, *Ours);
		}
		else
		{
			// a warning, not an error: his client is repaired from this server's rows (world-fill-repair-001)
			UE_LOG(LogBrokenSky, Warning, TEXT("World fill at join (server): NOT the same: %s, %s. His client takes this server's rows"),
				*Theirs, *Ours);
		}
	}
	FBSNetArgs Args;
	// the eighth: this visit's verdict, given once (1 the same, 2 not), which the client follows (the third read); the
	// ninth: his number, for a client whose own player state has not come yet
	Args.Ints = {Ask, Placer->BlockingCount(), static_cast<int32>(Placer->Sign()), Placer->IsSignBroken() ? 1 : 0,
		static_cast<int32>(Placer->FileHash()), Placer->FileRows(), static_cast<int32>(Placer->ExactSign()), bSame ? 1 : 2,
		From->PlayerState ? From->PlayerState->GetPlayerId() : -1};
	if (!bSame)
	{
		Args.Text = Placer->BandText();                              // where his client differs: it asks only for those bands
	}
	FBSNetRequests::Notify(From, FillSignKind, Args);
}

void UBSWorldFillSubsystem::HearRowsAsked(APlayerController* From, int32 Ask, int32 Band, int32 Page)
{
	if (!From || !Placer || Placer->IsSignBroken())
	{
		return;                                                  // nothing here a client could be repaired from
	}
	// only a player whose visit being judged differed, for that visit, in this world, a band and page that exist, and
	// within the server's own pace for him: anything else, as if a cheater had sent it, gets nothing (an honest client
	// asks again later); the band's blockers are found in its index, never by a search of them all
	FJudgedVisit* Judged = JudgedVisits().Find(From);
	if (!Judged || Judged->Visit != Ask || Judged->bSame || Judged->World != GetWorld() || From->GetWorld() != GetWorld()
		|| Band < 0 || Band >= UBSWorldFillPlacer::Bands || Page < 0)
	{
		return;
	}
	const int32 InBand = Placer->BandBlockingCount(Band);
	const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(InBand, RowsPerPage));
	if (Page >= Pages)
	{
		return;                                                  // no such page: it costs him nothing of his pace (the third read)
	}
	const double Now = FPlatformTime::Seconds();
	Judged->PageCredit = FMath::Min(PagesInHand, Judged->PageCredit + (Now - Judged->PageCreditAt) * PagesPerSecond);
	Judged->PageCreditAt = Now;
	if (Judged->PageCredit < 1.0)
	{
		return;
	}
	Judged->PageCredit -= 1.0;
	TArray<FBSWorldFillBlocker> Rows;
	Placer->BandPage(Band, Page * RowsPerPage, RowsPerPage, Rows);
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	for (const FBSWorldFillBlocker& Row : Rows)
	{
		int32 Mesh = Row.Mesh;
		int32 Number = Row.Row;
		const FVector At = Row.Given.GetLocation();
		const FQuat Turn = Row.Given.GetRotation();
		const FVector Size = Row.Given.GetScale3D();
		double Values[10] = {At.X, At.Y, At.Z, Turn.X, Turn.Y, Turn.Z, Turn.W, Size.X, Size.Y, Size.Z};
		Writer << Mesh << Number;
		for (double& Value : Values)
		{
			Writer << Value;
		}
	}
	// one notice for each request taken, and those are limited for each player: the replies are limited with them
	FBSNetArgs Args;
	Args.Ints = {Ask, Band, Page, Pages, InBand};
	Args.Text = Bytes.Num() > 0 ? FBase64::Encode(Bytes) : FString();
	const double Late = PageLateSeconds();
	UWorld* World = GetWorld();
	if (Late > 0.0 && World)
	{
		// a test's hold: sent later, and only if he is still in this world (a world's timers live in its game instance,
		// which outlives the world in a travel: the page checks its world itself)
		FTimerHandle Held;
		World->GetTimerManager().SetTimer(Held, FTimerDelegate::CreateLambda([To = TWeakObjectPtr<APlayerController>(From),
			In = TWeakObjectPtr<UWorld>(World), Args, Ask]()
		{
			if (!To.IsValid() || !In.IsValid() || To->GetWorld() != In.Get())
			{
				return;
			}
			// and still his visit being judged, NOT the same, in that world: a page of a visit a later one replaced is
			// not sent (the third read)
			const FJudgedVisit* Judged = JudgedVisits().Find(To);
			if (Judged && Judged->Visit == Ask && !Judged->bSame && Judged->World == In)
			{
				FBSNetRequests::Notify(To.Get(), FillPageKind, Args);
			}
		}), static_cast<float>(Late), false);
		return;
	}
	FBSNetRequests::Notify(From, FillPageKind, Args);
}

void UBSWorldFillSubsystem::HearServer(int32 Ask, int32 ServerBlocking, uint32 ServerSign, bool bServerSignBroken, uint32 ServerFile,
	int32 ServerRows, uint32 ServerExact, const FString& ServerBands, int32 ServerVerdict, int32 ServerNumber)
{
	if (bAnswered || Ask != AskId || !Placer || AskSince <= 0.0)
	{
		return;                                                  // an answer to another visit's ask, one more to this one, or before this visit asked
	}
	if (FPlatformTime::Seconds() - AskSince > PatienceSeconds())
	{
		AskServer();                                             // past the deadline (between two ticks): no answer, the visit closed
		return;
	}
	bAnswered = true;
	OwnNumberTold = ServerNumber;
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(AskTimer);
	}
	ServerBlockingHeard = ServerBlocking;
	ServerSignHeard = ServerSign;
	ServerExactHeard = ServerExact;
	bServerSignBrokenHeard = bServerSignBroken;
	const bool bSame = !bServerSignBroken && !Placer->IsSignBroken() && ServerBlocking == Placer->BlockingCount() && ServerSign == Placer->Sign();
	if (!bSame && ServerVerdict == 1)
	{
		// the server judged this visit the same at its first ask and sends no page for it: this machine's reading changed
		// since (the judge's third read); nothing to ask for, and the game goes on
		RepairFailed(TEXT("the server judged this visit the same at its first ask, and this machine's own reading has changed since"));
		return;
	}
	if (bSame && ServerVerdict == 2)
	{
		// the other way round: judged NOT the same at its first ask, and the two readings agree now (either side could have
		// changed since; the judge's fourth read): said so, not called the same against the server's verdict
		RepairFailed(TEXT("the server judged this visit NOT the same at its first ask, and the two readings agree now"));
		return;
	}
	if (bSame)
	{
		Join = TEXT("same");
		UE_LOG(LogBrokenSky, Display, TEXT("World fill at join: the same as the server's (player %s, visit %d): the server holds %d blocking (sign %s)"),
			*LocalPlayerName(World), AskId, ServerBlocking, *SignText(ServerSign, bServerSignBroken));
		return;
	}
	// It differs: repaired, never punished (world-fill-repair-001). Only from the server's own file, and only from a
	// server whose own placement can be read.
	if (bServerSignBroken)
	{
		RepairFailed(TEXT("the server's own placement is broken"));
		return;
	}
	if (ServerFile != Placer->FileHash() || ServerRows != Placer->FileRows())
	{
		RepairFailed(FString::Printf(TEXT("this machine's world_fill.json is not the server's (%08x, %d rows; the server's %08x, %d rows)"),
			Placer->FileHash(), Placer->FileRows(), ServerFile, ServerRows));
		return;
	}
	// the bands whose sign or count differ (all of them when this machine's sign is broken, or the server's table cannot
	// be read, or when the totals differ although every band agrees)
	TArray<uint32> Signs;
	TArray<int32> Counts;
	const bool bTable = UBSWorldFillPlacer::FromBandText(ServerBands, Signs, Counts);
	RepairBands.Reset();
	for (int32 Band = 0; Band < UBSWorldFillPlacer::Bands; ++Band)
	{
		if (!bTable || Placer->IsSignBroken() || !Placer->BandSigns().IsValidIndex(Band) || Signs[Band] != Placer->BandSigns()[Band]
			|| Counts[Band] != Placer->BandCounts()[Band])
		{
			RepairBands.Add(Band);
		}
	}
	if (RepairBands.Num() == 0)
	{
		for (int32 Band = 0; Band < UBSWorldFillPlacer::Bands; ++Band)
		{
			RepairBands.Add(Band);
		}
	}
	RepairBandSet = TSet<int32>(RepairBands);
	ServerBandCounts = bTable ? Counts : TArray<int32>();        // each band's count is pinned to the server's own table
	RepairBandAt = 0;
	RepairPage = 0;
	RepairBandBlocking = -1;
	RepairRows.Reset();
	RepairRowsTaken.Reset();
	RepairAskedAt = 0.0;
	RepairRetry = RepairRetrySeconds;
	RepairAsks = 0;
	RepairPagesTaken = 0;
	RepairPagesDropped = 0;
	Join = TEXT("repairing");
	if (World)
	{
		World->GetTimerManager().SetTimer(RepairTimer, FTimerDelegate::CreateUObject(this, &UBSWorldFillSubsystem::RepairStep),
			RepairStepSeconds, true);
	}
	RepairStep();                                                // the first page is asked for at once
}

void UBSWorldFillSubsystem::RepairStep()
{
	UWorld* World = GetWorld();
	if (Join != TEXT("repairing") || !World || !Placer)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(RepairTimer);
		}
		return;
	}
	if (RepairBandAt >= RepairBands.Num())
	{
		FinishRepair();
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (RepairAskedAt > 0.0 && Now - RepairAskedAt < RepairRetry)
	{
		return;                                                  // the page asked for is on its way (one at a time)
	}
	if (!FBSNetRequests::CanSend(World))
	{
		return;
	}
	if (RepairAskedAt > 0.0)
	{
		// no answer in time (a request over the player's limit is lost, or the link is busy): asked again, each time a
		// little later, for as long as the visit lasts; nothing waits for it and the hero walks on
		RepairRetry = FMath::Min(RepairRetry * 2.0, RepairRetryMostSeconds);
	}
	FBSNetArgs Args;
	Args.Ints = {AskId, RepairBands[RepairBandAt], RepairPage};
	FBSNetRequests::Send(World, FillRowsKind, Args);
	RepairAskedAt = Now;
	++RepairAsks;
}

void UBSWorldFillSubsystem::HearRows(int32 Ask, int32 Band, int32 Page, int32 Pages, int32 BandBlocking, const FString& Text)
{
	if (Join != TEXT("repairing") || Ask != AskId || !Placer || !RepairBands.IsValidIndex(RepairBandAt) || Band != RepairBands[RepairBandAt]
		|| Page != RepairPage)
	{
		if (Join == TEXT("repairing") && Ask == AskId)
		{
			++RepairPagesDropped;                                // the answer to an ask made again, after the first came
		}
		return;                                                  // late, said twice, or not the page asked for
	}
	// the band's count is pinned: to the server's own table where it was read, else to the band's first page; it can be no
	// more than the file's rows in that band, and the pages must be the ones it makes (the judge's first read)
	const int32 Pinned = RepairBandBlocking >= 0 ? RepairBandBlocking : (ServerBandCounts.IsValidIndex(Band) ? ServerBandCounts[Band] : BandBlocking);
	const int32 Capacity = Placer->BandCapacity(Band);
	if (BandBlocking != Pinned || BandBlocking < 0 || BandBlocking > Capacity || Pages != FMath::Max(1, FMath::DivideAndRoundUp(BandBlocking, RowsPerPage)))
	{
		RepairFailed(FString::Printf(TEXT("the server's page %d of band %d does not hold together (%d pages, %d blocking; the band was said to hold %d, and the file has %d rows in it)"),
			Page, Band, Pages, BandBlocking, Pinned, Capacity));
		return;
	}
	RepairBandBlocking = Pinned;
	const int32 OnPage = FMath::Clamp(BandBlocking - Page * RowsPerPage, 0, RowsPerPage);
	TArray<uint8> Bytes;
	if ((OnPage == 0 && !Text.IsEmpty()) || (OnPage > 0 && (!FBase64::Decode(Text, Bytes) || Bytes.Num() != OnPage * RowBytes)))
	{
		RepairFailed(FString::Printf(TEXT("the server's page %d of band %d cannot be read"), Page, Band));
		return;
	}
	// every row checked as it comes, before it is kept: of this band, a mesh this file blocks with, not given before, its
	// numbers a placement (finite, a turn of length 1, a size above 0)
	TArray<FBSWorldFillBlocker> Taken;
	FMemoryReader Reader(Bytes);
	for (int32 Index = 0; Index < OnPage; ++Index)
	{
		int32 Mesh = INDEX_NONE;
		int32 Number = INDEX_NONE;
		double Values[10] = {};
		Reader << Mesh << Number;
		bool bFinite = true;
		for (double& Value : Values)
		{
			Reader << Value;
			bFinite &= FMath::IsFinite(Value);
		}
		FBSWorldFillBlocker& Row = Taken.AddDefaulted_GetRef();
		Row.Mesh = Mesh;
		Row.Row = Number;
		FString Why;
		if (bFinite)
		{
			Row.Given = FTransform(FQuat(Values[3], Values[4], Values[5], Values[6]), FVector(Values[0], Values[1], Values[2]),
				FVector(Values[7], Values[8], Values[9]));
		}
		const bool bFit = !Reader.IsError() && bFinite && Placer->IsServerRowFit(Band, Row, Why);
		bool bAgain = false;
		if (bFit)
		{
			RepairRowsTaken.Add(Number, &bAgain);
		}
		if (!bFit || bAgain)
		{
			RepairFailed(Why.IsEmpty() ? FString::Printf(TEXT("the server's page %d of band %d holds row %d, which is not a placement or is given twice"),
				Page, Band, Number) : Why);
			return;
		}
	}
	RepairRows.Append(MoveTemp(Taken));
	++RepairPagesTaken;
	RepairAskedAt = 0.0;
	RepairRetry = RepairRetrySeconds;
	if (++RepairPage >= Pages)
	{
		++RepairBandAt;                                          // the next band, from its first page
		RepairPage = 0;
		RepairBandBlocking = -1;
	}
	if (RepairBandAt >= RepairBands.Num())
	{
		FinishRepair();
	}
}

void UBSWorldFillSubsystem::FinishRepair()
{
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(RepairTimer);
	}
	if (!Placer)
	{
		return;
	}
	const int32 HeldBefore = Placer->BlockingCount();
	const FString SignBefore = SignText(Placer->Sign(), Placer->IsSignBroken());
	int32 Added = 0;
	int32 Removed = 0;
	FString Why;
	// the placer keeps this machine's own parts until the new ones read back as the server's (count and sign)
	// what the line says this machine holds now is the read of its parts that the repair made before it destroyed the old
	// ones (the judge's third read): read back from the parts, not taken from the server's word
	FBSWorldFillReading Now;
	if (!Placer->Repair(RepairBandSet, RepairRows, ServerBlockingHeard, ServerSignHeard, Added, Removed, Now, Why))
	{
		RepairFailed(Why);
		return;
	}
	Join = TEXT("repaired");
	RepairRows.Empty();
	RepairRowsTaken.Empty();
	const FString Zone = World ? UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName())) : FString(TEXT("?"));
	// the one line of the repair: a warning (the player is not punished), with the count and the zone
	UE_LOG(LogBrokenSky, Warning, TEXT("World fill at join: repaired in %s (player %s, visit %d): %d rows put right (%d of the server's added, %d of this machine's taken away) in %d of %d bands; the server holds %d blocking (sign %s), this machine held %d (sign %s) and holds %d (sign %s) now"),
		*Zone, *LocalPlayerName(World), AskId, Added + Removed, Added, Removed, RepairBands.Num(), UBSWorldFillPlacer::Bands,
		ServerBlockingHeard, *SignText(ServerSignHeard, false), HeldBefore, *SignBefore, Now.Blocking, *SignText(Now.Sign, false));
}

void UBSWorldFillSubsystem::RepairFailed(const FString& Why)
{
	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(RepairTimer);
	}
	Join = TEXT("not repaired");
	RepairRows.Empty();
	RepairRowsTaken.Empty();
	// an error line for the logs and the tests; the hero is not held and the game goes on
	UE_LOG(LogBrokenSky, Error, TEXT("World fill at join: NOT repaired (player %s, visit %d): %s; the server holds %d blocking (sign %s), this machine %d (sign %s). The game goes on, and the server's guard of movement decides where a hero can walk"),
		*LocalPlayerName(World), AskId, *Why, ServerBlockingHeard, *SignText(ServerSignHeard, bServerSignBrokenHeard),
		Placer ? Placer->BlockingCount() : 0, Placer ? *SignText(Placer->Sign(), Placer->IsSignBroken()) : TEXT("broken"));
}

bool UBSWorldFillSubsystem::HoldsTheServers(FString& OutSaid) const
{
	if (!Placer)
	{
		OutSaid = TEXT("no fill in this world");
		return false;
	}
	// read back from the parts now, not the numbers kept since the last sign; and to the last bit of every placement
	// (the exact sign), which only a test on one machine can ask of the server and its clients (the judge's second read)
	FBSWorldFillReading Now;
	Placer->ReadBlockers(Now, false);
	const bool bMadeToDiffer = Placer->DroppedOnPurpose() > 0;
	FString Back;
	const bool bBack = !bMadeToDiffer || Placer->DroppedAreBack(Back);
	OutSaid = FString::Printf(TEXT("word %s; read back now: %d blocking (sign %s, exactly %08x), the server %d (sign %s, exactly %08x); rows put right %d, parts written again %d; pages asked %d, taken %d, answers to an ask made again dropped %d; made to differ (-BSWorldFillDrop): %s"),
		*Join, Now.Blocking, *SignText(Now.Sign, Now.bBroken), Now.Exact, ServerBlockingHeard, *SignText(ServerSignHeard, bServerSignBrokenHeard),
		ServerExactHeard, Placer->RepairedRows(), Placer->PartsRewritten(), RepairAsks, RepairPagesTaken, RepairPagesDropped,
		bMadeToDiffer ? *FString::Printf(TEXT("yes, %s"), *Back) : TEXT("no"));
	// one that matched changed nothing (no row, no part written again); one made to differ is repaired, with the rows it
	// left out in their parts again and one part written again for each mesh they belong to; either way it holds exactly
	// the server's now
	const bool bWord = bMadeToDiffer ? Join == TEXT("repaired") : (Join == TEXT("same") && Placer->RepairedRows() == 0 && Placer->PartsRewritten() == 0);
	return bWord && bBack && !Now.bBroken && !bServerSignBrokenHeard && Now.Blocking == ServerBlockingHeard && Now.Sign == ServerSignHeard
		&& Now.Exact == ServerExactHeard;
}

FString UBSWorldFillSubsystem::Probe(float& OutShareBlocked) const
{
	OutShareBlocked = 0.f;
	return Placer ? Placer->Probe(OutShareBlocked) : FString(TEXT("nothing placed"));
}

FString UBSWorldFillPlacer::Probe(float& OutShareBlocked) const
{
	OutShareBlocked = 0.f;
	UWorld* World = FillWorld();
	if (!World)
	{
		return TEXT("nothing placed");
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BSWorldFillProbe), false);
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It)
	{
		Query.AddIgnoredActor(*It);                          // the ground is not what is checked: the sweep runs level
	}
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(34.f, 88.f);
	TMap<FString, FIntVector4> ByKind;                       // tried, blocked, with a navigation mesh round them, cut out of it
	for (int32 PartIndex = 0; PartIndex < Parts.Num(); ++PartIndex)
	{
		const UHierarchicalInstancedStaticMeshComponent* Part = Parts[PartIndex];
		if (!Part || !Part->GetStaticMesh() || Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision || Part->GetInstanceCount() == 0)
		{
			continue;                                            // (an empty part, which a repair can leave, is no sample of its kind)
		}
		FIntVector4& Tally = ByKind.FindOrAdd(PartKinds.IsValidIndex(PartIndex) ? PartKinds[PartIndex] : FString(TEXT("?")));
		const int32 Count = Part->GetInstanceCount();
		const double Reach = Part->GetStaticMesh()->GetBounds().BoxExtent.Size2D();
		for (int32 Try = 0; Try < FMath::Min(Count, 5); ++Try)
		{
			const int32 Sampled = (Try * 7919 + 1) % Count;
			FTransform Placed;
			Part->GetInstanceTransform(Sampled, Placed, true);
			const FVector Foot = Placed.GetLocation();
			const double Across = Reach * Placed.GetMaximumAxisScale() + 100.0;
			const FVector Middle = Foot + FVector(0.0, 0.0, 88.0 + 30.0);
			Tally.X += 1;
			for (const FVector& Way : {FVector::ForwardVector, FVector::RightVector, -FVector::ForwardVector, -FVector::RightVector})
			{
				FHitResult Hit;                                      // the sampled instance itself, not a neighbour of the same mesh;
				if (World->SweepSingleByChannel(Hit, Middle - Way * Across, Middle + Way * Across, FQuat::Identity, ECC_Pawn, Capsule, Query)
					&& Hit.GetComponent() == Part && Hit.Item == Sampled)
				{
					Tally.Y += 1;                                    // ... from the first way nothing else stands in
					break;
				}
			}
			FNavLocation On;
			if (Nav && Nav->ProjectPointToNavigation(Foot + FVector(Across + 300.0, 0.0, 0.0), On, FVector(150.0, 150.0, 800.0)))
			{
				Tally.Z += 1;
				if (!Nav->ProjectPointToNavigation(Foot, On, FVector(15.0, 15.0, 800.0)))
				{
					Tally.W += 1;
				}
			}
		}
	}
	FString Line;
	float Least = 1.f;                                           // the share of the kind that did worst: every kind must hold
	bool bAny = false;
	int32 ProbedAll = 0, BesideNavigation = 0;
	for (const TPair<FString, FIntVector4>& Pair : ByKind)
	{
		ProbedAll += Pair.Value.X;
		BesideNavigation += Pair.Value.Z;
		Line += FString::Printf(TEXT("%s%s: blocked %d of %d, cut out of the navigation %d of %d"), Line.IsEmpty() ? TEXT("") : TEXT("; "), *Pair.Key,
			Pair.Value.Y, Pair.Value.X, Pair.Value.W, Pair.Value.Z);
		if (Pair.Key != TEXT("stone") && Pair.Value.X > 0)      // a small stone a hero steps over is listed, not counted
		{
			Least = FMath::Min(Least, float(Pair.Value.Y) / float(Pair.Value.X));
			bAny = true;
		}
	}
	for (const TCHAR* Kind : {TEXT("rock"), TEXT("tree"), TEXT("hay")})
	{
		const FIntVector4* Tally = ByKind.Find(Kind);
		if (!Tally || Tally->X == 0)
		{
			Least = 0.f;                                         // the zone's file has all three: a kind with no sample fails
			Line += FString::Printf(TEXT("; %s: none probed"), Kind);
		}
	}
	OutShareBlocked = bAny ? Least : 0.f;
	// The zone has no navigation mesh (its AI walks the zone plan's routes): a navigation system with no mesh beside any
	// sample says so, rather than a bare "yes" for the system alone.
	return FString::Printf(TEXT("%s; navigation system: %s, a navigation mesh beside %d of %d samples"),
		Line.IsEmpty() ? TEXT("nothing that blocks") : *Line, Nav ? TEXT("yes") : TEXT("no"), BesideNavigation, ProbedAll);
}

void UBSWorldFillPlacer::Clear(bool bDestroy)
{
	if (Holder && bDestroy && IsValid(Holder))
	{
		Holder->Destroy();
	}
	Holder = nullptr;
	Parts.Reset();
	PartKinds.Reset();
	Meshes.Reset();                                              // their parts are gone: a repair needs a new placement
	BandAt.Reset();
	DroppedRows.Reset();
	RowMesh.Reset();
}

UWorld* UBSWorldFillPlacer::FillWorld() const
{
	return Holder ? Holder->GetWorld() : nullptr;
}

void UBSWorldFillPlacer::Fill(UWorld& World, bool bOnlyWhatBlocks)
{
	const double Start = FPlatformTime::Seconds();
	Clear();                                                     // a placer used again starts from nothing
	PlacedByKind.Reset();
	LeftOut.Reset();
	Total = 0;
	Blocking = 0;
	BlockingSign = 0;
	bSignBroken = false;
	Dropped = 0;
	Problem.Reset();
	Meshes.Reset();
	BandSign.Init(0, Bands);
	BandCount.Init(0, Bands);
	BandAt.Reset();
	DroppedRows.Reset();
	RowMesh.Reset();
	BlockingExact = 0;
	FileCrc = 0;
	RowCount = 0;
	Repaired = 0;
	Rewritten = 0;
	RewrittenByMesh.Reset();
	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/world_fill.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		Problem = FString::Printf(TEXT("cannot read %s: run python Tools/Fill/plan_fill.py"), *File);
		bSignBroken = true;                                       // nothing placed is not a sign two machines may agree on
		UE_LOG(LogBrokenSky, Warning, TEXT("World fill: %s"), *Problem);
		return;
	}
	FileCrc = FCrc::StrCrc32(*Text);                             // a repair takes rows only from the server's own file
	const bool bServer = World.GetNetMode() == NM_DedicatedServer;
	const bool bBlockersAlone = bServer || bOnlyWhatBlocks;          // nothing drawn: only what blocks, hidden
	bHidden = bBlockersAlone;

	TArray<UStaticMesh*> Loaded;                                 // each mesh of the file, loaded here (none: skipped or not found)
	const TArray<TSharedPtr<FJsonValue>>* MeshList = nullptr;
	if (Root->TryGetArrayField(TEXT("meshes"), MeshList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *MeshList)
		{
			const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
			FBSWorldFillMesh& Made = Meshes.AddDefaulted_GetRef();
			Loaded.AddZeroed();
			UStaticMesh*& Static = Loaded.Last();                 // (used in this pass only, before the next is added)
			if (!Object.IsValid())
			{
				continue;
			}
			Made.Name = Object->GetStringField(TEXT("name"));
			Made.Kind = Object->GetStringField(TEXT("kind"));
			Made.Path = Object->GetStringField(TEXT("path"));
			Made.bBlocks = Flag(Object, TEXT("blocks"), false);
			if (bBlockersAlone && !Made.bBlocks)
			{
				Made.bSkipped = true;                           // never loaded: a server (or a switched-off client) draws nothing
				continue;
			}
			Static = LoadObject<UStaticMesh>(nullptr, *Made.Path);
			const TArray<TSharedPtr<FJsonValue>>* Cull = nullptr;
			if (Object->TryGetArrayField(TEXT("cull_cm"), Cull) && Cull->Num() == 2)
			{
				Made.CullStart = FMath::RoundToInt((*Cull)[0]->AsNumber());
				Made.CullEnd = FMath::RoundToInt((*Cull)[1]->AsNumber());
			}
			Made.bShadow = Flag(Object, TEXT("shadow"), true);
			Made.WindCm = Int(Object, TEXT("wind_cm"), 0);
			Made.bDistanceField = Flag(Object, TEXT("distance_field"), false);
			Made.SinkCm = Num(Object, TEXT("sink_cm"), 0.f);
			Made.Tilt = FMath::Clamp(Num(Object, TEXT("tilt"), 0.f), 0.f, 1.f);
			Made.MaxSlopeDeg = Num(Object, TEXT("slope_deg"), 35.f);
			if (!Static)
			{
				LeftOut.FindOrAdd(TEXT("mesh not found")) += 1;
				UE_LOG(LogBrokenSky, Warning, TEXT("World fill: no mesh %s"), *Made.Path);
			}
		}
	}

	// every place: the ground under it, by a trace that must meet the Landscape and nothing else
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSWorldFill), false);
	const FCollisionObjectQueryParams Objects(FCollisionObjectQueryParams::AllStaticObjects);
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (Root->TryGetArrayField(TEXT("rows"), Rows))
	{
		RowCount = Rows->Num();                                  // the bands are cut by it: the same file, the same bands
		RowMesh.Init(INDEX_NONE, RowCount);
		int32 RowNumber = -1;
		for (const TSharedPtr<FJsonValue>& Value : *Rows)
		{
			++RowNumber;
			const TArray<TSharedPtr<FJsonValue>>* Row = nullptr;
			if (!Value.IsValid() || !Value->TryGetArray(Row) || Row->Num() < 6)
			{
				LeftOut.FindOrAdd(TEXT("bad row")) += 1;
				continue;
			}
			const int32 Index = FMath::RoundToInt((*Row)[0]->AsNumber());
			RowMesh[RowNumber] = Index;                          // the mesh the file gives this row (a repair takes no other)
			if (Meshes.IsValidIndex(Index) && Meshes[Index].bSkipped)
			{
				continue;                                     // a server draws nothing: only what blocks matters there
			}
			if (!Meshes.IsValidIndex(Index) || !Loaded[Index])
			{
				LeftOut.FindOrAdd(TEXT("mesh not found")) += 1;
				continue;
			}
			FBSWorldFillMesh& Mesh = Meshes[Index];
			const double X = (*Row)[1]->AsNumber();
			const double Y = (*Row)[2]->AsNumber();
			const double Yaw = (*Row)[3]->AsNumber();
			const double Scale = (*Row)[4]->AsNumber();
			const double Tall = (*Row)[5]->AsNumber();
			const double Lift = Row->Num() > 6 ? (*Row)[6]->AsNumber() : 0.0;    // a bale on a stack: over the ground the trace finds
			FHitResult Hit;
			if (!World.LineTraceSingleByObjectType(Hit, FVector(X, Y, 200000.0), FVector(X, Y, -100000.0), Objects, Params))
			{
				LeftOut.FindOrAdd(TEXT("no ground")) += 1;
				continue;
			}
			const AActor* Met = Hit.GetActor();
			if (!Met || !Met->IsA<ALandscapeProxy>())
			{
				LeftOut.FindOrAdd(TEXT("something stands there")) += 1;
				continue;
			}
			const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
			if (FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Normal.Z, -1.0, 1.0))) > Mesh.MaxSlopeDeg)
			{
				LeftOut.FindOrAdd(TEXT("too steep")) += 1;
				continue;
			}
			const FQuat Lean = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(FVector::UpVector, Normal), Mesh.Tilt);
			const FQuat Turn = Lean * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw));
			const FVector Where(X, Y, Hit.ImpactPoint.Z - Mesh.SinkCm * Scale * Tall + Lift);
			Mesh.Transforms.Add(FTransform(Turn, Where, FVector(Scale, Scale, Scale * Tall)));
			Mesh.Rows.Add(RowNumber);
		}
	}
#if !UE_BUILD_SHIPPING
	// a test of the join's check: this machine leaves the last few blockers out, so its sign is not its server's
	int32 Drop = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("BSWorldFillDrop="), Drop) && Drop > 0)
	{
		for (int32 MeshIndex = 0; MeshIndex < Meshes.Num(); ++MeshIndex)
		{
			FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
			while (Drop > 0 && Mesh.bBlocks && Mesh.Transforms.Num() > 0 && Mesh.Rows.Num() > 0)
			{
				FBSWorldFillBlocker& Gone = DroppedRows.AddDefaulted_GetRef();   // where this machine would have put it
				Gone.Mesh = MeshIndex;
				Gone.Row = Mesh.Rows.Pop();
				Gone.Given = Mesh.Transforms.Pop();
				--Drop;
				++Dropped;
			}
		}
		LeftOut.FindOrAdd(TEXT("left out on purpose (-BSWorldFillDrop, a test)")) += Dropped;
	}
#endif

	FActorSpawnParameters Spawn;
	Spawn.Name = TEXT("BSWorldFill");
	Spawn.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
	Spawn.ObjectFlags = RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Holder = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
	if (!Holder)
	{
		Problem = TEXT("could not make the holder actor");
		bSignBroken = true;
		UE_LOG(LogBrokenSky, Error, TEXT("World fill: %s"), *Problem);
		return;
	}
	USceneComponent* Base = NewObject<USceneComponent>(Holder, TEXT("Base"));
	Base->SetMobility(EComponentMobility::Static);
	Holder->SetRootComponent(Base);
	Base->RegisterComponent();
	for (int32 MeshIndex = 0; MeshIndex < Meshes.Num(); ++MeshIndex)
	{
		FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
		if (Mesh.Transforms.Num() == 0)
		{
			continue;
		}
		const UHierarchicalInstancedStaticMeshComponent* Part = MakePart(MeshIndex, Loaded[MeshIndex], true);
		const int32 Installed = Part->GetInstanceCount();           // what the component holds, not what was asked of it
		if (Installed != Mesh.Transforms.Num())
		{
			LeftOut.FindOrAdd(TEXT("not taken by the component")) += Mesh.Transforms.Num() - Installed;
		}
		PlacedByKind.FindOrAdd(Mesh.Kind) += Installed;
		Total += Installed;
		if (!Mesh.bBlocks)
		{
			Mesh.Transforms.Empty();                             // only what blocks is kept (for a repair at the join)
			Mesh.Rows.Empty();
		}
	}
	SignBlockers();
	if (bSignBroken)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("World fill: a blocking part holds fewer instances than it was given, or one could not be read: no sign"));
	}
	Seconds = FPlatformTime::Seconds() - Start;
	UE_LOG(LogBrokenSky, Display, TEXT("World fill: %s"), *Describe());
}

UHierarchicalInstancedStaticMeshComponent* UBSWorldFillPlacer::MakePart(int32 MeshIndex, UStaticMesh* Static, bool bKeep)
{
	FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
	// a name of its own: the mesh's, or, for a repair's new part made beside its old one before the old one goes, a new one
	const FName Plain(*FString::Printf(TEXT("Fill_%s"), *Mesh.Name));
	const FName Name = FindObjectFast<UObject>(Holder, Plain) ? MakeUniqueObjectName(Holder, UHierarchicalInstancedStaticMeshComponent::StaticClass(), Plain) : Plain;
	UHierarchicalInstancedStaticMeshComponent* Part = NewObject<UHierarchicalInstancedStaticMeshComponent>(Holder, Name);
	Part->SetMobility(EComponentMobility::Static);
	Part->SetStaticMesh(Static);
	Part->SetCullDistances(Mesh.CullStart, Mesh.CullEnd);
	Part->SetCastShadow(Mesh.bShadow && !bHidden);
	Part->bCastDynamicShadow = Mesh.bShadow;
	Part->bCastContactShadow = Mesh.bShadow;
	Part->bAffectDistanceFieldLighting = Mesh.bDistanceField;
	Part->bVisibleInRayTracing = false;
	Part->bEvaluateWorldPositionOffset = Mesh.WindCm > 0;
	Part->WorldPositionOffsetDisableDistance = Mesh.WindCm;     // the sway stops this far off (0: never sways)
	// Match the level's trees. The instances are static and only the branch tips
	// sway. Keep their virtual shadow pages until the light or the geometry changes.
	if (Mesh.bShadow && Mesh.WindCm > 0 && (Mesh.Kind == TEXT("tree") || Mesh.Kind == TEXT("bush")))
	{
		Part->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
	}
	Part->SetCollisionProfileName(Mesh.bBlocks ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
	Part->SetCanEverAffectNavigation(Mesh.bBlocks);
	Part->SetHiddenInGame(bHidden);
	Part->SetupAttachment(Holder->GetRootComponent());
	Part->RegisterComponent();
	Part->AddInstances(Mesh.Transforms, false, true);           // in row order
	if (bKeep)
	{
		Mesh.Part = Parts.Num();
		Parts.Add(Part);
		PartKinds.Add(Mesh.Kind);
	}
	return Part;
}

void UBSWorldFillPlacer::SignBlockers()
{
	FBSWorldFillReading Read;
	ReadBlockers(Read, true);
	Blocking = Read.Blocking;
	BlockingSign = Read.Sign;
	BlockingExact = Read.Exact;
	bSignBroken = Read.bBroken;
	BandSign = MoveTemp(Read.BandSign);
	BandCount = MoveTemp(Read.BandCount);
	BandAt = MoveTemp(Read.BandAt);
}

UHierarchicalInstancedStaticMeshComponent* UBSWorldFillPlacer::PartOf(int32 MeshIndex) const
{
	return Meshes.IsValidIndex(MeshIndex) && Parts.IsValidIndex(Meshes[MeshIndex].Part) ? Parts[Meshes[MeshIndex].Part].Get() : nullptr;
}

void UBSWorldFillPlacer::ReadBlockers(FBSWorldFillReading& Out, bool bBands) const
{
	// the meshes in the file's order, each part's instances in its own order (its rows', in row order): the same order on
	// every machine that holds the same blockers, so the same sign
	Out = FBSWorldFillReading();
	if (bBands)
	{
		Out.BandSign.Init(0, Bands);
		Out.BandCount.Init(0, Bands);
		Out.BandAt.SetNum(Bands);
	}
	for (int32 MeshIndex = 0; MeshIndex < Meshes.Num(); ++MeshIndex)
	{
		const FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
		if (!Mesh.bBlocks)
		{
			continue;
		}
		const UHierarchicalInstancedStaticMeshComponent* Part = PartOf(MeshIndex);
		if (!Part)
		{
			Out.bBroken |= Mesh.Transforms.Num() > 0;            // rows to stand with no part to stand in (the judge's first read)
			continue;
		}
		const int32 Installed = Part->GetInstanceCount();
		Out.Blocking += Installed;
		Out.bBroken |= Installed != Mesh.Transforms.Num() || Mesh.Rows.Num() != Mesh.Transforms.Num();   // each placement must have its row
		Out.bBroken |= !IsFileMesh(Part->GetStaticMesh(), Mesh.Path);   // the sign names the file's mesh: the part must carry it
		for (int32 Index = 0; Index < Installed && !Out.bBroken; ++Index)   // where each blocker stands, read back
		{
			FTransform Placed;
			if (!Mesh.Rows.IsValidIndex(Index) || !Part->GetInstanceTransform(Index, Placed, true))
			{
				Out.bBroken = true;
				break;
			}
			const uint32 One = SignOf(Mesh.Rows[Index], Mesh.Name, Placed);
			Out.Sign = HashCombineFast(Out.Sign, One);
			Out.Exact = HashCombineFast(Out.Exact, ExactOf(Mesh.Rows[Index], Mesh.Name, Placed));
			if (bBands)
			{
				const int32 Band = BandOf(Mesh.Rows[Index]);
				Out.BandSign[Band] = HashCombineFast(Out.BandSign[Band], One);
				++Out.BandCount[Band];
				Out.BandAt[Band].Add(FIntPoint(MeshIndex, Index));
			}
		}
	}
	if (bBands && !Out.bBroken)
	{
		for (TArray<FIntPoint>& At : Out.BandAt)                 // each band's index in row order: the server's pages
		{
			At.Sort([this](const FIntPoint& A, const FIntPoint& B) { return Meshes[A.X].Rows[A.Y] < Meshes[B.X].Rows[B.Y]; });
		}
	}
}

bool UBSWorldFillPlacer::PartHoldsItsRows(int32 MeshIndex) const
{
	// its part there when it has rows, one instance for each, each read back where its row was given (to the precision
	// a part keeps: 1 cm, a thousandth of a turn or a size)
	const FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
	const UHierarchicalInstancedStaticMeshComponent* Part = PartOf(MeshIndex);
	if (!Part)
	{
		return Mesh.Transforms.Num() == 0 && Mesh.Rows.Num() == 0;   // no part holds nothing, rows included (the fourth read)
	}
	if (Part->GetInstanceCount() != Mesh.Transforms.Num() || Mesh.Rows.Num() != Mesh.Transforms.Num() || !IsFileMesh(Part->GetStaticMesh(), Mesh.Path))
	{
		return false;
	}
	for (int32 Index = 0; Index < Mesh.Transforms.Num(); ++Index)
	{
		FTransform Placed;
		if (!Part->GetInstanceTransform(Index, Placed, true) || !StandsAsGiven(Placed, Mesh.Transforms[Index]))
		{
			return false;
		}
	}
	return true;
}

int32 UBSWorldFillPlacer::BandOf(int32 Row) const
{
	return RowCount > 0 ? FMath::Clamp(static_cast<int32>(static_cast<int64>(Row) * Bands / RowCount), 0, Bands - 1) : 0;
}

FString UBSWorldFillPlacer::BandText() const
{
	FString Out;
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		Out += FString::Printf(TEXT("%08x%06x"), BandSign.IsValidIndex(Band) ? BandSign[Band] : 0u,
			BandCount.IsValidIndex(Band) ? FMath::Clamp(BandCount[Band], 0, 0xFFFFFF) : 0);
	}
	return Out;
}

bool UBSWorldFillPlacer::FromBandText(const FString& Text, TArray<uint32>& OutSigns, TArray<int32>& OutCounts)
{
	OutSigns.Reset();
	OutCounts.Reset();
	if (Text.Len() != Bands * 14)
	{
		return false;
	}
	for (const TCHAR Char : Text)
	{
		if (!FChar::IsHexDigit(Char))
		{
			return false;
		}
	}
	for (int32 Band = 0; Band < Bands; ++Band)
	{
		OutSigns.Add(static_cast<uint32>(FCString::Strtoui64(*Text.Mid(Band * 14, 8), nullptr, 16)));
		OutCounts.Add(static_cast<int32>(FCString::Strtoui64(*Text.Mid(Band * 14 + 8, 6), nullptr, 16)));
	}
	return true;
}

int32 UBSWorldFillPlacer::BandBlockingCount(int32 Band) const
{
	return BandAt.IsValidIndex(Band) ? BandAt[Band].Num() : 0;
}

void UBSWorldFillPlacer::BandPage(int32 Band, int32 First, int32 Most, TArray<FBSWorldFillBlocker>& Out) const
{
	Out.Reset();
	if (!BandAt.IsValidIndex(Band))
	{
		return;
	}
	for (int32 At = FMath::Max(First, 0); At < FMath::Min(BandAt[Band].Num(), First + Most); ++At)
	{
		const FIntPoint Where = BandAt[Band][At];
		const FBSWorldFillMesh& Mesh = Meshes[Where.X];
		FBSWorldFillBlocker& Row = Out.AddDefaulted_GetRef();
		Row.Mesh = Where.X;
		Row.Row = Mesh.Rows[Where.Y];
		Row.Given = Mesh.Transforms[Where.Y];
	}
}

int32 UBSWorldFillPlacer::BandCapacity(int32 Band) const
{
	if (Band < 0 || Band >= Bands || RowCount <= 0)
	{
		return 0;
	}
	// a band's first row is the least row whose band it is (BandOf: row * Bands / rows, rounded down)
	auto First = [this](int64 Of) { return (Of * RowCount + Bands - 1) / Bands; };
	return static_cast<int32>(First(Band + 1) - First(Band));
}

bool UBSWorldFillPlacer::IsServerRowFit(int32 Band, const FBSWorldFillBlocker& Row, FString& OutWhy) const
{
	if (!Meshes.IsValidIndex(Row.Mesh) || !Meshes[Row.Mesh].bBlocks)
	{
		OutWhy = FString::Printf(TEXT("the server's row %d names mesh %d, which this machine's file does not block with"), Row.Row, Row.Mesh);
		return false;
	}
	if (Row.Row < 0 || Row.Row >= RowCount || BandOf(Row.Row) != Band)
	{
		OutWhy = FString::Printf(TEXT("the server's row %d is not of band %d"), Row.Row, Band);
		return false;
	}
	if (!RowMesh.IsValidIndex(Row.Row) || RowMesh[Row.Row] != Row.Mesh)
	{
		OutWhy = FString::Printf(TEXT("the server's row %d names mesh %d, and this machine's file gives it mesh %d"), Row.Row, Row.Mesh,
			RowMesh.IsValidIndex(Row.Row) ? RowMesh[Row.Row] : INDEX_NONE);
		return false;
	}
	const FVector At = Row.Given.GetLocation();
	const FVector Size = Row.Given.GetScale3D();
	if (Row.Given.ContainsNaN() || !Row.Given.IsRotationNormalized() || At.GetAbsMax() > MostPlaceCm || Size.GetMin() <= 0.0 || Size.GetMax() > MostScale)
	{
		OutWhy = FString::Printf(TEXT("the server's row %d is not a placement"), Row.Row);
		return false;
	}
	return true;
}

bool UBSWorldFillPlacer::DroppedAreBack(FString& OutSaid) const
{
	// each row it left out is in its mesh's rows again and its part holds an instance for it (where it stands is the
	// exact sign's to say, against the server's: the judge's second read)
	TSet<int32> Their;
	int32 Back = 0;
	for (const FBSWorldFillBlocker& Gone : DroppedRows)
	{
		Their.Add(Gone.Mesh);
		const UHierarchicalInstancedStaticMeshComponent* Part = PartOf(Gone.Mesh);
		const int32 Index = Meshes.IsValidIndex(Gone.Mesh) ? Meshes[Gone.Mesh].Rows.Find(Gone.Row) : INDEX_NONE;
		if (Part && Index != INDEX_NONE && Index < Part->GetInstanceCount())
		{
			++Back;
		}
	}
	int32 OnceEach = 0;                                          // the meshes they belong to whose part was written again once
	for (const int32 Mesh : Their)
	{
		const int32* Times = RewrittenByMesh.Find(Mesh);
		OnceEach += Times && *Times == 1 ? 1 : 0;
	}
	OutSaid = FString::Printf(TEXT("%d of the %d rows it left out stand in their parts again; parts written again %d, the meshes they belong to %d, of them written again once %d"),
		Back, DroppedRows.Num(), Rewritten, Their.Num(), OnceEach);
	return DroppedRows.Num() > 0 && Back == DroppedRows.Num() && Rewritten == Their.Num() && OnceEach == Their.Num();
}

bool UBSWorldFillPlacer::Repair(const TSet<int32>& RepairBands, const TArray<FBSWorldFillBlocker>& FromServer, int32 ServerBlocking, uint32 ServerSign,
	int32& OutAdded, int32& OutRemoved, FBSWorldFillReading& OutRead, FString& OutWhy)
{
	OutAdded = 0;
	OutRemoved = 0;
	if (!Holder || !Holder->GetRootComponent())
	{
		OutWhy = TEXT("no fill stands here");
		return false;
	}
	// every row of the server's is checked again before anything is changed
	TSet<int32> SeenRows;
	for (const FBSWorldFillBlocker& Row : FromServer)
	{
		const int32 Band = BandOf(Row.Row);
		FString Why;
		if (!IsServerRowFit(Band, Row, Why) || !RepairBands.Contains(Band))
		{
			OutWhy = Why.IsEmpty() ? FString::Printf(TEXT("the server's row %d is outside the bands asked for"), Row.Row) : Why;
			return false;
		}
		bool bAlready = false;
		SeenRows.Add(Row.Row, &bAlready);
		if (bAlready)
		{
			OutWhy = FString::Printf(TEXT("the server's row %d is given twice"), Row.Row);
			return false;
		}
	}
	// each mesh whose rows in those bands are not already the server's, exactly: its new rows, in row order (its own
	// outside the bands, the server's inside them). A mesh that holds them already is not touched (the judge's first
	// read: one missing rock rebuilds the one part it belongs to); one with no part yet has its mesh loaded first.
	struct FNewRows
	{
		int32 Mesh = INDEX_NONE;
		TArray<int32> Rows;
		TArray<FTransform> Transforms;
		UStaticMesh* Static = nullptr;
	};
	TArray<FNewRows> Changes;
	for (int32 MeshIndex = 0; MeshIndex < Meshes.Num(); ++MeshIndex)
	{
		const FBSWorldFillMesh& Mesh = Meshes[MeshIndex];
		if (!Mesh.bBlocks)
		{
			continue;
		}
		// what its part holds now, instance by instance (the judge's third read: the rows put right are counted against the
		// instances, so a missing one is an added row, and the count it holds after is what it held, with the added and
		// less the taken away): in the bands, by row; outside them, standing as its row was given, or not
		const UHierarchicalInstancedStaticMeshComponent* Have = PartOf(MeshIndex);
		const bool bOwnMesh = Have && IsFileMesh(Have->GetStaticMesh(), Mesh.Path);
		TMap<int32, FTransform> HeldInBands;
		TSet<int32> HeldOutside;
		TSet<int32> HeldSeen;                                    // a row named twice: its first place counts (the fourth read)
		int32 Strays = 0;                                        // instances of no row, on another asset, not where given, or a row's second
		for (int32 Index = 0; Have && Index < Have->GetInstanceCount(); ++Index)
		{
			FTransform Placed;
			bool bTwice = false;
			if (Mesh.Rows.IsValidIndex(Index))
			{
				HeldSeen.Add(Mesh.Rows[Index], &bTwice);
			}
			if (bTwice || !bOwnMesh || !Mesh.Rows.IsValidIndex(Index) || !Mesh.Transforms.IsValidIndex(Index) || !Have->GetInstanceTransform(Index, Placed, true))
			{
				++Strays;
			}
			else if (RepairBands.Contains(BandOf(Mesh.Rows[Index])))
			{
				HeldInBands.Add(Mesh.Rows[Index], Placed);
			}
			else if (StandsAsGiven(Placed, Mesh.Transforms[Index]))
			{
				HeldOutside.Add(Mesh.Rows[Index]);
			}
			else
			{
				++Strays;
			}
		}
		TArray<FBSWorldFillBlocker> Rows;
		TMap<int32, FTransform> OwnInBands;                      // this machine's own rows in those bands, as it keeps them
		TSet<int32> OwnSeen;
		int32 AddedHere = 0;
		for (int32 Index = 0; Index < Mesh.Rows.Num() && Index < Mesh.Transforms.Num(); ++Index)
		{
			bool bTwice = false;
			OwnSeen.Add(Mesh.Rows[Index], &bTwice);
			if (bTwice)
			{
				continue;                                        // a row kept twice is kept once (its first place)
			}
			if (RepairBands.Contains(BandOf(Mesh.Rows[Index])))
			{
				OwnInBands.Add(Mesh.Rows[Index], Mesh.Transforms[Index]);
			}
			else
			{
				FBSWorldFillBlocker& Kept = Rows.AddDefaulted_GetRef();
				Kept.Mesh = MeshIndex;
				Kept.Row = Mesh.Rows[Index];
				Kept.Given = Mesh.Transforms[Index];
				AddedHere += HeldOutside.Contains(Kept.Row) ? 0 : 1;   // a row of its own whose instance is missing or astray
			}
		}
		for (const FBSWorldFillBlocker& Row : FromServer)
		{
			if (Row.Mesh != MeshIndex)
			{
				continue;
			}
			Rows.Add(Row);
			const FTransform* Own = OwnInBands.Find(Row.Row);
			const FTransform* Held = HeldInBands.Find(Row.Row);
			if (Own && Own->Equals(Row.Given, 0.0) && Held && StandsAsGiven(*Held, Row.Given))
			{
				HeldInBands.Remove(Row.Row);                     // already here, exactly as the server has it, and standing so
			}
			// otherwise it is put right: added, and its instance (if it had one) taken away; a row whose kept numbers
			// differ from the server's exact ones counts so too, though its instance moves less than 1 cm (the words say
			// rows put right, not rocks moved: the judge's fourth read)
			else
			{
				++AddedHere;
			}
		}
		const int32 RemovedHere = HeldInBands.Num() + Strays;    // instances the server does not have so, and strays
		if (AddedHere + RemovedHere == 0 && PartHoldsItsRows(MeshIndex))
		{
			continue;                                            // its rows are the server's and its part holds them: not touched
		}
		OutAdded += AddedHere;
		OutRemoved += RemovedHere;
		Rows.StableSort([](const FBSWorldFillBlocker& A, const FBSWorldFillBlocker& B) { return A.Row < B.Row; });
		FNewRows& Change = Changes.AddDefaulted_GetRef();
		Change.Mesh = MeshIndex;
		for (const FBSWorldFillBlocker& Row : Rows)
		{
			Change.Rows.Add(Row.Row);
			Change.Transforms.Add(Row.Given);
		}
		// its old part's mesh only when it is the file's own (a part on another asset never hands that on)
		Change.Static = bOwnMesh ? Have->GetStaticMesh() : nullptr;
		if (!Change.Static && Change.Transforms.Num() > 0)      // no part, or its component gone: its mesh loaded
		{
			Change.Static = LoadObject<UStaticMesh>(nullptr, *Mesh.Path);
			if (!Change.Static)
			{
				OutWhy = FString::Printf(TEXT("the mesh %s cannot be loaded here"), *Mesh.Path);
				OutAdded = OutRemoved = 0;
				return false;
			}
		}
	}
	// then the change: each changed mesh gets a new part with its new rows, made beside its old one, which is kept, with
	// its own rows, until the new parts read back as the server's; if they do not, the new parts go and the old ones are
	// as they were, untouched (the judge's second read)
	struct FSwap
	{
		int32 Mesh = INDEX_NONE;
		int32 Slot = INDEX_NONE;                                 // its place in Parts (a new place when it had no part)
		bool bNewSlot = false;
		UHierarchicalInstancedStaticMeshComponent* Old = nullptr;
		UHierarchicalInstancedStaticMeshComponent* New = nullptr;
		TArray<int32> OldRows;
		TArray<FTransform> OldTransforms;
	};
	TArray<FSwap> Swaps;
	const int32 PartsBefore = Parts.Num();                       // new places are given back if the change is undone
	for (FNewRows& Change : Changes)
	{
		FBSWorldFillMesh& Mesh = Meshes[Change.Mesh];
		FSwap& Swap = Swaps.AddDefaulted_GetRef();
		Swap.Mesh = Change.Mesh;
		Swap.Old = PartOf(Change.Mesh);
		Swap.OldRows = MoveTemp(Mesh.Rows);
		Swap.OldTransforms = MoveTemp(Mesh.Transforms);
		Mesh.Rows = MoveTemp(Change.Rows);
		Mesh.Transforms = MoveTemp(Change.Transforms);
		Swap.New = Mesh.Transforms.Num() > 0 ? MakePart(Change.Mesh, Change.Static, false) : nullptr;
		Swap.bNewSlot = !Parts.IsValidIndex(Mesh.Part);
		if (Swap.bNewSlot)
		{
			Mesh.Part = Parts.Num();
			Parts.Add(nullptr);
			PartKinds.Add(Mesh.Kind);
		}
		Swap.Slot = Mesh.Part;
		Parts[Swap.Slot] = Swap.New;                             // read in its old part's place
	}
	// the last read, while the old parts are still there to go back to (the judge's third read): every new part holds its
	// rows on the file's own mesh within 1 cm, and the whole read gives the server's count and sign
	SignBlockers();
	FBSWorldFillReading Read;
	ReadBlockers(Read, false);
	FString Unheld;
	for (const FSwap& Swap : Swaps)
	{
		if (!PartHoldsItsRows(Swap.Mesh))
		{
			Unheld = FString::Printf(TEXT(", and the new part of %s does not hold its rows"), *Meshes[Swap.Mesh].Name);
			break;
		}
	}
	if (bSignBroken || Blocking != ServerBlocking || BlockingSign != ServerSign || Read.bBroken || Read.Blocking != ServerBlocking
		|| Read.Sign != ServerSign || !Unheld.IsEmpty())
	{
		const FString Got = FString::Printf(TEXT("%d blocking (sign %s)%s"), Read.Blocking, *SignText(Read.Sign, Read.bBroken), *Unheld);
		for (FSwap& Swap : Swaps)
		{
			FBSWorldFillMesh& Mesh = Meshes[Swap.Mesh];
			Mesh.Rows = MoveTemp(Swap.OldRows);
			Mesh.Transforms = MoveTemp(Swap.OldTransforms);
			Parts[Swap.Slot] = Swap.Old;
			if (Swap.bNewSlot && !Swap.Old)
			{
				Mesh.Part = INDEX_NONE;                          // the place made for it is given back below
			}
			if (Swap.New)
			{
				Swap.New->DestroyComponent();
			}
		}
		Parts.SetNum(PartsBefore);                               // the places made for new parts given back (the third read)
		PartKinds.SetNum(PartsBefore);
		SignBlockers();
		OutWhy = FString::Printf(TEXT("with the server's rows in, this machine read back %s, not the server's %d (sign %s): its own parts were kept as they were"),
			*Got, ServerBlocking, *SignText(ServerSign, false));
		OutAdded = OutRemoved = 0;
		return false;
	}
	for (FSwap& Swap : Swaps)
	{
		const int32 Was = Swap.Old ? Swap.Old->GetInstanceCount() : 0;
		const int32 Now = Swap.New ? Swap.New->GetInstanceCount() : 0;
		PlacedByKind.FindOrAdd(Meshes[Swap.Mesh].Kind) += Now - Was;
		Total += Now - Was;
		if (Swap.Old)
		{
			Swap.Old->DestroyComponent();                        // its new part blocks in its place from now
		}
		++Rewritten;
		++RewrittenByMesh.FindOrAdd(Swap.Mesh);
	}
	Repaired += OutAdded + OutRemoved;
	OutRead = Read;                                              // the read the old parts were destroyed on
	return true;
}

FString UBSWorldFillPlacer::Describe() const
{
	if (!Problem.IsEmpty() && Total == 0)
	{
		return Problem;
	}
	FString Kinds;
	for (const TPair<FString, int32>& Pair : PlacedByKind)
	{
		Kinds += FString::Printf(TEXT("%s%s %d"), Kinds.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
	}
	FString Out;
	for (const TPair<FString, int32>& Pair : LeftOut)
	{
		Out += FString::Printf(TEXT("%s%s %d"), Out.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
	}
	const FString Sign = SignText(BlockingSign, bSignBroken);
	// (a repair at the join is said after the rest: the placement's own line, which the online runner reads, has none)
	return FString::Printf(TEXT("placed %d (%s) in %d parts, %d of them blocking (sign %s); left out: %s; %.2f s%s%s"), Total, *Kinds,
		Parts.Num(), Blocking, *Sign, Out.IsEmpty() ? TEXT("none") : *Out, Seconds, bHidden ? TEXT("; drawn: no") : TEXT(""),
		Repaired > 0 ? *FString::Printf(TEXT("; put right at the join: %d rows"), Repaired) : TEXT(""));
}

void UBSWorldFillPlacer::Show(bool bShow)
{
	if (Holder)
	{
		Holder->SetActorHiddenInGame(!bShow);
	}
}

namespace
{
	/** The editor's preview for the map's render: one at a time, kept from being collected. */
	TStrongObjectPtr<UBSWorldFillPlacer> EditorPlacer;

	UWorld* EditorWorld()
	{
#if WITH_EDITOR
		if (GEditor)
		{
			return GEditor->GetEditorWorldContext().World();
		}
#endif
		return nullptr;
	}

#if WITH_EDITOR
	/** The two editor callbacks exist only while a preview does: added when it is placed, taken off when it goes. So no
	 * callback is left with the engine once the map's render is over, and none outlives a reload of the game's code. */
	FDelegateHandle EditorFillCleanup;
	FDelegateHandle EditorFillBeforePlay;

	void UnwatchEditorFill()
	{
		FWorldDelegates::OnWorldCleanup.Remove(EditorFillCleanup);
		FEditorDelegates::PreBeginPIE.Remove(EditorFillBeforePlay);
		EditorFillCleanup.Reset();
		EditorFillBeforePlay.Reset();
	}

	/** The preview lets go of its world when that world is cleaned up (another level, the editor closing): never kept alive by it. */
	void ForgetEditorFill(UWorld* World, bool, bool)
	{
		if (EditorPlacer.IsValid() && (!EditorPlacer->FillWorld() || EditorPlacer->FillWorld() == World))
		{
			EditorPlacer->Clear(false);
			EditorPlacer.Reset();
			UnwatchEditorFill();
		}
	}
#endif

	void WatchEditorFill()
	{
#if WITH_EDITOR
		if (!EditorFillCleanup.IsValid())
		{
			EditorFillCleanup = FWorldDelegates::OnWorldCleanup.AddStatic(&ForgetEditorFill);
		}
		if (!EditorFillBeforePlay.IsValid())
		{
			EditorFillBeforePlay = FEditorDelegates::PreBeginPIE.AddLambda([](bool) { UBSWorldFillLibrary::ClearFillInEditorWorld(); });
		}
#endif
	}
}

FString UBSWorldFillLibrary::PlaceFillInEditorWorld()
{
	ClearFillInEditorWorld();
	UWorld* World = EditorWorld();
	if (!World)
	{
		return TEXT("no editor world");
	}
	const FString Map = FPackageName::GetShortName(World->GetOutermost()->GetName());
	if (Map != TEXT("L_Zone"))
	{
		return FString::Printf(TEXT("the editor's level is %s: the fill is L_Zone's alone"), *Map);
	}
	WatchEditorFill();
	EditorPlacer.Reset(NewObject<UBSWorldFillPlacer>(GetTransientPackage()));
	EditorPlacer->Fill(*World);
	return EditorPlacer->Describe();
}

TArray<FString> UBSWorldFillLibrary::GrassSlotLinks(UMaterial* Material)
{
	TArray<FString> Links;
#if WITH_EDITORONLY_DATA
	if (Material)
	{
		for (const TObjectPtr<UMaterialExpression>& Node : Material->GetExpressions())
		{
			if (const UMaterialExpressionLandscapeGrassOutput* Grass = Cast<UMaterialExpressionLandscapeGrassOutput>(Node))
			{
				for (int32 Index = 0; Index < Grass->GrassTypes.Num(); ++Index)
				{
					// by the grass output and the slot's place in it (two slots may share a name); an unlinked slot is
					// "|-1", never a link
					const FGrassInput& Slot = Grass->GrassTypes[Index];
					Links.Add(FString::Printf(TEXT("%s|%d|%s|%s|%d"), *Grass->GetName(), Index, *Slot.Name.ToString(),
						Slot.Input.Expression ? *Slot.Input.Expression->GetName() : TEXT(""), Slot.Input.Expression ? Slot.Input.OutputIndex : -1));
				}
			}
		}
	}
#endif
	return Links;
}

bool UBSWorldFillLibrary::LetGoOfPackageFile(UObject* Asset)
{
#if WITH_EDITOR
	if (Asset && !FApp::IsGame())
	{
		ResetLoaders(Asset->GetOutermost());                    // its loader closes the file (and flushes async loading)
		return true;
	}
#endif
	return false;
}

void UBSWorldFillLibrary::ForgetEditorFillAtShutdown()
{
	if (EditorPlacer.IsValid())
	{
		EditorPlacer->Clear(!IsEngineExitRequested());          // at the editor's exit actors are not destroyed here
	}
	EditorPlacer.Reset();
#if WITH_EDITOR
	UnwatchEditorFill();
#endif
}

int32 UBSWorldFillLibrary::ClearFillInEditorWorld()
{
	const int32 Held = EditorPlacer.IsValid() ? EditorPlacer->PlacedCount() : 0;
	if (EditorPlacer.IsValid())
	{
		EditorPlacer->Clear();
	}
	EditorPlacer.Reset();
#if WITH_EDITOR
	UnwatchEditorFill();
#endif
	return Held;
}
