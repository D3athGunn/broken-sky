#pragma once

#include "CoreMinimal.h"
#include "BSTypes.h"
#include "BSChatTypes.generated.h"

/** The chat channels of a classic MMO. Say and Emote are heard only near the speaker. */
UENUM(BlueprintType)
enum class EBSChatChannel : uint8
{
	Say,
	Zone,
	Guild,
	Party,
	Whisper,
	System,
	Emote
};

/** One line of chat: who said it, where, what and when. */
USTRUCT(BlueprintType)
struct FBSChatMessage
{
	GENERATED_BODY()

	/** Counts up from 1 for every message the chat took. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat")
	int32 Id = 0;

	/** Who spoke. Empty name for the system channel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	FBSHeroIdentity Sender;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	EBSChatChannel Channel = EBSChatChannel::Say;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	FString Text;

	/** The clock on the wall when it was said. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat")
	FDateTime Time;

	/** Seconds of game time when it was said. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat")
	float WorldSeconds = 0.f;

	/** A whisper's other side: the name it goes to (the player's name for a whisper to the player). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	FString Recipient;

	/** Where the speaker stood. Say and Emote need it: they are heard only within the say radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	bool bHasLocation = false;

	/** The AI player's id in the population (BSAIPlayerSubsystem), -1 for anyone else. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chat")
	int32 AIPlayerId = -1;

	/** Words a person typed (online, another player's line, sent by the server): shown as they are, never looked up
	 *  as a text of the game, and heard where the server says (no say radius is judged here). */
	UPROPERTY(BlueprintReadOnly, Category = "Chat")
	bool bTyped = false;

	/** The speaker's body, when the line came with it: online, a player's hero (the server names it; none when it is
	 *  too far away to be on this machine). A bubble rises over it. */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> Speaker;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSChatMessageEvent, const FBSChatMessage&, Message);
