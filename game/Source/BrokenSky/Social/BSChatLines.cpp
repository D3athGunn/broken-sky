#include "BSChatLines.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const FName VoicePlain(TEXT("plain"));
	const FName MountAny(TEXT("any"));

	/** Keys that only wrap lines and say nothing about them. */
	bool IsWrapperKey(const FString& Key)
	{
		static const TCHAR* Wrappers[] = { TEXT("lines"), TEXT("texts"), TEXT("variants"), TEXT("items"), TEXT("entries"), TEXT("pool"),
			TEXT("pools"), TEXT("situations"), TEXT("channels"), TEXT("data"), TEXT("chat"), TEXT("by_situation"), TEXT("by_channel") };
		for (const TCHAR* Wrapper : Wrappers)
		{
			if (Key.Equals(Wrapper, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	/** Keys whose content is never a line of an AI player. */
	bool IsSkippedKey(const FString& Key)
	{
		if (Key.StartsWith(TEXT("_")))
		{
			return true;
		}
		static const TCHAR* Skipped[] = { TEXT("about"), TEXT("note"), TEXT("notes"), TEXT("readme"), TEXT("placeholders"), TEXT("schema"),
			TEXT("version"), TEXT("meta"), TEXT("rules"), TEXT("names"), TEXT("sources"), TEXT("pacing"), TEXT("fields"), TEXT("npc"), TEXT("npcs"),
			TEXT("scenes"), TEXT("talks"), TEXT("classes"), TEXT("races"), TEXT("archetypes"), TEXT("tags"), TEXT("counts") };
		for (const TCHAR* Word : Skipped)
		{
			if (Key.Equals(Word, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	FString ChannelWord(EBSChatChannel Channel)
	{
		switch (Channel)
		{
		case EBSChatChannel::Say: return TEXT("say");
		case EBSChatChannel::Zone: return TEXT("zone");
		case EBSChatChannel::Guild: return TEXT("guild");
		case EBSChatChannel::Party: return TEXT("party");
		case EBSChatChannel::Whisper: return TEXT("whisper");
		case EBSChatChannel::System: return TEXT("system");
		default: return TEXT("emote");
		}
	}

	FString Readable(FName Id)
	{
		return Id.ToString().Replace(TEXT("_"), TEXT(" "));
	}

	FName Lower(const FString& Word)
	{
		return FName(*Word.TrimStartAndEnd().ToLower());
	}

	void ReadNames(const TSharedPtr<FJsonObject>& Object, const TCHAR* One, const TCHAR* Many, TArray<FName>& Out)
	{
		FString Word;
		if (Object->TryGetStringField(One, Word) && !Word.IsEmpty() && !Word.Equals(TEXT("any"), ESearchCase::IgnoreCase))
		{
			Out.AddUnique(Lower(Word));
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Object->TryGetArrayField(Many, List))
		{
			for (const TSharedPtr<FJsonValue>& Item : *List)
			{
				if (Item.IsValid() && Item->TryGetString(Word) && !Word.IsEmpty())
				{
					Out.AddUnique(Lower(Word));
				}
			}
		}
	}
}

bool FBSChatLineLibrary::ParseChannel(const FString& Word, EBSChatChannel& OutChannel)
{
	const FString Text = Word.ToLower();
	if (Text == TEXT("say") || Text == TEXT("local")) { OutChannel = EBSChatChannel::Say; return true; }
	if (Text == TEXT("zone") || Text == TEXT("general") || Text == TEXT("trade") || Text == TEXT("yell")) { OutChannel = EBSChatChannel::Zone; return true; }
	if (Text == TEXT("guild")) { OutChannel = EBSChatChannel::Guild; return true; }
	if (Text == TEXT("party") || Text == TEXT("group")) { OutChannel = EBSChatChannel::Party; return true; }
	if (Text == TEXT("whisper") || Text == TEXT("tell")) { OutChannel = EBSChatChannel::Whisper; return true; }
	if (Text == TEXT("system")) { OutChannel = EBSChatChannel::System; return true; }
	if (Text == TEXT("emote") || Text == TEXT("emotes")) { OutChannel = EBSChatChannel::Emote; return true; }
	return false;
}

void FBSChatLineLibrary::Reset()
{
	Pools.Reset();
	Aliases.Reset();
	Conversations.Reset();
	Recent.Reset();
	ForcedRepeats = 0;
}

void FBSChatLineLibrary::AddLine(FName Situation, const FBSChatLine& Line)
{
	if (Situation.IsNone() || Line.Text.IsEmpty())
	{
		return;
	}
	for (FPool& Pool : Pools)
	{
		if (Pool.Situation == Situation && Pool.Voice == Line.Voice)
		{
			Pool.Lines.Add(Line);
			return;
		}
	}
	FPool& Pool = Pools.AddDefaulted_GetRef();
	Pool.Situation = Situation;
	Pool.Voice = Line.Voice;
	Pool.Lines.Add(Line);
}

void FBSChatLineLibrary::AddAlias(FName Canonical, FName Other)
{
	if (Canonical != Other)
	{
		Aliases.FindOrAdd(Canonical).AddUnique(Other);
	}
}

int32 FBSChatLineLibrary::NumLines() const
{
	int32 Count = 0;
	for (const FPool& Pool : Pools)
	{
		Count += Pool.Lines.Num();
	}
	return Count;
}

int32 FBSChatLineLibrary::NumSituations() const
{
	TSet<FName> Names;
	for (const FPool& Pool : Pools)
	{
		Names.Add(Pool.Situation);
	}
	return Names.Num();
}

int32 FBSChatLineLibrary::LoadFromJsonFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return 0;
	}
	TSharedPtr<FJsonValue> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("%s is not JSON: %s"), *Path, *Reader->GetErrorMessage());
		return 0;
	}
	// The design's own shape: AI players' lines are the "ai" list; NPC lines, scenes and talks belong to others.
	const TArray<TSharedPtr<FJsonValue>>* AiList = nullptr;
	if (Root->Type == EJson::Object && Root->AsObject()->TryGetArrayField(TEXT("ai"), AiList))
	{
		return LoadDesign(Root->AsObject());
	}
	int32 Count = 0;
	TArray<FString> PathKeys;
	Walk(Root, PathKeys, Count);
	return Count;
}

/**
 * design/lines.json:
 *   ai[]             { id, situation, channel, voice, text, mount?, guild? }
 *   conversations[]  { id, situation, channel, turns[] of { voice, text } }
 *   emotes[]         { id "em_wave", other "{name} waves.", other_at_you "{name} waves at you.", animation }
 * An emote's two sentences become the situations emote_<name> (at the player) and emote_<name>_other.
 */
int32 FBSChatLineLibrary::LoadDesign(const TSharedPtr<FJsonObject>& Root)
{
	int32 Count = 0;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->TryGetArrayField(TEXT("ai"), List))
	{
		for (const TSharedPtr<FJsonValue>& Item : *List)
		{
			if (!Item.IsValid() || Item->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> Object = Item->AsObject();
			FBSChatLine Line;
			FString Situation;
			FString Word;
			if (!Object->TryGetStringField(TEXT("text"), Line.Text) || !Object->TryGetStringField(TEXT("situation"), Situation))
			{
				continue;
			}
			if (Object->TryGetStringField(TEXT("channel"), Word))
			{
				Line.bHasChannel = ParseChannel(Word, Line.Channel);
			}
			if (Object->TryGetStringField(TEXT("voice"), Word)) { Line.Voice = Lower(Word); }
			if (Object->TryGetStringField(TEXT("mount"), Word)) { Line.Mount = Lower(Word); }
			if (Object->TryGetStringField(TEXT("guild"), Word)) { Line.Guild = Lower(Word); }
			AddLine(Lower(Situation), Line);
			++Count;
		}
	}
	if (Root->TryGetArrayField(TEXT("conversations"), List))
	{
		for (const TSharedPtr<FJsonValue>& Item : *List)
		{
			if (!Item.IsValid() || Item->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> Object = Item->AsObject();
			FBSChatConversation Conversation;
			FString Word;
			if (Object->TryGetStringField(TEXT("situation"), Word)) { Conversation.Situation = Lower(Word); }
			if (Object->TryGetStringField(TEXT("channel"), Word)) { ParseChannel(Word, Conversation.Channel); }
			const TArray<TSharedPtr<FJsonValue>>* Turns = nullptr;
			if (Object->TryGetArrayField(TEXT("turns"), Turns))
			{
				for (const TSharedPtr<FJsonValue>& TurnValue : *Turns)
				{
					FBSChatTurn Turn;
					if (TurnValue.IsValid() && TurnValue->Type == EJson::Object && TurnValue->AsObject()->TryGetStringField(TEXT("text"), Turn.Text))
					{
						if (TurnValue->AsObject()->TryGetStringField(TEXT("voice"), Word)) { Turn.Voice = Lower(Word); }
						Conversation.Turns.Add(Turn);
					}
				}
			}
			if (Conversation.Turns.Num() >= 2)
			{
				Conversations.Add(Conversation);
				Count += Conversation.Turns.Num();
			}
		}
	}
	if (Root->TryGetArrayField(TEXT("emotes"), List))
	{
		for (const TSharedPtr<FJsonValue>& Item : *List)
		{
			if (!Item.IsValid() || Item->Type != EJson::Object)
			{
				continue;
			}
			const TSharedPtr<FJsonObject> Object = Item->AsObject();
			FString Id;
			if (!Object->TryGetStringField(TEXT("id"), Id))
			{
				continue;
			}
			Id.RemoveFromStart(TEXT("em_"));
			FBSChatLine Line;
			Line.Channel = EBSChatChannel::Emote;
			Line.bHasChannel = true;
			// The sentence is kept as the data writes it (so that it is looked up whole); its {name} is filled as {self}.
			Line.bNameIsSelf = true;
			if (Object->TryGetStringField(TEXT("other_at_you"), Line.Text))
			{
				AddLine(FName(*(TEXT("emote_") + Id.ToLower())), Line);
				++Count;
			}
			if (Object->TryGetStringField(TEXT("other"), Line.Text))
			{
				AddLine(FName(*(TEXT("emote_") + Id.ToLower() + TEXT("_other"))), Line);
				++Count;
			}
		}
	}
	return Count;
}

/**
 * Any other file is read by its own shape: the reader walks the whole tree and keeps the keys on the way down
 * as the address of the line. A key that names a channel (say, zone, guild, party, whisper, system, emote) sets
 * the channel, the other keys joined by dots name the situation. A line is a string inside an array, or an
 * object with a "text". So these read the same:
 *   { "zone": { "lfg": ["...", "..."] } }
 *   { "lines": [ { "channel": "zone", "situation": "lfg", "text": "..." } ] }
 */
void FBSChatLineLibrary::Walk(const TSharedPtr<FJsonValue>& Value, TArray<FString>& Path, int32& Count)
{
	if (!Value.IsValid())
	{
		return;
	}
	if (Value->Type == EJson::Array)
	{
		for (const TSharedPtr<FJsonValue>& Item : Value->AsArray())
		{
			if (!Item.IsValid())
			{
				continue;
			}
			if (Item->Type == EJson::String)
			{
				TakeLine(Item->AsString(), Path, nullptr, Count);
			}
			else
			{
				Walk(Item, Path, Count);
			}
		}
		return;
	}
	if (Value->Type != EJson::Object)
	{
		return;
	}

	const TSharedPtr<FJsonObject> Object = Value->AsObject();
	FString LineText;
	if (Object->TryGetStringField(TEXT("text"), LineText) || Object->TryGetStringField(TEXT("line"), LineText))
	{
		TakeObjectLine(Object, Path, Count);
		return;
	}

	// An object that describes a group of lines: its channel and its id go on the address.
	int32 Pushed = 0;
	FString Word;
	if (Object->TryGetStringField(TEXT("channel"), Word) && !Word.IsEmpty())
	{
		Path.Push(Word);
		++Pushed;
	}
	for (const TCHAR* IdKey : { TEXT("situation"), TEXT("id"), TEXT("key"), TEXT("when") })
	{
		if (Object->TryGetStringField(IdKey, Word) && !Word.IsEmpty())
		{
			Path.Push(Word);
			++Pushed;
			break;
		}
	}

	for (const auto& Pair : Object->Values)
	{
		const FString Key(*Pair.Key);
		if (!Pair.Value.IsValid() || IsSkippedKey(Key))
		{
			continue;
		}
		if (Pair.Value->Type != EJson::Array && Pair.Value->Type != EJson::Object)
		{
			continue;   // a plain field (a note, a number): never a line
		}
		if (IsWrapperKey(Key))
		{
			Walk(Pair.Value, Path, Count);
		}
		else
		{
			Path.Push(Key);
			Walk(Pair.Value, Path, Count);
			Path.Pop();
		}
	}

	for (; Pushed > 0; --Pushed)
	{
		Path.Pop();
	}
}

void FBSChatLineLibrary::TakeObjectLine(const TSharedPtr<FJsonObject>& Object, const TArray<FString>& Path, int32& Count)
{
	FString Text;
	if (!Object->TryGetStringField(TEXT("text"), Text))
	{
		Object->TryGetStringField(TEXT("line"), Text);
	}
	TArray<FString> Address = Path;
	FString Word;
	if (Object->TryGetStringField(TEXT("channel"), Word) && !Word.IsEmpty())
	{
		Address.Insert(Word, 0);
	}
	for (const TCHAR* IdKey : { TEXT("situation"), TEXT("when"), TEXT("kind") })
	{
		if (Object->TryGetStringField(IdKey, Word) && !Word.IsEmpty())
		{
			Address.Add(Word);
			break;
		}
	}
	TakeLine(Text, Address, Object, Count);
}

void FBSChatLineLibrary::TakeLine(const FString& Text, const TArray<FString>& Path, const TSharedPtr<FJsonObject>& Fields, int32& Count)
{
	const FString Clean = Text.TrimStartAndEnd();
	if (Clean.IsEmpty())
	{
		return;
	}

	FBSChatLine Line;
	Line.Text = Clean;
	FString Situation;
	for (const FString& Key : Path)
	{
		EBSChatChannel Channel;
		if (!Line.bHasChannel && ParseChannel(Key, Channel))
		{
			Line.Channel = Channel;
			Line.bHasChannel = true;
			continue;
		}
		if (!Situation.IsEmpty())
		{
			Situation += TEXT(".");
		}
		Situation += Key.ToLower();
	}
	if (Situation.IsEmpty())
	{
		// Lines filed under a channel alone are the general talk of that channel.
		Situation = Line.bHasChannel ? ChannelWord(Line.Channel) : FString(TEXT("misc"));
	}

	if (Fields.IsValid())
	{
		FString Word;
		if (Fields->TryGetStringField(TEXT("emote"), Word) && !Word.IsEmpty()) { Line.Emote = Lower(Word); }
		if (Fields->TryGetStringField(TEXT("voice"), Word) && !Word.IsEmpty()) { Line.Voice = Lower(Word); }
		if (Fields->TryGetStringField(TEXT("mount"), Word) && !Word.IsEmpty()) { Line.Mount = Lower(Word); }
		if (Fields->TryGetStringField(TEXT("guild"), Word) && !Word.IsEmpty()) { Line.Guild = Lower(Word); }
		ReadNames(Fields, TEXT("class"), TEXT("classes"), Line.Classes);
		ReadNames(Fields, TEXT("race"), TEXT("races"), Line.Races);
		ReadNames(Fields, TEXT("archetype"), TEXT("archetypes"), Line.Archetypes);
		double Number = 0.0;
		if (Fields->TryGetNumberField(TEXT("min_level"), Number)) { Line.MinLevel = FMath::RoundToInt32(Number); }
		if (Fields->TryGetNumberField(TEXT("max_level"), Number)) { Line.MaxLevel = FMath::RoundToInt32(Number); }
	}

	AddLine(FName(*Situation), Line);
	++Count;
}

bool FBSChatLineLibrary::Serves(const FPool& Pool, FName Situation) const
{
	if (Pool.Situation == Situation)
	{
		return true;
	}
	const TArray<FName>* Others = Aliases.Find(Situation);
	if (Others && Others->Contains(Pool.Situation))
	{
		return true;
	}
	// A dotted child: "lfg.tank" serves "lfg".
	const FString Name = Pool.Situation.ToString();
	const FString Wanted = Situation.ToString();
	return Name.Len() > Wanted.Len() && Name[Wanted.Len()] == TEXT('.') && Name.StartsWith(Wanted);
}

bool FBSChatLineLibrary::Has(FName Situation, bool bWantChannel, EBSChatChannel WantChannel) const
{
	for (const FPool& Pool : Pools)
	{
		if (!Serves(Pool, Situation))
		{
			continue;
		}
		if (!bWantChannel)
		{
			return true;
		}
		for (const FBSChatLine& Line : Pool.Lines)
		{
			if (!Line.bHasChannel || Line.Channel == WantChannel)
			{
				return true;
			}
		}
	}
	return false;
}

bool FBSChatLineLibrary::Fits(const FBSChatLine& Line, const FBSLineContext& Context, bool bWantChannel, EBSChatChannel WantChannel) const
{
	if (bWantChannel && Line.bHasChannel && Line.Channel != WantChannel)
	{
		return false;
	}
	if (!Line.Mount.IsNone() && Line.Mount != MountAny && Line.Mount != Context.PlayerMountId)
	{
		return false;
	}
	if (!Line.Guild.IsNone() && Line.Guild != Context.SpeakerGuildId)
	{
		return false;
	}
	if (const FBSHeroIdentity* Speaker = Context.Speaker)
	{
		if (Line.Classes.Num() > 0 && !Line.Classes.Contains(Speaker->ClassId)) { return false; }
		if (Line.Races.Num() > 0 && !Line.Races.Contains(Speaker->RaceId)) { return false; }
		if (Line.MinLevel > 0 && Speaker->Level < Line.MinLevel) { return false; }
		if (Line.MaxLevel > 0 && Speaker->Level > Line.MaxLevel) { return false; }
	}
	if (Line.Archetypes.Num() > 0 && !Line.Archetypes.Contains(Context.Archetype))
	{
		return false;
	}
	return true;
}

bool FBSChatLineLibrary::FillText(const FString& Text, const FBSLineContext& Context, FString& OutText)
{
	OutText = Text;
	if (!OutText.Contains(TEXT("{")))
	{
		return true;
	}

	const FBSHeroIdentity* Speaker = Context.Speaker;
	auto Put = [&OutText](const TCHAR* Token, const FString& Value) -> bool
	{
		if (!OutText.Contains(Token))
		{
			return true;
		}
		if (Value.IsEmpty())
		{
			return false;
		}
		OutText.ReplaceInline(Token, *Value, ESearchCase::IgnoreCase);
		return true;
	};

	// The player's name goes in as it is; the names of the game (its people, guild, class, race, mount, place) in the
	// player's language, as the name plates write them.
	const FString Player = Context.PlayerName.IsEmpty() ? FBSText::Tr(BSLOC("friend")) : Context.PlayerName;
	const bool bFilled =
		Put(TEXT("{self}"), Speaker ? (Speaker->bIsPlayer ? Speaker->Name : FBSText::Name(Speaker->Name)) : FString())
		&& Put(TEXT("{name}"), Context.OtherName == Context.PlayerName ? Context.OtherName : FBSText::Name(Context.OtherName))
		&& Put(TEXT("{guild}"), Speaker && !Speaker->Guild.IsEmpty() ? FBSText::Tr(Speaker->Guild) : FString())
		&& Put(TEXT("{class}"), Speaker ? FBSText::Tr(Readable(Speaker->ClassId)) : FString())
		&& Put(TEXT("{race}"), Speaker ? FBSText::Tr(Readable(Speaker->RaceId)) : FString())
		&& Put(TEXT("{level}"), Speaker ? FString::FromInt(Speaker->Level) : FString())
		&& Put(TEXT("{player}"), Player)
		&& Put(TEXT("{mount}"), Context.PlayerMountName.IsEmpty() ? FString() : FBSText::Tr(Context.PlayerMountName))
		&& Put(TEXT("{place}"), Context.Place.IsEmpty() ? FString() : FBSText::Tr(Context.Place))
		&& Put(TEXT("{target}"), Context.Target);
	return bFilled && !OutText.Contains(TEXT("{"));
}

bool FBSChatLineLibrary::SaidLately(const FString& Text, double Now) const
{
	for (const FRecent& Entry : Recent)
	{
		if (Now - Entry.Time <= RepeatSeconds && Entry.Text == Text)
		{
			return true;
		}
	}
	return false;
}

void FBSChatLineLibrary::Remember(const FString& Text, double Now)
{
	if (Recent.Num() >= FMath::Max(RecentWindow, 1))
	{
		Recent.RemoveAt(0, 1, EAllowShrinking::No);
	}
	FRecent Entry;
	Entry.Text = Text;
	Entry.Time = Now;
	Recent.Add(Entry);
}

bool FBSChatLineLibrary::Pick(FName Situation, const FBSLineContext& Context, FRandomStream& Random, FString& OutText, FBSChatLine* OutLine,
	bool bWantChannel, EBSChatChannel WantChannel, bool bMayRepeat)
{
	TArray<FPool*, TInlineAllocator<16>> Serving;
	for (FPool& Pool : Pools)
	{
		if (Pool.Lines.Num() > 0 && Serves(Pool, Situation))
		{
			Serving.Add(&Pool);
		}
	}
	if (Serving.Num() == 0)
	{
		return false;
	}

	FString RepeatText;
	const FBSChatLine* RepeatLine = nullptr;

	// The words of the speaker's own voice first, then the plain voice, then anyone's.
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		if ((Pass == 0 && Context.Voice.IsNone()) || (Pass == 1 && Context.Voice == VoicePlain))
		{
			continue;
		}
		TArray<FPool*, TInlineAllocator<16>> Decks;
		int32 Total = 0;
		for (FPool* Pool : Serving)
		{
			const bool bVoice = (Pass == 2) || Pool->Voice.IsNone() || Pool->Voice == (Pass == 0 ? Context.Voice : VoicePlain);
			if (bVoice)
			{
				Decks.Add(Pool);
				Total += Pool->Lines.Num();
			}
		}
		if (Total == 0)
		{
			continue;
		}

		const int32 Attempts = FMath::Min(Total * 2, 48);
		for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
		{
			// A deck by its share of the lines.
			int32 Roll = Random.RandRange(0, Total - 1);
			FPool* Pool = Decks[0];
			for (FPool* Candidate : Decks)
			{
				if (Roll < Candidate->Lines.Num())
				{
					Pool = Candidate;
					break;
				}
				Roll -= Candidate->Lines.Num();
			}
			if (Pool->Deck.Num() == 0)
			{
				for (int32 Index = 0; Index < Pool->Lines.Num(); ++Index)
				{
					Pool->Deck.Add(Index);
				}
				for (int32 Index = Pool->Deck.Num() - 1; Index > 0; --Index)
				{
					Pool->Deck.Swap(Index, Random.RandRange(0, Index));
				}
			}
			const FBSChatLine& Line = Pool->Lines[Pool->Deck.Pop(EAllowShrinking::No)];
			// The line is looked up whole, in the player's language, before its placeholders are filled.
			FString Template = FBSText::Tr(Line.Text);
			if (Line.bNameIsSelf)
			{
				Template.ReplaceInline(TEXT("{name}"), TEXT("{self}"));
			}
			FString Text;
			if (!Fits(Line, Context, bWantChannel, WantChannel) || !FillText(Template, Context, Text))
			{
				continue;
			}
			if (bMayRepeat)
			{
				OutText = Text;
				if (OutLine) { *OutLine = Line; }
				return true;
			}
			if (SaidLately(Text, Context.Now))
			{
				if (!RepeatLine)
				{
					RepeatLine = &Line;
					RepeatText = Text;
				}
				continue;
			}
			Remember(Text, Context.Now);
			OutText = Text;
			if (OutLine) { *OutLine = Line; }
			return true;
		}
	}

	if (RepeatLine)
	{
		// Every fitting line was said lately: the set is too small for this pace, and silence is better than an echo.
		++ForcedRepeats;
	}
	return false;
}

FBSChatConversation* FBSChatLineLibrary::PickConversation(EBSChatChannel Channel, double Now, FRandomStream& Random)
{
	// The one played longest ago among a few drawn at random, so the order is not always that of the file.
	FBSChatConversation* Best = nullptr;
	for (int32 Try = 0; Try < 6 && Conversations.Num() > 0; ++Try)
	{
		FBSChatConversation& Candidate = Conversations[Random.RandRange(0, Conversations.Num() - 1)];
		if (Candidate.Channel == Channel && (!Best || Candidate.LastUsed < Best->LastUsed))
		{
			Best = &Candidate;
		}
	}
	if (!Best)
	{
		for (FBSChatConversation& Candidate : Conversations)
		{
			if (Candidate.Channel == Channel && (!Best || Candidate.LastUsed < Best->LastUsed))
			{
				Best = &Candidate;
			}
		}
	}
	if (Best && Now - Best->LastUsed < RepeatSeconds * 2.f)
	{
		return nullptr;   // all of them were heard lately
	}
	return Best;
}

void FBSChatLineLibrary::DescribeToLog() const
{
	TMap<FName, int32> BySituation;
	TSet<FName> Voices;
	for (const FPool& Pool : Pools)
	{
		BySituation.FindOrAdd(Pool.Situation) += Pool.Lines.Num();
		if (!Pool.Voice.IsNone()) { Voices.Add(Pool.Voice); }
	}
	TArray<FName> Names;
	BySituation.GetKeys(Names);
	Names.Sort([](const FName& A, const FName& B) { return A.ToString() < B.ToString(); });
	FString Summary;
	for (const FName& Name : Names)
	{
		Summary += FString::Printf(TEXT("%s=%d "), *Name.ToString(), BySituation[Name]);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Chat lines: %d in %d situations and %d voices, %d conversations: %s"), NumLines(), Names.Num(), Voices.Num(), Conversations.Num(), *Summary);
}

/**
 * TEST DATA. A small set written by the AI players lane so the chat works before design/lines.json exists,
 * under the situations the design uses. The design file replaces all of it: these lines are only read when
 * that file is missing.
 */
void FBSChatLineLibrary::AddTestLines()
{
	auto Add = [this](const TCHAR* Situation, EBSChatChannel Channel, std::initializer_list<const TCHAR*> Texts)
	{
		for (const TCHAR* Text : Texts)
		{
			FBSChatLine Line;
			Line.Text = Text;
			Line.Channel = Channel;
			Line.bHasChannel = true;
			AddLine(FName(Situation), Line);
		}
	};

	Add(TEXT("lfg"), EBSChatChannel::Zone, {
		BSLOC("LFG the ruined watchtower, level {level} {class}"),
		BSLOC("LF2M for the watchtower, need a healer and one more"),
		BSLOC("Anyone for the wolves on the Riftway? Group quest"),
		BSLOC("LFM the Skysteps camp, have tank"),
		BSLOC("Need one more for the watchtower, leaving in two minutes"),
		BSLOC("Healer LFG, whisper me") });
	Add(TEXT("selling"), EBSChatChannel::Zone, {
		BSLOC("WTS wolf pelts, a full stack, cheap"),
		BSLOC("WTS copper ore x20, at the Dawnglade square"),
		BSLOC("Selling potions by the fountain"),
		BSLOC("WTS a spare sword, good for level 10") });
	Add(TEXT("buying"), EBSChatChannel::Zone, {
		BSLOC("WTB linen, paying well"),
		BSLOC("WTB a bag, any size") });
	Add(TEXT("guild_recruit"), EBSChatChannel::Zone, {
		BSLOC("<{guild}> is recruiting, all levels welcome"),
		BSLOC("New here? <{guild}> helps with quests. Whisper me"),
		BSLOC("<{guild}> is looking for more, we ride to Highcrown tonight") });
	Add(TEXT("arriving"), EBSChatChannel::Zone, {
		BSLOC("hi all"),
		BSLOC("evening Dawnglade"),
		BSLOC("back again") });
	Add(TEXT("leaving"), EBSChatChannel::Say, {
		BSLOC("gtg, bye all"),
		BSLOC("Good night."),
		BSLOC("brb") });
	Add(TEXT("square_idle"), EBSChatChannel::Say, {
		BSLOC("Where is the stable master?"),
		BSLOC("How long is the ride to Highcrown?"),
		BSLOC("That view from the watchtower pass though"),
		BSLOC("Just got my mount. Finally!"),
		BSLOC("Is it me or is the Riftway busy today") });
	Add(TEXT("nothing_in_particular"), EBSChatChannel::Say, {
		BSLOC("Bags full again."),
		BSLOC("I am out of arrows again."),
		BSLOC("One more level and I get the new skill."),
		BSLOC("Wait, I need to sell first."),
		BSLOC("Who has the map?"),
		BSLOC("hm") });
	Add(TEXT("greet_player"), EBSChatChannel::Say, {
		BSLOC("Hello, {player}."),
		BSLOC("Hey there."),
		BSLOC("Good to see you, {player}."),
		BSLOC("Well met."),
		BSLOC("Heading to Highcrown too?") });
	Add(TEXT("player_mount"), EBSChatChannel::Say, {
		BSLOC("Nice mount!"),
		BSLOC("Slow down!"),
		BSLOC("Somebody is in a hurry.") });
	Add(TEXT("dodge"), EBSChatChannel::Say, {
		BSLOC("Watch it!"),
		BSLOC("Mind the road!") });
	Add(TEXT("guild_chat"), EBSChatChannel::Guild, {
		BSLOC("Evening all"),
		BSLOC("Anyone up for the watchtower later?"),
		BSLOC("Riding to Highcrown, who comes along?") });
	Add(TEXT("party_start"), EBSChatChannel::Party, {
		BSLOC("Welcome, {player}!"),
		BSLOC("Ready when you are."),
		BSLOC("Where to?") });
	Add(TEXT("invite_player"), EBSChatChannel::Whisper, {
		BSLOC("Hey, we need one more for the watchtower. Want to join?"),
		BSLOC("Want to group up? We are going up the Riftway.") });
	Add(TEXT("guild_invite_player"), EBSChatChannel::Whisper, {
		BSLOC("{player}, would you like to join <{guild}>?") });
	Add(TEXT("whisper_misc"), EBSChatChannel::Whisper, {
		BSLOC("sorry, wrong whisper") });
	Add(TEXT("login"), EBSChatChannel::System, { BSLOC("{self} has come online.") });
	Add(TEXT("logout"), EBSChatChannel::System, { BSLOC("{self} has gone offline.") });
	Add(TEXT("emote_wave"), EBSChatChannel::Emote, { BSLOC("{self} waves at you.") });
	Add(TEXT("emote_bow"), EBSChatChannel::Emote, { BSLOC("{self} bows to you.") });
	Add(TEXT("emote_salute"), EBSChatChannel::Emote, { BSLOC("{self} salutes you.") });
	Add(TEXT("emote_cheer"), EBSChatChannel::Emote, { BSLOC("{self} cheers at you.") });
	Add(TEXT("emote_laugh_other"), EBSChatChannel::Emote, { BSLOC("{self} laughs.") });
	Add(TEXT("emote_dance_other"), EBSChatChannel::Emote, { BSLOC("{self} dances.") });
}
