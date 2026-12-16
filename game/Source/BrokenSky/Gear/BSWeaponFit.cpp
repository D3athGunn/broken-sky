#include "BSWeaponFit.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace BSWeaponFit
{
	using FBodyFits = TMap<FName, FPlacement>;

	// Only on a change of gear, body or jacket. Keep one table per body actually seen.
	static FBodyFits ReadBody(FName Body)
	{
		const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/HeroCarry") / (Body.ToString() + TEXT(".json"));
		FBodyFits Rows;
		FString Text;
		TSharedPtr<FJsonObject> Object;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) || !Object)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("No measured carry for %s. Using the original sockets."), *Body.ToString());
			return Rows;
		}
		Rows.Reserve(Object->Values.Num());
		for (const auto& Pair : Object->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* Values;
			if (!Pair.Value->TryGetArray(Values) || Values->Num() != 11)
			{
				continue;
			}
			const auto& V = *Values;
			FQuat Q(V[3]->AsNumber(), V[4]->AsNumber(), V[5]->AsNumber(), V[6]->AsNumber());
			if (!Q.IsNormalized() || V[7]->AsNumber() <= 0.)
			{
				continue;
			}
			FPlacement& Row = Rows.Add(FName(*Pair.Key));
			Row.Place = FTransform(Q.GetNormalized(), FVector(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber()));
			Row.Scale = V[7]->AsNumber();
			Row.RunDelta = FVector(V[8]->AsNumber(), V[9]->AsNumber(), V[10]->AsNumber());
		}
		return Rows;
	}

	const FPlacement* Find(FName Body, FName Jacket, bool bCloak, FName Socket, FName Piece)
	{
		static const FName HipL(TEXT("Gear_HipL")), HipR(TEXT("Gear_HipR")), Shield(TEXT("Gear_BackShield"));
		static const FName Bow(TEXT("Gear_BackBow")), Quiver(TEXT("Gear_BackQuiver"));
		const bool bHip = Socket == HipL || Socket == HipR;
		if (Body.IsNone() || Piece.IsNone() || (!bHip && Socket != Shield && Socket != Bow && Socket != Quiver))
		{
			return nullptr;
		}
		static TMap<FName, FBodyFits> Tables;
		const FBodyFits* Rows = Tables.Find(Body);
		if (!Rows)
		{
			Rows = &Tables.Add(Body, ReadBody(Body));
		}
		const FString Key = (Jacket.IsNone() ? FString(TEXT("Bare")) : Jacket.ToString())
			+ (bCloak && !bHip ? TEXT("+/") : TEXT("/")) + Socket.ToString().RightChop(5) + TEXT("/") + Piece.ToString();
		return Rows->Find(FName(*Key));
	}
}
