// The woods thinned to about a third of their trees (world-grass-001): see BSForestThin.h.
#include "BSForestThin.h"
#include "BrokenSky.h"
#include "BSNetRequests.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarForestThin(
		TEXT("BS.ForestThin"), 1,
		TEXT("1: the woods' listed trees are taken away when L_Zone begins play (world_fill.json's \"thin\"); 0: none, in single player only. Read once, at that moment."));

	const FName ThinFoliageActor(TEXT("InstancedFoliageActor"));
	/** A listed tree matches an instance of its mesh standing this near its place (the file keeps a millimetre). */
	constexpr double ThinMatchCm = 5.0;
	constexpr double ThinCellCm = 10.0;

	const FName ThinAskKind(TEXT("thin.ask"));
	const FName ThinSignKind(TEXT("thin.sign"));
	constexpr float ThinAskEverySeconds = 2.f;
	constexpr double ThinAskPatienceSeconds = 90.0;

	UBSForestThinSubsystem* ForestThinOf(const UWorld* World)
	{
		return World ? World->GetSubsystem<UBSForestThinSubsystem>() : nullptr;
	}

	FIntPoint ThinCellOf(const FVector2D& At)
	{
		return FIntPoint(FMath::FloorToInt32(At.X / ThinCellCm), FMath::FloorToInt32(At.Y / ThinCellCm));
	}

	/** The server, for the whole process: the last visit of each player whose verdict was logged. */
	TMap<TWeakObjectPtr<APlayerController>, int32>& ThinJudgedVisits()
	{
		static TMap<TWeakObjectPtr<APlayerController>, int32> Map;
		return Map;
	}

	FString ThinLocalPlayerName(const UWorld* World)
	{
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		// (By the number the server gave him: his name becomes his hero's a moment after the join. As BSWorldFill.cpp.)
		return Player && Player->PlayerState ? FString::Printf(TEXT("%d"), Player->PlayerState->GetPlayerId()) : FString(TEXT("?"));
	}

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	FAutoConsoleCommandWithWorldAndArgs CmdForestThin(
		TEXT("BSForestThin"),
		TEXT("What the woods' thinning took away, and what it did not find."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const UBSForestThinSubsystem* Thin = ForestThinOf(World);
			UE_LOG(LogBrokenSky, Display, TEXT("BSForestThin: %s"), Thin ? *Thin->Describe() : TEXT("no thinning in this world"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CmdForestThinExpect(
		TEXT("BSForestThinExpect"),
		TEXT("BSForestThinExpect <fewest taken> | all | none: a test's check; an error line when fewer trees were taken away (all: unless every listed tree was; none: unless this is the zone with the thinning off)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const UBSForestThinSubsystem* Thin = ForestThinOf(World);
			const FString Wanted = Args.Num() > 0 ? Args[0] : FString(TEXT("1"));
			const int32 Taken = Thin ? Thin->TakenCount() : 0;
			bool bYes = false;
			if (Wanted == TEXT("none"))
			{
				bYes = Thin && Thin->IsZone() && !Thin->IsActive() && Taken == 0;
			}
			else if (Wanted == TEXT("all"))
			{
				bYes = Thin && Thin->IsActive() && Thin->ListedCount() > 0 && Taken == Thin->ListedCount();
			}
			else
			{
				bYes = Thin && Thin->IsActive() && Taken >= FCString::Atoi(*Wanted);
			}
			const FString Said = Thin ? Thin->Describe() : FString(TEXT("no thinning in this world"));
			if (bYes)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSForestThinExpect %s: yes (%s)"), *Wanted, *Said);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSForestThinExpect %s: NO (%s)"), *Wanted, *Said);
			}
		}));
#endif
}

void UBSForestThinSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// handlers are kept for the whole process (BSNetRequests.cpp): registered once
	static bool bHandled = false;
	if (!bHandled)
	{
		bHandled = true;
		FBSNetRequests::Handle(ThinAskKind, [](APlayerController* From, APawn*, const FBSNetArgs& Args)
		{
			if (UBSForestThinSubsystem* Thin = From ? ForestThinOf(From->GetWorld()) : nullptr)
			{
				Thin->HearClient(From, Args.Int(0), Args.Int(1), static_cast<uint32>(Args.Int(2)));
			}
		});
		FBSNetRequests::HandleNotice(ThinSignKind, [](UWorld* World, const FBSNetArgs& Args)
		{
			if (UBSForestThinSubsystem* Thin = ForestThinOf(World))
			{
				Thin->HearServer(Args.Int(0), Args.Int(1), static_cast<uint32>(Args.Int(2)));
			}
		});
	}
}

bool UBSForestThinSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSForestThinSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const FString Map = UWorld::RemovePIEPrefix(FPackageName::GetShortName(InWorld.GetOutermost()->GetName()));
	if (Map != TEXT("L_Zone"))
	{
		return;
	}
	bZone = true;
	const ENetMode NetMode = InWorld.GetNetMode();
	const bool bOff = CVarForestThin.GetValueOnGameThread() == 0 || FParse::Param(FCommandLine::Get(), TEXT("BSNoForestThin"));
	if (bOff && NetMode == NM_Standalone)
	{
		Off = TEXT("off (BS.ForestThin 0 or -BSNoForestThin): every tree of the level stands");
		UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning: %s"), *Off);
		return;
	}
	if (bOff)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning: the switch is off, but in a game with a server the trees go all the same (a client must block where its server does)"));
	}
	if (!LoadList())
	{
		return;
	}
	bActive = true;
	for (ULevel* Level : InWorld.GetLevels())
	{
		ThinLevel(Level);
	}
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UBSForestThinSubsystem::OnLevelAdded);
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &UBSForestThinSubsystem::OnLevelRemoved);
	UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning: %s"), *Describe());
	int32 Missing = 0;
	for (const FRow& Row : Rows)
	{
		Missing += Row.bFound ? 0 : 1;
	}
	if (Missing > 0)
	{
		// a tree the list names that the level does not hold: the level's foliage was scattered again since the list
		// was made (run Tools/Fill/plan_fill.py); the trees found are taken away all the same
		const FRow* First = Rows.FindByPredicate([](const FRow& Row) { return !Row.bFound; });
		UE_LOG(LogBrokenSky, Warning, TEXT("Forest thinning: %d listed trees not found in the level's foliage (the first: %s at %.0f %.0f)"),
			Missing, *MeshNames[First->Mesh], First->At.X, First->At.Y);
	}
	if (NetMode == NM_Client)
	{
		static int32 Visits = 0;
		AskId = ++Visits;
		AskSince = 0.0;
		Join = TEXT("waiting");
		InWorld.GetTimerManager().SetTimer(AskTimer, FTimerDelegate::CreateUObject(this, &UBSForestThinSubsystem::AskServer),
			ThinAskEverySeconds, true, 0.1f);
	}
}

void UBSForestThinSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AskTimer);
	}
	if (LevelAddedHandle.IsValid())
	{
		FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
		LevelAddedHandle.Reset();
	}
	if (LevelRemovedHandle.IsValid())
	{
		FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
		LevelRemovedHandle.Reset();
	}
	Super::Deinitialize();
}

bool UBSForestThinSubsystem::LoadList()
{
	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/world_fill.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		Off = FString::Printf(TEXT("could not read %s"), *File);
		UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning: %s"), *Off);
		return false;
	}
	const TSharedPtr<FJsonObject>* Thin = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetObjectField(TEXT("thin"), Thin) || !(*Thin)->TryGetArrayField(TEXT("meshes"), Names) || !(*Thin)->TryGetArrayField(TEXT("rows"), List))
	{
		Off = TEXT("the fill's file has no list of trees to take away (\"thin\")");
		UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning: %s"), *Off);
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Name : *Names)
	{
		MeshIndex.Add(FName(*Name->AsString()), MeshNames.Num());
		MeshNames.Add(Name->AsString());
	}
	Cells.SetNum(MeshNames.Num());
	Rows.Reserve(List->Num());
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TArray<TSharedPtr<FJsonValue>>& Fields = Value->AsArray();
		if (Fields.Num() < 3)
		{
			continue;
		}
		FRow Row;
		Row.Mesh = static_cast<int32>(Fields[0]->AsNumber());
		Row.At = FVector2D(Fields[1]->AsNumber(), Fields[2]->AsNumber());
		if (!MeshNames.IsValidIndex(Row.Mesh))
		{
			continue;
		}
		Cells[Row.Mesh].FindOrAdd(ThinCellOf(Row.At)).Add(Rows.Num());
		Rows.Add(Row);
	}
	return true;
}

void UBSForestThinSubsystem::ThinLevel(ULevel* Level)
{
	if (!Level)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	TArray<UHierarchicalInstancedStaticMeshComponent*> Found;
	TBitArray<> Claimed(false, Rows.Num());
	for (AActor* Actor : Level->Actors)
	{
		if (!Actor || Actor->GetClass()->GetFName() != ThinFoliageActor)
		{
			continue;
		}
		Found.Reset();
		Actor->GetComponents<UHierarchicalInstancedStaticMeshComponent>(Found);
		for (UHierarchicalInstancedStaticMeshComponent* Part : Found)
		{
			const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
			const int32* Kind = Mesh ? MeshIndex.Find(Mesh->GetFName()) : nullptr;
			if (!Kind || Parts.Contains(Part))
			{
				continue;
			}
			// matched first, taken away together; a row is marked found only once its instance is really gone
			const TMap<FIntPoint, TArray<int32>>& Near = Cells[*Kind];
			TArray<TPair<int32, int32>> Matches;              // instance, row
			TArray<FVector> Where;
			const int32 Count = Part->GetInstanceCount();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FTransform Placed;
				if (!Part->GetInstanceTransform(Index, Placed, true))
				{
					continue;
				}
				const FVector2D At(Placed.GetLocation().X, Placed.GetLocation().Y);
				const FIntPoint Cell = ThinCellOf(At);
				int32 Match = INDEX_NONE;
				for (int32 DX = -1; DX <= 1 && Match == INDEX_NONE; ++DX)
				{
					for (int32 DY = -1; DY <= 1 && Match == INDEX_NONE; ++DY)
					{
						if (const TArray<int32>* There = Near.Find(Cell + FIntPoint(DX, DY)))
						{
							for (const int32 RowIndex : *There)
							{
								if (!Rows[RowIndex].bFound && !Claimed[RowIndex] && FVector2D::DistSquared(Rows[RowIndex].At, At) <= ThinMatchCm * ThinMatchCm)
								{
									Match = RowIndex;
									break;
								}
							}
						}
					}
				}
				if (Match != INDEX_NONE)
				{
					Claimed[Match] = true;
					Matches.Emplace(Index, Match);
					Where.Add(Placed.GetLocation());
				}
			}
			const int32 PartIndex = Parts.Add(Part);
			PartLevels.Add(Level);
			if (Matches.Num() == 0)
			{
				continue;
			}
			TArray<int32> Remove;
			Remove.Reserve(Matches.Num());
			for (const TPair<int32, int32>& Each : Matches)
			{
				Remove.Add(Each.Key);
			}
			Remove.Sort([](int32 A, int32 B) { return A > B; });
			if (!Part->RemoveInstances(Remove, true))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning: %s (%s) refused to take its %d listed trees away; they stand"),
					*Part->GetName(), *Mesh->GetName(), Remove.Num());
				continue;
			}
			for (int32 Each = 0; Each < Matches.Num(); ++Each)
			{
				FRow& Row = Rows[Matches[Each].Value];
				Row.bFound = true;
				Row.Part = PartIndex;
				Row.Removed = Where[Each];
			}
			Taken += Matches.Num();
			++Components;
		}
	}
	WorkSeconds += FPlatformTime::Seconds() - Began;
}

void UBSForestThinSubsystem::OnLevelAdded(ULevel* Level, UWorld* World)
{
	if (bActive && World == GetWorld())
	{
		const int32 Before = Taken;
		ThinLevel(Level);
		if (Taken != Before)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning (a level added): %s"), *Describe());
		}
	}
}

void UBSForestThinSubsystem::OnLevelRemoved(ULevel* Level, UWorld* World)
{
	if (!bActive || World != GetWorld())
	{
		return;
	}
	// a level that goes takes its components with it: their trees go back on the list, to be taken again when it returns
	int32 GivenBack = 0;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		if (Parts[Index].IsValid() && PartLevels[Index].Get() != Level)
		{
			continue;
		}
		for (FRow& Row : Rows)
		{
			if (Row.bFound && Row.Part == Index)
			{
				Row.bFound = false;
				Row.Part = INDEX_NONE;
				--Taken;
				++GivenBack;
			}
		}
		Parts[Index] = nullptr;                                  // never matched again: a component that returns is a new one
		PartLevels[Index] = nullptr;
	}
	if (GivenBack > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning (a level removed): %d trees back on the list; %s"), GivenBack, *Describe());
	}
}

uint32 UBSForestThinSubsystem::Sign() const
{
	uint32 Hash = GetTypeHash(Rows.Num());
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		const FRow& Row = Rows[Index];
		if (Row.bFound)
		{
			Hash = HashCombineFast(Hash, GetTypeHash(Index));
			Hash = HashCombineFast(Hash, GetTypeHash(MeshNames[Row.Mesh]));
			for (const double Value : {Row.Removed.X / 10.0, Row.Removed.Y / 10.0, Row.Removed.Z / 10.0})
			{
				Hash = HashCombineFast(Hash, GetTypeHash(FMath::RoundToInt(Value)));
			}
		}
	}
	return Hash;
}

FString UBSForestThinSubsystem::Describe() const
{
	if (!bActive)
	{
		return Off.IsEmpty() ? FString(TEXT("nothing taken away (not the zone)")) : Off;
	}
	return FString::Printf(TEXT("%d of %d listed trees taken away from %d foliage components (%d kinds), %d not found, in %.1f ms; sign %08x%s"),
		Taken, Rows.Num(), Components, MeshNames.Num(), Rows.Num() - Taken, WorkSeconds * 1000.0, Sign(),
		Join.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("; at the join: %s"), *Join));
}

void UBSForestThinSubsystem::AskServer()
{
	UWorld* World = GetWorld();
	if (bAnswered || !World)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(AskTimer);
		}
		return;
	}
	if (AskSince > 0.0 && FPlatformTime::Seconds() - AskSince > ThinAskPatienceSeconds)
	{
		World->GetTimerManager().ClearTimer(AskTimer);
		bAnswered = true;
		Join = TEXT("no answer");
		UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning at join: no answer from the server in %.0f s (player %s, visit %d): this machine took away %d (sign %08x)"),
			ThinAskPatienceSeconds, *ThinLocalPlayerName(World), AskId, Taken, Sign());
		return;
	}
	if (!FBSNetRequests::CanSend(World))
	{
		return;                                                  // his controller's part is not there yet: the next tick asks
	}
	FBSNetArgs Args;
	Args.Ints = {AskId, Taken, static_cast<int32>(Sign())};
	FBSNetRequests::Send(World, ThinAskKind, Args);
	if (AskSince <= 0.0)
	{
		AskSince = FPlatformTime::Seconds();                     // the patience counts from the first ask sent
	}
}

void UBSForestThinSubsystem::HearClient(APlayerController* From, int32 Ask, int32 ClientTaken, uint32 ClientSign)
{
	if (!From || !bActive)
	{
		return;                                                  // the zone has not begun play here (yet): the client asks again
	}
	TMap<TWeakObjectPtr<APlayerController>, int32>& Seen = ThinJudgedVisits();
	for (auto It = Seen.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}
	int32& Last = Seen.FindOrAdd(From, 0);
	if (Ask < Last)
	{
		return;                                                  // an ask of an earlier visit, still on its way
	}
	const bool bNewVisit = Ask > Last;
	if (bNewVisit && Last > 0)
	{
		// (As UBSWorldFillSubsystem::HearClient: one connection, one visit. Piece X, 13 Dec 2026.)
		FBSNetRequests::Refuse(From, ThinAskKind, TEXT("his visit to this world is judged already, under another number"));
		return;
	}
	Last = Ask;
	if (bNewVisit)
	{
		const FString Who = From->PlayerState ? FString::Printf(TEXT("%d"), From->PlayerState->GetPlayerId()) : From->GetName();
		if (ClientTaken == Taken && ClientSign == Sign())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning at join (server): the same: player %s, visit %d: he took away %d (sign %08x), this server %d (sign %08x)"),
				*Who, Ask, ClientTaken, ClientSign, Taken, Sign());
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning at join (server): NOT the same: player %s, visit %d: he took away %d (sign %08x), this server %d (sign %08x). The server's guard of movement decides where his hero can walk"),
				*Who, Ask, ClientTaken, ClientSign, Taken, Sign());
		}
	}
	FBSNetArgs Args;
	Args.Ints = {Ask, Taken, static_cast<int32>(Sign())};
	FBSNetRequests::Notify(From, ThinSignKind, Args);
}

void UBSForestThinSubsystem::HearServer(int32 Ask, int32 ServerTaken, uint32 ServerSign)
{
	if (bAnswered || Ask != AskId || AskSince <= 0.0)
	{
		return;
	}
	bAnswered = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AskTimer);
	}
	if (ServerTaken == Taken && ServerSign == Sign())
	{
		Join = TEXT("same");
		UE_LOG(LogBrokenSky, Display, TEXT("Forest thinning at join: the same as the server: this machine took away %d (sign %08x), the server %d (sign %08x)"),
			Taken, Sign(), ServerTaken, ServerSign);
	}
	else
	{
		Join = TEXT("differs");
		UE_LOG(LogBrokenSky, Error, TEXT("Forest thinning at join: NOT the same as the server (player %s, visit %d): this machine took away %d (sign %08x), the server %d (sign %08x)"),
			*ThinLocalPlayerName(GetWorld()), AskId, Taken, Sign(), ServerTaken, ServerSign);
	}
}
