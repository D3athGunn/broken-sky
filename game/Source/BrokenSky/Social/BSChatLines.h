#pragma once

#include "CoreMinimal.h"
#include "BSChatTypes.h"

class FJsonValue;
class FJsonObject;

/** One prepared line, as written in the design data. */
struct FBSChatLine
{
	FString Text;
	EBSChatChannel Channel = EBSChatChannel::Say;
	bool bHasChannel = false;
	/** How the speaker writes (plain, proper, keen, ...): a hero says the lines of its own voice. None fits anyone. */
	FName Voice;
	/** A line about one mount of the player (mount_riding_horse); "any" or none fits every mount. */
	FName Mount;
	/** A line only members of this guild say (g_five_hands). */
	FName Guild;
	/** An emote that goes with the line (wave, bow, ...), if the data names one. */
	FName Emote;
	/** If not empty, only speakers of these classes, races or archetypes say it. */
	TArray<FName> Classes;
	TArray<FName> Races;
	TArray<FName> Archetypes;
	int32 MinLevel = 0;
	int32 MaxLevel = 0;
	/** An emote's sentence: Text is as the data writes it, and its {name} (the one who does it) is filled as {self}. */
	bool bNameIsSelf = false;
};

/** One turn of a prepared exchange: a question in the zone channel and its answer. */
struct FBSChatTurn
{
	FName Voice;
	FString Text;
};

struct FBSChatConversation
{
	FName Situation;
	EBSChatChannel Channel = EBSChatChannel::Zone;
	TArray<FBSChatTurn> Turns;
	/** The clock when it was last played. */
	double LastUsed = -1.e9;
};

/** What a line's placeholders are filled from. */
struct FBSLineContext
{
	const FBSHeroIdentity* Speaker = nullptr;
	FName Archetype;
	FName Voice;
	/** The speaker's guild id in the design (g_five_hands), for lines written for one guild. */
	FName SpeakerGuildId;
	/** The player's name; "friend" stands in when the player has none yet. */
	FString PlayerName;
	/** The player's mount: its design id (mount_riding_horse) and its name in lower case ("riding horse"). */
	FName PlayerMountId;
	FString PlayerMountName;
	/** Another AI player the line names: {name} in the design's lines. */
	FString OtherName;
	/** The place the speaker is at, as shown to players. */
	FString Place;
	/** Who an emote is aimed at. */
	FString Target;
	/** Seconds on the caller's clock: repeats are measured on it. */
	double Now = 0.0;
};

/**
 * The prepared lines of AI players, by situation ("lfg", "greet_player", "square_idle", ...) and voice.
 * No model runs in the game: every line was written in advance (design/lines.json) and is drawn from here.
 * A situation's lines of one voice are dealt like a deck (none comes again before the rest were used), and a
 * text that was said in the last RepeatSeconds is skipped while another fits.
 *
 * Placeholders, as the design's lines.json defines them: {player} the player's hero, {mount} the player's
 * mount, {guild} the speaker's guild, {name} another AI player, {target} an emote's target. This reader adds
 * {self} for the speaker (the design's emote texts say {name} for the one who emotes; they are read as {self}),
 * and {class} {race} {level} {place} for hand-made files. A line whose placeholder cannot be filled is skipped.
 */
class BROKENSKY_API FBSChatLineLibrary
{
public:
	void Reset();

	/**
	 * Read design/lines.json: its "ai" list (situation, channel, voice, text, mount, guild), its "conversations"
	 * and its "emotes". A file without an "ai" list is read by walking its whole tree (see BSChatLines.cpp).
	 * Returns the number of lines taken.
	 */
	int32 LoadFromJsonFile(const FString& Path, FString& OutError);

	/** A small set written for tests, used only when the design file is missing. Clearly test data. */
	void AddTestLines();

	void AddLine(FName Situation, const FBSChatLine& Line);

	/** Another name for a situation: Pick(Canonical) also draws from Other. */
	void AddAlias(FName Canonical, FName Other);

	/** True if the situation has a line; with bWantChannel, a line of that channel (or with none named). */
	bool Has(FName Situation, bool bWantChannel = false, EBSChatChannel WantChannel = EBSChatChannel::Say) const;

	/**
	 * Draw a line for the situation: of the speaker's voice if it has any there, else of the plain voice, else of
	 * any. If bWantChannel, only lines of that channel (or with none named) fit. False if nothing fits the speaker.
	 * bMayRepeat is for sentences that are the same for everyone by design ("{self} has come online."): they are
	 * not checked or remembered as repeats.
	 */
	bool Pick(FName Situation, const FBSLineContext& Context, FRandomStream& Random, FString& OutText, FBSChatLine* OutLine = nullptr,
		bool bWantChannel = false, EBSChatChannel WantChannel = EBSChatChannel::Say, bool bMayRepeat = false);

	/** A prepared exchange of this channel that was not played lately (or the one played longest ago). Null if there is none. */
	FBSChatConversation* PickConversation(EBSChatChannel Channel, double Now, FRandomStream& Random);

	/** Fill a text's placeholders the way Pick does. False if one cannot be filled. */
	static bool FillText(const FString& Text, const FBSLineContext& Context, FString& OutText);

	/** Count a text as said (a conversation's turn), so the same words do not follow from a deck. */
	void NoteSaid(const FString& Text, double Now) { Remember(Text, Now); }

	int32 NumLines() const;
	int32 NumSituations() const;
	int32 NumConversations() const { return Conversations.Num(); }

	/** One line per situation, to LogBrokenSky. */
	void DescribeToLog() const;

	/** Times a speaker stayed silent because every line that fitted had been said inside RepeatSeconds. */
	int32 GetForcedRepeats() const { return ForcedRepeats; }

	/** A text is not said again within this many seconds while another line fits. */
	float RepeatSeconds = 300.f;

	/** How many of the last texts are remembered for that. */
	int32 RecentWindow = 96;

	static bool ParseChannel(const FString& Word, EBSChatChannel& OutChannel);

private:
	struct FPool
	{
		FName Situation;
		FName Voice;
		TArray<FBSChatLine> Lines;
		/** The deck: indices of Lines not dealt yet. */
		TArray<int32> Deck;
	};

	struct FRecent
	{
		FString Text;
		double Time = 0.0;
	};

	int32 LoadDesign(const TSharedPtr<FJsonObject>& Root);
	void Walk(const TSharedPtr<FJsonValue>& Value, TArray<FString>& Path, int32& Count);
	void TakeObjectLine(const TSharedPtr<FJsonObject>& Object, const TArray<FString>& Path, int32& Count);
	void TakeLine(const FString& Text, const TArray<FString>& Path, const TSharedPtr<FJsonObject>& Fields, int32& Count);
	bool Fits(const FBSChatLine& Line, const FBSLineContext& Context, bool bWantChannel, EBSChatChannel WantChannel) const;
	bool Serves(const FPool& Pool, FName Situation) const;
	bool SaidLately(const FString& Text, double Now) const;
	void Remember(const FString& Text, double Now);

	/** One pool for each situation and voice. */
	TArray<FPool> Pools;
	TMap<FName, TArray<FName>> Aliases;
	TArray<FBSChatConversation> Conversations;
	TArray<FRecent> Recent;
	int32 ForcedRepeats = 0;
};
