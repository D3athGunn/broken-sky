#include "BSAudioData.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** "/Game/Folder/SW_Name" as the engine wants it: "/Game/Folder/SW_Name.SW_Name". Empty stays empty. */
	FSoftObjectPath ToAssetPath(const FString& PackagePath)
	{
		if (PackagePath.IsEmpty())
		{
			return FSoftObjectPath();
		}
		if (PackagePath.Contains(TEXT(".")))
		{
			return FSoftObjectPath(PackagePath);
		}
		FString Name;
		if (!PackagePath.Split(TEXT("/"), nullptr, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd))
		{
			Name = PackagePath;
		}
		return FSoftObjectPath(PackagePath + TEXT(".") + Name);
	}

	bool ReadJsonFile(const FString& File, TSharedPtr<FJsonObject>& OutRoot, FString& OutProblem)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *File))
		{
			OutProblem = FString::Printf(TEXT("cannot read %s"), *File);
			return false;
		}
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, OutRoot) || !OutRoot.IsValid())
		{
			OutProblem = FString::Printf(TEXT("%s is not valid JSON: %s"), *File, *Reader->GetErrorMessage());
			return false;
		}
		return true;
	}

	FString StringOf(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		if (Object.IsValid())
		{
			Object->TryGetStringField(Field, Value);
		}
		return Value;
	}

	float DistanceToSegmentSquared(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Along = B - A;
		const double LengthSquared = Along.SizeSquared();
		const double T = LengthSquared > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / LengthSquared, 0.0, 1.0) : 0.0;
		return static_cast<float>(FVector2D::DistSquared(Point, A + Along * T));
	}
}

bool FBSAudioRegion::Contains(const FVector2D& Point) const
{
	const int32 Count = Polygon.Num();
	if (Count < 3 || !Bounds.ExpandBy(Grow).IsInside(Point))
	{
		return false;
	}
	// Even-odd rule: a ray to the east crosses the outline an odd number of times from inside.
	bool bInside = false;
	for (int32 Index = 0, Last = Count - 1; Index < Count; Last = Index++)
	{
		const FVector2D& A = Polygon[Index];
		const FVector2D& B = Polygon[Last];
		if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
		{
			bInside = !bInside;
		}
	}
	if (bInside || Grow <= 0.f)
	{
		return bInside;
	}
	const float GrowSquared = Grow * Grow;
	for (int32 Index = 0, Last = Count - 1; Index < Count; Last = Index++)
	{
		if (DistanceToSegmentSquared(Point, Polygon[Last], Polygon[Index]) <= GrowSquared)
		{
			return true;
		}
	}
	return false;
}

bool FBSAudioPlace::Contains(const FVector2D& Point) const
{
	for (const FBSAudioRegion& Region : Regions)
	{
		if (Region.Contains(Point))
		{
			return true;
		}
	}
	return false;
}

FVector FBSAudioEmitter::Nearest(const FVector& From) const
{
	if (Points.Num() == 0)
	{
		return From;
	}
	if (Points.Num() == 1)
	{
		return Points[0];
	}
	FVector Best = Points[0];
	double BestSquared = TNumericLimits<double>::Max();
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const FVector Candidate = FMath::ClosestPointOnSegment(From, Points[Index - 1], Points[Index]);
		const double Squared = FVector::DistSquared(From, Candidate);
		if (Squared < BestSquared)
		{
			BestSquared = Squared;
			Best = Candidate;
		}
	}
	return Best;
}

const FBSAudioPlace* FBSAudioData::FindPlace(FName Id) const
{
	return Places.FindByPredicate([Id](const FBSAudioPlace& Place) { return Place.Id == Id; });
}

const FBSAudioPlace* FBSAudioData::PlaceAt(const FVector2D& Point) const
{
	for (const FBSAudioPlace& Place : Places)
	{
		if (Place.Contains(Point))
		{
			return &Place;
		}
	}
	return FindPlace(DefaultPlace);
}

bool FBSAudioData::Load(const FString& AudioFile, const FString& MountClipsFile, FString& OutProblem, TArray<FString>& OutWarnings)
{
	Events.Reset();
	Places.Reset();
	Emitters.Reset();
	Mounts.Reset();

	TSharedPtr<FJsonObject> Root;
	if (!ReadJsonFile(AudioFile, Root, OutProblem))
	{
		return false;
	}
	Status = StringOf(Root, TEXT("status"));
	Written = StringOf(Root, TEXT("written"));
	DefaultPlace = FName(*StringOf(Root, TEXT("default_place")));

	// ---- events ----
	const TSharedPtr<FJsonObject>* EventsObject = nullptr;
	if (Root->TryGetObjectField(TEXT("events"), EventsObject))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*EventsObject)->Values)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Object))
			{
				continue;
			}
			FBSAudioEventDef Event;
			Event.Id = FName(*Pair.Key);
			Event.Sound = ToAssetPath(StringOf(*Object, TEXT("sound")));
			Event.FallbackSurface = FName(*StringOf(*Object, TEXT("fallback_surface")));
			double Number = 1.0;
			if ((*Object)->TryGetNumberField(TEXT("volume"), Number))
			{
				Event.Volume = static_cast<float>(Number);
			}
			(*Object)->TryGetBoolField(TEXT("weak"), Event.bWeak);
			const TArray<TSharedPtr<FJsonValue>>* Pitch = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("pitch"), Pitch) && Pitch->Num() == 2)
			{
				Event.PitchMin = static_cast<float>((*Pitch)[0]->AsNumber());
				Event.PitchMax = static_cast<float>((*Pitch)[1]->AsNumber());
			}
			const TSharedPtr<FJsonObject>* BySurface = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("by_surface"), BySurface))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Surface : (*BySurface)->Values)
				{
					const TSharedPtr<FJsonObject>* Gaits = nullptr;
					if (!Surface.Value.IsValid() || !Surface.Value->TryGetObject(Gaits))
					{
						continue;
					}
					for (const TPair<FString, TSharedPtr<FJsonValue>> Gait : (*Gaits)->Values)
					{
						FString Path;
						if (Gait.Value.IsValid() && Gait.Value->TryGetString(Path) && !Path.IsEmpty())
						{
							Event.Variants.Add(FName(*(Surface.Key + TEXT(".") + Gait.Key)), ToAssetPath(Path));
						}
					}
				}
			}
			const TSharedPtr<FJsonObject>* Aliases = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("surface_aliases"), Aliases))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Alias : (*Aliases)->Values)
				{
					FString Other;
					if (Alias.Value.IsValid() && Alias.Value->TryGetString(Other))
					{
						Event.SurfaceAliases.Add(FName(*Alias.Key), FName(*Other));
					}
				}
			}
			Event.Also = FName(*StringOf(*Object, TEXT("also")));
			const TSharedPtr<FJsonObject>* Limit = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("limit"), Limit) && !StringOf(*Limit, TEXT("kind")).IsEmpty())
			{
				Event.Kind = FName(*StringOf(*Limit, TEXT("kind")));
				if ((*Limit)->TryGetNumberField(TEXT("at_once"), Number))
				{
					Event.AtOnce = FMath::Max(0, static_cast<int32>(Number));
				}
				if ((*Limit)->TryGetNumberField(TEXT("start_gap_s"), Number))
				{
					Event.StartGap = FMath::Max(0.f, static_cast<float>(Number));
				}
			}
			if ((*Object)->TryGetNumberField(TEXT("lead_s"), Number))
			{
				Event.Lead = FMath::Max(0.f, static_cast<float>(Number));
			}
			(*Object)->TryGetBoolField(TEXT("loop"), Event.bLoop);
			if ((*Object)->TryGetNumberField(TEXT("fade_s"), Number))
			{
				Event.FadeSeconds = static_cast<float>(Number);
			}
			const TSharedPtr<FJsonObject>* BySpeed = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("by_speed"), BySpeed))
			{
				auto Pair2 = [BySpeed](const TCHAR* Field, float& A, float& B)
				{
					const TArray<TSharedPtr<FJsonValue>>* Two = nullptr;
					if ((*BySpeed)->TryGetArrayField(Field, Two) && Two->Num() == 2)
					{
						A = static_cast<float>((*Two)[0]->AsNumber());
						B = static_cast<float>((*Two)[1]->AsNumber());
					}
				};
				Pair2(TEXT("speed_cm_s"), Event.SpeedMin, Event.SpeedMax);
				Pair2(TEXT("volume"), Event.SpeedVolume.X, Event.SpeedVolume.Y);
				Pair2(TEXT("pitch"), Event.SpeedPitch.X, Event.SpeedPitch.Y);
			}
			if (Event.Sound.IsNull() && Event.Variants.Num() == 0)
			{
				OutWarnings.Add(FString::Printf(TEXT("event %s names no sound"), *Pair.Key));
			}
			Events.Add(Event.Id, MoveTemp(Event));
		}
	}

	// ---- whose blow and whose voice ----
	auto Words = [&Root](const TCHAR* Field, TMap<FName, FName>& Out)
	{
		Out.Reset();
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Root->TryGetObjectField(Field, Object))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Object)->Values)
			{
				FString Word;
				if (Pair.Value.IsValid() && Pair.Value->TryGetString(Word) && !Word.IsEmpty())
				{
					Out.Add(FName(*Pair.Key), FName(*Word));
				}
			}
		}
	};
	Words(TEXT("weapons"), Weapons);
	Words(TEXT("creature_voices"), CreatureVoices);
	Words(TEXT("state_sounds"), StateSounds);
	Words(TEXT("struck_by_class"), StruckByClass);
	Words(TEXT("struck_by_creature"), StruckByCreature);

	// ---- a skill's moments (sfx-001) ----
	SkillSounds.Reset();
	const TSharedPtr<FJsonObject>* SkillObject = nullptr;
	if (Root->TryGetObjectField(TEXT("skill_sounds"), SkillObject))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Skill : (*SkillObject)->Values)
		{
			const TSharedPtr<FJsonObject>* Moments = nullptr;
			if (!Skill.Value.IsValid() || !Skill.Value->TryGetObject(Moments))
			{
				continue;
			}
			TMap<FName, FName>& Out = SkillSounds.Add(FName(*Skill.Key));
			for (const TPair<FString, TSharedPtr<FJsonValue>> Moment : (*Moments)->Values)
			{
				FString Event;
				if (Moment.Value.IsValid() && Moment.Value->TryGetString(Event) && !Event.IsEmpty())
				{
					Out.Add(FName(*Moment.Key), FName(*Event));
				}
			}
		}
	}

	// ---- places ----
	const TArray<TSharedPtr<FJsonValue>>* PlaceList = nullptr;
	if (Root->TryGetArrayField(TEXT("places"), PlaceList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *PlaceList)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object))
			{
				continue;
			}
			FBSAudioPlace Place;
			Place.Id = FName(*StringOf(*Object, TEXT("id")));
			Place.Bed = ToAssetPath(StringOf(*Object, TEXT("bed")));
			Place.Music = ToAssetPath(StringOf(*Object, TEXT("music")));
			const TArray<TSharedPtr<FJsonValue>>* Regions = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("regions"), Regions))
			{
				for (const TSharedPtr<FJsonValue>& RegionValue : *Regions)
				{
					const TSharedPtr<FJsonObject>* RegionObject = nullptr;
					if (!RegionValue.IsValid() || !RegionValue->TryGetObject(RegionObject))
					{
						continue;
					}
					FBSAudioRegion Region;
					Region.Name = FName(*StringOf(*RegionObject, TEXT("name")));
					double Grow = 0.0;
					(*RegionObject)->TryGetNumberField(TEXT("grow_cm"), Grow);
					Region.Grow = static_cast<float>(Grow);
					const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
					if ((*RegionObject)->TryGetArrayField(TEXT("polygon_cm"), Points))
					{
						for (const TSharedPtr<FJsonValue>& PointValue : *Points)
						{
							const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
							if (PointValue.IsValid() && PointValue->TryGetArray(Pair) && Pair->Num() >= 2)
							{
								const FVector2D Point((*Pair)[0]->AsNumber(), (*Pair)[1]->AsNumber());
								Region.Polygon.Add(Point);
								Region.Bounds += Point;
							}
						}
					}
					if (Region.Polygon.Num() >= 3)
					{
						Place.Regions.Add(MoveTemp(Region));
					}
					else
					{
						OutWarnings.Add(FString::Printf(TEXT("place %s: region %s has no outline"), *Place.Id.ToString(), *Region.Name.ToString()));
					}
				}
			}
			Places.Add(MoveTemp(Place));
		}
	}
	if (!FindPlace(DefaultPlace))
	{
		OutWarnings.Add(FString::Printf(TEXT("default_place '%s' is not among the places"), *DefaultPlace.ToString()));
	}

	// ---- emitters ----
	const TArray<TSharedPtr<FJsonValue>>* EmitterList = nullptr;
	if (Root->TryGetArrayField(TEXT("emitters"), EmitterList))
	{
		for (const TSharedPtr<FJsonValue>& Value : *EmitterList)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object))
			{
				continue;
			}
			FBSAudioEmitter Emitter;
			Emitter.Id = FName(*StringOf(*Object, TEXT("id")));
			Emitter.Sound = ToAssetPath(StringOf(*Object, TEXT("sound")));
			double Number = 0.0;
			if ((*Object)->TryGetNumberField(TEXT("volume"), Number)) { Emitter.Volume = static_cast<float>(Number); }
			if ((*Object)->TryGetNumberField(TEXT("pitch"), Number)) { Emitter.Pitch = static_cast<float>(Number); }
			if ((*Object)->TryGetNumberField(TEXT("inner_cm"), Number)) { Emitter.Inner = static_cast<float>(Number); }
			if ((*Object)->TryGetNumberField(TEXT("falloff_cm"), Number)) { Emitter.Falloff = static_cast<float>(Number); }
			const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("points_cm"), Points))
			{
				for (const TSharedPtr<FJsonValue>& PointValue : *Points)
				{
					const TArray<TSharedPtr<FJsonValue>>* Triple = nullptr;
					if (PointValue.IsValid() && PointValue->TryGetArray(Triple) && Triple->Num() >= 3)
					{
						const FVector Point((*Triple)[0]->AsNumber(), (*Triple)[1]->AsNumber(), (*Triple)[2]->AsNumber());
						Emitter.Points.Add(Point);
						Emitter.Bounds += Point;
					}
				}
			}
			if (Emitter.Points.Num() == 0 || Emitter.Sound.IsNull())
			{
				OutWarnings.Add(FString::Printf(TEXT("emitter %s has no points or no sound"), *Emitter.Id.ToString()));
				continue;
			}
			Emitters.Add(MoveTemp(Emitter));
		}
	}

	// ---- the mounts' hoof-down times ----
	TSharedPtr<FJsonObject> ClipsRoot;
	FString ClipsProblem;
	if (!ReadJsonFile(MountClipsFile, ClipsRoot, ClipsProblem))
	{
		OutWarnings.Add(ClipsProblem + TEXT(": no hoof falls"));
		return true;
	}
	const TSharedPtr<FJsonObject>* MountsObject = nullptr;
	if (ClipsRoot->TryGetObjectField(TEXT("mounts"), MountsObject))
	{
		static const TCHAR* Legs[] = { TEXT("hoof_down_LF_s"), TEXT("hoof_down_RF_s"), TEXT("hoof_down_LH_s"), TEXT("hoof_down_RH_s") };
		for (const TPair<FString, TSharedPtr<FJsonValue>> MountPair : (*MountsObject)->Values)
		{
			const TSharedPtr<FJsonObject>* MountObject = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Clips = nullptr;
			if (!MountPair.Value.IsValid() || !MountPair.Value->TryGetObject(MountObject) || !(*MountObject)->TryGetArrayField(TEXT("clips"), Clips))
			{
				continue;
			}
			FBSMountHoofTimes Times;
			for (const TSharedPtr<FJsonValue>& ClipValue : *Clips)
			{
				const TSharedPtr<FJsonObject>* Clip = nullptr;
				const TSharedPtr<FJsonObject>* ClipTimes = nullptr;
				if (!ClipValue.IsValid() || !ClipValue->TryGetObject(Clip) || !(*Clip)->TryGetObjectField(TEXT("times"), ClipTimes))
				{
					continue;
				}
				const FString Name = StringOf(*Clip, TEXT("name"));
				double Seconds = 0.0;
				(*Clip)->TryGetNumberField(TEXT("seconds"), Seconds);
				if (Name == TEXT("JumpLand"))
				{
					double Hind = 0.0;
					double Touch = 0.0;
					(*ClipTimes)->TryGetNumberField(TEXT("touch_s"), Touch);
					if ((*ClipTimes)->TryGetNumberField(TEXT("hind_down_s"), Hind))
					{
						Times.LandHindDelay = static_cast<float>(FMath::Max(Hind - Touch, 0.0));
					}
					continue;
				}
				if (Name == TEXT("ChargeTell"))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>> Time : (*ClipTimes)->Values)
					{
						double At = 0.0;
						if (Time.Key.StartsWith(TEXT("paw_")) && Time.Value.IsValid() && Time.Value->TryGetNumber(At))
						{
							Times.TellPaws.Add(static_cast<float>(At));
						}
					}
					Times.TellPaws.Sort();
					continue;
				}
				bool bLoop = false;
				(*Clip)->TryGetBoolField(TEXT("loop"), bLoop);
				if (!bLoop || Seconds <= 0.0)
				{
					continue;
				}
				TArray<float> Phases;
				for (const TCHAR* Leg : Legs)
				{
					double Down = 0.0;
					if ((*ClipTimes)->TryGetNumberField(Leg, Down))
					{
						Phases.Add(static_cast<float>(FMath::Frac(Down / Seconds)));
					}
				}
				if (Phases.Num() == 4)
				{
					Times.GaitPhases.Add(FName(*Name), MoveTemp(Phases));
				}
			}
			Mounts.Add(FName(*MountPair.Key), MoveTemp(Times));
		}
	}
	return true;
}
