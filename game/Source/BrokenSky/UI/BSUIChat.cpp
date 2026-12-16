#include "BSUIChat.h"
#include "BSAIPlayerData.h"
#include "BSText.h"
#include "BSUIPaint.h"
#include "BSUIStyle.h"

namespace
{
	/** Stands for the speaker's name while a line is put together: the name is drawn in bold, the rest plain. */
	const TCHAR* const ChatNameMark = TEXT("\x1F");

	/** What was said: words a person typed (the player's own, another player's online) as they are; an AI player's
	 *  line looked up as a text of the game. */
	FBSArg ChatWords(const FBSChatMessage& Message)
	{
		return (Message.Sender.bIsPlayer || Message.bTyped) ? FBSArg::Typed(TEXT("Words"), Message.Text) : FBSArg(TEXT("Words"), Message.Text);
	}

	/** A line made in the player's language from a pattern with the name's mark: what stands before the name, the name, what follows. */
	void PutAroundName(FBSUIChatLine& Line, const FString& Made, const FString& Name)
	{
		const int32 At = Made.Find(ChatNameMark, ESearchCase::CaseSensitive);
		if (At == INDEX_NONE)
		{
			Line.Body = Made;
			return;
		}
		Line.Prefix = Made.Left(At);
		Line.Name = Name;
		Line.Body = Made.Mid(At + 1);
	}
}

FName FBSUIChatModel::ChannelColor(EBSChatChannel Channel)
{
	switch (Channel)
	{
	case EBSChatChannel::Say: return TEXT("chat.say");
	case EBSChatChannel::Zone: return TEXT("chat.zone");
	case EBSChatChannel::Guild: return TEXT("chat.guild");
	case EBSChatChannel::Party: return TEXT("chat.party");
	case EBSChatChannel::Whisper: return TEXT("chat.whisper");
	case EBSChatChannel::System: return TEXT("chat.system");
	// The kit has no token for emotes: they are told in the quiet ivory, in italics.
	case EBSChatChannel::Emote: return TEXT("ivory.dim");
	default: return TEXT("chat.say");
	}
}

bool FBSUIChatModel::ReadWhisper(const FString& Typed, FString& OutTo, FString& OutWords)
{
	int32 NameEnd = INDEX_NONE;
	if (!Typed.FindChar(TEXT(' '), NameEnd) || NameEnd == 0)
	{
		return false;
	}
	OutTo = Typed.Left(NameEnd);
	for (const FString& Name : BSAIPlayerDataIO::NamesOfSeveralWords())
	{
		if (Typed.StartsWith(Name + TEXT(" "), ESearchCase::IgnoreCase))
		{
			OutTo = Name;
			NameEnd = Name.Len();
			break;
		}
		if (Name.StartsWith(Typed, ESearchCase::IgnoreCase))
		{
			return false;
		}
	}
	OutWords = Typed.Mid(NameEnd + 1);
	return true;
}

void FBSUIChatModel::OpenTab(EBSUIChatTab Tab)
{
	const bool bToGroup = Tab == EBSUIChatTab::Group;
	if (bToGroup && !bGroupTab)
	{
		ChannelBefore = TypeChannel;
		TypeChannel = EBSChatChannel::Party;
	}
	else if (!bToGroup && bGroupTab)
	{
		TypeChannel = ChannelBefore;
	}
	bGroupTab = bToGroup;
	bCombatTab = Tab == EBSUIChatTab::Combat;
	ScrollRows = 0;
}

void FBSUIChatModel::Trim(int32 KeepLines)
{
	const int32 Limit = FMath::Max(KeepLines, 8);
	if (Lines.Num() > Limit)
	{
		Lines.RemoveAt(0, Lines.Num() - Limit, EAllowShrinking::No);
	}
}

void FBSUIChatModel::AddMessage(const FBSChatMessage& Message, double Now, int32 KeepLines)
{
	FBSUIChatLine Line;
	Line.Serial = NextSerial++;
	Line.Channel = Message.Channel;
	Line.bGroup = Message.Channel == EBSChatChannel::Party;
	Line.ColorToken = ChannelColor(Message.Channel);
	Line.Time = Now;

	// The line is made in the player's language now (its words are broken into rows later, which no translation
	// knows); the speaker's name keeps its place in the sentence through the mark.
	switch (Message.Channel)
	{
	case EBSChatChannel::System:
		Line.Body = FBSText::Tr(Message.Text);
		break;
	case EBSChatChannel::Emote:
		// An emote is a whole sentence: "Corin waves at you."
		Line.Body = FBSText::Tr(Message.Text);
		Line.bItalic = true;
		break;
	case EBSChatChannel::Say:
		PutAroundName(Line, BSFMT("{Name} says: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Sender.Name);
		break;
	case EBSChatChannel::Whisper:
		if (Message.Sender.bIsPlayer)
		{
			PutAroundName(Line, BSFMT("To {Name}: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Recipient);
		}
		else
		{
			PutAroundName(Line, BSFMT("{Name} whispers: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Sender.Name);
			LastWhisperFrom = Message.Sender.Name;
		}
		break;
	case EBSChatChannel::Zone:
		PutAroundName(Line, BSFMT("[Zone] {Name}: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Sender.Name);
		break;
	case EBSChatChannel::Guild:
		PutAroundName(Line, BSFMT("[Guild] {Name}: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Sender.Name);
		break;
	case EBSChatChannel::Party:
		PutAroundName(Line, BSFMT("[Group] {Name}: {Words}", FBSArg::Plain(TEXT("Name"), ChatNameMark), ChatWords(Message)), Message.Sender.Name);
		break;
	default:
		Line.Body = FBSText::Tr(Message.Text);
		break;
	}

	// A view that is scrolled back stays on the lines it shows.
	Lines.Add(MoveTemp(Line));
	LastActivity = Now;
	Trim(KeepLines);
}

void FBSUIChatModel::AddLocal(const FString& Text, FName ColorToken, bool bCombat, double Now, int32 KeepLines, bool bGroup)
{
	FBSUIChatLine Line;
	Line.Serial = NextSerial++;
	Line.Channel = EBSChatChannel::System;
	Line.bCombat = bCombat;
	Line.bGroup = bGroup;
	// In the player's language now: the line's words are broken into rows, which no translation knows.
	Line.Body = FBSText::Tr(Text);
	Line.ColorToken = ColorToken;
	Line.Time = Now;
	Lines.Add(MoveTemp(Line));
	LastActivity = Now;
	Trim(KeepLines);
}

void FBSUIChatModel::Layout(FBSUIChatLine& Line, const FBSUIStyle& Style, float Width, float Scale)
{
	if (Line.LaidWidth == Width && Line.LaidScale == Scale && Line.Rows.Num() > 0)
	{
		return;
	}
	Line.LaidWidth = Width;
	Line.LaidScale = Scale;
	Line.Rows.Reset();

	static const FName ChatType(TEXT("chat"));
	const FBSUITypeStyle& Plain = Style.Type(ChatType);
	const FSlateFontInfo PlainFont = Line.bItalic ? Style.MakeFont(TEXT("text"), 400, true, Plain.SizePx) : Plain.Font;
	const FSlateFontInfo BoldFont = Style.MakeFont(TEXT("text"), 700, false, Plain.SizePx);

	// The line as words, each with the spaces after it and its face.
	struct FWord
	{
		FString Text;
		bool bBold = false;
	};
	TArray<FWord> Words;
	auto Split = [&Words](const FString& Part, bool bBold)
	{
		int32 Start = 0;
		const int32 Length = Part.Len();
		while (Start < Length)
		{
			int32 End = Start;
			while (End < Length && Part[End] != TEXT(' '))
			{
				++End;
			}
			while (End < Length && Part[End] == TEXT(' '))
			{
				++End;
			}
			Words.Add({ Part.Mid(Start, End - Start), bBold });
			Start = End;
		}
	};
	Split(Line.Prefix, false);
	// (The line's words are in the player's language already, or are what somebody typed: measured and drawn as they
	// are. The speaker's name is written as the name plates write the game's own people.)
	Split(FBSText::Name(Line.Name), true);
	Split(Line.Body, false);

	Line.Rows.AddDefaulted();
	float X = 0.f;
	auto Put = [&](const FString& Text, bool bBold, float Advance)
	{
		FBSUIChatRow& Row = Line.Rows.Last();
		if (Row.Segments.Num() > 0 && Row.Segments.Last().bBold == bBold)
		{
			Row.Segments.Last().Text += Text;
		}
		else
		{
			Row.Segments.Add({ Text, bBold, X });
		}
		X += Advance;
	};
	auto NewRow = [&]()
	{
		Line.Rows.AddDefaulted();
		X = 0.f;
	};

	for (const FWord& Word : Words)
	{
		const FSlateFontInfo& Font = Word.bBold ? BoldFont : PlainFont;
		const FString Bare = Word.Text.TrimEnd();
		const float BareWidth = FBSUIPaint::MeasureRaw(Bare, Font, Scale);
		const float FullWidth = Bare.Len() == Word.Text.Len() ? BareWidth : FBSUIPaint::MeasureRaw(Word.Text + TEXT("."), Font, Scale) - FBSUIPaint::MeasureRaw(TEXT("."), Font, Scale);
		if (X + BareWidth <= Width)
		{
			Put(Word.Text, Word.bBold, FullWidth);
			continue;
		}
		if (BareWidth <= Width)
		{
			NewRow();
			Put(Word.Text, Word.bBold, FullWidth);
			continue;
		}
		// A word wider than the window: broken where it must be.
		if (X > 0.f)
		{
			NewRow();
		}
		FString Rest = Word.Text;
		while (!Rest.IsEmpty())
		{
			int32 Count = Rest.Len();
			while (Count > 1 && FBSUIPaint::MeasureRaw(Rest.Left(Count), Font, Scale) > Width)
			{
				--Count;
			}
			const FString Piece = Rest.Left(Count);
			Rest.RightChopInline(Count);
			Put(Piece, Word.bBold, FBSUIPaint::MeasureRaw(Piece, Font, Scale));
			if (!Rest.IsEmpty())
			{
				NewRow();
			}
		}
	}
	if (Line.Rows.Num() > 1 && Line.Rows.Last().Segments.Num() == 0)
	{
		Line.Rows.Pop();
	}
}
