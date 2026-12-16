// The quests' part of a hero's record on a realm server (online, piece R; lane light, 13 Dec 2026): his quest book, his
// boards' notices, his guild and its wait, and what his quests changed in the world (the things used for good, which his
// own client shows him). The fields are the single-player save's (UBSQuestSession::WriteSave), with the two that single
// player keeps elsewhere: the guild is the hero section's there, and the things picked up are back at once after a load.
//
// What a quest paid or handed over is in his bag and purse: another part of the same record, written in the same step.
// So a reward and the quest that gave it are both in the record, or neither: no reward comes twice.

#include "BSQuestSubsystem.h"
#include "Animation/AnimInstance.h"
#include "BSAIPlayerSubsystem.h"
#include "BSCombatComponent.h"
#include "BSHeroCharacter.h"
#include "BSInventoryComponent.h"
#include "BSNet.h"
#include "BSNetHeroSection.h"
#include "BSNetRealm.h"
#include "BSNetSeatComponent.h"
#include "BSQuestSettings.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** The fields of UBSQuestSession::WriteSave of this version (its own number): raised with it. */
	constexpr int32 BookVersion = 2;
	/** No word of a book is as long as this (the design's ids are under 60 letters): a longer one is damage, and the engine
	 *  ends the whole program for a name of a thousand. No number is above a billion either. */
	constexpr int32 WordMost = 200;
	constexpr double NumberMost = 1.e9;

	class FBSQuestHeroSection final : public IBSNetHeroSection
	{
	public:
		explicit FBSQuestHeroSection(UBSQuestSubsystem* InQuests) : Quests(InQuests) {}
		virtual FName GetSectionName() const override { return TEXT("quests"); }
		virtual int32 GetSectionVersion() const override { return 1; }   // (its book is BookVersion; the frame lets no newer one in)
		virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const override { return Quests.IsValid() && Quests->IsServedReady(Hero.Body); }
		virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const override { return Quests.IsValid() && Quests->WriteServed(Hero.Body, Out); }
		virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) override { return SavedVersion == GetSectionVersion() && Quests.IsValid() && Quests->ReadServed(Hero.Body, In); }
		virtual void StartHero(const FBSNetHeroRef& Hero) override
		{
			if (Quests.IsValid())
			{
				Quests->StartServed(Hero.Body);
			}
		}

	private:
		TWeakObjectPtr<UBSQuestSubsystem> Quests;
	};

	/** Every word and number of it is one the reader can take, however deep it lies. */
	bool HoldsOnlySaneValues(const FJsonObject& In, int32 Depth = 0);

	bool IsSane(const TSharedPtr<FJsonValue>& Value, int32 Depth)
	{
		if (!Value.IsValid() || Depth > 8)
		{
			return false;
		}
		switch (Value->Type)
		{
		case EJson::String:
		{
			// (The reader takes a number written as a word too, and a whole number from it.)
			const FString Word = Value->AsString();
			return Word.Len() < WordMost && (!Word.IsNumeric() || FMath::Abs(FCString::Atod(*Word)) <= NumberMost);
		}
		case EJson::Number: return FMath::IsFinite(Value->AsNumber()) && FMath::Abs(Value->AsNumber()) <= NumberMost;
		case EJson::Object: return Value->AsObject().IsValid() && HoldsOnlySaneValues(*Value->AsObject(), Depth);
		case EJson::Array:
			for (const TSharedPtr<FJsonValue>& Each : Value->AsArray())
			{
				if (!IsSane(Each, Depth + 1))
				{
					return false;
				}
			}
			return true;
		default: return true;
		}
	}

	bool HoldsOnlySaneValues(const FJsonObject& In, int32 Depth)
	{
		for (const auto& Each : In.Values)
		{
			if (FString(Each.Key).Len() >= WordMost || !IsSane(Each.Value, Depth + 1))
			{
				return false;
			}
		}
		return true;
	}

	/** A field that is there is of the kind the writer makes it, with everything in it. (One that is not there is from before
	 *  it was written: a guild_wait is only there while he waits.) */
	bool IsOfKind(const FJsonObject& In, const TCHAR* Field, EJson Kind, EJson Each = EJson::None)
	{
		const TSharedPtr<FJsonValue> Value = In.TryGetField(Field);
		if (!Value.IsValid())
		{
			return true;
		}
		if (Value->Type != Kind)
		{
			return false;
		}
		auto IsEach = [Each](const TSharedPtr<FJsonValue>& One) { return One.IsValid() && One->Type == Each; };
		if (Kind == EJson::Array)
		{
			for (const TSharedPtr<FJsonValue>& One : Value->AsArray())
			{
				if (!IsEach(One))
				{
					return false;
				}
			}
		}
		else if (Kind == EJson::Object)
		{
			for (const auto& One : Value->AsObject()->Values)
			{
				if (!IsEach(One.Value))
				{
					return false;
				}
			}
		}
		return true;
	}

	/** The session's reader passes over a row it cannot read, as a save file's reader may. On a server a quest left out could
	 *  be done, and paid, again, and so could a thing used for good or a sum marked as paid: every row must say which quest it
	 *  is and how it stands, each quest once, and every other field is what the writer makes it. */
	bool IsWholeBook(const FJsonObject& In, FString& OutWhy)
	{
		if (!HoldsOnlySaneValues(In))
		{
			OutWhy = TEXT("a word or a number in it is none a book has");
			return false;
		}
		struct FKind { const TCHAR* Field; EJson Kind; EJson Each = EJson::None; };
		static const FKind Kinds[] = {
			{ TEXT("order"), EJson::Array, EJson::String }, { TEXT("titles"), EJson::Array, EJson::String }, { TEXT("unlocks"), EJson::Array, EJson::String },
			{ TEXT("used"), EJson::Array, EJson::String }, { TEXT("used_by"), EJson::Object, EJson::String }, { TEXT("tallies"), EJson::Object, EJson::Number },
			{ TEXT("boards"), EJson::Array, EJson::Object }, { TEXT("mount"), EJson::String }, { TEXT("guild"), EJson::String },
			{ TEXT("guild_wait"), EJson::Number }, { TEXT("gone"), EJson::Object, EJson::Number } };
		for (const FKind& Each : Kinds)
		{
			if (!IsOfKind(In, Each.Field, Each.Kind, Each.Each))
			{
				OutWhy = FString::Printf(TEXT("its '%s' is none a book has"), Each.Field);
				return false;
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!In.TryGetArrayField(TEXT("quests"), Rows) || !Rows)
		{
			OutWhy = TEXT("no list of quests");
			return false;
		}
		TSet<FString> Seen;
		for (const TSharedPtr<FJsonValue>& Value : *Rows)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			FString Id;
			FString State;
			if (!Value.IsValid() || !Value->TryGetObject(Row) || !Row || !Row->IsValid() || !(*Row)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty()
				|| !(*Row)->TryGetStringField(TEXT("state"), State) || (State != TEXT("active") && State != TEXT("ready") && State != TEXT("done")))
			{
				OutWhy = FString::Printf(TEXT("row %d says no quest and how it stands"), Seen.Num() + 1);
				return false;
			}
			bool bTwice = false;
			Seen.Add(Id.ToLower(), &bTwice);
			if (bTwice)
			{
				OutWhy = Id + TEXT(" is in it twice");
				return false;
			}
		}
		return true;
	}
}

void UBSQuestSubsystem::RegisterWithRealm()
{
	if (UBSNetRealm* Realm = UBSNetRealm::Get(this))
	{
		RealmPart = MakeShared<FBSQuestHeroSection>(this);
		Realm->RegisterSection(this, RealmPart.Get(), 300);
	}
}

bool UBSQuestSubsystem::IsServedReady(const AActor* Hero) const
{
	// (His book is made by the hero's own part on the server, the tick his unit and his bag are there: ServeHero.)
	const UBSQuestServed* Each = FindServed(Hero);
	return Each && Each->Book && Each->Unit.IsValid() && Each->Bag.IsValid() && EnsureData();
}

bool UBSQuestSubsystem::WriteServed(const AActor* Hero, FJsonObject& Out) const
{
	const UBSQuestServed* Each = FindServed(Hero);
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	if (!Each || !Each->Book || !Body)
	{
		return false;
	}
	Each->Book->WriteSave(Out);
	Out.SetStringField(TEXT("guild"), Body->GetIdentity().Guild);
	// (Whole seconds, so that a hero who does nothing is not written again for a clock that runs. A wait stands still while
	// he is away.)
	const double Wait = Each->Kinds.GuildRejoinAt - Now;
	if (Wait > 0.0)
	{
		Out.SetNumberField(TEXT("guild_wait"), FMath::CeilToDouble(Wait));
	}
	const TSharedRef<FJsonObject> Gone = MakeShared<FJsonObject>();
	for (const TPair<FName, double>& Thing : Each->GoneUntil)
	{
		if (Thing.Value > Now)
		{
			Gone->SetNumberField(Thing.Key.ToString(), FMath::CeilToDouble(Thing.Value - Now));
		}
	}
	Out.SetObjectField(TEXT("gone"), Gone);
	return true;
}

void UBSQuestSubsystem::EmptyServed(UBSQuestServed& For)
{
	DropLed(For, TEXT("his record is read"));
	CloseGlass(For);
	if (!For.Kinds.Seat.IsNone())
	{
		if (UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(For.Hero.Get()))
		{
			Seen->SetSeat(NAME_None, 0.f, false);
		}
	}
	For.Kinds = FBSQuestKinds();   // (his client is told all of his own state again)
	For.GoneUntil.Reset();
	For.BoardQuests.Reset();
	For.bBoardsPinned = false;
	For.bBoardsNumbered = false;
	For.BoardsPinAgain = 0.0;
	For.Words.Reset();
	For.Book->Reset();
	For.bChanged = true;
}

bool UBSQuestSubsystem::ReadServed(AActor* Hero, const FJsonObject& In)
{
	UBSQuestServed* For = FindServed(Hero);
	IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	if (!For || !For->Book || !Body)
	{
		return false;
	}
	FString Why;
	if (!IsWholeBook(In, Why))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Quests: the record of %s holds no book that can be read (%s)"), *Body->GetIdentity().Name, *Why);
		return false;
	}
	// An open quest of a board is its notice's: without it nobody can say what was asked or what it pays (single player's
	// SyncBoards then drops the quest). Here that is damage too, and looked at before anything of his is put in its place.
	UBSQuestSession* Trial = NewObject<UBSQuestSession>(GetWorld()->GetGameInstance());
	Trial->ReadSave(In, BookVersion);
	for (const FBSBoardSpec& Board : Data.Boards)
	{
		const FBSBoardState* State = Trial->Boards.Find(Board.Id);
		for (int32 Place = 0; Place < Board.QuestIds.Num(); ++Place)
		{
			const FBSQuestProgress* Open = Trial->Progress.Find(Board.QuestIds[Place]);
			if (Open && Open->State != EBSQuestState::Done && !(State && State->Offers.IsValidIndex(Place) && State->Offers[Place].IsSet() && State->Offers[Place].bTaken))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("Quests: the record of %s holds no book that can be read (%s is open without its notice)"), *Body->GetIdentity().Name, *Board.QuestIds[Place].ToString());
				return false;
			}
		}
	}
	EmptyServed(*For);
	For->Book->ReadSave(In, BookVersion);

	// His guild, as the server set it when he signed (one of the ledger's own, or a name it takes from a founder); the wait
	// after he left one goes on where it stood.
	FString Guild;
	In.TryGetStringField(TEXT("guild"), Guild);
	const UBSAIPlayerSubsystem* Ledger = UBSAIPlayerSubsystem::Get(this);
	const bool bOfDesign = Ledger && Ledger->GetGuilds().ContainsByPredicate([&Guild](const FBSAIGuildSpec& Each) { return Each.Name == Guild; });
	Body->EditIdentity().Guild = bOfDesign || IsGuildName(Guild) ? Guild : FString();
	FBSNet::ShareIdentity(Cast<APawn>(Hero));
	double Number = 0.0;
	if (In.TryGetNumberField(TEXT("guild_wait"), Number) && FMath::IsFinite(Number) && Number > 0.0)
	{
		For->Kinds.GuildRejoinAt = Now + FMath::Min(Number, static_cast<double>(UBSQuestSettings::Get()->GuildRejoinSeconds));
	}
	const TSharedPtr<FJsonObject>* Gone = nullptr;
	if (In.TryGetObjectField(TEXT("gone"), Gone) && Gone && Gone->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Thing : (*Gone)->Values)
		{
			FString ObjectWord;
			FString PointWord;
			if (Thing.Value.IsValid() && Thing.Value->TryGetNumber(Number) && FMath::IsFinite(Number) && Number > 0.0
				&& FString(Thing.Key).Split(TEXT("#"), &ObjectWord, &PointWord, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && PointWord.IsNumeric() && Data.Objects.Contains(FName(*ObjectWord)))
			{
				For->GoneUntil.Add(FName(*Thing.Key), Now + FMath::Min(Number, RespawnSecondsOf(FName(*ObjectWord))));
			}
		}
	}

	// The boards first (a notice taken has its step again, a notice gets this server's number), then the book against the
	// design: as single player's AfterRestore, with nothing said.
	PinServedBoards(*For);
	{
		TGuardValue<UBSQuestServed*> Serving(Served, For);
		HoldToDesign(*For->Book);
	}
	For->Words.Reset();
	For->bChanged = true;
	// (From here on every step asks to be written; reading is none.)
	For->RecordSign = SignOfRecord(*For);
	For->bRecordLook = false;
	int32 Done = 0;
	for (const TPair<FName, FBSQuestProgress>& Each : For->Book->Progress)
	{
		Done += Each.Value.State == EBSQuestState::Done ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: the book of %s is read: %d quests known, %d in the log, %d done, %d things used for good, guild '%s', mount %s"), *Body->GetIdentity().Name,
		For->Book->Progress.Num(), For->Book->AcceptOrder.Num(), Done, For->Book->UsedPoints.Num(), *Body->GetIdentity().Guild, *For->Book->ChosenMount.ToString());
	return true;
}

void UBSQuestSubsystem::StartServed(AActor* Hero)
{
	UBSQuestServed* For = FindServed(Hero);
	if (For && For->Book)
	{
		EmptyServed(*For);
	}
	if (IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero); Body && !Body->GetIdentity().Guild.IsEmpty())
	{
		Body->EditIdentity().Guild.Reset();
		FBSNet::ShareIdentity(Cast<APawn>(Hero));
	}
	if (For && For->Book)
	{
		For->RecordSign = SignOfRecord(*For);
		For->bRecordLook = false;
	}
}

uint32 UBSQuestSubsystem::SignOfRecord(const UBSQuestServed& For) const
{
	uint32 Rows = 0;
	for (const TPair<FName, FBSQuestProgress>& Each : For.Book->Progress)
	{
		Rows += HashCombine(HashCombine(GetTypeHash(Each.Key), GetTypeHash(static_cast<uint8>(Each.Value.State))), GetTypeHash(Each.Value.Chosen));
	}
	for (const FName& Each : For.Book->UsedPoints)
	{
		Rows += GetTypeHash(Each);
	}
	for (const TPair<FName, FBSBoardState>& Each : For.Book->Boards)
	{
		Rows += HashCombine(HashCombine(GetTypeHash(Each.Key), GetTypeHash(Each.Value.HandedIn)), GetTypeHash(Each.Value.Made));
	}
	uint32 Sign = HashCombine(HashCombine(GetTypeHash(For.Book->ChosenMount), Rows), GetTypeHash(For.Book->Titles.Num() * 1009 + For.Book->Unlocks.Num()));
	if (const IBSHeroPawn* Body = Cast<IBSHeroPawn>(For.Hero.Get()))
	{
		Sign = HashCombine(Sign, GetTypeHash(Body->GetIdentity().Guild));
	}
	return Sign;
}

void UBSQuestSubsystem::WatchRecord(UBSQuestServed& For)
{
	// (The same tick the rules changed his book, after they are done with it: what a quest paid is in his bag by now.)
	if (!RealmPart.IsValid() || !For.bRecordLook || !For.Book)
	{
		return;
	}
	For.bRecordLook = false;
	const uint32 Sign = SignOfRecord(For);
	if (Sign == For.RecordSign)
	{
		return;
	}
	For.RecordSign = Sign;
	if (UBSNetRealm* Realm = UBSNetRealm::Get(this))
	{
		Realm->RequestSave(Cast<APlayerController>(For.Player.Get()), TEXT("a step of his quests"));
	}
}
