#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSTypes.h"
#include "BSNetRequests.h"
#include "BSNetPlayerComponent.generated.h"

class ACameraActor;
class ACharacter;
class APlayerController;

/** A request the limit kept (FBSNetRequests::KeepOverLimit): its kind, what it carries, and what it decides for good. */
USTRUCT()
struct FBSNetKeptOrder
{
	GENERATED_BODY()

	UPROPERTY()
	FName Kind;

	UPROPERTY()
	FBSNetArgs Args;

	UPROPERTY()
	FName Intent;
};

/**
 * A player's requests to the server in the online game (stage 1), as a part of his controller: the controller
 * itself gets one line for it and nothing else. In single player it does not tick and does nothing.
 *
 *   - Who his hero is. The client says it once it knows (the switch -BSHero=Name,race,sex,class for tests; without
 *     it, the hero the game gave him here). The server checks it against the game's own data and puts it on his
 *     player state (ABSPlayerState), from where every machine dresses the hero.
 *   - The tests' own words to the server (ServerTest): the server has no keyboard and no test script, so a client's
 *     script asks it to write a check line, to measure its ticks, or to put the hero somewhere. Development builds only.
 *   - The watcher's camera for the stage's film (SetWatch): this client's view turned to, or following, another
 *     player's hero as the server sends him.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetPlayerComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The local player's, on a client joined to a server; null in single player and on the server. */
	static UBSNetPlayerComponent* Local(const UWorld* World);

	/** The server: the number of a new dash of the hero this player plays (UBSNetUnitComponent::HandleDash). Counted
	 *  for the player, not the hero: a hero he takes later never has a dash of a number his client said a word of
	 *  before, so a word still on its way from an old hero names no dash of the new one. */
	int32 TakeDashNumber() { return ++DashSerial; }

	/** The hero another player plays, as this machine has him: the first one that is not the given hero, never an
	 *  AI player's. Null if there is none here. */
	static ACharacter* OtherHero(const UWorld* World, const AActor* NotThis);

	// ---------------------------------------------------------------- the client to the server

	/** Who he wants to be: the name, race, class and sex (the race and class as FBSNetName: a name the server does not
	 *  know arrives as none, and is refused), and the basic armour chosen in the New Hero window: at most four item
	 *  ids, one for each of chest, hands, legs and feet (armour-swap-001, piece B). An empty list asks for the class's
	 *  own start set. The server checks each (UBSItemSubsystem::IsBasicPiece) and gives the hero what it took. */
	UFUNCTION(Server, Reliable)
	void ServerSetHero(const FString& Name, const FBSNetName& RaceId, const FBSNetName& ClassId, bool bFemale, const TArray<FBSNetName>& StartPieces);
	/** The load test's light client says its hero itself (BSNetLoadBot): this part never asks for the one its body has. */
	void LeaveHeroToBot() { bHeroSaidElsewhere = true; }

	/** The server, with the accounts service (stage 5, Net/BSNetRealm.h): this player's hero is the one of his record,
	 *  checked as one asked for is. False, with why, when he cannot be played here: no other hero is given instead. */
	bool TakeRecordHero(const FBSHeroIdentity& Wanted, const TArray<FName>& StartPieces, FString& OutWhyNot);

	/** A test's word to the server: see <tag and expectations>, guard <tag>, perf <tag> <seconds>, place and placeother <x> <y> <z> <yaw>, watchother <mode> ..., other <a test word for the other client>, shot <name>, slomo <rate>. */
	UFUNCTION(Server, Reliable)
	void ServerTest(const FString& Verb, const FString& Args);

	/** A request of this player's to the server (FBSNetRequests::Send): its handler runs there for his hero. */
	UFUNCTION(Server, Reliable)
	void ServerRequest(const FBSNetName& Kind, const FBSNetArgs& Args);

	/** The server: may this player say another line of chat now (UBSNetSettings::ChatBurstLines at once, then
	 *  ChatLinesPerSecond, by the real clock)? Takes it if so. (BSNetChat.cpp.) */
	bool TakeChatLine();

	/** The server: one more refusal of this player's (FBSNetRequests::Refuse). True if a line may be written for it now
	 *  (ten at once, then one a second; never for an everyday one); OutLeftOut: those since the last line. */
	bool NoteRefusal(FName Kind, const TCHAR* Why, bool bEveryday, int32& OutLeftOut);

	/** The server: one line with all this player was refused, when he leaves (ABSGameMode::Logout). */
	void TellRefusals();

	/** The server: one call on a part of his hero's is dealt with, if his credit allows it (FBSNetRequests::TakeCall). */
	bool TakeCallCredit();

	/** The server: the lines of one more request of his may be written (FBSNetRequests::FLines). */
	bool TakeLineCredit();

	/** The server: may this player be told now that a line of his chat was dropped over the requests' own limit (at
	 *  most once a second, so that a flood costs the server next to nothing)? Takes it if so. (BSNetChat.cpp.) */
	bool TakeChatOverNotice();

	// ---------------------------------------------------------------- the server to the client

	/** A notice of the server's for this player only (FBSNetRequests::Notify). */
	UFUNCTION(Client, Reliable)
	void ClientNotice(FName Kind, const FBSNetArgs& Args);


	/** The server could not take the hero yet (it has no body for this player so far): say who he is again in a moment. */
	UFUNCTION(Client, Reliable)
	void ClientHeroAskAgain();

	/** Write this machine's own lines of every hero now (BSNetSee), under this tag and against these expectations. */
	UFUNCTION(Client, Reliable)
	void ClientSee(const FString& TagAndExpectations);

	/** Write this machine's line of that unit (BSNetUnit), the one the server chose, once it shows what the script expects. */
	UFUNCTION(Client, Reliable)
	void ClientUnit(AActor* Chosen, bool bChosen, const FString& TagNameAndExpectations);

	/** A line of the server's for this client's log (what a test asked the server for). */
	UFUNCTION(Client, Reliable)
	void ClientLine(const FString& Line);

	/** The server put the hero somewhere itself: he faces this way there. */
	UFUNCTION(Client, Reliable)
	void ClientPlaced(float Yaw);

	/** Take a picture now, as Saved/Tests/<name>_<this client's hero>.png (a test asked every client at once). */
	UFUNCTION(Client, Reliable)
	void ClientShot(const FString& PictureName);

	/** Every client the server asked has written its lines of the snapshot this client's script asked for under Tag
	 *  (its script waits for that before a line that would change what they show: FBSNetTools::HoldScriptFor). */
	UFUNCTION(Client, Reliable)
	void ClientSnapshotsWritten(const FString& Tag);

	/** Set this client's watching camera (SetWatch): the other client's test script directs both views of a scene. */
	UFUNCTION(Client, Reliable)
	void ClientWatch(int32 Mode, float Distance, float Height, float Yaw);

	/**
	 * A word of the other client's test script for this client's own console (BSNetOther): one script checks what
	 * both windows show, such as the name plate over its hero in the other window, and keeps both in step. Only in a
	 * game started for tests, and only these words: BSUIExpect (a check of this client's interface), BSNetWatch (its
	 * camera), BSNetUnitHere, the fight test's BSCombatTargetNearest, BSNetHurt and BSCombatRelease, and BSNetCheat.
	 */
	UFUNCTION(Client, Reliable)
	void ClientRun(const FString& Command);

	/** The other client has run, and judged, one more word this client's script sent it (BSNetOther): a check that
	 *  waits for what it looks at says so when its verdict is written. BSNetOtherWait holds the script for them. */
	UFUNCTION(Client, Reliable)
	void ClientOtherJudged();

	/** The server's answer to this client's ask Number (BSNetSkillReady): its hero's skill is ready by the server's own
	 *  timers, or the server waited as long as it does and it was not (bReady false). An answer to an older ask than
	 *  the last is let be. */
	UFUNCTION(Client, Reliable)
	void ClientSkillReady(int32 Number, bool bReady);

	/** The server's one outcome of the meeting Meeting of BSNetStartTogether: every player's script has come to it and
	 *  this one goes on (bGo), or the meeting failed (its deadline, or a script that asked for another headcount) and
	 *  this one goes on with a NO. Only the answer to this client's current meeting counts. */
	UFUNCTION(Client, Reliable)
	void ClientStartTogether(int32 Meeting, bool bGo);

	/** The server's test block, made on this client too (BSNetBlock ... both): a box or one instance of an instanced
	 *  cube, static, named Name on every machine (BSNetTestBlock_<n>) so that a hero standing on it can be told of here.
	 *  bGhost: the block is there and stops nothing (BSNetBlock ... ghost: a floor the server has and this client
	 *  does not find). bOff: this client takes its test block away. Only in a game started for tests; a block whose numbers are not
	 *  finite, whose sizes are not between 1 cm and 10 m, or whose name is not a test block's is not made. */
	UFUNCTION(Client, Reliable)
	void ClientTestBlock(FVector Center, FRotator Turn, FVector Extent, bool bInstanced, bool bOff, const FString& Name, bool bGhost);

	// ---------------------------------------------------------------- the server's clock (his own client)

	/** His own client asks the server's clock, UBSNetSettings::ClockAskSeconds apart. AskedAt: this machine's real clock
	 *  then. Unreliable both ways: a lost word is a sample fewer. */
	UFUNCTION(Server, Unreliable)
	void ServerAskClock(double AskedAt);

	/** ... the answer: ServerTime is the server's world clock as it stands at the real moment the answer is made: the
	 *  clock of the frame the ask came in, once it has moved on for that frame, and the real time that frame has taken
	 *  so far (AnswerClock). The world's clock is never ahead of that, so at any later moment it is at most ServerTime
	 *  and the real time since: a server's world never runs faster than its real clock. The server holds it so every
	 *  frame (GuardClock), and a server whose world ran faster even once, or runs on a fixed time step, answers no ask
	 *  for the rest of its session and tells every client to forget its samples (ClientClockVoid). */
	UFUNCTION(Client, Unreliable)
	void ClientTellClock(double AskedAt, double ServerTime);

	/** ... the server's word that its clock can no longer be read this session: this client forgets every sample it has,
	 *  takes none again while it is in that world (an answer sent before the word and come after it is counted and let
	 *  go: heard.clock_reply_after_void), and stops a dash's show that runs (it was timed by that clock). It then shows
	 *  no dash, and deals with a dash's words as a client that has not heard the clock. Reliable: it must come. */
	UFUNCTION(Client, Reliable)
	void ClientClockVoid();

	/** The server, each frame after its packets and before its world's clock moves on for the frame: the world may run
	 *  no faster than the real clock. A time dilation above 1, however it was set, is set back to 1 there
	 *  (net.clock_dilation_held), and no short frame is stretched. A world clock that still moved further than its
	 *  frames' time, or a frame time ahead of the real clock (net.clock_ran_ahead), or a fixed time step
	 *  (net.clock_fixed_step), makes the clock void for the rest of the session (net.clock_void): no ask is answered, and
	 *  every client is told to forget its samples. Called each frame of each server world (EnsureClockGuard); each world
	 *  has its own guard (its own clock, its own record, its own void), and a world's guard is made once, with the world. */
	static void GuardClock(UWorld* World);
	/** The server: this world's clock can no longer be read this session (GuardClock). */
	static bool IsClockVoid(const UWorld* World);

	/** Tests (BSNetClockTest hold): this client's component keeps back the server's word that its clock can no longer
	 *  be read until its hero's next dash's show runs here (then it takes it, on the next frame), or 20 s have passed.
	 *  This component's own: another client in the same process does not take it. */
	bool bTestHoldsClockVoid = false;
	/** Tests (BSNetClockTest replay): the last answer of the server's clock this client took comes again, as an answer
	 *  sent before a word that the clock is void would come after it. */
	void TestReplayClock();
	/** Tests (BSNetClockTest read): can this client read the server's clock now? Counted and written. */
	void TestReadClock() const;
	/** Tests (BSNetClockTest newcomer): this client forgets all it heard of the server's clock, the word that it is void
	 *  among it, as a client that joins now; and the server forgets that it told this player (ServerTest clocknewcomer).
	 *  Its next ask must be answered by that word, once. */
	void TestNewcomerClock();

	/** His own client: the latest the server's clock can be now (OutMost: a sample's time, and all that passed on this
	 *  machine's real clock since it was asked; the least of that over the samples younger than
	 *  UBSNetSettings::ClockWindowSeconds), that sample's time there and back on this machine's real clock (OutWay), and
	 *  the moment of this machine's real clock the reading is of (OutReadAt, FPlatformTime::Seconds: a deadline made
	 *  from the reading is a moment of that clock, counted from OutReadAt, whatever passes on this machine after the
	 *  call). False with no such sample. */
	bool ReadServerClock(double& OutMost, double& OutWay, double& OutReadAt) const;
	/** His own client: the samples heard (a test's count). */
	int32 GetClockSamplesHeard() const { return ClockSamplesHeard; }

	// ---------------------------------------------------------------- the watcher's camera (tests and the film)

	/**
	 * 0: this client's own camera again. 1: its own camera, turned every frame to the other player's hero, who stands
	 * Yaw degrees to the right of the picture's middle (this client's own hero is in the middle). 2: a camera that goes
	 * with him, Distance away at Height over him, on the side Yaw degrees round from where he faced when the watch
	 * began (0 behind him, 90 at his right).
	 */
	void SetWatch(int32 Mode, float Distance = 700.f, float Height = 160.f, float Yaw = 60.f);

private:
	int32 DashSerial = 0;
	/** The server: what he was refused, by its kind and reason, and how often: one line when he leaves. (The kinds and the
	 *  reasons are the game's own words, so the map stays small whatever he sends.) */
	TMap<FString, int32> Refusals;
	double RefusalCredit = 10.0;
	double RefusalCreditAt = 0.0;
	int32 RefusalsLeftOut = 0;
	double CallCredit = -1.0;
	double CallCreditAt = 0.0;
	double LineCredit = -1.0;
	double LineCreditAt = 0.0;
	int32 LinesLeftOut = 0;
	/** The server: his chat's credit of lines (TakeChatLine), and when it was last filled; -1: full, never used. */
	double ChatCredit = -1.0;
	double ChatCreditAt = 0.0;
	/** The server: when he was last told of a chat line dropped over the requests' limit (TakeChatOverNotice). */
	double ChatOverToldAt = -1.0e9;
	void TickHero();
	void TickWatch();
	/** The server, tests only (BSNetSkillNear): a slot to use for the hero he had when he asked (NearHero, counted as
	 *  NearWho) the moment a living unit of that name (spaces as _) stands within NearWithin of him by combat's measure
	 *  (GetDistanceTo), until NearUntil (the world's time). bNearTheirs: only a unit that is one hero's own and not
	 *  there for him (another hero's quest's creature). Looked at once a frame by a timer for the next frame, set again
	 *  while it waits (NearTimer): this part does not tick on the server. */
	int32 NearSlot = 0;
	FString NearName;
	float NearWithin = 0.f;
	double NearUntil = 0.0;
	bool bNearTheirs = false;
	TWeakObjectPtr<APawn> NearHero;
	FString NearWho;
	FTimerHandle NearTimer;
	void TickNear();
	/** The wait is over (used, refused or given up): no slot, no timer, and a meeting of the scripts that waited for it
	 *  may go on. */
	void EndNear();

public:
	/** The server: a use of BSNetSkillNear still waits (a meeting of the scripts waits for it: FBSNetTools). */
	bool IsNearPending() const { return NearSlot > 0; }

private:
	/** His own client: asks the server's clock when it is time. */
	void TickClock();
	/** The server: answers the last ask that came, from a timer later in the frame the ask came in (after its world's
	 *  clock moved on for that frame), at most once in a tenth of a second. */
	void AnswerClock();
	struct FClockSample
	{
		double AskedAt = 0.0;    // this machine's real clock when it asked
		double HeardAt = 0.0;    // ... and when the answer came
		double ServerTime = 0.0;
	};
	TArray<FClockSample> ClockSamples;
	static constexpr int32 MostClockSamples = 40;
	/** His own client: the world its samples were heard in (a sample of another world's clock is no sample of this
	 *  one's: they are forgotten when the world changes, and the server's word that its clock is void with them), and
	 *  that word, heard in this world. */
	TWeakObjectPtr<UWorld> ClockWorld;
	double ClockWorldSince = 0.0;
	bool bClockVoidHeard = false;
	/** The server: the world whose clock this client was told is void (when it went void, or on its first ask after);
	 *  a controller carried into another world has not been told of that one's (the judge's eleventh read). */
	TWeakObjectPtr<UWorld> ClockVoidToldWorld;
	/** Forgets the samples, and the word that the clock is void, if this component's world is no longer theirs. */
	void KeepClockToWorld();
	/** His own client, the server's word that its clock is void: taken (ClientClockVoid, or later for a test). */
	void TakeClockVoid();
	/** Tests: the word kept back (bTestHoldsClockVoid), and since when; the last answer taken (TestReplayClock). */
	bool bClockVoidHeld = false;
	double ClockVoidHeldAt = 0.0;
	bool bLastClockAnswer = false;
	double LastClockAnswerAsked = 0.0;
	double LastClockAnswerTime = 0.0;
	/** The server: one world's guard of its clock (GuardClock). Its reading of the frame before: how many calls, the
	 *  world's clock and the frame's time at the last one, the time between the last two frames' starts, and the most
	 *  the world's clock moved further than its frames' time over any stretch ending at the last call; whether the clock
	 *  is void, and (tests: BSNetSlomo <rate> force unguarded) until when of the real clock no time dilation is held
	 *  back, so a test can see that a world that ran ahead makes the clock void. */
	struct FClockGuard
	{
		bool bVoid = false;
		int64 Calls = 0;
		double WorldAt = 0.0;
		double FrameAt = 0.0;
		double Step = 0.0;
		double Lead = 0.0;
		double UnguardedUntil = 0.0;
		/** When it last wrote its world's clock beside the real one (every 5 s). */
		double ToldAt = 0.0;
	};
	static TMap<TWeakObjectPtr<UWorld>, FClockGuard> ClockGuards;
	static FClockGuard* GuardOf(const UWorld* World);
	static void EnsureClockGuard(UWorld* World);
	/** What an answer adds to the time it sends, and the most GuardClock lets the world's clock move further than its
	 *  frames' time (a step is a float: its rounding). */
	static constexpr double ClockSlackSeconds = 0.0001;
	double LastClockAskAt = -1.e9;
	int32 ClockSamplesHeard = 0;
	bool bClockAskDue = false;
	/** The server: the world whose timer will answer the ask (a travel that ends that world ends its timer too). */
	TWeakObjectPtr<UWorld> ClockAskWorld;
	double ClockAskDue = 0.0;
	double LastClockAnswerAt = -1.e9;
	static bool ReadHeroSwitch(FBSHeroIdentity& Out);
	static bool CheckHero(const FBSHeroIdentity& Wanted, FBSHeroIdentity& OutChecked, FString& OutWhyNot);
	/** The server: this player is the checked hero from now on, in his start armour (bAsAsked: as he chose it). */
	void GiveHero(const FBSHeroIdentity& Checked, bool bAsAsked, const TArray<FBSNetName>& StartPieces);

	bool bHeroSent = false;
	bool bHeroSaidElsewhere = false;

	/** The server: requests this player may still send now (FBSNetRequests), filled again every second. */
	float RequestBudget = 60.f;
	double RequestBudgetAt = 0.0;
	int32 RequestsDropped = 0;
	/** The server: the requests he may send now, refilled for the time since the last refill. */
	void RefillRequests();
	/** The server: his requests of the kinds the limit keeps (FBSNetRequests::KeepOverLimit: his orders about his
	 *  attack, a click's hold, judgement and the hold's end among them, and his choice of target) that it would have
	 *  dropped, kept in the order he sent them until the limit allows them, and given then, before any later request
	 *  of his (GiveKeptOrders). At most MostKeptOrders: past that the oldest is lost, but never the last of each intent
	 *  (the attack's end or start, the target), so what he asked last for those holds. Only for the hero he played when
	 *  they came: the hero he plays then (or none) gets none of them. (A property, so an actor they name that is
	 *  destroyed meanwhile is read as none.) */
	UPROPERTY(Transient)
	TArray<FBSNetKeptOrder> KeptOrders;
	/** Keeps one more, losing one past MostKeptOrders as above. */
	void KeepOrder(FName Kind, const FBSNetArgs& Args, FName Intent);
	int32 KeptOrdersLost = 0;

	/** The server, in tests: the snapshots asked for (by tag) that clients have still to write, and who asked. */
	struct FSnapshotWait
	{
		TWeakObjectPtr<UBSNetPlayerComponent> Asker;
		TSet<TWeakObjectPtr<UBSNetPlayerComponent>> Left;
		double Since = 0.0;
	};
	static TMap<FString, FSnapshotWait> SnapshotWaits;
	void AwaitSnapshots(const FString& Args, TSet<TWeakObjectPtr<UBSNetPlayerComponent>>&& Clients);
	/** A snapshot of this tag is still waited for: a NO, and nothing of the second is written or sent. */
	bool IsSnapshotAwaited(const FString& Args);
	/** This player leaves: no wait waits for him, and his own are dropped. */
	void ForgetSnapshotClient();
	/** The server, in tests: the counts at this player's last BSNetRequests check (key_since=n is the rise since). */
	TMap<FString, int32> RequestsAtLastCheck;
	TWeakObjectPtr<APawn> KeptOrdersFor;
	static constexpr int32 MostKeptOrders = 8;
	FTimerHandle KeptOrderTimer;
	void GiveKeptOrders();
	/** Not before this moment (the server asked to hear it again), and how often it was said. */
	double HeroWaitSince = -1.0;
	int32 HeroAsks = 0;

	int32 WatchMode = 0;
	float WatchDistance = 700.f;
	float WatchHeight = 160.f;
	float WatchYaw = 60.f;
	bool bWatchYawSet = false;
	float WatchBaseYaw = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> WatchCamera;
};
