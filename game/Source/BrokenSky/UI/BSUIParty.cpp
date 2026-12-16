// The player's party as the interface shows it: who is in it (single player: the AI players' subsystem holds it;
// online: the server, Party/BSPartySubsystem.h), the click on a frame that makes a member the target, the chat's
// /invite, the online party's lines (FBSUIPartyLines), and the state report. The frames are SBSHudParty.cpp.

#include "BSUISubsystem.h"
#include "BSText.h"
#include "BSAIPlayerSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSNet.h"
#include "BSNetPartyComponent.h"
#include "BSPartyBook.h"
#include "BSPartyQuestion.h"
#include "BSPartySubsystem.h"
#include "BSPlayerState.h"
#include "BSUIGroupPanel.h"
#include "BSUIPartyLines.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BrokenSky.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

void UBSUISubsystem::UpdateParty()
{
	Model.Party.Reset();
	Model.bPlayerLeads = false;
	// While the menu on a player is open, Escape closes it and does nothing else (UpdateEscapeKey).
	if (UBSUIGroupPanel* Group = UBSUIGroupPanel::Get(this))
	{
		if (Group->IsMenuOpen() && (Model.bTitle || Model.bMapOpen || !Model.bHasHero))
		{
			Group->CloseMenu();
		}
		if (!Group->MenuChanged)
		{
			Group->MenuChanged = [Weak = TWeakObjectPtr<UBSUISubsystem>(this)]()
			{
				if (UBSUISubsystem* Interface = Weak.Get())
				{
					Interface->UpdateEscapeKey();
				}
			};
		}
		Group->Look([this](FName ClassId) { return ClassDisplayName(ClassId); });
	}
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		// Online the party is one of real players, as the server last sent it: the frames show the others in its
		// order, the first leading; one whose hero is on this machine is read from his body, any other from the
		// server's numbers.
		const FBSNetPartyState* Online = UBSPartySubsystem::LocalParty(GetWorld());
		const APlayerController* Own = GetWorld()->GetFirstPlayerController();
		const ABSPlayerState* Mine = Own ? Own->GetPlayerState<ABSPlayerState>() : nullptr;
		if (!Online || !Model.bHasHero)
		{
			return;
		}
		for (int32 Index = 0; Index < Online->Members.Num(); ++Index)
		{
			const FBSNetPartyMember& Each = Online->Members[Index];
			if (Each.Player ? Each.Player.Get() == Mine : (Mine && Mine->HasHero() && Each.Name == Mine->GetHero().Name))
			{
				Model.bPlayerLeads = Index == 0;
				continue;
			}
			FBSUIPartyMember Member;
			Member.Order = Index;
			Member.bLeader = Index == 0;
			APawn* Body = Each.Player ? Each.Player->GetPawn() : nullptr;
			Member.Body = Body;
			if (!Body || !ReadUnit(Body, Member.Unit))
			{
				Member.Unit = FBSUIUnitState();
				Member.Unit.bValid = true;
				Member.Unit.Name = Each.Name;
				Member.Unit.Level = Each.Level;
				Member.Unit.ClassName = ClassDisplayName(Each.ClassId);
				Member.Unit.Portrait = PortraitFor(Each.RaceId, Each.bFemale);
				Member.Unit.MaxHealth = FMath::Max(Each.MaxHealth, 1.f);
				Member.Unit.Health = FMath::Clamp(Each.Health, 0.f, Member.Unit.MaxHealth);
				Member.Unit.bDead = Each.bDead;
			}
			Member.Unit.Relation = EBSUnitRelation::Party;
			Member.Metres = static_cast<float>(FVector::Dist2D(Body ? Body->GetActorLocation() : FVector(Each.Place), Model.HeroLocation)) / 100.f;
			Model.Party.Add(Member);
		}
		return;
	}
	const UBSAIPlayerSubsystem* AI = BoundAI.Get();
	if (!AI || !Model.bHasHero)
	{
		return;
	}
	for (const FBSAIPlayer& Player : AI->GetPlayers())
	{
		if (!Player.bInPlayerParty || !Player.bOnline)
		{
			continue;
		}
		FBSUIPartyMember Member;
		Member.AIPlayerId = Player.Id;
		Member.Order = Player.PartySlot;
		ACharacter* Body = Player.Hero.Get();
		Member.Body = Body;
		if (!Body || !ReadUnit(Body, Member.Unit))
		{
			// Too far to have a body: who he is, with the design's full health (100 at level 1 and 20 a level).
			const FBSHeroIdentity& Who = Player.Entry.Identity;
			Member.Unit = FBSUIUnitState();
			Member.Unit.bValid = true;
			Member.Unit.Name = Who.Name;
			Member.Unit.Level = Who.Level;
			Member.Unit.ClassName = ClassDisplayName(Who.ClassId);
			Member.Unit.Portrait = PortraitFor(Who.RaceId, Who.bFemale);
			Member.Unit.MaxHealth = 100.f + 20.f * static_cast<float>(FMath::Max(Who.Level, 1) - 1);
			Member.Unit.Health = Member.Unit.MaxHealth;
			// What he really has (combat piece D): the AI players keep a member's health, level and death while he has no body.
			FBSAIPartyMemberState Kept;
			if (AI->GetPartyMemberState(Player.Id, Kept))
			{
				Member.Unit.Level = Kept.Level;
				Member.Unit.MaxHealth = Kept.MaxHealth;
				Member.Unit.Health = Kept.Health;
				Member.Unit.bDead = Kept.bDead;
			}
		}
		Member.Unit.Relation = EBSUnitRelation::Party;
		Member.Metres = static_cast<float>(FVector::Dist2D(Body ? Body->GetActorLocation() : Player.Pos, Model.HeroLocation)) / 100.f;
		Model.Party.Add(Member);
	}
	Model.Party.Sort([](const FBSUIPartyMember& A, const FBSUIPartyMember& B)
	{
		return A.Order != B.Order ? A.Order < B.Order : A.AIPlayerId < B.AIPlayerId;
	});
	// The player's party has no leader among its members (FBSAIParty::Leader is none for it): the player leads,
	// and the laurel is on his own frame. A member who led would carry it (FBSUIPartyMember::bLeader).
	Model.bPlayerLeads = Model.Party.Num() > 0;
}

void UBSUISubsystem::TargetPartyMember(int32 Index)
{
	if (!Model.Party.IsValidIndex(Index))
	{
		return;
	}
	const FBSUIPartyMember& Member = Model.Party[Index];
	if (AActor* Body = Member.Body.Get())
	{
		SetTarget(Body);
		PlaySound(TEXT("click"));
	}
	else
	{
		ShowError(BSFMT("{Name} is too far away", FBSArg::Plain(TEXT("Name"), Member.Unit.Name)));
	}
}

bool UBSUISubsystem::InviteToParty(const FString& Name)
{
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		// Online the one asked is a real player: the server checks it all and answers (Party/BSPartySubsystem.h).
		// No name: the target, which the server takes only if it is another player's hero.
		UBSPartySubsystem* Parties = UBSPartySubsystem::Get(this);
		const FString Wanted = Name.TrimStartAndEnd();
		AActor* Target = Wanted.IsEmpty() ? TargetActor.Get() : nullptr;
		if (!Parties || (Wanted.IsEmpty() && !Target))
		{
			AddLocalError(BSLOC("Invite whom? Type /invite and a name, or target a player first."));
			return false;
		}
		Parties->SendInvite(Target, Wanted);
		return true;
	}
	UBSAIPlayerSubsystem* AI = BoundAI.Get();
	if (!AI)
	{
		AddLocalError(BSLOC("There is nobody to invite."));
		return false;
	}
	const FString Wanted = Name.TrimStartAndEnd();
	int32 Found = INDEX_NONE;
	if (Wanted.IsEmpty())
	{
		// No name: the target, if it is another player.
		Found = AI->GetIdOfHero(TargetActor.Get());
		if (!AI->GetPlayers().IsValidIndex(Found))
		{
			AddLocalError(BSLOC("Invite whom? Type /invite and a name, or target a player first."));
			return false;
		}
	}
	else
	{
		for (const FBSAIPlayer& Player : AI->GetPlayers())
		{
			if (Player.bOnline && Player.Entry.Identity.Name.Equals(Wanted, ESearchCase::IgnoreCase))
			{
				Found = Player.Id;
				break;
			}
		}
		if (!AI->GetPlayers().IsValidIndex(Found))
		{
			AddLocalError(BSFMT("Nobody named {Name} is in the world.", FBSArg::Typed(TEXT("Name"), Wanted)));
			return false;
		}
	}
	const FString Who = AI->GetPlayers()[Found].Entry.Identity.Name;
	if (AI->GetPlayers()[Found].bInPlayerParty)
	{
		AddLocalError(BSFMT("{Name} is in your group already.", FBSArg::Plain(TEXT("Name"), Who)));
		return false;
	}
	// A group is five, the player and the four frames under his own: the rule online's parties keep too.
	if (Model.Party.Num() + 1 >= FBSPartyRules::MostMembers)
	{
		AddLocalError(BSLOC("Your group is full."));
		return false;
	}
	if (!AI->SetInPlayerParty(Found, true))
	{
		AddLocalError(BSFMT("{Name} has left the world.", FBSArg::Plain(TEXT("Name"), Who)));
		return false;
	}
	AddChatLine(BSFMT("{Name} joins your group.", FBSArg::Plain(TEXT("Name"), Who)), TEXT("chat.system"), false);
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: %s is invited into the player's party and joins"), *Who);
	return true;
}

bool UBSUISubsystem::InviteNearestToParty()
{
	const UBSAIPlayerSubsystem* AI = BoundAI.Get();
	FString Nearest;
	double Best = TNumericLimits<double>::Max();
	if (AI)
	{
		for (const FBSAIPlayer& Player : AI->GetPlayers())
		{
			const ACharacter* Body = Player.Hero.Get();
			if (!Player.bOnline || Player.bInPlayerParty || !Body)
			{
				continue;
			}
			const double Distance = FVector::DistSquared2D(Body->GetActorLocation(), Model.HeroLocation);
			if (Distance < Best)
			{
				Best = Distance;
				Nearest = Player.Entry.Identity.Name;
			}
		}
	}
	if (Nearest.IsEmpty())
	{
		AddLocalError(BSLOC("There is nobody near to invite."));
		return false;
	}
	return InviteToParty(Nearest);
}

void UBSUISubsystem::SetHelpOn(bool bOn)
{
	UBSUIUserSettings* User = UBSUIUserSettings::Get();
	User->bFirstTimeHelp = bOn;
	User->SaveConfig();
	if (!bOn)
	{
		// Switched off: the line that stands goes, and what waited is not shown (it may come when help is on again).
		for (const FQueuedHelp& Waiting : HelpQueue)
		{
			HelpSeen.Remove(Waiting.Id);
		}
		HelpQueue.Reset();
		Model.HelpText.Reset();
		Model.HelpId = NAME_None;
	}
}

void UBSUISubsystem::LogPartyState() const
{
	if (Model.Party.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: party: none (no frames)"));
		return;
	}
	FString Members;
	for (const FBSUIPartyMember& Member : Model.Party)
	{
		Members += FString::Printf(TEXT("%s'%s' level %d %s, health %.0f/%.0f, %s%s"), Members.IsEmpty() ? TEXT("") : TEXT("; "), *Member.Unit.Name, Member.Unit.Level, *Member.Unit.ClassName,
			Member.Unit.Health, Member.Unit.MaxHealth, Member.Body.IsValid() ? *FString::Printf(TEXT("%.0f m"), Member.Metres) : *FString::Printf(TEXT("%.0f m, no body (too far)"), Member.Metres),
			Member.Body.IsValid() && Member.Body.Get() == TargetActor.Get() ? TEXT(", the target") : TEXT(""));
	}
	const FBSUIPartyMember* Leader = Model.Party.FindByPredicate([](const FBSUIPartyMember& Member) { return Member.bLeader; });
	UE_LOG(LogBrokenSky, Display, TEXT("BSUIState: party: %d with the player, %s (the laurel is on his frame): %s"), Model.Party.Num(),
		Model.bPlayerLeads ? TEXT("who leads") : *FString::Printf(TEXT("led by '%s'"), Leader ? *Leader->Unit.Name : TEXT("nobody")), *Members);
}

// ------------------------------------------------------------------------------------------------ the online party's lines

namespace
{
	/** A line of the group's own: on General, and on the chat's Group tab. */
	void PartyLine(UBSUISubsystem* Interface, const FString& Text, FName ColorToken)
	{
		const UBSUISettings* Settings = Interface->GetSettings();
		Interface->GetChat().AddLocal(Text, ColorToken, false, Interface->GetModel().Now, Settings ? Settings->ChatKeptLines : 300, true);
	}
}

void FBSUIPartyLines::ShowRefusal(UWorld* World, int32 Why, int32 Ask, bool bYours, const FString& Name)
{
	UBSUISubsystem* Interface = FBSNet::IsJoinedClient(World) ? UBSUISubsystem::Get(World) : nullptr;
	if (!Interface)
	{
		return;
	}
	const FBSArg Who = FBSArg::Plain(TEXT("Name"), Name);
	const EBSPartyAsk Asked = static_cast<EBSPartyAsk>(Ask);
	const bool bJoin = Asked == EBSPartyAsk::Join;
	FString Text;
	switch (static_cast<EBSPartyRefusal>(Why))
	{
	case EBSPartyRefusal::Fast: Text = BSLOC("Wait a moment before you ask again."); break;
	case EBSPartyRefusal::NoSuchHero: Text = BSLOC("No such hero is here."); break;
	case EBSPartyRefusal::Self: Text = Asked == EBSPartyAsk::Invite ? BSLOC("You cannot invite yourself.") : BSLOC("That is you."); break;
	case EBSPartyRefusal::NotLeader: Text = Asked == EBSPartyAsk::Remove ? BSLOC("Only the group's leader can remove someone.") : BSLOC("Only the group's leader can invite."); break;
	case EBSPartyRefusal::Full: Text = Asked == EBSPartyAsk::Answer ? BSLOC("The group is full.") : bJoin ? BSLOC("That group is full.") : BSLOC("Your group is full."); break;
	case EBSPartyRefusal::InParty: Text = bYours ? BSFMT("{Name} is in your group already.", Who) : BSFMT("{Name} is already in a group.", Who); break;
	case EBSPartyRefusal::Waiting: Text = bJoin ? BSFMT("{Name} has your request already.", Who) : BSFMT("{Name} has an invite waiting already.", Who); break;
	// (An answer names the question it is for: one that is refused came too late. Who was never asked hears so at once, below.)
	case EBSPartyRefusal::NoInvite: Text = BSLOC("That request is no longer open."); break;
	case EBSPartyRefusal::Busy: Text = BSLOC("You are in a group already."); break;
	case EBSPartyRefusal::Gone: Text = BSLOC("Whoever asked is no longer there."); break;
	case EBSPartyRefusal::NoParty: Text = BSLOC("You are not in a group."); break;
	case EBSPartyRefusal::LeadsNone: Text = BSFMT("{Name} leads no group.", Who); break;
	case EBSPartyRefusal::TooSoon: Text = BSFMT("Wait a little before you ask {Name} again.", Who); break;
	case EBSPartyRefusal::NotMember: Text = BSFMT("{Name} is not in your group.", Who); break;
	default: Text = BSLOC("Your group request was not sent."); break;
	}
	PartyLine(Interface, Text, TEXT("chat.error"));
}

void FBSUIPartyLines::ShowNews(UWorld* World, int32 What, const FString& Name)
{
	UBSUISubsystem* Interface = FBSNet::IsJoinedClient(World) ? UBSUISubsystem::Get(World) : nullptr;
	if (!Interface)
	{
		return;
	}
	const FBSArg Who = FBSArg::Plain(TEXT("Name"), Name);
	FString Text;
	switch (static_cast<EBSPartyNews>(What))
	{
	case EBSPartyNews::Invited: Text = BSFMT("{Name} invites you to a group. Type /accept or /decline.", Who); break;
	case EBSPartyNews::InviteSent: Text = BSFMT("You invite {Name} to your group.", Who); break;
	case EBSPartyNews::Joined: Text = BSFMT("{Name} joins your group.", Who); break;
	case EBSPartyNews::YouJoined: Text = BSFMT("You have joined {Name}'s group.", Who); break;
	case EBSPartyNews::Left: Text = BSFMT("{Name} leaves your group.", Who); break;
	case EBSPartyNews::YouLeft: Text = BSLOC("You leave the group."); break;
	case EBSPartyNews::Leads: Text = BSFMT("{Name} now leads your group.", Who); break;
	case EBSPartyNews::YouLead: Text = BSLOC("You now lead your group."); break;
	case EBSPartyNews::Ended: Text = BSLOC("Your group has disbanded."); break;
	case EBSPartyNews::Declined: Text = BSFMT("{Name} declines your invite.", Who); break;
	case EBSPartyNews::Lapsed: Text = BSFMT("Your invite to {Name} has lapsed.", Who); break;
	case EBSPartyNews::InviteLapsed: Text = BSFMT("{Name}'s invite has lapsed.", Who); break;
	case EBSPartyNews::YouDeclined:
	case EBSPartyNews::YouDeclinedAsk: Text = BSLOC("You decline."); break;
	case EBSPartyNews::Asked: Text = BSFMT("{Name} wants to join your group.", Who); break;
	case EBSPartyNews::AskSent: Text = BSFMT("You ask {Name} to let you into the group.", Who); break;
	case EBSPartyNews::AskDeclined: Text = BSFMT("{Name} declines your request to join.", Who); break;
	case EBSPartyNews::AskLapsed: Text = BSFMT("Your request to {Name} has lapsed.", Who); break;
	case EBSPartyNews::TheirAskLapsed: Text = BSFMT("{Name}'s request to join has lapsed.", Who); break;
	case EBSPartyNews::Removed: Text = BSFMT("{Name} is removed from your group.", Who); break;
	case EBSPartyNews::YouRemoved: Text = BSLOC("You have been removed from the group."); break;
	default: return;
	}
	PartyLine(Interface, Text, TEXT("chat.system"));
}

bool FBSUIPartyLines::AnswerOnline(UBSUISubsystem* Interface, bool bAccept, const FString& Word)
{
	UWorld* World = Interface ? Interface->GetWorld() : nullptr;
	// (/accept guild names another invite: not a real player's party's. Online there is none, and single player's
	// words say so.)
	const FString Named = Word.TrimStartAndEnd().ToLower();
	if (!FBSNet::IsJoinedClient(World) || !(Named.IsEmpty() || Named == TEXT("party") || Named == TEXT("group") || Named == TEXT("p")))
	{
		return false;
	}
	UBSPartySubsystem* Parties = UBSPartySubsystem::Get(World);
	if (!Parties || !Parties->SendAnswer(bAccept))
	{
		Interface->AddChatLine(BSLOC("No group has invited you."), TEXT("chat.error"), false);
	}
	// (Joined, or declined: the server's word says so when it has taken the answer.)
	return true;
}

bool FBSUIPartyLines::LeaveOnline(UBSUISubsystem* Interface)
{
	UWorld* World = Interface ? Interface->GetWorld() : nullptr;
	if (!FBSNet::IsJoinedClient(World))
	{
		return false;
	}
	UBSPartySubsystem* Parties = UBSPartySubsystem::Get(World);
	if (!Parties || !UBSPartySubsystem::LocalParty(World))
	{
		Interface->AddChatLine(BSLOC("You are not in a group."), TEXT("chat.error"), false);
		return true;
	}
	Parties->SendLeave();
	return true;
}
