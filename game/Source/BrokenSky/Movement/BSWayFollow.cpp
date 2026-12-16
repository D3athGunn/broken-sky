// light-009: a test's hand on the hero's facing along one of the zone's ways, for films of a ride up a winding way (the
// zigzag up the southern cliff). The keys' own steering cannot do it: the camera only looks (BSLook), and turns timed in
// advance depend on a speed the ground changes (D029: slower on a climb).
//
//   BSFollowWay <way> [look ahead cm = 600] [down]   each frame the facing turns, at the keys' own rate, to the point that
//                                              far along the way's built line from the point nearest the hero; BSDrive
//                                              moves him. "down": the line from its last point to its first
//   BSFollowWay off
//   BSFollowWayExpect [most cm off the line = 250]   an Error line unless the last follow came to the way's end and the
//                                              hero never was further than that from the line (a test of a whole way)
//
// The way's line is zone_data.json's paths.<way>.points_cm (the terrain's own points, every 5 m). The camera stays behind
// him. It stops by itself 2 m before the way's end (and ends the test's drive there: "BSDrive 0 0 0 0"), or when the hero
// is gone.

#include "BSHeroPawn.h"
#include "Algo/Reverse.h"
#include "BrokenSky.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	struct FBSWayFollow
	{
		TArray<FVector2D> Line;            // every 50 cm
		FString Way;
		float LookAhead = 600.f;
		int32 Last = INDEX_NONE;
		int32 First = INDEX_NONE;          // the nearest point when the follow began
		bool bReachedEnd = false;
		double MostOff = 0.0;              // the furthest the hero was from the line (cm)
		double Seconds = 0.0;
		TWeakObjectPtr<UWorld> World;
		FTSTicker::FDelegateHandle Tick;
	};
	FBSWayFollow GFollow;

	/** The way's built line from the game's zone data, resampled every 50 cm; empty when it is not there. */
	TArray<FVector2D> LoadWay(const FString& Way, FString& OutWhy)
	{
		TArray<FVector2D> Out;
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/zone_data.json"));
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			OutWhy = FString::Printf(TEXT("cannot read %s"), *Path);
			return Out;
		}
		const TSharedPtr<FJsonObject>* Paths = nullptr;
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		if (!Root->TryGetObjectField(TEXT("paths"), Paths) || !(*Paths)->TryGetObjectField(Way, Entry) || !(*Entry)->TryGetArrayField(TEXT("points_cm"), Points))
		{
			OutWhy = FString::Printf(TEXT("no way %s in %s"), *Way, *Path);
			return Out;
		}
		TArray<FVector2D> Coarse;
		for (const TSharedPtr<FJsonValue>& Item : *Points)
		{
			const TArray<TSharedPtr<FJsonValue>>* Xyz = nullptr;
			if (Item.IsValid() && Item->TryGetArray(Xyz) && Xyz->Num() >= 2)
			{
				Coarse.Add(FVector2D((*Xyz)[0]->AsNumber(), (*Xyz)[1]->AsNumber()));
			}
		}
		for (int32 Index = 0; Index + 1 < Coarse.Num(); ++Index)
		{
			const double Length = FVector2D::Distance(Coarse[Index], Coarse[Index + 1]);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / 50.0));
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Out.Add(FMath::Lerp(Coarse[Index], Coarse[Index + 1], static_cast<double>(Step) / Steps));
			}
		}
		if (Coarse.Num() > 0)
		{
			Out.Add(Coarse.Last());
		}
		return Out;
	}

	void StopFollow(const TCHAR* Why)
	{
		if (GFollow.Tick.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(GFollow.Tick);
			GFollow.Tick.Reset();
			UE_LOG(LogBrokenSky, Display, TEXT("BSFollowWay %s: stopped (%s)"), *GFollow.Way, Why);
		}
	}

	bool TickFollow(float DeltaTime)
	{
		UWorld* World = GFollow.World.Get();
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		IBSHeroPawn* Body = Cast<IBSHeroPawn>(Pawn);
		if (!Body || GFollow.Line.Num() < 2)
		{
			StopFollow(TEXT("no hero"));
			return false;
		}
		const FVector2D At(Pawn->GetActorLocation());
		// The nearest point: everywhere the first time, then near the last one (a way that doubles back passes close to itself).
		const int32 From = GFollow.Last == INDEX_NONE ? 0 : FMath::Max(0, GFollow.Last - 40);
		const int32 To = GFollow.Last == INDEX_NONE ? GFollow.Line.Num() - 1 : FMath::Min(GFollow.Line.Num() - 1, GFollow.Last + 200);
		int32 Best = From;
		double BestDistance = TNumericLimits<double>::Max();
		for (int32 Index = From; Index <= To; ++Index)
		{
			const double Distance = FVector2D::DistSquared(At, GFollow.Line[Index]);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = Index;
			}
		}
		GFollow.Last = Best;
		if (GFollow.First == INDEX_NONE)
		{
			GFollow.First = Best;
		}
		GFollow.Seconds += DeltaTime;
		// How far he is from the line: from the nearest of the two stretches at the nearest point.
		double Off = FMath::Sqrt(BestDistance);
		for (const int32 Other : {Best - 1, Best + 1})
		{
			if (GFollow.Line.IsValidIndex(Other))
			{
				Off = FMath::Min(Off, static_cast<double>(FMath::PointDistToSegment(FVector(At, 0.0), FVector(GFollow.Line[Best], 0.0), FVector(GFollow.Line[Other], 0.0))));
			}
		}
		GFollow.MostOff = FMath::Max(GFollow.MostOff, Off);
		// 2 m before the way's end (from the nearest point along the line, every 50 cm, or straight to the end), it stops;
		// the point aimed at never lies past the end.
		if ((GFollow.Line.Num() - 1 - Best) * 50 < 200 || FVector2D::Distance(At, GFollow.Line.Last()) < 200.0)
		{
			GFollow.bReachedEnd = true;
			UE_LOG(LogBrokenSky, Display, TEXT("BSFollowWay %s: at the way's end after %.1f s and %.0f m along it; the furthest from its line %.0f cm; the hero at x=%.0f y=%.0f z=%.0f"),
				*GFollow.Way, GFollow.Seconds, (Best - GFollow.First) * 0.5, GFollow.MostOff, Pawn->GetActorLocation().X, Pawn->GetActorLocation().Y, Pawn->GetActorLocation().Z);
			Controller->ConsoleCommand(TEXT("BSDrive 0 0 0 0"));
			StopFollow(TEXT("the way's end"));
			return false;
		}
		const int32 Ahead = FMath::Min(GFollow.Line.Num() - 1, Best + FMath::Max(1, FMath::RoundToInt(GFollow.LookAhead / 50.f)));
		const FVector2D To2D = GFollow.Line[Ahead] - At;
		const float Wanted = FMath::RadiansToDegrees(FMath::Atan2(To2D.Y, To2D.X));
		// The keys' rate (ABSPlayerController::KeyTurnRate, 190 degrees a second) times the body's share: a mount wheels.
		const float Facing = FMath::FixedTurn(Body->GetFacingYaw(), Wanted, 190.f * Body->GetTurnRateShare() * DeltaTime);
		Body->SetFacingYaw(Facing);
		FRotator Control = Controller->GetControlRotation();
		Control.Yaw = Facing;
		Controller->SetControlRotation(Control);
		return true;
	}

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	FAutoConsoleCommandWithWorldAndArgs GFollowWayCommand(TEXT("BSFollowWay"), TEXT("BSFollowWay <way> [look ahead cm = 600] | off: the hero's facing follows a zone way (a test's films)"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			StopFollow(TEXT("a new command"));
			if (Args.Num() < 1 || Args[0].Equals(TEXT("off"), ESearchCase::IgnoreCase))
			{
				return;
			}
			FString Why;
			GFollow.Line = LoadWay(Args[0], Why);
			GFollow.Way = Args[0];
			GFollow.LookAhead = Args.Num() > 1 ? FMath::Max(100.f, FCString::Atof(*Args[1])) : 600.f;
			if (Args.Num() > 2 && Args[2].Equals(TEXT("down"), ESearchCase::IgnoreCase))
			{
				Algo::Reverse(GFollow.Line);
				GFollow.Way += TEXT(" (down)");
			}
			GFollow.Last = INDEX_NONE;
			GFollow.First = INDEX_NONE;
			GFollow.bReachedEnd = false;
			GFollow.MostOff = 0.0;
			GFollow.Seconds = 0.0;
			GFollow.World = World;
			if (GFollow.Line.Num() < 2)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSFollowWay %s: %s"), *Args[0], *Why);
				return;
			}
			GFollow.Tick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickFollow));
			UE_LOG(LogBrokenSky, Display, TEXT("BSFollowWay %s: %d points, %.0f cm ahead"), *Args[0], GFollow.Line.Num(), GFollow.LookAhead);
		}));

	FAutoConsoleCommandWithWorldAndArgs GFollowWayExpectCommand(TEXT("BSFollowWayExpect"), TEXT("BSFollowWayExpect [most cm off the line = 250]: an Error line unless the last BSFollowWay came to the way's end on the line"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const double Most = Args.Num() > 0 ? FCString::Atod(*Args[0]) : 250.0;
			const bool bOk = GFollow.bReachedEnd && GFollow.MostOff <= Most;
			if (bOk)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSFollowWayExpect %s: yes, he came to the way's end in %.1f s; the furthest from its line %.0f cm (%.0f at most)"),
					*GFollow.Way, GFollow.Seconds, GFollow.MostOff, Most);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSFollowWayExpect %s: NO, %s after %.1f s; the furthest from its line %.0f cm (%.0f at most); the nearest point %d of %d"),
					*GFollow.Way, GFollow.bReachedEnd ? TEXT("he came to the way's end") : TEXT("he did not come to the way's end"), GFollow.Seconds, GFollow.MostOff, Most,
					GFollow.Last, GFollow.Line.Num());
			}
		}));
#endif
}
