// What a hero carries, in his record on a realm server (online, piece W, 13 Dec 2026): his level and experience, his
// health, the skills he was taught, his silver, his bag and what waits for room in it, what he wears, the waits of his
// skills and of his things, and how he arranged his action bar. The section is "combat", as in the single-player save, and
// the bag's fields are the same (UBSInventoryComponent::WriteSave). What only a realm needs stands beside them: the level
// (single player keeps it with the hero himself), the waits (he could leave and come back to be rid of them) and the bar
// (single player's own section "actionbar").
//
// Whole or not at all: the frame writes every section of one moment in one step, after the tick's rules are done with him.
// So a purchase is in the record with its silver and its goods, or not yet with either (the test: realm_carry_test.py).

#include "BSItemSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSInventoryComponent.h"
#include "BSNetBagComponent.h"
#include "BSNetHeroSection.h"
#include "BSNetRealm.h"
#include "BSPlayerState.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameFramework/Character.h"

// (Named after the file: game/AGENTS.md, gotcha 233.)
namespace BSItemRealmLocal
{
	/** No word of a bag is as long as this (the design's ids are under 60 letters): a longer one is damage, and the engine
	 *  ends the whole program for a name of a thousand. */
	constexpr int32 WordMost = 200;
	/** The most of one thing a row holds: the reader's own limit. */
	constexpr int32 CountMost = 100000;
	/** The longest wait worth keeping, in seconds (the design's are minutes). */
	constexpr int32 WaitMost = 24 * 3600;

	bool ReadWord(const TSharedPtr<FJsonValue>& Value, FString& Out)
	{
		if (!Value.IsValid() || Value->Type != EJson::String)
		{
			return false;
		}
		Out = Value->AsString();
		// ("None" is the engine's word for no name: a row that says it holds nothing.)
		const FString Bare = Out.TrimStartAndEnd();
		return !Bare.IsEmpty() && Out.Len() < WordMost && !Bare.Equals(TEXT("None"), ESearchCase::IgnoreCase);
	}

	/** A whole number from Least to Most, written as a number. */
	bool ReadWhole(const FJsonObject& In, const TCHAR* Field, double Least, double Most, int32& Out)
	{
		const TSharedPtr<FJsonValue> Value = In.TryGetField(Field);
		if (!Value.IsValid() || Value->Type != EJson::Number)
		{
			return false;
		}
		const double Number = Value->AsNumber();
		if (!FMath::IsFinite(Number) || Number < Least || Number > Most || Number != FMath::FloorToDouble(Number))
		{
			return false;
		}
		Out = static_cast<int32>(Number);
		return true;
	}

	const TArray<TSharedPtr<FJsonValue>>* ListOf(const FJsonObject& In, const TCHAR* Field)
	{
		const TSharedPtr<FJsonValue> Value = In.TryGetField(Field);
		return Value.IsValid() && Value->Type == EJson::Array ? &Value->AsArray() : nullptr;
	}

	const FJsonObject* ObjectOf(const TSharedPtr<FJsonValue>& Value)
	{
		return Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject().Get() : nullptr;
	}

	/**
	 * The bag's reader passes over a row it cannot read, as a save file's reader may. On a server a thing passed over would
	 * be gone for good with his next record: everything that is his must be there and say what it is. (A thing the design no
	 * longer has is no damage: the reader's own rules for an old save say what becomes of it.) What he can do without (his
	 * health, the waits, the bar) is not looked at here: it takes its start value, as the frame's rules say
	 * (BSNetHeroSection.h), and no player is kept out for it.
	 */
	bool IsWhole(const FJsonObject& In, FString& OutWhy)
	{
		int32 Number = 0;
		int32 BagSlots = 0;
		if (!ReadWhole(In, TEXT("level"), 1.0, MAX_int32, Number) || !ReadWhole(In, TEXT("xp"), 0.0, MAX_int32, Number) || !ReadWhole(In, TEXT("silver"), 0.0, MAX_int32, Number)
			|| !ReadWhole(In, TEXT("bag_slots"), 1.0, MAX_int32, BagSlots))
		{
			OutWhy = TEXT("his level, his experience, his silver or the size of his bag is no number he can have");
			return false;
		}
		FString Word;
		const TArray<TSharedPtr<FJsonValue>>* Learned = ListOf(In, TEXT("learned"));
		if (!Learned || Learned->ContainsByPredicate([&Word](const TSharedPtr<FJsonValue>& Each) { return !ReadWord(Each, Word); }))
		{
			OutWhy = TEXT("its 'learned' is no list of skills");
			return false;
		}
		TSet<int32> Taken;
		for (const TCHAR* Field : { TEXT("bag"), TEXT("waiting") })
		{
			const TArray<TSharedPtr<FJsonValue>>* Rows = ListOf(In, Field);
			if (!Rows)
			{
				OutWhy = FString::Printf(TEXT("no list '%s'"), Field);
				return false;
			}
			const bool bBag = FCString::Strcmp(Field, TEXT("bag")) == 0;
			for (int32 Index = 0; Index < Rows->Num(); ++Index)
			{
				const FJsonObject* Row = ObjectOf((*Rows)[Index]);
				int32 Slot = INDEX_NONE;
				bool bTwice = false;
				bool bGood = Row && ReadWord(Row->TryGetField(TEXT("item")), Word) && ReadWhole(*Row, TEXT("count"), 1.0, CountMost, Number);
				if (bGood && bBag)
				{
					bGood = ReadWhole(*Row, TEXT("slot"), 0.0, BagSlots - 1.0, Slot);
					Taken.Add(Slot, &bTwice);
				}
				if (!bGood || bTwice)
				{
					OutWhy = FString::Printf(TEXT("row %d of '%s' says no thing, how many and where"), Index + 1, Field);
					return false;
				}
			}
		}
		const FJsonObject* Worn = ObjectOf(In.TryGetField(TEXT("worn")));
		if (!Worn)
		{
			OutWhy = TEXT("nothing about what he wears");
			return false;
		}
		for (const auto& Piece : Worn->Values)
		{
			// (The reader asks for the places it knows: a piece under any other word would be passed over.)
			const FString Place(Piece.Key);
			bool bPlace = false;
			for (int32 Index = 1; Index < static_cast<int32>(EBSEquipSlot::Count); ++Index)
			{
				bPlace |= Place == UBSInventoryComponent::SlotWord(static_cast<EBSEquipSlot>(Index));
			}
			if (!bPlace || !ReadWord(Piece.Value, Word))
			{
				OutWhy = TEXT("a piece he wears is none, or is worn nowhere");
				return false;
			}
		}
		return true;
	}

	/** Waits by id, in whole seconds (so that a record is not another one for a twentieth of a second). */
	void WriteWaits(FJsonObject& Out, const TCHAR* Field, const TMap<FName, FVector2D>& Waits)
	{
		const TSharedRef<FJsonObject> Rows = MakeShared<FJsonObject>();
		TArray<FName> Ids;
		Waits.GetKeys(Ids);
		Ids.Sort(FNameLexicalLess());
		for (const FName& Id : Ids)
		{
			const FVector2D& Wait = Waits[Id];
			if (Wait.X > 0.0)
			{
				const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
				Row->SetNumberField(TEXT("left"), FMath::CeilToDouble(Wait.X));
				Row->SetNumberField(TEXT("whole"), FMath::CeilToDouble(FMath::Max(Wait.X, Wait.Y)));
				Rows->SetObjectField(Id.ToString(), Row);
			}
		}
		Out.SetObjectField(Field, Rows);
	}

	/** He can do without a wait: one that is none is passed over. A wait stands still while he is away. */
	TMap<FName, FVector2D> ReadWaits(const FJsonObject& In, const TCHAR* Field, TFunctionRef<bool(FName)> IsKnown)
	{
		TMap<FName, FVector2D> Waits;
		if (const FJsonObject* Rows = ObjectOf(In.TryGetField(Field)))
		{
			for (const auto& Each : Rows->Values)
			{
				const FString Word(Each.Key);
				const FJsonObject* Row = ObjectOf(Each.Value);
				int32 Left = 0;
				int32 Whole = 0;
				if (Row && !Word.IsEmpty() && Word.Len() < WordMost && ReadWhole(*Row, TEXT("left"), 1.0, WaitMost, Left) && ReadWhole(*Row, TEXT("whole"), 1.0, WaitMost, Whole)
					&& IsKnown(FName(*Word)))
				{
					Waits.Add(FName(*Word), FVector2D(FMath::Min(Left, Whole), Whole));
				}
			}
		}
		return Waits;
	}

	/** The waits as the log says them: "sk_stand_fast 26/30, it_minor_mending_draught 55/60". */
	FString DescribeWaits(const TMap<FName, FVector2D>& Skills, const TMap<FName, FVector2D>& Things)
	{
		TArray<FString> Words;
		for (const TMap<FName, FVector2D>* Waits : { &Skills, &Things })
		{
			for (const TPair<FName, FVector2D>& Each : *Waits)
			{
				Words.Add(FString::Printf(TEXT("%s %.0f/%.0f"), *Each.Key.ToString(), Each.Value.X, Each.Value.Y));
			}
		}
		return Words.IsEmpty() ? FString(TEXT("none")) : FString::Join(Words, TEXT(", "));
	}

	/** The bar's fields are single player's (FBSUIBarSaveSection). */
	TSharedRef<FJsonObject> WriteBar(const FBSNetBar& Bar)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetBoolField(TEXT("custom"), Bar.bCustom);
		if (Bar.bCustom)
		{
			TArray<TSharedPtr<FJsonValue>> Places;
			for (int32 Index = 0; Index < FBSNetBar::PlaceCount; ++Index)
			{
				const TSharedRef<FJsonObject> Place = MakeShared<FJsonObject>();
				if (!Bar.Held(Index).IsNone())
				{
					Place->SetStringField(Bar.IsItem(Index) ? TEXT("item") : TEXT("skill"), Bar.Held(Index).ToString());
				}
				Places.Add(MakeShared<FJsonValueObject>(Place));
			}
			Out->SetArrayField(TEXT("places"), Places);
		}
		return Out;
	}

	FBSNetBar ReadBar(const FJsonObject& In)
	{
		FBSNetBar Bar;
		const FJsonObject* Saved = ObjectOf(In.TryGetField(TEXT("bar")));
		const TArray<TSharedPtr<FJsonValue>>* Places = Saved ? ListOf(*Saved, TEXT("places")) : nullptr;
		bool bCustom = false;
		if (!Places || Places->IsEmpty() || !Saved->TryGetBoolField(TEXT("custom"), bCustom) || !bCustom
			|| Places->ContainsByPredicate([](const TSharedPtr<FJsonValue>& Each) { return !ObjectOf(Each); }))
		{
			return Bar;   // (none, or none that can be read: the design's layout. A place he left empty is an object with nothing in it.)
		}
		Bar.bCustom = true;
		for (int32 Index = 0; Index < FMath::Min(Places->Num(), FBSNetBar::PlaceCount); ++Index)
		{
			const FJsonObject* Place = ObjectOf((*Places)[Index]);
			FString Word;
			if (Place && ReadWord(Place->TryGetField(TEXT("item")), Word))
			{
				Bar.Put(Index, FName(*Word), true);
			}
			else if (Place && ReadWord(Place->TryGetField(TEXT("skill")), Word))
			{
				Bar.Put(Index, FName(*Word), false);
			}
		}
		return Bar;
	}
}

/** The section "combat" of a hero's record on a realm server: see the top of this file. */
class FBSItemHeroSection final : public IBSNetHeroSection
{
public:
	explicit FBSItemHeroSection(UBSItemSubsystem* InItems) : Items(InItems) {}

	virtual FName GetSectionName() const override { return TEXT("combat"); }
	virtual int32 GetSectionVersion() const override { return 1; }

	virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const override
	{
		// (His unit of the fight is made from the hero his record names, and his bag with it; both are asked for, so that
		// nothing is read into a unit of another class.)
		const FParts Parts(Hero);
		return Items.IsValid() && Parts.AreThere() && Parts.Part->HasBound() && Hero.State && Parts.Unit->GetClassId() == Hero.State->GetHero().ClassId;
	}

	virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const override
	{
		using namespace BSItemRealmLocal;
		const FParts Parts(Hero);
		// (A body that no record was read into, were he ever given another one in a visit, writes nothing over his record.)
		if (!Parts.AreThere() || !Parts.Part->IsRecordRead())
		{
			return false;
		}
		Out.SetNumberField(TEXT("level"), Parts.Unit->GetLevel());
		Parts.Bag->WriteSave(Out);
		WriteWaits(Out, TEXT("skill_waits"), Parts.Unit->ReadCooldowns());
		WriteWaits(Out, TEXT("item_waits"), Parts.Bag->ReadCooldowns());
		Out.SetObjectField(TEXT("bar"), WriteBar(Parts.Part->GetBar()));
		return true;
	}

	virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) override
	{
		using namespace BSItemRealmLocal;
		const FParts Parts(Hero);
		if (SavedVersion != GetSectionVersion() || !Parts.AreThere() || !Items.IsValid())
		{
			return false;
		}
		FString Why;
		if (!IsWhole(In, Why))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Items: the record of %s holds no bag that can be read (%s)"), *Parts.Unit->GetUnitName(), *Why);
			return false;
		}
		// His level first: what he was taught and his experience are held to it. (A design whose greatest level is lower now
		// holds him to that.) Then the bag, his skills and his health as a share, by single player's own reader.
		int32 Level = 1;
		ReadWhole(In, TEXT("level"), 1.0, MAX_int32, Level);
		Parts.Unit->SetLevel(Level, false);
		Parts.Bag->ReadSave(In);
		// (That reader holds a purse to 100,000,000. Nothing of his may be lost here: the purse itself holds more.)
		int32 Silver = 0;
		if (ReadWhole(In, TEXT("silver"), 0.0, MAX_int32, Silver) && Parts.Bag->GetMoney() < Silver)
		{
			Parts.Bag->AddMoney(Silver - Parts.Bag->GetMoney());
		}
		TArray<FBSSkillView> Skills;
		Parts.Unit->GetSkillViews(Skills);
		Parts.Unit->RestoreCooldowns(ReadWaits(In, TEXT("skill_waits"), [&Skills](FName Id) { return Skills.ContainsByPredicate([Id](const FBSSkillView& Each) { return Each.Spec.Id == Id; }); }));
		Parts.Bag->RestoreCooldowns(ReadWaits(In, TEXT("item_waits"), [](FName Id) { return !Id.IsNone(); }));
		Parts.Part->TakeRecord(ReadBar(In));
		UE_LOG(LogBrokenSky, Display, TEXT("Items: the bag of %s is read: level %d, %d experience, health %.3f, %d silver, %d of %d slots used, %d waiting for room; waits: %s"), *Parts.Unit->GetUnitName(),
			Parts.Unit->GetLevel(), Parts.Unit->GetExperience(), Parts.Unit->GetHealthShare(), Parts.Bag->GetMoney(),
			Parts.Bag->ReadSlots().FilterByPredicate([](const FBSBagSlot& Each) { return !Each.ItemId.IsNone(); }).Num(), Parts.Bag->GetSlotCount(), Parts.Bag->GetWaitingCount(),
			*DescribeWaits(Parts.Unit->ReadCooldowns(), Parts.Bag->ReadCooldowns()));
		return true;
	}

	virtual void StartHero(const FBSNetHeroRef& Hero) override
	{
		// A new hero: his class's weapon and the armour he chose are on him since his bag was made (HandleHeroSetup), and his
		// client could ask for nothing yet (UBSNetRealm::IsBeforeRecord). Whole and ready, with the design's bar.
		const FParts Parts(Hero);
		if (Parts.AreThere())
		{
			Parts.Unit->RestoreState(0, 1.f);
			Parts.Unit->RestoreCooldowns(TMap<FName, FVector2D>());
			Parts.Part->TakeRecord(FBSNetBar());
		}
	}

	virtual void WriteListed(const FBSNetHeroRef& Hero, int32& Level, FString& Place) const override
	{
		const FParts Parts(Hero);
		Level = Parts.Unit ? Parts.Unit->GetLevel() : Level;
	}

private:
	struct FParts
	{
		explicit FParts(const FBSNetHeroRef& Hero)
			: Unit(UBSCombatSubsystem::GetCombatOf(Hero.Body)), Bag(UBSItemSubsystem::GetInventoryOf(Hero.Body)), Part(UBSNetBagComponent::Of(Hero.Body)) {}
		UBSCombatComponent* Unit = nullptr;
		UBSInventoryComponent* Bag = nullptr;
		UBSNetBagComponent* Part = nullptr;
		bool AreThere() const { return Unit && Bag && Part; }
	};

	TWeakObjectPtr<UBSItemSubsystem> Items;
};

void UBSItemSubsystem::RegisterWithRealm()
{
	if (UBSNetRealm* Realm = UBSNetRealm::Get(this))
	{
		RealmPart = MakeShared<FBSItemHeroSection>(this);
		Realm->RegisterSection(this, RealmPart.Get(), 100);
	}
}
