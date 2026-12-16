#include "BSNetLoadEngine.h"

#include "Algo/Count.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameNetworkManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "BrokenSky.h"
#include "BSNetLoadBot.h"
#include "BSNetLoadGround.h"
#include "BSNetUnitComponent.h"

namespace
{
	/** The game mode of a world a light client stands in while it has no server: the engine's own, which loads nothing. */
	const TCHAR* IdleGameOption = TEXT("game=/Script/Engine.GameModeBase");
}

void UBSNetLoadEngine::Init(IEngineLoop* InEngineLoop)
{
	Super::Init(InEngineLoop);
#if UE_BUILD_SHIPPING
	// No load host in a shipping build (lane online's word on piece E, 8 Dec 2026): a public client started with this
	// engine would hold clients that play by themselves, a bot farm for anyone with no cheat needed. The load test runs
	// the editor's program or a development build, so this costs it nothing.
	UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: the load host does not run in a shipping build; it starts no client"));
	FPlatformMisc::RequestExit(false);
#else

	const TCHAR* Line = FCommandLine::Get();
	int32 Count = 0;
	int32 First = 1;
	float Number = 0.f;
	FString HeroesFile;
	FParse::Value(Line, TEXT("-BSLoadServer="), Server, false);
	FParse::Value(Line, TEXT("-BSLoadClients="), Count);
	FParse::Value(Line, TEXT("-BSLoadFirst="), First);
	FParse::Value(Line, TEXT("-BSLoadHeroes="), HeroesFile);
	// (Its words go with commas, and the engine's reader stops at a comma unless told not to: walk,fight,chat.)
	FParse::Value(Line, TEXT("-BSLoadPlay="), Play, false);
	FParse::Value(Line, TEXT("-BSLoadStopFile="), StopFile);
	FString StandAt;
	int32 MadeLevel = 0;
	FParse::Value(Line, TEXT("-BSLoadAt="), StandAt);
	FString StandWhen;
	FParse::Value(Line, TEXT("-BSLoadStandWhen="), StandWhen);
	FParse::Value(Line, TEXT("-BSLoadLevel="), MadeLevel);
	if (FParse::Value(Line, TEXT("-BSLoadExecEnd="), ExecAtEnd))
	{
		ExecAtEnd.ReplaceInline(TEXT("+"), TEXT(" "));
	}
	if (FParse::Value(Line, TEXT("-BSLoadExec="), ExecOnce))
	{
		ExecOnce.ReplaceInline(TEXT("+"), TEXT(" "));
	}
	if (FParse::Value(Line, TEXT("-BSLoadEvery="), Number))
	{
		EverySeconds = FMath::Clamp(Number, 0.2f, 120.f);
	}
	if (FParse::Value(Line, TEXT("-BSLoadSeconds="), Number))
	{
		EndAfterSeconds = FMath::Max(Number, 0.f);
	}
	FParse::Value(Line, TEXT("-BSLoadFps="), HostFps);
	int32 LeanSwitch = 1;
	FParse::Value(Line, TEXT("-BSLoadLean="), LeanSwitch);
	bLean = LeanSwitch != 0;
	int32 PhysicsSwitch = 0;
	FParse::Value(Line, TEXT("-BSLoadPhysics="), PhysicsSwitch);
	bStepPhysics = PhysicsSwitch != 0;
	// (0: as a player's client at 60 frames a second sends its hero's moves; ReadOut sets it by the realm's players.)
	bAutoFps = HostFps <= 0.f;
	HostFps = bAutoFps ? 60.f : FMath::Clamp(HostFps, 5.f, 120.f);
	FString GroundFile;
	if (FParse::Value(Line, TEXT("-BSLoadGround="), GroundFile) && !GroundFile.IsEmpty())
	{
		FString Error;
		Ground = UBSNetLoadGround::Make(this, GroundFile, GameInstance ? GameInstance->GetWorld() : nullptr, Error);
		if (!Ground)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: no ground: %s. The clients get a flat floor where the server puts their heroes"), *Error);
		}
	}

	// The map's roads, camps and traders for the clients' play, and what they may say in Zone chat.
	FString RoutesFile;
	if (Ground && FParse::Value(Line, TEXT("-BSLoadRoutes="), RoutesFile) && !RoutesFile.IsEmpty())
	{
		if (!FBSNetLoadRoute::LoadFile(RoutesFile, Ground->Routes))
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLoad: the routes file %s could not be read: the clients walk about where they begin"), *RoutesFile);
		}
	}
	TArray<FString> SayLines;
	FString LinesFile;
	if (FParse::Value(Line, TEXT("-BSLoadLines="), LinesFile) && !LinesFile.IsEmpty())
	{
		TArray<FString> Read;
		FFileHelper::LoadFileToStringArray(Read, *LinesFile);
		for (const FString& Text : Read)
		{
			const FString Said = Text.TrimStartAndEnd();
			if (!Said.IsEmpty() && !Said.StartsWith(TEXT("#")))
			{
				SayLines.Add(Said);
			}
		}
	}

	TArray<FString> Heroes;
	if (!HeroesFile.IsEmpty())
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *HeroesFile);
		for (const FString& Text : Lines)
		{
			const FString Hero = Text.TrimStartAndEnd();
			if (!Hero.IsEmpty() && !Hero.StartsWith(TEXT("#")))
			{
				Heroes.Add(Hero);
			}
		}
	}
	Count = FMath::Clamp(Count, 0, 64);
	TArray<FString> Servers;
	Server.ParseIntoArray(Servers, TEXT(","));
	if (Count > 0 && (Servers.Num() == 0 || Heroes.Num() == 0 || First < 1))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: the host needs -BSLoadServer=<host>:<port>, -BSLoadHeroes=<file> with a hero a line, and -BSLoadFirst=<n> of 1 or more; it starts no client"));
		Count = 0;
	}
	Clients.SetNum(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FBSNetLoadClient& Client = Clients[Index];
		Client.Number = First + Index;
		Client.HeroLine = Heroes[(Client.Number - 1) % Heroes.Num()];
		Client.Server = Servers[Index * Servers.Num() / Count];
		Client.Bot = NewObject<UBSNetLoadBot>(this);
		Client.Bot->Setup(Client.Number, Client.HeroLine, Play, Ground, SayLines);
		Client.Bot->SetStand(StandAt, MadeLevel, StandWhen);
	}
	FString Again;
	if (FParse::Value(Line, TEXT("-BSLoadAgain="), Again, false))
	{
		TArray<FString> Parts;
		Again.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() == 3)
		{
			Visits = FMath::Clamp(FCString::Atoi(*Parts[0]), 1, 1000);
			VisitSeconds = FMath::Clamp(FCString::Atod(*Parts[1]), 1.0, 3600.0);
			AwaySeconds = FMath::Clamp(FCString::Atod(*Parts[2]), 1.0, 3600.0);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: -BSLoadAgain=%s is not <visits>,<play seconds>,<away seconds>: the clients stay"), *Again);
		}
	}
	FString WordsFile;
	if (FParse::Value(Line, TEXT("-BSLoadWords="), WordsFile) && !WordsFile.IsEmpty())
	{
		ReadWords(WordsFile);
	}
	BeganAt = FPlatformTime::Seconds();
	NextStartAt = BeganAt + 3.0;
	NextReadAt = BeganAt + 10.0;
	LastReadAt = BeganAt;
	FWorldDelegates::OnWorldTickStart.AddUObject(this, &UBSNetLoadEngine::OnWorldTickStart);
	FWorldDelegates::OnWorldTickEnd.AddUObject(this, &UBSNetLoadEngine::OnWorldTickEnd);
	OnNetworkFailure().AddUObject(this, &UBSNetLoadEngine::WhenNetworkFails);
	OnTravelFailure().AddUObject(this, &UBSNetLoadEngine::WhenTravelFails);
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: this host holds %d light clients (numbers %d to %d) for the server %s, one every %.1f s, at %.0f frames a second; play: %s; %d routes, %d lines to say"),
		Count, First, First + Count - 1, *Server, EverySeconds, HostFps, Play.IsEmpty() ? TEXT("all") : *Play, Ground ? Ground->Routes.Num() : 0, SayLines.Num());
#endif
}

float UBSNetLoadEngine::GetMaxTickRate(float DeltaTime, bool bAllowFrameRateSmoothing) const
{
	// The host's frame rate is each client's: the rate its hero's moves are made and sent at. Held here, whatever the
	// game's own settings say of frame rates.
	return Clients.Num() > 0 ? HostFps : Super::GetMaxTickRate(DeltaTime, bAllowFrameRateSmoothing);
}

void UBSNetLoadEngine::PreExit()
{
	FWorldDelegates::OnWorldTickStart.RemoveAll(this);
	FWorldDelegates::OnWorldTickEnd.RemoveAll(this);
	OnNetworkFailure().RemoveAll(this);
	OnTravelFailure().RemoveAll(this);
	Super::PreExit();
}

FBSNetLoadClient* UBSNetLoadEngine::ClientOfGame(const UGameInstance* Game)
{
	return Game ? Clients.FindByPredicate([Game](const FBSNetLoadClient& Client) { return Client.Game == Game; }) : nullptr;
}

const FBSNetLoadClient* UBSNetLoadEngine::ClientOfWorld(const UWorld* World) const
{
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Clients.FindByPredicate([Game](const FBSNetLoadClient& Client) { return Client.Game == Game; }) : nullptr;
}

void UBSNetLoadEngine::StartClient(FBSNetLoadClient& Client)
{
	Client.BeganAt = FPlatformTime::Seconds();
	// As UGameEngine makes the program's own: a game instance with its world context, and a local player in it. No
	// viewport: nothing of a light client is drawn.
	UGameInstance* Game = NewObject<UGameInstance>(this, GameInstance ? GameInstance->GetClass() : UGameInstance::StaticClass());
	Client.Game = Game;
	Game->InitializeStandalone();
	// (UGameInstance::CreateLocalPlayer's own steps. It is not called: it takes a game with no viewport and no
	// dedicated server for a mistake, and says so with an ensure.)
	ULocalPlayer* Player = NewObject<ULocalPlayer>(this, LocalPlayerClass);
	Player->SetConnectionIdentifier(1000 + Client.Number);
	if (Game->AddLocalPlayer(Player, FPlatformUserId::CreateFromInternalId(0)) == INDEX_NONE)
	{
		Client.bFailed = true;
		Client.WhyFailed = TEXT("no local player");
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: client %d could not start: %s"), Client.Number, *Client.WhyFailed);
		return;
	}
	Join(Client);
}

bool UBSNetLoadEngine::Join(FBSNetLoadClient& Client)
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d (%s) joins %s"), Client.Number, *Client.HeroLine, *Client.Server);
	FString Error;
	UGameInstance* Game = Client.Game;
	if (Browse(*Game->GetWorldContext(), FURL(nullptr, *Client.Server, TRAVEL_Absolute), Error) == EBrowseReturnVal::Failure)
	{
		Client.bFailed = true;
		Client.WhyFailed = FString::Printf(TEXT("the join did not start: %s"), *Error);
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: client %d could not start: %s"), Client.Number, *Client.WhyFailed);
		return false;
	}
	// The ground a light client stands on has the names of the map's own ground and is another class (it holds only
	// the collision). The engine's checksum of a named thing's class would differ on both sides, so this client's
	// side of the connection neither writes such checksums nor compares them. (The version check of the handshake,
	// which says whether a client may join at all, is not this and stays.)
	// The pending connection's driver becomes the world's when the join goes on (LoadMap), with this cache.
	FWorldContext* Context = Game->GetWorldContext();
	if (Context && Context->PendingNetGame && Context->PendingNetGame->NetDriver && Context->PendingNetGame->NetDriver->GuidCache.IsValid())
	{
		Context->PendingNetGame->NetDriver->GuidCache->SetNetworkChecksumMode(FNetGUIDCache::ENetworkChecksumMode::None);
		return true;
	}
	// (Without it the join would fail later on a checksum, and less clearly: it is not begun.)
	Client.bFailed = true;
	Client.WhyFailed = TEXT("its pending connection has no driver or no object cache, so its checksums could not be set");
	UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: client %d could not start: %s"), Client.Number, *Client.WhyFailed);
	if (Context)
	{
		CancelPending(*Context);
	}
	return false;
}

void UBSNetLoadEngine::ReadWords(const FString& File)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: the words file %s could not be read: the clients say nothing"), *File);
		return;
	}
	for (const FString& Line : Lines)
	{
		const FString Text = Line.TrimStartAndEnd();
		FString Client;
		FString Rest;
		FString At;
		FString Word;
		if (Text.IsEmpty() || Text.StartsWith(TEXT("#")))
		{
			continue;
		}
		if (!Text.Split(TEXT(" "), &Client, &Rest) || !Rest.TrimStart().Split(TEXT(" "), &At, &Word) || !Client.IsNumeric() || !At.IsNumeric() || Word.TrimStartAndEnd().IsEmpty())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: a line of the words file is not <client number> <seconds> <word>: %s"), *Text);
			continue;
		}
		FWord& One = Words.AddDefaulted_GetRef();
		One.Client = FCString::Atoi(*Client);
		One.At = FCString::Atod(*At);
		One.Word = Word.TrimStartAndEnd();
	}
	Words.StableSort([](const FWord& A, const FWord& B) { return A.At < B.At; });
}

void UBSNetLoadEngine::TickVisits(double Now)
{
	if (bEnding || Started < Clients.Num() || (Visits == 0 && Words.Num() == 0))
	{
		return;
	}
	if (AwayAt > 0.0)
	{
		if (Now - AwayAt < AwaySeconds)
		{
			return;
		}
		if (Visit >= Visits)
		{
			// (They were away as long as each time before: the server has counted what is still there.)
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: %d visits are over, %d of them with a client missing"), Visits, VisitsShort);
			bEnding = bLeftAll = true;
			EndAt = Now;
			return;
		}
		++Visit;
		bVisitShort = false;
		AwayAt = VisitAt = 0.0;
		VisitAsked = Now;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: visit %d of %d: the clients join again"), Visit, Visits);
		for (FBSNetLoadClient& Client : Clients)
		{
			Client.bLeft = Client.bFailed = false;
			Client.WhyFailed.Reset();
			Client.BeganAt = Now;
			Client.WorldAt = Client.BodyAt = 0.0;
			Client.LastIn = Client.LastOut = 0;
			Client.WordAt = 0;
			Join(Client);
		}
		return;
	}
	if (VisitAt <= 0.0)
	{
		VisitAsked = VisitAsked > 0.0 ? VisitAsked : Now;
		int32 There = 0;
		int32 Waited = 0;
		for (const FBSNetLoadClient& Client : Clients)
		{
			const bool bThere = !Client.bFailed && Client.BodyAt > 0.0 && Client.Bot && Client.Bot->HasHero();
			There += bThere ? 1 : 0;
			Waited += bThere || Client.bFailed ? 0 : 1;
		}
		if (Waited > 0 && Now - VisitAsked < 120.0)
		{
			return;
		}
		VisitAt = Now;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: visit %d of %d begins: %d of %d clients have their heroes, %.1f s after they asked"), Visit, Visits, There, Clients.Num(), Now - VisitAsked);
		if (There < Clients.Num())
		{
			++VisitsShort;
			bVisitShort = true;
			UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: visit %d of %d is short of %d clients"), Visit, Visits, Clients.Num() - There);
		}
	}
	const double At = Now - VisitAt;
	for (FBSNetLoadClient& Client : Clients)
	{
		for (; Client.WordAt < Words.Num(); ++Client.WordAt)
		{
			const FWord& Next = Words[Client.WordAt];
			if (Next.At > At)
			{
				break;
			}
			UWorld* World = Next.Client == Client.Number && Client.BodyAt > 0.0 && !Client.bFailed && Client.Game ? Client.Game->GetWorld() : nullptr;
			if (World)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: visit %d, %.1f s: client %d says %s"), Visit, At, Client.Number, *Next.Word);
				Exec(World, *Next.Word);
			}
		}
	}
	if (Visits == 0 || At < VisitSeconds)
	{
		return;
	}
	// (One who lost his server in the middle of it has not played it.)
	const int32 Lost = static_cast<int32>(Algo::CountIf(Clients, [](const FBSNetLoadClient& Client) { return Client.bFailed; }));
	if (Lost > 0 && !bVisitShort)
	{
		++VisitsShort;
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: visit %d of %d ends with %d clients gone before their time"), Visit, Visits, Lost);
	}
	if (Visit >= Visits)
	{
		ReadOut();
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the last visit is over: every client leaves its server"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: visit %d of %d is over: the clients leave"), Visit, Visits);
	}
	AwayAt = Now;
	for (FBSNetLoadClient& Client : Clients)
	{
		// As the game's client leaves: the engine closes its connection and takes it to a map of its own, here an empty
		// world (LoadMap with nothing pending). A join still on its way is called off.
		Client.bLeft = true;
		FWorldContext* Context = Client.Game ? Client.Game->GetWorldContext() : nullptr;
		if (Context && Context->PendingNetGame)
		{
			CancelPending(*Context);
		}
		UWorld* World = Client.Game ? Client.Game->GetWorld() : nullptr;
		if (World && World->GetNetDriver())
		{
			HandleDisconnect(World, World->GetNetDriver());
		}
	}
}

bool UBSNetLoadEngine::LoadMap(FWorldContext& WorldContext, FURL URL, UPendingNetGame* Pending, FString& Error)
{
	FBSNetLoadClient* Client = ClientOfGame(WorldContext.OwningGameInstance);
	if (!Client)
	{
		return Super::LoadMap(WorldContext, URL, Pending, Error);
	}
	// A light client never loads a map of the game. Whatever map it is sent to, it gets a small world made here, in
	// a package of its own, and the engine goes on with that one as if it had loaded it: the pending connection
	// becomes that world's, the join is sent, and the server's actors arrive in it.
	//   - The world is named as the server's (its short name), so the server's names of its level resolve in it once
	//     the package's name is mapped (NetworkRemapPath).
	//   - The package's own short name is L_Load: none of the game's zone-only systems starts in it (they ask the
	//     map's name).
	//   - Made as an inactive world and not initialized: LoadMap makes it a game world and initializes it itself, and
	//     its check for worlds left over lets an inactive world be.
	Client->ServerMap = Pending ? URL.Map : FString();
	Client->LocalMap = FString::Printf(TEXT("/Temp/BSLoad_%02d_%d/L_Load"), Client->Number, ++Client->WorldsMade);
	// (A world after its first: the client joined again or lost its server. Its body and its play begin anew.)
	Client->BodyAt = 0.0;
	Client->Stilled.Reset();
	if (Client->Bot && Client->WorldsMade > 1)
	{
		Client->Bot->ForgetWorld();
	}
	const FString WorldName = Pending ? FPackageName::GetShortName(URL.Map) : FString(TEXT("L_Load"));
	UPackage* Package = CreatePackage(*Client->LocalMap);
	Package->SetFlags(RF_Transient);
	UWorld* Made = UWorld::CreateWorld(EWorldType::Inactive, false, FName(*WorldName), Package, true, ERHIFeatureLevel::Num, nullptr, true);
	// Its name counts as stable for the network, as a loaded map's does: what is put in it now is addressed by name,
	// as the things of the server's map are.
	Made->SetFlags(RF_WasLoaded);
#if WITH_EDITORONLY_DATA
	Made->bIsNameStableForNetworking = true;
#endif
	const bool bGroundFits = Pending && Ground && FPackageName::GetShortName(Ground->GetData().Map) == WorldName;
	UBSNetLoadGroundComponent* GroundPart = nullptr;
	if (bGroundFits)
	{
		// The ground, put in before the world begins play, as a map's own actors are: the engine then takes it for one
		// of the map's (a net startup actor). It has the names of what a hero stands on at the server's start, so a
		// hero's word of what he stands on names something the server has.
		const FBSNetLoadGroundData& Data = Ground->GetData();
		FActorSpawnParameters SpawnInfo;
		SpawnInfo.OverrideLevel = Made->PersistentLevel;
		SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (!Data.BaseActor.IsEmpty())
		{
			SpawnInfo.Name = FName(*Data.BaseActor);
		}
		AActor* Holder = Made->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnInfo);
		UBSNetLoadGroundComponent* Part = NewObject<UBSNetLoadGroundComponent>(Holder, Data.BaseComponent.IsEmpty() ? FName(TEXT("Ground")) : FName(*Data.BaseComponent));
		Part->Ground = Ground;
		Part->SetNetAddressable();
		Holder->SetRootComponent(Part);
		Holder->AddInstanceComponent(Part);
		GroundPart = Part;
	}
	else if (Pending && Ground)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLoad: client %d: the ground is of %s and the server's map is %s: it gets a flat floor"), Client->Number, *Ground->GetData().Map, *URL.Map);
	}
	Client->bHasGround = bGroundFits;
	URL.Map = Client->LocalMap;
	if (!Pending)
	{
		// (It lost its server, or was never let in: it stands in an empty world, and the engine's default map, which
		// is the game's, is not loaded for it.)
		URL.AddOption(IdleGameOption);
	}
	const bool bLoaded = Super::LoadMap(WorldContext, URL, Pending, Error);
	if (!bLoaded)
	{
		Made->RemoveFromRoot();
		UE_LOG(LogBrokenSky, Error, TEXT("BSLoad: client %d: its stand-in world was not taken: %s"), Client->Number, *Error);
		return false;
	}
	if (GroundPart && !GroundPart->IsRegistered())
	{
		// (Its actor was spawned with no component and so counted as registered: the part is registered here, now
		// that the world has its physics scene.)
		GroundPart->RegisterComponent();
	}
	// A light client's world steps no physics: nothing in it is simulated (no cloth, no fallen bodies, nothing that
	// rolls), and a hero's movement asks the scene where things are, which needs no step. The scene itself stays, with
	// everything's bodies in it. With eight clients the step and the wait for it took a sixth of the host's frame.
	Made->bShouldSimulatePhysics = bStepPhysics;
	if (Pending)
	{
		Client->WorldAt = FPlatformTime::Seconds();
		const int32 Number = Client->Number;
		Made->OnPostTickDispatch().AddWeakLambda(this, [this, Number, World = TWeakObjectPtr<UWorld>(Made)]()
		{
			FBSNetLoadClient* Mine = Clients.FindByPredicate([Number](const FBSNetLoadClient& Each) { return Each.Number == Number; });
			if (Mine && Mine->Bot && World.IsValid())
			{
				Mine->Bot->AfterPackets(World.Get());
			}
		});
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d stands in %s for the server's %s, %.1f s after it began"), Client->Number, *Client->LocalMap, *Client->ServerMap, Client->WorldAt - Client->BeganAt);
	}
	return true;
}

bool UBSNetLoadEngine::Remap(const FBSNetLoadClient& Client, FString& Str, bool bReading)
{
	if (Client.ServerMap.IsEmpty() || Client.LocalMap.IsEmpty())
	{
		return false;
	}
	const FString& From = bReading ? Client.ServerMap : Client.LocalMap;
	const FString& To = bReading ? Client.LocalMap : Client.ServerMap;
	if (!Str.StartsWith(From, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (Str.Len() == From.Len())
	{
		Str = To;
		return true;
	}
	// (The package's name alone, or the path of something in it: never another package whose name begins the same.)
	const TCHAR Next = Str[From.Len()];
	if (Next == TEXT('.') || Next == TEXT(':'))
	{
		Str = To + Str.Mid(From.Len());
		return true;
	}
	return false;
}

bool UBSNetLoadEngine::NetworkRemapPath(UNetConnection* Connection, FString& Str, bool bReading)
{
	// (A path of the client's own map is mapped here; any other goes to the engine, as it would without this class.)
	const FBSNetLoadClient* Client = ClientOfWorld(Connection ? Connection->GetWorld() : nullptr);
	if (Client && Remap(*Client, Str, bReading))
	{
		return true;
	}
	return Super::NetworkRemapPath(Connection, Str, bReading);
}

bool UBSNetLoadEngine::NetworkRemapPath(UPendingNetGame* PendingNetGame, FString& Str, bool bReading)
{
	for (const FBSNetLoadClient& Client : Clients)
	{
		const FWorldContext* Context = Client.Game ? Client.Game->GetWorldContext() : nullptr;
		if (PendingNetGame && Context && Context->PendingNetGame == PendingNetGame && Remap(Client, Str, bReading))
		{
			return true;
		}
	}
	// (UGameEngine has no word of its own for a pending game: the engine's is the one a miss goes to.)
	return UEngine::NetworkRemapPath(PendingNetGame, Str, bReading);
}

void UBSNetLoadEngine::OnWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (FBSNetLoadClient* Client = ClientOfGame(World ? World->GetGameInstance() : nullptr))
	{
		Client->TickSeconds += FPlatformTime::Seconds() - Client->TickBeganAt;
		++Client->Ticks;
	}
}

void UBSNetLoadEngine::OnWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
	if (FBSNetLoadClient* Timed = ClientOfGame(World ? World->GetGameInstance() : nullptr))
	{
		Timed->TickBeganAt = FPlatformTime::Seconds();
	}
	if (const FBSNetLoadClient* Client = ClientOfWorld(World))
	{
		if (Client->Bot && World->GetNetMode() == NM_Client)
		{
			Client->Bot->Steer(World, DeltaSeconds);
		}
	}
}

void UBSNetLoadEngine::WhenNetworkFails(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	for (FBSNetLoadClient& Client : Clients)
	{
		const FWorldContext* Context = Client.Game ? Client.Game->GetWorldContext() : nullptr;
		const bool bItsWorld = World && Client.Game && World->GetGameInstance() == Client.Game;
		const bool bItsPending = Context && Context->PendingNetGame && NetDriver && Context->PendingNetGame->NetDriver == NetDriver;
		if ((bItsWorld || bItsPending) && !Client.bLeft && !Client.bFailed)
		{
			Client.bFailed = true;
			Client.WhyFailed = FString::Printf(TEXT("%s: %s"), ENetworkFailure::ToString(FailureType), *ErrorString);
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLoad: client %d lost its server: %s"), Client.Number, *Client.WhyFailed);
		}
	}
}

void UBSNetLoadEngine::WhenTravelFails(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (const FBSNetLoadClient* Found = ClientOfWorld(World))
	{
		FBSNetLoadClient* Client = ClientOfGame(Found->Game);
		if (Client && !Client->bLeft && !Client->bFailed)
		{
			Client->bFailed = true;
			Client->WhyFailed = FString::Printf(TEXT("%s: %s"), ETravelFailure::ToString(FailureType), *ErrorString);
			UE_LOG(LogBrokenSky, Warning, TEXT("BSLoad: client %d could not travel: %s"), Client->Number, *Client->WhyFailed);
		}
	}
}

void UBSNetLoadEngine::LeanWorld(FBSNetLoadClient& Client, UWorld* World)
{
	// What a light client shows does not matter, and what it works out for show costs the host's one game thread:
	// with N clients that see each other there are N x N heroes in the host. So in a light client's world
	//   - every pawn that is not its own hero (other players' heroes, creatures, people) stands still between the
	//     server's words: its own tick and its parts' ticks are off, but for the part that takes the server's word of
	//     the unit (UBSNetUnitComponent). Its place and state still come from the server as they come, which is all
	//     the play reads;
	//   - its own hero keeps everything but the pose: his meshes tick montages only.
	// A pawn is left alone for its first three seconds (it may yet turn out to be this client's own), and one that
	// becomes this client's own gets back what was turned off.
	const APlayerController* Controller = World->GetFirstPlayerController();
	const APawn* Mine = Controller ? Controller->GetPawn() : nullptr;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		APawn* Pawn = *It;
		const bool bMine = Pawn == Mine || Pawn->GetLocalRole() == ROLE_AutonomousProxy;
		if (bMine)
		{
			if (Client.Stilled.Remove(Pawn) > 0)
			{
				Pawn->SetActorTickEnabled(true);
			}
			for (UActorComponent* Part : Pawn->GetComponents())
			{
				if (Part && Client.Stilled.Remove(Part) > 0)
				{
					Part->SetComponentTickEnabled(true);
				}
				if (USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Part))
				{
					Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
				}
			}
			continue;
		}
		if (Pawn->GetGameTimeSinceCreation() < 3.f)
		{
			continue;
		}
		if (Pawn->IsActorTickEnabled())
		{
			Pawn->SetActorTickEnabled(false);
			Client.Stilled.Add(Pawn);
		}
		for (UActorComponent* Part : Pawn->GetComponents())
		{
			// (Not the part that takes the server's word of the unit: its tick is where this client's copy of the
			// unit is made and gets its health, its target and its death, which the play reads.)
			if (Part && Part->IsComponentTickEnabled() && !Part->IsA<UBSNetUnitComponent>())
			{
				Part->SetComponentTickEnabled(false);
				Client.Stilled.Add(Part);
			}
		}
	}
	// (What was stilled and is gone is forgotten.)
	for (auto It = Client.Stilled.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UBSNetLoadEngine::TickClient(FBSNetLoadClient& Client)
{
	UWorld* World = Client.Game ? Client.Game->GetWorld() : nullptr;
	if (!World || World->GetNetMode() != NM_Client || !Client.Bot)
	{
		return;
	}
	const double RealNow = FPlatformTime::Seconds();
	if (bLean && RealNow >= Client.NextLeanAt)
	{
		Client.NextLeanAt = RealNow + 1.0;
		LeanWorld(Client, World);
	}
	ACharacter* Hero = Client.Bot->Body(World);
	if (Hero && bLean && Client.Stilled.Contains(Hero))
	{
		// (Its own hero was stilled before it was known to be its own: everything of his back at once.)
		LeanWorld(Client, World);
	}
	if (Hero && Client.BodyAt == 0.0)
	{
		Client.BodyAt = FPlatformTime::Seconds();
		const FVector At = Hero->GetActorLocation();
		if (Client.bHasGround && Client.Number == Clients[0].Number)
		{
			// The first client's world says once what a line down from its hero finds: the ground, facing up.
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 50.0), At - FVector(0.0, 0.0, 1000.0), ECC_Pawn, FCollisionQueryParams(NAME_None, false, Hero));
			FHitResult Under;
			const bool bUnder = World->LineTraceSingleByChannel(Under, At - FVector(0.0, 0.0, 1000.0), At + FVector(0.0, 0.0, 50.0), ECC_Pawn, FCollisionQueryParams(NAME_None, false, Hero));
			const UBSNetLoadGroundComponent* Part = nullptr;
			for (TActorIterator<AActor> It(World); It && !Part; ++It)
			{
				Part = It->FindComponentByClass<UBSNetLoadGroundComponent>();
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the ground under the first hero: from above %s at height %.1f facing up %.2f on %s; from below %s at height %.1f; its part: %s, registered %d, physics state %d, collision %d, meshes %d"),
				bHit ? TEXT("found") : TEXT("NOT FOUND"), bHit ? Hit.ImpactPoint.Z : 0.0, bHit ? Hit.ImpactNormal.Z : 0.0, bHit ? *GetNameSafe(Hit.GetComponent()) : TEXT("nothing"),
				bUnder ? TEXT("found") : TEXT("not found"), bUnder ? Under.ImpactPoint.Z : 0.0, *GetPathNameSafe(Part), Part ? Part->IsRegistered() : -1, Part ? Part->IsPhysicsStateCreated() : -1,
				Part ? static_cast<int32>(Part->GetCollisionEnabled()) : -1, Ground->GetBodySetup() ? Ground->GetBodySetup()->TriMeshGeometries.Num() : -1);
		}
		if (!Client.bHasGround)
		{
			// No ground file of this map: a flat floor under the hero where the server put him (a test level's floor).
			const float HalfHeight = Hero->GetCapsuleComponent() ? Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
			AActor* Floor = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Floor);
			Box->SetBoxExtent(FVector(200000.f, 200000.f, 50.f));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Floor->SetRootComponent(Box);
			Box->SetWorldLocation(FVector(At.X, At.Y, At.Z - HalfHeight - 50.f - 2.f));
			Box->RegisterComponent();
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: client %d has its hero's body at %.0f,%.0f,%.0f, %.1f s after it began"), Client.Number, At.X, At.Y, At.Z, Client.BodyAt - Client.BeganAt);
	}
}

void UBSNetLoadEngine::LeaveAll()
{
	for (FBSNetLoadClient& Client : Clients)
	{
		// A join still on its way is called off; a connection that is open is closed, also one whose client counts as
		// failed (it may still be open on the server's side). Then the program ends: its game instances end with it.
		FWorldContext* Context = Client.Game ? Client.Game->GetWorldContext() : nullptr;
		if (Context && Context->PendingNetGame)
		{
			CancelPending(*Context);
			Client.bLeft = !Client.bFailed;
		}
		UWorld* World = Client.Game ? Client.Game->GetWorld() : nullptr;
		UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
		if (Driver && Driver->ServerConnection && Driver->ServerConnection->GetConnectionState() != USOCK_Closed)
		{
			Client.bLeft = !Client.bFailed;
			Driver->ServerConnection->Close();
		}
	}
}

void UBSNetLoadEngine::ReadOut()
{
	const double Now = FPlatformTime::Seconds();
	const double Span = FMath::Max(Now - LastReadAt, 0.001);
	int32 Joined = 0;
	double TickMsAll = 0.0;
	for (FBSNetLoadClient& Client : Clients)
	{
		UWorld* World = Client.Game ? Client.Game->GetWorld() : nullptr;
		UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
		const UNetConnection* Connection = Driver ? Driver->ServerConnection.Get() : nullptr;
		const TCHAR* State = Client.bFailed ? TEXT("failed") : Client.bLeft ? TEXT("left") : !Client.Game ? TEXT("waits") : Client.BodyAt > 0.0 ? TEXT("plays") : Client.WorldAt > 0.0 ? TEXT("joined") : TEXT("joins");
		FString Name;
		Client.HeroLine.Split(TEXT(","), &Name, nullptr);
		if (!Connection)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoadRead: client=%d hero=%s state=%s"), Client.Number, *Name, State);
			continue;
		}
		Joined += Client.BodyAt > 0.0 && !Client.bFailed && !Client.bLeft ? 1 : 0;
		const int64 In = Connection->InTotalBytes;
		const int64 Out = Connection->OutTotalBytes;
		// world_ms: what one frame of this client's world took of the host's game thread, on average since the last read-out.
		const double WorldMs = Client.Ticks > 0 ? Client.TickSeconds * 1000.0 / Client.Ticks : 0.0;
		TickMsAll += WorldMs;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoadRead: client=%d hero=%s state=%s in_bytes=%lld out_bytes=%lld in_bps=%.0f out_bps=%.0f in_packets=%d out_packets=%d lost_in=%d lost_out=%d ping_ms=%.0f world_ms=%.2f actors=%d %s"),
			Client.Number, *Name, State, In, Out, (In - Client.LastIn) / Span, (Out - Client.LastOut) / Span, Connection->InTotalPackets, Connection->OutTotalPackets,
			Connection->InTotalPacketsLost, Connection->OutTotalPacketsLost, Connection->AvgLag * 1000.f, WorldMs, World->GetActorCount(), *Client.Bot->Describe(World));
		Client.LastIn = In;
		Client.LastOut = Out;
		Client.TickSeconds = 0.0;
		Client.Ticks = 0;
	}
	// The players of the realm as this host's clients know them (the server sends every player's state to each).
	int32 Players = 0;
	for (const FBSNetLoadClient& Client : Clients)
	{
		const UWorld* World = Client.Game ? Client.Game->GetWorld() : nullptr;
		const AGameStateBase* State = World ? World->GetGameState() : nullptr;
		Players = FMath::Max(Players, State ? State->PlayerArray.Num() : 0);
	}
	if (bAutoFps && Players > 0)
	{
		// A player's client sends a moving hero's moves no more often than the engine's own rule lets it: every
		// ClientNetSendMoveDeltaTime (60 a second) in a realm of up to ClientNetSendMoveThrottleOverPlayerCount (10)
		// players, every ClientNetSendMoveDeltaTimeThrottled (22 ms) above that, which at 60 frames a second is every
		// second frame: 30 a second. A light client sends one in each of the host's frames, so the host runs at the
		// rate that gives the same moves as a player at 60 frames a second does.
		const AGameNetworkManager* Rule = GetDefault<AGameNetworkManager>();
		const float Want = Players > Rule->ClientNetSendMoveThrottleOverPlayerCount ? 30.f : 60.f;
		if (Want != HostFps)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the realm has %d players: the host goes at %.0f frames a second, a move a frame, as a player's client at 60 frames a second sends them"), Players, Want);
			HostFps = Want;
		}
	}
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	UE_LOG(LogBrokenSky, Display, TEXT("BSLoadHost: clients=%d started=%d playing=%d players=%d fps=%.1f fps_set=%.0f worlds_ms=%.1f longest_tick_ms=%.1f working_mb=%.0f private_mb=%.0f"),
		Clients.Num(), Started, Joined, Players, FramesSinceRead / Span, HostFps, TickMsAll, LongestFrameSinceRead * 1000.0, Memory.UsedPhysical / 1048576.0, Memory.UsedVirtual / 1048576.0);
	if (!ExecOnce.IsEmpty() && Joined == Clients.Num() && Joined > 0)
	{
		// (A word for the console, once, at the first read-out with every client at play: a profile's start, mostly.)
		UWorld* World = Clients[0].Game ? Clients[0].Game->GetWorld() : nullptr;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the console word of -BSLoadExec: %s"), *ExecOnce);
		Exec(World, *ExecOnce);
		ExecOnce.Reset();
	}
	FramesSinceRead = 0;
	LongestFrameSinceRead = 0.0;
	LastReadAt = Now;
}

void UBSNetLoadEngine::Tick(float DeltaSeconds, bool bIdleMode)
{
	const double FrameBegan = FPlatformTime::Seconds();
	Super::Tick(DeltaSeconds, bIdleMode);
	if (Clients.Num() == 0)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	++FramesSinceRead;
	LongestFrameSinceRead = FMath::Max(LongestFrameSinceRead, Now - FrameBegan);

	// One client after another: the next begins when the one before has its world (or failed) and its time has come.
	if (!bEnding && Started < Clients.Num() && Now >= NextStartAt)
	{
		const FBSNetLoadClient* Before = Started > 0 ? &Clients[Started - 1] : nullptr;
		if (!Before || Before->WorldAt > 0.0 || Before->bFailed)
		{
			StartClient(Clients[Started++]);
			NextStartAt = FPlatformTime::Seconds() + EverySeconds;
		}
	}
	for (FBSNetLoadClient& Client : Clients)
	{
		TickClient(Client);
	}
	TickVisits(Now);
	if (!bEnding && Now >= NextReadAt)
	{
		ReadOut();
		NextReadAt = Now + 10.0;
	}
	if (!bEnding && Now >= NextStopLookAt)
	{
		// The end: the test's time is over, or the script that started this host wrote its stop file.
		NextStopLookAt = Now + 1.0;
		const bool bTimeOver = EndAfterSeconds > 0.0 && Now - BeganAt >= EndAfterSeconds;
		if (bTimeOver || (!StopFile.IsEmpty() && FPaths::FileExists(StopFile)))
		{
			// The last read-out and the word for the end (the server's count of each hero's moves, mostly), two seconds
			// for its answer to be written there, the leave, and two seconds for that to go out before the program ends.
			bEnding = true;
			ReadOut();
			UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: %s"), bTimeOver ? TEXT("the test's time is over") : TEXT("the stop file is there"));
			LeaveAt = Now;
			if (!ExecAtEnd.IsEmpty())
			{
				for (const FBSNetLoadClient& Client : Clients)
				{
					UWorld* World = Client.Game && Client.BodyAt > 0.0 && !Client.bFailed && !Client.bLeft ? Client.Game->GetWorld() : nullptr;
					if (World)
					{
						UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the console word of -BSLoadExecEnd, as client %d: %s"), Client.Number, *ExecAtEnd);
						Exec(World, *ExecAtEnd);
						LeaveAt = Now + 2.0;
						break;
					}
				}
			}
		}
	}
	else if (bEnding && !bLeftAll && Now >= LeaveAt)
	{
		bLeftAll = true;
		UE_LOG(LogBrokenSky, Display, TEXT("BSLoad: the end: every client leaves its server"));
		LeaveAll();
		EndAt = Now + 2.0;
	}
	else if (bEnding && bLeftAll && Now >= EndAt)
	{
		RequestEngineExit(TEXT("BSLoad: the test's time is over"));
	}
}
