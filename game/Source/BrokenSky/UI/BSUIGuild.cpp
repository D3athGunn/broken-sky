// The guild book's window (the ledger at the Bannerhouse, or Yrvane's: A Banner to Stand Under): the guilds of the
// design to sign under, a guild of the hero's own to found, and for a member his guild with "Leave guild" and a switch
// to another. The quests say when the book is open and who may sign (UBSQuestSubsystem::MayJoinGuild, BSQuestGuild.cpp);
// the AI players' subsystem holds the guilds and makes the hero a member or not; this file is what the window's clicks
// and keys do. SBSHudGuild.cpp paints it. The rules (task items-001, 3 Dec 2026) are on the wiki page ai-players.

#include "BSUISubsystem.h"
#include "BSText.h"
#include "BSAIPlayerData.h"
#include "BSAIPlayerSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSNet.h"
#include "BSNpcCharacter.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSQuestSubsystem.h"
#include "BSSaveSubsystem.h"
#include "Gear/BSWornComponent.h"
#include "BrokenSky.h"
#include "Framework/Application/SlateApplication.h"

void UBSUISubsystem::FillGuildRows()
{
	Model.GuildRows.Reset();
	const UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	const ACharacter* Hero = GetHero();
	Model.GuildCurrent = Hero ? Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild : FString();
	if (!AI)
	{
		return;
	}
	const UBSWornSettings* Worn = UBSWornSettings::Get();
	for (const FBSAIGuildSpec& Guild : AI->GetGuilds())
	{
		FBSUIGuildRow Row;
		Row.Id = Guild.Id;
		Row.Name = Guild.Name;
		Row.Motto = Guild.Motto;
		Row.Emblem = Guild.Emblem;
		Row.bCurrent = !Model.GuildCurrent.IsEmpty() && Guild.Name.Equals(Model.GuildCurrent, ESearchCase::IgnoreCase);
		Row.Members = Guild.Members + (Row.bCurrent ? 1 : 0);   // and the hero (one less again when he leaves)
		if (const FBSWornColours* Colours = Worn ? Worn->FindGuildColours(Guild.Name) : nullptr)
		{
			Row.bColours = true;
			Row.Main = Colours->Main;
			Row.Trim = Colours->Trim;
		}
		Model.GuildRows.Add(MoveTemp(Row));
	}
}

void UBSUISubsystem::UpdateGuild(const UBSQuestSubsystem* Quests)
{
	const bool bLedger = Quests && Quests->HasGuildLedger() && !Model.bTitle;
	if (bLedger != Model.bGuildOpen)
	{
		Model.bGuildOpen = bLedger;
		Model.GuildChanged = Model.Now;
		Model.GuildAsk = 0;
		if (bLedger)
		{
			Model.GuildName.Reset();
			Model.GuildError.Reset();
			Model.GuildSelected = INDEX_NONE;
			FillGuildRows();
		}
		else
		{
			SetGuildNameFocus(false);
		}
		PlaySound(bLedger ? TEXT("window_open") : TEXT("window_close"));
		UpdateEscapeKey();
	}
	if (Model.bGuildOpen && Quests)
	{
		// Who may sign now, and why not: asked four times a second, so the wait after a leave counts down in the window.
		if (Model.Now - Model.GuildGateAt >= 0.25 || Model.GuildGateAt > Model.Now)
		{
			FString Why;
			Model.bGuildMayJoin = Quests->MayJoinGuild(Why);
			Model.GuildGate = Why;
			Model.GuildGateAt = Model.Now;
		}
		// A click that asked and was not followed in time asks no longer.
		if (Model.GuildAsk != 0 && GetGuildAsk() == 0)
		{
			Model.GuildAsk = 0;
		}
		// His guild changed by another hand while the book is open (an invitation, a test): the book shows it.
		const ACharacter* Hero = GetHero();
		if (Hero && Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild != Model.GuildCurrent)
		{
			Model.GuildAsk = 0;   // a Leave or Switch asked about the guild he had is asked again
			FillGuildRows();
		}
	}
	// He walked away from the ledger (or stands a floor above it), or he died: it closes, as a vendor's window does.
	if (Model.bGuildOpen && !IsAtGuildLedger(Quests))
	{
		CloseGuild();
	}
	// The title screen shows no ledger, and none waits behind it.
	if (Model.bTitle && Quests && Quests->HasGuildLedger())
	{
		CloseGuild();
	}
}

bool UBSUISubsystem::IsAtGuildLedger(const UBSQuestSubsystem* Quests) const
{
	if (!Quests || !Quests->HasGuildLedger() || Model.Player.bDead)
	{
		return false;
	}
	const FVector Ledger = Quests->GetGuildLedgerAt();
	return FVector::DistSquared2D(Ledger, Model.HeroLocation) <= FMath::Square(UBSNpcSettings::Get()->TalkRange * 1.5f) && FMath::Abs(Ledger.Z - Model.HeroLocation.Z) <= 300.0;
}

void UBSUISubsystem::NoteGuildChanged()
{
	if (UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this))
	{
		Quests->NoteGuildJoined();
	}
	if (Model.bGuildOpen)
	{
		SetGuildNameFocus(false);
		Model.GuildName.Reset();
		Model.GuildError.Reset();
		Model.GuildSelected = INDEX_NONE;
		Model.GuildAsk = 0;
		FillGuildRows();
	}
}

void UBSUISubsystem::CloseGuild()
{
	SetGuildNameFocus(false);
	Model.GuildAsk = 0;
	if (UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this))
	{
		Quests->CloseGuildLedger();
	}
}

void UBSUISubsystem::SelectGuild(int32 Row)
{
	// Any guild but his own: to join it, or (a member) to switch to it.
	if (Model.GuildRows.IsValidIndex(Row) && !Model.GuildRows[Row].bCurrent)
	{
		if (Model.GuildSelected != Row)
		{
			Model.GuildAsk = 0;   // a switch asked for another guild asks again
		}
		Model.GuildSelected = Row;
		Model.GuildError.Reset();
		SetGuildNameFocus(false);
	}
}

void UBSUISubsystem::SetGuildNameFocus(bool bFocus, bool bGiveKeysBack)
{
	if (Model.bGuildNameFocus == bFocus)
	{
		return;
	}
	Model.bGuildNameFocus = bFocus;
	if (bFocus)
	{
		Model.GuildSelected = INDEX_NONE;
		Model.GuildError.Reset();
	}
	else if (bGiveKeysBack && FSlateApplication::IsInitialized())
	{
		// The keys go back to the game: W walks again. (Not when the focus was taken away, to the chat's line: it is on its way there.)
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void UBSUISubsystem::TypeGuildName(TCHAR Character)
{
	// Letters and single spaces, 24 at most; the first letter of each word is made a capital as it is typed.
	if (!Model.bGuildOpen || !Model.GuildCurrent.IsEmpty() || Model.GuildName.Len() >= 24)
	{
		return;
	}
	if (Character == TEXT(' '))
	{
		if (!Model.GuildName.IsEmpty() && !Model.GuildName.EndsWith(TEXT(" ")))
		{
			Model.GuildName.AppendChar(TEXT(' '));
		}
	}
	else if (FChar::IsAlpha(Character))
	{
		Model.GuildName.AppendChar((Model.GuildName.IsEmpty() || Model.GuildName.EndsWith(TEXT(" "))) ? FChar::ToUpper(Character) : Character);
	}
	Model.GuildError.Reset();
}

void UBSUISubsystem::EraseGuildName()
{
	if (!Model.GuildName.IsEmpty())
	{
		Model.GuildName.LeftChopInline(1);
	}
	Model.GuildError.Reset();
}

FString UBSUISubsystem::GuildNameProblem(const FString& Typed) const
{
	const FString Name = Typed.TrimStartAndEnd();
	if (Model.GuildRows.Num() == 0)
	{
		return BSLOC("The ledger cannot be read now.");   // its names are not known: none can be told from a new one
	}
	if (Name.Len() < 3 || Name.Len() > 24)
	{
		return BSLOC("A guild's name has 3 to 24 letters and spaces.");
	}
	for (const TCHAR Character : Name)
	{
		if (!FChar::IsAlpha(Character) && Character != TEXT(' '))
		{
			return BSLOC("Only letters and spaces.");
		}
	}
	for (const FBSUIGuildRow& Row : Model.GuildRows)
	{
		if (Row.Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return BSFMT("{Guild} is in the ledger already: sign under its banner.", { TEXT("Guild"), Row.Name });
		}
	}
	return FString();
}

void UBSUISubsystem::AfterGuildJoined(const FString& Line)
{
	AddChatLine(Line, TEXT("chat.system"), false);
	PlaySound(TEXT("quest_accept"));
	// The quest that asks for a guild counts at once: he stands at the ledger.
	NoteGuildChanged();
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a guild joined"));
	}
}

void UBSUISubsystem::AfterGuildLeft(const FString& Line)
{
	AddChatLine(Line, TEXT("chat.system"), false);
	PlaySound(TEXT("click"));
	if (Model.bGuildOpen)
	{
		SetGuildNameFocus(false);
		Model.GuildName.Reset();
		Model.GuildError.Reset();
		Model.GuildSelected = INDEX_NONE;
		Model.GuildAsk = 0;
		FillGuildRows();   // his row is no longer his, and its count is one less
	}
	if (UBSSaveSubsystem* Save = UBSSaveSubsystem::Get(this))
	{
		Save->RequestSave(TEXT("a guild left"));
	}
}

bool UBSUISubsystem::AfterGuildAsked()
{
	// Online the server signs (UBSQuestSubsystem::AskGuild): the book shows his guild when the server's word of it comes
	// (UpdateGuild sees his identity change), and the quests say the line or the red one with the server's answer.
	SetGuildNameFocus(false);
	Model.GuildName.Reset();
	Model.GuildError.Reset();
	Model.GuildSelected = INDEX_NONE;
	Model.GuildAsk = 0;
	Model.GuildGateAt = -1000.0;
	PlaySound(TEXT("click"));
	return true;
}

int32 UBSUISubsystem::GetGuildAsk() const
{
	const UBSQuestSettings* Rules = UBSQuestSettings::Get();
	return (Model.GuildAsk != 0 && Model.Now - Model.GuildAskedAt < Rules->GuildConfirmSeconds) ? Model.GuildAsk : 0;
}

bool UBSUISubsystem::GuildInviteRefused()
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	FString Why;
	if (Quests && Quests->MayJoinGuild(Why))
	{
		return false;
	}
	if (!Quests)
	{
		Why = BSLOC("The ledger cannot be signed now.");   // no rules to ask: nobody is signed in
	}
	AddChatLine(Why, TEXT("chat.system"), false);
	PlaySound(TEXT("error"));
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: a guild's invitation is refused by the guild book's rules: %s"), *Why);
	return true;
}

bool UBSUISubsystem::JoinGuild()
{
	ACharacter* Hero = GetHero();
	UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Hero || !AI || !Quests || !Model.bGuildOpen || !IsAtGuildLedger(Quests))
	{
		return false;
	}
	if (!Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild.IsEmpty())
	{
		return SwitchGuild();   // a member's Join is the switch to the chosen guild
	}
	FString Why;
	if (!Quests->MayJoinGuild(Why))
	{
		// The wait after a leave is not copied: the book's own line counts it down (GuildGate).
		Model.GuildError = Quests->GetGuildWaitLeft() > 0.0 ? FString() : Why;
		Model.GuildGateAt = -1000.0;
		PlaySound(TEXT("error"));
		return false;
	}
	if (!Model.GuildRows.IsValidIndex(Model.GuildSelected))
	{
		Model.GuildError = BSLOC("Choose a guild first.");
		return false;
	}
	const FString Name = Model.GuildRows[Model.GuildSelected].Name;
	if (Quests->AskGuild(TEXT("join"), Name))
	{
		return AfterGuildAsked();   // online (online-a-001): the server signs him in, and its answer says so
	}
	if (!AI->SetPlayerGuild(Name, TEXT("signed under its banner in the ledger")) || Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild != Name)
	{
		Model.GuildError = BSLOC("The ledger cannot be signed now.");
		return false;
	}
	AfterGuildJoined(BSFMT("You have joined <{Guild}>.", { TEXT("Guild"), Name }));
	return true;
}

bool UBSUISubsystem::FoundGuild()
{
	ACharacter* Hero = GetHero();
	UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Hero || !AI || !Quests || !Model.bGuildOpen || !IsAtGuildLedger(Quests))
	{
		return false;
	}
	if (!Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild.IsEmpty())
	{
		Model.GuildError = BSFMT("You stand under the banner of {Guild} already.", { TEXT("Guild"), Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild });
		return false;
	}
	FString Why;
	if (!Quests->MayJoinGuild(Why))
	{
		// The wait after a leave is not copied: the book's own line counts it down (GuildGate).
		Model.GuildError = Quests->GetGuildWaitLeft() > 0.0 ? FString() : Why;
		Model.GuildGateAt = -1000.0;
		PlaySound(TEXT("error"));
		return false;
	}
	Model.GuildError = GuildNameProblem(Model.GuildName);
	if (!Model.GuildError.IsEmpty())
	{
		PlaySound(TEXT("error"));
		return false;
	}
	const FString Name = Model.GuildName.TrimStartAndEnd();
	if (Quests->AskGuild(TEXT("found"), Name))
	{
		return AfterGuildAsked();
	}
	if (!AI->SetPlayerGuild(Name, TEXT("founded at the ledger")) || Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild != Name)
	{
		Model.GuildError = BSLOC("The ledger cannot be signed now.");
		return false;
	}
	AfterGuildJoined(BSFMT("You have founded <{Guild}>.", FBSArg::Plain(TEXT("Guild"), Name)));
	return true;
}

bool UBSUISubsystem::LeaveGuild()
{
	ACharacter* Hero = GetHero();
	UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Hero || !AI || !Quests || !Model.bGuildOpen || !IsAtGuildLedger(Quests))
	{
		return false;
	}
	if (!FBSNet::RunsWorldRules(GetWorld()) && !Quests->IsKindOpen(TEXT("guild")))
	{
		Model.GuildError = BSLOC("The guild book cannot be signed here.");
		return false;
	}
	const FString Was = Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild;
	if (Was.IsEmpty())
	{
		Model.GuildError = BSLOC("You are in no guild.");
		return false;
	}
	// The first click asks: the button says what the second will do (as the quest log's Abandon does).
	if (GetGuildAsk() != 1 || Model.GuildAskedFrom != Was)
	{
		Model.GuildAsk = 1;
		Model.GuildAskedAt = Model.Now;
		Model.GuildAskedFrom = Was;
		Model.GuildSelected = INDEX_NONE;
		Model.GuildError.Reset();
		return false;
	}
	Model.GuildAsk = 0;
	if (Quests->AskGuild(TEXT("leave"), Was))
	{
		return AfterGuildAsked();
	}
	// A guild he founded is not one of the design's: nobody else is under its banner, so it closes with him.
	const bool bFounded = !Model.GuildRows.ContainsByPredicate([&Was](const FBSUIGuildRow& Row) { return Row.Name.Equals(Was, ESearchCase::IgnoreCase); });
	if (!AI->ClearPlayerGuild(bFounded ? TEXT("left in the guild book; the guild he founded is closed") : TEXT("left in the guild book"))
		|| !Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild.IsEmpty())
	{
		Model.GuildError = BSLOC("The ledger cannot be signed now.");
		return false;
	}
	Quests->NoteGuildLeft();
	AfterGuildLeft(bFounded
		? BSFMT("You have left <{Guild}>. Nobody is under its banner now: it is closed, and its name is free again.", FBSArg::Typed(TEXT("Guild"), Was))
		: BSFMT("You have left <{Guild}>.", { TEXT("Guild"), Was }));
	return true;
}

bool UBSUISubsystem::SwitchGuild()
{
	ACharacter* Hero = GetHero();
	UBSAIPlayerSubsystem* AI = UBSAIPlayerSubsystem::Get(this);
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Hero || !AI || !Quests || !Model.bGuildOpen || !IsAtGuildLedger(Quests))
	{
		return false;
	}
	const FString Was = Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild;
	if (Was.IsEmpty())
	{
		return JoinGuild();
	}
	if (!Model.GuildRows.IsValidIndex(Model.GuildSelected) || Model.GuildRows[Model.GuildSelected].bCurrent)
	{
		Model.GuildError = BSLOC("Choose the guild to switch to.");
		return false;
	}
	FString Why;
	if (!Quests->MayJoinGuild(Why))
	{
		// The wait after a leave is not copied: the book's own line counts it down (GuildGate).
		Model.GuildError = Quests->GetGuildWaitLeft() > 0.0 ? FString() : Why;
		Model.GuildGateAt = -1000.0;
		PlaySound(TEXT("error"));
		return false;
	}
	if (GetGuildAsk() != 2)
	{
		Model.GuildAsk = 2;
		Model.GuildAskedAt = Model.Now;
		Model.GuildAskedFrom = Was;
		Model.GuildAskedTo = Model.GuildRows[Model.GuildSelected].Name;
		Model.GuildError.Reset();
		return false;
	}
	Model.GuildAsk = 0;
	const FString Name = Model.GuildRows[Model.GuildSelected].Name;
	// The second click does what the first asked: the same guild left, for the same one (the judge's read of 3 Dec).
	if (Was != Model.GuildAskedFrom || Name != Model.GuildAskedTo)
	{
		Model.GuildError = BSLOC("Choose the guild to switch to.");
		return false;
	}
	if (Quests->AskGuild(TEXT("switch"), Name))
	{
		return AfterGuildAsked();
	}
	const bool bFounded = !Model.GuildRows.ContainsByPredicate([&Was](const FBSUIGuildRow& Row) { return Row.Name.Equals(Was, ESearchCase::IgnoreCase); });
	// One step: the new guild's name is written over the old one, and only then does the wait after a leave begin. A
	// switch that fails leaves him under his old banner, with nothing changed and nothing saved.
	if (!AI->SetPlayerGuild(Name, FString::Printf(TEXT("switched to it from <%s> in the guild book"), *Was)) || Cast<IBSHeroPawn>(Hero)->GetIdentity().Guild != Name)
	{
		Model.GuildError = BSLOC("The ledger cannot be signed now.");
		return false;
	}
	Quests->NoteGuildLeft();   // a switch is a leave: the wait begins
	AfterGuildJoined(bFounded
		? BSFMT("You have left <{Old}>, which is closed now, and joined <{Guild}>.", FBSArg::Typed(TEXT("Old"), Was), { TEXT("Guild"), Name })
		: BSFMT("You have left <{Old}> and joined <{Guild}>.", { TEXT("Old"), Was }, { TEXT("Guild"), Name }));
	return true;
}

bool UBSUISubsystem::OffersGuildBook(FName NpcId) const
{
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	return Quests && Quests->OffersGuildBook(NpcId);
}

bool UBSUISubsystem::OpenGuildBookFrom(FName NpcId)
{
	UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	if (!Quests || !People || !Quests->OffersGuildBook(NpcId))
	{
		return false;
	}
	FVector At;
	if (const ABSNpcCharacter* Body = People->FindNpc(NpcId))
	{
		At = Body->GetActorLocation();
	}
	else if (!People->GetNpcLocation(NpcId, At))
	{
		return false;
	}
	// Her window is put by (an offer is declined: she offers it again when asked) and the book opens where she stands.
	// Where the book cannot open (online, while the guild book is shut there), her window stays and nothing is said to
	// have opened.
	if (!FBSNet::RunsWorldRules(GetWorld()) && !Quests->IsKindOpen(TEXT("guild")))
	{
		return false;
	}
	CloseQuestDialog();
	Quests->OpenGuildBookAt(At);
	if (!Quests->HasGuildLedger())
	{
		return false;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Interface: %s opens the guild book from her window"), *NpcId.ToString());
	return true;
}
