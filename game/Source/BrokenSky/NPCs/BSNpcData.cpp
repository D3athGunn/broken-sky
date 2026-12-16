#include "BSNpcData.h"
#include "BSNpcSettings.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using FNpcJson = TSharedPtr<FJsonObject>;

	FName NpcLowerName(const FString& Word)
	{
		return FName(*Word.TrimStartAndEnd().ToLower());
	}

	FString NpcText(const FNpcJson& Object, const TCHAR* Field)
	{
		FString Value;
		Object->TryGetStringField(Field, Value);
		return Value;
	}

	/** Three numbers of a field ([forward, right, up]); false: not there. */
	bool NpcReadVector(const FNpcJson& Object, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values) && Values->Num() >= 3)
		{
			Out = FVector((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber(), (*Values)[2]->AsNumber());
			return true;
		}
		return false;
	}

	/** A soft path as the data writes it ("/Game/Folder/Name"), with the object's name added when it is missing. */
	FSoftObjectPath NpcAssetPath(const FString& Written)
	{
		FString Path = Written.TrimStartAndEnd();
		if (!Path.IsEmpty() && !Path.Contains(TEXT(".")))
		{
			Path += TEXT(".") + FPaths::GetBaseFilename(Path);
		}
		return FSoftObjectPath(Path);
	}

	bool NpcReadPoint(const FNpcJson& Object, const TCHAR* Field, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values) && Values->Num() >= 2)
		{
			Out = FVector2D((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber());
			return true;
		}
		return false;
	}

	void NpcReadNames(const FNpcJson& Object, const TCHAR* Field, TArray<FName>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object->TryGetArrayField(Field, Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				FString Word;
				if (Value->TryGetString(Word) && !Word.IsEmpty())
				{
					Out.Add(NpcLowerName(Word));
				}
			}
		}
	}

	/** The words lines.json files a role's lines under, worked out from what the person does. */
	void NpcDeriveRoleWords(FBSNpcSpec& Spec)
	{
		const FString Role = Spec.Role.ToLower();
		if (!Spec.Teaches.IsNone())
		{
			Spec.RoleWords.Add(TEXT("class_trainer"));
		}
		if (Spec.Sells.Num() > 0)
		{
			Spec.RoleWords.Add(TEXT("vendor"));
		}
		if (Role.Contains(TEXT("guard")) || Role.Contains(TEXT("warden")))
		{
			Spec.RoleWords.Add(TEXT("guard"));
		}
		if (Spec.RoleWords.Num() == 0 || Role.Contains(TEXT("ambient")))
		{
			Spec.RoleWords.Add(TEXT("villager"));
		}
	}

	void NpcReadTalk(const FNpcJson& Object, FBSNpcTalk& Out)
	{
		Out.Id = NpcLowerName(NpcText(Object, TEXT("id")));
		Out.Place = NpcLowerName(NpcText(Object, TEXT("place")));
		const FString When = NpcText(Object, TEXT("when"));
		Out.When = When.IsEmpty() || When == TEXT("always") ? NAME_None : NpcLowerName(When);
		const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
		if (Object->TryGetArrayField(TEXT("lines"), Lines))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Lines)
			{
				const FNpcJson* Line = nullptr;
				if (Value->TryGetObject(Line))
				{
					FBSNpcTalkLine Turn;
					Turn.Speaker = NpcLowerName(NpcText(*Line, TEXT("speaker")));
					Turn.Text = NpcText(*Line, TEXT("text"));
					if (!Turn.Speaker.IsNone() && !Turn.Text.IsEmpty())
					{
						Out.Lines.Add(Turn);
					}
				}
			}
		}
	}
}

FString FBSNpcData::DataPath(const FString& File)
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), UBSNpcSettings::Get()->DataFolder, File));
}

TSharedPtr<FJsonObject> FBSNpcData::LoadJson(const FString& Path, FString& OutError)
{
	FString Raw;
	if (!FFileHelper::LoadFileToString(Raw, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return nullptr;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("%s is not JSON: %s"), *Path, *Reader->GetErrorMessage());
		return nullptr;
	}
	return Root;
}

bool FBSNpcData::ParseKind(const FString& Word, EBSNpcLineKind& OutKind)
{
	static const TPair<const TCHAR*, EBSNpcLineKind> Kinds[] = {
		{ TEXT("greeting"), EBSNpcLineKind::Greeting }, { TEXT("farewell"), EBSNpcLineKind::Farewell }, { TEXT("bark"), EBSNpcLineKind::Bark },
		{ TEXT("cry"), EBSNpcLineKind::Cry }, { TEXT("react"), EBSNpcLineKind::React }, { TEXT("trainer_teach"), EBSNpcLineKind::TrainerTeach },
		{ TEXT("trainer_nothing_new"), EBSNpcLineKind::TrainerNothingNew }, { TEXT("trainer_other_class"), EBSNpcLineKind::TrainerOtherClass },
	};
	for (const TPair<const TCHAR*, EBSNpcLineKind>& Kind : Kinds)
	{
		if (Word.Equals(Kind.Key, ESearchCase::IgnoreCase))
		{
			OutKind = Kind.Value;
			return true;
		}
	}
	return false;
}

const TCHAR* FBSNpcData::KindWord(EBSNpcLineKind Kind)
{
	switch (Kind)
	{
	case EBSNpcLineKind::Greeting: return TEXT("greeting");
	case EBSNpcLineKind::Farewell: return TEXT("farewell");
	case EBSNpcLineKind::Bark: return TEXT("bark");
	case EBSNpcLineKind::Cry: return TEXT("cry");
	case EBSNpcLineKind::React: return TEXT("react");
	case EBSNpcLineKind::TrainerTeach: return TEXT("trainer_teach");
	case EBSNpcLineKind::TrainerNothingNew: return TEXT("trainer_nothing_new");
	case EBSNpcLineKind::TrainerOtherClass: return TEXT("trainer_other_class");
	case EBSNpcLineKind::Talk: return TEXT("talk");
	case EBSNpcLineKind::Scene: return TEXT("scene");
	case EBSNpcLineKind::Quest: return TEXT("quest");
	default: return TEXT("?");
	}
}

const FBSNpcBody* FBSNpcData::FindBody(FName NpcId, bool bFemale, FName RaceId) const
{
	// The best row: of this people and sex, then of this sex (or any) for every people. A row of another people never fits.
	const TArray<FBSNpcBody>* Rows = Bodies.Find(NpcId);
	const FBSNpcBody* Best = nullptr;
	int32 BestScore = -1;
	if (Rows)
	{
		for (const FBSNpcBody& Row : *Rows)
		{
			if ((!Row.Race.IsNone() && Row.Race != RaceId) || (Row.Sex >= 0 && Row.Sex != (bFemale ? 1 : 0)))
			{
				continue;
			}
			const int32 Score = (Row.Race.IsNone() ? 0 : 2) + (Row.Sex >= 0 ? 1 : 0);
			if (Score > BestScore)
			{
				Best = &Row;
				BestScore = Score;
			}
		}
	}
	return Best;
}

const FBSNpcSpec* FBSNpcData::FindNpc(FName Id) const
{
	const int32* Index = NpcIndex.Find(Id);
	return Index ? &Npcs[*Index] : nullptr;
}

bool FBSNpcData::Load(FString& OutError)
{
	bLoaded = true;
	Npcs.Reset();
	NpcIndex.Reset();
	Spots.Reset();
	SpotsAlso.Reset();
	Places.Reset();
	Bodies.Reset();
	LinesByNpc.Reset();
	LinesByRace.Reset();
	LinesByRole.Reset();
	Talks.Reset();
	Scenes.Reset();

	const UBSNpcSettings* Settings = UBSNpcSettings::Get();

	// ---- the people
	const FNpcJson NpcRoot = LoadJson(DataPath(Settings->NpcsFile), OutError);
	if (!NpcRoot.IsValid())
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* NpcList = nullptr;
	if (NpcRoot->TryGetArrayField(TEXT("npcs"), NpcList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *NpcList)
		{
			const FNpcJson* Object = nullptr;
			if (!Value->TryGetObject(Object))
			{
				continue;
			}
			FBSNpcSpec Spec;
			Spec.Id = NpcLowerName(NpcText(*Object, TEXT("id")));
			Spec.Name = NpcText(*Object, TEXT("name"));
			if (Spec.Id.IsNone() || Spec.Name.IsEmpty())
			{
				continue;
			}
			Spec.Title = NpcText(*Object, TEXT("title"));
			Spec.RaceId = NpcLowerName(NpcText(*Object, TEXT("race")));
			Spec.Sex = NpcLowerName(NpcText(*Object, TEXT("sex")));
			Spec.Role = NpcText(*Object, TEXT("role"));
			Spec.PlaceId = NpcLowerName(NpcText(*Object, TEXT("place")));
			NpcReadPoint(*Object, TEXT("cm"), Spec.DesignPos);
			NpcReadNames(*Object, TEXT("sells"), Spec.Sells);
			const FString Teaches = NpcText(*Object, TEXT("teaches"));
			Spec.Teaches = Teaches.IsEmpty() ? NAME_None : NpcLowerName(Teaches);
			(*Object)->TryGetStringArrayField(TEXT("services"), Spec.Services);
			NpcReadNames(*Object, TEXT("service"), Spec.GameServices);
			NpcReadNames(*Object, TEXT("quests_given"), Spec.QuestsGiven);
			NpcReadNames(*Object, TEXT("quests_turned_in"), Spec.QuestsTurnedIn);
			(*Object)->TryGetBoolField(TEXT("generic"), Spec.bGeneric);
			double Count = 1.0;
			if ((*Object)->TryGetNumberField(TEXT("count"), Count))
			{
				Spec.Count = FMath::Clamp(FMath::RoundToInt32(Count), 1, 16);
			}
			const TArray<TSharedPtr<FJsonValue>>* AlsoAt = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("also_at"), AlsoAt))
			{
				for (const TSharedPtr<FJsonValue>& Other : *AlsoAt)
				{
					const FNpcJson* Where = nullptr;
					FVector2D Point;
					if (Other->TryGetObject(Where) && NpcReadPoint(*Where, TEXT("cm"), Point))
					{
						Spec.AlsoAt.Add(Point);
					}
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Between = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("patrol_between"), Between))
			{
				for (const TSharedPtr<FJsonValue>& Other : *Between)
				{
					const FNpcJson* Where = nullptr;
					FVector2D Point;
					if (Other->TryGetObject(Where) && NpcReadPoint(*Where, TEXT("cm"), Point))
					{
						Spec.PatrolBetween.Add(Point);
					}
				}
				double From = 0.0;
				if ((*Object)->TryGetNumberField(TEXT("patrol_from_copy"), From))
				{
					Spec.PatrolFromCopy = FMath::Clamp(FMath::RoundToInt32(From), 0, 16);
				}
				const FString Mount = NpcText(*Object, TEXT("patrol_mount"));
				Spec.PatrolMount = Mount.IsEmpty() ? NAME_None : FName(*Mount);
			}
			// "pose": how the person is found (stand, sit_seat, sit, lie: quests-002), or else a clip of the heroes' the
			// body holds for good (the dreamer's LieBack: dreamer-001). Then the things beside it and an effect over it.
			const FString Pose = NpcText(*Object, TEXT("pose"));
			if (Pose.Equals(TEXT("sit_seat"), ESearchCase::IgnoreCase) || Pose.Equals(TEXT("sit"), ESearchCase::IgnoreCase)
				|| Pose.Equals(TEXT("lie"), ESearchCase::IgnoreCase))
			{
				Spec.Pose = NpcLowerName(Pose);
			}
			else if (!Pose.IsEmpty() && !Pose.Equals(TEXT("stand"), ESearchCase::IgnoreCase))
			{
				Spec.PoseClip = FName(*Pose);
			}
			const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("props"), Props))
			{
				for (const TSharedPtr<FJsonValue>& Each : *Props)
				{
					const FNpcJson* Prop = nullptr;
					if (!Each->TryGetObject(Prop))
					{
						continue;
					}
					FBSNpcProp Thing;
					Thing.Mesh = NpcAssetPath(NpcText(*Prop, TEXT("mesh")));
					NpcReadVector(*Prop, TEXT("at"), Thing.At);
					FVector Turn = FVector::ZeroVector;
					if (NpcReadVector(*Prop, TEXT("turn"), Turn))
					{
						Thing.Turn = FRotator(Turn.X, Turn.Y, Turn.Z);
					}
					double Uniform = 0.0;
					if (!NpcReadVector(*Prop, TEXT("scale"), Thing.Scale) && (*Prop)->TryGetNumberField(TEXT("scale"), Uniform) && Uniform > 0.0)
					{
						Thing.Scale = FVector(Uniform);
					}
					if (Thing.Mesh.IsValid())
					{
						Spec.Props.Add(Thing);
					}
				}
			}
			const FNpcJson* Aura = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("aura"), Aura))
			{
				Spec.Aura = NpcAssetPath(NpcText(*Aura, TEXT("system")));
				NpcReadVector(*Aura, TEXT("at"), Spec.AuraAt);
			}
			Spec.Skin = NpcAssetPath(NpcText(*Object, TEXT("skin")));
			const FNpcJson* NowAndThen = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("now_and_then"), NowAndThen))
			{
				const FString Clip = NpcText(*NowAndThen, TEXT("clip"));
				Spec.NowAndThen = Clip.IsEmpty() ? NAME_None : FName(*Clip);
				const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
				if ((*NowAndThen)->TryGetArrayField(TEXT("seconds"), Range) && Range->Num() == 2)
				{
					const double From = FMath::Max((*Range)[0]->AsNumber(), 5.0);
					Spec.NowAndThenSeconds = FVector2D(From, FMath::Max((*Range)[1]->AsNumber(), From));
				}
				const FString Line = NpcText(*NowAndThen, TEXT("with_line"));
				Spec.NowAndThenLine = Line.IsEmpty() ? NAME_None : FName(*Line);
			}
			NpcDeriveRoleWords(Spec);
			NpcIndex.Add(Spec.Id, Npcs.Add(MoveTemp(Spec)));
		}
	}
	if (Npcs.Num() == 0)
	{
		OutError = FString::Printf(TEXT("%s has no people"), *DataPath(Settings->NpcsFile));
		return false;
	}

	// ---- where the level's layout stands them
	FString Ignored;
	const FString SpotsPath = DataPath(Settings->SpotsFile);
	if (const FNpcJson SpotRoot = FPaths::FileExists(SpotsPath) ? LoadJson(SpotsPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* SpotList = nullptr;
		if (SpotRoot->TryGetArrayField(TEXT("spots"), SpotList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *SpotList)
			{
				const FNpcJson* Object = nullptr;
				FBSNpcSpot Spot;
				if (!Value->TryGetObject(Object) || !NpcReadPoint(*Object, TEXT("cm"), Spot.Pos))
				{
					continue;
				}
				double Number = 0.0;
				if ((*Object)->TryGetNumberField(TEXT("yaw"), Number))
				{
					Spot.Yaw = static_cast<float>(Number);
					Spot.bHasYaw = true;
				}
				if ((*Object)->TryGetNumberField(TEXT("z"), Number))
				{
					Spot.Height = static_cast<float>(Number);
					Spot.bHasHeight = true;
				}
				bool bAlso = false;
				(*Object)->TryGetBoolField(TEXT("also"), bAlso);
				if (bAlso)
				{
					SpotsAlso.FindOrAdd(NpcLowerName(NpcText(*Object, TEXT("id")))).Add(Spot);
				}
				else
				{
					Spots.Add(NpcLowerName(NpcText(*Object, TEXT("id"))), Spot);
				}
			}
		}
	}

	// ---- bodies of their own (optional: the hero lane's townsfolk). Rows with "npc", "mesh" and "scale", in any list of the file.
	const FString BodiesPath = DataPath(Settings->BodiesFile);
	if (FPaths::FileExists(BodiesPath))
	{
		FString Raw;
		FFileHelper::LoadFileToString(Raw, *BodiesPath);
		if (Raw.TrimStart().StartsWith(TEXT("[")))
		{
			Raw = FString(TEXT("{\"bodies\":")) + Raw + TEXT("}");   // a bare list is as good as a named one
		}
		FNpcJson BodyRoot;
		const TSharedRef<TJsonReader<>> BodyReader = TJsonReaderFactory<>::Create(Raw);
		if (FJsonSerializer::Deserialize(BodyReader, BodyRoot) && BodyRoot.IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>> Field : BodyRoot->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
				if (!Field.Value.IsValid() || !Field.Value->TryGetArray(Rows))
				{
					continue;
				}
				for (const TSharedPtr<FJsonValue>& Value : *Rows)
				{
					const FNpcJson* Object = nullptr;
					if (!Value->TryGetObject(Object))
					{
						continue;
					}
					const FName Who = NpcLowerName(NpcText(*Object, TEXT("npc")));
					FString MeshPath = NpcText(*Object, TEXT("mesh")).TrimStartAndEnd();
					if (Who.IsNone() || MeshPath.IsEmpty())
					{
						continue;
					}
					// "/Game/Folder/SK_Name" names the asset as well as "/Game/Folder/SK_Name.SK_Name" does.
					if (!MeshPath.Contains(TEXT(".")))
					{
						MeshPath += FString(TEXT(".")) + FPaths::GetBaseFilename(MeshPath);
					}
					FBSNpcBody Body;
					Body.Mesh = FSoftObjectPath(MeshPath);
					double Scale = 1.0;
					if ((*Object)->TryGetNumberField(TEXT("scale"), Scale))
					{
						Body.Scale = FMath::Clamp(static_cast<float>(Scale), 0.5f, 2.f);
					}
					if (!NpcIndex.Contains(Who))
					{
						UE_LOG(LogBrokenSky, Warning, TEXT("People: %s gives a body to '%s', who is not in npcs.json"), *Settings->BodiesFile, *Who.ToString());
						continue;
					}
					bool bFemale = false;
					if ((*Object)->TryGetBoolField(TEXT("female"), bFemale))
					{
						Body.Sex = bFemale ? 1 : 0;
					}
					Body.Race = NpcLowerName(NpcText(*Object, TEXT("race")));
					Bodies.FindOrAdd(Who).Add(Body);
				}
			}
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("People: %s is not JSON (%s): everyone wears the body of their race and sex"), *BodiesPath, *BodyReader->GetErrorMessage());
		}
	}

	// ---- the places
	const FString PlacesPath = DataPath(Settings->PlacesFile);
	if (const FNpcJson PlaceRoot = FPaths::FileExists(PlacesPath) ? LoadJson(PlacesPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* PlaceList = nullptr;
		if (PlaceRoot->TryGetArrayField(TEXT("places"), PlaceList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *PlaceList)
			{
				const FNpcJson* Object = nullptr;
				if (!Value->TryGetObject(Object))
				{
					continue;
				}
				FBSNpcPlace Place;
				Place.Id = NpcLowerName(NpcText(*Object, TEXT("id")));
				Place.Name = NpcText(*Object, TEXT("name"));
				Place.Region = NpcLowerName(NpcText(*Object, TEXT("region")));
				NpcReadPoint(*Object, TEXT("cm"), Place.Pos);
				double Radius = 0.0;
				(*Object)->TryGetNumberField(TEXT("radius_cm"), Radius);
				Place.Radius = static_cast<float>(Radius);
				if (!Place.Id.IsNone())
				{
					Places.Add(Place.Id, Place);
				}
			}
		}
	}

	// ---- every word they say
	int32 LineCount = 0;
	int32 CreatureLines = 0;
	const FString LinesPath = DataPath(Settings->LinesFile);
	if (const FNpcJson LineRoot = FPaths::FileExists(LinesPath) ? LoadJson(LinesPath, Ignored) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* LineList = nullptr;
		if (LineRoot->TryGetArrayField(TEXT("npc"), LineList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *LineList)
			{
				const FNpcJson* Object = nullptr;
				if (!Value->TryGetObject(Object))
				{
					continue;
				}
				if ((*Object)->HasField(TEXT("creature")))
				{
					++CreatureLines;   // a creature's cry: combat's to speak
					continue;
				}
				FBSNpcLine Line;
				if (!ParseKind(NpcText(*Object, TEXT("kind")), Line.Kind))
				{
					continue;
				}
				Line.Id = NpcLowerName(NpcText(*Object, TEXT("id")));
				Line.Text = NpcText(*Object, TEXT("text"));
				const FString When = NpcText(*Object, TEXT("when"));
				Line.When = When.IsEmpty() || When == TEXT("always") ? NAME_None : NpcLowerName(When);
				const FString Trigger = NpcText(*Object, TEXT("trigger"));
				Line.Trigger = Trigger.IsEmpty() ? NAME_None : NpcLowerName(Trigger);
				if (Line.Text.IsEmpty())
				{
					continue;
				}
				FString Who;
				if ((*Object)->TryGetStringField(TEXT("npc"), Who)) { LinesByNpc.FindOrAdd(NpcLowerName(Who)).Add(Line); }
				else if ((*Object)->TryGetStringField(TEXT("race"), Who)) { LinesByRace.FindOrAdd(NpcLowerName(Who)).Add(Line); }
				else if ((*Object)->TryGetStringField(TEXT("role"), Who)) { LinesByRole.FindOrAdd(NpcLowerName(Who)).Add(Line); }
				else { continue; }
				++LineCount;
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* TalkList = nullptr;
		if (LineRoot->TryGetArrayField(TEXT("talks"), TalkList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *TalkList)
			{
				const FNpcJson* Object = nullptr;
				FBSNpcTalk Talk;
				if (Value->TryGetObject(Object))
				{
					NpcReadTalk(*Object, Talk);
					if (Talk.Lines.Num() > 0)
					{
						Talks.Add(MoveTemp(Talk));
					}
				}
			}
		}
		if (LineRoot->TryGetArrayField(TEXT("scenes"), TalkList))
		{
			for (const TSharedPtr<FJsonValue>& Value : *TalkList)
			{
				const FNpcJson* Object = nullptr;
				FBSNpcTalk Scene;
				if (Value->TryGetObject(Object))
				{
					NpcReadTalk(*Object, Scene);
					if (Scene.Lines.Num() > 0)
					{
						Scenes.Add(Scene.Id, MoveTemp(Scene));
					}
				}
			}
		}
	}

	int32 BodyCount = 0;
	for (const FBSNpcSpec& Spec : Npcs)
	{
		BodyCount += Spec.Count;
	}
	Summary = FString::Printf(TEXT("%d people (%d bodies), %d standing places from the level's layout, %d bodies of their own from %s, %d places, %d lines (%d of creatures left to combat), %d talks, %d scenes"),
		Npcs.Num(), BodyCount, Spots.Num(), Bodies.Num(), *Settings->BodiesFile, Places.Num(), LineCount, CreatureLines, Talks.Num(), Scenes.Num());
	return true;
}
