// The hands' work, its data (AN, lane light, 14 Dec 2026): Content/BrokenSky/Data/hand_work.json, read once a run.
// Part of UBSHandWorkSubsystem (BSHandWork.h).

#include "BSHandWork.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace BSHandWorkRead
{
	struct FData
	{
		TMap<FName, FBSHandClip> Clips;
		TMap<FName, FBSHandRow> Rows;
	};

	using FObject = TSharedPtr<FJsonObject>;
	using FValues = TArray<TSharedPtr<FJsonValue>>;

	/** The numbers of a list; false if there is no such field or it has fewer than Least. */
	bool Numbers(const FObject& From, const TCHAR* Field, int32 Least, TArray<double>& Out)
	{
		const FValues* Values = nullptr;
		Out.Reset();
		if (!From->TryGetArrayField(Field, Values))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			double Number = 0.0;
			if (!Value.IsValid() || !Value->TryGetNumber(Number))
			{
				return false;
			}
			Out.Add(Number);
		}
		return Out.Num() >= Least;
	}

	/** The same for a list of such lists. */
	void Lists(const FObject& From, const TCHAR* Field, int32 Least, TArray<TArray<double>>& Out)
	{
		const FValues* Values = nullptr;
		Out.Reset();
		if (!From->TryGetArrayField(Field, Values))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const FValues* Inner = nullptr;
			TArray<double> Numbers;
			if (Value.IsValid() && Value->TryGetArray(Inner))
			{
				for (const TSharedPtr<FJsonValue>& Each : *Inner)
				{
					double Number = 0.0;
					if (Each.IsValid() && Each->TryGetNumber(Number))
					{
						Numbers.Add(Number);
					}
				}
			}
			if (Numbers.Num() >= Least)
			{
				Out.Add(MoveTemp(Numbers));
			}
		}
	}

	void ReadClips(const FObject& From, FData& Out)
	{
		for (const auto& Pair : From->Values)
		{
			const FObject* Row = nullptr;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Row))
			{
				continue;
			}
			FBSHandClip Clip;
			Clip.Clip = FName(*FString(Pair.Key));
			int32 Hands = 0;
			TArray<double> At;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				if (Numbers(*Row, Side == 0 ? TEXT("left") : TEXT("right"), 3, At))
				{
					Clip.bHand[Side] = true;
					Clip.At[Side] = FVector(At[0], At[1], At[2]);
					Clip.Middle += Clip.At[Side];
					++Hands;
				}
			}
			if (Hands == 0)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Hands: the clip %s brings no hand anywhere: left out"), *Clip.Clip.ToString());
				continue;
			}
			Clip.Middle /= Hands;
			Clip.Half = Hands == 2 ? 0.5 * (Clip.At[1].Y - Clip.At[0].Y) : 0.0;
			Out.Clips.Add(Clip.Clip, Clip);
		}
	}

	void ReadRows(const FObject& From, FData& Out)
	{
		for (const auto& Pair : From->Values)
		{
			const FObject* Found = nullptr;
			FString Word;
			if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Found) || !(*Found)->TryGetStringField(TEXT("clip"), Word))
			{
				continue;
			}
			const FObject& Json = *Found;
			FBSHandRow Row;
			Row.Id = FName(*FString(Pair.Key));
			Row.Clip = FName(*Word);
			if (!Out.Clips.Contains(Row.Clip))
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Hands: the row %s asks for the clip %s, which hand_work.json does not have"), *Row.Id.ToString(), *Word);
				continue;
			}
			Json->TryGetNumberField(TEXT("up"), Row.Up);
			Json->TryGetNumberField(TEXT("edge"), Row.Edge);
			Json->TryGetNumberField(TEXT("half"), Row.Half);
			Json->TryGetBoolField(TEXT("trace"), Row.bTrace);
			Json->TryGetBoolField(TEXT("stay"), Row.bStay);
			TArray<double> Two;
			if (Numbers(Json, TEXT("own"), 2, Two))
			{
				Row.bOwn = true;
				Row.OwnLow = Two[0];
				Row.OwnHigh = FMath::Max(Two[0], Two[1]);
			}
			if (Numbers(Json, TEXT("box"), 2, Two))
			{
				Row.Box = FVector2D(Two[0], Two[1]);
			}
			TArray<TArray<double>> Many;
			Lists(Json, TEXT("points"), 3, Many);
			for (const TArray<double>& Each : Many)
			{
				Row.Points.Add(FVector4d(Each[0], Each[1], Each[2], Each.IsValidIndex(3) ? Each[3] : 0.0));
			}
			Lists(Json, TEXT("line"), 2, Many);
			for (const TArray<double>& Each : Many)
			{
				Row.Line.Add(FVector2D(Each[0], Each[1]));
			}
			const FValues* Names = nullptr;
			if (Json->TryGetArrayField(TEXT("bones"), Names))
			{
				for (const TSharedPtr<FJsonValue>& Name : *Names)
				{
					FString Bone;
					if (Name.IsValid() && Name->TryGetString(Bone))
					{
						Row.Bones.Add(FName(*Bone));
					}
				}
			}
			Out.Rows.Add(Row.Id, Row);
		}
	}

	const FData& Get()
	{
		static const FData Read = []()
		{
			FData Out;
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/hand_work.json")));
			FString Text;
			FObject Root;
			const FObject* Clips = nullptr;
			const FObject* Rows = nullptr;
			if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<TCHAR>::Create(Text), Root) || !Root.IsValid()
				|| !Root->TryGetObjectField(TEXT("clips"), Clips) || !Root->TryGetObjectField(TEXT("rows"), Rows))
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Hands: nothing read from %s: the hero uses things without a clip"), *Path);
				return Out;
			}
			ReadClips(*Clips, Out);
			ReadRows(*Rows, Out);
			UE_LOG(LogBrokenSky, Display, TEXT("Hands: %d clips for %d kinds of things read"), Out.Clips.Num(), Out.Rows.Num());
			return Out;
		}();
		return Read;
	}
}

const FBSHandRow* UBSHandWorkSubsystem::FindRow(FName Row)
{
	return BSHandWorkRead::Get().Rows.Find(Row);
}

const FBSHandClip* UBSHandWorkSubsystem::FindClip(FName Clip)
{
	return BSHandWorkRead::Get().Clips.Find(Clip);
}

const TMap<FName, FBSHandRow>& UBSHandWorkSubsystem::GetRows()
{
	return BSHandWorkRead::Get().Rows;
}
