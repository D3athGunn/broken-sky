#include "BSDevCheats.h"
#include "BSDevSubsystem.h"
#include "BSAIPlayerSettings.h"
#include "BSAnimCost.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/PlayerController.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "UObject/UObjectIterator.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void UBSDevCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSDevCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSDevCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	// The player's controller may have made its cheat manager already.
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

namespace
{
	UBSDevSubsystem* DevOf(const UObject* Cheats)
	{
		UBSDevSubsystem* Dev = UBSDevSubsystem::Get(Cheats);
		if (!Dev)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSDev: no admin panel in this world"));
		}
		return Dev;
	}
}

void UBSDevCheats::BSDev(const FString& Line)
{
	if (UBSDevSubsystem* Dev = DevOf(this))
	{
		Dev->Run(Line);
	}
}

void UBSDevCheats::BSDevPanel(const FString& Line)
{
	UBSDevSubsystem* Dev = DevOf(this);
	if (!Dev)
	{
		return;
	}
	const FString Word = Line.TrimStartAndEnd();
	const FString Why = FString::Printf(TEXT("the command 'BSDevPanel %s'"), *Word);
	if (Word.IsEmpty() || Word.Equals(TEXT("toggle"), ESearchCase::IgnoreCase))
	{
		Dev->SetPanelOpen(!Dev->IsPanelOpen(), Why);
	}
	else if (Word == TEXT("1") || Word == TEXT("0"))
	{
		Dev->SetPanelOpen(Word == TEXT("1"), Why);
	}
	else
	{
		Dev->Run(FString::Printf(TEXT("page %s"), *Word));
	}
}

void UBSDevCheats::BSDevExpect(const FString& Line)
{
	if (UBSDevSubsystem* Dev = DevOf(this))
	{
		Dev->Expect(Line);
	}
}

void UBSDevCheats::BSDevClick(const FString& Words)
{
	if (UBSDevSubsystem* Dev = DevOf(this))
	{
		Dev->Click(Words);
	}
}

namespace
{
	/** A whole count as a test writes it: digits only, at most nine (no sign, no point, no exponent). */
	bool LevelExpectCount(const FString& Word, int32& Out)
	{
		if (Word.IsEmpty() || Word.Len() > 9)
		{
			return false;
		}
		for (const TCHAR Letter : Word)
		{
			if (!FChar::IsDigit(Letter))
			{
				return false;
			}
		}
		Out = FCString::Atoi(*Word);
		return true;
	}

	/** The pieces of an actor that the game shows: each plain static mesh component with a mesh, and each instance of an
	 *  instanced one (of that mesh, when a name is given). */
	int32 LevelExpectPieces(const AActor* Actor, const FString& MeshName)
	{
		int32 Pieces = 0;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		for (const UStaticMeshComponent* Part : Parts)
		{
			if (!Part || !Part->GetStaticMesh() || !Part->IsVisible() || Part->bHiddenInGame
				|| (!MeshName.IsEmpty() && Part->GetStaticMesh()->GetName() != MeshName))
			{
				continue;
			}
			const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Part);
			Pieces += Many ? Many->GetInstanceCount() : 1;
		}
		return Pieces;
	}
}

void UBSDevCheats::BSLevelExpect(const FString& Line)
{
	// <tag> [<tag> ...] <least> [<most>] [mesh <name>] [near <x> <y> <cm>] [pieces]: the tags first, then the bounds
	// (whole numbers), then the options; anything else is refused, so that a word in the wrong place never drops a tag or
	// a bound unseen. Only what the game shows is counted (an actor hidden in the game is not).
	TArray<FString> Words;
	Line.ParseIntoArrayWS(Words);
	int32 Index = 0;
	TArray<FName> Tags;
	while (Index < Words.Num() && !Words[Index].IsNumeric() && Words[Index] != TEXT("mesh") && Words[Index] != TEXT("near")
		&& Words[Index] != TEXT("pieces"))
	{
		Tags.Add(FName(*Words[Index++]));
	}
	TArray<int32> Bounds;
	bool bBad = false;
	while (Index < Words.Num() && Words[Index].IsNumeric() && Bounds.Num() < 2)
	{
		int32 Bound = 0;
		bBad = bBad || !LevelExpectCount(Words[Index++], Bound);
		Bounds.Add(Bound);
	}
	FString MeshName;
	bool bNear = false;
	bool bPieces = false;
	FVector2D NearAt = FVector2D::ZeroVector;
	double NearCm = 0.0;
	bBad = bBad || Tags.Num() == 0 || Bounds.Num() == 0 || (Bounds.Num() > 1 && Bounds[1] < Bounds[0]);
	while (!bBad && Index < Words.Num())
	{
		if (Words[Index] == TEXT("mesh") && Index + 1 < Words.Num() && MeshName.IsEmpty())
		{
			MeshName = Words[Index + 1];
			Index += 2;
		}
		else if (Words[Index] == TEXT("near") && !bNear && Index + 3 < Words.Num() && Words[Index + 1].IsNumeric()
			&& Words[Index + 2].IsNumeric() && Words[Index + 3].IsNumeric() && FCString::Atod(*Words[Index + 3]) >= 0.0)
		{
			bNear = true;
			NearAt = FVector2D(FCString::Atod(*Words[Index + 1]), FCString::Atod(*Words[Index + 2]));
			NearCm = FCString::Atod(*Words[Index + 3]);
			Index += 4;
		}
		else if (Words[Index] == TEXT("pieces") && !bPieces)
		{
			bPieces = true;
			Index += 1;
		}
		else
		{
			bBad = true;
		}
	}
	const UWorld* World = GetWorld();
	if (bBad || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLevelExpect %s: NO, it takes <tag> [<tag> ...] <least> [<most>] (whole numbers) [mesh <name>] [near <x> <y> <cm>] [pieces]%s"),
			*Line, World ? TEXT("") : TEXT(" (no world)"));
		return;
	}
	const int32 Least = Bounds[0];
	const int32 Most = Bounds.Num() > 1 ? Bounds[1] : MAX_int32;
	int32 Count = 0;
	FString First;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->IsHidden())
		{
			continue;
		}
		bool bAll = true;
		for (const FName& Tag : Tags)
		{
			bAll = bAll && It->ActorHasTag(Tag);
		}
		if (!bAll)
		{
			continue;
		}
		const FVector At = It->GetActorLocation();
		if (bNear && FVector2D::Distance(FVector2D(At.X, At.Y), NearAt) > NearCm)
		{
			continue;
		}
		const UStaticMeshComponent* Mesh = It->FindComponentByClass<UStaticMeshComponent>();
		const FString Name = Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetName() : FString(TEXT("no mesh"));
		int32 Adds = 1;
		if (bPieces)
		{
			Adds = LevelExpectPieces(*It, MeshName);
		}
		else if (!MeshName.IsEmpty() && Name != MeshName)
		{
			continue;
		}
		if (Adds > 0 && First.IsEmpty())
		{
			First = FString::Printf(TEXT("; the first at %s, %s"), *At.ToCompactString(), *Name);
		}
		Count += Adds;
	}
	if (Count >= Least && Count <= Most)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLevelExpect %s: yes (%d %s%s)"), *Line, Count, bPieces ? TEXT("pieces") : TEXT("actors"), *First);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLevelExpect %s: NO, %d %s%s"), *Line, Count, bPieces ? TEXT("pieces") : TEXT("actors"), *First);
	}
}

void UBSDevCheats::BSDevStatus()
{
	if (const UBSDevSubsystem* Dev = DevOf(this))
	{
		Dev->LogStatus();
	}
}

void UBSDevCheats::BSPerfCount()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	TMap<FString, int32> ActorTicks;
	TMap<FString, int32> ComponentTicks;
	int32 Actors = 0, TickingActors = 0, TickingComponents = 0;
	int32 Meshes = 0, MeshesVisible = 0, MeshesDrawn = 0, MeshesPosing = 0, MeshesTicking = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		++Actors;
		if (Actor->IsActorTickEnabled() && Actor->PrimaryActorTick.bCanEverTick)
		{
			++TickingActors;
			ActorTicks.FindOrAdd(Actor->GetClass()->GetName())++;
		}
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (!Component)
			{
				continue;
			}
			if (Component->IsComponentTickEnabled() && Component->PrimaryComponentTick.bCanEverTick)
			{
				++TickingComponents;
				ComponentTicks.FindOrAdd(Component->GetClass()->GetName())++;
			}
		}
		TInlineComponentArray<USkeletalMeshComponent*> Skeletal(Actor);
		for (USkeletalMeshComponent* Mesh : Skeletal)
		{
			++Meshes;
			MeshesVisible += Mesh->IsVisible() ? 1 : 0;
			MeshesDrawn += Mesh->WasRecentlyRendered(0.2f) ? 1 : 0;
			const bool bTicking = Mesh->IsComponentTickEnabled();
			MeshesTicking += bTicking ? 1 : 0;
			MeshesPosing += (bTicking && Mesh->ShouldTickPose()) ? 1 : 0;
		}
	}
	auto Top = [](TMap<FString, int32>& Map)
	{
		Map.ValueSort([](int32 A, int32 B) { return A > B; });
		FString Out;
		int32 Shown = 0;
		for (const TPair<FString, int32>& Pair : Map)
		{
			if (Shown++ == 14)
			{
				break;
			}
			Out += FString::Printf(TEXT("%s%s %d"), Out.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value);
		}
		return Out;
	};
	UE_LOG(LogBrokenSky, Display, TEXT("BSPerfCount actors=%d ticking_actors=%d ticking_components=%d | skeletal meshes=%d visible=%d drawn_lately=%d ticking=%d posing=%d"),
		Actors, TickingActors, TickingComponents, Meshes, MeshesVisible, MeshesDrawn, MeshesTicking, MeshesPosing);
	UE_LOG(LogBrokenSky, Display, TEXT("BSPerfCount actors by class: %s"), *Top(ActorTicks));
	UE_LOG(LogBrokenSky, Display, TEXT("BSPerfCount components by class: %s"), *Top(ComponentTicks));
}

void UBSDevCheats::BSAnimCost(float EveryFrameWithin, float SecondFrameWithin, int32 Fill, int32 Carry)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	UBSAnimCostSettings* Cost = GetMutableDefault<UBSAnimCostSettings>();
	Cost->EveryFrameWithin = FMath::Max(EveryFrameWithin, 100.f);
	Cost->SecondFrameWithin = FMath::Max(SecondFrameWithin, Cost->EveryFrameWithin + 1.f);
	Cost->bFillSkippedFrames = Fill != 0;
	GetMutableDefault<UBSAIPlayerSettings>()->bCheapCarry = Carry != 0;
	int32 Meshes = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Skeletal(*It);
		for (USkeletalMeshComponent* Mesh : Skeletal)
		{
			if (Mesh->bEnableUpdateRateOptimizations)
			{
				FBSAnimCost::Apply(Mesh, true);
				++Meshes;
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAnimCost: bodies are posed every frame within %.0f m, every second frame within %.0f m, every third beyond; the skipped frames are %s; far AI players are %s between two placings; set on %d meshes"),
		Cost->EveryFrameWithin / 100.f, Cost->SecondFrameWithin / 100.f, Cost->bFillSkippedFrames ? TEXT("filled in") : TEXT("left as the last pose"),
		Carry != 0 ? TEXT("carried on") : TEXT("left where they were put"), Meshes);
}

void UBSDevCheats::BSAnimRates()
{
	UWorld* World = GetWorld();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Eye = Controller ? Controller->GetPawn() : nullptr;
	if (!World || !Eye)
	{
		return;
	}
	// Bands of distance: to 30 m, to 60 m, to 100 m, beyond.
	static const float Bands[4] = { 3000.f, 6000.f, 10000.f, 1.e9f };
	static const TCHAR* Names[4] = { TEXT("to 30 m"), TEXT("30 to 60 m"), TEXT("60 to 100 m"), TEXT("beyond 100 m") };
	int32 Count[4][4] = {};
	int32 Filled[4] = {};
	float NearestLess = 1.e9f;
	FString NearestWords;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Skeletal(*It);
		for (const USkeletalMeshComponent* Mesh : Skeletal)
		{
			const FAnimUpdateRateParameters* Params = Mesh->AnimUpdateRateParams;
			if (!Mesh->bEnableUpdateRateOptimizations || !Params || !Mesh->WasRecentlyRendered(0.3f))
			{
				continue;
			}
			const float Distance = static_cast<float>(FVector::Dist(Mesh->GetComponentLocation(), Eye->GetActorLocation()));
			int32 Band = 0;
			while (Band < 3 && Distance > Bands[Band])
			{
				++Band;
			}
			const int32 Every = FMath::Clamp(Params->EvaluationRate, 1, 4);
			++Count[Band][Every - 1];
			Filled[Band] += Every > 1 && Params->ShouldInterpolateSkippedFrames() ? 1 : 0;
			if (Every > 1 && Distance < NearestLess)
			{
				NearestLess = Distance;
				NearestWords = FString::Printf(TEXT("%s of %s at %.0f m: %s"), *Mesh->GetName(), *It->GetName(), Distance / 100.f, *FBSAnimCost::Describe(Mesh));
			}
		}
	}
	for (int32 Band = 0; Band < 4; ++Band)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAnimRates: %s: %d meshes posed every frame, %d every second, %d every third, %d less often; %d of those that skip have the frames filled in"),
			Names[Band], Count[Band][0], Count[Band][1], Count[Band][2], Count[Band][3], Filled[Band]);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAnimRates: the nearest body posed less than every frame: %s"), NearestWords.IsEmpty() ? TEXT("none in view") : *NearestWords);
}
