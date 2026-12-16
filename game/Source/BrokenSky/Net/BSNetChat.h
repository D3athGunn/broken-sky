#pragma once

#include "CoreMinimal.h"
#include "BSChatTypes.h"

class APlayerController;

/**
 * Say and Zone chat online (stage 3, part 3; task online-003).
 *
 * On a client joined to a server, a line the player types in Say or Zone (UBSChatSubsystem::PostFromPlayer, through
 * SendLine) goes to the server as the request "chat.say": the channel and the text, nothing else. Nothing is shown on
 * his screen yet. If this client cannot send yet (no controller of his), the line is not shown either: his red line
 * says it was not sent.
 *
 * The server checks it as if a cheater had sent it: a hero of his, exactly a channel and a text, the channel Say or
 * Zone, at most UBSNetSettings::ChatMostCharacters characters as sent, a character that shows once control characters
 * and the characters that turn the writing's direction are taken out (a tab or any line or paragraph break becomes a
 * space; spaces and unseen characters alone are no words), a line that fits the notice the server sends on, and last
 * his chat's credit (ChatBurstLines at once, then ChatLinesPerSecond). The speaker is the server's own hero of that
 * player: his name, race, class and level, never what the client says of itself. A refusal goes back to him alone
 * ("chat.refused", shown on his red line); so does, at most once a second, the word that the requests' own limit
 * dropped a line of his.
 *
 * A line taken goes to every player who hears it, the speaker too ("chat.line", reliable, through each player's own
 * controller): Say to each whose hero stands within UBSChatSettings::SayRadius of the speaker by the server's places,
 * Zone to every player on the server. A Say line carries where the speaker stands and his hero (for the bubble over
 * him, when that hero is on the listener's machine); a Zone line carries neither, so that it tells nobody far away
 * where he is. Each client puts it into its own chat (UBSChatSubsystem::Post) as words a person typed
 * (FBSChatMessage::bTyped: shown as they are, no say radius judged again; no bubble without his hero).
 *
 * Whispers, Party, Guild and Emote (online piece M, lane gear, 12 Dec 2026) go the same way, through the same request
 * and the same checks, and the server alone says who hears each: a whisper only the player whose hero has that name
 * on this server (capitals ignored), and the writer, whose window shows "To ..."; Party the heroes of the writer's
 * party (FBSPartyQuestion); Guild the players whose heroes are of his guild by the server's identity; Emote the heroes
 * within Say's reach. Refused, each with its own reason told only to him: a whisper to a name not on this server (the
 * name comes back with it), a whisper to himself, Party with no party, Guild with no guild. A whisper sends the
 * recipient's name before the words (the second number: its length); an emote sends its kind (0: words a person
 * typed, "/e ..."; 1: an emote of the list, "/wave", by its command word, with whom he aims at if anyone), and each
 * hearer's client tells an emote of the list in its own words (UBSUISubsystem::EmoteLineFor): "You wave." to him (or
 * "You wave at Corin.": the emote's own number comes back to him, and his client names whom it was sent at, also a
 * person of the world, who stands on each client by herself), "Saelis waves at you."
 * to the one he aimed at, "Saelis waves." to the others.
 *
 * The AI players' lines have their own file (BSNetCrowdChat.h, piece S): the crowd of a server sends them, and what a
 * player whispers to one of them, or an emote he makes, is handed on to the crowd from here.
 */
struct BROKENSKY_API FBSNetChat
{
	/** Once for the whole process: the server's handler, the clients' notices, the test word BSNetChatSeen. */
	static void RegisterOnce();

	/** A line the player typed: on a client joined to a server, a Say, Zone, Party, Guild or Whisper line (a whisper
	 *  with its recipient's name) goes to the server (true: the caller shows nothing). False in single player and for
	 *  other channels: the caller posts the line as before. */
	static bool SendLine(UWorld* World, EBSChatChannel Channel, const FString& Text, const FString& Recipient = FString());

	/** An emote on a client joined to a server: words he typed ("/e dances", without his name) or, bCommand, an emote
	 *  of the list by its command word ("wave"), aimed at Target if any (TargetName: as his target's frame names it,
	 *  kept here for his own line). True: it went to the server (the caller shows nothing). False in single player: the
	 *  caller posts the line as before. */
	static bool SendEmote(UWorld* World, bool bCommand, const FString& WordsOrCommand, const AActor* Target = nullptr, const FString& TargetName = FString());

	/** The text a line keeps of what was sent: barred characters out (a tab or a line or paragraph break as a space),
	 *  trimmed. OutTakenOut: how many characters were taken out or changed. */
	static FString CleanWords(const FString& Sent, int32& OutTakenOut);

	/** On the server: this player's chat says that the server closes in so many seconds (the last minute: over the action
	 *  bar too). */
	static void TellOfEnd(APlayerController* Player, int32 Seconds);

	/** Does the text hold a character that shows (not only spaces and unseen characters such as a zero-width space)? */
	static bool HasSeenCharacter(const FString& Words);
};
