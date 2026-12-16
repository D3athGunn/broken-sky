#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSPartyBook.h"
#include "BSPartyQuestion.h"
#include "BSPartySubsystem.generated.h"

class AController;
class APawn;
class APlayerController;
class ABSPlayerState;
struct FBSKillShare;
struct FBSNetArgs;
struct FBSNetPartyCall;
struct FBSNetPartyMember;
struct FBSNetPartyState;

/** What a menu on another player may offer, as far as this client knows (the server judges the request itself). */
struct FBSPartyMenu
{
	/** He is another player's hero, or an AI player who can fill a place. */
	bool bPlayer = false;
	/** He is of this player's own group. */
	bool bMine = false;
	/** "Invite to group": he is in none, and this player is in none or leads one that has a place. */
	bool bMayInvite = false;
	/** "Join group": he leads a group, and this player is in none. */
	bool bMayAskToJoin = false;
	/** "Remove from group": of this player's group, which this player leads. */
	bool bMayRemove = false;
};

/**
 * Parties of real players online (piece G; the plan on the wiki page tech-online). Single player's party of AI players
 * is the AI players' (UBSAIPlayerSubsystem) and stays as it was; nothing here runs there.
 *
 * The server holds every party of its world and plays the rules (FBSPartyBook) for its players. A client asks, and is
 * told; it changes nothing itself.
 *
 *   party.invite   <number> and the hero he targets, or <number> and a hero's name as its text: the leader, or one in
 *                  no party, asks that player into his party. The name is matched as the game matches heroes' names
 *                  (letters' case aside), and a refusal of an unknown name says only that no such hero is here.
 *   party.join     <number> and the hero he targets, or his name (as party.invite): one in no party asks that leader to
 *                  let him in.
 *   party.answer   <number> <1 yes | 0 no> <the invite's or the request's number>: the one asked answers what waits for
 *                  him. It lapses after UBSAIPlayerSettings::InviteLapseSeconds, single player's own.
 *   party.leave    <number>: he leaves his party; the next one leads if he led; a party of one is no more.
 *   party.remove   <number> and the member (his player's state or his hero), or the member's name: the leader puts him
 *                  out, an AI player too.
 *
 * Each request is checked as a cheater's would be: a hero of his, exactly what the kind carries, at most
 * UBSPartySettings::PartyRequestsPerSecond after a burst. A refusal goes back to him alone ("party.refused": his number,
 * which request it was, the refusal's number, whether the one named is of his own party, and that one's name), and is
 * counted on the server
 * (party.refused_<word>, for his hero too in a test). What happens is told to each one it concerns ("party.news": its
 * number and the name of whom it is about), and counted (party.<word>).
 *
 * Every UBSPartySettings::FrameSendSeconds the server sends each member his party (UBSNetPartyComponent on his
 * controller, to him alone): its members in order, the first leading, with the numbers of their frames and their places
 * wherever they are in the realm, and what waits for his own answer (GetCalls: the window in the middle of the screen).
 * Of anybody else's party a client knows one thing, whether a player is in one and leads it (ABSPlayerState's
 * GetGroupPart), which the menu on him needs (MenuOf).
 *
 * What the party changes on the server (IBSPartyAnswers): a creature one hero's own is there for his party's members too
 *, and a creature's kill is shared by its owner's party (combat's NoteDeath; the rule of 3 Dec 2026):
 * the members alive within UBSPartySettings::KillShareRadius share its experience equally, each counts it for his
 * quests, and its loot goes to one of them in turn.
 *
 * Fillers (piece Z, 12 Dec 2026): the leader, or a player in no party, may ask an AI player as he asks a player
 * (party.invite with that hero, or his name), and the AI player comes at once if a place is left. He follows and fights
 * for the leader (the crowd does that: IBSPartyFillers), stands in the frames behind the players, and gives his place to
 * the next player who joins. Nothing of a player's goes to him: a kill's experience is split among the players near it,
 * and the loot's turn goes round the players (MembersNear and PickLooter know no filler). What is the party's to see and
 * to fight is his too (AreTogether). UBSPartySettings::bFillByItself has the server fill the places without being asked.
 *
 * Tests: BSPartyRulesCheck plays the rules with stand-in players on any machine (six in a party, a seventh refused, the
 * leader passing, a lapse, one gone, the requests to be let in, one put out). A test server may lower the cap with
 * -ini:Game:[/Script/BrokenSky.BSPartySettings]:MostMembersForTests=<2 to 5>. BSPartyDo asks as the interface does, and
 * BSPartyExpect reads what this client was sent.
 */
UCLASS()
class BROKENSKY_API UBSPartySubsystem : public UTickableWorldSubsystem, public IBSPartyAnswers
{
	GENERATED_BODY()

public:
	static UBSPartySubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---------------------------------------------------------------- IBSPartyAnswers: the server's parties

	virtual bool AreTogether(const AActor* A, const AActor* B) const override;
	virtual void MembersNear(const AActor* Of, const FVector& Where, float Radius, TArray<AActor*>& OutHeroes) const override;
	virtual bool IsFiller(const AActor* Hero) const override;
	virtual int32 PickLooter(const AActor* Of, const TArray<AActor*>& Takers) override;

	// ---------------------------------------------------------------- a client joined to a server

	/** Its own party as the server last sent it; null when it is in none. */
	static const FBSNetPartyState* LocalParty(const UWorld* World);

	/** Ask the server to invite that hero (another player's: the target), or the hero of that name. */
	void SendInvite(AActor* Hero, const FString& Name);

	/** Ask the leader who plays that hero, or the hero of that name, to let him into his group. */
	void SendJoin(AActor* Hero, const FString& Name);

	/** The leader puts this member (of LocalParty) out of the group. */
	void SendRemove(const FBSNetPartyMember& Member);

	/** What waits for this player's answer, invites and requests to be let in alike, the oldest first; what he has answered
	 *  is no longer among them (unless the server could not take the answer: then it is back). */
	TArray<FBSNetPartyCall> GetCalls() const;

	/** Answer the one of that number (false: it waits no longer, and nothing was sent). */
	bool SendAnswer(int32 CallNumber, bool bAccept);

	/** Answer the invite that waits here, typed as /accept or /decline (false: none waits, and nothing was sent). A request
	 *  to be let in is answered by its number alone: a window names the one it shows. */
	bool SendAnswer(bool bAccept);

	/** What a menu on that hero may offer this player. */
	static FBSPartyMenu MenuOf(const UWorld* World, const AActor* Hero);

	/** ... and on that member of his own group (his frame), wherever he is. */
	static FBSPartyMenu MenuOf(const UWorld* World, const FBSNetPartyMember& Member);

	/** Does this player lead his group? */
	static bool LeadsHere(const UWorld* World);

	/** Is this member the player here himself? */
	static bool IsSelf(const UWorld* World, const FBSNetPartyMember& Member);

	/** Where that member's hero stands: his body's place when this window has it, else the server's last word. False while
	 *  he has no hero in the world. */
	static bool WhereIs(const FBSNetPartyMember& Member, FVector& OutPlace);

	/** Ask the server to let him leave his party. */
	void SendLeave();

	/** An invite waits here for his answer (from GetInviteFrom). */
	bool HasInviteWaiting() const { return !GetInviteFrom().IsEmpty(); }
	FString GetInviteFrom() const;

	// ---------------------------------------------------------------- the server

	/** Its party of this player (his controller or his hero) in one line, for the log and the tests. */
	FString Describe(const AActor* Of) const;

private:
	struct FPlayer
	{
		TWeakObjectPtr<APlayerController> Controller;
		/** His hero's name as it was last seen (still known once he is gone, for the news of it). */
		FString Name;
	};

	static void RegisterOnce();

	void HandleInvite(APlayerController* From, APawn* Hero, const FBSNetArgs& Args);
	void HandleJoin(APlayerController* From, APawn* Hero, const FBSNetArgs& Args);
	void HandleRemove(APlayerController* From, APawn* Hero, const FBSNetArgs& Args);
	/** The book goes by the settings as they are now (a test server's may differ from the rules). */
	void TakeSettings();
	/** Every player's state says what part he has in a party, for the others' menus. */
	void TellParts();
	/** A member's frame as it is now: who he is, his numbers and his place. */
	FBSNetPartyMember FrameOf(FBSPartyBook::FKey Key) const;

	/** A filler's key in the book is below 0: the crowd's number of him, turned round. */
	static FBSPartyBook::FKey FillerKey(int32 Filler) { return -static_cast<FBSPartyBook::FKey>(Filler) - 1; }
	static int32 FillerOf(FBSPartyBook::FKey Key) { return Key < 0 ? static_cast<int32>(-(Key + 1)) : INDEX_NONE; }
	/** The fillers who are no longer there are out; a party's free places are filled where the settings say so; and the
	 *  crowd is told who fills which party now. */
	void SettleFillers();
	/** The crowd is told of every party that has fillers. */
	void TellCrowd();
	/** A filler the book just took: the crowd has him join at once, before anybody is told of him. False: he could not,
	 *  and is out of the book again. */
	bool JoinsAtOnce(int32 Filler);
	void HandleAnswer(APlayerController* From, APawn* Hero, const FBSNetArgs& Args);
	void HandleLeave(APlayerController* From, APawn* Hero, const FBSNetArgs& Args);
	void HandleKillShared(const FBSKillShare& Share);

	/** This player's hero has this name: if one of that name left a moment ago, a "no" to him goes on (the book's Carry). */
	void NameIs(FBSPartyBook::FKey Key, const FString& Name);

	/** His key in the book (made the first time he is seen), or 0 for none. */
	FBSPartyBook::FKey KeyOf(const APlayerController* Controller);
	/** The key of the player of this controller or hero, if the book knows him (0 if not). */
	FBSPartyBook::FKey FindKey(const AActor* Of) const;
	APlayerController* ControllerOf(FBSPartyBook::FKey Key) const;
	FString NameOf(FBSPartyBook::FKey Key) const;
	static FString HeroName(const APlayerController* Controller);
	/** The player whose hero this body is, here. */
	APlayerController* PlayerOfHero(const AActor* Hero) const;
	/** The player whose hero has this name (letters' case aside). */
	APlayerController* PlayerNamed(const FString& Name) const;

	bool TakeCredit(const APlayerController* From);
	void Refuse(APlayerController* To, const APawn* Hero, EBSPartyAsk Ask, int32 Number, EBSPartyRefusal Why, FBSPartyBook::FKey About = 0);
	/** Each told his news. What is told to Asker in answer to his request carries its Number. */
	void Tell(const TArray<FBSPartyBook::FNews>& News, FBSPartyBook::FKey Asker = 0, int32 Number = 0);
	/** Before a request is judged: players who have left are out, and invites whose time is up lapse. */
	void Settle();
	void ForgetGone();
	void SendFrames();
	void ClientHeard(EBSPartyNews What, const FString& About, int32 Number);
	/** The server refused his answer (request Number). What it named is no longer his to answer, and goes with the server's
	 *  next word; unless the answer was only too fast: then it waits for him again at once. */
	void ClientAnswerRefused(EBSPartyRefusal Why, int32 Number);

	/** A client's request about somebody: by his body (or his player's state) if it is given, else by his name. */
	void SendAbout(const FName& Kind, AActor* Who, const FString& Name);

	FBSPartyBook Book;
	TMap<FBSPartyBook::FKey, FPlayer> Players;
	FBSPartyBook::FKey NextKey = 1;
	struct FCredit
	{
		double Credit = -1.0;
		double At = 0.0;
	};
	TMap<FBSPartyBook::FKey, FCredit> Credits;
	/** The heroes whose players left a moment ago: their keys, and when they left. */
	TMap<FString, TPair<FBSPartyBook::FKey, double>> Left;
	double FramesAt = -1.0;
	/** The states that say "a member" or "the leader" now: each is set back when it is no longer so. */
	TArray<TWeakObjectPtr<ABSPlayerState>> Marked;
	/** The crowd was last told of at least one party with fillers. */
	bool bFillersTold = false;
	/** Since when no player came to each party or left it (by its number; only where the server fills the places by
	 *  itself), with the party's own count of such changes. */
	TMap<int32, TPair<int32, double>> FillClock;
	bool bKillsBound = false;

	// a client
	int32 RequestNumber = 0;
	/** What he has answered, by the number of the invite or the request to be let in: the request that carried the answer,
	 *  and when it went. */
	struct FAnswered
	{
		int32 Request = 0;
		double At = 0.0;
		/** The server has said its word on the answer: only its next word of what waits is still to come. */
		bool bHeard = false;
	};
	TMap<int32, FAnswered> AnswersGiven;
	/** He has answered that one, and the server may still be at it. */
	bool IsAnswered(int32 CallNumber) const;
};
