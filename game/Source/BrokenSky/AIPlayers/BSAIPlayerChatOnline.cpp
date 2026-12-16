// The AI players' talk on a dedicated server (piece S of the online plan, lane fx, 13 Dec 2026).
//
// In single player the crowd posts its lines into the one player's chat. A server has no chat of its own: there the crowd
// gives each line to FBSNetCrowdChat (Net/BSNetCrowdChat.h), which sends it to the players who hear it, as the design
// wrote it, and each of them reads it in his own language. What is said, when and by whom is the crowd's old choice:
//   - a line said aloud, when a real player's hero is within earshot (one who stands or sits somewhere, or a circle);
//   - the zone channel's voice every so often, its questions and answers;
// and two answers, each to a player who turned to one of them:
//   - an emote of the list made to an AI player (or, aimed at nobody, towards the nearest one he faces) is answered in
//     kind, on his body and in the chat;
//   - a whisper to the name of an AI player who is online is answered with one of the design's stray whispers, a few
//     seconds later, at most once in a while. A name nobody has is refused, as before (BSNetChat.cpp).
// {player} and {mount} in a line are the nearest player's who hears it, as they are the player's in single player.
//
// What stays shut on a server: greetings and remarks on the player, invitations, stray whispers, the guild's and the
// party's talk, and "has come online". They are about "the player", and a server has many.

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSChatSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetChat.h"
#include "BSNetCrowdChat.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

namespace BSAIChatOnlineLocal
{
	const FName SituationWhisper(TEXT("whisper_misc"));
	const FName TalkTestKind(TEXT("ai.talk_test"));
}

// ------------------------------------------------------------------------------------------------ who hears him

void UBSAIPlayerSubsystem::DesignMount(FName MountId, FName& OutDesignId, FString& OutName)
{
	// The mount as the design's lines name it: RidingHorse is mount_riding_horse and "riding horse".
	OutDesignId = NAME_None;
	OutName.Reset();
	if (MountId.IsNone())
	{
		return;
	}
	const FString Id = MountId.ToString();
	for (int32 Index = 0; Index < Id.Len(); ++Index)
	{
		if (Index > 0 && FChar::IsUpper(Id[Index]))
		{
			OutName.AppendChar(TEXT(' '));
		}
		OutName.AppendChar(FChar::ToLower(Id[Index]));
	}
	OutDesignId = FName(*(TEXT("mount_") + OutName.Replace(TEXT(" "), TEXT("_"))));
}

APlayerController* UBSAIPlayerSubsystem::NearestPlayer(const FVector& At, double Reach) const
{
	APlayerController* Best = nullptr;
	double BestSquared = Reach > 0.0 ? FMath::Square(Reach) : TNumericLimits<double>::Max();
	const UWorld* World = GetWorld();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Cast<IBSHeroPawn>(Pawn))
		{
			continue;
		}
		const double Squared = FVector::DistSquared(Pawn->GetActorLocation(), At);
		if (Squared <= BestSquared)
		{
			BestSquared = Squared;
			Best = Controller;
		}
	}
	return Best;
}

double UBSAIPlayerSubsystem::LastSayNear(const FBSAIPlayer& P) const
{
	if (!bServerCrowd)
	{
		return LastSayHeard;
	}
	// Each player's own quiet after a line he heard: a talk at the market does not hush the one at the shrine.
	double Last = -1.e9;
	const double Reach = static_cast<double>(UBSChatSettings::Get()->SayRadius);
	for (const TPair<FString, FVector>& Hero : ServerHeroes)
	{
		const double* Heard = FVector::DistSquared(P.Pos, Hero.Value) <= FMath::Square(Reach) ? ServerSayHeard.Find(Hero.Key) : nullptr;
		Last = Heard ? FMath::Max(Last, *Heard) : Last;
	}
	return Last;
}

// ------------------------------------------------------------------------------------------------ he speaks

bool UBSAIPlayerSubsystem::ServerSay(FBSAIPlayer& P, const FString& Line, bool bNameIsSelf, FName Situation, EBSChatChannel Channel, APlayerController* To)
{
	if (!PartRunsHere(EBSAIOnlinePart::Chat))
	{
		return false;
	}
	APlayerController* Listener = To ? To : NearestPlayer(P.Pos, Channel == EBSChatChannel::Say ? static_cast<double>(UBSChatSettings::Get()->SayRadius) : 0.0);
	const IBSHeroPawn* Hearer = Listener ? Cast<IBSHeroPawn>(Listener->GetPawn()) : nullptr;
	if (!Hearer)
	{
		return false;   // nobody hears it: it is not drawn, and stays in its deck
	}
	FBSLineContext Context = MakeContext(P, false);
	Context.PlayerName = Hearer->GetIdentity().Name;
	const UBSMountComponent* Mount = Listener->GetPawn()->FindComponentByClass<UBSMountComponent>();
	DesignMount(Mount && Mount->HasMount() ? Mount->GetSpec().Id : FName(), Context.PlayerMountId, Context.PlayerMountName);

	FBSNetCrowdLine Sent;
	Sent.Channel = Channel;
	Sent.Speaker = P.Entry.Identity;
	Sent.Body = P.Hero.Get();
	Sent.Where = P.Pos;
	Sent.Other = Context.OtherName;
	Sent.Player = Context.PlayerName;
	Sent.Mount = Context.PlayerMountName;
	Sent.Place = PlaceNameOf(P);
	Sent.To = To;

	FString Filled;
	FName Emote;
	if (Line.IsEmpty())
	{
		// (A whisper he owes: he may say again what was said lately, rather than nothing.)
		FBSChatLine Picked;
		if (!Lines.Pick(Situation, Context, Random, Filled, &Picked, true, Channel, Channel == EBSChatChannel::Whisper))
		{
			return false;
		}
		Sent.Line = Picked.Text;
		Sent.bNameIsSelf = Picked.bNameIsSelf;
		Emote = Picked.Emote;
	}
	else
	{
		// Words chosen earlier: a turn of a prepared exchange.
		Sent.Line = Line;
		Sent.bNameIsSelf = bNameIsSelf;
		if (!FBSChatLineLibrary::FillText(FBSText::Tr(Line), Context, Filled))
		{
			return false;
		}
		Lines.NoteSaid(Filled, Now);
	}
	const bool bHeard = FBSNetCrowdChat::SendLine(GetWorld(), Sent) > 0;
	P.LastSpoke = Now;
	if (Channel == EBSChatChannel::Zone)
	{
		LastZoneLine = Now;
	}
	else if (Channel == EBSChatChannel::Say)
	{
		const double Reach = static_cast<double>(UBSChatSettings::Get()->SayRadius);
		ServerSayHeard = ServerSayHeard.FilterByPredicate([this](const TPair<FString, double>& Each) { return Now - Each.Value < 600.0; });   // (who left is forgotten)
		for (const TPair<FString, FVector>& Hero : ServerHeroes)
		{
			if (bHeard && FVector::DistSquared(P.Pos, Hero.Value) <= FMath::Square(Reach))
			{
				ServerSayHeard.Add(Hero.Key, Now);
			}
		}
		FaceListener(P);
	}
	if (!Emote.IsNone())
	{
		ServerEmote(P, Emote);
	}
	return bHeard;
}

// ------------------------------------------------------------------------------------------------ he is spoken to

FString UBSAIPlayerSubsystem::NameInCrowd(const FString& Name) const
{
	if (bServerCrowd && PartRunsHere(EBSAIOnlinePart::Chat, false))
	{
		for (const FBSAIPlayer& P : Players)
		{
			if (P.bOnline && P.Activity != EBSAIActivity::LoggingOut && P.Entry.Identity.Name.Equals(Name, ESearchCase::IgnoreCase))
			{
				return P.Entry.Identity.Name;
			}
		}
	}
	return FString();
}

void UBSAIPlayerSubsystem::HearWhisper(APlayerController& From, const FString& Name)
{
	const FBSAIPlayer* P = Players.FindByPredicate([&Name](const FBSAIPlayer& Each) { return Each.bOnline && Each.Entry.Identity.Name.Equals(Name, ESearchCase::CaseSensitive); });
	const IBSHeroPawn* By = Cast<IBSHeroPawn>(From.GetPawn());
	if (!P || !By)
	{
		return;
	}
	// One answer to one player in a while; what he whispers meanwhile stands in his chat, and the other is busy.
	WhisperAnswerReadyAt = WhisperAnswerReadyAt.FilterByPredicate([this](const TPair<TPair<int32, FString>, double>& Each) { return Now < Each.Value; });
	const TPair<int32, FString> Pair(P->Id, By->GetIdentity().Name);
	if (WhisperAnswerReadyAt.Contains(Pair))
	{
		return;
	}
	FBSAIPendingLine Pending;
	Pending.Time = Now + Random.FRandRange(Settings->ReplyMinSeconds, FMath::Max(Settings->ReplyMaxSeconds, Settings->ReplyMinSeconds));
	Pending.Speaker = P->Id;
	Pending.Situation = BSAIChatOnlineLocal::SituationWhisper;
	Pending.Channel = EBSChatChannel::Whisper;
	Pending.To = &From;
	PendingLines.Add(Pending);
	WhisperAnswerReadyAt.Add(Pair, Pending.Time + Settings->WhisperAnswerRestSeconds);   // (the rest runs from his answer)
}

void UBSAIPlayerSubsystem::SeeEmote(APawn& By, FName Word, const AActor* At)
{
	if (!bServerCrowd || !bRunning || !PartRunsHere(EBSAIOnlinePart::Chat, false))
	{
		return;
	}
	const FVector From = By.GetActorLocation();
	const FVector Facing = By.GetActorForwardVector();
	FBSAIPlayer* Best = nullptr;
	double BestSquared = FMath::Square(static_cast<double>(At ? UBSChatSettings::Get()->SayRadius : Settings->EmoteAnswerRadius));
	for (FBSAIPlayer& P : Players)
	{
		// Made to him; or made to nobody, towards the nearest he faces (as in single player).
		const bool bHis = At ? P.Hero.Get() == At : FVector::DotProduct((P.Pos - From).GetSafeNormal2D(), Facing) > 0.4;
		const double Squared = FVector::DistSquared2D(P.Pos, From);
		if (P.bOnline && P.HasBody() && bHis && P.Activity != EBSAIActivity::LoggingOut && Now >= P.EmoteAnswerReadyAt && Squared < BestSquared)
		{
			Best = &P;
			BestSquared = Squared;
		}
	}
	if (!Best || (!At && Random.FRand() > ReactionChance(TEXT("rx_wave_back"), Settings->EmoteAnswerChance)))
	{
		return;
	}
	FBSAIPlayer& P = *Best;
	P.EmoteAnswerReadyAt = Now + ReactionCooldown(TEXT("rx_wave_back"), 20.f);
	P.bFaceLook = P.Pose != EBSAIPose::Sitting && P.Move == EBSAIMove::None && !P.bMounted;
	P.LookAt = From + FVector(0.f, 0.f, 70.f);
	P.LookUntil = Now + 3.0;
	P.Hero->SetLookAt(P.LookAt);
	// On his body where he can (one who walks or rides has his hands full), and in the chat either way, as in single player.
	if (ServerEmote(P, Word) != EBSEmoteRefusal::Unknown)
	{
		FBSNetCrowdChat::SendEmote(GetWorld(), P.Entry.Identity, P.Pos, Word, &By);
	}
}

// ------------------------------------------------------------------------------------------------ tests

#if !BS_PUBLIC_BUILD

void UBSAIPlayerSubsystem::RegisterTalkWords()
{
	// (Heard only by a server started for tests, -BSNetTests.)
	FBSNetRequests::Handle(BSAIChatOnlineLocal::TalkTestKind, [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSAIPlayerSubsystem* Self = From ? Get(From->GetWorld()) : nullptr;
		if (!Self || !Hero || !FBSNetTools::TestsAllowed() || !Self->bServerCrowd)
		{
			FBSNetRequests::Refuse(From, BSAIChatOnlineLocal::TalkTestKind, TEXT("a test's word, and this server was not started for tests or runs no crowd: not heard"));
			return;
		}
		Self->RunTalkTest(*Hero, Args.Text);
	});
}

void UBSAIPlayerSubsystem::RunTalkTest(const APawn& Asker, const FString& Words)
{
	if (Words == TEXT("hold") || Words == TEXT("free"))
	{
		// Held: the crowd says nothing of its own accord, so that a test's counts are exact. An answer to a whisper still comes.
		bTalkHeld = Words == TEXT("hold");
		if (bTalkHeld)
		{
			PendingLines.Reset();
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetTalk %s (server): the crowd's own talk is %s"), *Words, bTalkHeld ? TEXT("held") : TEXT("free"));
		return;
	}
	const bool bSay = Words == TEXT("say");
	if (!bSay && Words != TEXT("zone"))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk %s (server): NO, want hold, free, say or zone"), *Words);
		return;
	}
	// The nearest with a body says something of no particular matter; the zone's voice is whoever has something to say.
	FBSAIPlayer* Best = nullptr;
	for (FBSAIPlayer& P : Players)
	{
		if (P.bOnline && P.HasBody() && P.Activity != EBSAIActivity::LoggingOut
			&& (!Best || FVector::DistSquared(P.Pos, Asker.GetActorLocation()) < FVector::DistSquared(Best->Pos, Asker.GetActorLocation())))
		{
			Best = &P;
		}
	}
	const int32 Voice = bSay ? INDEX_NONE : PickZoneSpeaker();
	FBSAIPlayer* Speaker = bSay ? Best : Players.IsValidIndex(Voice) ? &Players[Voice] : nullptr;
	bool bSaid = false;
	if (Speaker && bSay)
	{
		bSaid = Speak(*Speaker, FName(TEXT("nothing_in_particular")), EBSChatChannel::Say);
	}
	else if (Speaker)
	{
		for (const FName Topic : ZoneTopicsByArchetype[Speaker->Entry.Archetype])
		{
			bSaid = bSaid || Speak(*Speaker, Topic, EBSChatChannel::Zone);
		}
	}
	if (!bSaid)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk %s (server): NO, %s"), *Words, Speaker ? *(Speaker->Entry.Identity.Name + TEXT(" was not heard")) : TEXT("nobody to say it"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAINetTalk %s (server): yes, %s"), *Words, *Speaker->Entry.Identity.Name);
}

void UBSAIPlayerSubsystem::CommandNetTalk(const TArray<FString>& Args, UWorld* World)
{
	const FString Verb = Args.IsValidIndex(0) ? Args[0] : FString();
	if (!FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk: NO, only on a client joined to a server, in a game started for tests"));
		return;
	}
	if (Verb == TEXT("hold") || Verb == TEXT("free") || Verb == TEXT("say") || Verb == TEXT("zone"))
	{
		FBSNetRequests::Send(World, BSAIChatOnlineLocal::TalkTestKind, FBSNetArgs().SetText(Verb));
		return;
	}
	if (Verb == TEXT("nobody"))
	{
		FBSNetChat::SendLine(World, EBSChatChannel::Whisper, TEXT("is anyone there"), TEXT("Nobodyhere"));
		return;
	}
	static FString LastWhisperedTo;
	if (Verb == TEXT("again"))
	{
		// Once more to the one the last whisper went to.
		if (LastWhisperedTo.IsEmpty() || !FBSNetChat::SendLine(World, EBSChatChannel::Whisper, TEXT("hello there"), LastWhisperedTo))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk again: NO, not sent"));
		}
		return;
	}
	if (Verb == TEXT("wave") || Verb == TEXT("whisper"))
	{
		// To the AI player nearest this hero, as a player would: his target, or his name typed.
		const APlayerController* Mine = World->GetFirstPlayerController();
		const APawn* Hero = Mine ? Mine->GetPawn() : nullptr;
		ABSHeroCharacter* Best = nullptr;
		for (TActorIterator<ABSHeroCharacter> It(World); Hero && It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			if (State && State->IsABot() && (!Best || It->GetSquaredDistanceTo(Hero) < Best->GetSquaredDistanceTo(Hero)))
			{
				Best = *It;
			}
		}
		const FString Name = Best ? Best->GetIdentity().Name : FString();
		const bool bSent = Best && (Verb == TEXT("wave") ? FBSNetChat::SendEmote(World, true, TEXT("wave"), Best, Name)
			: FBSNetChat::SendLine(World, EBSChatChannel::Whisper, TEXT("hello there"), Name.ToLower()));
		if (!bSent)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk %s: NO, %s"), *Verb, Best ? TEXT("not sent") : TEXT("no AI player here"));
			return;
		}
		LastWhisperedTo = Verb == TEXT("whisper") ? Name : LastWhisperedTo;
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetTalk %s: to %s, %.1f m away"), *Verb, *Name, FMath::Sqrt(Best->GetSquaredDistanceTo(Hero)) / 100.0);
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSAINetTalk: want hold | free | say | zone | wave | whisper | again | nobody"));
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GBSAINetTalk(TEXT("BSAINetTalk"),
		TEXT("BSAINetTalk hold | free | say | zone | wave | whisper | again | nobody: online, a test's script has the server's AI players speak, and turns to the nearest of them as a player would."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&UBSAIPlayerSubsystem::CommandNetTalk));
}

#endif // !BS_PUBLIC_BUILD
