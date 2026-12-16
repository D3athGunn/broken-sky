#pragma once

#include "CoreMinimal.h"
#include "BSChatTypes.h"

class FBSUIStyle;

/** The chat's tabs. */
enum class EBSUIChatTab : uint8
{
	General = 0,
	Combat,
	Group,
};

/** A run of one face on a row of the chat: plain, bold (a name) or italic (an emote). */
struct FBSUIChatSegment
{
	FString Text;
	bool bBold = false;
	/** Design pixels from the row's left edge. */
	float X = 0.f;
};

struct FBSUIChatRow
{
	TArray<FBSUIChatSegment> Segments;
};

/** One message as the chat window shows it. */
struct FBSUIChatLine
{
	int32 Serial = 0;
	EBSChatChannel Channel = EBSChatChannel::System;
	/** True for a line of the Combat tab; everything else is on General. */
	bool bCombat = false;
	/** True for a line of the Group tab too: what a member says to the group, and the group's news. */
	bool bGroup = false;
	/** Drawn as Prefix, Name in bold, Body: "[Zone] " "Corin" ": anyone for the Riftway?" */
	FString Prefix;
	FString Name;
	FString Body;
	/** A colour token of the kit: chat.zone, chat.error. */
	FName ColorToken;
	bool bItalic = false;
	/** Game seconds when it was said: the line fades by its age. */
	double Time = 0.0;

	// The wrapped rows, laid out for one width and scale.
	float LaidWidth = -1.f;
	float LaidScale = 0.f;
	TArray<FBSUIChatRow> Rows;
};

/**
 * What the chat window holds: the lines it shows, the tab that is open, how far it is scrolled, and the channel
 * the next typed line goes to. The lines come from the game's chat (BSChatSubsystem) and from the interface
 * itself (errors, the combat log later).
 */
class FBSUIChatModel
{
public:
	/** A message of the game's chat, formatted the kit's way. */
	void AddMessage(const FBSChatMessage& Message, double Now, int32 KeepLines);

	/** A line of the interface's own: an error, a hint, a combat log line. */
	void AddLocal(const FString& Text, FName ColorToken, bool bCombat, double Now, int32 KeepLines, bool bGroup = false);

	/** Wrap a line to a width in design pixels, if it is not laid out for that width and scale already. */
	static void Layout(FBSUIChatLine& Line, const FBSUIStyle& Style, float Width, float Scale);

	/** The colour token of a channel. */
	static FName ChannelColor(EBSChatChannel Channel);

	/**
	 * What follows "/w ": "Corin are you there?" is Corin and the words. False while the name is not whole yet: no space
	 * after it, or what is typed can still become an AI player's name of two words ("Sir Lo", then "Sir Loaf ").
	 */
	static bool ReadWhisper(const FString& Typed, FString& OutTo, FString& OutWords);

	/** Open a tab. The Group tab is for talking to the group: the typed line goes there while it is open, and where it went
	 *  before once another tab is opened. */
	void OpenTab(EBSUIChatTab Tab);
	EBSUIChatTab GetTab() const { return bGroupTab ? EBSUIChatTab::Group : bCombatTab ? EBSUIChatTab::Combat : EBSUIChatTab::General; }

	/** Is this line on the tab that is open? (The group's lines are on General too.) */
	bool IsOnTab(const FBSUIChatLine& Line) const { return bGroupTab ? Line.bGroup : Line.bCombat == bCombatTab; }

	void Clear() { Lines.Reset(); ScrollRows = 0; }

	TArray<FBSUIChatLine> Lines;

	/** False: General. True: Combat. */
	bool bCombatTab = false;

	/** The Group tab: on a client joined to a server only. Set by OpenTab, with bCombatTab false. */
	bool bGroupTab = false;

	/** Where the Group tab was last drawn, in the chat's own pixels (the others' places are the widget's). */
	FBox2f GroupTabRect = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);

	/** Rows scrolled up from the newest line. */
	int32 ScrollRows = 0;

	/** Where a typed line goes when it names no channel. */
	EBSChatChannel TypeChannel = EBSChatChannel::Say;
	FString WhisperTo;

	/** Who whispered to the player last (for /r). */
	FString LastWhisperFrom;

	/** Game seconds when a line last arrived, or the player last touched the chat. */
	double LastActivity = -1000.0;

private:
	void Trim(int32 KeepLines);
	/** The channel to go back to when the Group tab is left. */
	EBSChatChannel ChannelBefore = EBSChatChannel::Say;
	int32 NextSerial = 1;
};
