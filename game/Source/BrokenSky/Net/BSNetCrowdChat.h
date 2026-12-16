#pragma once

#include "CoreMinimal.h"
#include "BSChatTypes.h"

class ACharacter;
class APawn;
class APlayerController;

/**
 * The AI players' talk online (piece S of the online plan, lane fx, 13 Dec 2026).
 *
 * Where the crowd runs on a dedicated server, an AI player's prepared line goes to the players who hear it, by the same
 * rules as a player's (BSNetChat.h): a Say to each whose hero stands within UBSChatSettings::SayRadius of him by the
 * server's places, a Zone line to every player, a Guild line to the heroes of his guild, a whisper to one.
 *
 * The server sends the line as the design wrote it, with what fills its places beside it ("chat.crowd"), never the
 * finished words: each client looks it up in its own player's language and fills it there, as single player does. So
 * two players with different languages read the same line, each in his own.
 *
 * An emote goes by its command word ("chat.crowd_emote") and is told on each client in its own words, as a player's is:
 * "Corin waves at you." to the one it is made to, "Corin waves." to the others.
 *
 * No request leads here: only the server's crowd calls it. What a player says to an AI player (a whisper to his name, an
 * emote) comes the usual way, with a player's checks, and is handed on to the crowd (IBSCrowdEars).
 */
struct BROKENSKY_API FBSNetCrowdLine
{
	EBSChatChannel Channel = EBSChatChannel::Say;
	/** Who speaks: his name, level, race, class and guild go with the line. */
	FBSHeroIdentity Speaker;
	/** His body, over which a Say's bubble rises; none: no bubble. */
	ACharacter* Body = nullptr;
	/** Where he stands: a Say's hearers are near it. (Its bubble, where his body is not there, rises a man's height above.) */
	FVector Where = FVector::ZeroVector;
	/** The prepared line as the design wrote it ("{player}, is the road clear?"). bNameIsSelf: its {name} is the speaker. */
	FString Line;
	bool bNameIsSelf = false;
	/** What fills it, as the game's data has it: another AI player's name, the name of the player it is said to, that
	 *  player's mount, the place he stands at. */
	FString Other;
	FString Player;
	FString Mount;
	FString Place;
	/** A whisper's one hearer. */
	APlayerController* To = nullptr;
};

/** What the players say to the crowd (the AI players' code answers). Game thread, on a dedicated server only. */
class IBSCrowdEars
{
public:
	virtual ~IBSCrowdEars() = default;

	/** The AI player of that name who is online (capitals ignored): his name as the game has it. Empty: none. */
	virtual FString NameInCrowd(const FString& Name) const = 0;

	/** A player has whispered to him (a name NameInCrowd gave; the whisper passed the checks of a player's whisper). */
	virtual void HearWhisper(APlayerController& From, const FString& Name) = 0;

	/** A player's hero has made an emote of the list (its command word), at At if it was aimed at someone near him. */
	virtual void SeeEmote(APawn& By, FName Word, const AActor* At) = 0;
};

struct BROKENSKY_API FBSNetCrowdChat
{
	/** Once for the whole process (FBSNetChat::RegisterOnce calls it): the clients' notice. */
	static void RegisterOnce();

	/** The crowd of that world hears the players from now on (null: nobody does; then a whisper to an AI player is a
	 *  whisper to a name nobody has). */
	static void SetEars(const UWorld* World, IBSCrowdEars* Ears);
	static IBSCrowdEars* EarsOf(const UWorld* World);

	/** On a dedicated server: the line to each player who hears it. How many that were; 0 anywhere else. */
	static int32 SendLine(UWorld* World, const FBSNetCrowdLine& Line);

	/** On a dedicated server: an AI player's emote of the list, at the hero At if it is made to one, in the chat of each
	 *  player within Say's reach of him. How many that were. (The clip is the emote component's.) */
	static int32 SendEmote(UWorld* World, const FBSHeroIdentity& Who, const FVector& Where, FName Word, const AActor* At);
};
