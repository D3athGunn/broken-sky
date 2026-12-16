#pragma once

#include "CoreMinimal.h"
#include "Engine/GameEngine.h"
#include "BSNetLoadEngine.generated.h"

class UGameInstance;
class UNetConnection;
class UPendingNetGame;
class UBSNetLoadBot;
class UBSNetLoadGround;

/** One light client of the load test: a game instance of its own in the host program, joined to the server. */
USTRUCT()
struct FBSNetLoadClient
{
	GENERATED_BODY()

	/** Its game instance: a world context, a local player and a network connection of its own. */
	UPROPERTY()
	TObjectPtr<UGameInstance> Game;

	/** Its play (BSNetLoadBot). */
	UPROPERTY()
	TObjectPtr<UBSNetLoadBot> Bot;

	/** Its number among the test's clients (1 is the first), and its hero as -BSHero takes it: Name,race,sex,class. */
	int32 Number = 0;
	FString HeroLine;
	/** The server it joins, <host>:<port>. */
	FString Server;

	/** The server's map as its welcome named it, and this client's stand-in for it (its package's name). */
	FString ServerMap;
	FString LocalMap;
	int32 WorldsMade = 0;
	/** Its world has the map's ground (BSNetLoadGround); without it, a flat floor where the server put its hero. */
	bool bHasGround = false;

	/** The host's real clock when it began to join, when its stand-in world was up, and when it had its hero's body. */
	double BeganAt = 0.0;
	double WorldAt = 0.0;
	double BodyAt = 0.0;
	bool bFailed = false;
	bool bLeft = false;
	FString WhyFailed;

	/** The traffic counters at the last read-out (the connection's own totals are since it was made). */
	int64 LastIn = 0;
	int64 LastOut = 0;

	/** Its world's ticks since the last read-out: the time they took of the host's game thread, and how many. */
	/** The pawns and their parts whose ticks the host turned off in its world (LeanWorld), and when it looks again. */
	TSet<TWeakObjectPtr<UObject>> Stilled;
	double NextLeanAt = 0.0;

	double TickBeganAt = 0.0;
	double TickSeconds = 0.0;
	int32 Ticks = 0;

	/** The next of the host's timed words in this visit (-BSLoadWords). */
	int32 WordAt = 0;
};

/**
 * The host of the load test's light clients (online stage 4, piece E; Tools/Online/load/README.md).
 *
 * A game client with no window takes about 3.5 GB of memory, nearly all of it the program itself and what it loads
 * once (the asset registry, the classes, the bodies). So 32 clients are not 32 programs: one program holds many of
 * them. Each light client is a game instance of its own in this engine, with its own world, local player and network
 * connection, and joins the server exactly as the game's client does: the same handshake and network version, the
 * same join, the same player controller, hero and requests. What it does not have is the zone: its world is a small
 * stand-in made in code, with only the ground the server's check of a hero's moves needs (BSNetLoadGround).
 *
 * The server names things of its map by the map's package; this engine maps that name to the client's stand-in and
 * back (NetworkRemapPath), as the editor does for its play-in-editor worlds.
 *
 * The game never uses this class: a program gets it only when its command line says so,
 *     -ini:Engine:[/Script/Engine.Engine]:GameEngine=/Script/BrokenSky.BSNetLoadEngine
 * (Tools/Online/load/run_load.ps1), and it then reads:
 *     -BSLoadServer=<host>:<port>   the server to join; or several with commas, and the host's clients are shared out
 *                                   over them in order, the first ones to the first (many realms side by side)
 *     -BSLoadClients=<n>            how many clients this host holds
 *     -BSLoadFirst=<n>              the number of its first client among the test's (1 unless there are more hosts)
 *     -BSLoadHeroes=<file>          the heroes, one a line as -BSHero takes them; the client number n takes line n
 *     -BSLoadEvery=<seconds>        the time between two clients' starts (2)
 *     -BSLoadFps=<n>                the host's frame rate, so each client's too: a light client sends its hero's moves
 *                                   once a frame. 0 (the default): what gives the moves a player's client at 60 frames a
 *                                   second sends: 60 in a realm of up to 10 players, 30 above (the engine's own rule)
 *     -BSLoadGround=<file>          the ground of the server's map (BSNetLoadGround; BSLoadGroundWrite makes it)
 *     -BSLoadSeconds=<s>            leave the server and end the program after this long (0: never)
 *     -BSLoadStopFile=<file>        leave the server and end the program once this file is there
 *     -BSLoadLean=0                 leave every pawn's ticks on in the clients' worlds (LeanWorld; a measure to compare)
 *     -BSLoadPhysics=1              step the physics of the clients' worlds, as a game does (a measure to compare)
 *     -BSLoadExec=<word>            a console word run once when every client plays, + for a space (a profile's start)
 *     -BSLoadExecEnd=<word>         a console word run once at the end, as its first client at play, two seconds before
 *                                   the clients leave (BSNetGuard+<tag>: the server writes its count of each hero's
 *                                   moves taken and refused, where it runs with -BSNetTests)
 *     -BSLoadPlay=<words>           what the clients do: walk, fight, trade, chat (BSNetLoadBot; none: all of them)
 *     -BSLoadAt=<crowd|spread>      where the clients' heroes stand when their play begins: all round the routes' first
 *                                   camp, or each at a camp of its own (BSNetLoadBot; the server needs -BSNetTests)
 *     -BSLoadStandWhen=<file>       with -BSLoadAt: the clients join at once, but wait at the server's start until that
 *                                   file is there (run_view.ps1: a window measures with the same programs on the
 *                                   machine before and after the others come into its view)
 *     -BSLoadLevel=<n>              the level their heroes are made at, with what a hero made at it knows (as above)
 *     -BSLoadRoutes=<file>          the map's roads, camps and traders (Tools/Online/load/routes/<map>.txt)
 *     -BSLoadLines=<file>           what the clients may say in Zone chat, a line each
 *     -BSLoadAgain=<n>,<play>,<away> the clients leave their server together and join it again, n visits in all: each
 *                                   visit lasts <play> seconds from when the last client has its hero's body, and they
 *                                   are away for <away> seconds (the long run, piece V: nothing of a player who left
 *                                   may stay on the server). The host ends after the last visit
 *     -BSLoadWords=<file>           console words for the clients, a line each: <client number> <seconds> <word>, said
 *                                   by that client so long after the visit began, in every visit anew
 */
UCLASS()
class BROKENSKY_API UBSNetLoadEngine : public UGameEngine
{
	GENERATED_BODY()

public:
	virtual void Init(IEngineLoop* InEngineLoop) override;
	virtual void Tick(float DeltaSeconds, bool bIdleMode) override;
	virtual void PreExit() override;
	virtual float GetMaxTickRate(float DeltaTime, bool bAllowFrameRateSmoothing = true) const override;
	virtual bool LoadMap(FWorldContext& WorldContext, FURL URL, UPendingNetGame* Pending, FString& Error) override;
	virtual bool NetworkRemapPath(UNetConnection* Connection, FString& Str, bool bReading = true) override;
	virtual bool NetworkRemapPath(UPendingNetGame* PendingNetGame, FString& Str, bool bReading = true) override;

	/** The light client this world is, or null (the host's own world, or any other program's). */
	const FBSNetLoadClient* ClientOfWorld(const UWorld* World) const;

private:
	UPROPERTY()
	TArray<FBSNetLoadClient> Clients;

	/** The ground of the server's map, one for all the clients (-BSLoadGround=<file>). */
	UPROPERTY()
	TObjectPtr<UBSNetLoadGround> Ground;

	float HostFps = 0.f;
	/** The host sets its frame rate by the realm's players (-BSLoadFps=0). */
	bool bAutoFps = true;
	bool bLean = true;
	/** The clients' worlds step their physics (-BSLoadPhysics=1); off, for nothing in a light client's world is simulated. */
	bool bStepPhysics = false;
	FString Server;
	FString Play;
	double EverySeconds = 2.0;
	double EndAfterSeconds = 0.0;
	double BeganAt = 0.0;
	double NextStartAt = 0.0;
	double NextReadAt = 0.0;
	int32 Started = 0;
	bool bEnding = false;
	double EndAt = 0.0;
	FString StopFile;
	/** A console word run once when every client plays (-BSLoadExec=<word>, with + for a space). */
	FString ExecOnce;
	/** A console word run once at the end, before the clients leave (-BSLoadExecEnd=<word>), and the leave after it. */
	FString ExecAtEnd;
	double LeaveAt = 0.0;
	bool bLeftAll = false;
	double NextStopLookAt = 0.0;

	// ---- visit after visit (-BSLoadAgain)
	struct FWord
	{
		int32 Client = 0;
		double At = 0.0;
		FString Word;
	};
	/** In the order of their times. */
	TArray<FWord> Words;
	int32 Visits = 0;   // (0: they come once and stay)
	double VisitSeconds = 0.0;
	double AwaySeconds = 0.0;
	int32 Visit = 1;
	/** When the last client had its hero's body in this visit (0: not yet), and when they left (0: they are there). */
	double VisitAt = 0.0;
	double VisitAsked = 0.0;
	double AwayAt = 0.0;
	int32 VisitsShort = 0;
	bool bVisitShort = false;

	/** The host's frames since the last read-out: how many, and the longest. */
	int32 FramesSinceRead = 0;
	double LongestFrameSinceRead = 0.0;
	double LastReadAt = 0.0;
	double LastCpuSeconds = 0.0;

	FBSNetLoadClient* ClientOfGame(const UGameInstance* Game);
	void StartClient(FBSNetLoadClient& Client);
	/** The join itself: the first one, or again after a leave. False: it did not begin, and the client has failed. */
	bool Join(FBSNetLoadClient& Client);
	/** Each frame: the timed words, the leave at a visit's end, the next join, and the end after the last visit. */
	void TickVisits(double Now);
	void ReadWords(const FString& File);
	void TickClient(FBSNetLoadClient& Client);
	void LeanWorld(FBSNetLoadClient& Client, UWorld* World);
	void LeaveAll();
	void ReadOut();
	static bool Remap(const FBSNetLoadClient& Client, FString& Str, bool bReading);

	void OnWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void OnWorldTickEnd(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void WhenNetworkFails(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void WhenTravelFails(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);
};
