// What AI players say and how they answer the player: prepared lines at a believable pace, greetings, invites.
#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSChatSubsystem.h"
#include "BSActionAnimator.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BSLoadingSubsystem.h"
#include "BSMountComponent.h"
#include "BSQuestSubsystem.h"
#include "BSText.h"
#include "Components/SkeletalMeshComponent.h"
#include "BrokenSky.h"
#include "BSPartyQuestion.h"

namespace
{
	// The situations of the design's lines.json that the code speaks in.
	const FName SitArriving(TEXT("arriving"));
	const FName SitLeaving(TEXT("leaving"));
	const FName SitGreetPlayer(TEXT("greet_player"));
	const FName SitPlayerMount(TEXT("player_mount"));
	const FName SitGuildChat(TEXT("guild_chat"));
	const FName SitGuildRecruit(TEXT("guild_recruit"));
	const FName SitInvite(TEXT("invite_player"));
	const FName SitGuildInvite(TEXT("guild_invite_player"));
	const FName SitWhisperMisc(TEXT("whisper_misc"));
	// Not in the design: said only if a file has them (the test lines do).
	const FName SitDodge(TEXT("dodge"));
	const FName SitLogin(TEXT("login"));
	const FName SitLogout(TEXT("logout"));

	const FName EmoteWave(TEXT("wave"));
	const FName EmoteBow(TEXT("bow"));
	const FName EmoteSalute(TEXT("salute"));
	const FName EmoteCheer(TEXT("cheer"));
	const FName EmoteLook(TEXT("look"));
	const FName EmoteDodge(TEXT("dodge"));
	const FName EmoteLaughName(TEXT("laugh"));
	const FName EmoteDance(TEXT("dance"));
	const FName EmoteSitDown(TEXT("sit"));
}

void UBSAIPlayerSubsystem::RegisterLineAliases()
{
	// Other words a hand-made file may use for the design's situations. Pick(design name) draws from all of them.
	auto Alias = [this](const FName& Canonical, std::initializer_list<const TCHAR*> Others)
	{
		for (const TCHAR* Other : Others)
		{
			Lines.AddAlias(Canonical, FName(Other));
		}
	};
	Alias(SitGuildRecruit, { TEXT("recruiting"), TEXT("recruit"), TEXT("guild_recruiting") });
	Alias(SitGreetPlayer, { TEXT("greet"), TEXT("greeting"), TEXT("greetings") });
	Alias(SitPlayerMount, { TEXT("ride_past"), TEXT("player_rides_past"), TEXT("mount_reaction") });
	Alias(SitInvite, { TEXT("invite"), TEXT("group_invite"), TEXT("party_invite") });
	Alias(FName(TEXT("nothing_in_particular")), { TEXT("small_talk"), TEXT("smalltalk"), TEXT("say") });
	Alias(FName(TEXT("selling")), { TEXT("trade"), TEXT("wts") });
}

float UBSAIPlayerSubsystem::ReactionChance(const TCHAR* Id, float Default) const
{
	const FBSAIReactionTuning* Tuning = Data.Reactions.Find(FName(Id));
	return (Tuning && Tuning->Chance >= 0.f) ? Tuning->Chance : Default;
}

float UBSAIPlayerSubsystem::ReactionCooldown(const TCHAR* Id, float Default) const
{
	const FBSAIReactionTuning* Tuning = Data.Reactions.Find(FName(Id));
	return (Tuning && Tuning->Cooldown >= 0.f) ? Tuning->Cooldown : Default;
}

void UBSAIPlayerSubsystem::DeriveZoneTopics()
{
	// What a kind of hero says in the zone channel: the situations of its routine (and its own topics) that have zone lines.
	ZoneTopicsByArchetype.Reset();
	for (const TPair<FName, FBSAIArchetype>& Pair : Data.Archetypes)
	{
		TArray<FName> Topics;
		for (const FBSAIRoutine& Routine : Pair.Value.Routines)
		{
			for (const FBSAIRoutineStep& Step : Routine.Steps)
			{
				for (const FName& Situation : Step.Says)
				{
					if (Lines.Has(Situation, true, EBSChatChannel::Zone))
					{
						Topics.AddUnique(Situation);
					}
				}
			}
		}
		for (const TPair<FName, float>& Topic : Pair.Value.ZoneTopics)
		{
			if (Topic.Value > 0.f && Lines.Has(Topic.Key, true, EBSChatChannel::Zone))
			{
				Topics.AddUnique(Topic.Key);
			}
		}
		if (Topics.Num() > 0)
		{
			ZoneTopicsByArchetype.Add(Pair.Key, Topics);
		}
	}
}

bool UBSAIPlayerSubsystem::InEarshot(const FBSAIPlayer& P) const
{
	const float Radius = UBSChatSettings::Get()->SayRadius;
	if (bServerCrowd)
	{
		return ServerHeroes.ContainsByPredicate([&P, Radius](const TPair<FString, FVector>& Hero) { return FVector::DistSquared(P.Pos, Hero.Value) <= FMath::Square(Radius); });
	}
	return bHasPlayer && FVector::DistSquared(P.Pos, PlayerPos) <= FMath::Square(Radius);
}

FString UBSAIPlayerSubsystem::PlaceNameOf(const FBSAIPlayer& P) const
{
	return Graph.Places.IsValidIndex(P.Area) ? Graph.Places[P.Area].DisplayName : FString();
}

FBSLineContext UBSAIPlayerSubsystem::MakeContext(const FBSAIPlayer& P, bool bGuildMateForName) const
{
	FBSLineContext Context;
	Context.Speaker = &P.Entry.Identity;
	Context.Archetype = P.Entry.Archetype;
	Context.Voice = P.Entry.Voice;
	Context.SpeakerGuildId = P.Entry.GuildId;
	Context.PlayerName = PlayerIdentity.Name;
	Context.PlayerMountId = PlayerMountDesignId;
	// Game names that fill a line's {mount} and {place}: in the player's language (only ever put into the text).
	Context.PlayerMountName = FBSText::Tr(PlayerMountName);
	Context.Place = FBSText::Tr(PlaceNameOf(P));
	Context.Now = Now;
	// {name}: another AI player, a guild mate in guild chat.
	for (int32 Try = 0; Try < 12 && Players.Num() > 1; ++Try)
	{
		const FBSAIPlayer& Other = Players[Random.RandRange(0, Players.Num() - 1)];
		if (Other.bOnline && Other.Id != P.Id && (!bGuildMateForName || Try >= 8 || Other.Entry.GuildId == P.Entry.GuildId))
		{
			Context.OtherName = Other.Entry.Identity.Name;
			break;
		}
	}
	return Context;
}

bool UBSAIPlayerSubsystem::Speak(FBSAIPlayer& P, FName Situation, EBSChatChannel Channel, const FString& Target)
{
	UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	if (!Chat || !P.bOnline || bFastForwarding || !PartRunsHere(EBSAIOnlinePart::Chat))
	{
		return false;
	}
	if (bServerCrowd)
	{
		return ServerSay(P, FString(), false, Situation, Channel, nullptr);   // (to every player who hears it: BSAIPlayerChatOnline.cpp)
	}
	// A say nobody hears is not drawn: the line stays in its deck for when someone listens.
	const bool bLocal = (Channel == EBSChatChannel::Say || Channel == EBSChatChannel::Emote);
	if (bLocal && !InEarshot(P))
	{
		return false;
	}

	FBSLineContext Context = MakeContext(P, Channel == EBSChatChannel::Guild);
	Context.Target = Target;
	// A greeting in the square after the flight home: by his title ("hey Saelis the Windborne").
	if (Situation == SitGreetPlayer && !PlayerGreetName.IsEmpty() && FVector::DistSquared2D(P.Pos, PlayerGreetAround) <= FMath::Square(PlayerGreetRadius))
	{
		Context.PlayerName = PlayerGreetName;
	}

	FString Text;
	FBSChatLine Line;
	if (!Lines.Pick(Situation, Context, Random, Text, &Line, true, Channel))
	{
		return false;
	}
	const FVector Mouth = P.Pos + FVector(0.f, 0.f, 150.f);
	NoteShutRan(EBSAIOnlinePart::Chat, P.Entry.Identity.Name, TEXT("speaks in the chat"));
	const bool bHeard = Chat->PostFrom(P.Entry.Identity, Channel, Text, &Mouth, P.Id, Channel == EBSChatChannel::Whisper ? PlayerIdentity.Name : FString());
	P.LastSpoke = Now;
	if (Channel == EBSChatChannel::Zone)
	{
		LastZoneLine = Now;
	}
	else if (Channel == EBSChatChannel::Say && bHeard)
	{
		LastSayHeard = Now;
	}
	if (Channel == EBSChatChannel::Say)
	{
		// He turns to whom he talks to: the nearest who stands by (unless he looks at something already: the player he greets).
		FaceListener(P);
	}
	if (!Line.Emote.IsNone())
	{
		OnEmote.Broadcast(P.Id, P.Hero.Get(), Line.Emote, nullptr);
	}
	return bHeard;
}

void UBSAIPlayerSubsystem::SpeakLater(FBSAIPlayer& P, FName Situation, EBSChatChannel Channel, float Delay)
{
	FBSAIPendingLine Pending;
	Pending.Time = Now + Delay;
	Pending.Speaker = P.Id;
	Pending.Situation = Situation;
	Pending.Channel = Channel;
	PendingLines.Add(Pending);
}

void UBSAIPlayerSubsystem::SpeakWords(FBSAIPlayer& P, const FString& Words, EBSChatChannel Channel, float Delay)
{
	FBSAIPendingLine Pending;
	Pending.Time = Now + Delay;
	Pending.Speaker = P.Id;
	Pending.Channel = Channel;
	Pending.Text = Words;
	PendingLines.Add(Pending);
}

void UBSAIPlayerSubsystem::SayFromStep(FBSAIPlayer& P)
{
	// Now and then a hero who stands or sits somewhere says something aloud, from what its step may say.
	P.NextSay = Now + Random.FRandRange(Settings->SayMinGap, FMath::Max(Settings->SayMaxGap, Settings->SayMinGap));
	if (P.Says.Num() == 0 || bTalkHeld || !InEarshot(P))
	{
		return;
	}
	if (Now - LastSayNear(P) < Settings->SayHeardMinGap)
	{
		// Someone near has just spoken: this one holds its thought a little.
		P.NextSay = Now + Random.FRandRange(Settings->SayHeardMinGap, Settings->SayHeardMinGap * 4.f + 4.f);
		return;
	}
	const int32 First = Random.RandRange(0, P.Says.Num() - 1);
	for (int32 Offset = 0; Offset < P.Says.Num(); ++Offset)
	{
		// Only what is said aloud: the zone, guild and party lines of the same situations have their own pace.
		if (Speak(P, P.Says[(First + Offset) % P.Says.Num()], EBSChatChannel::Say))
		{
			return;
		}
	}
}

bool UBSAIPlayerSubsystem::FindNearestSeated(FVector& OutFeet, float& OutYaw, FString& OutName) const
{
	const ACharacter* Player = PlayerHero.Get();
	double BestSquared = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSAIPlayerController* Controller = P.bOnline ? P.Controller.Get() : nullptr;
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!Player || !Controller || !Hero || !Controller->IsSeated())
		{
			continue;
		}
		const double Squared = FVector::DistSquared2D(Hero->GetActorLocation(), Player->GetActorLocation());
		if (Squared < BestSquared)
		{
			BestSquared = Squared;
			OutFeet = Controller->GetFeet();
			OutYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
			OutName = P.Entry.Identity.Name;
			bFound = true;
		}
	}
	return bFound;
}

bool UBSAIPlayerSubsystem::EmoteNearest(FName EmoteName, float Radius, FVector* OutWhere, float* OutYaw, bool bPreferAlone)
{
	const ACharacter* Player = PlayerHero.Get();
	if (!Player || !bRunning)
	{
		return false;
	}
	FBSAIPlayer* Best = nullptr;
	double BestSquared = FMath::Square(static_cast<double>(Radius));
	int32 BestCrowd = MAX_int32;
	for (FBSAIPlayer& P : Players)
	{
		const ABSHeroCharacter* Hero = P.Hero.Get();
		if (!P.bOnline || !Hero || P.Level != EBSAISimLevel::Full || P.Pose == EBSAIPose::Sitting || P.bMounted || Hero->GetVelocity().SizeSquared2D() > FMath::Square(20.0))
		{
			continue;
		}
		const double Squared = FVector::DistSquared2D(Hero->GetActorLocation(), Player->GetActorLocation());
		if (Squared > FMath::Square(static_cast<double>(Radius)))
		{
			continue;
		}
		int32 Crowd = 0;
		if (bPreferAlone)
		{
			Crowd += Squared < FMath::Square(300.0) ? 1 : 0;
			for (const FBSAIPlayer& Other : Players)
			{
				const ABSHeroCharacter* Body = Other.Hero.Get();
				Crowd += (Body && Body != Hero && FVector::DistSquared2D(Body->GetActorLocation(), Hero->GetActorLocation()) < FMath::Square(300.0)) ? 1 : 0;
			}
		}
		if (Crowd < BestCrowd || (Crowd == BestCrowd && Squared < BestSquared))
		{
			BestCrowd = Crowd;
			BestSquared = Squared;
			Best = &P;
		}
	}
	if (!Best)
	{
		return false;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: %s, %.0f cm from the player, is asked for '%s'"), *Best->Entry.Identity.Name, FMath::Sqrt(BestSquared), *EmoteName.ToString());
	if (OutWhere)
	{
		*OutWhere = Best->Hero->GetActorLocation();
	}
	if (OutYaw)
	{
		*OutYaw = static_cast<float>(Best->Hero->GetActorRotation().Yaw);
	}
	Emote(*Best, EmoteName, true);
	return true;
}

void UBSAIPlayerSubsystem::Emote(FBSAIPlayer& P, FName EmoteName, bool bAtPlayer)
{
	if (bServerCrowd && EmoteName == EmoteSitDown)
	{
		return;   // (his thinking step begins and ends it with his pose, ServerSit; on a seat of the level, TickSeat)
	}
	if (!PartRunsHere(EBSAIOnlinePart::Emotes))
	{
		return;   // (a joined client runs no crowd; a server's emotes can be shut: bEmotesOnServer)
	}
	if (bServerCrowd)
	{
		// Not his controller's clip, which no client would see: his hero's emote component (BSAIPlayerEmotesOnline.cpp).
		if (ServerEmote(P, EmoteName) == EBSEmoteRefusal::None && PartRunsHere(EBSAIOnlinePart::Chat, false)
			&& (EmoteName == EmoteLaughName || EmoteName == EmoteDance || EmoteName == EmoteCheer))
		{
			FBSNetCrowdChat::SendEmote(GetWorld(), P.Entry.Identity, P.Pos, EmoteName, nullptr);   // ("Corin laughs.")
		}
		return;
	}
	OnEmote.Broadcast(P.Id, P.Hero.Get(), EmoteName, bAtPlayer ? PlayerHero.Get() : nullptr);

	// The chat shows an emote aimed at the player, and a laugh, a dance or a cheer nearby; nobody announces sitting down.
	if (bAtPlayer)
	{
		Speak(P, FName(*(FString(TEXT("emote_")) + EmoteName.ToString())), EBSChatChannel::Emote);
	}
	else if (EmoteName == EmoteLaughName || EmoteName == EmoteDance || EmoteName == EmoteCheer)
	{
		Speak(P, FName(*(FString(TEXT("emote_")) + EmoteName.ToString() + TEXT("_other"))), EBSChatChannel::Emote);
	}
}

void UBSAIPlayerSubsystem::Announce(const FBSAIPlayer& P, bool bLogin)
{
	UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	if (!Chat || bServerCrowd)
	{
		return;   // (a server tells nobody who of the crowd comes and goes)
	}
	const EBSAIAnnounce Who = Settings->AnnounceLogins;
	if (Who == EBSAIAnnounce::Nobody || bFastForwarding || !PartRunsHere(EBSAIOnlinePart::Chat))
	{
		return;
	}
	if (Who == EBSAIAnnounce::GuildAndParty)
	{
		const bool bGuildMate = !PlayerIdentity.Guild.IsEmpty() && PlayerIdentity.Guild == P.Entry.Identity.Guild;
		if (!bGuildMate && !P.bInPlayerParty)
		{
			return;
		}
	}
	FBSLineContext Context;
	Context.Speaker = &P.Entry.Identity;
	Context.Now = Now;
	FString Text;
	if (!Lines.Pick(bLogin ? SitLogin : SitLogout, Context, Random, Text, nullptr, true, EBSChatChannel::System, true))
	{
		Text = bLogin ? BSFMT("{Name} has come online.", FBSArg::Plain(TEXT("Name"), P.Entry.Identity.Name))
			: BSFMT("{Name} has gone offline.", FBSArg::Plain(TEXT("Name"), P.Entry.Identity.Name));
	}
	NoteShutRan(EBSAIOnlinePart::Chat, P.Entry.Identity.Name, TEXT("is told in the chat as coming or going"));
	Chat->PostSystem(Text);
}

void UBSAIPlayerSubsystem::LookAtPlayer(FBSAIPlayer& P, float Seconds)
{
	P.LookAt = PlayerPos + FVector(0.f, 0.f, 160.f);
	P.LookUntil = Now + Seconds;
	if (ABSHeroCharacter* Hero = P.Hero.Get())
	{
		Hero->SetLookAt(P.LookAt);
	}
}

int32 UBSAIPlayerSubsystem::PickZoneSpeaker()
{
	if (OnlineCount <= 0)
	{
		return INDEX_NONE;
	}
	// Someone who has something to say in the zone channel and has not just said it.
	for (int32 Try = 0; Try < 60; ++Try)
	{
		const FBSAIPlayer& P = Players[Random.RandRange(0, Players.Num() - 1)];
		if (!P.bOnline || P.Activity == EBSAIActivity::LoggingOut || Now - P.LastSpoke < Settings->SpeakerRestSeconds
			|| !ZoneTopicsByArchetype.Contains(P.Entry.Archetype))
		{
			continue;
		}
		const float Chattiness = P.Archetype ? P.Archetype->Chattiness : 0.5f;
		if (Random.FRand() < FMath::Max(Chattiness, 0.05f) * 2.f)
		{
			return P.Id;
		}
	}
	return INDEX_NONE;
}

bool UBSAIPlayerSubsystem::StartConversation(EBSChatChannel Channel, const TArray<int32>* Among)
{
	FBSChatConversation* Conversation = Lines.PickConversation(Channel, Now, Random);
	if (!Conversation)
	{
		return false;
	}
	// A speaker for every turn: of the voice the turn is written in if someone has it, never the same hero twice running.
	TArray<int32, TInlineAllocator<4>> Speakers;
	for (const FBSChatTurn& Turn : Conversation->Turns)
	{
		int32 Chosen = INDEX_NONE;
		int32 Fallback = INDEX_NONE;
		const int32 Tries = Among ? Among->Num() * 3 : 80;
		for (int32 Try = 0; Try < Tries && Chosen == INDEX_NONE; ++Try)
		{
			const int32 Id = Among ? (*Among)[Random.RandRange(0, Among->Num() - 1)] : Random.RandRange(0, Players.Num() - 1);
			const FBSAIPlayer& P = Players[Id];
			if (!P.bOnline || P.Activity == EBSAIActivity::LoggingOut || Speakers.Contains(Id))
			{
				continue;
			}
			if (Channel == EBSChatChannel::Guild && P.Entry.Identity.Guild != PlayerIdentity.Guild)
			{
				continue;
			}
			if (P.Entry.Voice == Turn.Voice)
			{
				Chosen = Id;
			}
			else if (Fallback == INDEX_NONE)
			{
				Fallback = Id;
			}
		}
		if (Chosen == INDEX_NONE)
		{
			Chosen = Fallback;
		}
		if (Chosen == INDEX_NONE)
		{
			return false;
		}
		Speakers.Add(Chosen);
	}

	float Delay = 0.f;
	for (int32 Index = 0; Index < Conversation->Turns.Num(); ++Index)
	{
		SpeakWords(Players[Speakers[Index]], Conversation->Turns[Index].Text, Channel, Delay);
		Delay += Random.FRandRange(Settings->ReplyMinSeconds, FMath::Max(Settings->ReplyMaxSeconds, Settings->ReplyMinSeconds));
	}
	Conversation->LastUsed = Now;
	return true;
}

void UBSAIPlayerSubsystem::UpdateChat()
{
	if (!PartRunsHere(EBSAIOnlinePart::Chat, false))
	{
		PendingLines.Reset();
		return;   // (a joined client runs no crowd; a server's talk can be shut: bChatOnServer)
	}
	if (bServerCrowd && ServerHeroes.Num() == 0)
	{
		PendingLines.Reset();
		return;   // nobody is there to hear it
	}
	UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);

	// Lines that waited for their moment.
	for (int32 Index = PendingLines.Num() - 1; Index >= 0; --Index)
	{
		if (Now < PendingLines[Index].Time)
		{
			continue;
		}
		// A hello in the zone channel waits its turn if someone has just spoken there.
		if (PendingLines[Index].Channel == EBSChatChannel::Zone && PendingLines[Index].Text.IsEmpty() && Now - LastZoneLine < 6.0)
		{
			PendingLines[Index].Time = Now + 6.0;
			continue;
		}
		const FBSAIPendingLine Pending = PendingLines[Index];
		PendingLines.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		if (!Players.IsValidIndex(Pending.Speaker) || !Players[Pending.Speaker].bOnline)
		{
			continue;
		}
		if (bTalkHeld && Pending.Channel != EBSChatChannel::Whisper)
		{
			continue;   // (a test holds the crowd's talk: a question it asked for gets no answer either)
		}
		FBSAIPlayer& Speaker = Players[Pending.Speaker];
		if (bServerCrowd)
		{
			if (Pending.Channel != EBSChatChannel::Whisper || Pending.To.IsValid())
			{
				ServerSay(Speaker, Pending.Text, false, Pending.Situation, Pending.Channel, Pending.To.Get());
			}
		}
		else if (Pending.Text.IsEmpty())
		{
			Speak(Speaker, Pending.Situation, Pending.Channel);
		}
		else if (Chat && (Pending.Channel != EBSChatChannel::Say || InEarshot(Speaker)))
		{
			// Words chosen earlier: a turn of a prepared exchange.
			FString Text;
			// The turn's words are looked up whole before their placeholders are filled.
			if (Lines.FillText(FBSText::Tr(Pending.Text), MakeContext(Speaker, Pending.Channel == EBSChatChannel::Guild), Text))
			{
				const FVector Mouth = Speaker.Pos + FVector(0.f, 0.f, 150.f);
				NoteShutRan(EBSAIOnlinePart::Chat, Speaker.Entry.Identity.Name, TEXT("speaks in the chat"));
				Chat->PostFrom(Speaker.Entry.Identity, Pending.Channel, Text, &Mouth, Speaker.Id);
				Lines.NoteSaid(Text, Now);
				Speaker.LastSpoke = Now;
				if (Pending.Channel == EBSChatChannel::Zone)
				{
					LastZoneLine = Now;
					// The answer is a line too: the next voice waits its whole gap after it.
					const float Crowd = FMath::Clamp(static_cast<float>(Settings->ZoneChatFullPopulation) / FMath::Max(OnlineCount, 1), 0.5f, 8.f);
					NextZoneChat = FMath::Max(NextZoneChat, Now + Settings->ZoneChatMinGap * Crowd);
				}
			}
		}
	}

	// The zone channel: one voice every so often across the whole zone, slower when fewer are online.
	if (Now >= NextZoneChat && Now - LastZoneLine >= 6.0 && !bTalkHeld)
	{
		const float Crowd = FMath::Clamp(static_cast<float>(Settings->ZoneChatFullPopulation) / FMath::Max(OnlineCount, 1), 0.5f, 8.f);
		NextZoneChat = Now + Random.FRandRange(Settings->ZoneChatMinGap, FMath::Max(Settings->ZoneChatMaxGap, Settings->ZoneChatMinGap)) * Crowd;
		bool bSaid = false;
		if (Random.FRand() < Settings->ConversationChance)
		{
			// A question, and someone who knows the answer a few seconds later.
			bSaid = StartConversation(EBSChatChannel::Zone, nullptr);
			if (bSaid)
			{
				NextZoneChat += Settings->ReplyMaxSeconds;
			}
		}
		if (!bSaid)
		{
			const int32 SpeakerId = PickZoneSpeaker();
			if (SpeakerId != INDEX_NONE)
			{
				FBSAIPlayer& Speaker = Players[SpeakerId];
				const TArray<FName>& Topics = ZoneTopicsByArchetype[Speaker.Entry.Archetype];
				const int32 First = Random.RandRange(0, Topics.Num() - 1);
				for (int32 Offset = 0; Offset < Topics.Num() && !bSaid; ++Offset)
				{
					bSaid = Speak(Speaker, Topics[(First + Offset) % Topics.Num()], EBSChatChannel::Zone);
				}
			}
			if (!bSaid)
			{
				StartConversation(EBSChatChannel::Zone, nullptr);
			}
		}
	}

	if (bServerCrowd)
	{
		return;   // (the rest is about "the player": his guild, his invitations, a whisper to him)
	}
	// The guild channel, if the player is in a guild: its members talk among themselves.
	if (Now >= NextGuildChat)
	{
		NextGuildChat = Now + Random.FRandRange(Settings->GuildChatMinGap, FMath::Max(Settings->GuildChatMaxGap, Settings->GuildChatMinGap));
		if (!PlayerIdentity.Guild.IsEmpty())
		{
			TArray<int32> Mates;
			for (const FBSAIPlayer& P : Players)
			{
				if (P.bOnline && P.Entry.Identity.Guild == PlayerIdentity.Guild && Now - P.LastSpoke > 20.0)
				{
					Mates.Add(P.Id);
				}
			}
			if (Mates.Num() >= 3 && Random.FRand() < 0.2f && StartConversation(EBSChatChannel::Guild, &Mates))
			{
				NextGuildChat += Settings->ReplyMaxSeconds * 2.f;
			}
			else if (Mates.Num() > 0)
			{
				Speak(Players[Mates[Random.RandRange(0, Mates.Num() - 1)]], SitGuildChat, EBSChatChannel::Guild);
			}
		}
	}

	// A whispered group invite now and then; one that nobody answered lapses.
	if (PendingInvite != INDEX_NONE && Now >= InviteLapses)
	{
		PendingInvite = INDEX_NONE;
		bPendingInviteWholeParty = false;
	}
	if (PendingGuildInvite != INDEX_NONE && Now >= GuildInviteLapses)
	{
		PendingGuildInvite = INDEX_NONE;
	}
	if (Settings->InviteMinGap > 0.f && Now >= NextInvite)
	{
		NextInvite = Now + Random.FRandRange(Settings->InviteMinGap, FMath::Max(Settings->InviteMaxGap, Settings->InviteMinGap));
		InviteNow();
	}
	// The quest's own party asks a player who has the quest and comes to its gathering place (rx_party_invite). Looked
	// at every two seconds until it has asked; then the reaction's cooldown.
	if (!Settings->PartyInviteQuest.IsNone() && Now >= NextPartyInvite)
	{
		const double Before = NextPartyInvite;
		const bool bAsked = PartyInviteNow();
		// PartyInviteNow sets a longer wait itself when a party was there and could not speak.
		NextPartyInvite = bAsked ? Now + ReactionCooldown(TEXT("rx_party_invite"), Settings->PartyInviteGapSeconds) : FMath::Max(NextPartyInvite == Before ? 0.0 : NextPartyInvite, Now + 2.0);
	}

	// A stray whisper, as happens in a live game.
	if (Settings->StrayWhisperMinGap > 0.f && Now >= NextStrayWhisper)
	{
		NextStrayWhisper = Now + Random.FRandRange(Settings->StrayWhisperMinGap, FMath::Max(Settings->StrayWhisperMaxGap, Settings->StrayWhisperMinGap));
		for (int32 Try = 0; Try < 20 && bHasPlayer; ++Try)
		{
			FBSAIPlayer& P = Players[Random.RandRange(0, Players.Num() - 1)];
			if (P.bOnline && !P.bInPlayerParty && Speak(P, SitWhisperMisc, EBSChatChannel::Whisper))
			{
				break;
			}
		}
	}
}

bool UBSAIPlayerSubsystem::InviteNow()
{
	// (The player and four: one cap for single player's party and online's, FBSPartyRules::MostMembers.)
	if (!bHasPlayer || PendingInvite != INDEX_NONE || PlayerParty.Members.Num() + 1 >= FBSPartyRules::MostMembers)
	{
		return false;
	}
	// A party that is one short asks first (its leader speaks for it); else someone near who looks for a group.
	int32 Best = INDEX_NONE;
	float BestScore = TNumericLimits<float>::Max();
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.bInPlayerParty || P.Activity == EBSAIActivity::LoggingOut || P.Activity == EBSAIActivity::Follow || P.bGliding
			|| !P.Archetype || !P.Archetype->bInvites)
		{
			continue;
		}
		const bool bLeads = Parties.IsValidIndex(P.Party) && Parties[P.Party].Leader == P.Id && Parties[P.Party].Members.Num() < 3;
		const float Score = static_cast<float>(FVector::Dist2D(P.Pos, PlayerPos)) * Random.FRandRange(0.6f, 1.4f) * (bLeads ? 0.25f : 1.f);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = P.Id;
		}
	}
	if (Best == INDEX_NONE || !Speak(Players[Best], SitInvite, EBSChatChannel::Whisper))
	{
		return false;
	}
	PendingInvite = Best;
	bPendingInviteWholeParty = false;
	InviteLapses = Now + Settings->InviteLapseSeconds;
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	OnInvite.Broadcast(Best, (Chat && Chat->GetHistory().Num() > 0) ? Chat->GetHistory().Last().Text : FString());
	return true;
}

bool UBSAIPlayerSubsystem::PartyInviteNow()
{
	if (!bHasPlayer || PendingInvite != INDEX_NONE || PlayerParty.Members.Num() > 0 || ReactionsWait())
	{
		return false;
	}
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
	if (!Quests || Quests->GetQuestState(Settings->PartyInviteQuest) != EBSQuestState::Active)
	{
		return false;
	}
	const int32 PlaceIndex = Graph.FindPlaceIndex(Settings->PartyInvitePlace);
	if (!Graph.Places.IsValidIndex(PlaceIndex) || FVector::DistSquared2D(Graph.Places[PlaceIndex].Centre, PlayerPos) > FMath::Square(static_cast<double>(Settings->PartyInviteRadius)))
	{
		return false;
	}
	// The nearest party of that kind with three or more in it and somebody in it who can say the words (its leader, or
	// a member whose voice has a line for it and who is himself within reach).
	auto CanSpeak = [this](int32 Id)
	{
		return Players.IsValidIndex(Id) && Players[Id].bOnline && !Players[Id].bInPlayerParty && Players[Id].Activity != EBSAIActivity::LoggingOut && !Players[Id].bGliding
			&& !Settings->PartyInviteOtherVoices.Contains(Players[Id].Entry.Voice)
			&& FVector::DistSquared2D(Players[Id].Pos, PlayerPos) <= FMath::Square(static_cast<double>(Settings->PartyInviteReach));
	};
	auto SpeakerOf = [this, &CanSpeak](const FBSAIParty& Party)
	{
		if (CanSpeak(Party.Leader))
		{
			return Party.Leader;
		}
		for (int32 MemberId : Party.Members)
		{
			if (CanSpeak(MemberId))
			{
				return MemberId;
			}
		}
		return static_cast<int32>(INDEX_NONE);
	};
	int32 BestParty = INDEX_NONE;
	double BestDistance = FMath::Square(static_cast<double>(Settings->PartyInviteReach));
	for (int32 Index = 0; Index < Parties.Num(); ++Index)
	{
		const FBSAIParty& Party = Parties[Index];
		if (!Party.bActive || !Players.IsValidIndex(Party.Leader) || Party.Members.Num() + 1 < 3)
		{
			continue;
		}
		const FBSAIPlayer& Leader = Players[Party.Leader];
		if (!Leader.bOnline || Leader.bInPlayerParty || Leader.Activity == EBSAIActivity::LoggingOut || Leader.bGliding || Leader.Entry.Archetype != Settings->PartyInviteArchetype)
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(Leader.Pos, PlayerPos);
		if (Distance < BestDistance && SpeakerOf(Party) != INDEX_NONE)
		{
			BestDistance = Distance;
			BestParty = Index;
		}
	}
	if (BestParty == INDEX_NONE)
	{
		return false;
	}
	if (Random.FRand() > ReactionChance(TEXT("rx_party_invite"), 1.f))
	{
		return true;   // the chance was taken and lost: the cooldown runs
	}
	// Its leader speaks for it, unless the leader's voice has only lines that name another place: then a member does.
	// What is said of it afterwards is copied now: whoever hears of the invite may answer it at once and change the party.
	const int32 Speaker = SpeakerOf(Parties[BestParty]);
	const int32 LeaderId = Parties[BestParty].Leader;
	const int32 Size = Parties[BestParty].Members.Num() + 1;
	const FString LeaderName = Players[LeaderId].Entry.Identity.Name;
	const FString SpeakerName = Players[Speaker].Entry.Identity.Name;
	if (!Speak(Players[Speaker], SitInvite, EBSChatChannel::Whisper))
	{
		NextPartyInvite = Now + 30.0;   // it could not say it now (it spoke a moment ago): not again every two seconds
		return false;
	}
	PendingInvite = Speaker;
	bPendingInviteWholeParty = true;
	PendingInviteParty = BestParty;
	PendingInviteLeader = LeaderId;
	InviteLapses = Now + Settings->InviteLapseSeconds;
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: the party of %s (%d in it) asks the player in for %s, %.0f m away; %s speaks"), *LeaderName, Size, *Settings->PartyInviteQuest.ToString(),
		FMath::Sqrt(BestDistance) / 100.0, *SpeakerName);
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	OnInvite.Broadcast(Speaker, (Chat && Chat->GetHistory().Num() > 0) ? Chat->GetHistory().Last().Text : FString());
	return true;
}

bool UBSAIPlayerSubsystem::AcceptGuildInvite()
{
	const ACharacter* Hero = PlayerHero.Get();
	if (!Hero || !Players.IsValidIndex(PendingGuildInvite))
	{
		PendingGuildInvite = INDEX_NONE;
		return false;
	}
	const FString Guild = Players[PendingGuildInvite].Entry.Identity.Guild;
	const FString By = Players[PendingGuildInvite].Entry.Identity.Name;
	return SetPlayerGuild(Guild, FString(TEXT("asked in by ")) + By);
}

const TArray<FBSAIGuildSpec>& UBSAIPlayerSubsystem::GetGuilds() const
{
	if (!bGuildsRead)
	{
		bGuildsRead = true;
		BSAIPlayerDataIO::LoadGuilds(BSAIPlayerDataIO::DataPath(Settings->RosterFile), Guilds);
		if (Guilds.Num() == 0)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("AI players: no guild could be read from %s: the ledger stays shut"), *Settings->RosterFile);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("AI players: %d guilds of the design read for the ledger"), Guilds.Num());
	}
	return Guilds;
}

void UBSAIPlayerSubsystem::SetPlayerGreetName(const FString& Name, const FVector& Around, float Radius)
{
	PlayerGreetName = Name;
	PlayerGreetAround = Around;
	PlayerGreetRadius = Radius;
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: within %.0f m of x=%.0f y=%.0f the player is greeted as '%s'"), Radius / 100.f, Around.X, Around.Y, Name.IsEmpty() ? TEXT("his own name") : *Name);
}

bool UBSAIPlayerSubsystem::GreetNow(FString& OutWho, FString& OutText)
{
	const UBSChatSubsystem* Chat = UBSChatSubsystem::Get(this);
	TArray<int32> Near;
	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		const FBSAIPlayer& P = Players[Index];
		if (P.bOnline && P.Level == EBSAISimLevel::Full && InEarshot(P))
		{
			Near.Add(Index);
		}
	}
	Near.Sort([this](int32 A, int32 B) { return FVector::DistSquared(Players[A].Pos, PlayerPos) < FVector::DistSquared(Players[B].Pos, PlayerPos); });
	// Some greetings name nobody ("another hero. we were running low."): asked until one names the player, a few times at most.
	for (int32 Round = 0; Round < 6; ++Round)
	{
		for (const int32 Index : Near)
		{
			const int32 Before = Chat ? Chat->GetHistory().Num() : 0;
			if (Speak(Players[Index], SitGreetPlayer, EBSChatChannel::Say))
			{
				// The line is the one this speaker just added to the chat's history (none added: nothing is claimed).
				OutWho = Players[Index].Entry.Identity.Name;
				OutText = (Chat && Chat->GetHistory().Num() > Before) ? Chat->GetHistory().Last().Text : FString();
				if (!OutText.IsEmpty() && OutText.Contains(PlayerIdentity.Name, ESearchCase::IgnoreCase))
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool UBSAIPlayerSubsystem::SetPlayerGuild(const FString& GuildName, const FString& How)
{
	IBSHeroPawn* Hero = Cast<IBSHeroPawn>(PlayerHero.Get());
	if (!Hero || GuildName.IsEmpty())
	{
		return false;   // no hero of the player's is known here yet: nobody joined, and the caller says so
	}
	PendingGuildInvite = INDEX_NONE;   // a recruiter's open invitation lapses
	Hero->EditIdentity().Guild = GuildName;
	PlayerIdentity.Guild = GuildName;   // this frame's checks see it before the next tick copies the identity
	// His mates are heard soon (the design has no line of welcome).
	NextGuildChat = FMath::Min(NextGuildChat, Now + Random.FRandRange(5.f, 12.f));
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: the player joined <%s>, %s"), *GuildName, *How);
	return true;
}

bool UBSAIPlayerSubsystem::ClearPlayerGuild(const FString& How)
{
	IBSHeroPawn* Hero = Cast<IBSHeroPawn>(PlayerHero.Get());
	if (!Hero)
	{
		return false;
	}
	const FString Was = Hero->GetIdentity().Guild;
	PendingGuildInvite = INDEX_NONE;   // an invitation that waited is gone with the guild
	Hero->EditIdentity().Guild.Reset();
	PlayerIdentity.Guild.Reset();   // this frame's checks (guild chat, guild mates' marks, recruiters) see it at once
	// A recruiter does not whisper in the same breath: the next invitation comes after the usual gap at the soonest.
	NextGuildInvite = FMath::Max(NextGuildInvite, Now + (Settings ? Settings->GuildInviteGapSeconds : 0.f));
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: the player left <%s>, %s"), *Was, *How);
	return true;
}

bool UBSAIPlayerSubsystem::GuildInviteNow()
{
	// (A test's command: nothing is whispered before the AI players run, with their settings, and know the player.)
	if (!Settings || !bHasPlayer || !bRunning)
	{
		return false;
	}
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Players.Num(); ++Index)
	{
		const FBSAIPlayer& P = Players[Index];
		const double Distance = FVector::DistSquared(P.Pos, PlayerPos);
		if (P.bOnline && !P.Entry.Identity.Guild.IsEmpty() && Distance < BestDistance)
		{
			Best = Index;
			BestDistance = Distance;
		}
	}
	if (Best == INDEX_NONE || !Speak(Players[Best], SitGuildInvite, EBSChatChannel::Whisper))
	{
		return false;
	}
	PendingGuildInvite = Players[Best].Id;
	GuildInviteLapses = Now + Settings->InviteLapseSeconds;
	UE_LOG(LogBrokenSky, Display, TEXT("AI players: %s of <%s> whispers a guild invitation (a test's)"), *Players[Best].Entry.Identity.Name, *Players[Best].Entry.Identity.Guild);
	return true;
}

void UBSAIPlayerSubsystem::PlayerEmoted(FName EmoteName)
{
	if (!bHasPlayer || !bRunning)
	{
		return;
	}
	// The player's own hero shows it through his emote component (Player/BSEmoteComponent.h), which the chat and the
	// wheel asked before they told this: here only the AI players answer (3 Dec 2026).

	// The nearest AI player the player faces answers in kind.
	const float Radius = Settings->EmoteAnswerRadius;
	int32 Best = INDEX_NONE;
	double BestDistance = FMath::Square(static_cast<double>(Radius));
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.Level != EBSAISimLevel::Full || P.Activity == EBSAIActivity::LoggingOut || Now < P.EmoteAnswerReadyAt)
		{
			continue;
		}
		const FVector2D To(P.Pos.X - PlayerPos.X, P.Pos.Y - PlayerPos.Y);
		const double Distance = To.SizeSquared();
		if (Distance < BestDistance && FVector2D::DotProduct(To.GetSafeNormal(), FVector2D(FMath::Cos(FMath::DegreesToRadians(PlayerYaw)), FMath::Sin(FMath::DegreesToRadians(PlayerYaw)))) > 0.4)
		{
			BestDistance = Distance;
			Best = P.Id;
		}
	}
	if (Best == INDEX_NONE || Random.FRand() > ReactionChance(TEXT("rx_wave_back"), Settings->EmoteAnswerChance))
	{
		return;
	}
	FBSAIPlayer& P = Players[Best];
	P.EmoteAnswerReadyAt = Now + ReactionCooldown(TEXT("rx_wave_back"), 20.f);
	P.bFaceLook = (P.Pose != EBSAIPose::Sitting && P.Move == EBSAIMove::None);
	LookAtPlayer(P, 3.f);
	Emote(P, EmoteName, true);
}

void UBSAIPlayerSubsystem::UpdateReactions()
{
	if (!bHasPlayer)
	{
		return;
	}
	// Behind the loading screen nobody greets, waves or invites: the player sees none of it (the first-play lane, 22 Nov
	// 2026: "Ilveth waves at you" and a greeting stood in the chat when the screen lifted). Nothing is used up: the
	// reactions go on when it lifts.
	const bool bCovered = UBSLoadingSubsystem::IsCovering(this);
	if (ReactionsWait())
	{
		++ReactionsHeld;
		return;
	}
	const bool bGallop = bPlayerMounted && PlayerSpeed >= Settings->RidePastSpeed;
	const FVector2D PlayerRight(-PlayerDir.Y, PlayerDir.X);
	const float GreetChance = ReactionChance(TEXT("rx_greet"), Settings->GreetChance);
	const float GreetAgain = ReactionCooldown(TEXT("rx_greet"), Settings->GreetAgainSeconds);
	const float MountChance = ReactionChance(TEXT("rx_mount_comment"), Settings->RidePastChance);
	const float MountAgain = ReactionCooldown(TEXT("rx_mount_comment"), Settings->RidePastAgainSeconds);

	for (FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.Level != EBSAISimLevel::Full || P.bInPlayerParty || P.Activity == EBSAIActivity::LoggingOut || P.bGliding)
		{
			continue;
		}
		const FVector2D Rel(P.Pos.X - PlayerPos.X, P.Pos.Y - PlayerPos.Y);
		const float Distance = static_cast<float>(Rel.Size());

		// Out of the way of a galloping mount: a hero on foot in its line steps to the nearer side.
		if (bGallop && !P.bMounted && P.DodgeLeft <= 0.f)
		{
			const float Along = static_cast<float>(FVector2D::DotProduct(Rel, PlayerDir));
			const float Across = static_cast<float>(FVector2D::DotProduct(Rel, PlayerRight));
			if (Along > 0.f && Along < PlayerSpeed * Settings->DodgeSeconds && FMath::Abs(Across) < Settings->DodgeWidth)
			{
				FVector2D Side = PlayerRight * (Across >= 0.f ? 1.f : -1.f);
				// Never towards a cliff edge.
				FVector2D Away;
				const float Clearance = Graph.CliffClearance(FVector2D(P.Pos.X, P.Pos.Y) + Side * 200.0, Away, Settings->CliffMargin + 200.f);
				if (Clearance < Settings->CliffMargin)
				{
					Side = -Side;
				}
				P.DodgeDir = Side;
				P.DodgeLeft = 0.75f;
				P.bOnRoad = false;   // it leaves the road on purpose
				++Stats.Dodges;
				OnEmote.Broadcast(P.Id, P.Hero.Get(), EmoteDodge, PlayerHero.Get());
				if (Now >= NextDodgeLine)
				{
					NextDodgeLine = Now + 12.0;
					SpeakLater(P, SitDodge, EBSChatChannel::Say, 0.5f);
				}
				continue;
			}
		}

		const bool bStanding = (P.Move == EBSAIMove::None && P.Phase == 2 && P.DodgeLeft <= 0.f);
		if (!bStanding)
		{
			P.PlayerNearSeconds = 0.f;
			continue;
		}

		// A recruiter and a player without a guild who stays near: a whispered invite into the guild.
		if (PlayerIdentity.Guild.IsEmpty() && !P.Entry.Identity.Guild.IsEmpty() && Distance < Settings->GuildInviteRadius
			&& P.Entry.Archetype.ToString().Contains(TEXT("recruit")))
		{
			P.PlayerNearSeconds += 0.1f;
			if (P.PlayerNearSeconds >= Settings->GuildInviteStandSeconds && Now >= NextGuildInvite && PendingGuildInvite == INDEX_NONE)
			{
				NextGuildInvite = Now + ReactionCooldown(TEXT("rx_guild_invite"), Settings->GuildInviteGapSeconds);
				if (Random.FRand() < ReactionChance(TEXT("rx_guild_invite"), Settings->GuildInviteChance) && Speak(P, SitGuildInvite, EBSChatChannel::Whisper))
				{
					PendingGuildInvite = P.Id;
					GuildInviteLapses = Now + Settings->InviteLapseSeconds;
					P.bFaceLook = (P.Pose != EBSAIPose::Sitting);
					LookAtPlayer(P, 4.f);
				}
			}
		}
		else
		{
			P.PlayerNearSeconds = 0.f;
		}

		// The player rides past: a head turns to the mount, and now and then someone has a word for it.
		if (bPlayerMounted && PlayerSpeed > 200.f && Distance < Settings->RidePastRadius && Now >= NextRidePast && Now >= P.MountWordReadyAt)
		{
			P.MountWordReadyAt = Now + 20.0;   // one look at each pass
			if (Random.FRand() < MountChance)
			{
				NextRidePast = Now + Settings->RidePastGapSeconds;
				P.MountWordReadyAt = Now + MountAgain;
				P.bFaceLook = false;
				LookAtPlayer(P, 3.f);
				OnEmote.Broadcast(P.Id, P.Hero.Get(), EmoteLook, PlayerHero.Get());
				SpeakLater(P, SitPlayerMount, EBSChatChannel::Say, 0.4f);
				continue;
			}
		}

		// The player walks up in front of it: turn to it, wave or bow, say hello.
		if (!bGallop && Distance < Settings->GreetRadius && PlayerSpeed <= Settings->GreetMaxPlayerSpeed && Now >= NextGreet && Now >= P.GreetReadyAt
			&& P.Gathering == INDEX_NONE)
		{
			const FVector2D Facing(FMath::Cos(FMath::DegreesToRadians(P.Yaw)), FMath::Sin(FMath::DegreesToRadians(P.Yaw)));
			if (Distance > 1.f && FVector2D::DotProduct(Facing, -Rel / Distance) < 0.0)
			{
				continue;   // behind its back
			}
			if (Random.FRand() > GreetChance)
			{
				P.GreetReadyAt = Now + 25.0;   // not in the mood this time
				continue;
			}
			NextGreet = Now + Settings->GreetGapSeconds;
			P.GreetReadyAt = Now + GreetAgain;
			P.bFaceLook = (P.Pose != EBSAIPose::Sitting);   // someone seated only turns the head
			LookAtPlayer(P, Settings->GreetLookSeconds);
			const float Roll = Random.FRand();
			Emote(P, Roll < 0.7f ? EmoteWave : (Roll < 0.85f ? EmoteBow : EmoteSalute), true);
			if (Random.FRand() < 0.7f)
			{
				SpeakLater(P, SitGreetPlayer, EBSChatChannel::Say, 0.9f);
			}
			++Stats.Greets;
			GreetsCovered += bCovered ? 1 : 0;
		}
	}
}

int32 UBSAIPlayerSubsystem::SendRiders(int32 Count)
{
	// The ride test: heroes standing about are sent on a trip long enough to be ridden.
	int32 Sent = 0;
	for (FBSAIPlayer& P : Players)
	{
		if (Sent >= Count)
		{
			break;
		}
		if (!P.bOnline || P.Activity == EBSAIActivity::Follow || P.Activity == EBSAIActivity::LoggingOut || P.bInPlayerParty
			|| P.Move != EBSAIMove::None || P.Gathering != INDEX_NONE || P.MountId.IsNone())
		{
			continue;
		}
		const int32 Far = PickFarPlace(P);
		if (!Graph.Places.IsValidIndex(Far) || Far == P.Area)
		{
			continue;
		}
		ReleaseSpot(P);
		P.Pose = EBSAIPose::Standing;
		FBSAIRoutineStep Ride;
		Ride.Activity = EBSAIActivity::RideOut;
		Ride.Place = Graph.Places[Far].Id;
		Ride.MinSeconds = 6.f;
		Ride.MaxSeconds = 12.f;
		BeginStep(P, Ride);
		++Sent;
	}
	return Sent;
}

bool UBSAIPlayerSubsystem::StartGatheringNear(const FVector& Where)
{
	// The chat test: the nearest hero standing about starts a circle at its place.
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (const FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.Phase == 2 && P.Gathering == INDEX_NONE && P.Party == INDEX_NONE && !P.bInPlayerParty && !P.bStayMounted
			&& (P.Activity == EBSAIActivity::Idle || P.Activity == EBSAIActivity::Wander || P.Activity == EBSAIActivity::Sit))
		{
			const double Distance = FVector::DistSquared2D(P.Pos, Where);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = P.Id;
			}
		}
	}
	if (Best == INDEX_NONE)
	{
		return false;
	}
	FBSAIPlayer& P = Players[Best];
	ReleaseSpot(P);
	int32 PlaceIndex = Graph.PlaceAt(P.Pos);
	// The nearest place with a spot for a circle.
	if (Graph.CountSpots(PlaceIndex, FName(TEXT("gather"))) == 0)
	{
		PlaceIndex = P.Area;
	}
	return JoinGathering(P, PlaceIndex, Settings->GatherMinSeconds, Settings->GatherMaxSeconds);
}
