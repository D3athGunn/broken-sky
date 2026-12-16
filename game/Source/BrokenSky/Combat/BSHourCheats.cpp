// The second hour's own test words (online piece RR, 14 Dec 2026): a hero's death as a player meets it, and a party asked
// together by the names a player reads in the zone chat. They wait, as a player does, for what comes by itself, in single player
// and on a client of a server alike; they give nothing and change nothing.
#include "BSAIPlayerData.h"
#include "BSAIPlayerSettings.h"
#include "BSAIPlayerSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSPlayerKeys.h"
#include "BSGlideComponent.h"
#include "BSRouteGraph.h"
#include "BrokenSky.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "BSUISubsystem.h"

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
namespace BSHourLocal
{
	const UBSCombatComponent* Own(const UWorld* World)
	{
		const APlayerController* Keys = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Hero = Keys ? Keys->GetPawn() : nullptr;
		return Hero ? Hero->FindComponentByClass<UBSCombatComponent>() : nullptr;
	}

	FString Said(const UBSCombatComponent& Unit)
	{
		const FVector At = Unit.GetOwner()->GetActorLocation();
		return FString::Printf(TEXT("%.0f of %.0f health, x=%.0f y=%.0f z=%.0f, level %d, %d experience"), Unit.GetHealth(), Unit.GetMaxHealth(), At.X, At.Y, At.Z,
			Unit.GetLevel(), Unit.GetExperience());
	}

	/** Holds the script until the hero is dead (bDead) or alive; then yes with how he is and where, or, after Seconds, a NO. */
	void WaitFor(UWorld* World, const FString& Word, bool bDead, float Seconds)
	{
		IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(World->GetFirstPlayerController());
		if (!Keys)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, this game has no player whose script could wait"), *Word);
			return;
		}
		TWeakObjectPtr<UWorld> Weak(World);
		const double Began = FPlatformTime::Seconds();
		TSharedRef<bool> bDone = MakeShared<bool>(false);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Word, bDead, Seconds, Began, bDone](float)
		{
			const UBSCombatComponent* Unit = Own(Weak.Get());
			const double Took = FPlatformTime::Seconds() - Began;
			if (Unit && Unit->IsDead() == bDead)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, after %.1f s: %s"), *Word, Took, *Said(*Unit));
			}
			else if (Took < Seconds && Weak.IsValid())
			{
				return true;
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, not in %.0f s: %s"), *Word, Seconds, Unit ? *Said(*Unit) : TEXT("no hero"));
			}
			*bDone = true;
			return false;
		}));
		Keys->HoldTestUntil([bDone]() { return *bDone; }, 0.f, Seconds + 5.f, Word);
	}

	/** Who was asked into the party in this run, by the names in the zone chat: nobody is asked twice. */
	TSet<FString> Asked;

	/** The newest name in this game's zone chat that nobody asked yet: what a player has before his eyes. */
	FString HeardLast(UBSUISubsystem& Interface, const FString& Own)
	{
		const TArray<FBSUIChatLine>& Lines = Interface.GetChat().Lines;
		for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
		{
			if (Lines[Index].Channel == EBSChatChannel::Zone && !Lines[Index].Name.IsEmpty() && Lines[Index].Name != Own && !Asked.Contains(Lines[Index].Name))
			{
				return Lines[Index].Name;
			}
		}
		return FString();
	}

	/**
	 * BSHourAsk <party> <seconds>: types "/invite <name>" with the last name heard in the zone chat, waits for the answer as a player
	 * does, and asks the next one where it is no, until his party has so many others in it.
	 */
	void CommandAsk(const TArray<FString>& Args, UWorld* World)
	{
		const int32 Want = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const float Seconds = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 120.f;
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Player);
		if (Want <= 0 || !Keys || !UBSUISubsystem::Get(World))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHourAsk: NO, want <how many others in the party> <seconds>, in a game with a hero and its interface"));
			return;
		}
		TWeakObjectPtr<UWorld> Weak(World);
		const double Began = FPlatformTime::Seconds();
		TSharedRef<bool> bDone = MakeShared<bool>(false);
		TSharedRef<double> AskedAt = MakeShared<double>(-1.0);
		TSharedRef<FString> Last = MakeShared<FString>();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([=](float)
		{
			UBSUISubsystem* Interface = UBSUISubsystem::Get(Weak.Get());
			APlayerController* Mine = Weak.IsValid() ? Weak->GetFirstPlayerController() : nullptr;
			const double Now = FPlatformTime::Seconds();
			const int32 Has = Interface ? Interface->GetModel().Party.Num() : 0;
			if (Interface && Has >= Want)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSHourAsk %d: yes, after %.1f s: %s came, %d others are in his party (%d names asked so far)"), Want, Now - Began, **Last, Has, Asked.Num());
			}
			else if (Interface && Mine && Now - Began < Seconds)
			{
				// (A no, or no answer within 5 s: the next name.)
				if (*AskedAt < 0.0 || Now - *AskedAt > 5.0)
				{
					const FString Name = HeardLast(*Interface, Interface->GetModel().Player.Name);
					if (!Name.IsEmpty())
					{
						Asked.Add(Name);
						*Last = Name;
						*AskedAt = Now;
						Mine->ConsoleCommand(FString::Printf(TEXT("BSUISay \"/invite %s\""), *Name));
					}
				}
				return true;
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSHourAsk %d: NO, not in %.0f s: %d others are in his party, %d names asked"), Want, Seconds, Has, Asked.Num());
			}
			*bDone = true;
			return false;
		}));
		Keys->HoldTestUntil([bDone]() { return *bDone; }, 0.f, Seconds + 5.f, TEXT("BSHourAsk"));
	}

	/** The AI players' glide path home: the crowd's own where it has routes (single player, a server); a realm's client has none,
	 *  so it builds the same path from the zone's data once, as the quest guide builds its roads (FBSUIQuestGuide::Roads). */
	const TArray<FVector>* GlidePath(const UWorld* World, bool& bOwn)
	{
		const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(World);
		bOwn = false;
		if (Crowd && Crowd->GetGraph().GlidePath.Num() >= 2)
		{
			return &Crowd->GetGraph().GlidePath;
		}
		// (Kept only when it was built whole: the zone's data files are the program's own and do not change while it runs. A build
		//  that failed is not kept and steers nothing, whatever it left in its path; the next call tries again.)
		static TSharedPtr<FBSRouteGraph> Built;
		if (!Built.IsValid())
		{
			TSharedRef<FBSRouteGraph> Graph = MakeShared<FBSRouteGraph>();
			const UBSAIPlayerSettings* Settings = UBSAIPlayerSettings::Get();
			FRandomStream Random(0);
			FString Error;
			if (!BSAIPlayerDataIO::BuildZoneGraph(*Graph, BSAIPlayerDataIO::DataPath(Settings->ZonePlanFile), BSAIPlayerDataIO::DataPath(TEXT("zone_data.json")),
				BSAIPlayerDataIO::DataPath(Settings->PlacesFile), Random, Error))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSHourGlideHome: NO, the zone's data gave no routes: %s"), *Error);
				return nullptr;
			}
			Built = Graph;
		}
		bOwn = true;
		return Built->GlidePath.Num() >= 2 ? &Built->GlidePath : nullptr;
	}

	/**
	 * BSHourGlideHome: steers a hero in the air along the glide path home, from the point after the nearest on, and down on the
	 * ground found under its last point: what BSGlideHome does, on a realm's client too (BSGlideHome reads the crowd's routes only).
	 */
	void CommandGlideHome(const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Hero = Player ? Player->GetPawn() : nullptr;
		UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
		bool bOwn = false;
		const TArray<FVector>* Path = Glide ? GlidePath(World, bOwn) : nullptr;
		if (!Path)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHourGlideHome: NO, %s"), Glide ? TEXT("no glide path in the crowd's routes or the zone's data") : TEXT("no hero with a wing"));
			return;
		}
		const FVector Now = Hero->GetActorLocation();
		int32 Nearest = 0;
		for (int32 Index = 1; Index < Path->Num(); ++Index)
		{
			if (FVector::DistSquared2D((*Path)[Index], Now) < FVector::DistSquared2D((*Path)[Nearest], Now))
			{
				Nearest = Index;
			}
		}
		TArray<FVector> Points;
		for (int32 Index = FMath::Min(Nearest + 1, Path->Num() - 1); Index < Path->Num(); ++Index)
		{
			Points.Add((*Path)[Index]);
		}
		FHitResult Hit;
		FVector& Last = Points.Last();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BSHourGlideHome), false, Hero);
		const bool bGround = World->LineTraceSingleByChannel(Hit, FVector(Last.X, Last.Y, 100000.0), FVector(Last.X, Last.Y, -100000.0), ECC_Pawn, Params);
		if (bGround)
		{
			Last.Z = Hit.ImpactPoint.Z;
		}
		if (!Glide->SteerAlong(Points))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSHourGlideHome: NO, he does not glide and no launch waits | %s"), *Glide->Describe());
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSHourGlideHome: %d points ahead (the path from %s), the landing at x=%.0f y=%.0f z=%.0f (%s) | %s"), Points.Num(),
			bOwn ? TEXT("the zone's data") : TEXT("the crowd's routes"), Last.X, Last.Y, Last.Z, bGround ? TEXT("the ground found there") : TEXT("the path's own height"),
			*Glide->Describe());
	}

	void CommandFall(const TArray<FString>& Args, UWorld* World)
	{
		if (World)
		{
			WaitFor(World, TEXT("BSHourFall"), true, Args.Num() > 0 ? FCString::Atof(*Args[0]) : 120.f);
		}
	}

	void CommandRise(const TArray<FString>& Args, UWorld* World)
	{
		UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
		if (World && Combat)
		{
			// (The interface's button; a hero who stands by himself meanwhile needs none.)
			const bool bAsked = Combat->ReleasePlayer();
			UE_LOG(LogBrokenSky, Display, TEXT("BSHourRise: the button %s"), bAsked ? TEXT("was pressed") : TEXT("is not there: he is up"));
			WaitFor(World, TEXT("BSHourRise"), false, Args.Num() > 0 ? FCString::Atof(*Args[0]) : 20.f);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GFall(TEXT("BSHourFall"), TEXT("BSHourFall <seconds>: waits until this game's hero is dead (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandFall));
	FAutoConsoleCommandWithWorldAndArgs GAsk(TEXT("BSHourAsk"), TEXT("BSHourAsk <party> <seconds>: asks the names in the zone chat into the party, until so many others are in it (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandAsk));
	FAutoConsoleCommandWithWorldAndArgs GGlideHome(TEXT("BSHourGlideHome"), TEXT("BSHourGlideHome: steers the hero in the air along the glide path home, on a realm's client too (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandGlideHome));
	FAutoConsoleCommandWithWorldAndArgs GRise(TEXT("BSHourRise"), TEXT("BSHourRise <seconds>: the dead hero's button, then waits until he stands (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandRise));
}
#endif
