#include "BSChatSubsystem.h"
#include "BSNet.h"
#include "BSNetChat.h"
#include "BSText.h"
#include "BSTypes.h"
#include "BSUITypes.h"
#include "BrokenSky.h"
#include "Algo/Reverse.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UBSChatSubsystem* UBSChatSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	const UWorld* World = WorldContext->GetWorld();
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UBSChatSubsystem>() : nullptr;
}

bool UBSChatSubsystem::GetListenerLocation(FVector& OutLocation) const
{
	const UGameInstance* Instance = GetGameInstance();
	const APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	OutLocation = Pawn->GetActorLocation();
	return true;
}

FBSHeroIdentity UBSChatSubsystem::GetPlayerIdentity() const
{
	const UGameInstance* Instance = GetGameInstance();
	const APlayerController* Controller = Instance ? Instance->GetFirstLocalPlayerController() : nullptr;
	const IBSNameplateUnit* Plated = Controller ? Cast<IBSNameplateUnit>(Controller->GetPawn()) : nullptr;
	if (const FBSHeroIdentity* Who = Plated ? Plated->GetHeroIdentity() : nullptr)
	{
		FBSHeroIdentity Identity = *Who;
		Identity.bIsPlayer = true;
		return Identity;
	}
	FBSHeroIdentity Nobody;
	Nobody.bIsPlayer = true;
	return Nobody;
}

bool UBSChatSubsystem::Post(const FBSChatMessage& Draft)
{
	if (Draft.Text.IsEmpty())
	{
		return false;
	}

	const UBSChatSettings* Settings = UBSChatSettings::Get();

	// Say and emote carry only as far as the say radius. (Online, another player's line comes only to those the server
	// found within it: bTyped.)
	if ((Draft.Channel == EBSChatChannel::Say || Draft.Channel == EBSChatChannel::Emote) && !Draft.Sender.bIsPlayer && !Draft.bTyped)
	{
		FVector Listener;
		const bool bHeard = Draft.bHasLocation && GetListenerLocation(Listener)
			&& FVector::DistSquared(Listener, Draft.Location) <= FMath::Square(Settings->SayRadius);
		if (!bHeard)
		{
			++UnheardCount;
			return false;
		}
	}

	FBSChatMessage Message = Draft;
	Message.Id = NextId++;
	Message.Time = FDateTime::Now();
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	Message.WorldSeconds = World ? static_cast<float>(World->GetTimeSeconds()) : 0.f;

	const int32 Limit = FMath::Max(Settings->HistorySize, 10);
	if (History.Num() >= Limit)
	{
		History.RemoveAt(0, History.Num() - Limit + 1, EAllowShrinking::No);
	}
	History.Add(Message);
	++HeardCount;

	if (bLogChosen ? bLogMessages : Settings->bLogMessages)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Chat %.1f %s"), Message.WorldSeconds, *FormatLine(Message));
	}

	OnMessage.Broadcast(Message);
	return true;
}

bool UBSChatSubsystem::PostFrom(const FBSHeroIdentity& Sender, EBSChatChannel Channel, const FString& Text, const FVector* Location, int32 AIPlayerId, const FString& Recipient)
{
	FBSChatMessage Draft;
	Draft.Sender = Sender;
	Draft.Channel = Channel;
	Draft.Text = Text;
	Draft.AIPlayerId = AIPlayerId;
	Draft.Recipient = Recipient;
	if (Location)
	{
		Draft.Location = *Location;
		Draft.bHasLocation = true;
	}
	return Post(Draft);
}

void UBSChatSubsystem::PostSystem(const FString& Text)
{
	FBSChatMessage Draft;
	Draft.Channel = EBSChatChannel::System;
	Draft.Text = Text;
	Post(Draft);
}

void UBSChatSubsystem::PostFromPlayer(EBSChatChannel Channel, const FString& Text, const FString& Recipient)
{
	// An emote by this way (a caller that does not use the emote functions) is one he typed: online it goes to the server
	// as his words, his name taken off its front where the caller put it.
	if (Channel == EBSChatChannel::Emote && FBSNet::IsJoinedClient(GetWorld()))
	{
		const FString Name = GetPlayerIdentity().Name + TEXT(" ");
		PostEmoteFromPlayer(!Name.TrimStart().IsEmpty() && Text.StartsWith(Name, ESearchCase::CaseSensitive) ? Text.Mid(Name.Len()) : Text);
		return;
	}
	// Online, on a client joined to a server: Say, Zone, Party, Guild and Whisper go to the server, which sends the line
	// to everyone who hears it, this player too (BSNetChat.cpp). His own line shows when it comes back, as the others
	// see it.
	if (FBSNetChat::SendLine(GetWorld(), Channel, Text, Recipient))
	{
		return;
	}
	FBSChatMessage Draft;
	Draft.Sender = GetPlayerIdentity();
	Draft.Channel = Channel;
	Draft.Text = Text;
	Draft.Recipient = Recipient;
	Draft.bHasLocation = GetListenerLocation(Draft.Location);
	Post(Draft);
}

void UBSChatSubsystem::PostEmoteFromPlayer(const FString& Words)
{
	if (FBSNetChat::SendEmote(GetWorld(), false, Words))
	{
		return;
	}
	FBSChatMessage Draft;
	Draft.Sender = GetPlayerIdentity();
	Draft.Channel = EBSChatChannel::Emote;
	Draft.Text = Draft.Sender.Name + TEXT(" ") + Words;
	Draft.bHasLocation = GetListenerLocation(Draft.Location);
	Post(Draft);
}

void UBSChatSubsystem::PostEmoteCommandFromPlayer(FName Command, const FString& OwnLine, const AActor* Target, const FString& TargetName)
{
	if (FBSNetChat::SendEmote(GetWorld(), true, Command.ToString().ToLower(), Target, TargetName))
	{
		return;
	}
	FBSChatMessage Draft;
	Draft.Sender = GetPlayerIdentity();
	Draft.Channel = EBSChatChannel::Emote;
	Draft.Text = OwnLine;
	Draft.bHasLocation = GetListenerLocation(Draft.Location);
	Post(Draft);
}

void UBSChatSubsystem::GetRecent(int32 Count, TArray<FBSChatMessage>& OutMessages, bool bOnlyChannel, EBSChatChannel Channel) const
{
	OutMessages.Reset();
	for (int32 Index = History.Num() - 1; Index >= 0 && OutMessages.Num() < Count; --Index)
	{
		if (!bOnlyChannel || History[Index].Channel == Channel)
		{
			OutMessages.Add(History[Index]);
		}
	}
	Algo::Reverse(OutMessages);
}

void UBSChatSubsystem::ClearHistory()
{
	History.Reset();
	HeardCount = 0;
	UnheardCount = 0;
}

FString UBSChatSubsystem::ChannelName(EBSChatChannel Channel)
{
	switch (Channel)
	{
	case EBSChatChannel::Say: return BSLOC("Say");
	case EBSChatChannel::Zone: return BSLOC("Zone");
	case EBSChatChannel::Guild: return BSLOC("Guild");
	case EBSChatChannel::Party: return BSLOC("Group");
	case EBSChatChannel::Whisper: return BSLOC("Whisper");
	case EBSChatChannel::System: return BSLOC("System");
	case EBSChatChannel::Emote: return BSLOC("Emote");
	default: return TEXT("?");
	}
}

FString UBSChatSubsystem::FormatLine(const FBSChatMessage& Message)
{
	switch (Message.Channel)
	{
	case EBSChatChannel::System:
		return Message.Text;
	case EBSChatChannel::Emote:
		// An emote line is a whole sentence: "Saelis waves at you."
		return Message.Text;
	case EBSChatChannel::Say:
		return FString::Printf(TEXT("[%s] says: %s"), *Message.Sender.Name, *Message.Text);
	case EBSChatChannel::Whisper:
		if (Message.Sender.bIsPlayer)
		{
			return FString::Printf(TEXT("To [%s]: %s"), *Message.Recipient, *Message.Text);
		}
		return FString::Printf(TEXT("[%s] whispers: %s"), *Message.Sender.Name, *Message.Text);
	default:
		return FString::Printf(TEXT("[%s] [%s]: %s"), *ChannelName(Message.Channel), *Message.Sender.Name, *Message.Text);
	}
}

void UBSChatSubsystem::DumpToLog(int32 Count) const
{
	const int32 First = (Count > 0) ? FMath::Max(History.Num() - Count, 0) : 0;
	UE_LOG(LogBrokenSky, Display, TEXT("Chat log: %d of %d kept messages (heard %d, out of earshot %d)"),
		History.Num() - First, History.Num(), HeardCount, UnheardCount);
	for (int32 Index = First; Index < History.Num(); ++Index)
	{
		const FBSChatMessage& Message = History[Index];
		UE_LOG(LogBrokenSky, Display, TEXT("Chat %7.1f %s"), Message.WorldSeconds, *FormatLine(Message));
	}
}
