#include "BSPartyBook.h"

const TCHAR* FBSPartyWords::Refusal(EBSPartyRefusal Why)
{
	switch (Why)
	{
	case EBSPartyRefusal::None: return TEXT("none");
	case EBSPartyRefusal::NoHero: return TEXT("no_hero");
	case EBSPartyRefusal::Form: return TEXT("form");
	case EBSPartyRefusal::Fast: return TEXT("fast");
	case EBSPartyRefusal::NoSuchHero: return TEXT("no_such_hero");
	case EBSPartyRefusal::Self: return TEXT("self");
	case EBSPartyRefusal::NotLeader: return TEXT("not_leader");
	case EBSPartyRefusal::Full: return TEXT("full");
	case EBSPartyRefusal::InParty: return TEXT("in_party");
	case EBSPartyRefusal::Waiting: return TEXT("waiting");
	case EBSPartyRefusal::NoInvite: return TEXT("no_invite");
	case EBSPartyRefusal::Busy: return TEXT("busy");
	case EBSPartyRefusal::Gone: return TEXT("gone");
	case EBSPartyRefusal::NoParty: return TEXT("no_party");
	case EBSPartyRefusal::LeadsNone: return TEXT("leads_none");
	case EBSPartyRefusal::TooSoon: return TEXT("too_soon");
	case EBSPartyRefusal::NotMember: return TEXT("not_member");
	default: return TEXT("unknown");
	}
}

const TCHAR* FBSPartyWords::News(EBSPartyNews What)
{
	switch (What)
	{
	case EBSPartyNews::Invited: return TEXT("invited");
	case EBSPartyNews::InviteSent: return TEXT("invite_sent");
	case EBSPartyNews::Joined: return TEXT("joined");
	case EBSPartyNews::YouJoined: return TEXT("you_joined");
	case EBSPartyNews::Left: return TEXT("left");
	case EBSPartyNews::YouLeft: return TEXT("you_left");
	case EBSPartyNews::Leads: return TEXT("leads");
	case EBSPartyNews::YouLead: return TEXT("you_lead");
	case EBSPartyNews::Ended: return TEXT("ended");
	case EBSPartyNews::Declined: return TEXT("declined");
	case EBSPartyNews::Lapsed: return TEXT("lapsed");
	case EBSPartyNews::InviteLapsed: return TEXT("invite_lapsed");
	case EBSPartyNews::YouDeclined: return TEXT("you_declined");
	case EBSPartyNews::Asked: return TEXT("asked");
	case EBSPartyNews::AskSent: return TEXT("ask_sent");
	case EBSPartyNews::AskDeclined: return TEXT("ask_declined");
	case EBSPartyNews::AskLapsed: return TEXT("ask_lapsed");
	case EBSPartyNews::YouDeclinedAsk: return TEXT("you_declined_ask");
	case EBSPartyNews::Removed: return TEXT("removed");
	case EBSPartyNews::YouRemoved: return TEXT("you_removed");
	case EBSPartyNews::TheirAskLapsed: return TEXT("their_ask_lapsed");
	default: return TEXT("none");
	}
}

int32 FBSPartyBook::FindParty(FKey Who) const
{
	return Parties.IndexOfByPredicate([Who](const FParty& Party) { return Party.Members.Contains(Who); });
}

const FBSPartyBook::FParty* FBSPartyBook::PartyOf(FKey Who) const
{
	const int32 Index = FindParty(Who);
	return Parties.IsValidIndex(Index) ? &Parties[Index] : nullptr;
}

const FBSPartyBook::FParty* FBSPartyBook::PartyWith(FKey Who) const
{
	return Parties.FindByPredicate([Who](const FParty& Party) { return Party.Members.Contains(Who) || Party.Fillers.Contains(Who); });
}

bool FBSPartyBook::AreTogether(FKey A, FKey B) const
{
	const FParty* Party = A != B ? PartyWith(A) : nullptr;
	return Party && (Party->Members.Contains(B) || Party->Fillers.Contains(B));
}

EBSPartyPart FBSPartyBook::PartOf(FKey Who) const
{
	const FParty* Party = PartyWith(Who);
	return !Party ? EBSPartyPart::None : (Party->Members.Num() > 0 && Party->Members[0] == Who) ? EBSPartyPart::Leader : EBSPartyPart::Member;
}

TArray<FBSPartyBook::FInvite> FBSPartyBook::WaitingFor(FKey Who) const
{
	return Invites.FilterByPredicate([Who](const FInvite& Waiting) { return Waiting.To == Who; });
}

void FBSPartyBook::SayNo(FKey From, FKey To, double Now)
{
	Noes.RemoveAll([From, To](const FNo& Each) { return Each.From == From && Each.To == To; });
	if (AgainSeconds > 0.0)
	{
		Noes.Add({ From, To, Now });
	}
}

bool FBSPartyBook::IsTooSoon(FKey From, FKey To, double Now) const
{
	return Noes.ContainsByPredicate([this, From, To, Now](const FNo& Each) { return Each.From == From && Each.To == To && Now - Each.At < AgainSeconds; });
}

void FBSPartyBook::Carry(FKey Was, FKey Is)
{
	for (FNo& Each : Noes)
	{
		Each.From = Each.From == Was ? Is : Each.From;
		Each.To = Each.To == Was ? Is : Each.To;
	}
}

void FBSPartyBook::Withdraw(int32 InviteIndex)
{
	const FInvite Taken = Invites[InviteIndex];
	Invites.RemoveAt(InviteIndex);
	SayNo(Taken.From, Taken.To, Clock);
}

void FBSPartyBook::TellAskEnds(const FInvite& Request, bool bTellAsker, TArray<FNews>& OutNews)
{
	if (bTellAsker)
	{
		OutNews.Add({ Request.From, EBSPartyNews::AskLapsed, Request.To });
	}
	OutNews.Add({ Request.To, EBSPartyNews::TheirAskLapsed, Request.From });
}

int32 FBSPartyBook::Ask(FKey From, FKey To, bool bJoin, double Now)
{
	const int32 Id = NextInviteId;
	NextInviteId = NextInviteId >= MAX_int32 ? 1 : NextInviteId + 1;
	Invites.Add({ From, To, Now, Id, bJoin });
	return Id;
}

EBSPartyRefusal FBSPartyBook::Invite(FKey From, FKey To, double Now, TArray<FNews>& OutNews)
{
	Clock = FMath::Max(Clock, Now);
	if (From == To)
	{
		return EBSPartyRefusal::Self;
	}
	const FParty* Mine = PartyOf(From);
	if (Mine && Mine->Members[0] != From)
	{
		return EBSPartyRefusal::NotLeader;
	}
	if (Mine && Mine->Members.Num() >= Most)
	{
		return EBSPartyRefusal::Full;   // (full of players: a filler gives his place to one)
	}
	if (const FParty* His = PartyOf(To); His && (His == Mine || His->Members.Num() > 1))
	{
		return EBSPartyRefusal::InParty;   // (with nobody but fillers beside him he may still be asked)
	}
	const int32 Theirs = Invites.IndexOfByPredicate([From, To](const FInvite& Waiting) { return Waiting.From == To && Waiting.To == From; });
	if (Invites.IsValidIndex(Theirs))
	{
		// The one he asks has asked him: they are agreed. Who invites leads, but a player with no party of his own comes to
		// the one who invited him first.
		const bool bToHis = !Invites[Theirs].bJoin && !(Mine && Mine->Members.Num() > 1);
		Invites.RemoveAt(Theirs);
		return bToHis ? Admit(To, From, OutNews) : Admit(From, To, OutNews);
	}
	if (IsTooSoon(From, To, Now))
	{
		return EBSPartyRefusal::TooSoon;
	}
	// (One invite at a time waits for him; and one who has asked to be let in by him asks him nothing more until he answers.)
	if (Invites.ContainsByPredicate([From, To](const FInvite& Waiting) { return Waiting.To == To && (!Waiting.bJoin || Waiting.From == From); }))
	{
		return EBSPartyRefusal::Waiting;
	}
	const int32 Id = Ask(From, To, false, Now);
	OutNews.Add({ To, EBSPartyNews::Invited, From, Id });
	OutNews.Add({ From, EBSPartyNews::InviteSent, To });
	return EBSPartyRefusal::None;
}

EBSPartyRefusal FBSPartyBook::Join(FKey From, FKey To, double Now, TArray<FNews>& OutNews)
{
	Clock = FMath::Max(Clock, Now);
	if (From == To)
	{
		return EBSPartyRefusal::Self;
	}
	if (const FParty* Mine = PartyOf(From); Mine && Mine->Members.Num() > 1)
	{
		return EBSPartyRefusal::Busy;   // (with nobody but fillers beside him he may ask, and leaves them behind)
	}
	const int32 Theirs = Invites.IndexOfByPredicate([From, To](const FInvite& Waiting) { return Waiting.From == To && Waiting.To == From; });
	if (Invites.IsValidIndex(Theirs))
	{
		if (Invites[Theirs].bJoin)
		{
			return EBSPartyRefusal::Waiting;   // (each leads AI players only, and that one has asked to come to him: his to answer)
		}
		Invites.RemoveAt(Theirs);   // (that one has invited him already, with a party or to make one: his wish is a yes to it)
		return Admit(To, From, OutNews);
	}
	const FParty* His = PartyOf(To);
	if (!His || His->Members[0] != To)
	{
		return EBSPartyRefusal::LeadsNone;
	}
	if (His->Members.Num() >= Most)
	{
		return EBSPartyRefusal::Full;
	}
	if (IsTooSoon(From, To, Now))
	{
		return EBSPartyRefusal::TooSoon;
	}
	int32 Asks = 0;
	for (const FInvite& Waiting : Invites)
	{
		if (Waiting.From == From && Waiting.To == To)
		{
			return EBSPartyRefusal::Waiting;   // (his request, or an invite of his, waits there already)
		}
		Asks += Waiting.bJoin && Waiting.To == To ? 1 : 0;
	}
	if (Asks >= MostAsks)
	{
		return EBSPartyRefusal::Waiting;
	}
	// (One request of his at a time: asking another leader withdraws the first.)
	const int32 Earlier = Invites.IndexOfByPredicate([From](const FInvite& Waiting) { return Waiting.bJoin && Waiting.From == From; });
	if (Invites.IsValidIndex(Earlier))
	{
		TellAskEnds(Invites[Earlier], false, OutNews);
		Withdraw(Earlier);
	}
	const int32 Id = Ask(From, To, true, Now);
	OutNews.Add({ To, EBSPartyNews::Asked, From, Id });
	OutNews.Add({ From, EBSPartyNews::AskSent, To });
	return EBSPartyRefusal::None;
}

EBSPartyRefusal FBSPartyBook::Answer(FKey Who, bool bAccept, TArray<FNews>& OutNews, int32 InviteId, double Now)
{
	Clock = FMath::Max(Clock, Now);
	// (An answer to an invite that lapsed, or was replaced, while it was on its way finds none of its number; an answer
	// names one invite always, never "whichever waits".)
	const int32 Found = Invites.IndexOfByPredicate([Who, InviteId](const FInvite& Waiting) { return Waiting.To == Who && Waiting.Id == InviteId; });
	if (!Invites.IsValidIndex(Found) || InviteId <= 0)
	{
		return EBSPartyRefusal::NoInvite;
	}
	const FInvite Taken = Invites[Found];
	Invites.RemoveAt(Found);
	if (!bAccept)
	{
		SayNo(Taken.From, Who, Now);
		OutNews.Add({ Taken.From, Taken.bJoin ? EBSPartyNews::AskDeclined : EBSPartyNews::Declined, Who });
		OutNews.Add({ Who, Taken.bJoin ? EBSPartyNews::YouDeclinedAsk : EBSPartyNews::YouDeclined, Taken.From });
		return EBSPartyRefusal::None;
	}
	if (!Taken.bJoin)
	{
		return Admit(Taken.From, Who, OutNews);
	}
	// (PartOf: a leader whose party ended has his requests taken away, so this is never the first of a new party.)
	const EBSPartyRefusal Why = PartOf(Who) == EBSPartyPart::Leader ? Admit(Who, Taken.From, OutNews) : EBSPartyRefusal::NotLeader;
	if (Why != EBSPartyRefusal::None)
	{
		OutNews.Add({ Taken.From, EBSPartyNews::AskLapsed, Who });
	}
	return Why == EBSPartyRefusal::Busy ? EBSPartyRefusal::InParty : Why;
}

EBSPartyRefusal FBSPartyBook::Admit(FKey Leader, FKey Who, TArray<FNews>& OutNews)
{
	const FParty* Alone = PartyOf(Who);
	if (Alone && Alone->Members.Num() > 1)
	{
		return EBSPartyRefusal::Busy;
	}
	int32 Index = FindParty(Leader);
	if (Parties.IsValidIndex(Index) && Parties[Index].Members[0] != Leader)
	{
		return EBSPartyRefusal::Gone;
	}
	if (Parties.IsValidIndex(Index) && Parties[Index].Members.Num() >= Most)
	{
		return EBSPartyRefusal::Full;
	}
	if (Alone)
	{
		// He had only fillers beside him: they stay behind.
		Remove(FindParty(Who), Who, EOut::Moves, OutNews);
		Index = FindParty(Leader);
	}
	if (!Parties.IsValidIndex(Index))
	{
		FParty Made;
		Made.Id = NextId++;
		Made.Members.Add(Leader);
		Index = Parties.Add(Made);
	}
	FParty& Party = Parties[Index];
	while (Party.Num() >= Most && Party.Fillers.Num() > 0)
	{
		// Full with fillers: the last who came gives his place to the player.
		const FKey Leaves = Party.Fillers.Pop();
		for (const FKey Member : Party.Members)
		{
			OutNews.Add({ Member, EBSPartyNews::Left, Leaves });
		}
	}
	for (const FKey Member : Party.Members)
	{
		OutNews.Add({ Member, EBSPartyNews::Joined, Who });
	}
	Party.Members.Add(Who);
	++Party.Changes;
	OutNews.Add({ Who, EBSPartyNews::YouJoined, Leader });
	DropStale(OutNews);
	return EBSPartyRefusal::None;
}

void FBSPartyBook::DropStale(TArray<FNews>& OutNews)
{
	// Who is in a party with another player can take no invite and needs no request of his own; who leads none, or a full
	// one, can let nobody in; and a member who does not lead has nothing to invite to.
	auto WithOthers = [this](FKey Who) { const FParty* Party = PartyOf(Who); return Party && Party->Members.Num() > 1; };
	auto IsFull = [this](FKey Leader) { const FParty* Party = PartyOf(Leader); return Party && Party->Members.Num() >= Most; };
	for (int32 Index = Invites.Num() - 1; Index >= 0; --Index)
	{
		const FInvite Waiting = Invites[Index];
		const bool bHeJoined = PartOf(Waiting.From) == EBSPartyPart::Member;
		if (!Waiting.bJoin && (bHeJoined || WithOthers(Waiting.To) || IsFull(Waiting.From)))
		{
			OutNews.Add({ Waiting.From, EBSPartyNews::Lapsed, Waiting.To });
			OutNews.Add({ Waiting.To, EBSPartyNews::InviteLapsed, Waiting.From });
			if (bHeJoined)
			{
				Withdraw(Index);
			}
			else
			{
				Invites.RemoveAt(Index);
			}
		}
		else if (Waiting.bJoin && WithOthers(Waiting.From))
		{
			TellAskEnds(Waiting, false, OutNews);   // (he is in one: nothing to tell him)
			Withdraw(Index);
		}
		else if (Waiting.bJoin && (PartOf(Waiting.To) != EBSPartyPart::Leader || IsFull(Waiting.To)))
		{
			TellAskEnds(Waiting, true, OutNews);
			Invites.RemoveAt(Index);
		}
	}
}

EBSPartyRefusal FBSPartyBook::Leave(FKey Who, TArray<FNews>& OutNews)
{
	const int32 Index = FindParty(Who);
	if (!Parties.IsValidIndex(Index))
	{
		return EBSPartyRefusal::NoParty;
	}
	Remove(Index, Who, EOut::Leaves, OutNews);
	return EBSPartyRefusal::None;
}

EBSPartyRefusal FBSPartyBook::PutOut(FKey Leader, FKey Who, double Now, TArray<FNews>& OutNews)
{
	Clock = FMath::Max(Clock, Now);
	const int32 Index = FindParty(Leader);
	if (!Parties.IsValidIndex(Index))
	{
		return EBSPartyRefusal::NoParty;
	}
	if (Parties[Index].Members[0] != Leader)
	{
		return EBSPartyRefusal::NotLeader;
	}
	if (Who == Leader)
	{
		return EBSPartyRefusal::Self;
	}
	if (Parties[Index].Fillers.Contains(Who))
	{
		SayNo(Who, Leader, Now);   // (the server does not put the same AI player back by itself; the leader may ask him at once)
		RemoveFiller(Who, OutNews, true);
		return EBSPartyRefusal::None;
	}
	if (!Parties[Index].Members.Contains(Who))
	{
		return EBSPartyRefusal::NotMember;
	}
	SayNo(Who, Leader, Now);
	Remove(Index, Who, EOut::PutOut, OutNews);
	return EBSPartyRefusal::None;
}

EBSPartyRefusal FBSPartyBook::AddFiller(FKey Leader, FKey Filler, TArray<FNews>& OutNews)
{
	if (Leader <= 0 || Filler >= 0)
	{
		return EBSPartyRefusal::NoSuchHero;
	}
	int32 Index = FindParty(Leader);
	if (Parties.IsValidIndex(Index) && Parties[Index].Members[0] != Leader)
	{
		return EBSPartyRefusal::NotLeader;
	}
	if (PartyWith(Filler))
	{
		return EBSPartyRefusal::InParty;
	}
	if (Most < 2 || (Parties.IsValidIndex(Index) && Parties[Index].Num() >= Most))
	{
		return EBSPartyRefusal::Full;
	}
	if (!Parties.IsValidIndex(Index))
	{
		FParty Made;
		Made.Id = NextId++;
		Made.Members.Add(Leader);
		Index = Parties.Add(Made);
	}
	FParty& Party = Parties[Index];
	Party.Fillers.Add(Filler);
	for (const FKey Member : Party.Members)
	{
		OutNews.Add({ Member, EBSPartyNews::Joined, Filler });
	}
	return EBSPartyRefusal::None;
}

void FBSPartyBook::RemoveFiller(FKey Filler, TArray<FNews>& OutNews, bool bPutOut)
{
	const int32 Index = Parties.IndexOfByPredicate([Filler](const FParty& Party) { return Party.Fillers.Contains(Filler); });
	if (!Parties.IsValidIndex(Index))
	{
		return;
	}
	FParty& Party = Parties[Index];
	Party.Fillers.Remove(Filler);
	const bool bEnds = Party.Num() <= 1;
	for (const FKey Member : Party.Members)
	{
		OutNews.Add({ Member, bEnds ? EBSPartyNews::Ended : bPutOut ? EBSPartyNews::Removed : EBSPartyNews::Left, Filler });
	}
	if (bEnds)
	{
		Parties.RemoveAt(Index);
		DropStale(OutNews);
	}
}

void FBSPartyBook::Gone(FKey Who, TArray<FNews>& OutNews)
{
	const int32 Index = FindParty(Who);
	if (Parties.IsValidIndex(Index))
	{
		Remove(Index, Who, EOut::Gone, OutNews);
	}
	DropInvites(Who, OutNews);
}

void FBSPartyBook::Remove(int32 PartyIndex, FKey Who, EOut How, TArray<FNews>& OutNews)
{
	FParty& Party = Parties[PartyIndex];
	const FKey LedBy = Party.Members[0];
	const bool bTellHim = How == EOut::Leaves || How == EOut::PutOut;
	const int32 At = Party.Members.Find(Who);
	Party.Members.RemoveAt(At);
	++Party.Changes;
	// The loot's turn stays with the member who was next: one who leaves before him moves him up a place, and when the
	// one whose turn it was leaves, it is the turn of the one after him.
	if (At < Party.LootTurn)
	{
		--Party.LootTurn;
	}
	if (Party.LootTurn >= Party.Members.Num())
	{
		Party.LootTurn = 0;
	}
	if (bTellHim)
	{
		OutNews.Add({ Who, How == EOut::PutOut ? EBSPartyNews::YouRemoved : EBSPartyNews::YouLeft, How == EOut::PutOut ? LedBy : Who });
	}
	// What he asked as its leader or before he joined is no longer his to ask.
	for (int32 Index = Invites.Num() - 1; Index >= 0; --Index)
	{
		if (Invites[Index].From == Who && !Invites[Index].bJoin)
		{
			OutNews.Add({ Invites[Index].To, EBSPartyNews::InviteLapsed, Who });
			if (bTellHim)
			{
				OutNews.Add({ Who, EBSPartyNews::Lapsed, Invites[Index].To });
			}
			Withdraw(Index);
		}
	}
	if (Party.Members.Num() == 0 || Party.Num() <= 1)
	{
		// (No player is left, or one with no filler beside him. Fillers are told nothing: they go their own ways.)
		if (Party.Members.Num() == 1)
		{
			OutNews.Add({ Party.Members[0], EBSPartyNews::Ended, Who });
		}
		Parties.RemoveAt(PartyIndex);
		DropStale(OutNews);
		return;
	}
	for (const FKey Member : Party.Members)
	{
		OutNews.Add({ Member, How == EOut::PutOut ? EBSPartyNews::Removed : EBSPartyNews::Left, Who });
	}
	if (At == 0)
	{
		const FKey Leader = Party.Members[0];
		for (const FKey Member : Party.Members)
		{
			OutNews.Add({ Member, Member == Leader ? EBSPartyNews::YouLead : EBSPartyNews::Leads, Leader });
		}
	}
	DropStale(OutNews);
}

void FBSPartyBook::DropInvites(FKey Who, TArray<FNews>& OutNews)
{
	for (int32 Index = Invites.Num() - 1; Index >= 0; --Index)
	{
		const FInvite Waiting = Invites[Index];
		if (Waiting.To == Who)
		{
			OutNews.Add({ Waiting.From, Waiting.bJoin ? EBSPartyNews::AskLapsed : EBSPartyNews::Lapsed, Who });
			Invites.RemoveAt(Index);
		}
		else if (Waiting.From == Who)
		{
			OutNews.Add({ Waiting.To, Waiting.bJoin ? EBSPartyNews::TheirAskLapsed : EBSPartyNews::InviteLapsed, Who });
			Withdraw(Index);   // (he may be back in a moment: the same question waits its time)
		}
	}
}

void FBSPartyBook::Lapse(double Now, double Seconds, TArray<FNews>& OutNews)
{
	Clock = FMath::Max(Clock, Now);
	for (int32 Index = Invites.Num() - 1; Index >= 0; --Index)
	{
		const FInvite& Waiting = Invites[Index];
		if (Now - Waiting.At >= Seconds)
		{
			if (Waiting.bJoin)
			{
				TellAskEnds(Waiting, true, OutNews);
			}
			else
			{
				OutNews.Add({ Waiting.From, EBSPartyNews::Lapsed, Waiting.To });
				OutNews.Add({ Waiting.To, EBSPartyNews::InviteLapsed, Waiting.From });
			}
			Invites.RemoveAt(Index);
		}
	}
	Noes.RemoveAll([this, Now](const FNo& Each) { return Now - Each.At >= AgainSeconds; });
}

FBSPartyBook::FKey FBSPartyBook::PickLooter(FKey Who, const TArray<FKey>& Eligible)
{
	const int32 Index = FindParty(Who);
	if (!Parties.IsValidIndex(Index) || Eligible.Num() == 0)
	{
		return Eligible.Num() > 0 ? Eligible[0] : Who;
	}
	// The turn goes round the whole party in its order, so a member who was not there for one kill is not passed over
	// for the next: the first of those who share it, from the turn on, takes it, and the turn goes to the one after him.
	FParty& Party = Parties[Index];
	const int32 Count = Party.Members.Num();
	for (int32 Step = 0; Step < Count; ++Step)
	{
		const int32 At = (FMath::Max(Party.LootTurn, 0) + Step) % Count;
		if (Eligible.Contains(Party.Members[At]))
		{
			Party.LootTurn = (At + 1) % Count;
			return Party.Members[At];
		}
	}
	return Eligible[0];
}

bool FBSPartyBook::SelfCheck(FString& OutWhy)
{
	TArray<FString> Wrong;
	TArray<FNews> News;
	auto Expect = [&Wrong](bool bHolds, const TCHAR* What)
	{
		if (!bHolds)
		{
			Wrong.Add(What);
		}
	};
	auto Told = [&News](FKey To, EBSPartyNews What, FKey About)
	{
		return News.ContainsByPredicate([To, What, About](const FNews& Each) { return Each.To == To && Each.What == What && Each.About == About; });
	};
	// The number of the invite that waits for one (0: none), as the news of it told him.
	auto IdOf = [](const FBSPartyBook& Book, FKey To)
	{
		const FInvite* Waiting = Book.GetInvites().FindByPredicate([To](const FInvite& Each) { return Each.To == To; });
		return Waiting ? Waiting->Id : 0;
	};
	auto Members = [](const FBSPartyBook& Book, FKey Who)
	{
		const FParty* Party = Book.PartyOf(Who);
		return Party ? Party->Members : TArray<FKey>();
	};

	// A party of six, its leader first; a seventh is refused; nobody but its leader asks; one invite waits at a time.
	FBSPartyBook Book;
	Expect(Book.Invite(1, 1, 0.0, News) == EBSPartyRefusal::Self, TEXT("asking himself is refused (self)"));
	Expect(Book.Answer(2, true, News, IdOf(Book, 2)) == EBSPartyRefusal::NoInvite, TEXT("an answer with no invite is refused (no_invite)"));
	Expect(Book.Leave(2, News) == EBSPartyRefusal::NoParty, TEXT("leaving no party is refused (no_party)"));
	News.Reset();
	Expect(Book.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Told(2, EBSPartyNews::Invited, 1) && Told(1, EBSPartyNews::InviteSent, 2),
		TEXT("an invite is asked, and both are told"));
	Expect(Book.Invite(3, 2, 0.0, News) == EBSPartyRefusal::Waiting, TEXT("a second invite to one who has one waiting is refused (waiting)"));
	Expect(Book.GetParties().Num() == 0, TEXT("no party before the first answer"));
	News.Reset();
	Expect(Book.Answer(2, true, News, IdOf(Book, 2)) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2 }) && Told(1, EBSPartyNews::Joined, 2)
		&& Told(2, EBSPartyNews::YouJoined, 1), TEXT("the first yes makes a party of the two, its asker leading"));
	Expect(Book.AreTogether(1, 2) && Book.AreTogether(2, 1) && !Book.AreTogether(1, 1) && !Book.AreTogether(1, 3), TEXT("together: the two, and no other"));
	Expect(Book.Invite(2, 3, 0.0, News) == EBSPartyRefusal::NotLeader, TEXT("a member who does not lead cannot ask (not_leader)"));
	Expect(Book.Invite(1, 2, 0.0, News) == EBSPartyRefusal::InParty, TEXT("one in a party already cannot be asked (in_party)"));
	for (FKey Next = 3; Next <= 6; ++Next)
	{
		News.Reset();
		Expect(Book.Invite(1, Next, 0.0, News) == EBSPartyRefusal::None && Book.Answer(Next, true, News, IdOf(Book, Next)) == EBSPartyRefusal::None, TEXT("the third to sixth join"));
	}
	Expect(Members(Book, 1) == TArray<FKey>({ 1, 2, 3, 4, 5, 6 }) && Book.Most == FBSPartyRules::MostOnline && FBSPartyRules::MostOnline == 6,
		TEXT("six in the party, in the order they joined"));
	Expect(Book.Invite(1, 7, 0.0, News) == EBSPartyRefusal::Full && Book.Join(7, 1, 0.0, News) == EBSPartyRefusal::Full, TEXT("a seventh is refused, asked or asking (full)"));
	Expect(Book.Invite(7, 1, 0.0, News) == EBSPartyRefusal::InParty, TEXT("one outside cannot ask a member in (in_party)"));
	Expect(Book.Leave(6, News) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2, 3, 4, 5 }), TEXT("the sixth leaves"));
	// Loot in turn, round the whole party: one who was not there is not passed over for the next kill.
	Expect(Book.PickLooter(3, { 1, 2, 3, 4, 5 }) == 1 && Book.PickLooter(1, { 2, 3 }) == 2 && Book.PickLooter(2, { 1, 3 }) == 3
		&& Book.PickLooter(5, { 1, 5 }) == 5 && Book.PickLooter(4, { 4 }) == 4 && Book.PickLooter(1, { 1, 2 }) == 1
		&& Book.PickLooter(6, { 6 }) == 6, TEXT("the loot's turn goes round the party in its order"));
	// The leader leaves: the next leads; each is told.
	News.Reset();
	Expect(Book.Leave(1, News) == EBSPartyRefusal::None && Members(Book, 2) == TArray<FKey>({ 2, 3, 4, 5 }) && !Book.PartyOf(1), TEXT("the leader leaves"));
	Expect(Told(1, EBSPartyNews::YouLeft, 1) && Told(2, EBSPartyNews::Left, 1) && Told(5, EBSPartyNews::Left, 1) && Told(2, EBSPartyNews::YouLead, 2)
		&& Told(3, EBSPartyNews::Leads, 2) && Told(5, EBSPartyNews::Leads, 2) && !Told(1, EBSPartyNews::Leads, 2), TEXT("the next leads, and all are told"));
	Expect(Book.Invite(3, 1, 0.0, News) == EBSPartyRefusal::NotLeader, TEXT("the old order is gone: 3 still does not lead"));
	News.Reset();
	Expect(Book.Invite(2, 1, 10.0, News) == EBSPartyRefusal::None, TEXT("the new leader asks"));
	// An invite lapses; then a gone player is out, and his invites with him.
	News.Reset();
	Book.Lapse(69.0, 60.0, News);
	Expect(News.Num() == 0 && Book.GetInvites().Num() == 1, TEXT("an invite stands before its time"));
	Book.Lapse(70.0, 60.0, News);
	Expect(Told(2, EBSPartyNews::Lapsed, 1) && Told(1, EBSPartyNews::InviteLapsed, 2) && Book.GetInvites().Num() == 0
		&& Book.Answer(1, true, News, IdOf(Book, 1)) == EBSPartyRefusal::NoInvite, TEXT("an invite lapses, both are told, and a late yes is refused"));
	News.Reset();
	Expect(Book.Invite(2, 6, 80.0, News) == EBSPartyRefusal::None, TEXT("the leader asks again"));
	News.Reset();
	Book.Gone(2, News);
	Expect(Members(Book, 3) == TArray<FKey>({ 3, 4, 5 }) && Told(3, EBSPartyNews::YouLead, 3) && Told(4, EBSPartyNews::Left, 2) && !Told(2, EBSPartyNews::YouLeft, 2)
		&& Told(6, EBSPartyNews::InviteLapsed, 2) && Book.GetInvites().Num() == 0, TEXT("one who is gone is out, untold, and his invite with him"));
	// A party of one is no more.
	News.Reset();
	Expect(Book.Leave(5, News) == EBSPartyRefusal::None && Book.Leave(4, News) == EBSPartyRefusal::None && !Book.PartyOf(3) && Book.GetParties().Num() == 0
		&& Told(3, EBSPartyNews::Ended, 4), TEXT("a party of one ends, and the last one is told"));

	// A yes that finds the party full, a leader who no longer leads, and one already in a party.
	FBSPartyBook Small;
	Small.Most = 2;
	News.Reset();
	Expect(Small.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Small.Invite(1, 3, 0.0, News) == EBSPartyRefusal::None, TEXT("a leader asks two, with one place"));
	const int32 ToThree = IdOf(Small, 3);
	Expect(Small.Answer(2, true, News, IdOf(Small, 2)) == EBSPartyRefusal::None && Told(3, EBSPartyNews::InviteLapsed, 1) && Told(1, EBSPartyNews::Lapsed, 3) && Small.GetInvites().Num() == 0
		&& ToThree > 0 && Small.Answer(3, true, News, ToThree) == EBSPartyRefusal::NoInvite, TEXT("the party fills: the other's invite lapses, both are told, and a yes to it is late"));
	Expect(Small.Leave(2, News) == EBSPartyRefusal::None && Small.Answer(3, true, News, ToThree) == EBSPartyRefusal::NoInvite && Small.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None
		&& Small.Answer(2, true, News, IdOf(Small, 2)) == EBSPartyRefusal::None, TEXT("a place that is free again does not bring the old invite back"));
	News.Reset();
	Expect(Small.Invite(4, 5, 0.0, News) == EBSPartyRefusal::None && Small.Invite(5, 6, 0.0, News) == EBSPartyRefusal::None
		&& Small.Invite(6, 7, 0.0, News) == EBSPartyRefusal::None, TEXT("one asked asks another, and he a third"));
	const int32 OfFive = IdOf(Small, 6);
	Expect(Small.Answer(5, true, News, IdOf(Small, 5)) == EBSPartyRefusal::None && Told(6, EBSPartyNews::InviteLapsed, 5) && Told(5, EBSPartyNews::Lapsed, 6)
		&& OfFive > 0 && Small.Answer(6, true, News, OfFive) == EBSPartyRefusal::NoInvite, TEXT("one who joins another's party has nothing to ask into: his invite lapses, and a yes to it is late"));
	Expect(Small.Answer(7, true, News, IdOf(Small, 7)) == EBSPartyRefusal::None && Small.Invite(1, 6, 0.0, News) == EBSPartyRefusal::Full
		&& Small.Invite(4, 7, 0.0, News) == EBSPartyRefusal::Full, TEXT("the parties fill"));
	FBSPartyBook Twice;
	News.Reset();
	Expect(Twice.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Twice.Invite(3, 1, 0.0, News) == EBSPartyRefusal::None, TEXT("one who asks is asked by a third"));
	const int32 OfThree = IdOf(Twice, 1);
	Expect(Twice.Answer(2, true, News, IdOf(Twice, 2)) == EBSPartyRefusal::None && Told(3, EBSPartyNews::Lapsed, 1) && Told(1, EBSPartyNews::InviteLapsed, 3)
		&& OfThree > 0 && Twice.Answer(1, true, News, OfThree) == EBSPartyRefusal::NoInvite && Members(Twice, 1) == TArray<FKey>({ 1, 2 }),
		TEXT("one in a party cannot join another: the invite he had lapses"));
	News.Reset();
	Expect(Twice.Invite(1, 4, 0.0, News) == EBSPartyRefusal::None && Twice.Answer(4, false, News, IdOf(Twice, 4)) == EBSPartyRefusal::None && Told(1, EBSPartyNews::Declined, 4)
		&& Told(4, EBSPartyNews::YouDeclined, 1) && Twice.GetInvites().Num() == 0, TEXT("a no is told to the asker and to the one who said it"));
	// An answer names its invite: one to an invite that lapsed and was replaced on its way does not take the new one.
	FBSPartyBook Named;
	News.Reset();
	Expect(Named.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None, TEXT("an invite for a named answer"));
	const int32 First = Named.GetInvites().Num() == 1 ? Named.GetInvites()[0].Id : -1;
	Named.Lapse(60.0, 60.0, News);
	Expect(Named.Invite(3, 2, 61.0, News) == EBSPartyRefusal::None && Named.GetInvites().Num() == 1 && Named.GetInvites()[0].Id != First, TEXT("a new invite has a new number"));
	const int32 Second = Named.GetInvites().Num() == 1 ? Named.GetInvites()[0].Id : -1;
	Expect(Named.Answer(2, true, News, First) == EBSPartyRefusal::NoInvite && Named.GetInvites().Num() == 1 && !Named.PartyOf(2),
		TEXT("a late yes to the lapsed invite is refused, and the new one still waits"));
	News.Reset();
	Expect(Named.Answer(2, true, News, Second) == EBSPartyRefusal::None && Named.AreTogether(2, 3) && Told(2, EBSPartyNews::YouJoined, 3),
		TEXT("the yes that names the new invite takes it"));

	// Two who are asked answer with each other's numbers: both are refused, and both invites still wait. A number of 0
	// never takes one.
	FBSPartyBook Cross;
	News.Reset();
	Expect(Cross.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Cross.Invite(3, 4, 0.0, News) == EBSPartyRefusal::None
		&& Cross.Answer(2, true, News, IdOf(Cross, 4)) == EBSPartyRefusal::NoInvite && Cross.Answer(4, true, News, IdOf(Cross, 2)) == EBSPartyRefusal::NoInvite
		&& Cross.Answer(2, true, News, 0) == EBSPartyRefusal::NoInvite && Cross.GetInvites().Num() == 2 && Cross.GetParties().Num() == 0,
		TEXT("an answer with another's invite number, or none, takes nothing"));
	// The loot's turn after a leave: it stays with the member who was next.
	FBSPartyBook Turn;
	for (FKey Next = 2; Next <= 4; ++Next)
	{
		Turn.Invite(1, Next, 0.0, News);
		Turn.Answer(Next, true, News, IdOf(Turn, Next));
	}
	Expect(Members(Turn, 1) == TArray<FKey>({ 1, 2, 3, 4 }) && Turn.PickLooter(1, { 1, 2, 3, 4 }) == 1 && Turn.Leave(1, News) == EBSPartyRefusal::None
		&& Turn.PickLooter(2, { 2, 3, 4 }) == 2, TEXT("one before the turn leaves: the next still has it"));
	Expect(Turn.Leave(3, News) == EBSPartyRefusal::None && Turn.PickLooter(2, { 2, 4 }) == 4 && Turn.PickLooter(2, { 2, 4 }) == 2,
		TEXT("the one whose turn it was leaves: the one after him has it"));

	CheckFillers(Wrong);
	CheckAsks(Wrong);

	OutWhy = FString::Join(Wrong, TEXT("; "));
	return Wrong.Num() == 0;
}

void FBSPartyBook::CheckFillers(TArray<FString>& OutWrong)
{
	TArray<FNews> News;
	auto Expect = [&OutWrong](bool bHolds, const TCHAR* What)
	{
		if (!bHolds)
		{
			OutWrong.Add(What);
		}
	};
	auto Told = [&News](FKey To, EBSPartyNews What, FKey About)
	{
		return News.ContainsByPredicate([To, What, About](const FNews& Each) { return Each.To == To && Each.What == What && Each.About == About; });
	};
	auto Is = [](const FBSPartyBook& Book, FKey Who, const TArray<FKey>& Members, const TArray<FKey>& Fillers)
	{
		const FParty* Party = Book.PartyOf(Who);
		return Party && Party->Members == Members && Party->Fillers == Fillers;
	};
	auto Join = [&News](FBSPartyBook& Book, FKey From, FKey To)
	{
		if (Book.Invite(From, To, 0.0, News) != EBSPartyRefusal::None)
		{
			return false;
		}
		const FInvite* Waiting = Book.GetInvites().FindByPredicate([To](const FInvite& Each) { return Each.To == To; });
		return Waiting && Book.Answer(To, true, News, Waiting->Id) == EBSPartyRefusal::None;
	};

	// A filler never leads, and only a filler fills.
	FBSPartyBook Book;
	Expect(Book.AddFiller(-1, -2, News) == EBSPartyRefusal::NoSuchHero && Book.AddFiller(1, 2, News) == EBSPartyRefusal::NoSuchHero && Book.AddFiller(1, 1, News) == EBSPartyRefusal::NoSuchHero && Book.GetParties().Num() == 0,
		TEXT("fillers: a filler leads nobody, and a player fills no place"));
	// A player alone takes five fillers; a sixth has no place; a filler serves one party.
	Expect(Book.AddFiller(1, -1, News) == EBSPartyRefusal::None && Told(1, EBSPartyNews::Joined, -1) && Is(Book, 1, { 1 }, { -1 }), TEXT("fillers: one player and one filler are a party"));
	for (FKey Next = -2; Next >= -5; --Next)
	{
		Expect(Book.AddFiller(1, Next, News) == EBSPartyRefusal::None, TEXT("fillers: the second to fifth come"));
	}
	Expect(Book.AddFiller(1, -6, News) == EBSPartyRefusal::Full && Book.AddFiller(2, -1, News) == EBSPartyRefusal::InParty, TEXT("fillers: no sixth, and none from another's party"));
	Expect(Book.AreTogether(1, -4) && Book.AreTogether(-1, -4) && !Book.PartyOf(-1) && Book.PartyWith(-1) == Book.PartyOf(1), TEXT("fillers: of the party, and no members of it"));
	// The loot's turn never comes to a filler.
	Expect(Book.PickLooter(1, { 1 }) == 1 && Book.PickLooter(1, { 1 }) == 1, TEXT("fillers: the loot is the player's every time"));
	const int32 ChangesBefore = Book.PartyOf(1)->Changes;
	// A player joins a party full of fillers: the last of them leaves, and everyone is told.
	News.Reset();
	Expect(Join(Book, 1, 2) && Is(Book, 2, { 1, 2 }, { -1, -2, -3, -4 }) && Told(1, EBSPartyNews::Left, -5) && Told(1, EBSPartyNews::Joined, 2) && Told(2, EBSPartyNews::YouJoined, 1),
		TEXT("fillers: one gives his place to a player"));
	Expect(ChangesBefore == 0 && Book.PartyOf(1)->Changes == 1, TEXT("fillers: a player who comes is a change, a filler is none"));
	Expect(Book.AddFiller(-1, -5, News) == EBSPartyRefusal::NoSuchHero && !Book.PartyWith(-5), TEXT("fillers: one who fills a place asks nobody"));
	Expect(Book.AddFiller(2, -5, News) == EBSPartyRefusal::NotLeader && Book.AddFiller(1, -5, News) == EBSPartyRefusal::Full, TEXT("fillers: only the leader asks, and only for a place that is left"));
	Expect(Join(Book, 1, 3) && Join(Book, 1, 4) && Join(Book, 1, 5) && Join(Book, 1, 6) && Is(Book, 1, { 1, 2, 3, 4, 5, 6 }, {}), TEXT("fillers: each gives way, until six players are there"));
	Expect(Book.Invite(1, 7, 0.0, News) == EBSPartyRefusal::Full && Book.AddFiller(1, -1, News) == EBSPartyRefusal::Full, TEXT("fillers: a party full of players stays full"));
	// Places that are left again are filled again; a filler never leads; the last player takes the party with him.
	Expect(Book.Leave(6, News) == EBSPartyRefusal::None && Book.Leave(5, News) == EBSPartyRefusal::None && Book.Leave(4, News) == EBSPartyRefusal::None && Book.Leave(3, News) == EBSPartyRefusal::None
		&& Book.AddFiller(1, -1, News) == EBSPartyRefusal::None && Is(Book, 1, { 1, 2 }, { -1 }), TEXT("fillers: a place left is filled again"));
	News.Reset();
	Expect(Book.Leave(1, News) == EBSPartyRefusal::None && Is(Book, 2, { 2 }, { -1 }) && Told(2, EBSPartyNews::YouLead, 2) && !Told(2, EBSPartyNews::Ended, 1), TEXT("fillers: the next player leads, and the party goes on with the filler"));
	News.Reset();
	Expect(Book.Leave(2, News) == EBSPartyRefusal::None && Book.GetParties().Num() == 0 && !Book.PartyWith(-1), TEXT("fillers: no party without a player"));
	// A filler who leaves the realm; the party of one that is left ends.
	News.Reset();
	Expect(Book.AddFiller(1, -1, News) == EBSPartyRefusal::None && Book.AddFiller(1, -2, News) == EBSPartyRefusal::None, TEXT("fillers: two come again"));
	Book.RemoveFiller(-1, News);
	Expect(Told(1, EBSPartyNews::Left, -1) && Is(Book, 1, { 1 }, { -2 }), TEXT("fillers: one leaves the realm"));
	Book.RemoveFiller(-2, News);
	Expect(Told(1, EBSPartyNews::Ended, -2) && Book.GetParties().Num() == 0, TEXT("fillers: the last one leaves, and the party ends"));
	// A player with only fillers beside him is asked into another's party, and leaves them behind; one with a player beside him is not.
	FBSPartyBook Other;
	Expect(Other.AddFiller(7, -7, News) == EBSPartyRefusal::None && Join(Other, 8, 7) && Is(Other, 8, { 8, 7 }, {}) && !Other.PartyWith(-7) && Other.GetParties().Num() == 1, TEXT("fillers: they never keep a player from another's party"));
	Expect(Other.Invite(9, 7, 0.0, News) == EBSPartyRefusal::InParty && Other.Invite(8, 7, 0.0, News) == EBSPartyRefusal::InParty, TEXT("fillers: one who has a player beside him is in a party"));
	// Two players, each with a filler: the one asked leaves his behind, the one who asks keeps his.
	FBSPartyBook Both;
	Expect(Both.AddFiller(1, -1, News) == EBSPartyRefusal::None && Both.AddFiller(2, -2, News) == EBSPartyRefusal::None && Join(Both, 2, 1) && Is(Both, 1, { 2, 1 }, { -2 }) && !Both.PartyWith(-1), TEXT("fillers: each party has its own"));
}

void FBSPartyBook::CheckAsks(TArray<FString>& OutWrong)
{
	TArray<FNews> News;
	auto Expect = [&OutWrong](bool bHolds, const TCHAR* What)
	{
		if (!bHolds)
		{
			OutWrong.Add(FString(TEXT("asks: ")) + What);
		}
	};
	auto Told = [&News](FKey To, EBSPartyNews What, FKey About)
	{
		return News.ContainsByPredicate([To, What, About](const FNews& Each) { return Each.To == To && Each.What == What && Each.About == About; });
	};
	auto Members = [](const FBSPartyBook& Book, FKey Who)
	{
		const FParty* Party = Book.PartyOf(Who);
		return Party ? Party->Members : TArray<FKey>();
	};
	auto IdOf = [](const FBSPartyBook& Book, FKey From, FKey To)
	{
		const FInvite* Waiting = Book.GetInvites().FindByPredicate([From, To](const FInvite& Each) { return Each.From == From && Each.To == To; });
		return Waiting ? Waiting->Id : 0;
	};
	// A party, its leader first, each asked and answering yes.
	auto Make = [&News, &IdOf](FBSPartyBook& Book, const TArray<FKey>& Who)
	{
		for (int32 Index = 1; Index < Who.Num(); ++Index)
		{
			Book.Invite(Who[0], Who[Index], 0.0, News);
			Book.Answer(Who[Index], true, News, IdOf(Book, Who[0], Who[Index]));
		}
		News.Reset();
	};

	// One asks to be let in: the leader alone is told and answers, and everybody hears of the yes.
	FBSPartyBook Book;
	Book.AgainSeconds = 30.0;
	Expect(Book.Join(3, 1, 0.0, News) == EBSPartyRefusal::LeadsNone && Book.Join(3, 3, 0.0, News) == EBSPartyRefusal::Self && News.Num() == 0, TEXT("one who leads no party lets nobody in (leads_none)"));
	Make(Book, { 1, 2 });
	Expect(Book.PartOf(1) == EBSPartyPart::Leader && Book.PartOf(2) == EBSPartyPart::Member && Book.PartOf(3) == EBSPartyPart::None, TEXT("the leader, the member and the one in none"));
	Expect(Book.Join(3, 2, 0.0, News) == EBSPartyRefusal::LeadsNone && Book.Join(2, 1, 0.0, News) == EBSPartyRefusal::Busy, TEXT("a member lets nobody in, and one in a party asks for none (leads_none, busy)"));
	Expect(Book.Join(3, 1, 0.0, News) == EBSPartyRefusal::None && Told(1, EBSPartyNews::Asked, 3) && Told(3, EBSPartyNews::AskSent, 1) && News.Num() == 2, TEXT("a request goes to the leader alone"));
	Expect(Book.Join(3, 1, 0.0, News) == EBSPartyRefusal::Waiting && Book.WaitingFor(1).Num() == 1 && Book.WaitingFor(1)[0].bJoin, TEXT("a second one while the first waits (waiting)"));
	Expect(Book.Answer(2, true, News, IdOf(Book, 3, 1)) == EBSPartyRefusal::NoInvite && Book.Answer(3, true, News, IdOf(Book, 3, 1)) == EBSPartyRefusal::NoInvite && !Book.PartyOf(3),
		TEXT("nobody but the leader answers it"));
	News.Reset();
	Expect(Book.Answer(1, true, News, IdOf(Book, 3, 1)) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2, 3 }) && Told(3, EBSPartyNews::YouJoined, 1)
		&& Told(1, EBSPartyNews::Joined, 3) && Told(2, EBSPartyNews::Joined, 3), TEXT("his yes lets the asker in, and all are told"));

	// The leader puts one out; he cannot ask back at once, yet may be asked; and the other way round after his no.
	Expect(Book.PutOut(2, 3, 0.0, News) == EBSPartyRefusal::NotLeader && Book.PutOut(4, 3, 0.0, News) == EBSPartyRefusal::NoParty && Book.PutOut(1, 1, 0.0, News) == EBSPartyRefusal::Self
		&& Book.PutOut(1, 9, 0.0, News) == EBSPartyRefusal::NotMember && Members(Book, 1).Num() == 3, TEXT("only the leader puts one out, and only one of his party"));
	News.Reset();
	Expect(Book.PutOut(1, 3, 100.0, News) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2 }) && Told(3, EBSPartyNews::YouRemoved, 1) && !Told(3, EBSPartyNews::YouLeft, 3)
		&& Told(1, EBSPartyNews::Removed, 3) && Told(2, EBSPartyNews::Removed, 3) && !Told(2, EBSPartyNews::Left, 3), TEXT("the leader puts one out, and all are told"));
	Expect(Book.Join(3, 1, 129.0, News) == EBSPartyRefusal::TooSoon && Book.Invite(1, 3, 110.0, News) == EBSPartyRefusal::None
		&& Book.Answer(3, false, News, IdOf(Book, 1, 3), 110.0) == EBSPartyRefusal::None && Book.Invite(1, 3, 139.0, News) == EBSPartyRefusal::TooSoon
		&& Book.Invite(1, 3, 140.0, News) == EBSPartyRefusal::None, TEXT("after a no the same one is not asked again at once (too_soon)"));

	// Two who ask each other are together at once: he whom a leader has asked asks that leader; a leader asks one who asked him; two who invite each other.
	News.Reset();
	Expect(Book.Join(3, 1, 141.0, News) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2, 3 }) && Book.GetInvites().Num() == 0 && Told(3, EBSPartyNews::YouJoined, 1),
		TEXT("asking the leader who has invited him is a yes"));
	Expect(Book.Join(4, 1, 141.0, News) == EBSPartyRefusal::None && Book.Invite(1, 4, 142.0, News) == EBSPartyRefusal::None && Members(Book, 1) == TArray<FKey>({ 1, 2, 3, 4 })
		&& Book.GetInvites().Num() == 0, TEXT("inviting the one who asked is a yes"));
	FBSPartyBook Both;
	Expect(Both.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Both.Invite(2, 1, 0.0, News) == EBSPartyRefusal::None && Members(Both, 1) == TArray<FKey>({ 1, 2 }) && Both.GetInvites().Num() == 0,
		TEXT("two who invite each other: the first leads"));
	FBSPartyBook Alone;
	Expect(Alone.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Alone.Join(2, 1, 0.0, News) == EBSPartyRefusal::None && Members(Alone, 1) == TArray<FKey>({ 1, 2 }) && Alone.GetInvites().Num() == 0,
		TEXT("asking one who has no party yet but has invited him is a yes"));

	// One request of his at a time; a no; the leader who goes, or whose party ends; the asker who goes.
	FBSPartyBook Two;
	Two.AgainSeconds = 30.0;
	Make(Two, { 1, 2 });
	Make(Two, { 5, 6 });
	Expect(Two.Join(4, 1, 0.0, News) == EBSPartyRefusal::None && Two.Join(4, 5, 0.0, News) == EBSPartyRefusal::None && Two.GetInvites().Num() == 1 && Two.WaitingFor(5).Num() == 1
		&& Two.Join(4, 1, 29.0, News) == EBSPartyRefusal::TooSoon && Two.WaitingFor(5).Num() == 1, TEXT("asking another leader withdraws the first request, which he cannot put again at once"));
	News.Reset();
	Expect(Two.Answer(5, false, News, IdOf(Two, 4, 5), 31.0) == EBSPartyRefusal::None && Told(4, EBSPartyNews::AskDeclined, 5) && Told(5, EBSPartyNews::YouDeclinedAsk, 4)
		&& Two.Join(4, 5, 32.0, News) == EBSPartyRefusal::TooSoon && Two.Join(4, 1, 32.0, News) == EBSPartyRefusal::None, TEXT("a no is told to both, and another leader may be asked"));
	News.Reset();
	Expect(Two.Leave(1, News) == EBSPartyRefusal::None && Told(4, EBSPartyNews::AskLapsed, 1) && Two.GetInvites().Num() == 0, TEXT("a request to one whose party ended is gone"));
	// (A leader who goes while a third asks him: the party goes on, and the one who asked may ask the new leader.)
	FBSPartyBook Passed;
	Make(Passed, { 1, 2, 3 });
	Expect(Passed.Join(4, 1, 0.0, News) == EBSPartyRefusal::None, TEXT("a request to a leader of three"));
	News.Reset();
	Expect(Passed.Leave(1, News) == EBSPartyRefusal::None && Told(4, EBSPartyNews::AskLapsed, 1) && Passed.GetInvites().Num() == 0 && Passed.PartOf(2) == EBSPartyPart::Leader
		&& Passed.Join(4, 2, 1.0, News) == EBSPartyRefusal::None && Passed.Answer(2, true, News, IdOf(Passed, 4, 2)) == EBSPartyRefusal::None && Members(Passed, 2) == TArray<FKey>({ 2, 3, 4 }),
		TEXT("a request whose leader changes lapses, and the new leader may be asked"));
	News.Reset();
	Expect(Two.Join(7, 5, 33.0, News) == EBSPartyRefusal::None, TEXT("another asks"));
	Two.Gone(5, News);
	Expect(Told(7, EBSPartyNews::AskLapsed, 5) && Two.GetInvites().Num() == 0, TEXT("a request to a leader who is gone is gone"));
	Make(Two, { 1, 2 });
	Expect(Two.Join(7, 1, 34.0, News) == EBSPartyRefusal::None, TEXT("and asks again elsewhere"));
	News.Reset();
	Two.Gone(7, News);
	Expect(News.Num() == 1 && Told(1, EBSPartyNews::TheirAskLapsed, 7) && Two.GetInvites().Num() == 0 && Two.Join(7, 1, 35.0, News) == EBSPartyRefusal::TooSoon,
		TEXT("a request of one who is gone is gone, and he puts it no sooner again"));
	Expect(Two.Join(8, 1, 40.0, News) == EBSPartyRefusal::None, TEXT("one more"));
	News.Reset();
	Two.Lapse(100.0, 60.0, News);
	Expect(Told(8, EBSPartyNews::AskLapsed, 1) && Told(1, EBSPartyNews::TheirAskLapsed, 8) && News.Num() == 2 && Two.GetInvites().Num() == 0, TEXT("a request lapses as an invite does, and both are told"));
	// One who asked and went into another's party asks no longer.
	Expect(Two.Join(8, 1, 101.0, News) == EBSPartyRefusal::None && Two.Invite(9, 8, 101.0, News) == EBSPartyRefusal::None
		&& Two.Answer(8, true, News, IdOf(Two, 9, 8)) == EBSPartyRefusal::None && Two.GetInvites().Num() == 0 && Two.AreTogether(8, 9), TEXT("one who found another party asks no longer"));

	// One who invites, goes into another's party, leaves it and invites again would open and close a third's window: too soon.
	FBSPartyBook Flicker;
	Flicker.AgainSeconds = 30.0;
	Make(Flicker, { 1, 2 });
	Expect(Flicker.Invite(4, 5, 10.0, News) == EBSPartyRefusal::None && Flicker.Join(4, 1, 10.0, News) == EBSPartyRefusal::None
		&& Flicker.Answer(1, true, News, IdOf(Flicker, 4, 1), 11.0) == EBSPartyRefusal::None && Flicker.GetInvites().Num() == 0 && Flicker.Leave(4, News) == EBSPartyRefusal::None
		&& Flicker.Invite(4, 5, 12.0, News) == EBSPartyRefusal::TooSoon && Flicker.Invite(4, 5, 41.0, News) == EBSPartyRefusal::None, TEXT("an invite its asker took back is not put again at once"));

	// A few wait for a leader at most, and a yes to one more than there are places is refused.
	FBSPartyBook Many;
	Many.Most = 3;
	Make(Many, { 1, 2 });
	for (FKey Next = 11; Next < 11 + MostAsks; ++Next)
	{
		Expect(Many.Join(Next, 1, 0.0, News) == EBSPartyRefusal::None, TEXT("a few ask one leader"));
	}
	Expect(Many.Join(99, 1, 0.0, News) == EBSPartyRefusal::Waiting && Many.WaitingFor(1).Num() == MostAsks, TEXT("no more than a few wait for him (waiting)"));
	News.Reset();
	const int32 OfEleven = IdOf(Many, 11, 1);
	Expect(Many.Answer(1, true, News, IdOf(Many, 12, 1)) == EBSPartyRefusal::None && Members(Many, 1) == TArray<FKey>({ 1, 2, 12 }) && Told(11, EBSPartyNews::AskLapsed, 1) && Told(13, EBSPartyNews::AskLapsed, 1)
		&& Told(1, EBSPartyNews::TheirAskLapsed, 11) && Told(1, EBSPartyNews::TheirAskLapsed, 13) && !Told(1, EBSPartyNews::TheirAskLapsed, 12)
		&& Many.GetInvites().Num() == 0 && OfEleven > 0 && Many.Answer(1, true, News, OfEleven) == EBSPartyRefusal::NoInvite && !Many.PartyOf(11),
		TEXT("he takes whom he likes; with no place left the other requests lapse, and a yes to one is late"));

	// Two who each lead AI players only: one asks to come to the other, who cannot ask the same of him meanwhile, but may
	// invite him (a yes); the one who was asked leads, and keeps his AI players.
	FBSPartyBook Each2;
	Each2.AddFiller(1, -1, News);
	Each2.AddFiller(2, -2, News);
	Expect(Each2.Join(1, 2, 0.0, News) == EBSPartyRefusal::None && Each2.Join(2, 1, 0.0, News) == EBSPartyRefusal::Waiting && Each2.Invite(1, 2, 0.0, News) == EBSPartyRefusal::Waiting
		&& Each2.GetInvites().Num() == 1 && Each2.Invite(2, 1, 0.0, News) == EBSPartyRefusal::None && Members(Each2, 1) == TArray<FKey>({ 2, 1 }) && Each2.PartyWith(-2) == Each2.PartyOf(1) && !Each2.PartyWith(-1)
		&& Each2.GetInvites().Num() == 0, TEXT("two who lead AI players only: one question at a time, and the one who was asked leads"));

	// A "no" outlasts a player who goes and comes back.
	FBSPartyBook Back;
	Back.AgainSeconds = 30.0;
	Expect(Back.Invite(1, 2, 0.0, News) == EBSPartyRefusal::None && Back.Answer(2, false, News, IdOf(Back, 1, 2), 1.0) == EBSPartyRefusal::None, TEXT("a no"));
	Back.Gone(1, News);
	Back.Carry(1, 7);
	Expect(Back.Invite(7, 2, 5.0, News) == EBSPartyRefusal::TooSoon && Back.MayAsk(8, 2) && Back.Invite(7, 2, 31.0, News) == EBSPartyRefusal::None, TEXT("one who goes and comes back asks no sooner"));

	// An AI player is put out as a player is; a party of one is no more; one with only fillers beside him may ask, and leaves them behind.
	FBSPartyBook Filled;
	Make(Filled, { 1, 2 });
	Filled.AddFiller(1, -1, News);
	News.Reset();
	Expect(Filled.PutOut(2, -1, 0.0, News) == EBSPartyRefusal::NotLeader && Filled.PutOut(1, -1, 0.0, News) == EBSPartyRefusal::None && Told(2, EBSPartyNews::Removed, -1) && Told(1, EBSPartyNews::Removed, -1)
		&& !Filled.PartyWith(-1), TEXT("the leader puts an AI player out"));
	Filled.AddFiller(3, -3, News);
	Expect(Filled.PartOf(3) == EBSPartyPart::Leader && Filled.PartOf(-3) == EBSPartyPart::Member && Filled.Join(3, 1, 0.0, News) == EBSPartyRefusal::None
		&& Filled.Answer(1, true, News, IdOf(Filled, 3, 1)) == EBSPartyRefusal::None && Members(Filled, 1) == TArray<FKey>({ 1, 2, 3 }) && !Filled.PartyWith(-3), TEXT("one with only AI players beside him asks, and leaves them behind"));
	Expect(Filled.PutOut(1, 3, 0.0, News) == EBSPartyRefusal::None, TEXT("the third is put out"));
	News.Reset();
	Expect(Filled.PutOut(1, 2, 0.0, News) == EBSPartyRefusal::None && Told(2, EBSPartyNews::YouRemoved, 1) && Told(1, EBSPartyNews::Ended, 2) && Filled.GetParties().Num() == 0, TEXT("a party of one is no more"));
}
