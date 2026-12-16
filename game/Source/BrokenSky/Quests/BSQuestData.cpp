#include "BSQuestData.h"
#include "BSNpcData.h"
#include "BSNpcSettings.h"
#include "BSQuestSettings.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/Paths.h"
#include "Algo/AnyOf.h"

namespace
{
	using FQuestJson = TSharedPtr<FJsonObject>;

	FName QuestName(const FString& Word)
	{
		const FString Trimmed = Word.TrimStartAndEnd().ToLower();
		return Trimmed.IsEmpty() ? NAME_None : FName(*Trimmed);
	}

	FString QuestText(const FQuestJson& Object, const TCHAR* Field)
	{
		FString Value;
		Object->TryGetStringField(Field, Value);
		return Value;
	}

	int32 QuestNumber(const FQuestJson& Object, const TCHAR* Field, int32 Default)
	{
		double Value = Default;
		return Object->TryGetNumberField(Field, Value) ? FMath::RoundToInt32(Value) : Default;
	}

	void QuestNames(const FQuestJson& Object, const TCHAR* Field, TArray<FName>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Word;
				if (Value->TryGetString(Word) && !Word.IsEmpty())
				{
					Out.Add(QuestName(Word));
				}
			}
		}
	}

	void QuestItems(const FQuestJson& Object, const TCHAR* Field, TArray<FBSQuestItemSpec>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				const FQuestJson* Row = nullptr;
				if (Value->TryGetObject(Row))
				{
					FBSQuestItemSpec Item;
					Item.Item = QuestName(QuestText(*Row, TEXT("item")));
					Item.Count = FMath::Max(QuestNumber(*Row, TEXT("count"), 1), 1);
					if (!Item.Item.IsNone())
					{
						Out.Add(Item);
					}
				}
			}
		}
	}
}

const FBSQuestSpec* FBSQuestData::Find(FName Id) const
{
	if (const int32* Index = QuestIndex.Find(Id))
	{
		return &Quests[*Index];
	}
	const int32* Board = BoardQuestIndex.Find(Id);
	if (!Board)
	{
		return nullptr;
	}
	// (Online: the served hero's own, filled from his notice; every other hero's place of the board is his own too.)
	const TArray<FBSQuestSpec>* Own = OwnBoardQuests ? OwnBoardQuests() : nullptr;
	return Own && Own->IsValidIndex(*Board) ? &(*Own)[*Board] : &BoardQuests[*Board];
}

const FBSBoardSpec* FBSQuestData::FindBoard(FName BoardId) const
{
	return Boards.FindByPredicate([BoardId](const FBSBoardSpec& Board) { return Board.Id == BoardId; });
}

const FBSBoardSpec* FBSQuestData::FindBoardOfQuest(FName QuestId) const
{
	return Boards.FindByPredicate([QuestId](const FBSBoardSpec& Board) { return Board.QuestIds.Contains(QuestId); });
}

const FBSBoardSpec* FBSQuestData::FindBoardOfObject(FName ObjectId) const
{
	return Boards.FindByPredicate([ObjectId](const FBSBoardSpec& Board) { return Board.Object == ObjectId; });
}

const FBSBoardTaskSpec* FBSQuestData::FindBoardTask(const FBSBoardSpec& Board, FName TaskId) const
{
	return Board.Tasks.FindByPredicate([TaskId](const FBSBoardTaskSpec& Task) { return Task.Id == TaskId; });
}

const FBSQuestObjectiveSpec* FBSQuestData::FindObjective(const FBSQuestSpec& Quest, FName ObjectiveId, int32* OutStep) const
{
	for (int32 Step = 0; Step < Quest.Steps.Num(); ++Step)
	{
		for (const FBSQuestObjectiveSpec& Objective : Quest.Steps[Step].Objectives)
		{
			if (Objective.Id == ObjectiveId)
			{
				if (OutStep)
				{
					*OutStep = Step;
				}
				return &Objective;
			}
		}
	}
	return nullptr;
}

FString FBSQuestData::ItemName(FName ItemId) const
{
	const FBSQuestItemInfo* Info = Items.Find(ItemId);
	return Info && !Info->Name.IsEmpty() ? Info->Name : ItemId.ToString();
}

FString FBSQuestData::ShownName(const FString& DataName, const FString& EnglishName)
{
	const FString Translated = FBSText::Tr(DataName);
	return DataName.IsEmpty() || Translated.Equals(DataName, ESearchCase::CaseSensitive) ? EnglishName : Translated;
}

bool FBSQuestData::IsBuilt(const FBSQuestObjectiveSpec& Objective) const
{
	// A glide is counted by the glide's own events (BSQuestGlide.cpp): a landing inside the objective's place, or near
	// its ring; the jump that begins one by the wing opening near its mark.
	static const FName Glide(TEXT("glide"));
	static const FName Land(TEXT("land"));
	static const FName ObjectKind(TEXT("object"));
	if (Objective.Type == Glide)
	{
		const FBSQuestObjectSpec* Object = Objective.TargetKind == ObjectKind ? Objects.Find(Objective.TargetId) : nullptr;
		return (Object && Object->Kind == Land && Object->Points.Num() > 0) || !Objective.Where.IsNone();
	}
	if (Objective.TargetKind == ObjectKind)
	{
		const FBSQuestObjectSpec* Object = Objects.Find(Objective.TargetId);
		return Object && Object->Points.Num() > 0;
	}
	if (Creatures.Contains(Objective.TargetId) && Objective.Type != FName(TEXT("kill")) && Objective.Type != FName(TEXT("collect")))
	{
		return true;   // a creature to find or to lead
	}
	static const FName Talk(TEXT("talk"));
	static const FName Deliver(TEXT("deliver"));
	static const FName Kill(TEXT("kill"));
	static const FName Collect(TEXT("collect"));
	static const FName Listen(TEXT("listen"));
	static const FName Creature(TEXT("creature"));
	static const FName Give(TEXT("give"));
	if (Objective.Type == Talk || Objective.Type == Deliver || Objective.Type == Kill || Objective.Type == Listen || Objective.Type == Give)
	{
		return true;
	}
	// Collecting from a creature comes through combat's loot. Picking a thing up from the ground needs objects in the world.
	return Objective.Type == Collect && Objective.TargetKind == Creature;
}

bool FBSQuestData::Load(FString& OutError)
{
	bLoaded = true;
	Quests.Reset();
	QuestIndex.Reset();
	Titles.Reset();
	Items.Reset();
	Objects.Reset();
	Creatures.Reset();
	Boards.Reset();
	BoardsGone.Reset();
	BoardThanks.Reset();
	BoardQuests.Reset();
	BoardQuestIndex.Reset();

	const UBSQuestSettings* Settings = UBSQuestSettings::Get();
	const FQuestJson Root = FBSNpcData::LoadJson(FBSNpcData::DataPath(Settings->QuestsFile), OutError);
	if (!Root.IsValid())
	{
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* QuestList = nullptr;
	if (Root->TryGetArrayField(TEXT("quests"), QuestList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *QuestList)
		{
			const FQuestJson* Object = nullptr;
			if (!Value->TryGetObject(Object))
			{
				continue;
			}
			FBSQuestSpec Quest;
			Quest.Id = QuestName(QuestText(*Object, TEXT("id")));
			Quest.Title = QuestText(*Object, TEXT("title"));
			if (Quest.Id.IsNone() || Quest.Title.IsEmpty())
			{
				continue;
			}
			Quest.Region = QuestName(QuestText(*Object, TEXT("region")));
			Quest.Order = QuestNumber(*Object, TEXT("order"), Quests.Num() + 1);
			Quest.Level = QuestNumber(*Object, TEXT("level"), 1);
			Quest.Giver = QuestName(QuestText(*Object, TEXT("giver")));
			Quest.TurnIn = QuestName(QuestText(*Object, TEXT("turn_in")));
			QuestNames(*Object, TEXT("leads_to"), Quest.LeadsTo);
			Quest.bOfferShowsFirstStep = QuestText(*Object, TEXT("offer_shows")) == TEXT("first_step");
			QuestNames(*Object, TEXT("lies_until_ready"), Quest.LiesUntilReady);
			QuestNames(*Object, TEXT("rests_once_taken"), Quest.RestsOnceTaken);

			const FQuestJson* Part = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("prerequisites"), Part))
			{
				QuestNames(*Part, TEXT("quests_done"), Quest.PrerequisiteQuests);
				Quest.MinLevel = QuestNumber(*Part, TEXT("min_level"), 0);
			}
			if ((*Object)->TryGetObjectField(TEXT("on_accept"), Part))
			{
				QuestItems(*Part, TEXT("give_items"), Quest.AcceptItems);
			}
			if ((*Object)->TryGetObjectField(TEXT("rewards"), Part))
			{
				Quest.Experience = QuestNumber(*Part, TEXT("xp"), 0);
				Quest.Silver = QuestNumber(*Part, TEXT("silver"), 0);
				QuestItems(*Part, TEXT("items"), Quest.RewardItems);
				QuestNames(*Part, TEXT("choose_one"), Quest.ChooseOne);
				(*Part)->TryGetStringArrayField(TEXT("unlock"), Quest.Unlocks);
				Quest.TitleId = QuestName(QuestText(*Part, TEXT("title")));
			}
			if ((*Object)->TryGetObjectField(TEXT("on_complete"), Part))
			{
				Quest.WorldChange = QuestName(QuestText(*Part, TEXT("world_change")));
			}
			if ((*Object)->TryGetObjectField(TEXT("text"), Part))
			{
				Quest.OfferText = QuestText(*Part, TEXT("offer"));
				Quest.ProgressText = QuestText(*Part, TEXT("progress"));
				Quest.NotYetText = QuestText(*Part, TEXT("not_yet"));
				Quest.CompletionText = QuestText(*Part, TEXT("completion"));
				Quest.LogText = QuestText(*Part, TEXT("log"));
			}
			// The endings by the answer of the quest's choice (quests-002, the swindler).
			if ((*Object)->TryGetObjectField(TEXT("endings"), Part))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Part)->Values)
				{
					const FQuestJson* EndingRow = nullptr;
					if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(EndingRow))
					{
						continue;
					}
					FBSQuestEndingSpec Ending;
					Ending.CompletionText = QuestText(*EndingRow, TEXT("completion"));
					const FQuestJson* Paid = nullptr;
					if ((*EndingRow)->TryGetObjectField(TEXT("rewards"), Paid))
					{
						Ending.bHasRewards = true;
						Ending.Experience = QuestNumber(*Paid, TEXT("xp"), Quest.Experience);
						Ending.Silver = QuestNumber(*Paid, TEXT("silver"), 0);
						QuestItems(*Paid, TEXT("items"), Ending.RewardItems);
						Ending.Refund = QuestName(QuestText(*Paid, TEXT("refund")));
					}
					Quest.Endings.Add(QuestName(Pair.Key), MoveTemp(Ending));
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* StepList = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("steps"), StepList))
			{
				for (const TSharedPtr<FJsonValue>& StepValue : *StepList)
				{
					const FQuestJson* StepObject = nullptr;
					if (!StepValue->TryGetObject(StepObject))
					{
						continue;
					}
					FBSQuestStepSpec Step;
					Step.Id = QuestName(QuestText(*StepObject, TEXT("id")));
					(*StepObject)->TryGetBoolField(TEXT("any_order"), Step.bAnyOrder);
					(*StepObject)->TryGetBoolField(TEXT("shown_from_start"), Step.bShownEarly);
					Step.OnlyIf = QuestName(QuestText(*StepObject, TEXT("only_if")));
					const TArray<TSharedPtr<FJsonValue>>* ObjectiveList = nullptr;
					if ((*StepObject)->TryGetArrayField(TEXT("objectives"), ObjectiveList))
					{
						for (const TSharedPtr<FJsonValue>& ObjectiveValue : *ObjectiveList)
						{
							const FQuestJson* Row = nullptr;
							if (!ObjectiveValue->TryGetObject(Row))
							{
								continue;
							}
							FBSQuestObjectiveSpec Objective;
							Objective.Id = QuestName(QuestText(*Row, TEXT("id")));
							Objective.Type = QuestName(QuestText(*Row, TEXT("type")));
							const FQuestJson* Target = nullptr;
							if ((*Row)->TryGetObjectField(TEXT("target"), Target))
							{
								Objective.TargetKind = QuestName(QuestText(*Target, TEXT("kind")));
								Objective.TargetId = QuestName(QuestText(*Target, TEXT("id")));
							}
							Objective.Count = FMath::Max(QuestNumber(*Row, TEXT("count"), 1), 1);
							double DropChance = 0.0;
							Objective.Drop = (*Row)->TryGetNumberField(TEXT("drop"), DropChance) ? FMath::Clamp(static_cast<float>(DropChance), 0.f, 1.f) : 0.f;
							Objective.Tracker = QuestText(*Row, TEXT("tracker"));
							Objective.Where = QuestName(QuestText(*Row, TEXT("where")));
							Objective.Item = QuestName(QuestText(*Row, TEXT("item")));
							Objective.Gives = QuestName(QuestText(*Row, TEXT("gives")));
							(*Row)->TryGetBoolField(TEXT("item_each"), Objective.bItemEach);
							(*Row)->TryGetBoolField(TEXT("heals"), Objective.bHeals);
							(*Row)->TryGetBoolField(TEXT("area"), Objective.bArea);
							Objective.Say = QuestText(*Row, TEXT("say"));
							QuestNames(*Row, TEXT("also_counts"), Objective.AlsoCounts);
							QuestNames(*Row, TEXT("choices"), Objective.Choices);
							Objective.Ask = QuestText(*Row, TEXT("ask"));
							const TArray<TSharedPtr<FJsonValue>>* OptionList = nullptr;
							if ((*Row)->TryGetArrayField(TEXT("options"), OptionList))
							{
								for (const TSharedPtr<FJsonValue>& OptionValue : *OptionList)
								{
									const FQuestJson* OptionRow = nullptr;
									if (!OptionValue->TryGetObject(OptionRow))
									{
										continue;
									}
									FBSQuestOptionSpec Option;
									Option.Id = QuestName(QuestText(*OptionRow, TEXT("id")));
									Option.Label = QuestText(*OptionRow, TEXT("label"));
									Option.Say = QuestText(*OptionRow, TEXT("say"));
									Option.Silver = FMath::Max(QuestNumber(*OptionRow, TEXT("silver"), 0), 0);
									if (!Option.Id.IsNone() && !Option.Label.IsEmpty())
									{
										Objective.Options.Add(MoveTemp(Option));
									}
								}
							}
							const TArray<TSharedPtr<FJsonValue>>* AmbushList = nullptr;
							if ((*Row)->TryGetArrayField(TEXT("ambushes"), AmbushList))
							{
								for (const TSharedPtr<FJsonValue>& AmbushValue : *AmbushList)
								{
									const FQuestJson* AmbushRow = nullptr;
									const TArray<TSharedPtr<FJsonValue>>* Lair = nullptr;
									if (!AmbushValue->TryGetObject(AmbushRow) || !(*AmbushRow)->TryGetArrayField(TEXT("lair_cm"), Lair) || !Lair || Lair->Num() < 2)
									{
										continue;
									}
									FBSQuestAmbushSpec Ambush;
									Ambush.Id = QuestName(QuestText(*AmbushRow, TEXT("id")));
									Ambush.Creature = QuestName(QuestText(*AmbushRow, TEXT("creature")));
									Ambush.Count = FMath::Max(QuestNumber(*AmbushRow, TEXT("count"), 2), 1);
									Ambush.Level = FMath::Max(QuestNumber(*AmbushRow, TEXT("level"), 0), 0);
									Ambush.Lair = FVector2D((*Lair)[0]->AsNumber(), (*Lair)[1]->AsNumber());
									Ambush.LairRadius = static_cast<float>(FMath::Max(QuestNumber(*AmbushRow, TEXT("radius_cm"), 400), 100));
									Ambush.NearLair = static_cast<float>(FMath::Max(QuestNumber(*AmbushRow, TEXT("near_lair_cm"), 0), 0));
									Ambush.NearHome = static_cast<float>(FMath::Max(QuestNumber(*AmbushRow, TEXT("near_home_cm"), 0), 0));
									Ambush.Say = QuestText(*AmbushRow, TEXT("say"));
									if (!Ambush.Id.IsNone() && !Ambush.Creature.IsNone())
									{
										Objective.Ambushes.Add(MoveTemp(Ambush));
									}
								}
							}
							const TArray<TSharedPtr<FJsonValue>>* Sights = nullptr;
							if ((*Row)->TryGetArrayField(TEXT("sights"), Sights))
							{
								for (const TSharedPtr<FJsonValue>& Sight : *Sights)
								{
									const FQuestJson* SightRow = nullptr;
									if (Sight->TryGetObject(SightRow))
									{
										Objective.Sights.Add(QuestText(*SightRow, TEXT("text")));
										FBSQuestSight One;
										One.Id = QuestName(QuestText(*SightRow, TEXT("id")));
										if (One.Id.IsNone())
										{
											One.Id = FName(*FString::Printf(TEXT("sight_%d"), Objective.SightList.Num() + 1));
										}
										One.Place = QuestName(QuestText(*SightRow, TEXT("looks_at")));
										One.Text = Objective.Sights.Last();
										const TArray<TSharedPtr<FJsonValue>>* Aim = nullptr;
										if ((*SightRow)->TryGetArrayField(TEXT("aim"), Aim) && Aim && Aim->Num() == 3)
										{
											One.bHasAim = true;
											One.Aim = FVector((*Aim)[0]->AsNumber(), (*Aim)[1]->AsNumber(), (*Aim)[2]->AsNumber());
										}
										Objective.SightList.Add(MoveTemp(One));
									}
								}
							}
							if (!Objective.Id.IsNone() && !Objective.Type.IsNone())
							{
								Step.Objectives.Add(MoveTemp(Objective));
							}
						}
					}
					if (Step.Objectives.Num() > 0)
					{
						Quest.Steps.Add(MoveTemp(Step));
					}
				}
			}
			// One choice a quest: its progress keeps one answer (FBSQuestProgress::Chosen), so a second objective with
			// answers would share it, and a load's repair of one could undo the other (the judge's read of quests-002).
			bool bHasChoice = false;
			for (FBSQuestStepSpec& Step : Quest.Steps)
			{
				for (FBSQuestObjectiveSpec& Objective : Step.Objectives)
				{
					if (Objective.Options.Num() > 0 && bHasChoice)
					{
						UE_LOG(LogBrokenSky, Error, TEXT("Quests: %s %s is a second choice in one quest: its answers are dropped (one choice a quest)"),
							*Quest.Id.ToString(), *Objective.Id.ToString());
						Objective.Options.Reset();
					}
					bHasChoice |= Objective.Options.Num() > 0;
				}
			}
			Quests.Add(MoveTemp(Quest));
		}
	}
	if (Quests.Num() == 0)
	{
		OutError = FString::Printf(TEXT("%s has no quests"), *FBSNpcData::DataPath(Settings->QuestsFile));
		return false;
	}
	Quests.StableSort([](const FBSQuestSpec& A, const FBSQuestSpec& B) { return A.Order < B.Order; });
	for (int32 Index = 0; Index < Quests.Num(); ++Index)
	{
		QuestIndex.Add(Quests[Index].Id, Index);
	}

	const TArray<TSharedPtr<FJsonValue>>* TitleList = nullptr;
	if (Root->TryGetArrayField(TEXT("titles"), TitleList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *TitleList)
		{
			const FQuestJson* Row = nullptr;
			if (Value->TryGetObject(Row))
			{
				FBSQuestTitleSpec Title;
				Title.Name = QuestText(*Row, TEXT("name"));
				Title.ShownAs = QuestText(*Row, TEXT("shown_as"));
				Titles.Add(QuestName(QuestText(*Row, TEXT("id"))), Title);
			}
		}
	}

	// The items' names, kinds and classes, for the lines in the chat and the choice of a reward.
	FString Ignored;
	const FString ItemsPath = FBSNpcData::DataPath(Settings->ItemsFile);
	if (const FQuestJson ItemRoot = FPaths::FileExists(ItemsPath) ? FBSNpcData::LoadJson(ItemsPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* ItemList = nullptr;
		if (ItemRoot->TryGetArrayField(TEXT("items"), ItemList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *ItemList)
			{
				const FQuestJson* Row = nullptr;
				if (Value->TryGetObject(Row))
				{
					FBSQuestItemInfo Info;
					Info.Name = QuestText(*Row, TEXT("name"));
					Info.Kind = QuestName(QuestText(*Row, TEXT("kind")));
					Info.ForClass = QuestName(QuestText(*Row, TEXT("for_class")));
					Info.Level = QuestNumber(*Row, TEXT("level"), 0);
					Info.Tier = QuestNumber(*Row, TEXT("tier"), 0);
					Info.StartsQuest = QuestName(QuestText(*Row, TEXT("starts_quest")));
					Info.bHeals = QuestText(*Row, TEXT("restores")).Contains(TEXT("health"));
					Items.Add(QuestName(QuestText(*Row, TEXT("id"))), Info);
				}
			}
		}
	}

	// The things of the world the objectives name, and the creatures to find and lead.
	TSet<FName> WantedObjects;
	TSet<FName> WantedCreatures;
	for (const FBSQuestSpec& Quest : Quests)
	{
		for (const FBSQuestStepSpec& Step : Quest.Steps)
		{
			for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
			{
				if (Objective.TargetKind == FName(TEXT("object")))
				{
					WantedObjects.Add(Objective.TargetId);
				}
				else if (Objective.TargetKind == FName(TEXT("creature")) && (Objective.Type == FName(TEXT("interact")) || Objective.Type == FName(TEXT("escort"))))
				{
					WantedCreatures.Add(Objective.TargetId);
				}
			}
		}
	}
	// The villages' notice boards: their things (the board itself, what a notice has gathered) are wanted as a quest's.
	LoadBoards(WantedObjects);
	const FString PlacesPath = FBSNpcData::DataPath(UBSNpcSettings::Get()->PlacesFile);
	if (const FQuestJson PlaceRoot = FPaths::FileExists(PlacesPath) ? FBSNpcData::LoadJson(PlacesPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* ObjectList = nullptr;
		if (PlaceRoot->TryGetArrayField(TEXT("objects"), ObjectList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *ObjectList)
			{
				const FQuestJson* Row = nullptr;
				if (!Value->TryGetObject(Row))
				{
					continue;
				}
				FBSQuestObjectSpec Object;
				Object.Id = QuestName(QuestText(*Row, TEXT("id")));
				if (!WantedObjects.Contains(Object.Id))
				{
					continue;
				}
				// "sky shard" is shown as "Sky Shard"; a small word after the first stays small ("Mound of Fresh Earth").
				static const TCHAR* const Small[] = { TEXT("of"), TEXT("the"), TEXT("and"), TEXT("a"), TEXT("an"), TEXT("in"), TEXT("on"), TEXT("to"), TEXT("for") };
				TArray<FString> Words;
				QuestText(*Row, TEXT("name")).ParseIntoArray(Words, TEXT(" "));
				for (int32 Word = 0; Word < Words.Num(); ++Word)
				{
					const bool bSmall = Word > 0 && Algo::AnyOf(Small, [&Words, Word](const TCHAR* Each) { return Words[Word].Equals(Each, ESearchCase::CaseSensitive); });
					if (!bSmall && !Words[Word].IsEmpty())
					{
						Words[Word][0] = FChar::ToUpper(Words[Word][0]);
					}
				}
				Object.Name = FString::Join(Words, TEXT(" "));
				Object.DataName = QuestText(*Row, TEXT("name"));
				Object.Kind = QuestName(QuestText(*Row, TEXT("kind")));
				Object.Place = QuestName(QuestText(*Row, TEXT("place")));
				Object.Gives = QuestName(QuestText(*Row, TEXT("gives")));
				Object.WorldChange = QuestName(QuestText(*Row, TEXT("world_change")));
				Object.RespawnSeconds = static_cast<float>(QuestNumber(*Row, TEXT("respawn_s"), 0));
				(*Row)->TryGetBoolField(TEXT("ordered"), Object.bOrdered);
				(*Row)->TryGetBoolField(TEXT("quest_only"), Object.bQuestOnly);
				Object.ShownWithinCm = static_cast<float>(QuestNumber(*Row, TEXT("shown_within_cm"), 0));
				Object.bLoot = Object.Kind == TEXT("loot");
				const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
				if ((*Row)->TryGetArrayField(TEXT("points"), Points))
				{
					for (const TSharedPtr<FJsonValue>& Point : *Points)
					{
						const FQuestJson* PointRow = nullptr;
						const TArray<TSharedPtr<FJsonValue>>* Cm = nullptr;
						if (Point->TryGetObject(PointRow) && (*PointRow)->TryGetArrayField(TEXT("cm"), Cm) && Cm->Num() >= 2)
						{
							Object.Points.Add(FVector2D((*Cm)[0]->AsNumber(), (*Cm)[1]->AsNumber()));
							const TArray<TSharedPtr<FJsonValue>>* Pass = nullptr;
							const bool bPass = (*PointRow)->TryGetArrayField(TEXT("pass_cm"), Pass) && Pass->Num() >= 2;
							Object.Passes.Add(bPass ? TOptional<FVector2D>(FVector2D((*Pass)[0]->AsNumber(), (*Pass)[1]->AsNumber())) : TOptional<FVector2D>());
						}
					}
				}
				Objects.Add(Object.Id, MoveTemp(Object));
			}
		}
	}
	const FString CreaturesPath = FBSNpcData::DataPath(Settings->CreaturesFile);
	if (const FQuestJson CreatureRoot = WantedCreatures.Num() > 0 && FPaths::FileExists(CreaturesPath) ? FBSNpcData::LoadJson(CreaturesPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* CreatureList = nullptr;
		if (CreatureRoot->TryGetArrayField(TEXT("creatures"), CreatureList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *CreatureList)
			{
				const FQuestJson* Row = nullptr;
				if (!Value->TryGetObject(Row))
				{
					continue;
				}
				FBSQuestCreatureSpec Creature;
				Creature.Id = QuestName(QuestText(*Row, TEXT("id")));
				if (!WantedCreatures.Contains(Creature.Id))
				{
					continue;
				}
				Creature.Name = QuestText(*Row, TEXT("name"));
				const FQuestJson* Part = nullptr;
				if ((*Row)->TryGetObjectField(TEXT("speeds"), Part))
				{
					Creature.WalkSpeed = static_cast<float>(QuestNumber(*Part, TEXT("walk_cm_s"), 220));
					Creature.RunSpeed = static_cast<float>(QuestNumber(*Part, TEXT("run_cm_s"), 520));
				}
				if ((*Row)->TryGetObjectField(TEXT("body"), Part))
				{
					double Scale = 1.0;
					if ((*Part)->TryGetNumberField(TEXT("scale"), Scale))
					{
						Creature.Scale = static_cast<float>(Scale);
					}
				}
				const TArray<TSharedPtr<FJsonValue>>* Spawns = nullptr;
				if ((*Row)->TryGetArrayField(TEXT("spawns"), Spawns) && Spawns->Num() > 0)
				{
					const FQuestJson* Spawn = nullptr;
					const TArray<TSharedPtr<FJsonValue>>* Cm = nullptr;
					if ((*Spawns)[0]->TryGetObject(Spawn) && (*Spawn)->TryGetArrayField(TEXT("cm"), Cm) && Cm->Num() >= 2)
					{
						Creature.Spawn = FVector2D((*Cm)[0]->AsNumber(), (*Cm)[1]->AsNumber());
					}
				}
				Creatures.Add(Creature.Id, MoveTemp(Creature));
			}
		}
	}

	int32 Objectives = 0;
	int32 NotBuilt = 0;
	for (const FBSQuestSpec& Quest : Quests)
	{
		for (const FBSQuestStepSpec& Step : Quest.Steps)
		{
			for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
			{
				++Objectives;
				NotBuilt += IsBuilt(Objective) ? 0 : 1;
			}
		}
	}
	Summary = FString::Printf(TEXT("%d quests with %d objectives (%d that cannot be counted by play: their object or place is not in the data), %d titles, %d items' names, %d kinds of thing to use, %d creatures to find and lead"),
		Quests.Num(), Objectives, NotBuilt, Titles.Num(), Items.Num(), Objects.Num(), Creatures.Num());
	return true;
}

void FBSQuestData::LoadBoards(TSet<FName>& WantedObjects)
{
	FString Ignored;
	const FString BoardPath = FBSNpcData::DataPath(TEXT("board.json"));
	const FQuestJson Root = FPaths::FileExists(BoardPath) ? FBSNpcData::LoadJson(BoardPath, Ignored) : nullptr;
	if (!Root.IsValid())
	{
		return;
	}
	// The creatures' levels, to choose a hunt by the hero's.
	TMap<FName, int32> CreatureLevels;
	const FString CreaturesPath = FBSNpcData::DataPath(UBSQuestSettings::Get()->CreaturesFile);
	if (const FQuestJson CreatureRoot = FPaths::FileExists(CreaturesPath) ? FBSNpcData::LoadJson(CreaturesPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* CreatureList = nullptr;
		if (CreatureRoot->TryGetArrayField(TEXT("creatures"), CreatureList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *CreatureList)
			{
				const FQuestJson* Row = nullptr;
				if (Value->TryGetObject(Row))
				{
					CreatureLevels.Add(QuestName(QuestText(*Row, TEXT("id"))), QuestNumber(*Row, TEXT("level"), 1));
				}
			}
		}
	}
	const FQuestJson* Reward = nullptr;
	if (Root->TryGetObjectField(TEXT("reward"), Reward))
	{
		double Number = 0.0;
		if ((*Reward)->TryGetNumberField(TEXT("experience_share"), Number)) { BoardReward.ExperienceShare = static_cast<float>(Number); }
		BoardReward.ExperienceRound = FMath::Max(QuestNumber(*Reward, TEXT("experience_round"), BoardReward.ExperienceRound), 1);
		if ((*Reward)->TryGetNumberField(TEXT("silver_base"), Number)) { BoardReward.SilverBase = static_cast<float>(Number); }
		if ((*Reward)->TryGetNumberField(TEXT("silver_per_level"), Number)) { BoardReward.SilverPerLevel = static_cast<float>(Number); }
		BoardReward.AccessoryEvery = FMath::Max(QuestNumber(*Reward, TEXT("accessory_every"), BoardReward.AccessoryEvery), 1);
		BoardReward.AccessoryLevelsBelow = FMath::Max(QuestNumber(*Reward, TEXT("accessory_levels_below"), BoardReward.AccessoryLevelsBelow), 0);
		BoardReward.AccessoryTopTier = FMath::Max(QuestNumber(*Reward, TEXT("accessory_top_tier"), BoardReward.AccessoryTopTier), 1);
		BoardReward.RareEvery = FMath::Max(QuestNumber(*Reward, TEXT("rare_every"), BoardReward.RareEvery), 1);
		const FQuestJson* Kinds = nullptr;
		if ((*Reward)->TryGetObjectField(TEXT("kind"), Kinds))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Kinds)->Values)
			{
				double Factor = 1.0;
				if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Factor))
				{
					BoardReward.KindFactor.Add(QuestName(Pair.Key), static_cast<float>(Factor));
				}
			}
		}
	}
	const FQuestJson* Thanks = nullptr;
	if (Root->TryGetObjectField(TEXT("thanks"), Thanks))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Thanks)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
			if (Pair.Value.IsValid() && Pair.Value->TryGetArray(Lines))
			{
				TArray<FString>& Said = BoardThanks.FindOrAdd(QuestName(Pair.Key));
				for (const TSharedPtr<FJsonValue>& Line : *Lines)
				{
					FString Words;
					if (Line->TryGetString(Words) && !Words.IsEmpty())
					{
						Said.Add(Words);
					}
				}
			}
		}
	}
	// Board models the level still has where the village has no board any more (task hud-001).
	const TArray<TSharedPtr<FJsonValue>>* GoneList = nullptr;
	if (Root->TryGetArrayField(TEXT("removed"), GoneList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *GoneList)
		{
			const FQuestJson* Row = nullptr;
			if (!Value->TryGetObject(Row))
			{
				continue;
			}
			FBSBoardGoneSpec Gone;
			Gone.Model = QuestName(QuestText(*Row, TEXT("model")));
			double X = 0.0, Y = 0.0, Reach = 0.0;
			if (Gone.Model.IsNone() || !(*Row)->TryGetNumberField(TEXT("x"), X) || !(*Row)->TryGetNumberField(TEXT("y"), Y))
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Quests: a removed board of board.json without its model, x or y"));
				continue;
			}
			Gone.At = FVector2D(X, Y);
			if ((*Row)->TryGetNumberField(TEXT("reach"), Reach) && Reach > 0.0)
			{
				Gone.Reach = static_cast<float>(Reach);
			}
			BoardsGone.Add(Gone);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* BoardList = nullptr;
	if (!Root->TryGetArrayField(TEXT("boards"), BoardList))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *BoardList)
	{
		const FQuestJson* Row = nullptr;
		if (!Value->TryGetObject(Row))
		{
			continue;
		}
		FBSBoardSpec Board;
		Board.Id = QuestName(QuestText(*Row, TEXT("id")));
		const FName QuestId = QuestName(QuestText(*Row, TEXT("quest")));
		if (!QuestId.IsNone())
		{
			// One quest a place (board-002): the first keeps board.json's id, so that an older save's notice taken stays in it.
			for (int32 Place = 0; Place < FBSBoardSpec::Places; ++Place)
			{
				Board.QuestIds.Add(Place == 0 ? QuestId : FName(*FString::Printf(TEXT("%s_%d"), *QuestId.ToString(), Place + 1)));
			}
		}
		Board.Object = QuestName(QuestText(*Row, TEXT("object")));
		Board.Model = QuestName(QuestText(*Row, TEXT("model")));
		Board.Name = QuestText(*Row, TEXT("name"));
		Board.Region = QuestName(QuestText(*Row, TEXT("region")));
		QuestNames(*Row, TEXT("reporters"), Board.Reporters);
		const bool bQuestTaken = Board.QuestIds.ContainsByPredicate([this](FName Id) { return QuestIndex.Contains(Id) || BoardQuestIndex.Contains(Id); });
		if (Board.Id.IsNone() || Board.QuestIds.Num() == 0 || Board.Object.IsNone() || Board.Reporters.Num() == 0 || bQuestTaken)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Quests: a board of board.json without its id, quest, thing or people (or one of its quests is a story quest's or another board's id): %s"), *Board.Id.ToString());
			continue;
		}
		static const TCHAR* Kinds[] = { TEXT("hunt"), TEXT("gather"), TEXT("deliver") };
		for (const TCHAR* Kind : Kinds)
		{
			const TArray<TSharedPtr<FJsonValue>>* TaskList = nullptr;
			if (!(*Row)->TryGetArrayField(FString(Kind) + TEXT("s"), TaskList))
			{
				continue;
			}
			for (const TSharedPtr<FJsonValue>& TaskValue : *TaskList)
			{
				const FQuestJson* TaskRow = nullptr;
				if (!TaskValue->TryGetObject(TaskRow))
				{
					continue;
				}
				FBSBoardTaskSpec Task;
				Task.Id = QuestName(QuestText(*TaskRow, TEXT("id")));
				Task.Kind = FName(Kind);
				Task.Target = QuestName(QuestText(*TaskRow, TEXT("target")));
				Task.Place = QuestName(QuestText(*TaskRow, TEXT("place")));
				const TArray<TSharedPtr<FJsonValue>>* Counts = nullptr;
				if ((*TaskRow)->TryGetArrayField(TEXT("count"), Counts) && Counts->Num() >= 2)
				{
					Task.MinCount = FMath::Max(FMath::RoundToInt32((*Counts)[0]->AsNumber()), 1);
					Task.MaxCount = FMath::Max(FMath::RoundToInt32((*Counts)[1]->AsNumber()), Task.MinCount);
				}
				else
				{
					Task.MinCount = Task.MaxCount = FMath::Max(QuestNumber(*TaskRow, TEXT("count"), 1), 1);
				}
				Task.Item = QuestName(QuestText(*TaskRow, TEXT("item")));
				// A hunt is of its creature's level; a thing to gather or carry of its ground's ("level", 1 when not given).
				Task.Level = Task.Kind == FName(TEXT("hunt")) ? CreatureLevels.FindRef(Task.Target) : QuestNumber(*TaskRow, TEXT("level"), 1);
				QuestNames(*TaskRow, TEXT("also_counts"), Task.AlsoCounts);
				Task.Title = QuestText(*TaskRow, TEXT("title"));
				Task.Line = QuestText(*TaskRow, TEXT("line"));
				Task.Notice = QuestText(*TaskRow, TEXT("notice"));
				Task.Progress = QuestText(*TaskRow, TEXT("progress"));
				Task.Say = QuestText(*TaskRow, TEXT("say"));
				if (Task.Id.IsNone() || Task.Target.IsNone() || Task.Line.IsEmpty() || Task.Title.IsEmpty())
				{
					continue;
				}
				if (Task.Kind == FName(TEXT("gather")))
				{
					WantedObjects.Add(Task.Target);
				}
				Board.Tasks.Add(MoveTemp(Task));
			}
		}
		WantedObjects.Add(Board.Object);
		// Its quests, one a place: empty until a notice is taken.
		for (int32 Place = 0; Place < Board.QuestIds.Num(); ++Place)
		{
			FBSQuestSpec Quest;
			Quest.Id = Board.QuestIds[Place];
			Quest.Title = Board.Name;
			Quest.Region = Board.Region;
			Quest.Order = 1000 + Boards.Num() * FBSBoardSpec::Places + Place;
			BoardQuestIndex.Add(Quest.Id, BoardQuests.Add(MoveTemp(Quest)));
		}
		Boards.Add(MoveTemp(Board));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: %d notice boards from board.json"), Boards.Num());
}
