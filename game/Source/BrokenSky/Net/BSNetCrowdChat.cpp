#include "BSNetCrowdChat.h"
#include "BSChatLines.h"
#include "BSChatSubsystem.h"
#include "BSHeroPawn.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSText.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ObjectKey.h"

// A named namespace, not an anonymous one: in a unity build the anonymous namespaces of several files are one (gotcha 233).
namespace BSNetCrowdChatLocal
{
	const FName NoticeCrowd(TEXT("chat.crowd"));
	const FName NoticeEmote(TEXT("chat.crowd_emote"));

	/** The parts of the notice's text, one after another, the line itself behind them. */
	enum EPart : int32 { Speaker, Guild, Other, Player, Mount, Place, PartCount };
	constexpr int32 MostPart = 96;
	/** The numbers before the parts' lengths: the channel, his level, and 1 where the line's {name} is the speaker. */
	constexpr int32 FirstLength = 3;
	/** A Say's words are placed this high over where he stands, as in single player. */
	constexpr double WordsHeight = 150.0;

	bool IsCrowds(EBSChatChannel Channel)
	{
		return Channel == EBSChatChannel::Say || Channel == EBSChatChannel::Zone || Channel == EBSChatChannel::Guild || Channel == EBSChatChannel::Whisper;
	}

	const TCHAR* WordOf(EBSChatChannel Channel)
	{
		return Channel == EBSChatChannel::Say ? TEXT("say") : Channel == EBSChatChannel::Zone ? TEXT("zone")
			: Channel == EBSChatChannel::Guild ? TEXT("guild") : Channel == EBSChatChannel::Whisper ? TEXT("whisper") : TEXT("none");
	}

	TMap<TObjectKey<UWorld>, IBSCrowdEars*>& AllEars()
	{
		static TMap<TObjectKey<UWorld>, IBSCrowdEars*> Ears;
		return Ears;
	}

	/** The joined players whose heroes fit. */
	template <typename FFits>
	TArray<APlayerController*> PlayersWho(const UWorld& World, FFits&& Fits)
	{
		TArray<APlayerController*> Found;
		for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* To = It->Get();
			if (To && !To->IsLocalController() && Fits(*To))
			{
				Found.Add(To);
			}
		}
		return Found;
	}

	/** Within Say's reach of Where, by the server's places (a player with no hero yet is near nobody). */
	bool IsNear(const APlayerController& To, const FVector& Where)
	{
		const APawn* Theirs = To.GetPawn();
		const double Reach = static_cast<double>(UBSChatSettings::Get()->SayRadius);
		return Cast<IBSHeroPawn>(Theirs) && FVector::DistSquared(Theirs->GetActorLocation(), Where) <= FMath::Square(Reach);
	}

	int32 TextBytes(const FString& Text) { return FTCHARToUTF8(*Text).Length(); }
}

void FBSNetCrowdChat::SetEars(const UWorld* World, IBSCrowdEars* Ears)
{
	using namespace BSNetCrowdChatLocal;
	if (World && Ears)
	{
		AllEars().Add(TObjectKey<UWorld>(World), Ears);
	}
	else if (World)
	{
		AllEars().Remove(TObjectKey<UWorld>(World));
	}
}

IBSCrowdEars* FBSNetCrowdChat::EarsOf(const UWorld* World)
{
	IBSCrowdEars* const* Found = World ? BSNetCrowdChatLocal::AllEars().Find(TObjectKey<UWorld>(World)) : nullptr;
	return Found ? *Found : nullptr;
}

int32 FBSNetCrowdChat::SendLine(UWorld* World, const FBSNetCrowdLine& Line)
{
	using namespace BSNetCrowdChatLocal;
	if (!World || !FBSNet::IsDedicatedServer(World) || !IsCrowds(Line.Channel) || Line.Speaker.Name.IsEmpty() || Line.Line.IsEmpty())
	{
		return 0;
	}
	const bool bSay = Line.Channel == EBSChatChannel::Say;
	const FString Parts[PartCount] = { Line.Speaker.Name, Line.Speaker.Guild, Line.Other, Line.Player, Line.Mount, Line.Place };
	FString Carried;
	FBSNetArgs Args;
	Args.AddInt(static_cast<int32>(Line.Channel)).AddInt(Line.Speaker.Level).AddInt(Line.bNameIsSelf ? 1 : 0);
	for (const FString& Part : Parts)
	{
		if (Part.Len() > MostPart)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: a line of %s is not sent: one of its names is %d characters long"), *Line.Speaker.Name, Part.Len());
			return 0;
		}
		Args.AddInt(Part.Len());
		Carried += Part;
	}
	Carried += Line.Line;
	if (TextBytes(Carried) > FBSNetArgs::MostTextBytes)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: a line of %s is not sent: it is too long"), *Line.Speaker.Name);
		return 0;
	}
	Args.AddName(Line.Speaker.RaceId).AddName(Line.Speaker.ClassId);
	if (bSay)
	{
		// Only a Say tells where he stands: its hearers are near him anyway.
		Args.AddFloat(Line.Where.X).AddFloat(Line.Where.Y).AddFloat(Line.Where.Z + WordsHeight);
		Args.AddActor(Line.Body);
	}
	Args.SetText(Carried);

	const TArray<APlayerController*> Hearers = PlayersWho(*World, [&Line, bSay](const APlayerController& To)
	{
		if (Line.Channel == EBSChatChannel::Whisper)
		{
			return &To == Line.To;
		}
		if (Line.Channel == EBSChatChannel::Guild)
		{
			const IBSHeroPawn* Theirs = Cast<IBSHeroPawn>(To.GetPawn());
			return Theirs && !Line.Speaker.Guild.IsEmpty() && Theirs->GetIdentity().Guild.Equals(Line.Speaker.Guild, ESearchCase::CaseSensitive);
		}
		return !bSay || IsNear(To, Line.Where);
	});
	for (APlayerController* To : Hearers)
	{
		FBSNetRequests::Notify(To, NoticeCrowd, Args);
	}
	if (Hearers.Num() > 0)
	{
		FBSNetRequests::Count(*FString::Printf(TEXT("chat.crowd_%s_lines"), WordOf(Line.Channel)));
		FBSNetRequests::Count(*FString::Printf(TEXT("chat.crowd_%s_heard"), WordOf(Line.Channel)), Hearers.Num());
		UE_CLOG(FBSNetTools::TestsAllowed(), LogBrokenSky, Display, TEXT("BSNetCrowdChat: %s in %s, to %d player(s): %s"), *Line.Speaker.Name, WordOf(Line.Channel), Hearers.Num(), *Line.Line);
	}
	return Hearers.Num();
}

int32 FBSNetCrowdChat::SendEmote(UWorld* World, const FBSHeroIdentity& Who, const FVector& Where, FName Word, const AActor* At)
{
	using namespace BSNetCrowdChatLocal;
	if (!World || !FBSNet::IsDedicatedServer(World) || Who.Name.IsEmpty() || Word.IsNone())
	{
		return 0;
	}
	// His name's length, his level, and 1 for the one it is made to.
	FBSNetArgs Args;
	Args.AddInt(Who.Name.Len()).AddInt(Who.Level).AddInt(0);
	Args.AddName(Who.RaceId).AddName(Who.ClassId);
	Args.SetText(Who.Name + Word.ToString().ToLower());
	const TArray<APlayerController*> Hearers = PlayersWho(*World, [&Where](const APlayerController& To) { return IsNear(To, Where); });
	for (APlayerController* To : Hearers)
	{
		Args.Ints[2] = At && To->GetPawn() == At ? 1 : 0;
		FBSNetRequests::Notify(To, NoticeEmote, Args);
	}
	if (Hearers.Num() > 0)
	{
		FBSNetRequests::Count(TEXT("chat.crowd_emote_lines"));
		FBSNetRequests::Count(TEXT("chat.crowd_emote_heard"), Hearers.Num());
		UE_CLOG(FBSNetTools::TestsAllowed(), LogBrokenSky, Display, TEXT("BSNetCrowdChat: %s in emote, to %d player(s): %s%s"), *Who.Name, Hearers.Num(), *Word.ToString(), At ? TEXT(" at one of them") : TEXT(""));
	}
	return Hearers.Num();
}

void FBSNetCrowdChat::RegisterOnce()
{
	using namespace BSNetCrowdChatLocal;
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FBSNetRequests::MayCount({TEXT("chat.crowd_say_lines"), TEXT("chat.crowd_say_heard"), TEXT("chat.crowd_zone_lines"), TEXT("chat.crowd_zone_heard"),
		TEXT("chat.crowd_guild_lines"), TEXT("chat.crowd_guild_heard"), TEXT("chat.crowd_whisper_lines"), TEXT("chat.crowd_whisper_heard"),
		TEXT("chat.crowd_emote_lines"), TEXT("chat.crowd_emote_heard"), TEXT("chat.crowd_whispered_to")});

	// ---------------------------------------------------------------- every client

	FBSNetRequests::HandleNotice(NoticeCrowd, [](UWorld* World, const FBSNetArgs& Args)
	{
		// Exactly the form SendLine makes; anything else is not read.
		const EBSChatChannel Channel = static_cast<EBSChatChannel>(FMath::Clamp(Args.Int(0, 255), 0, 255));
		const bool bSay = Channel == EBSChatChannel::Say;
		UBSChatSubsystem* Chat = UBSChatSubsystem::Get(World);
		FString Parts[PartCount];
		int32 At = 0;
		bool bForm = Chat && IsCrowds(Channel) && Args.Ints.Num() == FirstLength + PartCount && (Args.Int(2) == 0 || Args.Int(2) == 1) && Args.Names.Num() == 2
			&& Args.Floats.Num() == (bSay ? 3 : 0) && Args.Actors.Num() == (bSay ? 1 : 0);
		for (int32 Index = 0; bForm && Index < PartCount; ++Index)
		{
			const int32 Length = Args.Int(FirstLength + Index, -1);
			bForm = Length >= (Index == Speaker ? 1 : 0) && Length <= MostPart && Length < Args.Text.Len() - At;
			if (bForm)
			{
				Parts[Index] = Args.Text.Mid(At, Length);
				At += Length;
			}
		}
		if (!bForm)
		{
			FBSNetRequests::Count(TEXT("heard.chat.bad_line"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: a line from the server that cannot be read: %s"), *Args.Describe());
			return;
		}

		FBSChatMessage Line;
		Line.Channel = Channel;
		Line.Sender.Name = Parts[Speaker];
		Line.Sender.Guild = Parts[Guild];
		Line.Sender.Level = Args.Int(1, 1);
		Line.Sender.RaceId = Args.Name(0);
		Line.Sender.ClassId = Args.Name(1);
		Line.Recipient = Channel == EBSChatChannel::Whisper ? Parts[Player] : FString();
		Line.bHasLocation = bSay;
		Line.Location = bSay ? FVector(Args.Float(0), Args.Float(1), Args.Float(2)) : FVector::ZeroVector;
		// The bubble rises over his body if it is on this machine and is his.
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Args.Actor(0));
		if (Body && Body->GetIdentity().Name.Equals(Parts[Speaker], ESearchCase::CaseSensitive))
		{
			Line.Speaker = Args.Actor(0);
		}

		// The line as it was written, whole, in this player's language; then what fills its places (as in single player).
		const FString Written = Args.Text.Mid(At);
		FString Template = FBSText::Tr(Written);
		if (Args.Int(2) == 1)
		{
			Template.ReplaceInline(TEXT("{name}"), TEXT("{self}"));
		}
		FBSLineContext Context;
		Context.Speaker = &Line.Sender;
		Context.OtherName = Parts[Other];
		Context.PlayerName = Parts[Player];
		Context.PlayerMountName = Parts[Mount];
		Context.Place = Parts[Place];
		if (!FBSChatLineLibrary::FillText(Template, Context, Line.Text))
		{
			FBSNetRequests::Count(TEXT("heard.chat.bad_line"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: a line of %s this client cannot fill: %s"), *Parts[Speaker], *Written);
			return;
		}
		const bool bShown = Chat->Post(Line);
		FBSNetRequests::Count(*FString::Printf(TEXT("heard.chat.crowd_%s"), WordOf(Channel)));
		if (FBSNetTools::TestsAllowed())
		{
			if (bSay && Line.Speaker.IsValid())
			{
				FBSNetRequests::Count(TEXT("heard.chat.crowd_say_hero_right"));
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCrowdChat: heard %s in %s%s%s: %s | %s"), *Parts[Speaker], WordOf(Channel), bShown ? TEXT("") : TEXT(" (not shown)"),
				bSay ? (Line.Speaker.IsValid() ? TEXT(" over his head") : TEXT(" over nobody")) : TEXT(""), *Written, *Line.Text);
		}
	});

	FBSNetRequests::HandleNotice(NoticeEmote, [](UWorld* World, const FBSNetArgs& Args)
	{
		UBSChatSubsystem* Chat = UBSChatSubsystem::Get(World);
		const UBSUISubsystem* Interface = UBSUISubsystem::Get(World);
		const int32 NameLength = Args.Int(0, -1);
		if (!Chat || !Interface || Args.Ints.Num() != 3 || Args.Names.Num() != 2 || Args.Floats.Num() > 0 || Args.Actors.Num() > 0 || NameLength < 1
			|| NameLength > MostPart || NameLength >= Args.Text.Len() || (Args.Int(2) != 0 && Args.Int(2) != 1))
		{
			FBSNetRequests::Count(TEXT("heard.chat.bad_line"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: an emote from the server that cannot be read: %s"), *Args.Describe());
			return;
		}
		FBSChatMessage Line;
		Line.Channel = EBSChatChannel::Emote;
		Line.Sender.Name = Args.Text.Left(NameLength);
		Line.Sender.Level = Args.Int(1, 1);
		Line.Sender.RaceId = Args.Name(0);
		Line.Sender.ClassId = Args.Name(1);
		Line.bTyped = true;   // (heard where the server says; the sentence is this client's own already)
		const bool bAtYou = Args.Int(2) == 1;
		Line.Text = Interface->EmoteLineFor(Args.Text.Mid(NameLength), false, bAtYou, FBSText::Name(Line.Sender.Name), FString());
		if (Line.Text.IsEmpty())
		{
			FBSNetRequests::Count(TEXT("heard.chat.bad_line"));
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetCrowdChat: an emote this client does not know: %s"), *Args.Describe());
			return;
		}
		const bool bShown = Chat->Post(Line);
		FBSNetRequests::Count(bAtYou ? TEXT("heard.chat.crowd_emote_at_you") : TEXT("heard.chat.crowd_emote"));
		UE_CLOG(FBSNetTools::TestsAllowed(), LogBrokenSky, Display, TEXT("BSNetCrowdChat: heard %s in emote%s%s: %s | %s"), *Line.Sender.Name, bAtYou ? TEXT(" at you") : TEXT(""),
			bShown ? TEXT("") : TEXT(" (not shown)"),
			*Args.Text.Mid(NameLength), *Line.Text);
	});
}
