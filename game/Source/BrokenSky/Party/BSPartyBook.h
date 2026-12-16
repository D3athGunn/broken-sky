#pragma once

#include "CoreMinimal.h"
#include "BSPartyQuestion.h"

/** Why the server refused a party request: the refusal's number, and its word in the counts (party.refused_<word>). */
enum class EBSPartyRefusal : int32
{
	None = 0,
	/** He has no hero on the server. */
	NoHero,
	/** Not exactly what the request carries. */
	Form,
	/** Over his party requests' credit (UBSPartySettings). */
	Fast,
	/** Nobody of that name is here, or that body is no player's hero. */
	NoSuchHero,
	/** He asked himself. */
	Self,
	/** He is in a party he does not lead. */
	NotLeader,
	/** The party has as many as it may (FBSPartyRules::MostMembers). */
	Full,
	/** The one asked is in a party already. */
	InParty,
	/** The one asked has an invite waiting already. */
	Waiting,
	/** An answer with no invite waiting for him. */
	NoInvite,
	/** He is in a party already, and so cannot join another. */
	Busy,
	/** The one who asked no longer leads a party he may ask into. */
	Gone,
	/** He leaves no party. */
	NoParty,
	/** The one asked to let him in leads no party. */
	LeadsNone,
	/** The one asked said no to him a moment ago, or put him out (AgainSeconds). */
	TooSoon,
	/** The one he would put out is not of his party. */
	NotMember,
	Last = NotMember,
};

/** Which request a refusal answers (its number in the refusal). */
enum class EBSPartyAsk : int32
{
	Invite = 1,
	Answer,
	Leave,
	/** To be let into another's party. */
	Join,
	/** The leader puts a member out. */
	Remove,
	Last = Remove,
};

/** What a player is told of a party (the news's number), and about whom. */
enum class EBSPartyNews : int32
{
	None = 0,
	/** To the one asked: About asks him into a party. */
	Invited,
	/** To the leader: his invite went to About. */
	InviteSent,
	/** To each member: About joined. */
	Joined,
	/** To him: he joined About's party. */
	YouJoined,
	/** To each member: About left. */
	Left,
	/** To him: he left. */
	YouLeft,
	/** To each member: About leads now. */
	Leads,
	/** To him: he leads now. */
	YouLead,
	/** To the last one: the party is no more (About left it). */
	Ended,
	/** To the leader: About declined. */
	Declined,
	/** To the leader: his invite to About lapsed (or About is gone). */
	Lapsed,
	/** To the one asked: About's invite lapsed (or About is gone). */
	InviteLapsed,
	/** To the one asked: he declined About's invite (the server took his no). */
	YouDeclined,
	/** To the leader: About asks to be let into his party. */
	Asked,
	/** To him: his request to be let in went to About. */
	AskSent,
	/** To him: About, the leader, said no. */
	AskDeclined,
	/** To him: his request to About lapsed (its time, the leader gone or no longer leading, the party full). */
	AskLapsed,
	/** To the leader: he said no to About (the server took it). */
	YouDeclinedAsk,
	/** To each member: the leader put About out. */
	Removed,
	/** To him: About, the leader, put him out. */
	YouRemoved,
	/** To the leader: About's request to be let in no longer waits for him, unanswered (its time, the party full, About gone
	 *  or in another's). */
	TheirAskLapsed,
	Last = TheirAskLapsed,
};

/** What every player may know of another's party (it stands in his player's state): so that a menu can offer the right thing. */
enum class EBSPartyPart : uint8
{
	None = 0,
	Member,
	Leader,
	/** He leads AI players only (said in his state alone; in the book he is a Leader): he may be asked to let one in, and may
	 *  himself be invited, and leaves them behind. */
	LeadsFillers,
};

/** The words of the counts and the log. */
struct BROKENSKY_API FBSPartyWords
{
	static const TCHAR* Refusal(EBSPartyRefusal Why);
	static const TCHAR* News(EBSPartyNews What);
};

/**
 * The parties' rules, apart from the players and the network (Party/BSPartySubsystem.h plays them for the players of
 * its world): so that a check can play them with any number of players (BSPartyRulesCheck).
 *
 * A party has two to MostOnline members, in the order they joined; the first leads. Only a player in no party, or
 * the leader of his, may invite; one invite at a time waits for a player; it lapses after a while. The first accepted
 * invite of a player in no party makes a party of the two. A player who leaves, or is gone, is out of it; the next
 * leads when the leader goes; a party of one is no more.
 *
 * A player in no party may ask a leader to let him in: one request of his waits at a time (asking
 * another leader withdraws it), a few at a time for a leader, as long as an invite. It goes when the one asked leads no
 * longer. Two who ask each other, whichever way, are together at once. The leader may put any member out, an AI player
 * too. After a no, or after he was put out, a player cannot ask the same one again for a moment (AgainSeconds), so that
 * nobody fills another's screen with questions.
 *
 * Fillers (piece Z, 12 Dec 2026): an AI player may take a place that is left, when the leader (or a player in no
 * party) asks for one. He is nobody's equal: he never leads, has no turn at the loot and no say; he leaves when a player
 * joins a party that is full with him, and no refusal ever names his place ("full" means full of players). Players with
 * nobody but fillers beside them may still be asked into another's party, and leave the fillers behind. A party whose
 * last player goes is no more; one player and a filler are still a party.
 */
struct BROKENSKY_API FBSPartyBook
{
	using FKey = int64;

	struct FParty
	{
		int32 Id = 0;
		/** The players, in the order they joined: the first leads. */
		TArray<FKey> Members;
		/** The AI players who fill places, in the order they came. */
		TArray<FKey> Fillers;
		int32 LootTurn = 0;
		/** One more with each player who comes or goes (a filler changes nothing here). */
		int32 Changes = 0;

		int32 Num() const { return Members.Num() + Fillers.Num(); }
	};

	/** One who asks and one who is to answer: an invite into From's party, or From's request to be let into To's. */
	struct FInvite
	{
		FKey From = 0;
		FKey To = 0;
		double At = 0.0;
		/** Its own number, given when it is asked: an answer names it, so a late answer never takes another invite. */
		int32 Id = 0;
		/** From asks to be let in (else he invites). */
		bool bJoin = false;
	};

	/** One player told one thing. */
	struct FNews
	{
		FKey To = 0;
		EBSPartyNews What = EBSPartyNews::None;
		FKey About = 0;
		/** Invited, Asked: the invite's or the request's number, for his answer to name. */
		int32 Invite = 0;
	};

	/** At most this many in a party (a test may lower it; never above the rule). */
	int32 Most = FBSPartyRules::MostOnline;

	/** For so long after a no, after he was put out, or after he took a question back, one cannot ask the same one again. */
	double AgainSeconds = 0.0;

	/** At most so many requests to be let in wait for one leader. */
	static constexpr int32 MostAsks = 5;

	const TArray<FParty>& GetParties() const { return Parties; }
	const TArray<FInvite>& GetInvites() const { return Invites; }

	/** His party, or null (a player's: a filler is no member). */
	const FParty* PartyOf(FKey Who) const;

	/** The party he is in as a member or as a filler, or null. */
	const FParty* PartyWith(FKey Who) const;

	/** Are the two of one party (its fillers too)? */
	bool AreTogether(FKey A, FKey B) const;

	/** From asks To into his party (None: asked, and News has who is told; or both are in it already, where To had asked
	 *  him first). */
	EBSPartyRefusal Invite(FKey From, FKey To, double Now, TArray<FNews>& OutNews);

	/** From asks To to let him into the party he leads (None: as Invite). */
	EBSPartyRefusal Join(FKey From, FKey To, double Now, TArray<FNews>& OutNews);

	/** Who answers the invite, or the request to be let in, that waits for him: the one numbered InviteId.
	 *  An answer that names another's is refused (no_invite), and the one that waits still waits. */
	EBSPartyRefusal Answer(FKey Who, bool bAccept, TArray<FNews>& OutNews, int32 InviteId, double Now = 0.0);

	/** Who leaves his party. */
	EBSPartyRefusal Leave(FKey Who, TArray<FNews>& OutNews);

	/** The leader puts Who, a member or a filler, out of his party. */
	EBSPartyRefusal PutOut(FKey Leader, FKey Who, double Now, TArray<FNews>& OutNews);

	/** May From put a question to To now (no "no" of his, or of From's own doing, is too fresh)? As of the latest Now. */
	bool MayAsk(FKey From, FKey To) const { return !IsTooSoon(From, To, Clock); }

	/** Who was gone is back under another key: a "no" to him or of his goes on. */
	void Carry(FKey Was, FKey Is);

	/** None, a member of a party, or the one who leads it (a filler: a member). */
	EBSPartyPart PartOf(FKey Who) const;

	/** What waits for his answer, the oldest first. */
	TArray<FInvite> WaitingFor(FKey Who) const;

	/** The leader (or one in no party) takes this filler into his party: None, or why not (Full: no place is left).
	 *  A player's key is above 0 and a filler's below it: anything else is NoSuchHero, so that no filler ever leads. */
	EBSPartyRefusal AddFiller(FKey Leader, FKey Filler, TArray<FNews>& OutNews);

	/** The filler is out of the party he is in (he left the realm, or his part is shut; bPutOut: the leader put him out). */
	void RemoveFiller(FKey Filler, TArray<FNews>& OutNews, bool bPutOut = false);

	/** Who is gone (his player left the server): out of his party, and the invites from and to him dropped. (A "no" to him
	 *  is kept for its time: he may come back, Carry.) */
	void Gone(FKey Who, TArray<FNews>& OutNews);

	/** The invites that have waited Seconds by Now lapse. */
	void Lapse(double Now, double Seconds, TArray<FNews>& OutNews);

	/** Whose turn it is for a kill's loot among Eligible (Who's party's members who share it): the first of them in the
	 *  party's order from its turn on; the turn then goes to the member after him. Not in a party: Eligible's first. */
	FKey PickLooter(FKey Who, const TArray<FKey>& Eligible);

	/** The rules played with stand-in players: true if each step did as the rules say, else OutWhy says which did not. */
	static bool SelfCheck(FString& OutWhy);

private:
	/** A no, one put out, or a question its asker took back: From cannot ask To again for a moment. */
	struct FNo
	{
		FKey From = 0;
		FKey To = 0;
		double At = 0.0;
	};

	/** How a player goes out of a party. */
	enum class EOut : uint8
	{
		/** By his own word. */
		Leaves,
		/** His player left the server: he is told nothing. */
		Gone,
		/** He goes into another party, and leaves only fillers behind: told of the other one alone. */
		Moves,
		/** The leader put him out. */
		PutOut,
	};

	int32 FindParty(FKey Who) const;
	void Remove(int32 PartyIndex, FKey Who, EOut How, TArray<FNews>& OutNews);
	void DropInvites(FKey Who, TArray<FNews>& OutNews);
	/** Who comes into the party Leader leads, or makes one with him: None, or why not (Busy: he is in another's; Gone:
	 *  Leader may take nobody in; Full). */
	EBSPartyRefusal Admit(FKey Leader, FKey Who, TArray<FNews>& OutNews);
	/** The invites and the requests that nobody can say yes to any more: gone, and those they concern are told. */
	void DropStale(TArray<FNews>& OutNews);
	void SayNo(FKey From, FKey To, double Now);
	bool IsTooSoon(FKey From, FKey To, double Now) const;
	/** The asker's own doing ended this question before it was answered (he asked another, joined one, left his own, went away):
	 *  it is gone, and he cannot put it to the same one again at once. Else he could open and close another's window as he
	 *  likes. */
	void Withdraw(int32 InviteIndex);
	/** A request to be let in ends unanswered: the leader is told, and the asker if he is to be. */
	static void TellAskEnds(const FInvite& Request, bool bTellAsker, TArray<FNews>& OutNews);
	int32 Ask(FKey From, FKey To, bool bJoin, double Now);
	/** The rules of the fillers, played as SelfCheck plays the rest: what did not hold is added to OutWrong. */
	static void CheckFillers(TArray<FString>& OutWrong);
	/** ... and those of the requests to be let in, and of putting one out. */
	static void CheckAsks(TArray<FString>& OutWrong);

	TArray<FParty> Parties;
	TArray<FInvite> Invites;
	TArray<FNo> Noes;
	/** The latest Now this was told. */
	double Clock = 0.0;
	int32 NextId = 1;
	int32 NextInviteId = 1;
};
