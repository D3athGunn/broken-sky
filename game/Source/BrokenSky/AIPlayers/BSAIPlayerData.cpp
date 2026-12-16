#include "BSAIPlayerData.h"
#include "BSAIPlayerSettings.h"
#include "BSRouteGraph.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Algo/Reverse.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const FBSAIArchetype* FBSAIPlayerData::FindArchetype(FName Id) const
{
	return Archetypes.Find(Id);
}

namespace
{
	using FJsonPtr = TSharedPtr<FJsonObject>;
	using FJsonVal = TSharedPtr<FJsonValue>;

	bool GetStringAny(const FJsonPtr& Object, std::initializer_list<const TCHAR*> Keys, FString& Out)
	{
		for (const TCHAR* Key : Keys)
		{
			if (Object->TryGetStringField(Key, Out) && !Out.IsEmpty())
			{
				return true;
			}
		}
		return false;
	}

	bool GetNumberAny(const FJsonPtr& Object, std::initializer_list<const TCHAR*> Keys, double& Out)
	{
		for (const TCHAR* Key : Keys)
		{
			if (Object->TryGetNumberField(Key, Out))
			{
				return true;
			}
		}
		return false;
	}

	FJsonVal GetFieldAny(const FJsonPtr& Object, std::initializer_list<const TCHAR*> Keys)
	{
		for (const TCHAR* Key : Keys)
		{
			const FJsonVal Value = Object->TryGetField(Key);
			if (Value.IsValid() && Value->Type != EJson::Null)
			{
				return Value;
			}
		}
		return nullptr;
	}

	/** [x, y], [x, y, z], {x, y, z} or an object that holds one of those under cm, position, pos, centre. */
	bool ReadPoint(const FJsonVal& Value, FVector& Out, bool& bOutHasZ)
	{
		bOutHasZ = false;
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Array)
		{
			const TArray<FJsonVal>& List = Value->AsArray();
			if (List.Num() < 2 || List[0]->Type != EJson::Number)
			{
				return false;
			}
			Out.X = List[0]->AsNumber();
			Out.Y = List[1]->AsNumber();
			bOutHasZ = List.Num() >= 3;
			Out.Z = bOutHasZ ? List[2]->AsNumber() : 0.0;
			return true;
		}
		if (Value->Type == EJson::Object)
		{
			const FJsonPtr Object = Value->AsObject();
			double X = 0.0;
			double Y = 0.0;
			if (Object->TryGetNumberField(TEXT("x"), X) && Object->TryGetNumberField(TEXT("y"), Y))
			{
				double Z = 0.0;
				bOutHasZ = Object->TryGetNumberField(TEXT("z"), Z);
				Out = FVector(X, Y, Z);
				return true;
			}
			const FJsonVal Inner = GetFieldAny(Object, { TEXT("cm"), TEXT("position_cm"), TEXT("position"), TEXT("pos"), TEXT("centre"), TEXT("center"), TEXT("location") });
			return Inner.IsValid() && Inner->Type != EJson::Object ? ReadPoint(Inner, Out, bOutHasZ) : false;
		}
		return false;
	}

	/** Calls Each(id, object) for a list of objects (id from "id" or "name") or for a map of id to object. */
	template <typename FuncType>
	void ForEachEntry(const FJsonVal& Value, FuncType Each)
	{
		if (!Value.IsValid())
		{
			return;
		}
		if (Value->Type == EJson::Array)
		{
			for (const FJsonVal& Item : Value->AsArray())
			{
				if (Item.IsValid() && Item->Type == EJson::Object)
				{
					FString Id;
					GetStringAny(Item->AsObject(), { TEXT("id"), TEXT("name") }, Id);
					Each(Id, Item->AsObject());
				}
			}
		}
		else if (Value->Type == EJson::Object)
		{
			for (const auto& Pair : Value->AsObject()->Values)
			{
				if (Pair.Value.IsValid() && Pair.Value->Type == EJson::Object)
				{
					Each(FString(*Pair.Key), Pair.Value->AsObject());
				}
			}
		}
	}

	FName LowerName(const FString& Word)
	{
		return FName(*Word.TrimStartAndEnd().ToLower().Replace(TEXT(" "), TEXT("_")).Replace(TEXT("-"), TEXT("_")));
	}

	/** "low", "medium", "high" or a number, as a share 0 to 1. */
	bool ReadShare(const FJsonVal& Value, float& Out)
	{
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Number)
		{
			Out = static_cast<float>(Value->AsNumber());
			if (Out > 1.f) { Out = FMath::Clamp(Out / 100.f, 0.f, 1.f); }   // a percentage
			return true;
		}
		FString Word;
		if (Value->TryGetString(Word))
		{
			Word = Word.ToLower();
			if (Word == TEXT("none") || Word == TEXT("silent")) { Out = 0.f; return true; }
			if (Word == TEXT("low") || Word == TEXT("quiet") || Word == TEXT("rare")) { Out = 0.2f; return true; }
			if (Word == TEXT("medium") || Word == TEXT("normal") || Word == TEXT("some")) { Out = 0.5f; return true; }
			if (Word == TEXT("high") || Word == TEXT("chatty") || Word == TEXT("often")) { Out = 0.85f; return true; }
		}
		return false;
	}

	/** A number, [min, max] or {min, max}. */
	bool ReadRange(const FJsonVal& Value, float Scale, float& OutMin, float& OutMax)
	{
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Number)
		{
			OutMin = OutMax = static_cast<float>(Value->AsNumber()) * Scale;
			return true;
		}
		if (Value->Type == EJson::Array && Value->AsArray().Num() >= 2)
		{
			OutMin = static_cast<float>(Value->AsArray()[0]->AsNumber()) * Scale;
			OutMax = static_cast<float>(Value->AsArray()[1]->AsNumber()) * Scale;
			return true;
		}
		if (Value->Type == EJson::Object)
		{
			double Low = 0.0;
			double High = 0.0;
			if (Value->AsObject()->TryGetNumberField(TEXT("min"), Low) && Value->AsObject()->TryGetNumberField(TEXT("max"), High))
			{
				OutMin = static_cast<float>(Low) * Scale;
				OutMax = static_cast<float>(High) * Scale;
				return true;
			}
		}
		return false;
	}

	FBSAIRoutineStep MakeStep(EBSAIActivity Activity, const TCHAR* Place, float MinSeconds, float MaxSeconds, const TCHAR* SpotKind = nullptr)
	{
		FBSAIRoutineStep Step;
		Step.Activity = Activity;
		Step.Place = Place ? FName(Place) : NAME_None;
		Step.SpotKind = SpotKind ? FName(SpotKind) : NAME_None;
		Step.MinSeconds = MinSeconds;
		Step.MaxSeconds = MaxSeconds;
		return Step;
	}

	FBSAIRoutine MakeRoutine(const TCHAR* Id, float Weight, std::initializer_list<FBSAIRoutineStep> Steps)
	{
		FBSAIRoutine Routine;
		Routine.Id = FName(Id);
		Routine.Weight = Weight;
		Routine.Steps = Steps;
		return Routine;
	}

	bool ParseStep(const FJsonVal& Value, FBSAIRoutineStep& OutStep)
	{
		FString Word;
		if (Value->TryGetString(Word))
		{
			return BSAIPlayerDataIO::ParseActivity(Word, OutStep.Activity);
		}
		if (Value->Type != EJson::Object)
		{
			return false;
		}
		const FJsonPtr Object = Value->AsObject();
		if (!GetStringAny(Object, { TEXT("activity"), TEXT("action"), TEXT("do"), TEXT("type"), TEXT("kind"), TEXT("id") }, Word)
			|| !BSAIPlayerDataIO::ParseActivity(Word, OutStep.Activity))
		{
			return false;
		}
		if (GetStringAny(Object, { TEXT("place"), TEXT("at"), TEXT("where"), TEXT("to"), TEXT("target"), TEXT("destination") }, Word))
		{
			OutStep.Place = LowerName(Word);
		}
		if (GetStringAny(Object, { TEXT("spot"), TEXT("spot_kind"), TEXT("near") }, Word))
		{
			OutStep.SpotKind = LowerName(Word);
		}
		if (GetStringAny(Object, { TEXT("say"), TEXT("line"), TEXT("situation") }, Word))
		{
			OutStep.Situation = LowerName(Word);
		}
		// The design's own fields: its word for the activity, how the hero gets there, what it may say there.
		if (GetStringAny(Object, { TEXT("activity"), TEXT("action") }, Word))
		{
			OutStep.Word = LowerName(Word);
			OutStep.bStayMounted = OutStep.Word.ToString().Contains(TEXT("mounted"));
		}
		if (GetStringAny(Object, { TEXT("travel") }, Word))
		{
			OutStep.bMayRide = Word.Equals(TEXT("ride"), ESearchCase::IgnoreCase);
		}
		const TArray<FJsonVal>* Says = nullptr;
		if (Object->TryGetArrayField(TEXT("says"), Says))
		{
			for (const FJsonVal& Item : *Says)
			{
				if (Item.IsValid() && Item->TryGetString(Word) && !Word.IsEmpty())
				{
					OutStep.Says.Add(LowerName(Word));
				}
			}
		}
		if (!ReadRange(GetFieldAny(Object, { TEXT("seconds"), TEXT("duration_s"), TEXT("duration"), TEXT("for"), TEXT("time_s"), TEXT("stay_s"), TEXT("wait_s") }), 1.f, OutStep.MinSeconds, OutStep.MaxSeconds))
		{
			ReadRange(GetFieldAny(Object, { TEXT("minutes"), TEXT("duration_min") }), 60.f, OutStep.MinSeconds, OutStep.MaxSeconds);
		}
		OutStep.MaxSeconds = FMath::Max(OutStep.MaxSeconds, OutStep.MinSeconds);
		return true;
	}

	bool ParseRoutine(const FString& Id, const FJsonPtr& Object, FBSAIRoutine& OutRoutine)
	{
		OutRoutine.Id = LowerName(Id);
		double Weight = 1.0;
		if (GetNumberAny(Object, { TEXT("weight"), TEXT("chance"), TEXT("share") }, Weight))
		{
			OutRoutine.Weight = static_cast<float>(Weight);
		}
		const FJsonVal Steps = GetFieldAny(Object, { TEXT("steps"), TEXT("sequence"), TEXT("actions"), TEXT("activities") });
		if (Steps.IsValid() && Steps->Type == EJson::Array)
		{
			for (const FJsonVal& Item : Steps->AsArray())
			{
				FBSAIRoutineStep Step;
				if (Item.IsValid() && ParseStep(Item, Step))
				{
					OutRoutine.Steps.Add(Step);
				}
			}
		}
		else
		{
			// A routine that is one step by itself.
			FBSAIRoutineStep Step;
			if (ParseStep(MakeShared<FJsonValueObject>(Object), Step))
			{
				OutRoutine.Steps.Add(Step);
			}
		}
		return OutRoutine.Steps.Num() > 0;
	}

	// --------------------------------------------------------------------------------------- curves, as terrain_gen.py draws them

	float PolylineLength(const TArray<FVector2D>& Points)
	{
		float Total = 0.f;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Total += static_cast<float>(FVector2D::Distance(Points[Index - 1], Points[Index]));
		}
		return Total;
	}

	/** Points every Step centimetres along the line, first and last kept. */
	void Resample(const TArray<FVector2D>& In, float Step, TArray<FVector2D>& Out)
	{
		Out.Reset();
		if (In.Num() < 2)
		{
			Out = In;
			return;
		}
		const float Total = PolylineLength(In);
		const int32 Count = FMath::Max(2, FMath::RoundToInt32(Total / FMath::Max(Step, 1.f)) + 1);
		int32 Segment = 0;
		float SegmentStart = 0.f;
		float SegmentLength = static_cast<float>(FVector2D::Distance(In[0], In[1]));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const float Target = Total * Index / (Count - 1);
			while (Segment < In.Num() - 2 && Target > SegmentStart + SegmentLength)
			{
				SegmentStart += SegmentLength;
				++Segment;
				SegmentLength = static_cast<float>(FVector2D::Distance(In[Segment], In[Segment + 1]));
			}
			const float Share = SegmentLength > KINDA_SMALL_NUMBER ? FMath::Clamp((Target - SegmentStart) / SegmentLength, 0.f, 1.f) : 0.f;
			Out.Add(FMath::Lerp(In[Segment], In[Segment + 1], static_cast<double>(Share)));
		}
	}

	/** The same uniform Catmull-Rom curve terrain_gen.py lays the road on: 24 pieces a span, ends mirrored. */
	void CatmullRom(const TArray<FVector2D>& P, TArray<FVector2D>& Out)
	{
		Out.Reset();
		if (P.Num() < 3)
		{
			Out = P;
			return;
		}
		TArray<FVector2D> Ext;
		Ext.Add(2.0 * P[0] - P[1]);
		Ext.Append(P);
		Ext.Add(2.0 * P.Last() - P[P.Num() - 2]);
		for (int32 Span = 0; Span < P.Num() - 1; ++Span)
		{
			const FVector2D A = Ext[Span];
			const FVector2D B = Ext[Span + 1];
			const FVector2D C = Ext[Span + 2];
			const FVector2D D = Ext[Span + 3];
			for (int32 Piece = 0; Piece < 24; ++Piece)
			{
				const double T = Piece / 24.0;
				Out.Add(0.5 * ((2.0 * B) + (-A + C) * T + (2.0 * A - 5.0 * B + 4.0 * C - D) * T * T + (-A + 3.0 * B - 3.0 * C + D) * T * T * T));
			}
		}
		Out.Add(P.Last());
	}

	/** Straight legs with rounded corners, as terrain_gen.py's fillet. */
	void Fillet(const TArray<FVector2D>& P, float Radius, TArray<FVector2D>& Out)
	{
		Out.Reset();
		if (P.Num() < 3)
		{
			Out = P;
			return;
		}
		Out.Add(P[0]);
		for (int32 Index = 1; Index < P.Num() - 1; ++Index)
		{
			const FVector2D A = P[Index - 1];
			const FVector2D B = P[Index];
			const FVector2D C = P[Index + 1];
			const double LengthA = FVector2D::Distance(A, B);
			const double LengthC = FVector2D::Distance(C, B);
			if (LengthA < 1.0 || LengthC < 1.0)
			{
				continue;
			}
			const FVector2D U = (A - B) / LengthA;
			const FVector2D V = (C - B) / LengthC;
			const double Half = 0.5 * FMath::Acos(FMath::Clamp(FVector2D::DotProduct(U, V), -1.0, 1.0));
			const double Cut = FMath::Min3(Radius / FMath::Max(FMath::Tan(Half), 1.e-3), 0.45 * LengthA, 0.45 * LengthC);
			const FVector2D Start = B + U * Cut;
			const FVector2D End = B + V * Cut;
			for (int32 Piece = 0; Piece <= 16; ++Piece)
			{
				const double T = Piece / 16.0;
				Out.Add((1.0 - T) * (1.0 - T) * Start + 2.0 * (1.0 - T) * T * B + T * T * End);
			}
		}
		Out.Add(P.Last());
	}

	bool ReadPoints2D(const FJsonPtr& Object, const TCHAR* Key, TArray<FVector2D>& Out)
	{
		Out.Reset();
		const TArray<FJsonVal>* List = nullptr;
		if (!Object->TryGetArrayField(Key, List))
		{
			return false;
		}
		for (const FJsonVal& Item : *List)
		{
			FVector Point;
			bool bHasZ;
			if (ReadPoint(Item, Point, bHasZ))
			{
				Out.Add(FVector2D(Point.X, Point.Y));
			}
		}
		return Out.Num() >= 2;
	}

	/** The distance along Line of its point nearest to P. */
	float NearestAlong(const TArray<FVector2D>& Line, const FVector2D& P)
	{
		float Along = 0.f;
		float Best = 0.f;
		double BestSquared = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			if (Index > 0)
			{
				Along += static_cast<float>(FVector2D::Distance(Line[Index - 1], Line[Index]));
			}
			const double Squared = FVector2D::DistSquared(Line[Index], P);
			if (Squared < BestSquared)
			{
				BestSquared = Squared;
				Best = Along;
			}
		}
		return Best;
	}

	FString DisplayNameFromId(FName Id)
	{
		FString Name = Id.ToString().Replace(TEXT("_"), TEXT(" "));
		if (Name.Len() > 0)
		{
			Name[0] = FChar::ToUpper(Name[0]);
		}
		return Name;
	}

	const TCHAR* NumberWord(int32 Number)
	{
		static const TCHAR* Ones[] = { TEXT(""), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine"),
			TEXT("Ten"), TEXT("Eleven"), TEXT("Twelve"), TEXT("Thirteen"), TEXT("Fourteen"), TEXT("Fifteen"), TEXT("Sixteen"), TEXT("Seventeen"), TEXT("Eighteen"), TEXT("Nineteen") };
		return Ones[FMath::Clamp(Number, 0, 19)];
	}

	FString NumberWords(int32 Number)
	{
		static const TCHAR* Tens[] = { TEXT(""), TEXT(""), TEXT("Twenty"), TEXT("Thirty"), TEXT("Forty"), TEXT("Fifty"), TEXT("Sixty"), TEXT("Seventy"), TEXT("Eighty"), TEXT("Ninety") };
		FString Out;
		if (Number >= 100)
		{
			Out = FString(NumberWord(Number / 100)) + TEXT(" Hundred");
			Number %= 100;
			if (Number > 0) { Out += TEXT(" "); }
		}
		if (Number >= 20)
		{
			Out += Tens[Number / 10];
			if (Number % 10 > 0) { Out += FString(TEXT(" ")) + NumberWord(Number % 10); }
		}
		else if (Number > 0)
		{
			Out += NumberWord(Number);
		}
		return Out;
	}
}

// ------------------------------------------------------------------------------------------------ files

FString BSAIPlayerDataIO::DataPath(const FString& File)
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), UBSAIPlayerSettings::Get()->DataFolder, File));
}

TSharedPtr<FJsonObject> BSAIPlayerDataIO::LoadJsonObject(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return nullptr;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("%s is not a JSON object: %s"), *Path, *Reader->GetErrorMessage());
		return nullptr;
	}
	return Root;
}

FName BSAIPlayerDataIO::MountIdFromDesign(const FString& Word)
{
	// riding_horse, riding-horse or "riding horse" to RidingHorse; RidingHorse stays.
	FString Out;
	bool bUpper = true;
	FString Plain = Word.TrimStartAndEnd();
	Plain.RemoveFromStart(TEXT("mount_"), ESearchCase::IgnoreCase);
	for (const TCHAR Char : Plain)
	{
		if (Char == TEXT('_') || Char == TEXT('-') || Char == TEXT(' '))
		{
			bUpper = true;
			continue;
		}
		Out.AppendChar(bUpper ? FChar::ToUpper(Char) : Char);
		bUpper = false;
	}
	return Out.IsEmpty() ? NAME_None : FName(*Out);
}

bool BSAIPlayerDataIO::ParseActivity(const FString& Word, EBSAIActivity& OutActivity)
{
	const FString Lower = Word.TrimStartAndEnd().ToLower();
	// The design's own words (ai_players.json, archetypes[].routine[].activity).
	static const TPair<const TCHAR*, EBSAIActivity> Exact[] = {
		{ TEXT("stand"), EBSAIActivity::Idle }, { TEXT("look"), EBSAIActivity::Idle }, { TEXT("queue"), EBSAIActivity::Idle },
		{ TEXT("train"), EBSAIActivity::Idle }, { TEXT("dance"), EBSAIActivity::Idle }, { TEXT("arrive"), EBSAIActivity::Idle },
		{ TEXT("talk_to_npc"), EBSAIActivity::Idle }, { TEXT("sell"), EBSAIActivity::Idle }, { TEXT("sit_mounted"), EBSAIActivity::Idle },
		{ TEXT("sit"), EBSAIActivity::Sit }, { TEXT("gather"), EBSAIActivity::Gather }, { TEXT("glide"), EBSAIActivity::Glide },
		{ TEXT("fight"), EBSAIActivity::Roam }, { TEXT("collect"), EBSAIActivity::Roam }, { TEXT("wander"), EBSAIActivity::Roam },
		{ TEXT("browse_stalls"), EBSAIActivity::Roam }, { TEXT("roam"), EBSAIActivity::Roam } };
	for (const TPair<const TCHAR*, EBSAIActivity>& Pair : Exact)
	{
		if (Lower == Pair.Key)
		{
			OutActivity = Pair.Value;
			return true;
		}
	}
	auto Has = [&Lower](std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* Candidate : Words)
		{
			if (Lower.Contains(Candidate))
			{
				return true;
			}
		}
		return false;
	};
	// The more particular words first: "ride to the watchtower" is a ride, not a stand.
	if (Has({ TEXT("logout"), TEXT("log_out"), TEXT("log out") })) { OutActivity = EBSAIActivity::LoggingOut; return true; }
	if (Has({ TEXT("follow"), TEXT("party"), TEXT("formation") })) { OutActivity = EBSAIActivity::Follow; return true; }
	if (Has({ TEXT("ride"), TEXT("patrol"), TEXT("watchtower"), TEXT("round_trip"), TEXT("roundtrip"), TEXT("and_back") })) { OutActivity = EBSAIActivity::RideOut; return true; }
	if (Has({ TEXT("gather"), TEXT("talk"), TEXT("circle"), TEXT("social"), TEXT("group"), TEXT("chat") })) { OutActivity = EBSAIActivity::Gather; return true; }
	if (Has({ TEXT("vendor"), TEXT("sell"), TEXT("shop"), TEXT("repair"), TEXT("market"), TEXT("trade"), TEXT("buy") })) { OutActivity = EBSAIActivity::Vendor; return true; }
	if (Has({ TEXT("stable"), TEXT("mount") })) { OutActivity = EBSAIActivity::Stable; return true; }
	if (Has({ TEXT("inn"), TEXT("tavern"), TEXT("rest") })) { OutActivity = EBSAIActivity::Inn; return true; }
	if (Has({ TEXT("sit"), TEXT("fountain"), TEXT("bench") })) { OutActivity = EBSAIActivity::Sit; return true; }
	if (Has({ TEXT("wander"), TEXT("stroll"), TEXT("walk"), TEXT("browse") })) { OutActivity = EBSAIActivity::Wander; return true; }
	if (Has({ TEXT("travel"), TEXT("go_to"), TEXT("goto"), TEXT("move"), TEXT("visit"), TEXT("errand"), TEXT("run_to"), TEXT("journey") })) { OutActivity = EBSAIActivity::Travel; return true; }
	if (Has({ TEXT("idle"), TEXT("stand"), TEXT("afk"), TEXT("wait"), TEXT("loiter"), TEXT("watch"), TEXT("look") })) { OutActivity = EBSAIActivity::Idle; return true; }
	return false;
}

// ------------------------------------------------------------------------------------------------ archetypes

void BSAIPlayerDataIO::AddDefaultArchetypes(FBSAIPlayerData& Data)
{
	auto Add = [&Data](const TCHAR* Id, float Chattiness, std::initializer_list<FBSAIRoutine> Routines, std::initializer_list<TPair<const TCHAR*, float>> Topics, bool bInvites = true)
	{
		const FName Name(Id);
		if (Data.Archetypes.Contains(Name))
		{
			return;   // the design's own wins
		}
		FBSAIArchetype Archetype;
		Archetype.Id = Name;
		Archetype.Chattiness = Chattiness;
		Archetype.Routines = Routines;
		Archetype.bInvites = bInvites;
		for (const TPair<const TCHAR*, float>& Topic : Topics)
		{
			Archetype.ZoneTopics.Add(FName(Topic.Key), Topic.Value);
		}
		Data.Archetypes.Add(Name, Archetype);
	};
	using EA = EBSAIActivity;
	using FTopic = TPair<const TCHAR*, float>;

	// Lives on the square: stands about, strolls, sits by the fountain, joins a circle.
	Add(TEXT("socialite"), 0.85f, {
		MakeRoutine(TEXT("stand_about"), 3.f, { MakeStep(EA::Idle, nullptr, 20.f, 70.f) }),
		MakeRoutine(TEXT("stroll"), 2.f, { MakeStep(EA::Wander, nullptr, 4.f, 12.f), MakeStep(EA::Wander, nullptr, 4.f, 12.f) }),
		MakeRoutine(TEXT("fountain"), 1.5f, { MakeStep(EA::Sit, nullptr, 30.f, 110.f) }),
		MakeRoutine(TEXT("circle"), 3.f, { MakeStep(EA::Gather, nullptr, 45.f, 150.f) }),
		MakeRoutine(TEXT("inn"), 0.8f, { MakeStep(EA::Inn, nullptr, 30.f, 90.f) }) },
		{ FTopic(TEXT("banter"), 3.f), FTopic(TEXT("selling"), 1.f), FTopic(TEXT("lfg"), 0.5f) }, false);

	// Sells and buys: the vendor, the market corner, the zone channel.
	Add(TEXT("trader"), 0.7f, {
		MakeRoutine(TEXT("vendor_run"), 3.f, { MakeStep(EA::Vendor, nullptr, 10.f, 30.f), MakeStep(EA::Idle, nullptr, 20.f, 60.f) }),
		MakeRoutine(TEXT("stroll"), 1.f, { MakeStep(EA::Wander, nullptr, 5.f, 15.f) }),
		MakeRoutine(TEXT("circle"), 1.f, { MakeStep(EA::Gather, nullptr, 40.f, 120.f) }),
		MakeRoutine(TEXT("stable_run"), 0.6f, { MakeStep(EA::Stable, TEXT("stable"), 8.f, 20.f), MakeStep(EA::Travel, TEXT("home"), 10.f, 30.f) }) },
		{ FTopic(TEXT("selling"), 4.f), FTopic(TEXT("buying"), 1.f) }, false);

	// Out on quests: sells, fetches the mount, rides out and back.
	Add(TEXT("quester"), 0.5f, {
		MakeRoutine(TEXT("errand"), 2.f, { MakeStep(EA::Vendor, nullptr, 8.f, 22.f), MakeStep(EA::Stable, TEXT("stable"), 6.f, 14.f), MakeStep(EA::RideOut, TEXT("far"), 20.f, 60.f), MakeStep(EA::Travel, TEXT("home"), 10.f, 30.f) }),
		MakeRoutine(TEXT("ride_out"), 3.f, { MakeStep(EA::RideOut, TEXT("far"), 20.f, 70.f), MakeStep(EA::Travel, TEXT("home"), 15.f, 40.f) }),
		MakeRoutine(TEXT("stand_about"), 1.5f, { MakeStep(EA::Idle, nullptr, 15.f, 45.f) }),
		MakeRoutine(TEXT("circle"), 1.f, { MakeStep(EA::Gather, nullptr, 40.f, 100.f) }) },
		{ FTopic(TEXT("lfg"), 3.f), FTopic(TEXT("banter"), 1.f) });

	// Always on the road.
	Add(TEXT("rider"), 0.3f, {
		MakeRoutine(TEXT("ride_out"), 4.f, { MakeStep(EA::RideOut, TEXT("far"), 12.f, 40.f) }),
		MakeRoutine(TEXT("ride_home"), 2.f, { MakeStep(EA::Travel, TEXT("home"), 10.f, 30.f) }),
		MakeRoutine(TEXT("stable_run"), 1.f, { MakeStep(EA::Stable, TEXT("stable"), 6.f, 15.f) }) },
		{ FTopic(TEXT("banter"), 1.f), FTopic(TEXT("lfg"), 1.f) });

	// Stands where people pass and asks them into the guild.
	Add(TEXT("recruiter"), 1.f, {
		MakeRoutine(TEXT("stand_about"), 4.f, { MakeStep(EA::Idle, nullptr, 40.f, 120.f) }),
		MakeRoutine(TEXT("stroll"), 1.f, { MakeStep(EA::Wander, nullptr, 5.f, 12.f) }),
		MakeRoutine(TEXT("circle"), 1.f, { MakeStep(EA::Gather, nullptr, 40.f, 110.f) }) },
		{ FTopic(TEXT("guild_recruit"), 5.f) }, false);

	// Away from the keyboard.
	Add(TEXT("idler"), 0.1f, {
		MakeRoutine(TEXT("afk"), 4.f, { MakeStep(EA::Idle, nullptr, 90.f, 300.f) }),
		MakeRoutine(TEXT("fountain"), 3.f, { MakeStep(EA::Sit, nullptr, 90.f, 300.f) }),
		MakeRoutine(TEXT("inn"), 2.f, { MakeStep(EA::Inn, nullptr, 90.f, 240.f) }) },
		{ FTopic(TEXT("banter"), 1.f) }, false);
}

// ------------------------------------------------------------------------------------------------ the roster

namespace
{
	/** One archetype of the design or of the simpler shapes this reader also takes. */
	void ParseArchetype(const FString& Id, const FJsonPtr& Object, const TMap<FName, FBSAIRoutine>& Routines, FBSAIPlayerData& OutData)
	{
		FBSAIArchetype Archetype;
		Archetype.Id = LowerName(Id);
		ReadShare(GetFieldAny(Object, { TEXT("chattiness"), TEXT("chat"), TEXT("talkativeness"), TEXT("chat_rate") }), Archetype.Chattiness);
		double Number = 0.0;
		if (GetNumberAny(Object, { TEXT("walk_chance"), TEXT("walks") }, Number)) { Archetype.WalkChance = static_cast<float>(Number); }
		if (GetNumberAny(Object, { TEXT("count") }, Number)) { Archetype.Count = FMath::RoundToInt32(Number); }
		bool bFlag = false;
		if (Object->TryGetBoolField(TEXT("invites"), bFlag) || Object->TryGetBoolField(TEXT("invites_player"), bFlag)) { Archetype.bInvites = bFlag; }

		// "then": "becomes a field_quester after one pass": the archetype named in the sentence is found once all are read.
		FString Then;
		if (Object->TryGetStringField(TEXT("then"), Then))
		{
			Archetype.Then = FName(*Then);
		}

		// Zone topics: a map of situation to weight, or a list of situations.
		const FJsonVal Topics = GetFieldAny(Object, { TEXT("zone_topics"), TEXT("chat_topics"), TEXT("topics") });
		if (Topics.IsValid() && Topics->Type == EJson::Object)
		{
			for (const auto& Pair : Topics->AsObject()->Values)
			{
				double Weight = 1.0;
				if (Pair.Value.IsValid()) { Pair.Value->TryGetNumber(Weight); }
				Archetype.ZoneTopics.Add(LowerName(FString(*Pair.Key)), static_cast<float>(Weight));
			}
		}
		else if (Topics.IsValid() && Topics->Type == EJson::Array)
		{
			for (const FJsonVal& Item : Topics->AsArray())
			{
				FString Word;
				if (Item.IsValid() && Item->TryGetString(Word)) { Archetype.ZoneTopics.Add(LowerName(Word), 1.f); }
			}
		}

		const FJsonVal Listed = GetFieldAny(Object, { TEXT("routine"), TEXT("routines"), TEXT("schedule") });
		if (Listed.IsValid() && Listed->Type == EJson::Array)
		{
			// The design's shape: "routine" is one list of steps, done in order and then again from the top.
			bool bSteps = Listed->AsArray().Num() > 0;
			for (const FJsonVal& Item : Listed->AsArray())
			{
				bSteps &= Item.IsValid() && Item->Type == EJson::Object && Item->AsObject()->HasField(TEXT("activity")) && !Item->AsObject()->HasField(TEXT("steps"));
			}
			if (bSteps)
			{
				FBSAIRoutine Routine;
				Routine.Id = Archetype.Id;
				for (const FJsonVal& Item : Listed->AsArray())
				{
					FBSAIRoutineStep Step;
					if (ParseStep(Item, Step))
					{
						Routine.Steps.Add(Step);
					}
				}
				if (Routine.Steps.Num() > 0)
				{
					Archetype.Routines.Add(Routine);
				}
			}
			else
			{
				// Other shapes: routine ids, {routine, weight}, or whole routines written in place.
				for (const FJsonVal& Item : Listed->AsArray())
				{
					FString Word;
					FBSAIRoutine Routine;
					if (Item.IsValid() && Item->TryGetString(Word))
					{
						if (const FBSAIRoutine* Known = Routines.Find(LowerName(Word)))
						{
							Archetype.Routines.Add(*Known);
						}
					}
					else if (Item.IsValid() && Item->Type == EJson::Object)
					{
						FString RoutineId;
						GetStringAny(Item->AsObject(), { TEXT("routine"), TEXT("id"), TEXT("name") }, RoutineId);
						if (const FBSAIRoutine* Known = Routines.Find(LowerName(RoutineId)))
						{
							Routine = *Known;
							if (GetNumberAny(Item->AsObject(), { TEXT("weight"), TEXT("chance"), TEXT("share") }, Number)) { Routine.Weight = static_cast<float>(Number); }
							Archetype.Routines.Add(Routine);
						}
						else if (ParseRoutine(RoutineId, Item->AsObject(), Routine))
						{
							Archetype.Routines.Add(Routine);
						}
					}
				}
			}
		}
		else if (Listed.IsValid() && Listed->Type == EJson::Object)
		{
			// A map of routine id (or activity word) to weight.
			for (const auto& Pair : Listed->AsObject()->Values)
			{
				const FName RoutineId = LowerName(FString(*Pair.Key));
				double Weight = 1.0;
				const bool bHasWeight = Pair.Value.IsValid() && Pair.Value->TryGetNumber(Weight);
				FBSAIRoutine Routine;
				if (const FBSAIRoutine* Known = Routines.Find(RoutineId))
				{
					Routine = *Known;
					if (bHasWeight) { Routine.Weight = static_cast<float>(Weight); }
					Archetype.Routines.Add(Routine);
				}
				else
				{
					FBSAIRoutineStep Step;
					if (BSAIPlayerDataIO::ParseActivity(FString(*Pair.Key), Step.Activity))
					{
						Routine.Id = RoutineId;
						Routine.Weight = static_cast<float>(Weight);
						Routine.Steps.Add(Step);
						Archetype.Routines.Add(Routine);
					}
				}
			}
		}
		OutData.Archetypes.Add(Archetype.Id, Archetype);
	}
}

void BSAIPlayerDataIO::LoadGuilds(const FString& Path, TArray<FBSAIGuildSpec>& OutGuilds)
{
	OutGuilds.Reset();
	FString Error;
	const FJsonPtr Root = LoadJsonObject(Path, Error);
	if (!Root.IsValid())
	{
		return;
	}
	ForEachEntry(Root->TryGetField(TEXT("guilds")), [&OutGuilds](const FString& Id, const FJsonPtr& Object)
	{
		FBSAIGuildSpec Guild;
		FString OwnId = Id;
		Object->TryGetStringField(TEXT("id"), OwnId);
		Guild.Id = FName(*OwnId.ToLower());
		Object->TryGetStringField(TEXT("motto"), Guild.Motto);
		Object->TryGetStringField(TEXT("colour"), Guild.Colour);
		Object->TryGetStringField(TEXT("emblem"), Guild.Emblem);
		double Members = 0.0;
		Object->TryGetNumberField(TEXT("members"), Members);
		Guild.Members = FMath::Max(static_cast<int32>(Members), 0);
		if (Object->TryGetStringField(TEXT("name"), Guild.Name) && !Guild.Name.IsEmpty())
		{
			OutGuilds.Add(MoveTemp(Guild));
		}
	});
}

const TArray<FString>& BSAIPlayerDataIO::NamesOfSeveralWords()
{
	static TArray<FString> Names;
	static bool bRead = false;
	FBSAIPlayerData Read;
	FString Error;
	if (!bRead && LoadRoster(DataPath(UBSAIPlayerSettings::Get()->RosterFile), Read, Error))
	{
		bRead = true;   // (a file that could not be read is tried again)
		for (const FBSAIRosterEntry& Entry : Read.Roster)
		{
			if (Entry.Identity.Name.Contains(TEXT(" ")))
			{
				Names.Add(Entry.Identity.Name);
			}
		}
	}
	return Names;
}

/**
 * design/ai_players.json as the design lane writes it:
 *   population.concurrent           how many are online at once
 *   archetypes[]                    id, count, routine[] of { place, activity, seconds [min, max], travel, says[], spot }, then
 *   group_behaviours[]              id, size [min, max], who[] (archetype ids), where (place id), says[]
 *   reactions[]                     id, chance, cooldown_s (rx_greet, rx_mount_comment, rx_guild_invite, rx_wave_back, rx_wrong_whisper are used)
 *   guilds[]                        id, name
 *   roster[]                        id, name, race, sex, class, level, guild (a guild id), archetype, voice, mount
 * Simpler shapes are read too (routines by id and weight, a home place per hero), so a hand-made test file works.
 */
bool BSAIPlayerDataIO::LoadRoster(const FString& Path, FBSAIPlayerData& OutData, FString& OutError)
{
	const FJsonPtr Root = LoadJsonObject(Path, OutError);
	if (!Root.IsValid())
	{
		return false;
	}

	TMap<FString, FString> GuildNames;
	ForEachEntry(Root->TryGetField(TEXT("guilds")), [&GuildNames](const FString& Id, const FJsonPtr& Object)
	{
		FString Name;
		FString OwnId = Id;
		Object->TryGetStringField(TEXT("id"), OwnId);
		if (Object->TryGetStringField(TEXT("name"), Name))
		{
			GuildNames.Add(OwnId.ToLower(), Name);
		}
	});

	TMap<FName, FBSAIRoutine> Routines;
	ForEachEntry(Root->TryGetField(TEXT("routines")), [&Routines](const FString& Id, const FJsonPtr& Object)
	{
		FBSAIRoutine Routine;
		if (ParseRoutine(Id, Object, Routine))
		{
			Routines.Add(Routine.Id, Routine);
		}
	});

	ForEachEntry(Root->TryGetField(TEXT("archetypes")), [&OutData, &Routines](const FString& Id, const FJsonPtr& Object)
	{
		FString OwnId = Id;
		Object->TryGetStringField(TEXT("id"), OwnId);
		ParseArchetype(OwnId, Object, Routines, OutData);
	});
	// "then" sentences to archetype ids.
	for (TPair<FName, FBSAIArchetype>& Pair : OutData.Archetypes)
	{
		if (!Pair.Value.Then.IsNone())
		{
			const FString Sentence = Pair.Value.Then.ToString().ToLower();
			Pair.Value.Then = NAME_None;
			for (const TPair<FName, FBSAIArchetype>& Other : OutData.Archetypes)
			{
				if (Other.Key != Pair.Key && Sentence.Contains(Other.Key.ToString()))
				{
					Pair.Value.Then = Other.Key;
					break;
				}
			}
		}
	}

	const TSharedPtr<FJsonObject>* Population = nullptr;
	if (Root->TryGetObjectField(TEXT("population"), Population))
	{
		double Concurrent = 0.0;
		if (GetNumberAny(*Population, { TEXT("concurrent"), TEXT("online") }, Concurrent))
		{
			OutData.Concurrent = FMath::RoundToInt32(Concurrent);
		}
	}
	const FJsonVal Shares = GetFieldAny(Root, { TEXT("place_shares"), TEXT("distribution") });
	if (Shares.IsValid() && Shares->Type == EJson::Object)
	{
		for (const auto& Pair : Shares->AsObject()->Values)
		{
			double Share = 0.0;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Share) && Share > 0.0)
			{
				OutData.PlaceShares.Add(LowerName(FString(*Pair.Key)), static_cast<float>(Share));
			}
		}
	}

	ForEachEntry(Root->TryGetField(TEXT("group_behaviours")), [&OutData](const FString& Id, const FJsonPtr& Object)
	{
		FBSAIGroupBehaviour Group;
		FString OwnId = Id;
		Object->TryGetStringField(TEXT("id"), OwnId);
		Group.Id = LowerName(OwnId);
		float Low = 2.f;
		float High = 4.f;
		if (ReadRange(Object->TryGetField(TEXT("size")), 1.f, Low, High))
		{
			Group.MinSize = FMath::Max(2, FMath::RoundToInt32(Low));
			Group.MaxSize = FMath::Max(Group.MinSize, FMath::RoundToInt32(High));
		}
		FString Word;
		if (Object->TryGetStringField(TEXT("where"), Word)) { Group.Where = LowerName(Word); }
		const TArray<FJsonVal>* List = nullptr;
		if (Object->TryGetArrayField(TEXT("who"), List))
		{
			for (const FJsonVal& Item : *List)
			{
				if (Item.IsValid() && Item->TryGetString(Word)) { Group.Who.Add(LowerName(Word)); }
			}
		}
		if (Object->TryGetArrayField(TEXT("says"), List))
		{
			for (const FJsonVal& Item : *List)
			{
				if (Item.IsValid() && Item->TryGetString(Word)) { Group.Says.Add(LowerName(Word)); }
			}
		}
		if (Group.Who.Num() > 0)
		{
			OutData.Groups.Add(Group);
		}
	});

	ForEachEntry(Root->TryGetField(TEXT("reactions")), [&OutData](const FString& Id, const FJsonPtr& Object)
	{
		FBSAIReactionTuning Tuning;
		double Number = 0.0;
		if (Object->TryGetNumberField(TEXT("chance"), Number)) { Tuning.Chance = static_cast<float>(Number); }
		if (Object->TryGetNumberField(TEXT("cooldown_s"), Number)) { Tuning.Cooldown = static_cast<float>(Number); }
		FString OwnId = Id;
		Object->TryGetStringField(TEXT("id"), OwnId);
		OutData.Reactions.Add(LowerName(OwnId), Tuning);
	});

	const FJsonVal Roster = GetFieldAny(Root, { TEXT("roster"), TEXT("players"), TEXT("heroes"), TEXT("ai_players") });
	ForEachEntry(Roster, [&OutData, &GuildNames](const FString& Id, const FJsonPtr& Object)
	{
		FBSAIRosterEntry Entry;
		if (!Object->TryGetStringField(TEXT("name"), Entry.Identity.Name) || Entry.Identity.Name.IsEmpty())
		{
			return;
		}
		FString Word;
		if (Object->TryGetStringField(TEXT("id"), Word)) { Entry.DesignId = LowerName(Word); }
		if (GetStringAny(Object, { TEXT("guild"), TEXT("guild_name"), TEXT("guild_id") }, Word))
		{
			const FString* Named = GuildNames.Find(Word.ToLower());
			Entry.Identity.Guild = Named ? *Named : Word;
			Entry.GuildId = LowerName(Word);
		}
		if (GetStringAny(Object, { TEXT("race"), TEXT("race_id") }, Word)) { Entry.Identity.RaceId = LowerName(Word); }
		if (GetStringAny(Object, { TEXT("class"), TEXT("class_id") }, Word)) { Entry.Identity.ClassId = LowerName(Word); }
		if (GetStringAny(Object, { TEXT("sex"), TEXT("gender") }, Word))
		{
			Entry.Identity.bFemale = Word.StartsWith(TEXT("f"), ESearchCase::IgnoreCase) || Word.StartsWith(TEXT("w"), ESearchCase::IgnoreCase);
		}
		bool bFemale = false;
		if (Object->TryGetBoolField(TEXT("female"), bFemale)) { Entry.Identity.bFemale = bFemale; }
		double Level = 1.0;
		if (Object->TryGetNumberField(TEXT("level"), Level)) { Entry.Identity.Level = FMath::Max(1, FMath::RoundToInt32(Level)); }
		if (GetStringAny(Object, { TEXT("archetype"), TEXT("archetype_id"), TEXT("type"), TEXT("kind") }, Word)) { Entry.Archetype = LowerName(Word); }
		if (GetStringAny(Object, { TEXT("voice") }, Word)) { Entry.Voice = LowerName(Word); }
		if (GetStringAny(Object, { TEXT("mount"), TEXT("mount_id") }, Word)) { Entry.MountId = MountIdFromDesign(Word); }
		if (GetStringAny(Object, { TEXT("home"), TEXT("home_place"), TEXT("place"), TEXT("start"), TEXT("spawn") }, Word)) { Entry.HomePlace = LowerName(Word); }
		OutData.Roster.Add(Entry);
	});

	if (OutData.Roster.Num() == 0)
	{
		OutError = FString::Printf(TEXT("%s has no roster (looked for roster, players, heroes, ai_players)"), *Path);
		return false;
	}
	OutData.RosterSource = Path;
	OutData.bTestRoster = false;
	return true;
}

/**
 * TEST DATA. Written by the AI players lane so a level works before design/ai_players.json exists: the six
 * names of the kit's list, then heroes plainly named "Tester One", "Tester Two", ... The design roster
 * replaces all of it.
 */
void BSAIPlayerDataIO::BuildTestRoster(FBSAIPlayerData& OutData, int32 Count)
{
	static const TCHAR* ListNames[] = { TEXT("Saelis"), TEXT("Ilyra"), TEXT("Vaenor"), TEXT("Corin"), TEXT("Maera"), TEXT("Oswin") };
	static const TCHAR* Races[] = { TEXT("light_elf"), TEXT("dark_elf"), TEXT("human"), TEXT("orc"), TEXT("draconid") };
	static const TCHAR* Classes[] = { TEXT("warrior"), TEXT("ranger"), TEXT("mage"), TEXT("healer"), TEXT("rogue") };
	static const TCHAR* Guilds[] = { TEXT("Test Guild One"), TEXT("Test Guild Two"), TEXT("Test Guild Three"), TEXT(""), TEXT("") };
	static const TCHAR* Kinds[] = { TEXT("socialite"), TEXT("quester"), TEXT("trader"), TEXT("rider"), TEXT("socialite"), TEXT("quester"), TEXT("recruiter"), TEXT("idler"), TEXT("socialite"), TEXT("rider") };
	const int32 NumListNames = UE_ARRAY_COUNT(ListNames);
	const int32 NumRaces = UE_ARRAY_COUNT(Races);
	const int32 NumClasses = UE_ARRAY_COUNT(Classes);
	const int32 NumGuilds = UE_ARRAY_COUNT(Guilds);
	const int32 NumKinds = UE_ARRAY_COUNT(Kinds);

	OutData.Roster.Reset();
	FRandomStream Random(20261115);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FBSAIRosterEntry Entry;
		Entry.Identity.Name = Index < NumListNames ? FString(ListNames[Index]) : FString::Printf(TEXT("Tester %s"), *NumberWords(Index - NumListNames + 1));
		Entry.Identity.RaceId = FName(Races[Index % NumRaces]);
		Entry.Identity.ClassId = FName(Classes[(Index / 2 + Index) % NumClasses]);
		Entry.Identity.Guild = Guilds[Random.RandRange(0, NumGuilds - 1)];
		Entry.Identity.bFemale = (Index % 2) == 1;
		Entry.Identity.Level = Random.RandRange(1, 20);
		Entry.Archetype = FName(Kinds[Index % NumKinds]);
		if (Entry.Archetype == FName(TEXT("recruiter")) && Entry.Identity.Guild.IsEmpty())
		{
			Entry.Identity.Guild = Guilds[0];
		}
		Entry.GuildId = LowerName(Entry.Identity.Guild);
		Entry.Voice = FName(TEXT("plain"));
		OutData.Roster.Add(Entry);
	}
	OutData.RosterSource = TEXT("TEST DATA built in code (BSAIPlayerData.cpp)");
	OutData.bTestRoster = true;
}

// ------------------------------------------------------------------------------------------------ spots

namespace
{
	const FName SpotIdle(TEXT("idle"));
	const FName SpotGather(TEXT("gather"));

	/** Places where nobody walks straight across: the route through them is the only way. */
	bool IsClosedKind(FName Kind)
	{
		static const FName Closed[] = { TEXT("path"), TEXT("wood"), TEXT("bridge"), TEXT("river"), TEXT("street"), TEXT("wall") };
		for (const FName& Word : Closed)
		{
			if (Kind == Word)
			{
				return true;
			}
		}
		return false;
	}

	/** Open country where heroes quest. */
	bool IsFieldKind(FName Kind)
	{
		static const FName Fields[] = { TEXT("field"), TEXT("meadow"), TEXT("wild"), TEXT("pasture"), TEXT("wood"), TEXT("hostile_camp") };
		for (const FName& Word : Fields)
		{
			if (Kind == Word)
			{
				return true;
			}
		}
		return false;
	}

	/** A compass word in the text as a yaw (X east, Y south): north -90, east 0, south 90, west 180. */
	bool CompassYaw(const FString& Text, float& OutYaw)
	{
		if (Text.Contains(TEXT("north"))) { OutYaw = -90.f; return true; }
		if (Text.Contains(TEXT("south"))) { OutYaw = 90.f; return true; }
		if (Text.Contains(TEXT("east"))) { OutYaw = 0.f; return true; }
		if (Text.Contains(TEXT("west"))) { OutYaw = 180.f; return true; }
		return false;
	}

	bool HasAnyWord(const FString& Text, std::initializer_list<const TCHAR*> Words)
	{
		for (const TCHAR* Word : Words)
		{
			if (Text.Contains(Word))
			{
				return true;
			}
		}
		return false;
	}

	/** Spots beside the routes that run through a place nobody leaves the route in (a bridge, a street): at the edge, looking out. */
	void AddEdgeSpots(FBSRouteGraph& Graph, int32 PlaceIndex, FName Kind, int32 Count, bool bSit, bool bHasSide, float SideYaw, FRandomStream& Random)
	{
		const FName PlaceId = Graph.Places[PlaceIndex].Id;
		TArray<int32> Edges;
		Graph.EdgesWithin(Graph.Places[PlaceIndex].Centre, FMath::Max(Graph.Places[PlaceIndex].Radius, 400.f), Edges);
		if (Edges.Num() == 0)
		{
			return;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FBSRouteEdge& Edge = Graph.Edges[Edges[Random.RandRange(0, Edges.Num() - 1)]];
			const FVector A = Graph.Nodes[Edge.A].Pos;
			const FVector B = Graph.Nodes[Edge.B].Pos;
			const FVector Along = (B - A).GetSafeNormal2D();
			FVector Out(-Along.Y, Along.X, 0.0);
			if (bHasSide)
			{
				const FVector Wanted = FRotator(0.f, SideYaw, 0.f).RotateVector(FVector::ForwardVector);
				if (FVector::DotProduct(Out, Wanted) < 0.0) { Out = -Out; }
			}
			else if (Random.FRand() < 0.5f)
			{
				Out = -Out;
			}
			const FVector At = FMath::Lerp(A, B, static_cast<double>(Random.FRandRange(0.1f, 0.9f))) + Out * (Edge.HalfWidth * 0.78f);
			Graph.AddSpot(PlaceId, Kind, At, static_cast<float>(Out.Rotation().Yaw), bSit);
		}
	}

	/**
	 * The design names a place's spots in words, without points ("rim": "the low wall round the basin: sitting
	 * and dancing"). Until the level gives them points, each name becomes a handful of spots laid out by what
	 * the words say: a ring for a rim, a fire or a brazier; a row at one side for a rail, steps or benches,
	 * on the side a compass word names. Anyone standing "at the rim" then stands at one of them.
	 */
	void AddNamedSpots(FBSRouteGraph& Graph, int32 PlaceIndex, const FString& Name, const FString& About, FRandomStream& Random)
	{
		const FString Words = (Name + TEXT(" ") + About).ToLower().Replace(TEXT("_"), TEXT(" "));
		const FName Kind = LowerName(Name);
		const FName PlaceId = Graph.Places[PlaceIndex].Id;
		const FVector Centre = Graph.Places[PlaceIndex].Centre;
		const float Radius = Graph.Places[PlaceIndex].Radius;
		const bool bSit = HasAnyWord(Words, { TEXT("sit"), TEXT("bench"), TEXT("chair"), TEXT("rim"), TEXT("fire"), TEXT("hearth"), TEXT("brazier"), TEXT("table"), TEXT("terrace") });
		const bool bLookOut = HasAnyWord(Words, { TEXT("rail"), TEXT("parapet"), TEXT("edge"), TEXT("glass"), TEXT("rim") });
		float SideYaw = 0.f;
		const bool bHasSide = CompassYaw(Words, SideYaw);

		if (!Graph.Places[PlaceIndex].bOpen)
		{
			AddEdgeSpots(Graph, PlaceIndex, Kind, 8, bSit, bHasSide, SideYaw, Random);
			return;
		}

		const bool bRing = !bHasSide && HasAnyWord(Words, { TEXT("rim"), TEXT("fire"), TEXT("hearth"), TEXT("brazier"), TEXT("court"), TEXT("yard"), TEXT("dummies"), TEXT("stalls"), TEXT("round") });
		if (bRing)
		{
			const bool bWide = HasAnyWord(Words, { TEXT("court"), TEXT("yard"), TEXT("dummies"), TEXT("stalls") });
			const float Out = bWide ? Radius * 0.55f : FMath::Clamp(Radius * 0.45f, 150.f, 300.f);
			const float Turn = Random.FRandRange(0.f, 45.f);
			for (int32 Index = 0; Index < 8; ++Index)
			{
				const float Angle = Turn + Index * 45.f;
				const FVector At = Centre + FRotator(0.f, Angle, 0.f).RotateVector(FVector(Out, 0.f, 0.f));
				Graph.AddSpot(PlaceId, Kind, At, FRotator::NormalizeAxis(bLookOut ? Angle : Angle + 180.f), bSit);
			}
			return;
		}

		// A row at one side: the side a compass word names, or one chosen by the name so it is the same every run.
		if (!bHasSide)
		{
			SideYaw = static_cast<float>(GetTypeHash(Name) % 8) * 45.f;
		}
		const FVector Side = FRotator(0.f, SideYaw, 0.f).RotateVector(FVector::ForwardVector);
		const FVector Across(-Side.Y, Side.X, 0.0);
		const FVector Middle = Centre + Side * FMath::Min(Radius * 0.6f, 900.f);
		const int32 Count = Radius < 350.f ? 5 : 7;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector At = Middle + Across * ((Index - (Count - 1) * 0.5f) * 115.f);
			Graph.AddSpot(PlaceId, Kind, At, FRotator::NormalizeAxis(bLookOut ? SideYaw : SideYaw + 180.f), bSit);
		}
	}

	/** "places.dawnglade_square", "splines.ledge_trail[0]", "massing.houses[7]": the point the zone plan gives, which wins over the design's copy. */
	bool ResolvePlanRef(const FJsonPtr& Plan, const FString& Ref, FVector& Out, bool& bOutHasZ)
	{
		bOutHasZ = false;
		if (!Plan.IsValid() || Ref.Contains(TEXT(" ")))
		{
			return false;
		}
		TArray<FString> Tokens;
		Ref.ParseIntoArray(Tokens, TEXT("."));
		FJsonVal Value = MakeShared<FJsonValueObject>(Plan);
		for (FString Token : Tokens)
		{
			int32 Element = INDEX_NONE;
			int32 Bracket;
			if (Token.FindChar(TEXT('['), Bracket))
			{
				Element = FCString::Atoi(*Token.Mid(Bracket + 1));
				Token.LeftInline(Bracket);
			}
			if (!Value.IsValid() || Value->Type != EJson::Object)
			{
				return false;
			}
			Value = Value->AsObject()->TryGetField(Token);
			if (!Value.IsValid())
			{
				return false;
			}
			if (Element != INDEX_NONE)
			{
				// An index into a list, or into the points of a spline.
				if (Value->Type == EJson::Object)
				{
					Value = Value->AsObject()->TryGetField(TEXT("cm"));
				}
				if (!Value.IsValid() || Value->Type != EJson::Array || !Value->AsArray().IsValidIndex(Element))
				{
					return false;
				}
				Value = Value->AsArray()[Element];
			}
		}
		if (!Value.IsValid())
		{
			return false;
		}
		if (Value->Type == EJson::Object)
		{
			const FJsonVal Point = Value->AsObject()->TryGetField(TEXT("cm"));
			bool bIgnored;
			if (!Point.IsValid() || Point->Type != EJson::Array || Point->AsArray().Num() < 2 || Point->AsArray()[0]->Type != EJson::Number || !ReadPoint(Point, Out, bIgnored))
			{
				return false;
			}
			double Height = 0.0;
			if (Value->AsObject()->TryGetNumberField(TEXT("h_m"), Height))
			{
				Out.Z = Height * 100.0;
				bOutHasZ = true;
			}
			return true;
		}
		bool bIgnored;
		return ReadPoint(Value, Out, bIgnored);
	}

	/** Zone map pixels to world centimetres, as the zone plan says: X = (px - 800) * 250, Y = (py - 500) * 250. */
	FVector2D PixelToWorld(const FVector2D& Pixel)
	{
		return FVector2D((Pixel.X - 800.0) * 250.0, (Pixel.Y - 500.0) * 250.0);
	}

	void NearestRoutePoint(const TArray<FVector>& RoutePoints, const FVector& At, double& OutDistance, double& OutZ)
	{
		OutDistance = TNumericLimits<double>::Max();
		OutZ = At.Z;
		for (const FVector& Point : RoutePoints)
		{
			const double Distance = FVector::Dist2D(Point, At);
			if (Distance < OutDistance)
			{
				OutDistance = Distance;
				OutZ = Point.Z;
			}
		}
	}

	/** The spots of one place: the design's named ones, then somewhere to stand and a circle to talk in. */
	void AddPlaceSpots(FBSRouteGraph& Graph, int32 PlaceIndex, const FJsonPtr& DesignPlace, FRandomStream& Random, int32& InOutNamed)
	{
		const TSharedPtr<FJsonObject>* Named = nullptr;
		if (DesignPlace.IsValid() && DesignPlace->TryGetObjectField(TEXT("spots"), Named))
		{
			for (const auto& Pair : (*Named)->Values)
			{
				FString About;
				if (Pair.Value.IsValid()) { Pair.Value->TryGetString(About); }
				const int32 Before = Graph.Spots.Num();
				AddNamedSpots(Graph, PlaceIndex, FString(*Pair.Key), About, Random);
				InOutNamed += Graph.Spots.Num() - Before;
			}
		}
		const float Radius = Graph.Places[PlaceIndex].Radius;
		if (Graph.Places[PlaceIndex].bOpen)
		{
			const int32 Idle = FMath::Clamp(FMath::RoundToInt32(Radius * Radius * PI / 250000.f), 4, 24);
			BSAIPlayerDataIO::AddGeneratedSpots(Graph, PlaceIndex, Idle, Radius >= 1500.f ? 2 : (Radius >= 350.f ? 1 : 0), Random);
		}
		else
		{
			AddEdgeSpots(Graph, PlaceIndex, SpotIdle, 10, false, false, 0.f, Random);
		}
	}
}

void BSAIPlayerDataIO::AddGeneratedSpots(FBSRouteGraph& Graph, int32 PlaceIndex, int32 IdleCount, int32 GatherCount, FRandomStream& Random)
{
	if (!Graph.Places.IsValidIndex(PlaceIndex))
	{
		return;
	}
	const FName PlaceId = Graph.Places[PlaceIndex].Id;
	const FVector Centre = Graph.Places[PlaceIndex].Centre;
	const float Radius = Graph.Places[PlaceIndex].Radius;

	// Keep every new spot a body's width from the ones there.
	auto IsFree = [&Graph, PlaceIndex](const FVector& At, float Gap)
	{
		for (int32 SpotIndex : Graph.Places[PlaceIndex].Spots)
		{
			if (FVector::DistSquared2D(Graph.Spots[SpotIndex].Pos, At) < FMath::Square(Gap))
			{
				return false;
			}
		}
		return true;
	};

	for (int32 Index = 0; Index < GatherCount; ++Index)
	{
		for (int32 Try = 0; Try < 24; ++Try)
		{
			const float Angle = Random.FRandRange(0.f, 2.f * PI);
			const float Out = Radius * Random.FRandRange(0.3f, 0.75f);
			const FVector At = Centre + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
			if (IsFree(At, FMath::Min(420.f, Radius * 0.6f)))
			{
				Graph.AddSpot(PlaceId, SpotGather, At, 0.f);
				break;
			}
		}
	}
	for (int32 Index = 0; Index < IdleCount; ++Index)
	{
		for (int32 Try = 0; Try < 24; ++Try)
		{
			const float Angle = Random.FRandRange(0.f, 2.f * PI);
			const float Out = Radius * FMath::Sqrt(Random.FRandRange(0.04f, 0.85f));
			const FVector At = Centre + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
			if (IsFree(At, 130.f))
			{
				// Most look across the place, some outwards.
				const float Inward = FMath::RadiansToDegrees(Angle) + 180.f;
				const float Yaw = Random.FRand() < 0.7f ? Inward + Random.FRandRange(-50.f, 50.f) : Random.FRandRange(-180.f, 180.f);
				Graph.AddSpot(PlaceId, SpotIdle, At, FRotator::NormalizeAxis(Yaw));
				break;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the test level

/**
 * TEST DATA for L_Dev (a flat floor 200 m across, its blocks all east of the start around the X axis):
 * a village square west of the start with the fountain, the market, the inn and the guild hall round it;
 * a stable north-east of it; a road loop long enough to ride, past a camp with a cliff edge marked along
 * the road, a pass and a watch post in the east, a camp in the south and a court in the south-west, home by
 * the village gate; and two fields off the road. The places carry the design's ids, so its routines run.
 */
void BSAIPlayerDataIO::BuildTestGraph(FBSRouteGraph& Graph, const FString& PlacesPath, FRandomStream& Random)
{
	Graph.Reset();

	auto Road = [&Graph](std::initializer_list<FVector2D> Control, EBSRouteKind Kind, float HalfWidth, bool bRide, bool bSmooth)
	{
		TArray<FVector2D> Points(Control);
		TArray<FVector2D> Curve;
		if (bSmooth) { CatmullRom(Points, Curve); } else { Curve = Points; }
		TArray<FVector2D> Even;
		Resample(Curve, 400.f, Even);
		TArray<FVector> Line;
		for (const FVector2D& Point : Even)
		{
			Line.Add(FVector(Point.X, Point.Y, 0.0));
		}
		Graph.AddPolyline(Line, Kind, HalfWidth, bRide);
	};

	// The road out of the square's east side, past the stable, north-east to the camp, round to the watch post.
	Road({ FVector2D(-1700, 0), FVector2D(-1250, 900), FVector2D(-900, 2100), FVector2D(0, 3600), FVector2D(2000, 4800), FVector2D(5200, 5900),
		FVector2D(7600, 4800), FVector2D(8800, 2000), FVector2D(8200, -2000) }, EBSRouteKind::Road, 300.f, true, true);
	// Home round the south, in by the village gate.
	Road({ FVector2D(8200, -3200), FVector2D(6000, -6200), FVector2D(1500, -7400), FVector2D(-3500, -6800), FVector2D(-6500, -3500),
		FVector2D(-5600, -900), FVector2D(-4300, 0) }, EBSRouteKind::Road, 300.f, true, true);
	// Streets: across the square, into the stable yard, through the watch post.
	Road({ FVector2D(-4300, 0), FVector2D(-3000, 0), FVector2D(-1700, 0) }, EBSRouteKind::Street, 250.f, false, false);
	Road({ FVector2D(-900, 2100), FVector2D(-900, 2600) }, EBSRouteKind::Street, 200.f, false, false);
	Road({ FVector2D(8200, -2000), FVector2D(8200, -2600), FVector2D(8200, -3200) }, EBSRouteKind::Street, 250.f, false, false);

	// A cliff edge marked on the left of the road between the stable and the pass (5 m from its middle).
	{
		TArray<FVector2D> Control = { FVector2D(0, 3600), FVector2D(2000, 4800), FVector2D(5200, 5900), FVector2D(7600, 4800) };
		TArray<FVector2D> Curve;
		CatmullRom(Control, Curve);
		TArray<FVector2D> Even;
		Resample(Curve, 300.f, Even);
		TArray<FVector2D> Edge;
		for (int32 Index = 0; Index < Even.Num(); ++Index)
		{
			const FVector2D Along = (Even[FMath::Min(Index + 1, Even.Num() - 1)] - Even[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Edge.Add(Even[Index] + FVector2D(Along.Y, -Along.X) * 500.0);   // to the left of travel
		}
		Graph.AddCliffLine(Edge);
	}

	struct FTestPlace
	{
		const TCHAR* Id;
		const TCHAR* Name;
		const TCHAR* Region;
		const TCHAR* Kind;
		float X;
		float Y;
		float Radius;
	};
	static const FTestPlace TestPlaces[] = {
		{ TEXT("pl_dawnglade_square"), BSLOC("Dawnglade Square"), TEXT("dawnglade"), TEXT("square"), -3000.f, 0.f, 1300.f },
		{ TEXT("pl_five_hands_fountain"), BSLOC("Five Hands Fountain"), TEXT("dawnglade"), TEXT("landmark"), -3000.f, 160.f, 380.f },
		{ TEXT("pl_market_row"), BSLOC("Market Row"), TEXT("dawnglade"), TEXT("market"), -2900.f, -850.f, 420.f },
		{ TEXT("pl_sixth_chair"), BSLOC("The Sixth Chair"), TEXT("dawnglade"), TEXT("inn"), -3650.f, 800.f, 420.f },
		{ TEXT("pl_bannerhouse"), BSLOC("The Bannerhouse"), TEXT("dawnglade"), TEXT("guild hall"), -3900.f, -480.f, 380.f },
		{ TEXT("pl_valley_gate"), BSLOC("Valley Gate"), TEXT("dawnglade"), TEXT("gate"), -4750.f, -330.f, 280.f },
		{ TEXT("pl_oswins_stable"), BSLOC("The Stable"), TEXT("dawnglade"), TEXT("stable"), -900.f, 2600.f, 520.f },
		{ TEXT("pl_riftway_gate"), BSLOC("Riftway Gate"), TEXT("dawnglade"), TEXT("gate"), -1300.f, 800.f, 280.f },
		{ TEXT("pl_landing_green"), BSLOC("Landing Green"), TEXT("dawnglade"), TEXT("landmark"), -1500.f, -1600.f, 500.f },
		{ TEXT("pl_barley_field"), BSLOC("Barley Field"), TEXT("dawnglade"), TEXT("field"), -600.f, -3400.f, 1000.f },
		{ TEXT("pl_rimside_camp"), BSLOC("Rimside Camp"), TEXT("riftway"), TEXT("camp"), 5200.f, 6400.f, 420.f },
		{ TEXT("pl_wyrmling_shelf"), BSLOC("Wyrmling Shelf"), TEXT("riftway"), TEXT("wild"), 2500.f, 6700.f, 800.f },
		{ TEXT("pl_kestrel_pass"), BSLOC("Kestrel Pass"), TEXT("riftway"), TEXT("viewpoint"), 8780.f, 1900.f, 300.f },
		{ TEXT("pl_watch_post"), BSLOC("The Watch Post"), TEXT("riftway"), TEXT("camp"), 8200.f, -2600.f, 480.f },
		{ TEXT("pl_kestrel_crag"), BSLOC("Kestrel Crag"), TEXT("riftway"), TEXT("wild"), 9150.f, -3100.f, 500.f },
		{ TEXT("pl_lamplighters_camp"), BSLOC("Lamplighters' Camp"), TEXT("skysteps"), TEXT("camp"), 6000.f, -6200.f, 400.f },
		{ TEXT("pl_gate_court"), BSLOC("Gate Court"), TEXT("highcrown"), TEXT("square"), -3500.f, -6800.f, 600.f },
	};

	for (const FTestPlace& Place : TestPlaces)
	{
		const int32 Index = Graph.AddPlace(FName(Place.Id), Place.Name, FVector(Place.X, Place.Y, 0.0), Place.Radius, true);
		Graph.Places[Index].Kind = LowerName(Place.Kind);
		Graph.Places[Index].Region = FName(Place.Region);
		Graph.LinkPlace(Index, 6000.f, 250.f);
	}

	// The design's names and named spots for these places, and a stand-in for every design place the floor has no room for.
	FString Ignored;
	const FJsonPtr Design = FPaths::FileExists(PlacesPath) ? LoadJsonObject(PlacesPath, Ignored) : nullptr;
	TMap<FName, FJsonPtr> DesignPlaces;
	int32 StandIns = 0;
	if (Design.IsValid())
	{
		ForEachEntry(Design->TryGetField(TEXT("places")), [&](const FString& Id, const FJsonPtr& Object)
		{
			FString OwnId = Id;
			Object->TryGetStringField(TEXT("id"), OwnId);
			const FName PlaceId = LowerName(OwnId);
			FString Region;
			FString Kind;
			Object->TryGetStringField(TEXT("region"), Region);
			Object->TryGetStringField(TEXT("kind"), Kind);
			const int32 Index = Graph.FindPlaceIndex(PlaceId);
			if (Index != INDEX_NONE)
			{
				DesignPlaces.Add(PlaceId, Object);
				FString Name;
				if (Object->TryGetStringField(TEXT("name"), Name)) { Graph.Places[Index].DisplayName = Name; }
				return;
			}
			const bool bField = IsFieldKind(LowerName(Kind));
			const TCHAR* StandIn = TEXT("pl_dawnglade_square");
			if (Region == TEXT("riftway")) { StandIn = bField ? TEXT("pl_wyrmling_shelf") : TEXT("pl_rimside_camp"); }
			else if (Region == TEXT("skysteps")) { StandIn = TEXT("pl_lamplighters_camp"); }
			else if (Region == TEXT("highcrown")) { StandIn = TEXT("pl_gate_court"); }
			else if (bField) { StandIn = TEXT("pl_barley_field"); }
			Graph.AddPlaceAlias(PlaceId, Graph.FindPlaceIndex(FName(StandIn)));
			++StandIns;
		});
	}

	int32 Named = 0;
	const int32 PlaceCount = Graph.Places.Num();
	for (int32 Index = 0; Index < PlaceCount; ++Index)
	{
		const FJsonPtr* DesignPlace = DesignPlaces.Find(Graph.Places[Index].Id);
		AddPlaceSpots(Graph, Index, DesignPlace ? *DesignPlace : nullptr, Random, Named);
	}
	// What the built-in archetypes look for when the design files are missing: a vendor row, the inn's door, stalls for mounts, seats.
	if (!Design.IsValid())
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Graph.AddSpot(TEXT("pl_market_row"), TEXT("vendor"), FVector(-3250.f + Index * 230.f, -1020.f, 0.f), -90.f);
			Graph.AddSpot(TEXT("pl_sixth_chair"), TEXT("inn"), FVector(-3900.f + (Index % 2) * 170.f, 620.f + (Index / 2) * 170.f, 0.f), 135.f);
			Graph.AddSpot(TEXT("pl_oswins_stable"), TEXT("stable"), FVector(-1150.f + Index * 170.f, 2900.f, 0.f), 90.f);
			const float Angle = 45.f + Index * 90.f;
			Graph.AddSpot(TEXT("pl_five_hands_fountain"), TEXT("rim"), FVector(-3000.f, 160.f, 0.f) + FRotator(0.f, Angle, 0.f).RotateVector(FVector(230.f, 0.f, 0.f)), Angle, true);
		}
	}

	const int32 ClosedSpots = Graph.CloseUnsafeSpots(UBSAIPlayerSettings::Get()->CliffMargin + 30.f);
	Graph.Finish(6000.f, 120.f);
	UE_LOG(LogBrokenSky, Display, TEXT("AI routes: test level, design places %s (%d named spots, %d design places stand in by region, %d spots closed beyond a cliff edge)"),
		Design.IsValid() ? TEXT("read") : TEXT("not there"), Named, StandIns, ClosedSpots);
}

// ------------------------------------------------------------------------------------------------ the zone

bool BSAIPlayerDataIO::BuildZoneGraph(FBSRouteGraph& Graph, const FString& ZonePlanPath, const FString& ZoneDataPath, const FString& PlacesPath, FRandomStream& Random, FString& OutError)
{
	const UBSAIPlayerSettings* Settings = UBSAIPlayerSettings::Get();
	Graph.Reset();
	const FJsonPtr Plan = LoadJsonObject(ZonePlanPath, OutError);
	if (!Plan.IsValid())
	{
		return false;
	}
	FString Ignored;
	const FJsonPtr Built = FPaths::FileExists(ZoneDataPath) ? LoadJsonObject(ZoneDataPath, Ignored) : nullptr;

	const TSharedPtr<FJsonObject>* Splines = nullptr;
	if (!Plan->TryGetObjectField(TEXT("splines"), Splines))
	{
		OutError = FString::Printf(TEXT("%s has no splines"), *ZonePlanPath);
		return false;
	}
	const TSharedPtr<FJsonObject>* BuiltPaths = nullptr;
	if (Built.IsValid())
	{
		Built->TryGetObjectField(TEXT("paths"), BuiltPaths);
	}

	// Where heights are known along the routes, for placing places and guessing the ground before the level's own is asked.
	TArray<FVector> RoutePoints;

	int32 Roads = 0;
	TArray<TPair<FVector2D, float>> Bridged;
	for (const auto& Pair : (*Splines)->Values)
	{
		if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::Object)
		{
			continue;
		}
		const FString Name(*Pair.Key);
		const FJsonPtr Spline = Pair.Value->AsObject();
		FString Kind;
		Spline->TryGetStringField(TEXT("kind"), Kind);
		FString Curve;
		Spline->TryGetStringField(TEXT("curve"), Curve);
		double WidthMetres = 4.0;
		Spline->TryGetNumberField(TEXT("width_m"), WidthMetres);

		TArray<FVector2D> Control;
		if (!ReadPoints2D(Spline, TEXT("cm"), Control))
		{
			continue;
		}
		TArray<FVector2D> Dense;
		if (Curve == TEXT("fillet"))
		{
			double Radius = 5.0;
			Spline->TryGetNumberField(TEXT("fillet_radius_m"), Radius);
			Fillet(Control, static_cast<float>(Radius) * 100.f, Dense);
		}
		else if (Curve == TEXT("straight"))
		{
			Dense = Control;
		}
		else
		{
			CatmullRom(Control, Dense);
		}

		if (Kind == TEXT("cliff_edge"))
		{
			TArray<FVector2D> Even;
			Resample(Dense, 800.f, Even);
			Graph.AddCliffLine(Even);
			continue;
		}
		if (Kind == TEXT("glide"))
		{
			// The glide home: heights fall evenly from the wall to the landing.
			double StartMetres = 200.0;
			double EndMetres = 20.0;
			Spline->TryGetNumberField(TEXT("start_m"), StartMetres);
			Spline->TryGetNumberField(TEXT("end_m"), EndMetres);
			TArray<FVector2D> Even;
			Resample(Dense, 1000.f, Even);
			for (int32 Index = 0; Index < Even.Num(); ++Index)
			{
				const double Share = Even.Num() > 1 ? static_cast<double>(Index) / (Even.Num() - 1) : 0.0;
				Graph.GlidePath.Add(FVector(Even[Index].X, Even[Index].Y, FMath::Lerp(StartMetres, EndMetres, Share) * 100.0));
			}
			continue;
		}
		if (Kind == TEXT("rift"))
		{
			// The rift's two rims: its middle line pushed out by the half width given at each control point.
			const TArray<FJsonVal>* Widths = nullptr;
			if (!Spline->TryGetArrayField(TEXT("rim_half_width_m"), Widths) || Widths->Num() != Control.Num())
			{
				continue;
			}
			TArray<float> ControlAlong;
			for (const FVector2D& Point : Control)
			{
				ControlAlong.Add(NearestAlong(Dense, Point));
			}
			TArray<FVector2D> Even;
			Resample(Dense, 800.f, Even);
			TArray<FVector2D> Left;
			TArray<FVector2D> Right;
			float Along = 0.f;
			const float Scale = PolylineLength(Dense) / FMath::Max(PolylineLength(Even), 1.f);
			for (int32 Index = 0; Index < Even.Num(); ++Index)
			{
				if (Index > 0)
				{
					Along += static_cast<float>(FVector2D::Distance(Even[Index - 1], Even[Index])) * Scale;
				}
				int32 Span = 0;
				while (Span < ControlAlong.Num() - 2 && Along > ControlAlong[Span + 1])
				{
					++Span;
				}
				const float SpanLength = FMath::Max(ControlAlong[Span + 1] - ControlAlong[Span], 1.f);
				const float Share = FMath::Clamp((Along - ControlAlong[Span]) / SpanLength, 0.f, 1.f);
				const float HalfWidth = 100.f * FMath::Lerp(static_cast<float>((*Widths)[Span]->AsNumber()), static_cast<float>((*Widths)[Span + 1]->AsNumber()), Share);
				const FVector2D Tangent = (Even[FMath::Min(Index + 1, Even.Num() - 1)] - Even[FMath::Max(Index - 1, 0)]).GetSafeNormal();
				const FVector2D Normal(-Tangent.Y, Tangent.X);
				Left.Add(Even[Index] + Normal * HalfWidth);
				Right.Add(Even[Index] - Normal * HalfWidth);
			}
			Graph.AddCliffLine(Left);
			Graph.AddCliffLine(Right);
			continue;
		}

		// A road's own bridges ("bridged": the small stone bridge where the Riftway crosses the mill stream): kept for below.
		const TArray<FJsonVal>* BridgedList = nullptr;
		if (Spline->TryGetArrayField(TEXT("bridged"), BridgedList))
		{
			for (const FJsonVal& Item : *BridgedList)
			{
				FVector At;
				bool bHasZ;
				double Span = 0.0;
				if (Item.IsValid() && Item->Type == EJson::Object && ReadPoint(Item, At, bHasZ) && Item->AsObject()->TryGetNumberField(TEXT("span_m"), Span))
				{
					Bridged.Add(TPair<FVector2D, float>(FVector2D(At.X, At.Y), static_cast<float>(Span) * 100.f));
				}
			}
		}

		EBSRouteKind RouteKind;
		bool bRide = false;
		if (Kind == TEXT("road")) { RouteKind = EBSRouteKind::Road; bRide = true; }
		else if (Kind == TEXT("bridge")) { RouteKind = EBSRouteKind::Bridge; bRide = true; }
		else if (Kind == TEXT("stair_path")) { RouteKind = EBSRouteKind::Stairs; }
		else if (Kind == TEXT("trail") || Kind == TEXT("path") || Kind == TEXT("street")) { RouteKind = EBSRouteKind::Path; }
		else { continue; }   // rivers, the mountains' foot: not walked

		// The terrain's own points, with the ground's height, when terrain_gen.py has written them.
		TArray<FVector> Line;
		const TSharedPtr<FJsonObject>* BuiltPath = nullptr;
		const TArray<FJsonVal>* BuiltPoints = nullptr;
		if (BuiltPaths && (*BuiltPaths)->TryGetObjectField(Name, BuiltPath) && (*BuiltPath)->TryGetArrayField(TEXT("points_cm"), BuiltPoints))
		{
			FVector Last = FVector::ZeroVector;
			for (int32 Index = 0; Index < BuiltPoints->Num(); ++Index)
			{
				FVector Point;
				bool bHasZ;
				if (!ReadPoint((*BuiltPoints)[Index], Point, bHasZ))
				{
					continue;
				}
				if (Line.Num() == 0 || Index == BuiltPoints->Num() - 1 || FVector::Dist2D(Last, Point) >= 500.0)
				{
					Line.Add(Point);
					Last = Point;
				}
			}
		}
		if (Line.Num() < 2)
		{
			// From the plan alone: the same curve, heights from the pins along it (metres above the plain's low level).
			Line.Reset();
			TArray<FVector2D> Even;
			Resample(Dense, 500.f, Even);
			TArray<TPair<float, float>> Pins;
			const TArray<FJsonVal>* PinList = nullptr;
			if (Spline->TryGetArrayField(TEXT("pins"), PinList))
			{
				for (const FJsonVal& Item : *PinList)
				{
					FVector At;
					bool bHasZ;
					double Height = 0.0;
					if (Item.IsValid() && Item->Type == EJson::Object && ReadPoint(Item, At, bHasZ) && Item->AsObject()->TryGetNumberField(TEXT("h_m"), Height))
					{
						Pins.Add(TPair<float, float>(NearestAlong(Even, FVector2D(At.X, At.Y)), static_cast<float>(Height) * 100.f));
					}
				}
			}
			const TSharedPtr<FJsonObject>* Profile = nullptr;
			double Start = 0.0;
			double End = 0.0;
			if (Spline->TryGetObjectField(TEXT("profile"), Profile) && (*Profile)->TryGetNumberField(TEXT("start_m"), Start) && (*Profile)->TryGetNumberField(TEXT("end_m"), End))
			{
				Pins.Add(TPair<float, float>(0.f, static_cast<float>(Start) * 100.f));
				Pins.Add(TPair<float, float>(PolylineLength(Even), static_cast<float>(End) * 100.f));
			}
			double Deck = 0.0;
			if (Spline->TryGetNumberField(TEXT("deck_m"), Deck))
			{
				Pins.Add(TPair<float, float>(0.f, static_cast<float>(Deck) * 100.f));
			}
			Pins.Sort([](const TPair<float, float>& A, const TPair<float, float>& B) { return A.Key < B.Key; });
			float Along = 0.f;
			for (int32 Index = 0; Index < Even.Num(); ++Index)
			{
				if (Index > 0)
				{
					Along += static_cast<float>(FVector2D::Distance(Even[Index - 1], Even[Index]));
				}
				float Height = 0.f;
				if (Pins.Num() == 1)
				{
					Height = Pins[0].Value;
				}
				else if (Pins.Num() > 1)
				{
					int32 Span = 0;
					while (Span < Pins.Num() - 2 && Along > Pins[Span + 1].Key)
					{
						++Span;
					}
					const float SpanLength = FMath::Max(Pins[Span + 1].Key - Pins[Span].Key, 1.f);
					Height = FMath::Lerp(Pins[Span].Value, Pins[Span + 1].Value, FMath::Clamp((Along - Pins[Span].Key) / SpanLength, 0.f, 1.f));
				}
				Line.Add(FVector(Even[Index].X, Even[Index].Y, Height));
			}
		}

		// A road whose routes end before its line does (light-005: Gate Street at the second terrace's shut stair gate):
		// the line ends at its place nearest the end; what lies beyond it, away from the plan's first point, is dropped.
		// The last row of a road wins.
		const FBSAIRoadEnd* RoadEnd = nullptr;
		for (const FBSAIRoadEnd& Row : UBSAIPlayerSettings::Get()->RoadEnds)
		{
			if (Row.Road == Name)
			{
				RoadEnd = &Row;
			}
		}
		if (RoadEnd && Line.Num() >= 2 && Control.Num() > 0)
		{
			if (FVector2D::Distance(FVector2D(Line[0]), Control[0]) > FVector2D::Distance(FVector2D(Line.Last()), Control[0]))
			{
				Algo::Reverse(Line);
			}
			int32 Best = 0;
			double BestShare = 0.0;
			double BestDistance = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
			{
				const FVector2D A(Line[Index]);
				const FVector2D AB = FVector2D(Line[Index + 1]) - A;
				const double LengthSquared = AB.SizeSquared();
				const double Share = LengthSquared > 1.0 ? FMath::Clamp(FVector2D::DotProduct(RoadEnd->At - A, AB) / LengthSquared, 0.0, 1.0) : 0.0;
				const double Distance = FVector2D::Distance(A + AB * Share, RoadEnd->At);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					Best = Index;
					BestShare = Share;
				}
			}
			const FVector Cut = FMath::Lerp(Line[Best], Line[Best + 1], BestShare);
			if (BestDistance > RoadEnd->MostOff)
			{
				// The plan's road no longer passes the end (it moved): better whole and said aloud than cut somewhere else.
				UE_LOG(LogBrokenSky, Error, TEXT("AI routes: %s does not pass its end at x=%.0f y=%.0f (nearest %.1f m away, more than %.1f): the road is left whole"),
					*Name, RoadEnd->At.X, RoadEnd->At.Y, BestDistance / 100.0, RoadEnd->MostOff / 100.0);
			}
			else
			{
				const int32 Before = Line.Num();
				Line.SetNum(Best + 1);
				Line.Add(Cut);
				UE_LOG(LogBrokenSky, Display, TEXT("AI routes: %s ends at x=%.0f y=%.0f (%.2f m from the end asked for; %d of its %d points dropped)"),
					*Name, Cut.X, Cut.Y, BestDistance / 100.0, Before - Line.Num() + 1, Before);
			}
		}

		// A road that runs through a thing (Gate Street through the court's fountain, agents/reports/HIGHCROWN.md): the
		// routes leave its line before the thing, pass it on either side and join the line again. The last row of a road wins.
		const FBSAIRoadRound* Round = nullptr;
		for (const FBSAIRoadRound& Row : UBSAIPlayerSettings::Get()->RoadRounds)
		{
			if (Row.Road == Name && Row.SideA.Num() > 0 && Row.SideB.Num() > 0)
			{
				Round = &Row;
			}
		}
		if (Round)
		{
			const FVector2D Along = (Round->Join - Round->Leave).GetSafeNormal();
			TArray<FVector> LeaveSide;
			TArray<FVector> JoinSide;
			double Height = Line.Num() > 0 ? Line[0].Z : 0.0;
			int32 Dropped = 0;
			for (const FVector& Point : Line)
			{
				if (FVector2D::Distance(FVector2D(Point), Round->Middle) < Round->Radius)
				{
					Height = Point.Z;
					++Dropped;
					continue;
				}
				(FVector2D::DotProduct(FVector2D(Point) - Round->Middle, Along) < 0.0 ? LeaveSide : JoinSide).Add(Point);
			}
			if (Dropped > 0 && LeaveSide.Num() > 0 && JoinSide.Num() > 0)
			{
				const FVector Leave(Round->Leave.X, Round->Leave.Y, Height);
				const FVector Join(Round->Join.X, Round->Join.Y, Height);
				// The line may run either way: each part ends, or begins, at its own end of the ways round.
				const bool bLeaveFirst = FVector2D::DotProduct(FVector2D(Line[0]) - Round->Middle, Along) < 0.0;
				if (bLeaveFirst) { LeaveSide.Add(Leave); JoinSide.Insert(Join, 0); }
				else { JoinSide.Add(Join); LeaveSide.Insert(Leave, 0); }
				const float HalfWidth = static_cast<float>(WidthMetres) * 50.f;
				Graph.AddPolyline(LeaveSide, RouteKind, HalfWidth, bRide, 300.f);
				Graph.AddPolyline(JoinSide, RouteKind, HalfWidth, bRide, 300.f);
				for (const TArray<FVector2D>* Side : { &Round->SideA, &Round->SideB })
				{
					TArray<FVector> Way;
					Way.Add(Leave);
					for (const FVector2D& Point : *Side)
					{
						Way.Add(FVector(Point.X, Point.Y, Height));
					}
					Way.Add(Join);
					Graph.AddPolyline(Way, RouteKind, Round->HalfWidth, bRide, 150.f);
					RoutePoints.Append(Way);
				}
				RoutePoints.Append(LeaveSide);
				RoutePoints.Append(JoinSide);
				++Roads;
				UE_LOG(LogBrokenSky, Display, TEXT("AI routes: %s passes x=%.0f y=%.0f on either side (%d of its points within %.0f m of it dropped, two ways round of %d and %d points)"),
					*Name, Round->Middle.X, Round->Middle.Y, Dropped, Round->Radius / 100.f, Round->SideA.Num(), Round->SideB.Num());
				continue;
			}
		}
		Graph.AddPolyline(Line, RouteKind, static_cast<float>(WidthMetres) * 50.f, bRide, 300.f);
		RoutePoints.Append(Line);
		++Roads;
	}

	// The stretches of a road that lie on one of its own bridges are bridge: a far body's ground there is the deck
	// (UBSAIPlayerSubsystem::RoadRunsAt). Until 2 Dec 2026 only a spline that was a bridge as a whole counted (the Falls
	// Bridge), and whether a far rider rode over the stream bridge's deck or under it hung on whether a step led from
	// its end down to the land to keep riders on the approach to the bridge above ground.
	int32 BridgeStretches = 0;
	{
		for (FBSRouteEdge& Edge : Graph.Edges)
		{
			// (Only a road's own stretches: a path that passes beside or under the bridge is none of it.)
			if (Edge.Kind != EBSRouteKind::Road || !Graph.Nodes.IsValidIndex(Edge.A) || !Graph.Nodes.IsValidIndex(Edge.B))
			{
				continue;
			}
			const FVector Middle = (Graph.Nodes[Edge.A].Pos + Graph.Nodes[Edge.B].Pos) * 0.5;
			for (const TPair<FVector2D, float>& Span : Bridged)
			{
				if (FVector2D::Distance(FVector2D(Middle.X, Middle.Y), Span.Key) <= Span.Value * 0.5f + Edge.Length * 0.5f)
				{
					Edge.Kind = EBSRouteKind::Bridge;
					Edge.bOnRoadsBridge = true;
					++BridgeStretches;
					break;
				}
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("AI routes: %d stretches of roads lie on the roads' own %d bridges and are bridge"), BridgeStretches, Bridged.Num());

	if (Roads == 0)
	{
		OutError = FString::Printf(TEXT("%s has no road, path or bridge among its splines"), *ZonePlanPath);
		return false;
	}

	FString PlacesError;
	const FJsonPtr Design = FPaths::FileExists(PlacesPath) ? LoadJsonObject(PlacesPath, PlacesError) : nullptr;
	int32 NamedSpots = 0;
	int32 StandIns = 0;
	int32 DesignRoads = 0;

	if (Design.IsValid())
	{
		// Lanes the design proposes that the zone plan does not have yet (the settings name which are walked).
		const TSharedPtr<FJsonObject>* DesignRoadsObject = nullptr;
		const TSharedPtr<FJsonObject>* Proposals = nullptr;
		if (Design->TryGetObjectField(TEXT("roads"), DesignRoadsObject) && (*DesignRoadsObject)->TryGetObjectField(TEXT("proposals"), Proposals))
		{
			for (const FString& RoadName : Settings->DesignRoads)
			{
				const TSharedPtr<FJsonObject>* Proposal = nullptr;
				TArray<FVector2D> Pixels;
				if (!(*Proposals)->TryGetObjectField(RoadName, Proposal) || !ReadPoints2D(*Proposal, TEXT("px"), Pixels))
				{
					continue;
				}
				TArray<FVector2D> Control;
				for (const FVector2D& Pixel : Pixels)
				{
					Control.Add(PixelToWorld(Pixel));
				}
				TArray<FVector2D> Dense;
				CatmullRom(Control, Dense);
				TArray<FVector2D> Even;
				Resample(Dense, 500.f, Even);
				TArray<FVector> Line;
				for (const FVector2D& Point : Even)
				{
					double Distance;
					double Height;
					NearestRoutePoint(RoutePoints, FVector(Point.X, Point.Y, 0.0), Distance, Height);
					Line.Add(FVector(Point.X, Point.Y, Height));
				}
				Graph.AddPolyline(Line, EBSRouteKind::Path, 150.f, false, 300.f);
				RoutePoints.Append(Line);
				++DesignRoads;
			}
		}

		// The design's places: reached by a route, or by a straight link from the nearest one, or not yet.
		struct FUnreached
		{
			FName Id;
			FName Region;
			bool bField = false;
			FVector Centre = FVector::ZeroVector;
		};
		TArray<FUnreached> Unreached;
		TArray<TPair<int32, FJsonPtr>> Kept;
		ForEachEntry(Design->TryGetField(TEXT("places")), [&](const FString& Id, const FJsonPtr& Object)
		{
			FString OwnId = Id;
			Object->TryGetStringField(TEXT("id"), OwnId);
			const FName PlaceId = LowerName(OwnId);
			FVector Centre = FVector::ZeroVector;
			bool bHasZ = false;
			if (!ReadPoint(Object->TryGetField(TEXT("cm")), Centre, bHasZ) || Graph.FindPlaceIndex(PlaceId) != INDEX_NONE)
			{
				return;
			}
			FString Word;
			FVector FromPlan;
			bool bPlanZ = false;
			if (Object->TryGetStringField(TEXT("plan_ref"), Word) && ResolvePlanRef(Plan, Word, FromPlan, bPlanZ))
			{
				Centre = FromPlan;   // where a place has plan_ref, the zone plan's own point wins
				bHasZ = bPlanZ;
			}
			double RouteDistance;
			double RouteZ;
			NearestRoutePoint(RoutePoints, Centre, RouteDistance, RouteZ);
			const double Rise = bHasZ ? FMath::Abs(Centre.Z - RouteZ) : 0.0;
			if (!bHasZ)
			{
				Centre.Z = RouteZ;
			}
			double Number = 0.0;
			const float Radius = Object->TryGetNumberField(TEXT("radius_cm"), Number) ? static_cast<float>(Number) : 700.f;
			FString Name;
			FString Region;
			FString Kind;
			Object->TryGetStringField(TEXT("name"), Name);
			Object->TryGetStringField(TEXT("region"), Region);
			Object->TryGetStringField(TEXT("kind"), Kind);
			const FName KindName = LowerName(Kind);
			const bool bOpen = !IsClosedKind(KindName);

			const int32 Index = Graph.AddPlace(PlaceId, Name.IsEmpty() ? DisplayNameFromId(PlaceId) : Name, Centre, Radius, bOpen);
			Graph.Places[Index].Kind = KindName;
			Graph.Places[Index].Region = LowerName(Region);
			bool bReached;
			if (!bOpen)
			{
				const int32 Node = Graph.NearestNode(Centre, FMath::Max(Radius, 300.f));
				bReached = Node != INDEX_NONE && Graph.Nodes[Node].Edges.Num() > 0;
				if (bReached)
				{
					Graph.Places[Index].Node = Node;
				}
			}
			else
			{
				// Not up a wall: a place much higher or lower than the route beside it is not walked to in a straight line.
				const bool bSteep = bHasZ && RouteDistance > 500.0 && Rise > 0.5 * RouteDistance;
				// Nor past a road's end (light-008, build 3.4: the spire behind the shut stair gate was linked to Gate
				// Street's cut end, and a hero who lived there walked that link into the bars): a place whose nearest way is a
				// road's end, and lies off that way, is not reached; a neighbour stands in. "Its nearest way is a road's end": the
				// nearest point of the ways is a node at the end of its stretch (the place lies past that stretch's end, not
				// beside it), and that node is a road's cut end; "off": more than 3 m past it (whatever the place's radius).
				bool bPastEnd = false;
				int32 NearEdge = INDEX_NONE;
				FVector NearAt = FVector::ZeroVector;
				float NearDistance = 0.f;
				if (Graph.NearestEdge(Centre, Settings->PlaceLinkDistance, NearEdge, NearAt, NearDistance) && NearDistance > 300.f)
				{
					const FBSRouteEdge& Near = Graph.Edges[NearEdge];
					for (const int32 EndNode : {Near.A, Near.B})
					{
						const FVector& EndAt = Graph.Nodes[EndNode].Pos;
						const FVector& FromAt = Graph.Nodes[EndNode == Near.A ? Near.B : Near.A].Pos;
						const FVector2D Outward = FVector2D(EndAt - FromAt).GetSafeNormal();
						if (FVector2D::Distance(FVector2D(NearAt), FVector2D(EndAt)) > 1.0 || FVector2D::DotProduct(FVector2D(Centre - EndAt), Outward) <= 0.0)
						{
							continue;
						}
						for (const FBSAIRoadEnd& End : Settings->RoadEnds)
						{
							bPastEnd = bPastEnd || FVector2D::Distance(FVector2D(EndAt), End.At) < 300.0;
						}
					}
				}
				bReached = !bSteep && !bPastEnd && Graph.LinkPlace(Index, Settings->PlaceLinkDistance, Settings->CliffMargin + 100.f);
			}
			if (bReached)
			{
				Kept.Add(TPair<int32, FJsonPtr>(Index, Object));
			}
			else
			{
				Graph.Places.Pop();
				FUnreached Missing;
				Missing.Id = PlaceId;
				Missing.Region = LowerName(Region);
				Missing.bField = IsFieldKind(KindName);
				Missing.Centre = Centre;
				Unreached.Add(Missing);
			}
		});

		for (const TPair<int32, FJsonPtr>& Pair : Kept)
		{
			AddPlaceSpots(Graph, Pair.Key, Pair.Value, Random, NamedSpots);
		}

		// A stand-in for every place nothing reaches yet: the nearest reached place of its region, of its own sort if there is one.
		FString MissingNames;
		for (const FUnreached& Missing : Unreached)
		{
			int32 Best = INDEX_NONE;
			double BestScore = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index < Graph.Places.Num(); ++Index)
			{
				const FBSRoutePlace& Place = Graph.Places[Index];
				double Score = FVector::Dist2D(Place.Centre, Missing.Centre);
				if (Place.Region != Missing.Region) { Score += 1.e7; }
				if (IsFieldKind(Place.Kind) != Missing.bField) { Score += 1.e5; }
				if (!Place.bOpen) { Score += 5.e4; }
				if (Score < BestScore)
				{
					BestScore = Score;
					Best = Index;
				}
			}
			if (Best != INDEX_NONE)
			{
				Graph.AddPlaceAlias(Missing.Id, Best);
				MissingNames += FString::Printf(TEXT("%s>%s "), *Missing.Id.ToString(), *Graph.Places[Best].Id.ToString());
				++StandIns;
			}
		}
		if (StandIns > 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("AI routes: no route reaches these places yet, so a neighbour stands in: %s"), *MissingNames);
		}
	}
	else
	{
		// No design file: the zone plan's own places that a route reaches (within 80 m and not a steep climb away).
		const TSharedPtr<FJsonObject>* PlanPlaces = nullptr;
		if (Plan->TryGetObjectField(TEXT("places"), PlanPlaces))
		{
			for (const auto& Pair : (*PlanPlaces)->Values)
			{
				if (!Pair.Value.IsValid() || Pair.Value->Type != EJson::Object)
				{
					continue;
				}
				const FJsonPtr Place = Pair.Value->AsObject();
				FVector Centre;
				bool bHasZ;
				if (!ReadPoint(Place->TryGetField(TEXT("cm")), Centre, bHasZ))
				{
					continue;
				}
				double Height = 0.0;
				if (Place->TryGetNumberField(TEXT("h_m"), Height))
				{
					Centre.Z = Height * 100.0;
				}
				double RouteDistance;
				double RouteZ;
				NearestRoutePoint(RoutePoints, Centre, RouteDistance, RouteZ);
				if (RouteDistance > 8000.0 || (RouteDistance > 500.0 && FMath::Abs(RouteZ - Centre.Z) > 0.5 * RouteDistance))
				{
					continue;
				}
				double FlatRadius = 0.0;
				const float Radius = Place->TryGetNumberField(TEXT("flat_radius_m"), FlatRadius) ? static_cast<float>(FlatRadius) * 100.f : 700.f;
				const FName PlaceId = LowerName(FString(*Pair.Key));
				const int32 Index = Graph.AddPlace(PlaceId, DisplayNameFromId(PlaceId), Centre, Radius);
				Graph.LinkPlace(Index, 8500.f, Settings->CliffMargin + 100.f);
				AddPlaceSpots(Graph, Index, nullptr, Random, NamedSpots);
			}
		}
	}

	const int32 ClosedSpots = Graph.CloseUnsafeSpots(Settings->CliffMargin + 30.f);
	Graph.Finish(8500.f, 120.f);
	UE_LOG(LogBrokenSky, Display, TEXT("AI routes: zone plan %s, terrain data %s, design places %s (%d of its lanes walked, %d named spots laid out, %d places stand in, %d spots closed beyond a cliff edge), glide path %d points"),
		*FPaths::GetCleanFilename(ZonePlanPath), Built.IsValid() ? TEXT("read") : TEXT("not there"), Design.IsValid() ? TEXT("read") : TEXT("not there"),
		DesignRoads, NamedSpots, StandIns, ClosedSpots, Graph.GlidePath.Num());
	return true;
}
