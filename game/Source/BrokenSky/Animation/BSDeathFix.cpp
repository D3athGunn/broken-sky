#include "BSDeathFix.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FQuat FBSDeathFixBone::TurnAt(float Time) const
{
	const int32 Count = FMath::Min(Seconds.Num(), Turns.Num());
	if (Count == 0)
	{
		return FQuat::Identity;
	}
	if (Time <= Seconds[0])
	{
		return FQuat(Turns[0]);
	}
	for (int32 Index = 1; Index < Count; ++Index)
	{
		if (Time <= Seconds[Index])
		{
			const float X = FMath::Clamp((Time - Seconds[Index - 1]) / FMath::Max(Seconds[Index] - Seconds[Index - 1], 1e-6f), 0.f, 1.f);
			return FQuat::Slerp(FQuat(Turns[Index - 1]), FQuat(Turns[Index]), X).GetNormalized();
		}
	}
	return FQuat(Turns[Count - 1]);
}

float FBSDeathFixSet::LiftAt(float Time) const
{
	const int32 Count = FMath::Min(LiftSeconds.Num(), LiftCm.Num());
	if (Count == 0)
	{
		return 0.f;
	}
	if (Time <= LiftSeconds[0])
	{
		return LiftCm[0];
	}
	for (int32 Index = 1; Index < Count; ++Index)
	{
		if (Time <= LiftSeconds[Index])
		{
			const float X = FMath::Clamp((Time - LiftSeconds[Index - 1]) / FMath::Max(LiftSeconds[Index] - LiftSeconds[Index - 1], 1e-6f), 0.f, 1.f);
			return FMath::Lerp(LiftCm[Index - 1], LiftCm[Index], X * X * (3.f - 2.f * X));
		}
	}
	return LiftCm[Count - 1];
}

namespace
{
	FString RaceKey(FName Race)
	{
		// "War Pig", "warpig", "Light Elf" and "light_elf" are taken alike (as BSCombatData takes a race)
		return Race.IsNone() ? FString() : Race.ToString().ToLower().Replace(TEXT("_"), TEXT("")).Replace(TEXT(" "), TEXT(""));
	}

	TArray<FBSDeathFixSet> Load()
	{
		TArray<FBSDeathFixSet> Out;
		const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/death_fix.json"));
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("DeathFix: %s is missing or is not JSON: every hero's arms fall as the shared death clip has them"), *File);
			return Out;
		}
		const TArray<TSharedPtr<FJsonValue>>* Sets = nullptr;
		if (!Root->TryGetArrayField(TEXT("sets"), Sets))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("DeathFix: %s has no \"sets\""), *File);
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Sets)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object))
			{
				continue;
			}
			FBSDeathFixSet Set;
			FString Word;
			Set.Name = (*Object)->TryGetStringField(TEXT("name"), Word) ? FName(*Word) : NAME_None;
			// a set whose part is not named, or whose keys are not numbers in rising time, is left out and said (death_fix.py
			// --check finds it before the game does)
			bool bSound = true;
			if (!(*Object)->TryGetStringField(TEXT("side"), Word))
			{
				bSound = false;
			}
			else if (Word.Equals(TEXT("Left"), ESearchCase::IgnoreCase))
			{
				Set.Part = EBSDeathFixPart::Left;
			}
			else if (Word.Equals(TEXT("Right"), ESearchCase::IgnoreCase))
			{
				Set.Part = EBSDeathFixPart::Right;
			}
			else if (Word.Equals(TEXT("Body"), ESearchCase::IgnoreCase))
			{
				Set.Part = EBSDeathFixPart::Body;
			}
			else
			{
				bSound = false;
			}
			auto Numbers = [](const TArray<TSharedPtr<FJsonValue>>& Key, int32 Count)
			{
				for (int32 Index = 0; Index < Count; ++Index)
				{
					if (!Key[Index].IsValid() || Key[Index]->Type != EJson::Number)
					{
						return false;
					}
				}
				return true;
			};
			Set.Socket = (*Object)->TryGetStringField(TEXT("socket"), Word) ? FName(*Word) : NAME_None;
			Set.Race = (*Object)->TryGetStringField(TEXT("race"), Word) ? FName(*Word) : NAME_None;
			bool bFemale = false;
			Set.Female = (*Object)->TryGetBoolField(TEXT("female"), bFemale) ? (bFemale ? 1 : 0) : -1;
			const TSharedPtr<FJsonObject>* Bones = nullptr;
			if ((*Object)->TryGetObjectField(TEXT("bones"), Bones))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*Bones)->Values)
				{
					FBSDeathFixBone Bone;
					Bone.Bone = FName(*Pair.Key);
					const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
					if (!Pair.Value.IsValid() || !Pair.Value->TryGetArray(Keys))
					{
						continue;
					}
					for (const TSharedPtr<FJsonValue>& KeyValue : *Keys)
					{
						const TArray<TSharedPtr<FJsonValue>>* Key = nullptr;
						if (KeyValue.IsValid() && KeyValue->TryGetArray(Key) && Key->Num() >= 5 && Numbers(*Key, 5)
							&& (Bone.Seconds.Num() == 0 || (*Key)[0]->AsNumber() > Bone.Seconds.Last()))
						{
							Bone.Seconds.Add((*Key)[0]->AsNumber());
							Bone.Turns.Add(FQuat4f((*Key)[1]->AsNumber(), (*Key)[2]->AsNumber(), (*Key)[3]->AsNumber(), (*Key)[4]->AsNumber()).GetNormalized());
						}
						else
						{
							bSound = false;
						}
					}
					if (Bone.Seconds.Num())
					{
						Set.Bones.Add(MoveTemp(Bone));
					}
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* Lift = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("lift_cm"), Lift))
			{
				for (const TSharedPtr<FJsonValue>& KeyValue : *Lift)
				{
					const TArray<TSharedPtr<FJsonValue>>* Key = nullptr;
					if (KeyValue.IsValid() && KeyValue->TryGetArray(Key) && Key->Num() >= 2 && Numbers(*Key, 2)
						&& (Set.LiftSeconds.Num() == 0 || (*Key)[0]->AsNumber() > Set.LiftSeconds.Last()))
					{
						Set.LiftSeconds.Add((*Key)[0]->AsNumber());
						Set.LiftCm.Add((*Key)[1]->AsNumber());
					}
					else
					{
						bSound = false;
					}
				}
			}
			if (!bSound)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("DeathFix: the set \"%s\" in %s is left out: its part is not Left, Right or Body, or a key is not numbers in rising time"), *Set.Name.ToString(), *File);
			}
			else if (!Set.Name.IsNone() && (Set.Bones.Num() || Set.LiftSeconds.Num()))
			{
				Out.Add(MoveTemp(Set));
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("DeathFix: %d sets from %s"), Out.Num(), *File);
		return Out;
	}
}

const TArray<FBSDeathFixSet>& BSDeathFix::Sets()
{
	static const TArray<FBSDeathFixSet> Loaded = Load();
	return Loaded;
}

const FBSDeathFixSet* BSDeathFix::Find(EBSDeathFixPart Part, FName Race, bool bFemale, const TArray<FName>& Drawn)
{
	const FString Hero = RaceKey(Race);
	for (const FBSDeathFixSet& Set : Sets())
	{
		if (Set.Part != Part || (!Set.Race.IsNone() && RaceKey(Set.Race) != Hero) || (Set.Female >= 0 && (Set.Female == 1) != bFemale))
		{
			continue;
		}
		if (Set.Socket.IsNone() || Drawn.Contains(Set.Socket))
		{
			return &Set;
		}
	}
	return nullptr;
}
