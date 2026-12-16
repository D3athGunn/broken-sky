#pragma once

#include "CoreMinimal.h"
#include "BSNetRequests.generated.h"

class APawn;
class APlayerController;
class UWorld;

/**
 * What a request or a notice carries: a few names, whole numbers, decimals, actors and one text. It travels by its own
 * NetSerialize, with a ceiling on each list and on the text: a machine that reads one never takes in more than these,
 * whatever the other side sends (a request is read whole before the server can count or drop it).
 */
USTRUCT()
struct BROKENSKY_API FBSNetArgs
{
	GENERATED_BODY()

	static constexpr int32 MostNames = 16;
	static constexpr int32 MostInts = 16;
	static constexpr int32 MostFloats = 16;
	static constexpr int32 MostActors = 8;
	/** The text's ceiling, in bytes of UTF-8. */
	static constexpr int32 MostTextBytes = 2048;
	/** A name's ceiling, in bytes of UTF-8. A name read is one this machine knows already, or none: a request never
	 *  adds to the process's table of names, which is never emptied. */
	static constexpr int32 MostNameBytes = 128;

	UPROPERTY()
	TArray<FName> Names;

	UPROPERTY()
	TArray<int32> Ints;

	UPROPERTY()
	TArray<float> Floats;

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Actors;

	UPROPERTY()
	FString Text;

	FName Name(int32 Index) const { return Names.IsValidIndex(Index) ? Names[Index] : NAME_None; }
	int32 Int(int32 Index, int32 Default = 0) const { return Ints.IsValidIndex(Index) ? Ints[Index] : Default; }
	float Float(int32 Index, float Default = 0.f) const { return Floats.IsValidIndex(Index) ? Floats[Index] : Default; }
	/** None for an actor destroyed meanwhile, also before it is collected. */
	AActor* Actor(int32 Index) const { return (Actors.IsValidIndex(Index) && IsValid(Actors[Index].Get())) ? Actors[Index].Get() : nullptr; }

	FBSNetArgs& AddName(FName Value) { Names.Add(Value); return *this; }
	FBSNetArgs& AddInt(int32 Value) { Ints.Add(Value); return *this; }
	FBSNetArgs& AddFloat(float Value) { Floats.Add(Value); return *this; }
	FBSNetArgs& AddActor(AActor* Value) { Actors.Add(Value); return *this; }
	FBSNetArgs& SetText(const FString& Value) { Text = Value; return *this; }

	/** For the log: the names, numbers, actors and text in one line. */
	FString Describe() const;

	/** Each list's length (to its ceiling), then its entries; the names as FBSNetName's; the text as UTF-8 to its
	 *  ceiling. More than a ceiling is not sent (the sender's log says so) and, read, fails the whole request. */
	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FBSNetArgs> : public TStructOpsTypeTraitsBase2<FBSNetArgs>
{
	enum
	{
		WithNetSerializer = true,
	};
};

/**
 * A name a client sends the server (a request's kind, a mount, a race, a class). A plain FName is read by adding it to
 * the receiving process's table of names, which is never emptied: this one travels as UTF-8 text of at most
 * FBSNetArgs::MostNameBytes and is read only as a name this machine knows already (the game's ids all are), none
 * otherwise.
 */
USTRUCT()
struct BROKENSKY_API FBSNetName
{
	GENERATED_BODY()

	FBSNetName() = default;
	FBSNetName(FName InValue) : Value(InValue) {}

	UPROPERTY()
	FName Value;

	/** One name. Written as text; a longer one than the ceiling is not sent (none, with a warning): cut, it could be
	 *  another name. Read as a name this machine knows, or none (also for text with a nul in it). False if the archive
	 *  broke. FBSNetArgs's names go the same way. */
	static bool SerializeName(FArchive& Ar, FName& Name);

	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FBSNetName> : public TStructOpsTypeTraitsBase2<FBSNetName>
{
	enum
	{
		WithNetSerializer = true,
	};
};

/**
 * A player's requests to the server, and the server's notices to one player (online, stage 3; task online-003).
 *
 * The interface and the keys call a system's own public function, as in single player. On a client joined to a server
 * that function sends a request instead of changing anything:
 *
 *     if (FBSNetRequests::Send(GetWorld(), TEXT("items.buy"), FBSNetArgs().AddName(NpcId).AddName(ItemId))) { return; }
 *
 * Send is false in single player and on the server, where the rule runs as it always did. The system tells the server
 * once, at start, what each kind of request does (the handler runs on the server, for the hero who asked):
 *
 *     FBSNetRequests::Handle(TEXT("items.buy"), [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args) { ... });
 *
 * The handler checks everything as if a cheater had sent it (the hero is alive, stands within reach, has the silver).
 * A notice goes the other way, from the server to one player's client, for what only he must see (a refusal, a toast):
 * Notify on the server, HandleNotice on every machine at start.
 *
 * Kinds are named "<system>.<verb>". Requests travel reliably and in order, through the player's own controller
 * (UBSNetPlayerComponent::ServerRequest); the server takes at most UBSNetSettings::RequestsPerSecond from one player
 * and drops the rest with a line in its log. Handlers and notices are kept for the whole process.
 */
struct BROKENSKY_API FBSNetRequests
{
	using FHandler = TFunction<void(APlayerController* From, APawn* Hero, const FBSNetArgs& Args)>;
	using FNoticeHandler = TFunction<void(UWorld* World, const FBSNetArgs& Args)>;
	/** What a kept request decides for good (its intent: "attack" for his attack's end or start, "target" for his
	 *  choice of target), or none for one whose effect a later request of the same intent does not replace. */
	using FIntent = TFunction<FName(const FBSNetArgs& Args)>;

	/** What the server does with a kind of request. Registered once (a second registration of a kind replaces it). */
	static void Handle(FName Kind, FHandler Handler);

	/** Every kind the server knows (the systems say them once, when they begin). */
	static void GetKinds(TArray<FName>& Out);

	/** What the server does with a request of this kind that the limit dropped (it is not played): only what his
	 *  client must be told of it (a skill's request is dealt with, so his client stops waiting for it). */
	static void HandleOverLimit(FName Kind, FHandler Handler);

	/** A kind of request the limit never loses: one it would drop is kept, with the others of the kinds kept, and
	 *  given in the order they came as soon as the limit allows, before any later request (UBSNetPlayerComponent).
	 *  When too many are kept, the oldest is lost, but never the last of each intent (FIntent). */
	static void KeepOverLimit(FName Kind, FIntent Intent);

	/** Whether the limit keeps this kind, and the request's intent (none: no intent of its own). */
	static bool IsKeptOverLimit(FName Kind, const FBSNetArgs& Args, FName& OutIntent);

	/** On a client joined to a server: send the request and return true (do nothing more here). False anywhere else.
	 *  (True also when it cannot go yet, CanSend: a joined client never acts for the server.) Each one sent is counted
	 *  on the client as "sent.<kind>" (BSNetSent checks them). */
	static bool Send(const UWorld* World, FName Kind, const FBSNetArgs& Args);

	/** On a joined client: a request sent now goes to the server (his controller's part is there). */
	static bool CanSend(const UWorld* World);

	/** What a client does with a kind of notice. */
	static void HandleNotice(FName Kind, FNoticeHandler Handler);

	/** On the server: tell one player's client. Nothing in single player. */
	static void Notify(APlayerController* To, FName Kind, const FBSNetArgs& Args);

	/** On the server: tell the client of the player whose hero this is (nothing for a hero nobody plays from afar). */
	static void NotifyHero(const AActor* Hero, FName Kind, const FBSNetArgs& Args);

	/** The server: a request has arrived from this player (UBSNetPlayerComponent). */
	static void Receive(APlayerController* From, FName Kind, const FBSNetArgs& Args);

	/** The server: the limit dropped this request of his (HandleOverLimit). */
	static void ReceiveOverLimit(APlayerController* From, FName Kind, const FBSNetArgs& Args);

	/** The server refuses a request or a call of the player whose hero this is: counted (refused.<kind>), kept for the line
	 *  that says all he was refused when he leaves, and said in the log now, at most ten lines at once for one player and
	 *  then one a second, so that a flood never fills it. bEveryday: an honest player meets it too (a skill not ready yet,
	 *  a cast that ended while his word was on its way): no line now. */
	static void Refuse(const AActor* Hero, FName Kind, const TCHAR* Why, bool bEveryday = false);

	/** What one call of a player's cost the server. One of 20 ms or more is said in the log (BSNetSlow; at most a line a
	 *  second), with what Detail says of it: the handler to make faster, before the engine's guard counts it against him. */
	static void NoteTime(const AActor* Hero, FName What, double Seconds, TFunctionRef<FString()> Detail);

	/** The server has done what a request asked, and there is nothing to say of it (he let his target go). Counted only, so
	 *  that a test sees that each request was either done or refused with a reason. */
	static void NoteDone() { ++Dealt; }

	/** The server: may a call a client makes on a part of his hero (a mount, a gallop, a wing), which goes by no request, be
	 *  dealt with now? At most UBSNetSettings::CallsPerSecond a second from one player, with two seconds' worth in hand;
	 *  one above that is dropped, counted (net.calls_dropped) and refused. Not asked for a word that only ends something.
	 *  Yes where no player from afar plays him. On a no the caller sees to it that his client hears it was refused, or it
	 *  goes on showing what the server has not done (UBSNetHeroComponent::DroppedCalls: once a server's tick, the newest). */
	static bool TakeCall(const AActor* Hero, FName Call);

	/**
	 * While this stands, a request or a call of one player's is dealt with, and its lines in the log are his. He has a sixth
	 * of RequestsPerSecond a second, with two seconds' worth of requests in hand; above that only warnings are written till
	 * it ends, so a changed game that asks for nonsense as fast as it may does not fill the server's disk. (Piece X.)
	 */
	struct FLines
	{
		explicit FLines(const AActor* HeroOrPlayer);
		~FLines();
		FLines(const FLines&) = delete;
		FLines& operator=(const FLines&) = delete;

	private:
		uint8 Was = 0;
		bool bQuiet = false;
	};

	/** For tests (BSNetAudit): refusals and requests done since the process began. */
	static int64 Refused;
	static int64 Dealt;

	/** The requests one player may send a second: UBSNetSettings::RequestsPerSecond, or a test's own (BSNetLimit, only
	 *  on a server started for tests; 0: the settings'). Two seconds' worth are in hand. */
	static float RequestsPerSecond();
	static float TestRequestsPerSecond;

	/** A client: a notice has arrived. */
	static void ReceiveNotice(UWorld* World, FName Kind, const FBSNetArgs& Args);

	/** For tests and the log: requests taken and dropped since the process began. */
	static int32 Taken;
	static int32 Dropped;
	static int32 Unknown;
	/** One more in a total that stops at the largest number it holds rather than turning over. */
	static void CountOne(int32& Total) { if (Total < MAX_int32) { ++Total; } }
	/** For tests: what a handler counts of its own (combat.cancel_unseen: a cast the server stopped that the player's
	 *  screen did not show yet). BSNetRequests checks them by name, as the three above. Outside a game started for tests
	 *  only fixed names are counted (one for each word, refusal, skill or way a thing ended: a name for each hero, line's
	 *  speaker or dash is a test's alone), so the map stays small however long a server runs (the judge's seventh read of
	 *  the chat, 6 Dec 2026, asked). A count stops at the largest number it holds rather than turning over: a server that
	 *  runs for weeks can count the lines its players hear by the billion. */
	static TMap<FString, int32> Counts;
	static void Count(const TCHAR* What) { Count(What, 1); }
	static void Count(const TCHAR* What, int32 By)
	{
		int32& Is = Counts.FindOrAdd(What);
		Is = static_cast<int32>(FMath::Clamp(static_cast<int64>(Is) + By, static_cast<int64>(MIN_int32), static_cast<int64>(MAX_int32)));
	}
	/** A count, and in a game started for tests the same count for the hero it is about as well (<What>_<his name>, a
	 *  space in the name written as _). The server's counts are of all players together; a test's script checks its
	 *  own hero's, which no other player's requests move, whenever the two scripts' clocks stand apart. */
	static void CountFor(const TCHAR* What, const AActor* Hero);
	/** The name CountFor counts a hero under (empty: none). */
	static FString HeroCountName(const AActor* Hero);
	/** The counts a check may take as 0 before anything counted them, named by the code that counts them (MayCount). A
	 *  check of any other name nothing has counted is a NO, so a misspelt name never passes as 0. */
	static TSet<FString> Countable;
	static void MayCount(std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			Countable.Add(Name);
		}
	}
	/** The counts that are counted with CountFor, for each hero as well (MayCountForHero): only these may be checked as
	 *  <count>_<a hero's name>, and taken as 0 before anything counted them. A count of all players together only is
	 *  never taken for one hero's. */
	static TSet<FString> CountableForHero;
	static void MayCountForHero(std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			Countable.Add(Name);
			CountableForHero.Add(Name);
		}
	}
};
