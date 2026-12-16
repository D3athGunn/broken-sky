#include "BSNetTools.h"
#include "BSGameSettings.h"
#include "BSGlideComponent.h"
#include "BSHeroMovementComponent.h"
#include "BSHeroPawn.h"
#include "BSNet.h"
#include "BSNetHeroComponent.h"
#include "BSNetPlayerComponent.h"
#include "BSNetRequests.h"
#include "BSNetSettings.h"
#include "BSNetUnitComponent.h"
#include "BSNetBagComponent.h"
#include "BSNetQuestComponent.h"
#include "BSNetCombat.h"
#include "BSPlayerKeys.h"
#include "BSCombatBrain.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSNpcSubsystem.h"
#include "BrokenSky.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Containers/Ticker.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformProcess.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"
#include "Gear/BSWornComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	typedef TArray<TPair<FString, FString>> FFields;

	/** A snapshot asked for: the world whose script asked and its tag. A world asks a tag once (a NO otherwise) and the
	 *  server keeps one wait to a tag, so within its world the tag is the ask's own number. */
	typedef TPair<TWeakObjectPtr<UWorld>, FString> FSnapshotAsk;
	/** The snapshots asked for here that every client has not written yet, with the time (the machine's clock) by
	 *  which they must have (FBSNetTools::HoldScriptFor). */
	TMap<FSnapshotAsk, double> OpenSnapshots;
	/** Every snapshot asked for here (FBSNetTools::WaitForSnapshot: a tag its own world did not ask for is a NO, so a
	 *  tag of an earlier script, or of another world in the same program, never passes). */
	TSet<FSnapshotAsk> AskedSnapshots;

	/** A value as one word of a line. */
	FString Word(const FString& Text)
	{
		return Text.IsEmpty() ? FString(TEXT("none")) : Text.Replace(TEXT(" "), TEXT("_"));
	}

	const FString* Find(const FFields& Fields, const FString& Key)
	{
		for (const TPair<FString, FString>& Field : Fields)
		{
			if (Field.Key == Key)
			{
				return &Field.Value;
			}
		}
		return nullptr;
	}

	/** "key=value key=value" -> the pairs, added to Out. */
	void AddPairs(FFields& Out, const FString& Text)
	{
		TArray<FString> Pairs;
		Text.ParseIntoArrayWS(Pairs);
		for (const FString& Pair : Pairs)
		{
			FString Key;
			FString Value;
			if (Pair.Split(TEXT("="), &Key, &Value))
			{
				Out.Emplace(Key, Value);
			}
		}
	}

	/** Is this character a player's hero (not an AI player's body, not a person of the zone)? */
	bool IsPlayersHero(const ACharacter* Hero)
	{
		// (A player's: an AI player's hero on the server has a bot's player state, lane fx's piece F, and is no player's.)
		return Hero && Hero->GetPlayerState() && !Hero->GetPlayerState()->IsABot() && Cast<IBSHeroPawn>(Hero);
	}

	/** The players of the realm as this machine knows them: the game state's player states that are not a bot's (lane
	 *  fx's piece F gives each AI player's body on the server a bot's state, and the engine sends its flag to every
	 *  client). A test's players= counts these, as IsPlayersHero counts the heroes. */
	int32 CountPlayers(const AGameStateBase* GameState)
	{
		int32 Players = 0;
		for (int32 Index = 0; GameState && Index < GameState->PlayerArray.Num(); ++Index)
		{
			const APlayerState* State = GameState->PlayerArray[Index];
			Players += State && !State->IsABot() ? 1 : 0;
		}
		return Players;
	}

	/** One hero as this machine has him. The same words on the server and on every client. */
	FFields DescribeHero(const ACharacter* Hero)
	{
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		const FBSHeroIdentity& Who = Body->GetIdentity();
		FFields Out;
		Out.Emplace(TEXT("who"), Word(Who.Name));
		Out.Emplace(TEXT("race"), Word(Who.RaceId.ToString()));
		Out.Emplace(TEXT("sex"), Who.bFemale ? TEXT("f") : TEXT("m"));
		Out.Emplace(TEXT("class"), Word(Who.ClassId.ToString()));
		// The body he wears. A dedicated server loads no bodies: there it is the body the game's settings give him.
		// On a client a hero with no body says so (body=none): that is a fault the three lines must show.
		FString Mesh;
		if (const USkeletalMesh* Worn = Hero->GetMesh() ? Hero->GetMesh()->GetSkeletalMeshAsset() : nullptr)
		{
			Mesh = Worn->GetName();
		}
		else if (FBSNet::IsDedicatedServer(Hero->GetWorld()))
		{
			// By the rule a body is chosen by where bodies are drawn (ABSHeroCharacter::ApplySettingsMesh): while new
			// heroes are on, the new body of his race and sex where there is one (not the zone's people); else his
			// class's or his race's. (Before 8 Dec 2026 this row did not know the new bodies: a server with new heroes on
			// named the old ones, found by online_heroes_word's first run.)
			const UBSGameSettings* Settings = UBSGameSettings::Get();
			static const FName NpcTag(TEXT("NPC"));
			const FBSHeroBody* Row = Hero->ActorHasTag(NpcTag) ? nullptr : Settings->FindNewHeroBody(Who.RaceId, Who.bFemale);
			if (!Row || !FPackageName::DoesPackageExist(Row->Mesh.GetLongPackageName()))
			{
				Row = Settings->FindHeroBody(Who.RaceId, Who.bFemale, Who.ClassId);
			}
			Mesh = Row ? Row->Mesh.GetAssetName() : Settings->HeroMesh.GetAssetName();
		}
		Out.Emplace(TEXT("body"), Word(Mesh));
		// Where the body is shown, on a machine that shows bodies: how far the body's own place is from the capsule's
		// foot (on foot nearly nothing, in a saddle about a mount's height), what it hangs on, and whether it was
		// drawn in the last moments. A body left behind or not drawn is a fault no other word of this line shows.
		// A dedicated server shows nothing: na.
		if (const USkeletalMeshComponent* Shown = FBSNet::IsDedicatedServer(Hero->GetWorld()) ? nullptr : Hero->GetMesh())
		{
			const FVector Foot = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
			const USceneComponent* Parent = Shown->GetAttachParent();
			Out.Emplace(TEXT("body_off"), FString::Printf(TEXT("%.0f"), FVector::Dist(Shown->GetComponentLocation(), Foot)));
			Out.Emplace(TEXT("body_on"), Parent ? Word(Parent->GetName()) : FString(TEXT("nothing")));
			Out.Emplace(TEXT("body_drawn"), (Shown->IsVisible() && Shown->WasRecentlyRendered(0.5f)) ? TEXT("1") : TEXT("0"));
			// A body in parts (the modular heroes, lane gear's worn component): the parts beside the head, and of them those
			// under a worn piece. A whole body says 0 and 0; a hero with no worn component says unknown, never 0. (The
			// judge's reads of P4: a head of the right name with bare parts, or with none, must not pass for a hero in his
			// armour, nor a body nobody counted for a whole one.)
			int32 Parts = 0;
			int32 Bare = 0;
			int32 Under = 0;
			const UBSWornComponent* Worn = Hero->FindComponentByClass<UBSWornComponent>();
			if (!Worn)
			{
				Out.Emplace(TEXT("body_parts"), TEXT("unknown"));
				Out.Emplace(TEXT("body_covered"), TEXT("unknown"));
			}
			else
			{
				if (!Worn->CountParts(Parts, Bare, Under))
				{
					Parts = 0;
					Under = 0;
				}
				Out.Emplace(TEXT("body_parts"), FString::FromInt(Parts));
				Out.Emplace(TEXT("body_covered"), FString::FromInt(Under));
			}
		}
		else
		{
			Out.Emplace(TEXT("body_off"), TEXT("na"));
			Out.Emplace(TEXT("body_on"), TEXT("na"));
			Out.Emplace(TEXT("body_drawn"), TEXT("na"));
			Out.Emplace(TEXT("body_parts"), TEXT("na"));
			Out.Emplace(TEXT("body_covered"), TEXT("na"));
		}
		if (const UBSNetHeroComponent* Net = Hero->FindComponentByClass<UBSNetHeroComponent>())
		{
			TArray<FString> Pairs;
			Net->DescribeState().ParseIntoArrayWS(Pairs);
			for (const FString& Pair : Pairs)
			{
				FString Key;
				FString Value;
				if (Pair.Split(TEXT("="), &Key, &Value))
				{
					Out.Emplace(Key, Value);
				}
			}
		}
		// His fight as this machine has it (stage 3): the server's unit, a client's copy of it.
		if (const UBSNetUnitComponent* Unit = Hero->FindComponentByClass<UBSNetUnitComponent>())
		{
			AddPairs(Out, Unit->DescribeState());
			AddPairs(Out, Unit->DescribeOwnState());
		}
		// What shows of his gear, and his bag where this machine knows it (stage 3, part 2).
		if (const UBSNetBagComponent* Bag = UBSNetBagComponent::Of(Hero))
		{
			AddPairs(Out, Bag->DescribeState());
		}
		// His quests, where this machine knows them (stage 3, part 3).
		if (const UBSNetQuestComponent* Quests = UBSNetQuestComponent::Of(Hero))
		{
			AddPairs(Out, Quests->DescribeState());
		}
		const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
		const EMovementMode Mode = Move ? Move->MovementMode.GetValue() : MOVE_None;
		Out.Emplace(TEXT("mode"), Mode == MOVE_Walking || Mode == MOVE_NavWalking ? TEXT("walking") : Mode == MOVE_Falling ? TEXT("falling") : Mode == MOVE_Flying ? TEXT("flying") : TEXT("other"));
		// How long ago that changed here, and how long this machine's frame was: net_see.py allows a gallop's walking and
		// falling to differ only next to such a change, and a place to be as old as the server's late tick made it.
		const UBSHeroMovementComponent* HeroMove = Cast<UBSHeroMovementComponent>(Move);
		Out.Emplace(TEXT("mode_ms"), HeroMove ? FString::Printf(TEXT("%.0f"), FMath::Min(HeroMove->GetModeSeconds(), 1000.0) * 1000.0) : FString(TEXT("na")));
		Out.Emplace(TEXT("tick_ms"), FString::Printf(TEXT("%.0f"), FApp::GetDeltaTime() * 1000.0));
		const FVector At = Hero->GetActorLocation();
		Out.Emplace(TEXT("x"), FString::Printf(TEXT("%.0f"), At.X));
		Out.Emplace(TEXT("y"), FString::Printf(TEXT("%.0f"), At.Y));
		Out.Emplace(TEXT("z"), FString::Printf(TEXT("%.0f"), At.Z));
		Out.Emplace(TEXT("yaw"), FString::Printf(TEXT("%.0f"), FRotator::NormalizeAxis(Hero->GetActorRotation().Yaw)));
		Out.Emplace(TEXT("speed"), FString::Printf(TEXT("%.0f"), Hero->GetVelocity().Size2D()));
		Out.Emplace(TEXT("own"), Hero->IsLocallyControlled() ? TEXT("1") : TEXT("0"));
		return Out;
	}

	/** "tag who=Name key=value ..." -> the tag, the name and the pairs. */
	void ReadExpectations(const FString& Text, FString& OutTag, FString& OutWho, FFields& OutPairs)
	{
		TArray<FString> Words;
		Text.ParseIntoArrayWS(Words);
		OutTag = Words.Num() > 0 ? Words[0] : FString(TEXT("untagged"));
		for (int32 Index = 1; Index < Words.Num(); ++Index)
		{
			FString Key;
			FString Value;
			if (!Words[Index].Split(TEXT("="), &Key, &Value))
			{
				continue;
			}
			if (Key == TEXT("who"))
			{
				OutWho = Value;
			}
			else
			{
				OutPairs.Emplace(Key, Value);
			}
		}
	}

	// ---- The server's ticks, measured (BSNetPerf).

	struct FPerfRun
	{
		bool bActive = false;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<UBSNetPlayerComponent> Asker;
		FString Tag;
		double Began = 0.0;
		double Until = 0.0;
		double TickBegan = 0.0;
		TArray<float> BusyMs;
		TArray<float> FrameMs;
		FDelegateHandle StartHandle;
		FDelegateHandle EndHandle;
		// (The engine's garbage collections in the run: how many, and the longest, from its start to its end. Lane
		// online, 12 Dec 2026: for piece J's load test, where a packaged server's are measured.)
		int32 GcCount = 0;
		float GcWorstMs = 0.f;
		double GcBegan = 0.0;
		FDelegateHandle GcPreHandle;
		FDelegateHandle GcPostHandle;
	};
	FPerfRun GPerf;

	void PerfGcBegins()
	{
		GPerf.GcBegan = FPlatformTime::Seconds();
	}

	void PerfGcEnds()
	{
		if (GPerf.bActive && GPerf.GcBegan > 0.0)
		{
			++GPerf.GcCount;
			GPerf.GcWorstMs = FMath::Max(GPerf.GcWorstMs, static_cast<float>((FPlatformTime::Seconds() - GPerf.GcBegan) * 1000.0));
		}
		GPerf.GcBegan = 0.0;
	}

	void PerfEnd()
	{
		FWorldDelegates::OnWorldTickStart.Remove(GPerf.StartHandle);
		FWorldDelegates::OnWorldTickEnd.Remove(GPerf.EndHandle);
		FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(GPerf.GcPreHandle);
		FCoreUObjectDelegates::GetPostGarbageCollect().Remove(GPerf.GcPostHandle);
		GPerf.bActive = false;
		UWorld* World = GPerf.World.Get();
		TArray<float>& Busy = GPerf.BusyMs;
		if (!World || Busy.Num() == 0)
		{
			return;
		}
		Busy.Sort();
		const int32 Count = Busy.Num();
		auto At = [&Busy, Count](float Share) { return Busy[FMath::Clamp(FMath::FloorToInt32(Count * Share), 0, Count - 1)]; };
		// From one tick's start to the next one's: the busy part, the wait for the next tick, and whatever the process
		// does between two ticks (the engine's own housekeeping, such as collecting garbage).
		TArray<float>& Frame = GPerf.FrameMs;
		Frame.Sort();
		auto FrameAt = [&Frame](float Share) { return Frame.Num() > 0 ? Frame[FMath::Clamp(FMath::FloorToInt32(Frame.Num() * Share), 0, Frame.Num() - 1)] : 0.f; };
		const double Seconds = FPlatformTime::Seconds() - GPerf.Began;
		int32 Heroes = 0;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			Heroes += IsPlayersHero(*It) ? 1 : 0;
		}
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		const AGameStateBase* GameState = World->GetGameState();
		// The busy part of each tick: from the world's tick start (the network's packets are read first) to its end
		// (after the actors' ticks and after the network is written). The wait for the next tick is not in it.
		const FString Line = FString::Printf(TEXT("BSNetPerf %s %s seconds=%.1f ticks=%d rate=%.1f median_ms=%.2f p95_ms=%.2f p99_ms=%.2f worst_ms=%.2f frame_median_ms=%.2f frame_p99_ms=%.2f frame_worst_ms=%.2f players=%d heroes=%d memory_mb=%.0f peak_mb=%.0f gc=%d gc_worst_ms=%.2f"),
			*GPerf.Tag, *FBSNetTools::Side(World), Seconds, Count, Seconds > 0.0 ? Count / Seconds : 0.0, At(0.5f), At(0.95f), At(0.99f), Busy.Last(),
			FrameAt(0.5f), FrameAt(0.99f), FrameAt(1.f),
			CountPlayers(GameState), Heroes, Memory.UsedPhysical / (1024.0 * 1024.0), Memory.PeakUsedPhysical / (1024.0 * 1024.0),
			GPerf.GcCount, GPerf.GcWorstMs);
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
		if (UBSNetPlayerComponent* Asker = GPerf.Asker.Get())
		{
			Asker->ClientLine(Line);
		}
		Busy.Reset();
		Frame.Reset();
	}

	void PerfTickStart(UWorld* World, ELevelTick, float)
	{
		if (GPerf.bActive && World == GPerf.World.Get())
		{
			const double Now = FPlatformTime::Seconds();
			if (GPerf.TickBegan > 0.0)
			{
				GPerf.FrameMs.Add(static_cast<float>((Now - GPerf.TickBegan) * 1000.0));
			}
			GPerf.TickBegan = Now;
		}
	}

	void PerfTickEnd(UWorld* World, ELevelTick, float)
	{
		// (A measure whose world is gone is ended at the next tick of any world, so its delegates are let go. The judge's
		// read online-next-10dec-12.)
		if (GPerf.bActive && !GPerf.World.IsValid())
		{
			PerfEnd();
			return;
		}
		if (!GPerf.bActive || World != GPerf.World.Get())
		{
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (GPerf.TickBegan > 0.0)
		{
			GPerf.BusyMs.Add(static_cast<float>((Now - GPerf.TickBegan) * 1000.0));
		}
		if (Now >= GPerf.Until)
		{
			PerfEnd();
		}
	}
}

bool FBSNetTools::TestsAllowed()
{
#if UE_BUILD_SHIPPING || BS_PUBLIC_BUILD
	return false;
#else
	static const bool bAllowed = FParse::Param(FCommandLine::Get(), TEXT("BSNetTests"));
	return bAllowed;
#endif
}

bool FBSNetTools::IsLineClean()
{
	// Nothing on the command line that loses packets, or delays one more than another (run_online.ps1 -Loss, -LagMin
	// and -LagMax; an even delay, -Lag, keeps every packet's order and is clean).
	static const bool bClean = []()
	{
		const TCHAR* Line = FCommandLine::Get();
		for (const TCHAR* Key : { TEXT("PktLoss="), TEXT("PktIncomingLoss="), TEXT("PktLagVariance="), TEXT("PktLagMin="), TEXT("PktLagMax="), TEXT("PktJitter="), TEXT("PktOrder="), TEXT("PktDup=") })
		{
			float Value = 0.f;
			if (FParse::Value(Line, Key, Value) && Value > 0.f)
			{
				return false;
			}
		}
		return true;
	}();
	return bClean;
}

bool FBSNetTools::IsLineUndelayed()
{
	// Clean, and no delay asked for either (run_online.ps1 -Lag gives PktLag; lane online, 12 Dec 2026).
	static const bool bUndelayed = []()
	{
		float Value = 0.f;
		return IsLineClean() && !(FParse::Value(FCommandLine::Get(), TEXT("PktLag="), Value) && Value > 0.f);
	}();
	return bUndelayed;
}

bool FBSNetTools::IsTestBlockName(const FString& Name)
{
	static const FString Prefix(TEXT("BSNetTestBlock_"));
	const int32 Digits = Name.Len() - Prefix.Len();
	if (Digits < 1 || Digits > 9 || !Name.StartsWith(Prefix, ESearchCase::CaseSensitive))
	{
		return false;
	}
	for (int32 Index = Prefix.Len(); Index < Name.Len(); ++Index)
	{
		// (The digits 0 to 9 themselves: FString::IsNumeric takes a sign and a point as well.)
		if (Name[Index] < TEXT('0') || Name[Index] > TEXT('9'))
		{
			return false;
		}
	}
	return true;
}

FString FBSNetTools::PutTestBlock(UWorld* World, const FVector& Center, const FRotator& Rotation, const FVector& Extent, bool bInstanced, bool bOff, const FString& Name, bool bGhost)
{
	if (AActor* Old = TestBlockHere.Get())
	{
		Old->Destroy();
	}
	TestBlockHere = nullptr;
	if (bOff || !World)
	{
		return FString();
	}
	// (Named alike on every machine that has it, and net-addressable by that name: a hero who stands on it has it as his
	// floor, and the server names his floor to every client; one it cannot name ("NOT Supported") leaves another
	// client's copy of him falling, and his own client unable to place him relative to it. Seen on 5 Dec 2026.)
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	if (!Name.IsEmpty())
	{
		Params.Name = FName(*Name);
		Params.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Required_ReturnNull;
	}
	AActor* Made = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Made)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNet: no test block could be made (its name %s is taken?)"), *Name);
		return FString();
	}
	if (!Name.IsEmpty())
	{
		Made->SetNetAddressable();
	}
	Made->FinishSpawning(FTransform::Identity);
	UPrimitiveComponent* Solid = nullptr;
	if (bInstanced)
	{
		// (The engine's cube is 100 cm a side about its middle: an instance scaled to the half size wanted.)
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UInstancedStaticMeshComponent* Instances = Cube ? NewObject<UInstancedStaticMeshComponent>(Made, TEXT("TestBlocks")) : nullptr;
		if (!Instances)
		{
			Made->Destroy();
			return FString();
		}
		Instances->SetStaticMesh(Cube);
		Solid = Instances;
	}
	else
	{
		UBoxComponent* Box = NewObject<UBoxComponent>(Made, TEXT("TestBlock"));
		Box->SetBoxExtent(Extent);
		Solid = Box;
	}
	Solid->SetCollisionObjectType(ECC_WorldStatic);
	// (A ghost has a body, so that the engine knows it as a hero's floor, and the body stops nothing.)
	Solid->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Solid->SetCollisionResponseToAllChannels(bGhost ? ECR_Ignore : ECR_Block);
	// Placed, and made static, before it is registered: a static thing as the world's rocks are. (A hero who stands
	// on it has it as his floor; a movable floor that his client does not have, as this machine's own block is to
	// every other, makes the engine's correction of his place relative to it, and his client then lets the
	// correction go by: "could not resolve the new relative movement base". A static floor's correction is a place
	// of the world, which his client takes. Seen on 5 Dec 2026.)
	if (UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(Solid))
	{
		Instances->AddInstance(FTransform(Rotation, Center, Extent / 50.0), true);
	}
	else
	{
		Solid->SetRelativeLocationAndRotation(Center, Rotation);
	}
	Solid->SetMobility(EComponentMobility::Static);
	if (!Name.IsEmpty())
	{
		Solid->SetNetAddressable();
	}
	Made->SetRootComponent(Solid);
	Solid->RegisterComponent();
	TestBlockHere = Made;
	TestBlockCenter = Center;
	return FString::Printf(TEXT("a solid %s %s at x=%.0f y=%.0f z=%.0f, turned pitch %.0f yaw %.0f, %.0f by %.0f by %.0f cm"), bInstanced ? TEXT("instance of an instanced mesh") : TEXT("block"),
		*Made->GetName(), Center.X, Center.Y, Center.Z, Rotation.Pitch, Rotation.Yaw, Extent.X * 2.0, Extent.Y * 2.0, Extent.Z * 2.0);
}

FString FBSNetTools::Side(const UWorld* World)
{
	if (FBSNet::IsDedicatedServer(World))
	{
		return TEXT("server");
	}
	if (FBSNet::IsJoinedClient(World))
	{
		const APlayerController* Controller = World->GetFirstPlayerController();
		const FString Name = Controller ? IBSHeroPawn::NameOf(Controller->GetPawn()) : FString();
		return TEXT("client:") + Word(Name);
	}
	return TEXT("single");
}

void FBSNetTools::TryAimOnSlope(const UWorld* World, const AActor* Asker, float Reach)
{
	if (!World || !Asker)
	{
		return;
	}
	const FCollisionObjectQueryParams Static(ECC_WorldStatic);
	const FCollisionQueryParams Params(TEXT("BSNetAimSlope"), false, Asker);
	const float Ball = FBSNetAimGround::Ball;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Ball);
	const FVector Middle = Asker->GetActorLocation();
	// The nearest place around him where the land slopes so many degrees, and nothing else solid is within 25 cm of
	// the spot (the search is about the land's own way out: a rock beside it would be asked instead).
	auto FindLand = [&](float LeastDegrees, float MostDegrees, FHitResult& OutHit, float& OutDegrees)
	{
		for (float Radius = 300.f; Radius <= Reach; Radius += 150.f)
		{
			for (int32 Step = 0; Step < 24; ++Step)
			{
				const FVector At = Middle + FRotator(0.f, Step * 15.f, 0.f).Vector() * Radius;
				FHitResult Hit;
				if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0.0, 0.0, 5000.0), At - FVector(0.0, 0.0, 5000.0), Static, Params) || Hit.bStartPenetrating
					|| !Hit.GetComponent() || !Hit.GetComponent()->IsA<ULandscapeHeightfieldCollisionComponent>())
				{
					continue;
				}
				const float Leans = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(Hit.ImpactNormal.Z), -1.f, 1.f)));
				if (Leans < LeastDegrees || Leans > MostDegrees || World->OverlapAnyTestByObjectType(Hit.ImpactPoint + Hit.ImpactNormal * 32.0, FQuat::Identity, Static, FCollisionShape::MakeSphere(25.f), Params))
				{
					continue;
				}
				OutHit = Hit;
				OutDegrees = Leans;
				return true;
			}
		}
		return false;
	};
	FHitResult Slope;
	float Degrees = 0.f;
	const bool bSloped = FindLand(20.f, 45.f, Slope, Degrees);
	// Both sides of the tolerance (UBSNetSettings::AimGroundAbove, 5 cm), straight down, on that slope and on land
	// that is nearly level: a place up to 5 cm under the land's surface is a place, and its ground is the surface over
	// it; one further under is none. (The judge's seventh read: before, a place 4 to 5 cm under was refused.)
	auto TryLimit = [&](const FHitResult& Land, float Leans, const TCHAR* What)
	{
		const float Limit = UBSNetSettings::Get()->AimGroundAbove;
		FString Told;
		int32 Right = 0;
		int32 Tried = 0;
		// (The limit itself is within it. Within: ground found within 5 cm of the surface over the place. Beyond: no
		// ground found at all, near or far: a place deeper under the land is in it, and no ground anywhere is its ground.)
		// (And 0.05 mm beyond it: the line that looks for the land over a place reaches 0.1 mm past the limit, and the land
		// it meets must lie within the limit itself. The judge's ninth read.)
		for (const float Under : { Limit - 3.f, Limit - 1.f, Limit - 0.4f, Limit - 0.1f, Limit, Limit + 0.005f, Limit + 0.1f, Limit + 0.4f, Limit + 1.f, Limit + 3.f })
		{
			const FVector Sent = Land.ImpactPoint - FVector(0.0, 0.0, Under);
			FBSNetAimGround Ground;
			const bool bGround = UBSNetCombatSubsystem::FindAimGround(World, Asker, Sent, Ground);
			const double Off = bGround ? FVector::Dist(Ground.Point, Land.ImpactPoint) : -1.0;
			const bool bPlace = bGround && Off <= 5.0;
			const bool bRight = Under <= Limit ? bPlace : !bGround;
			++Tried;
			Right += bRight ? 1 : 0;
			FBSNetRequests::Count(TEXT("combat.aim_limit_tried"));
			FBSNetRequests::Count(bRight ? TEXT("combat.aim_limit_right") : TEXT("combat.aim_limit_wrong"));
			Told += FString::Printf(TEXT(" [%.3f cm under: %s%s%s]"), Under, bGround ? *FString::Printf(TEXT("ground %.1f cm from the surface over it"), Off) : TEXT("no ground"),
				Ground.bUnder ? TEXT(", found under the surface") : TEXT(""), bRight ? TEXT("") : TEXT(": WRONG"));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetAim slope: the tolerance of %.0f cm under %s land (x=%.0f y=%.0f z=%.0f, %.0f degrees): %d of %d places sent straight under it were judged right (a place within it, none beyond it):%s"),
			Limit, What, Land.ImpactPoint.X, Land.ImpactPoint.Y, Land.ImpactPoint.Z, Leans, Right, Tried, *Told);
	};
	FHitResult Level;
	float LevelDegrees = 0.f;
	if (FindLand(0.f, 4.f, Level, LevelDegrees))
	{
		TryLimit(Level, LevelDegrees, TEXT("level"));
	}
	else
	{
		FBSNetRequests::Count(TEXT("combat.aim_level_none"));
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim slope: no level land (under 4 degrees), with nothing else solid beside it, within %.0f cm of x=%.0f y=%.0f"), Reach, Middle.X, Middle.Y);
	}
	if (bSloped)
	{
		TryLimit(Slope, Degrees, TEXT("sloping"));
	}
	if (!bSloped)
	{
		FBSNetRequests::Count(TEXT("combat.aim_slope_none"));
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim slope: no land that slopes 20 to 45 degrees, with nothing else solid beside it, within %.0f cm of x=%.0f y=%.0f"), Reach, Middle.X, Middle.Y);
		return;
	}
	const FVector On = Slope.ImpactPoint;
	const FVector Normal = Slope.ImpactNormal;
	int32 Tried = 0;
	int32 Found = 0;
	int32 OldRefused = 0;
	FString Said;
	for (const float Under : { -0.5f, 0.f, 0.3f, 0.6f, 0.9f, 2.f })
	{
		// A place sent for a circle: on the slope, half a centimetre over it, or so far under it along its normal (a
		// place a client's aim finds lies on the surface, a hair over or under it; up to 5 cm under is the tolerance).
		const FVector Sent = On - Normal * Under;
		FBSNetAimGround Ground;
		const bool bGround = UBSNetCombatSubsystem::FindAimGround(World, Asker, Sent, Ground);
		const double Off = bGround ? FVector::Dist(Ground.Point, On) : -1.0;
		const bool bFound = bGround && Off <= 5.0;
		// What the rule before 5 Dec 2026 did with the land: straight up by the same length. Where that spot is still
		// inside the slope, it found no place.
		const bool bOldRefused = Ground.Depth >= 0.f && Ground.bLand
			&& World->OverlapAnyTestByObjectType(Sent + FVector::UpVector * (Ground.Depth + Ball + 0.5f), FQuat::Identity, Static, Shape, Params);
		++Tried;
		Found += bFound ? 1 : 0;
		OldRefused += bOldRefused ? 1 : 0;
		FBSNetRequests::Count(TEXT("combat.aim_slope_tried"));
		if (bFound)
		{
			FBSNetRequests::Count(TEXT("combat.aim_slope_found"));
		}
		if (bOldRefused)
		{
			FBSNetRequests::Count(TEXT("combat.aim_slope_old_rule_refused"));
		}
		Said += FString::Printf(TEXT(" [%.1f cm under: %s%s; the ball %s; straight up it %s]"), Under,
			bGround ? *FString::Printf(TEXT("ground %.1f cm from the place on the slope"), Off) : TEXT("NO ground"), bGround && !bFound ? TEXT(", too far") : TEXT(""),
			Ground.Depth < 0.f ? (Ground.bUnder ? TEXT("touches nothing, and lies under the surface") : TEXT("touches nothing")) : *FString::Printf(TEXT("is %.2f cm from being out of %s, the way out z=%.2f%s"), Ground.Depth, Ground.bLand ? TEXT("the land") : TEXT("something else"), Ground.Out.Z, Ground.bRead ? TEXT(" (read from the land)") : Ground.bTurned ? TEXT(" (turned round)") : TEXT("")),
			bOldRefused ? TEXT("would have begun inside the slope") : TEXT("would have found it too"));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetAim slope: the land at x=%.0f y=%.0f z=%.0f slopes %.0f degrees (its normal x=%.2f y=%.2f z=%.2f): ground found for %d of %d places sent on it; the rule that left the land straight up would have refused %d of them:%s"),
		On.X, On.Y, On.Z, Degrees, Normal.X, Normal.Y, Normal.Z, Found, Tried, OldRefused, *Said);
}

bool FBSNetTools::See(const UWorld* World, const FString& TagAndExpectations, bool bWrite, const TCHAR* Prefix, int32 ZoneLinesAtWord)
{
	if (!World)
	{
		return false;
	}
	bool bAllHold = true;
	FString Tag;
	FString Who;
	FFields Expected;
	ReadExpectations(TagAndExpectations, Tag, Who, Expected);
	const FString Here = Side(World);
	const bool bServer = World->GetNetMode() == NM_DedicatedServer || World->GetNetMode() == NM_ListenServer;
	int32 Heroes = 0;
	bool bFound = false;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const ACharacter* Hero = *It;
		if (!IsPlayersHero(Hero))
		{
			continue;
		}
		++Heroes;
		const FFields Fields = DescribeHero(Hero);
		FString Line;
		for (const TPair<FString, FString>& Field : Fields)
		{
			Line += FString::Printf(TEXT(" %s=%s"), *Field.Key, *Field.Value);
		}
		if (bWrite)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s %s %s%s"), Prefix, *Tag, *Here, *Line);
		}
		if (Who.IsEmpty() || *Find(Fields, TEXT("who")) != Who)
		{
			continue;
		}
		bFound = true;
		for (const TPair<FString, FString>& Pair : Expected)
		{
			// riding=1: the word itself. x_over=-63000, z_under=3200: a number of the line against a number.
			FString Key = Pair.Key;
			const int32 How = Key.RemoveFromEnd(TEXT("_over")) ? 1 : Key.RemoveFromEnd(TEXT("_under")) ? -1 : 0;
			const FString* Is = Find(Fields, Key);
			// (A word this machine cannot say, "na", is no fault of the hero: a server draws no bodies.)
			const bool bYes = Is && (*Is == TEXT("na") || (How > 0 ? FCString::Atod(**Is) > FCString::Atod(*Pair.Value) : How < 0 ? FCString::Atod(**Is) < FCString::Atod(*Pair.Value) : *Is == Pair.Value));
			bAllHold &= bYes;
			if (!bWrite)
			{
				continue;
			}
			if (bYes)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s %s=%s: yes"), *Tag, *Here, *Who, *Pair.Key, *Pair.Value);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s %s=%s: NO (it is %s)"), *Tag, *Here, *Who, *Pair.Key, *Pair.Value, Is ? **Is : TEXT("not a word of the line"));
			}
		}
	}
	if (!Who.IsEmpty() && !bFound)
	{
		bAllHold = false;
	}
	if (!bWrite)
	{
		return bAllHold;
	}
	const AGameStateBase* GameState = World->GetGameState();
	// zone: the Zone lines of chat the server has sent on when it wrote its line and sent each client the word, and on a
	// client those it had heard when that word came (ZoneLinesAtWord: it writes its line later, once it shows what the
	// server named, and a line sent after the word may have come by then). The lines and the word come in order on the
	// player's one reliable channel, and Zone reaches every player, so the three are the same (net_see.py compares
	// them; the judge's seventh read of the chat, and run c72wlag, where a window heard a line sent 0.7 s after the word
	// before it wrote its own).
	const int32 ZoneLines = ZoneLinesAtWord >= 0 ? ZoneLinesAtWord : FBSNetRequests::Counts.FindRef(bServer ? TEXT("chat.zone_lines") : TEXT("heard.chat.zone"));
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetSee %s %s players=%d heroes=%d zone=%d"), *Tag, *Here, CountPlayers(GameState), Heroes, ZoneLines);
	if (!Who.IsEmpty() && !bFound)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s: NO (no hero of that name is here)"), *Tag, *Here, *Who);
	}
	return bAllHold;
}

AActor* FBSNetTools::NearestUnit(const UWorld* World, const FString& Name, const FVector& Eye)
{
	UBSCombatSubsystem* Combat = World ? UBSCombatSubsystem::Get(World) : nullptr;
	TArray<UBSCombatComponent*> Units;
	if (Combat)
	{
		Combat->GetUnits(Units);
	}
	AActor* Found = nullptr;
	double Nearest = FMath::Square(20000.0);
	for (const UBSCombatComponent* Each : Units)
	{
		const double Distance = Each ? FVector::DistSquared(Each->GetUnitLocation(), Eye) : 0.0;
		if (Each && Word(Each->GetUnitName()) == Name && Distance < Nearest)
		{
			Nearest = Distance;
			Found = Each->GetOwner();
		}
	}
	return Found;
}

bool FBSNetTools::Unit(const UWorld* World, const FString& TagNameAndExpectations, const FVector& Eye, bool bWrite, const AActor* Chosen, bool bChosen)
{
	if (!World)
	{
		return false;
	}
	// "<tag> <name> key=value ...": the unit of that name nearest Eye, as this machine has it.
	TArray<FString> Words;
	TagNameAndExpectations.ParseIntoArrayWS(Words);
	const FString Tag = Words.IsValidIndex(0) ? Words[0] : FString(TEXT("untagged"));
	const FString Name = Words.IsValidIndex(1) ? Words[1] : FString();
	const FString Here = Side(World);
	// The one the server chose, if it said: only that one (not on this machine: NO); else the nearest of the name.
	const UBSCombatComponent* Found = UBSCombatSubsystem::GetCombatOf(bChosen ? Chosen : NearestUnit(World, Name, Eye));
	if (!Found && bChosen)
	{
		if (bWrite)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s: NO (the unit the server chose is not on this machine)"), *Tag, *Here, *Name);
		}
		return false;
	}
	if (!Found)
	{
		if (bWrite)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s: NO (no unit of that name within 200 m here)"), *Tag, *Here, *Name);
		}
		return false;
	}
	FFields Fields;
	Fields.Emplace(TEXT("who"), Word(Found->GetUnitName()));
	Fields.Emplace(TEXT("kind"), Word(!Found->GetCreatureId().IsNone() ? Found->GetCreatureId().ToString() : Found->GetClassId().ToString()));
	const AActor* Owner = Found->GetOwner();
	if (const UBSNetUnitComponent* Net = Owner ? Owner->FindComponentByClass<UBSNetUnitComponent>() : nullptr)
	{
		AddPairs(Fields, Net->DescribeState());
	}
	const IBSCombatBrain* Brain = Cast<IBSCombatBrain>(Owner);
	Fields.Emplace(TEXT("state"), Brain ? StaticEnum<EBSCreatureState>()->GetNameStringByValue(static_cast<int64>(Brain->GetState())) : FString(TEXT("none")));
	const FVector At = Found->GetUnitLocation();
	Fields.Emplace(TEXT("x"), FString::Printf(TEXT("%.0f"), At.X));
	Fields.Emplace(TEXT("y"), FString::Printf(TEXT("%.0f"), At.Y));
	Fields.Emplace(TEXT("z"), FString::Printf(TEXT("%.0f"), At.Z));
	Fields.Emplace(TEXT("yaw"), FString::Printf(TEXT("%.0f"), Owner ? Owner->GetActorRotation().Yaw : 0.0));
	Fields.Emplace(TEXT("speed"), FString::Printf(TEXT("%.0f"), Owner ? Owner->GetVelocity().Size2D() : 0.0));
	FString Line;
	for (const TPair<FString, FString>& Field : Fields)
	{
		Line += FString::Printf(TEXT(" %s=%s"), *Field.Key, *Field.Value);
	}
	bool bAllHold = true;
	if (bWrite)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetUnit %s %s%s"), *Tag, *Here, *Line);
	}
	for (int32 Index = 2; Index < Words.Num(); ++Index)
	{
		FString Key;
		FString Value;
		if (!Words[Index].Split(TEXT("="), &Key, &Value))
		{
			continue;
		}
		const int32 How = Key.RemoveFromEnd(TEXT("_over")) ? 1 : Key.RemoveFromEnd(TEXT("_under")) ? -1 : 0;
		const FString* Is = Find(Fields, Key);
		const bool bYes = Is && (How > 0 ? FCString::Atod(**Is) > FCString::Atod(*Value) : How < 0 ? FCString::Atod(**Is) < FCString::Atod(*Value) : *Is == Value);
		bAllHold &= bYes;
		if (!bWrite)
		{
			continue;
		}
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s %s: yes"), *Tag, *Here, *Name, *Words[Index]);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s %s: NO (it is %s)"), *Tag, *Here, *Name, *Words[Index], Is ? **Is : TEXT("not a word of the line"));
		}
	}
	return bAllHold;
}

bool FBSNetTools::AddTestText(const FString& Word, FString& Text)
{
	// t:<words>, tn:<count>, tc:<code>[x<count>]: words with _ for a space; so many letters a; a character by its code,
	// so many times (a code past U+FFFF as its pair of halves, and a half's own code as that half alone).
	if (Word.StartsWith(TEXT("t:")))
	{
		Text += Word.RightChop(2).Replace(TEXT("_"), TEXT(" "));
		return true;
	}
	if (Word.StartsWith(TEXT("tn:")))
	{
		Text += FString::ChrN(FMath::Clamp(FCString::Atoi(*Word.RightChop(3)), 0, 4000), TEXT('a'));
		return true;
	}
	if (!Word.StartsWith(TEXT("tc:")))
	{
		return false;
	}
	FString CodeWord = Word.RightChop(3);
	FString TimesWord(TEXT("1"));
	CodeWord.Split(TEXT("x"), &CodeWord, &TimesWord);
	const uint32 Code = static_cast<uint32>(FMath::Clamp(FCString::Atoi(*CodeWord), 1, 0x10FFFF));
	const int32 Repeat = FMath::Clamp(FCString::Atoi(*TimesWord), 1, 4000);
	for (int32 Each = 0; Each < Repeat; ++Each)
	{
		if (Code > 0xFFFF)
		{
			Text.AppendChar(static_cast<TCHAR>(0xD800 + ((Code - 0x10000) >> 10)));
			Text.AppendChar(static_cast<TCHAR>(0xDC00 + ((Code - 0x10000) & 0x3FF)));
		}
		else
		{
			Text.AppendChar(static_cast<TCHAR>(Code));
		}
	}
	return true;
}

void FBSNetTools::HoldScriptFor(UWorld* World, const FString& Tag)
{
	IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr;
	if (!Keys || Tag.IsEmpty())
	{
		return;
	}
	// What a world that is gone asked is forgotten; another world that still runs in this program keeps its own.
	for (auto It = AskedSnapshots.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			OpenSnapshots.Remove(*It);
			It.RemoveCurrent();
		}
	}
	const FSnapshotAsk Ask(World, Tag);
	if (AskedSnapshots.Contains(Ask))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s asked once: NO (this world's script asked for a snapshot of that tag before; a wait for it could be answered by the first)"), *Tag, *Side(World));
		return;
	}
	OpenSnapshots.Add(Ask, FPlatformTime::Seconds() + SeeHoldMost);
	AskedSnapshots.Add(Ask);
	const FString Here = Side(World);
	Keys->HoldTestUntil([Ask]() { return !OpenSnapshots.Contains(Ask); }, SeeHoldGap, SeeHoldMost, FString::Printf(TEXT("every client's lines of the snapshot %s"), *Tag),
		[Ask, Tag, Here]()
		{
			OpenSnapshots.Remove(Ask);
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s every client wrote it in time: NO (not within %.0f s of the ask; the script went on)"), *Tag, *Here, SeeHoldMost);
		});
}

void FBSNetTools::WaitForSnapshot(UWorld* World, const FString& Tag)
{
	IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr;
	const FSnapshotAsk Ask(World, Tag);
	if (!Keys || !AskedSnapshots.Contains(Ask))
	{
		// (A misspelt tag, or one the other client's script asked for, would otherwise wait for nothing and pass.)
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s BSNetSeeWait: NO (%s)"), *Tag, *Side(World),
			Keys ? TEXT("this client's script asked for no snapshot of that tag") : TEXT("no test script runs here"));
		return;
	}
	const double* Until = OpenSnapshots.Find(Ask);
	if (!Until)
	{
		// Written by every client already, or given up (its NO is written).
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetSeeWait %s: nothing to wait for (every client has written it, or its wait is over)"), *Tag);
		return;
	}
	// From this line's time at once (no gap). The snapshot's own hold gives up at *Until, writes the NO and takes the
	// ask away, which ends this wait too; the second more only makes sure that hold is the one that gives up.
	Keys->HoldTestUntil([Ask]() { return !OpenSnapshots.Contains(Ask); }, 0.f, FMath::Max(static_cast<float>(*Until - FPlatformTime::Seconds()), 0.f) + 1.f,
		FString::Printf(TEXT("every client's lines of the snapshot %s, before the next step"), *Tag));
}

TSharedPtr<FBSNetTools::FRemoteWord> FBSNetTools::RemoteWord;
int32 FBSNetTools::OtherWordsOpen = 0;
int32 FBSNetTools::ShownAsked = 0;
TSet<int32> FBSNetTools::ShownOpen;
int32 FBSNetTools::SkillReadyAsked = 0;
int32 FBSNetTools::SkillReadyHeard = 0;
bool FBSNetTools::bSkillReadyAnswer = false;
TWeakObjectPtr<UWorld> FBSNetTools::TogetherWorld;
int32 FBSNetTools::TogetherAsked = 0;
int32 FBSNetTools::TogetherAnswer = 0;
TWeakObjectPtr<AActor> FBSNetTools::TestBlockHere;
FVector FBSNetTools::TestBlockCenter = FVector::ZeroVector;

bool FBSNetTools::IsShownOpenUpTo(int32 Upto)
{
	for (const int32 Open : ShownOpen)
	{
		if (Open <= Upto)
		{
			return true;
		}
	}
	return false;
}

namespace BSNetTogether
{
	/** A meeting of BSNetStartTogether on the server: how many players' scripts it waits for (its first asker's
	 *  number), those that have come, and which making of a meeting under that number it is (its deadline knows it
	 *  by that). */
	struct FMeeting
	{
		int32 Players = 0;
		TArray<TWeakObjectPtr<UBSNetPlayerComponent>> Waiting;
		int32 Made = 0;
		double Deadline = 0.0;   // by the real clock: a join after it fails the meeting, whether or not its ticker came
		bool bHeld = false;      // all came to it while a test's use of a skill was pending (counted once: net.together_held)
	};

	/** The players still here at a meeting (one that left is not counted). */
	int32 LiveAt(const FMeeting& Meeting)
	{
		return Meeting.Waiting.FilterByPredicate([](const TWeakObjectPtr<UBSNetPlayerComponent>& Each) { return Each.IsValid(); }).Num();
	}

	TMap<int32, FMeeting>& Meetings()
	{
		static TMap<int32, FMeeting> All;
		return All;
	}

	/** The meetings that are over in this run (gone on or failed): a number is held once, never made again. */
	TSet<int32>& Closed()
	{
		static TSet<int32> All;
		return All;
	}

	/** The players who left are let go of, and a meeting nobody waits at any more is over: its number is closed, so a
	 *  later join never makes it again with a fresh deadline. (A script that gave up waiting has said so, and is off
	 *  its meeting already: LeaveTogether.) */
	void Prune()
	{
		for (auto It = Meetings().CreateIterator(); It; ++It)
		{
			It->Value.Waiting.RemoveAll([](const TWeakObjectPtr<UBSNetPlayerComponent>& Each) { return !Each.IsValid(); });
			if (It->Value.Waiting.Num() == 0)
			{
				Closed().Add(It->Key);
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: meeting %d: nobody waits there any more; it is over"), It->Key);
				It.RemoveCurrent();
			}
		}
	}

	/** The meeting's one outcome, told to every player's script that waits there; then it is over. */
	void End(int32 Meeting, bool bGo, const FString& Why)
	{
		// (Its number is held from now on, whether or not a meeting was open under it.)
		if (Meeting >= 1)
		{
			Closed().Add(Meeting);
		}
		const FMeeting* Found = Meetings().Find(Meeting);
		if (!Found)
		{
			return;
		}
		int32 Told = 0;
		for (const TWeakObjectPtr<UBSNetPlayerComponent>& Each : Found->Waiting)
		{
			if (UBSNetPlayerComponent* Part = Each.Get())
			{
				Part->ClientStartTogether(Meeting, bGo);
				++Told;
			}
		}
		if (bGo)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: meeting %d: %d players' scripts go on together"), Meeting, Told);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect together_%d server %d players' scripts at the line: NO (%s; the %d waiting there are told it failed)"), Meeting, Found->Players, *Why, Told);
		}
		Closed().Add(Meeting);
		Meetings().Remove(Meeting);
	}
}

void FBSNetTools::JoinTogether(UBSNetPlayerComponent* Asker, int32 Players, int32 Meeting)
{
	// (Each meeting by its number, on this server (one server, one world, one run): an ask or an answer of one meeting
	// never counts at another. A player who left no longer counts, and one who asks twice counts once.)
	BSNetTogether::Prune();
	if (!Asker)
	{
		return;
	}
	if (Players < 2 || Players > TogetherMostPlayers || Meeting < 1)
	{
		// (A headcount out of range: the asker is told its meeting failed, and so is a meeting open under that number.)
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect together_%d server %d players' scripts at the line: NO (a script asked for %d players, where 2 to %d are allowed)"),
			Meeting, Players, Players, TogetherMostPlayers);
		// (Told once: an asker that already waits at that meeting is told by End, with the rest.)
		const BSNetTogether::FMeeting* Open = BSNetTogether::Meetings().Find(Meeting);
		const bool bWaitsThere = Open && Open->Waiting.Contains(TWeakObjectPtr<UBSNetPlayerComponent>(Asker));
		BSNetTogether::End(Meeting, false, FString::Printf(TEXT("a script asked for %d players"), Players));
		if (!bWaitsThere)
		{
			Asker->ClientStartTogether(Meeting, false);
		}
		return;
	}
	if (BSNetTogether::Closed().Contains(Meeting))
	{
		// (A meeting is held once in a run: a script that comes to one that is over is told it failed.)
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect together_%d server %d players' scripts at the line: NO (a script came to meeting %d after it was over)"), Meeting, Players, Meeting);
		Asker->ClientStartTogether(Meeting, false);
		return;
	}
	const double Now = FPlatformTime::Seconds();
	BSNetTogether::FMeeting* Found = BSNetTogether::Meetings().Find(Meeting);
	if (!Found)
	{
		static int32 Making = 0;
		Found = &BSNetTogether::Meetings().Add(Meeting);
		Found->Players = Players;
		Found->Made = ++Making;
		Found->Deadline = Now + TogetherMost;
		// Its deadline, by the server's real clock: then it fails for everyone waiting there.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Meeting, Made = Found->Made](float) -> bool
		{
			const BSNetTogether::FMeeting* Still = BSNetTogether::Meetings().Find(Meeting);
			if (Still && Still->Made == Made)
			{
				// (By what happened: all came and a test's use of a skill held it, all of them still here; or not all came, or
				// one left.)
				BSNetTogether::End(Meeting, false, Still->bHeld && BSNetTogether::LiveAt(*Still) >= Still->Players
					? FString::Printf(TEXT("all %d players' scripts came to it, but a pending use of a skill for a test held it past its deadline (%.0f s)"), Still->Players, FBSNetTools::TogetherMost)
					: FString::Printf(TEXT("not all %d players' scripts came to it within %.0f s, or one left (%d there now)"), Still->Players, FBSNetTools::TogetherMost, BSNetTogether::LiveAt(*Still)));
			}
			return false;
		}), TogetherMost);
	}
	Found->Waiting.AddUnique(Asker);
	if (Now > Found->Deadline)
	{
		// (The deadline is kept on every join too, not only when its ticker comes: a join after it fails the meeting.)
		BSNetTogether::End(Meeting, false, FString::Printf(TEXT("a script came to it %.1f s after its deadline"), Now - Found->Deadline));
		return;
	}
	if (Found->Players != Players)
	{
		// (One headcount, the first asker's: a script that says another fails the meeting for all, before it counts.)
		BSNetTogether::End(Meeting, false, FString::Printf(TEXT("a script asked for %d players at a meeting its first asker made for %d"), Players, Found->Players));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: meeting %d: %d of %d players' scripts have come to the line"), Meeting, Found->Waiting.Num(), Found->Players);
	RecheckTogether();
}

void FBSNetTools::RecheckTogether()
{
	// (A meeting all have come to goes on, unless a player waiting there still has a use of BSNetSkillNear pending: the
	// scripts after it read what that use did. Only players still here count (Prune lets go of those who left), and only
	// before its deadline: one that all came to, held past its deadline by such a use, fails.)
	BSNetTogether::Prune();
	const double Now = FPlatformTime::Seconds();
	TArray<int32> Ready;
	TArray<int32> Late;
	for (TPair<int32, BSNetTogether::FMeeting>& Each : BSNetTogether::Meetings())
	{
		if (Each.Value.Waiting.Num() < Each.Value.Players)
		{
			continue;
		}
		if (Now > Each.Value.Deadline)
		{
			Late.Add(Each.Key);
			continue;
		}
		const bool bPending = Each.Value.Waiting.ContainsByPredicate([](const TWeakObjectPtr<UBSNetPlayerComponent>& Part) { return Part.IsValid() && Part->IsNearPending(); });
		if (bPending)
		{
			if (!Each.Value.bHeld)
			{
				// (Once a meeting: another player's use that ends while it waits looks at it again.)
				Each.Value.bHeld = true;
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: meeting %d: all have come; it goes on when the server's pending use of a skill for a test is over"), Each.Key);
				FBSNetRequests::Count(TEXT("net.together_held"));
			}
			continue;
		}
		Ready.Add(Each.Key);
	}
	for (const int32 Meeting : Ready)
	{
		BSNetTogether::End(Meeting, true, FString());
	}
	for (const int32 Meeting : Late)
	{
		const BSNetTogether::FMeeting* Was = BSNetTogether::Meetings().Find(Meeting);
		// (Not held: all came before its deadline, which the join checks, and it passed in the moment before this look,
		// right after the last one came.)
		BSNetTogether::End(Meeting, false, Was && Was->bHeld ? FString(TEXT("all came to it, but a pending use of a skill for a test held it past its deadline"))
			: FString(TEXT("all came to it, but its deadline passed before it could go on")));
	}
}

void FBSNetTools::QuitScript(UWorld* World, const FString& Why)
{
	APlayerController* Mine = World ? World->GetFirstPlayerController() : nullptr;
	IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Mine);
	const bool bSkipped = Keys && Keys->SkipTestTo(TEXT("quit"), 0.5f);
	if (bSkipped)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: %s; this script goes on at its quit line"), *Why);
		return;
	}
	// (No quit line: none of its later lines may run. They are held for good, so the script never ends, and the run
	// fails on this error and on its runner's time.)
	UE_LOG(LogBrokenSky, Error, TEXT("BSNetStartTogether: %s, and this script has no quit line to go on at: none of its later lines is run"), *Why);
	if (Keys)
	{
		Keys->HoldTestUntil([]() { return false; }, 0.f, 1.0e7f, TEXT("nothing more: a meeting of this script failed and it has no quit line"));
	}
}

void FBSNetTools::LeaveTogether(UBSNetPlayerComponent* Asker, int32 Meeting)
{
	using namespace BSNetTogether;
	if (FMeeting* Found = Meetings().Find(Meeting))
	{
		Found->Waiting.Remove(TWeakObjectPtr<UBSNetPlayerComponent>(Asker));
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetStartTogether: meeting %d: a player's script gave up waiting there; %d of %d wait"), Meeting, Found->Waiting.Num(), Found->Players);
	}
	Prune();
}

void FBSNetTools::AnswerSkillReady(UWorld* World, UBSNetPlayerComponent* Asker, int32 Number, int32 Slot)
{
	const APlayerController* Controller = Asker ? Asker->GetOwner<APlayerController>() : nullptr;
	UBSCombatComponent* Unit = Controller ? UBSCombatSubsystem::GetCombatOf(Controller->GetPawn()) : nullptr;
	FBSSkillSpec Skill;
	if (!World || !Asker || !Unit || !Unit->GetSkillInSlot(Slot, Skill) || Skill.Id.IsNone())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSNetSkillReady: no hero, unit or skill in slot %d to ask about: answered not ready"), Slot);
		if (Asker)
		{
			Asker->ClientSkillReady(Number, false);
		}
		return;
	}
	const FString Name = Unit->GetUnitName();
	const FName SkillId = Skill.Id;
	const float OwnAtAsk = Unit->GetOwnCooldownLeft(SkillId);
	const float PauseAtAsk = Unit->GetGlobalCooldownLeft();
	const double Began = FPlatformTime::Seconds();
	const double WorldBegan = World->GetTimeSeconds();
	const TWeakObjectPtr<UBSNetPlayerComponent> WeakAsker = Asker;
	const TWeakObjectPtr<UBSCombatComponent> WeakUnit = Unit;
	const TWeakObjectPtr<UWorld> WeakWorld = World;
	// True once answered (or nobody is left to answer). The log says how far the world's clock went meanwhile: less
	// than the real time when frames stood still.
	auto Answer = [=]() -> bool
	{
		UBSNetPlayerComponent* Told = WeakAsker.Get();
		const UBSCombatComponent* Each = WeakUnit.Get();
		const UWorld* Here = WeakWorld.Get();
		if (!Told || !Each || !Here)
		{
			return true;
		}
		const bool bReady = Each->GetOwnCooldownLeft(SkillId) <= 0.f && Each->GetGlobalCooldownLeft() <= 0.f;
		const double Waited = FPlatformTime::Seconds() - Began;
		if (!bReady && Waited < SkillReadyMost)
		{
			return false;
		}
		if (bReady)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetSkillReady: %s's slot %d (%s) is ready on the server after %.2f s, %.2f s by its clock (at the ask %.2f s of its cooldown and %.2f s of the pause were left)"),
				*Name, Slot, *SkillId.ToString(), Waited, Here->GetTimeSeconds() - WorldBegan, OwnAtAsk, PauseAtAsk);
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("BSNetSkillReady: %s's slot %d (%s) is still not ready on the server after %.2f s, %.2f s by its clock (%.2f s of its cooldown and %.2f s of the pause left): answered not ready"),
				*Name, Slot, *SkillId.ToString(), Waited, Here->GetTimeSeconds() - WorldBegan, Each->GetOwnCooldownLeft(SkillId), Each->GetGlobalCooldownLeft());
		}
		Told->ClientSkillReady(Number, bReady);
		return true;
	};
	if (!Answer())
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Answer](float) { return !Answer(); }));
	}
}

void FBSNetTools::NoteSnapshotsWritten(UWorld* World, const FString& Tag)
{
	// The server's word reaches the player's part of the world that asked: only that world's ask is answered. Written
	// in time, or not at all: an answer after the time is late whenever the script looks (its hold gives up, a NO).
	const FSnapshotAsk Ask(World, Tag);
	if (const double* Until = OpenSnapshots.Find(Ask); Until && FPlatformTime::Seconds() <= *Until)
	{
		OpenSnapshots.Remove(Ask);
	}
}

void FBSNetTools::WriteWhenShown(UWorld* World, bool bUnit, const FString& Args, const AActor* Chosen, bool bChosenSent, const TCHAR* Prefix)
{
	if (!World)
	{
		return;
	}
	const double BeganReal = FPlatformTime::Seconds();
	const double BeganWorld = World->GetTimeSeconds();
	const uint64 BeganFrame = GFrameCounter;
	// The Zone lines heard when the server's word came: the snapshot's count line is the moment of the word (See).
	const int32 ZoneLinesAtWord = FBSNetRequests::Counts.FindRef(TEXT("heard.chat.zone"));
	FString Tag;
	Args.Split(TEXT(" "), &Tag, nullptr);
	Tag = Tag.IsEmpty() ? Args : Tag;
	TWeakObjectPtr<UWorld> Weak(World);
	// The unit the server named, looked up again on every try: one that is gone meanwhile is no longer there.
	TWeakObjectPtr<const AActor> WeakChosen(Chosen);
	// (Numbered: a picture asked meanwhile waits for this line, and one asked later does not.)
	const int32 Shown = ++ShownAsked;
	ShownOpen.Add(Shown);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, WeakChosen, bChosenSent, bUnit, Args, Tag, BeganReal, BeganWorld, BeganFrame, Prefix, ZoneLinesAtWord, Shown](float) -> bool
	{
		const UWorld* Here = Weak.Get();
		if (!Here)
		{
			ShownOpen.Remove(Shown);
			return false;
		}
		const UBSNetSettings* Settings = UBSNetSettings::Get();
		const double Waited = Here->GetTimeSeconds() - BeganWorld;
		const uint64 Frames = GFrameCounter - BeganFrame;
		// A few frames and a moment at least: what left the server in the same frame as its word is shown by then. (And by
		// the real clock too, a deadline: a world whose clock stood still could not hold the line, nor a picture, for ever.)
		const bool bRealOver = FPlatformTime::Seconds() - BeganReal > ShownMostRealSeconds;
		if (!bRealOver && (Frames < 3 || Waited < Settings->SeeLeastSeconds))
		{
			return true;
		}
		const APlayerController* Controller = Here->GetFirstPlayerController();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		const FVector Eye = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		const bool bShown = bUnit ? Unit(Here, Args, Eye, false, WeakChosen.Get(), bChosenSent) : See(Here, Args, false, Prefix);
		if (!bShown && !bRealOver && Waited < Settings->SeeSettleSeconds)
		{
			return true;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetShown %s %s after %.0f ms, %llu frames%s"), *Tag, *Side(Here), (FPlatformTime::Seconds() - BeganReal) * 1000.0, Frames,
			bShown ? TEXT("") : TEXT(": what the script expects was not all shown in that time"));
		if (bUnit)
		{
			Unit(Here, Args, Eye, true, WeakChosen.Get(), bChosenSent);
		}
		else
		{
			See(Here, Args, true, Prefix, ZoneLinesAtWord);
		}
		// The server counts the clients that wrote, and tells the one who asked when all have (HoldScriptFor).
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(Here))
		{
			Part->ServerTest(TEXT("shown"), Tag);
		}
		ShownOpen.Remove(Shown);
		return false;
	}));
}

void FBSNetTools::Guard(const UWorld* World, const FString& TagAndExpectations, TArray<FString>& OutLines)
{
	if (!World)
	{
		return;
	}
	FString Tag;
	FString Who;
	FFields Expected;
	ReadExpectations(TagAndExpectations, Tag, Who, Expected);
	bool bFound = false;
	// (Every hero's counts at every guard line, by its tag: <count>_since=n is the rise since the line since=<tag>
	// names, of that hero. A _since without since=, or naming no earlier line of that hero, is a NO: never a rise
	// from nothing, and never from a line in between.)
	// (The history belongs to one world, the run's: a world made again starts with none. A line written more than once
	// under one tag, for one hero, keeps its first counts and is no baseline: Twice.)
	static TMap<FString, TMap<FString, int32>> Kept;
	static TSet<FString> Twice;
	static TWeakObjectPtr<const UWorld> KeptIn;
	if (KeptIn.Get() != World)
	{
		Kept.Reset();
		Twice.Reset();
		KeptIn = World;
	}
	FString Since;
	int32 SinceWords = 0;
	for (int32 Index = Expected.Num() - 1; Index >= 0; --Index)
	{
		if (Expected[Index].Key == TEXT("since"))
		{
			Since = Expected[Index].Value;
			++SinceWords;
			Expected.RemoveAt(Index);
		}
	}
	TArray<TPair<FString, TMap<FString, int32>>> Keep;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const ACharacter* Hero = *It;
		const UBSHeroMovementComponent* Move = IsPlayersHero(Hero) ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
		if (!Move)
		{
			continue;
		}
		const FString Name = Word(IBSHeroPawn::NameOf(Hero));
		FString Counts = Move->DescribeChecks();
		// The gallop's charge as the server counts it, in percent, and whether the panel's endless stamina keeps it full
		// there (ServerGallopEndless): a client's bar is its own count, and only this line shows the server's.
		if (const UBSNetHeroComponent* NetHero = Hero->FindComponentByClass<UBSNetHeroComponent>())
		{
			Counts += FString::Printf(TEXT(" gallop_charge_pct=%d gallop_endless=%d"), FMath::RoundToInt32(NetHero->GetServerGallopCharge() * 100.f),
				NetHero->IsServerGallopEndless() ? 1 : 0);
		}
		OutLines.Add(FString::Printf(TEXT("BSNetGuard %s who=%s %s"), *Tag, *Name, *Counts));
		// refused_over=0, wall_under=1, speed=0: a count of the line against a number.
		TMap<FString, int32> Numbers;
		TArray<FString> Pairs;
		Counts.ParseIntoArrayWS(Pairs);
		for (const FString& Pair : Pairs)
		{
			FString Key;
			FString Value;
			if (Pair.Split(TEXT("="), &Key, &Value))
			{
				Numbers.Add(Key, FCString::Atoi(*Value));
			}
		}
		Keep.Emplace(Tag + TEXT(" ") + Name, Numbers);
		if (Who.IsEmpty() || Name != Who)
		{
			continue;
		}
		bFound = true;
		const FString SinceKey = Since + TEXT(" ") + Name;
		const bool bBaseTwice = Twice.Contains(SinceKey);
		const TMap<FString, int32>* Before = Since.IsEmpty() || SinceWords > 1 || bBaseTwice ? nullptr : Kept.Find(SinceKey);
		const FString NoBase = SinceWords > 1 ? FString::Printf(TEXT("%d since= words on the line"), SinceWords)
			: bBaseTwice ? FString::Printf(TEXT("the line since=%s of %s was written more than once"), *Since, *Who)
			: FString::Printf(TEXT("no line since=%s of %s before it"), Since.IsEmpty() ? TEXT("<none>") : *Since, *Who);
		for (const TPair<FString, FString>& Pair : Expected)
		{
			FString Key = Pair.Key;
			// <count>_since (last): its rise since the line since=<tag> names, of this hero; not the count itself.
			const bool bSince = Key.RemoveFromEnd(TEXT("_since"));
			int32 How = 0;
			if (Key.RemoveFromEnd(TEXT("_over")))
			{
				How = 1;
			}
			else if (Key.RemoveFromEnd(TEXT("_under")))
			{
				How = -1;
			}
			// <key>_clean (before _over or _under): judged only in a run whose line is clean or evenly delayed; where
			// packets are lost or unevenly delayed on purpose the count is written and not judged (BSNetSent's rule): the
			// line says "skipped", and is counted apart from yes and NO.
			const bool bCleanOnly = Key.RemoveFromEnd(TEXT("_clean"));
			const int32* Count = Numbers.Find(Key);
			const int32* Then = bSince && Before ? Before->Find(Key) : nullptr;
			const int32 Rise = Count ? *Count - (Then ? *Then : 0) : 0;
			const int32* Is = Count && (!bSince || Then) ? &Rise : nullptr;
			const FString Why = Is ? FString::FromInt(*Is) : Count ? NoBase : FString(TEXT("not a count of the line"));
			// (A rise names its baseline in its verdict: net_see holds it to the script's since=.)
			const FString Base = bSince ? FString::Printf(TEXT("since=%s "), Since.IsEmpty() ? TEXT("<none>") : *Since) : FString();
			const int32 Wanted = FCString::Atoi(*Pair.Value);
			const bool bYes = Is && (How > 0 ? *Is > Wanted : How < 0 ? *Is < Wanted : *Is == Wanted);
			if (bCleanOnly && Is && !FBSNetTools::IsLineClean())
			{
				OutLines.Add(FString::Printf(TEXT("BSNetExpect %s server %s %s%s=%s: skipped (not judged: this run's line loses or unevenly delays packets on purpose; it is %d)"), *Tag, *Who, *Base, *Pair.Key, *Pair.Value, *Is));
				continue;
			}
			OutLines.Add(FString::Printf(TEXT("BSNetExpect %s server %s %s%s=%s: %s"), *Tag, *Who, *Base, *Pair.Key, *Pair.Value,
				bYes ? TEXT("yes") : *FString::Printf(TEXT("NO (it is %s)"), *Why)));
		}
	}
	for (TPair<FString, TMap<FString, int32>>& Each : Keep)
	{
		if (Kept.Contains(Each.Key))
		{
			Twice.Add(Each.Key);
		}
		else
		{
			Kept.Add(Each.Key, MoveTemp(Each.Value));
		}
	}
	if (!Who.IsEmpty() && !bFound)
	{
		OutLines.Add(FString::Printf(TEXT("BSNetExpect %s server %s: NO (no hero of that name is here)"), *Tag, *Who));
	}
}

void FBSNetTools::StartPerf(UWorld* World, const FString& Tag, float Seconds, UBSNetPlayerComponent* Asker)
{
	// (A measure whose world is gone before its time ran out is ended first, so its delegates are let go; one still
	// running is not overwritten. The judge's read online-next-10dec-11.)
	if (GPerf.bActive && !GPerf.World.IsValid())
	{
		PerfEnd();
	}
	if (!World || GPerf.bActive)
	{
		return;
	}
	GPerf.bActive = true;
	GPerf.World = World;
	GPerf.Asker = Asker;
	GPerf.Tag = Tag.IsEmpty() ? FString(TEXT("untagged")) : Tag;
	GPerf.Began = FPlatformTime::Seconds();
	GPerf.Until = GPerf.Began + Seconds;
	GPerf.TickBegan = 0.0;
	GPerf.BusyMs.Reset();
	GPerf.FrameMs.Reset();
	GPerf.GcCount = 0;
	GPerf.GcWorstMs = 0.f;
	GPerf.GcBegan = 0.0;
	GPerf.StartHandle = FWorldDelegates::OnWorldTickStart.AddStatic(&PerfTickStart);
	GPerf.EndHandle = FWorldDelegates::OnWorldTickEnd.AddStatic(&PerfTickEnd);
	GPerf.GcPreHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddStatic(&PerfGcBegins);
	GPerf.GcPostHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddStatic(&PerfGcEnds);
	UE_LOG(LogBrokenSky, Display, TEXT("BSNetPerf %s %s: measuring the world's ticks for %.0f s"), *GPerf.Tag, *Side(World), Seconds);
}

// ---------------------------------------------------------------------------------------------------------------
// The console's words.

#if !UE_BUILD_SHIPPING && !BS_PUBLIC_BUILD // piece L: no test words in a public build

namespace
{
	ACharacter* OwnHero(UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	void CommandSee(const TArray<FString>& Args, UWorld* World)
	{
		const FString Text = FString::Join(Args, TEXT(" "));
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("see"), Text);
			FBSNetTools::HoldScriptFor(World, Args.IsValidIndex(0) ? Args[0] : FString());
		}
		else
		{
			FBSNetTools::See(World, Text);
		}
	}

	void CommandGuard(const TArray<FString>& Args, UWorld* World)
	{
		const FString Text = FString::Join(Args, TEXT(" "));
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("guard"), Text);
			return;
		}
		TArray<FString> Lines;
		FBSNetTools::Guard(World, Text, Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
		}
	}

	void CommandPerf(const TArray<FString>& Args, UWorld* World)
	{
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("perf"), FString::Join(Args, TEXT(" ")));
			return;
		}
		FBSNetTools::StartPerf(World, Args.IsValidIndex(0) ? Args[0] : FString(), FMath::Clamp(Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 10.f, 1.f, 600.f), nullptr);
	}

	void CommandPlace(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 3)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetPlace: want <x> <y> <z> [yaw]"));
			return;
		}
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("place"), FString::Join(Args, TEXT(" ")));
			return;
		}
		// Single player has its own word for this (BSTeleport); this one changes nothing there.
		UE_LOG(LogBrokenSky, Error, TEXT("BSNetPlace: this game is not joined to a server"));
	}

	void CommandThrow(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() < 1 || !Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetThrow: want <cm> [yaw] [up], on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("throw"), FString::Join(Args, TEXT(" ")));
	}

	void CommandUndying(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() != 1 || !Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetUndying: want 1 or 0, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("undying"), Args[0]);
	}

	void CommandPlaceOther(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() < 3 || !Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetPlaceOther: want <x> <y> <z> [yaw], on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("placeother"), FString::Join(Args, TEXT(" ")));
	}

	void CommandGroundPast(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() < 3 || !Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetGroundPast: want <tag> <up cm> <0|1>, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("groundpast"), FString::Join(Args, TEXT(" ")));
	}

	void CommandShot(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() < 1 || !Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetShot: want <name>, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("shot"), Args[0]);
	}

	void CommandSlomo(const TArray<FString>& Args, UWorld* World)
	{
		const FString Rate = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : FString(TEXT("1"));
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("slomo"), Rate);
		}
		else
		{
			// Single player has its own word for this (BSSlomo); this one changes nothing there.
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSlomo: this game is not joined to a server"));
		}
	}

	void CommandBookHold(const TArray<FString>& Args, UWorld* World)
	{
		// (Sent on his hero's own channel, before the request for a mount that follows it: UBSNetHeroComponent.)
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Hero = Player ? Player->GetPawn() : nullptr;
		UBSNetHeroComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetHeroComponent>() : nullptr;
		if (Args.Num() < 1 || !Net || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetBookHold <seconds>: NO (on a client of a server for tests, with a hero)"));
			return;
		}
		Net->TestAskBookHold(FCString::Atof(*Args[0]));
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetBookHold %s: sent to the server"), *Args[0]);
	}

	void CommandJoinChecks(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (Args.Num() < 1 || !Part || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetJoinChecks: want <ms> (0: each move checked), on a client joined to a server started for tests"));
			return;
		}
		Part->ServerTest(TEXT("joinchecks"), Args[0]);
	}

	void CommandDropRule(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetDropRule: on a client joined to a server started for tests"));
			return;
		}
		Part->ServerTest(TEXT("droprule"), FString());
	}

	void CommandWatch(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetWatch: this game is not joined to a server"));
			return;
		}
		Part->SetWatch(Args.IsValidIndex(0) ? FCString::Atoi(*Args[0]) : 0, Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 700.f,
			Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 160.f, Args.IsValidIndex(3) ? FCString::Atof(*Args[3]) : 60.f);
	}

	void CommandWatchOther(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetWatchOther: this game is not joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("watchother"), FString::Join(Args, TEXT(" ")));
	}

	/** Where this machine's player's hero stands (a unit's line is of the unit of that name nearest him). */
	FVector LocalEye(const UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		return Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	}

	void CommandUnit(const TArray<FString>& Args, UWorld* World)
	{
		const FString Text = FString::Join(Args, TEXT(" "));
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("unit"), Text);
			FBSNetTools::HoldScriptFor(World, Args.IsValidIndex(0) ? Args[0] : FString());
		}
		else
		{
			FBSNetTools::Unit(World, Text, LocalEye(World));
		}
	}

	void CommandUnitHere(const TArray<FString>& Args, UWorld* World)
	{
		// The server asked: a joined client writes its line once its copy shows the unit as the server has it.
		if (FBSNet::IsJoinedClient(World))
		{
			FBSNetTools::WriteWhenShown(World, true, FString::Join(Args, TEXT(" ")));
		}
		else
		{
			FBSNetTools::Unit(World, FString::Join(Args, TEXT(" ")), LocalEye(World));
		}
	}

	void CommandSpawn(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSpawn: want <creature kind> [forward right], on a client joined to a server (single player: BSCombatSpawn)"));
			return;
		}
		Part->ServerTest(TEXT("spawn"), FString::Join(Args, TEXT(" ")));
	}

	void CommandHurt(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetHurt: want <self|other|a unit's name> <amount>, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("hurt"), FString::Join(Args, TEXT(" ")));
	}

	void CommandSkillNear(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 4)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSkillNear: want <slot> <a unit's name> <within cm> <seconds> [theirs], on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("skillnear"), FString::Join(Args, TEXT(" ")));
	}

	void CommandGive(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetGive: want <item> [count] or silver <amount> or level <level> or made <level>, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("give"), FString::Join(Args, TEXT(" ")));
	}

	void CommandAsk(const TArray<FString>& Args, UWorld* World)
	{
		// A cheater's request: any kind, as often as he likes, with whole numbers (the server must refuse what is wrong).
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || Args.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetAsk: want <kind> <times> [whole numbers, n:<name>, f:<decimal>, t:<words>, tn:<count>, tc:<code> ...], on a client joined to a server started for tests"));
			return;
		}
		FBSNetArgs Sent;
		for (int32 Index = 2; Index < Args.Num(); ++Index)
		{
			// n:<id>: a name (a person, an item, a skill), in its order among the names; f:<number>: a decimal, in its
			// order among the decimals; a part of the text (AddTestText); anything else a whole number.
			if (FBSNetTools::AddTestText(Args[Index], Sent.Text))
			{
				continue;
			}
			if (Args[Index].StartsWith(TEXT("n:")))
			{
				Sent.AddName(FName(*Args[Index].RightChop(2)));
			}
			else if (Args[Index].StartsWith(TEXT("f:")))
			{
				Sent.AddFloat(FCString::Atof(*Args[Index].RightChop(2)));
			}
			else
			{
				Sent.AddInt(FCString::Atoi(*Args[Index]));
			}
		}
		const int32 Times = FMath::Clamp(FCString::Atoi(*Args[1]), 1, 200);
		for (int32 Each = 0; Each < Times; ++Each)
		{
			FBSNetRequests::Send(World, FName(*Args[0]), Sent);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetAsk: sent %s %d times (%s)"), *Args[0], Times, *Sent.Describe());
	}

	void CommandAim(const TArray<FString>& Args, UWorld* World)
	{
		// A test's hand for mixed aiming where no pointer is (a run without a window has none): the aim of this
		// machine's own hero's next use of a skill, as the player's side would have worked it out, or as a cheater
		// would send it. The use itself is BSCombatUse.
		ACharacter* Hero = OwnHero(World);
		UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
		const FString Kind = Args.Num() > 0 ? Args[0] : FString();
		FBSSkillAim Aim;
		FString Said;
		if (!Unit || !Combat)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim: no hero of this machine's player yet"));
			return;
		}
		if (Kind == TEXT("slope"))
		{
			// Not an aim of his: the server tries its ground search for a circle's middle on sloping land near him
			// (FBSNetTools::TryAimOnSlope), and counts what it found (BSNetRequests reads the counts).
			UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
			if (!Part || !FBSNetTools::TestsAllowed())
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim slope: only on a client joined to a server started for tests"));
				return;
			}
			Part->ServerTest(TEXT("aimslope"), Args.Num() >= 2 ? Args[1] : FString());
			return;
		}
		if (Kind == TEXT("point") && Args.Num() >= 3)
		{
			// So far ahead of him and to his right, on the ground there (or so far above or below it: a cheater's).
			const FRotator Facing(0.0, Hero->GetActorRotation().Yaw, 0.0);
			FVector At = Unit->GetUnitLocation() + Facing.RotateVector(FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), 0.0));
			FVector Ground;
			if (Combat->TraceGround(At, Ground))
			{
				At.Z = Ground.Z;
			}
			At.Z += Args.Num() >= 4 ? FCString::Atof(*Args[3]) : 0.0;
			Aim.bHasPoint = true;
			Aim.Point = At;
			Said = FString::Printf(TEXT("a circle's middle at x=%.0f y=%.0f z=%.0f"), At.X, At.Y, At.Z);
		}
		else if (Kind == TEXT("swing"))
		{
			Aim.bFreeSwing = true;
			Said = TEXT("a free swing");
		}
		else if (Kind == TEXT("ahead"))
		{
			Aim.bAhead = true;
			Said = TEXT("straight ahead");
		}
		else if (Kind == TEXT("unit") && Args.Num() >= 2)
		{
			UBSCombatComponent* Pointed = UBSCombatSubsystem::GetCombatOf(FBSNetTools::NearestUnit(World, Args[1], Hero->GetActorLocation()));
			if (!Pointed)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim unit %s: NO, no such unit near this machine's hero"), *Args[1]);
				return;
			}
			Aim.Unit = Pointed;
			Said = FString::Printf(TEXT("the unit under the pointer is %s"), *Pointed->GetUnitName());
		}
		else if (Kind != TEXT("none"))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetAim: want point <forward cm> <right cm> [up cm] | swing | ahead | unit <name> | none | slope [reach cm]"));
			return;
		}
		if (Kind == TEXT("none"))
		{
			FBSSkillAim Spent;
			Unit->TakeNextAim(Spent);
			Said = TEXT("no aim");
		}
		else
		{
			Unit->SetNextAim(Aim);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetAim: %s's next use of a skill has %s"), *Unit->GetUnitName(), *Said);
	}

	void CommandSeeHere(const TArray<FString>& Args, UWorld* World)
	{
		// This machine's own line in this frame, and no other's: what a player's own window shows while the server has
		// something else (his orders still waiting at the server). Not waited for: what it shows now is what counts.
		// The server's at the same moment: BSNetSeeServer.
		if (!FBSNetTools::TestsAllowed() || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSeeHere: want <tag> [who=<name> key=value ...], in a game started for tests"));
			return;
		}
		FBSNetTools::See(World, FString::Join(Args, TEXT(" ")), true, TEXT("BSNetSeeHere"));
		// And this machine's world itself, beside its heroes (a test reads it on its own, not from the server's log: the
		// judge's eighth read): the server's clock as this machine has it (its game state's reading), with this machine's
		// real clock, so that two such lines show how fast the server's world ran between them; and the tests' blocks
		// this machine has, and how many of them stop a line from its own hero to their middle (solid here).
		const AGameStateBase* State = World->GetGameState();
		const ACharacter* Own = OwnHero(World);
		int32 Blocks = 0;
		int32 Stopping = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (!FBSNetTools::IsTestBlockName(It->GetName()))
			{
				continue;
			}
			++Blocks;
			FVector Middle;
			FVector Half;
			It->GetActorBounds(false, Middle, Half);
			FHitResult Line;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSNetSeeWorld), false, Own);
			if (Own && World->LineTraceSingleByChannel(Line, Own->GetActorLocation(), Middle, ECC_Pawn, Params) && Line.GetActor() == *It)
			{
				++Stopping;
			}
		}
		// (And how far his feet are over the ground under him, the world's static things straight down from half a metre
		// over his feet: about 2 cm when he stands on it; -1 when there is none, as for a hero under the land. The judge's
		// ninth read: a place is his in height too.)
		double GroundGap = -1.0;
		bool bGroundLand = false;
		if (Own && Own->GetCapsuleComponent())
		{
			const FVector Feet = Own->GetActorLocation() - FVector(0.0, 0.0, Own->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			FHitResult Down;
			const FCollisionQueryParams Params(SCENE_QUERY_STAT(BSNetSeeWorldGround), false, Own);
			if (World->LineTraceSingleByObjectType(Down, Feet + FVector(0.0, 0.0, 50.0), Feet - FVector(0.0, 0.0, 2000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Down.bStartPenetrating)
			{
				GroundGap = Feet.Z - Down.ImpactPoint.Z;
				// (Whether what is under him is the land itself, not a thing that stands on it. The judge's tenth read.)
				bGroundLand = Down.GetComponent() && Down.GetComponent()->IsA<ULandscapeHeightfieldCollisionComponent>();
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetSeeWorld %s %s server_time=%.3f real=%.3f test_blocks=%d test_blocks_solid=%d ground_gap=%.1f ground_land=%d"), *Args[0], *FBSNetTools::Side(World),
			State ? State->GetServerWorldTimeSeconds() : -1.0, FPlatformTime::Seconds(), Blocks, Stopping, GroundGap, bGroundLand ? 1 : 0);
	}

	void CommandSeeServer(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSeeServer: want <tag> [who=<name> key=value ...], on a client joined to a server started for tests"));
			return;
		}
		Part->ServerTest(TEXT("seehere"), FString::Join(Args, TEXT(" ")));
	}

	void CommandSent(const TArray<FString>& Args, UWorld* World)
	{
		// This client's own count of the requests it sent (FBSNetRequests::Send counts "sent.<kind>"), since its last
		// BSNetSent: what a key did here that the server's counts cannot say (an Escape that sent nothing).
		static TMap<FString, int32> Before;
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSent: want <tag> [kind=count ...], on a client joined to a server started for tests"));
			return;
		}
		const FString& Tag = Args[0];
		const FString Here = FBSNetTools::Side(World);
		FString Line;
		for (const TPair<FString, int32>& Each : FBSNetRequests::Counts)
		{
			if (Each.Key.StartsWith(TEXT("sent.")))
			{
				Line += FString::Printf(TEXT(" %s=%d"), *Each.Key.RightChop(5), Each.Value - Before.FindRef(Each.Key));
			}
			else if (Each.Key.StartsWith(TEXT("heard.")))
			{
				Line += FString::Printf(TEXT(" %s=%d"), *Each.Key, Each.Value - Before.FindRef(Each.Key));
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetSent %s %s since the last:%s"), *Tag, *Here, Line.IsEmpty() ? TEXT(" none") : *Line);
		for (int32 Index = 1; Index < Args.Num(); ++Index)
		{
			FString Kind;
			FString Value;
			if (!Args[Index].Split(TEXT("="), &Kind, &Value))
			{
				continue;
			}
			// heard.<kind>: what the server told this client (a refusal of the bag's, heard.bag.refused_TooFar).
			// <kind>_over=N, <kind>_under=N: more than N, fewer than N (a count that loss on the line may change by one).
			// <kind>_clean=N: checked only in a run whose line is clean or evenly delayed; in a run that loses packets or
			// delays them unevenly on purpose the count is written and not judged (what such a line may change): the line
			// says "skipped", counted apart from yes and NO.
			// <kind>_nodelay=N (in the place of _clean): checked only in a run whose line has no delay at all, nor loss; a
			// count that any delay may change, as the joins of the moves a client makes (lane online, 12 Dec 2026).
			// <kind>_delayed=N (in the place of _clean): checked only in a run whose line is delayed or loses packets; a
			// count that is chance on a line with no delay, as the moves played again after a correction (14 Dec 2026).
			// <kind>_ever=N: the count since this client began, not since its last BSNetSent.
			// (In that order when several are used: <kind>_ever_clean_over=N.)
			const bool bOver = Kind.RemoveFromEnd(TEXT("_over"));
			const bool bUnder = !bOver && Kind.RemoveFromEnd(TEXT("_under"));
			const bool bUndelayedOnly = Kind.RemoveFromEnd(TEXT("_nodelay"));
			const bool bDelayedOnly = !bUndelayedOnly && Kind.RemoveFromEnd(TEXT("_delayed"));
			const bool bCleanOnly = !bUndelayedOnly && !bDelayedOnly && Kind.RemoveFromEnd(TEXT("_clean"));
			const bool bEver = Kind.RemoveFromEnd(TEXT("_ever"));
			const FString Key = Kind.StartsWith(TEXT("heard.")) ? Kind : TEXT("sent.") + Kind;
			const int32 Is = FBSNetRequests::Counts.FindRef(Key) - (bEver ? 0 : Before.FindRef(Key));
			const int32 Want = FCString::Atoi(*Value);
			if (bUndelayedOnly && !FBSNetTools::IsLineUndelayed())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s sent %s: skipped (not judged: this run's line delays or loses packets on purpose; it is %d)"), *Tag, *Here, *Args[Index], Is);
			}
			else if (bDelayedOnly && FBSNetTools::IsLineUndelayed())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s sent %s: skipped (not judged: this run's line has no delay; it is %d)"), *Tag, *Here, *Args[Index], Is);
			}
			else if (bCleanOnly && !FBSNetTools::IsLineClean())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s sent %s: skipped (not judged: this run's line loses or unevenly delays packets on purpose; it is %d)"), *Tag, *Here, *Args[Index], Is);
			}
			else if (bOver ? Is > Want : bUnder ? Is < Want : Is == Want)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s sent %s: yes"), *Tag, *Here, *Args[Index]);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s sent %s: NO (it is %d)"), *Tag, *Here, *Args[Index], Is);
			}
		}
		Before.Reset();
		for (const TPair<FString, int32>& Each : FBSNetRequests::Counts)
		{
			if (Each.Key.StartsWith(TEXT("sent.")) || Each.Key.StartsWith(TEXT("heard.")))
			{
				Before.Add(Each.Key, Each.Value);
			}
		}
	}

	void CommandDashWord(const TArray<FString>& Args, UWorld* World)
	{
		// A client that never says it has shown a dash to its end (keep): the server's own clock then ends its wait and
		// sends him its place. One whose word carries a stamp ahead of its moves (ahead <seconds>, a cheater's): a little
		// ahead is believed and leaves his moves up to it out; far ahead is not believed, and the wait ends as the clock
		// ends it. One whose word carries no stamp (bare): not believed either. One whose word carries the stamp it had
		// when the dash began (early): older than moves the server had when it told him the end, not believed.
		// overdue: this client takes the word of a dash's end as one that came 2 s later than it did, after the server's
		// wait: it is put nowhere by it, and sends no word. hold <seconds> both|end: it deals with the words that a dash
		// began and ended (both), or only the end's, so many seconds after they came, in their order: after the server's
		// wait, a dash's beginning is not shown and its end puts him nowhere. noclock both|end: it reads the server's
		// clock as a client that has not heard it yet (its own), for both words of a dash or only for its end's. after <seconds>: its word that it has shown a dash goes so many
		// seconds after the show's end, with the stamp it had then. send: as a client does.
		// endlate <seconds>: as overdue, by so many seconds: with a time just under the server's wait (1.38 s on a clean
		// line), the end's word comes while the show still runs and inside the margin of this client's reading of the
		// server's clock (near). other: nothing of this client's changes; the server is asked to deal with the word
		// that this client's hero's last dash was shown as the OTHER player would send it (not heard: the wait goes on).
		const FString Kind = Args.Num() > 0 ? Args[0] : FString();
		const bool bHold = Kind == TEXT("hold") && Args.Num() >= 3 && (Args[2] == TEXT("both") || Args[2] == TEXT("end"));
		const bool bKnown = Kind == TEXT("keep") || Kind == TEXT("send") || Kind == TEXT("bare") || Kind == TEXT("early") || Kind == TEXT("overdue") || Kind == TEXT("other")
			|| (Kind == TEXT("noclock") && Args.Num() >= 2 && (Args[1] == TEXT("both") || Args[1] == TEXT("end"))) || (Kind == TEXT("ahead") && Args.Num() >= 2) || (Kind == TEXT("after") && Args.Num() >= 2)
			|| (Kind == TEXT("endlate") && Args.Num() >= 2) || bHold;
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || !bKnown)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetDashWord: want keep, send, bare, early, overdue, endlate <seconds>, other, noclock both|end, ahead <seconds>, after <seconds> or hold <seconds> both|end, on a client joined to a server started for tests"));
			return;
		}
		if (Kind == TEXT("other"))
		{
			if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
			{
				Part->ServerTest(TEXT("dashwordother"), FString());
			}
			return;
		}
		UBSNetUnitComponent::bTestKeepsDashWord = Kind == TEXT("keep");
		UBSNetUnitComponent::bTestDashWordNoStamp = Kind == TEXT("bare");
		UBSNetUnitComponent::bTestDashWordEarly = Kind == TEXT("early");
		UBSNetUnitComponent::TestDashEndLateBy = Kind == TEXT("overdue") ? 2.f : Kind == TEXT("endlate") ? FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 5.f) : 0.f;
		UBSNetUnitComponent::TestDashWordStampAhead = Kind == TEXT("ahead") ? FCString::Atof(*Args[1]) : 0.f;
		UBSNetUnitComponent::TestDashHoldSeconds = bHold ? FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 30.f) : 0.f;
		UBSNetUnitComponent::bTestDashHoldBegin = bHold && Args[2] == TEXT("both");
		UBSNetUnitComponent::TestDashNoClock = Kind == TEXT("noclock") ? (Args[1] == TEXT("both") ? 1 : 2) : 0;
		UBSNetUnitComponent::TestDashWordAfter = Kind == TEXT("after") ? FMath::Clamp(FCString::Atof(*Args[1]), 0.f, 30.f) : 0.f;
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetDashWord: this client %s its word that it has shown a dash to its end%s"), UBSNetUnitComponent::bTestKeepsDashWord ? TEXT("keeps back") : TEXT("sends"),
			Kind == TEXT("ahead") ? *FString::Printf(TEXT(", with a stamp %.1f s ahead of its moves"), UBSNetUnitComponent::TestDashWordStampAhead) : Kind == TEXT("bare") ? TEXT(", with no stamp") :
			Kind == TEXT("early") ? TEXT(", with the stamp it had when the dash began") : Kind == TEXT("overdue") ? TEXT("; it takes the word of a dash's end as one that came 2 s later") :
			Kind == TEXT("endlate") ? *FString::Printf(TEXT("; it takes the word of a dash's end as one that came %.2f s later"), UBSNetUnitComponent::TestDashEndLateBy) :
			Kind == TEXT("noclock") ? (UBSNetUnitComponent::TestDashNoClock == 1 ? TEXT("; it reads the server's clock as one that has not heard it yet") : TEXT("; it reads the server's clock as one that has not heard it yet, for a dash's end")) :
			Kind == TEXT("after") ? *FString::Printf(TEXT(" %.1f s after the show's end"), UBSNetUnitComponent::TestDashWordAfter) :
			bHold ? *FString::Printf(TEXT("; it deals with the words that a dash %s %.1f s after they come"), UBSNetUnitComponent::bTestDashHoldBegin ? TEXT("began and ended") : TEXT("ended"), UBSNetUnitComponent::TestDashHoldSeconds) : TEXT(""));
	}

	void CommandMoves(const TArray<FString>& Args, UWorld* World)
	{
		// A client whose movement packets stop (stop): it makes and sends no moves, while its requests still go. What the
		// server waits for from it must then end by the server's own clock. send: as a client does.
		// late [seconds]: the moves it makes while a dash is shown are kept back and sent so long after the show's end
		// (0.3 s if not said), after its word that the dash was shown, and before any newer move.
		// wrap <seconds>: its move stamp goes forward to so long before it begins anew (the engine begins a client's
		// stamps anew every few minutes); say it again a second later if the line says it is not there yet.
		// join <seconds>: it waits so long between the moves it sends and joins the ones between, at any frame rate. (Under
		// the engine's longest joined move, 0.125 s.)
		const FString Kind = Args.Num() > 0 ? Args[0] : FString();
		const float Join = Kind == TEXT("join") && Args.Num() >= 2 ? FCString::Atof(*Args[1]) : 0.f;
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || (Kind != TEXT("stop") && Kind != TEXT("send") && Kind != TEXT("late") && !(Kind == TEXT("wrap") && Args.Num() >= 2)
			&& !(Join > 0.f && Join <= 0.12f)))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetMoves: want stop, late [seconds], wrap <seconds>, join <seconds up to 0.12> or send, on a client joined to a server started for tests"));
			return;
		}
		if (Kind == TEXT("wrap"))
		{
			const APlayerController* Controller = World->GetFirstPlayerController();
			const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
			UBSHeroMovementComponent* Move = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
			const FString Said = Move ? Move->TestWrapStamp(FCString::Atof(*Args[1])) : FString();
			if (Said.IsEmpty())
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetMoves wrap: this machine moves no hero"));
			}
			else
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetMoves: %s"), *Said);
			}
			return;
		}
		UBSHeroMovementComponent::bTestSendsNoMoves = Kind == TEXT("stop");
		UBSHeroMovementComponent::bTestKeepsShowMoves = Kind == TEXT("late");
		UBSHeroMovementComponent::TestJoinSeconds = Join;
		UBSHeroMovementComponent::TestKeptMovesWait = Kind == TEXT("late") && Args.Num() >= 2 ? FMath::Clamp(FCString::Atof(*Args[1]), 0.05f, 10.f) : 0.3f;
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetMoves: this client %s"), UBSHeroMovementComponent::bTestSendsNoMoves ? TEXT("makes and sends no moves") :
			Join > 0.f ? *FString::Printf(TEXT("waits %.2f s between the moves it sends, and joins the ones between"), Join) :
			UBSHeroMovementComponent::bTestKeepsShowMoves ? *FString::Printf(TEXT("keeps back the moves it makes while a dash is shown, and sends them %.1f s after the show's end"), UBSHeroMovementComponent::TestKeptMovesWait) : TEXT("sends its moves again"));
	}

	void CommandOwnState(const TArray<FString>& Args, UWorld* World)
	{
		// A client its hero's own state has not reached (hold): what comes is kept and not shown, so a word of the
		// server's that waits for it waits. show: as a client does; what came meanwhile is shown on the next tick.
		// drop: what comes is lost for good, as a state that never arrived; after "show" only a newer revision is shown.
		// pad <n>: the server fills the list of what this client's hero was taught with made-up names to n entries when
		// it reads his own state (0: as it is): a test of the lists' ceiling.
		const FString Kind = Args.Num() > 0 ? Args[0] : FString();
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || (Kind != TEXT("hold") && Kind != TEXT("show") && Kind != TEXT("drop") && !(Kind == TEXT("pad") && Args.Num() >= 2)))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetOwnState: want hold, drop, show or pad <n>, on a client joined to a server started for tests"));
			return;
		}
		if (Kind == TEXT("pad"))
		{
			if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
			{
				Part->ServerTest(TEXT("ownpad"), Args[1]);
			}
			return;
		}
		UBSNetUnitComponent::bTestHoldsOwnState = Kind == TEXT("hold");
		UBSNetUnitComponent::bTestDropsOwnState = Kind == TEXT("drop");
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetOwnState: this client %s"), UBSNetUnitComponent::bTestHoldsOwnState ? TEXT("keeps its hero's own state back as it comes") :
			UBSNetUnitComponent::bTestDropsOwnState ? TEXT("loses its hero's own state as it comes") : TEXT("shows its hero's own state again"));
	}

	void CommandBlock(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetBlock: want <forward cm> <right cm> <height cm> [lift <cm>] [level [below <cm>]] [tilt <degrees>] [ism] [both] [ghost] [alone], or off [both], or names, on a client joined to a server"));
			return;
		}
		if (Args[0] == TEXT("names"))
		{
			// The rule for a test block's name (FBSNetTools::IsTestBlockName: what a client makes a block under when the
			// server's word comes), tried here on names the server makes and on malformed ones. Counted on this client:
			// heard.block_name_right, heard.block_name_wrong.
			struct FTry { const TCHAR* Name; bool bGood; };
			static const FTry Tries[] = {
				{ TEXT("BSNetTestBlock_1"), true }, { TEXT("BSNetTestBlock_42"), true }, { TEXT("BSNetTestBlock_123456789"), true },
				{ TEXT("BSNetTestBlock_"), false }, { TEXT("BSNetTestBlock_+1"), false }, { TEXT("BSNetTestBlock_-1"), false }, { TEXT("BSNetTestBlock_1.5"), false },
				{ TEXT("BSNetTestBlock_1e3"), false }, { TEXT("BSNetTestBlock_1 "), false }, { TEXT("BSNetTestBlock_ 1"), false }, { TEXT("BSNetTestBlock_1_2"), false },
				{ TEXT("BSNetTestBlock_1234567890"), false }, { TEXT("xBSNetTestBlock_1"), false }, { TEXT("bsnettestblock_1"), false }, { TEXT("BSNetTestBlock_\u0663"), false },
				{ TEXT("BSNetTestBlock_\uFF11"), false }, { TEXT("PersistentLevel"), false }, { TEXT(""), false } };
			FString Told;
			int32 Right = 0;
			for (const FTry& Each : Tries)
			{
				const bool bRight = FBSNetTools::IsTestBlockName(Each.Name) == Each.bGood;
				Right += bRight ? 1 : 0;
				FBSNetRequests::Count(bRight ? TEXT("heard.block_name_right") : TEXT("heard.block_name_wrong"));
				Told += FString::Printf(TEXT(" ['%s': %s%s]"), Each.Name, Each.bGood ? TEXT("a block's") : TEXT("not one"), bRight ? TEXT("") : TEXT(", judged WRONG"));
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetBlock names: %d of %d names judged right by the rule a client makes a test block under:%s"), Right, static_cast<int32>(UE_ARRAY_COUNT(Tries)), *Told);
			return;
		}
		Part->ServerTest(TEXT("block"), FString::Join(Args, TEXT(" ")));
	}

	void CommandRequests(const TArray<FString>& Args, UWorld* World)
	{
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("requests"), FString::Join(Args, TEXT(" ")));
		}
	}

	void CommandOther(const TArray<FString>& Args, UWorld* World)
	{
		UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
		if (!Part || Args.Num() < 1)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetOther: want a test word for the other client, on a client joined to a server"));
			return;
		}
		Part->ServerTest(TEXT("other"), FString::Join(Args, TEXT(" ")));
		++FBSNetTools::OtherWordsOpen;
	}

	/** BSNetOtherWait <tag>: the script's lines from this one on wait until the other client has judged every word this
	 *  script sent it (BSNetOther; a check there waits for what it looks at, and the scene must not change under it), at
	 *  most OtherWaitMost seconds; then a NO, and the script goes on. */
	const float OtherWaitMost = 12.f;

	void CommandOtherWait(const TArray<FString>& Args, UWorld* World)
	{
		IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr;
		if (!Keys || Args.Num() != 1 || !FBSNet::IsJoinedClient(World))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetOtherWait: want <tag>, in a test script on a client joined to a server"));
			return;
		}
		const FString Tag = Args[0];
		const FString Here = FBSNetTools::Side(World);
		if (FBSNetTools::OtherWordsOpen <= 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetOtherWait %s: the other client has judged every word sent to it"), *Tag);
			return;
		}
		const double Began = FPlatformTime::Seconds();
		Keys->HoldTestUntil([Tag, Began]()
			{
				if (FBSNetTools::OtherWordsOpen > 0)
				{
					return false;
				}
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetOtherWait %s: the other client has judged every word sent to it, after %.0f ms"), *Tag, (FPlatformTime::Seconds() - Began) * 1000.0);
				return true;
			}, 0.f, OtherWaitMost, FString::Printf(TEXT("the other client's verdicts before %s"), *Tag),
			[Tag, Here]()
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s the other client judged in time: NO (%d word(s) not judged within %.0f s; the script went on)"),
					*Tag, *Here, FBSNetTools::OtherWordsOpen, OtherWaitMost);
				FBSNetTools::OtherWordsOpen = 0;
			});
	}

	/** BSNetPeopleWait <tag>: the script's lines from here wait until the bodies this client asked for in the background
	 *  for its people have come (UBSNpcSubsystem::AreBodiesComing). The engine readies the last of them in one frame: in
	 *  fall157 (9 Dec 2026) they took 16.4 s, not 9 as before, and that frame, 0.95 s, came in the middle of the test's
	 *  fall. A NO if they have not come within PeopleWaitMost seconds; then the script goes on. */
	const float PeopleWaitMost = 60.f;
	void CommandPeopleWait(const TArray<FString>& Args, UWorld* World)
	{
		IBSPlayerKeys* Keys = World ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr;
		if (!Keys || !UBSNpcSubsystem::Get(World) || Args.Num() != 1 || !FBSNet::IsJoinedClient(World))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetPeopleWait: want <tag>, in a test script on a client joined to a server"));
			return;
		}
		const FString Tag = Args[0];
		const FString Here = FBSNetTools::Side(World);
		const TWeakObjectPtr<UWorld> WeakWorld = World;
		auto Coming = [WeakWorld]()
		{
			const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(WeakWorld.Get());
			return People && People->AreBodiesComing();
		};
		if (!Coming())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetPeopleWait %s: the people's bodies have come"), *Tag);
			return;
		}
		const double Began = FPlatformTime::Seconds();
		Keys->HoldTestUntil([Tag, Began, Coming]()
			{
				if (Coming())
				{
					return false;
				}
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetPeopleWait %s: the people's bodies have come, after %.0f ms"), *Tag, (FPlatformTime::Seconds() - Began) * 1000.0);
				return true;
			}, 0.f, PeopleWaitMost, FString::Printf(TEXT("the people's bodies before %s"), *Tag),
			[Tag, Here]()
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s the people's bodies came in time: NO (not within %.0f s; the script went on)"), *Tag, *Here, PeopleWaitMost);
			});
	}

	/** BSNetSkillReady <tag> <slot>: the script's lines from here wait until the server has its hero's skill in that slot
	 *  ready by its own timers, and this window by its own (the judge's seventh read of the chat, 6 Dec 2026: a use
	 *  timed by the script's clock can come while the server's cooldown still runs). A yes when both are; a NO when the
	 *  server says it is not within FBSNetTools::SkillReadyMost seconds, or no answer comes; then the script goes on. */
	void CommandSkillReady(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* Mine = World ? World->GetFirstPlayerController() : nullptr;
		IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Mine);
		UBSNetPlayerComponent* Part = Mine ? Mine->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
		if (!Keys || !Part || Args.Num() != 2 || !Args[1].IsNumeric() || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetSkillReady: want <tag> <slot>, in a test script on a client joined to a server started for tests"));
			return;
		}
		const FString Tag = Args[0];
		const int32 Slot = FCString::Atoi(*Args[1]);
		const FString Here = FBSNetTools::Side(World);
		const int32 Number = ++FBSNetTools::SkillReadyAsked;
		Part->ServerTest(TEXT("ready"), FString::Printf(TEXT("%d %d"), Number, Slot));
		const double Began = FPlatformTime::Seconds();
		const TWeakObjectPtr<UWorld> WeakWorld = World;
		// This window's own timers for the skill (they ask first, before a use is sent): none known is not ready.
		auto ReadyHere = [WeakWorld, Slot]()
		{
			const UWorld* Now = WeakWorld.Get();
			const APlayerController* Own = Now ? Now->GetFirstPlayerController() : nullptr;
			const UBSCombatComponent* Unit = Own ? UBSCombatSubsystem::GetCombatOf(Own->GetPawn()) : nullptr;
			FBSSkillSpec Skill;
			return Unit && Unit->GetSkillInSlot(Slot, Skill) && Unit->GetOwnCooldownLeft(Skill.Id) <= 0.f && Unit->GetGlobalCooldownLeft() <= 0.f;
		};
		Keys->HoldTestUntil([Tag, Here, Number, Slot, Began, ReadyHere]()
			{
				if (FBSNetTools::SkillReadyHeard != Number || (FBSNetTools::bSkillReadyAnswer && !ReadyHere()))
				{
					return false;
				}
				if (FBSNetTools::bSkillReadyAnswer)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s the skill in slot %d ready on the server and here: yes (after %.0f ms)"), *Tag, *Here, Slot, (FPlatformTime::Seconds() - Began) * 1000.0);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s the skill in slot %d ready on the server and here: NO (the server did not have it ready within %.0f s; the script went on)"), *Tag, *Here, Slot, FBSNetTools::SkillReadyMost);
				}
				return true;
			}, 0.f, FBSNetTools::SkillReadyMost + 5.f, FString::Printf(TEXT("the skill in slot %d ready on the server, before %s"), Slot, *Tag),
			[Tag, Here, Number, Slot]()
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s the skill in slot %d ready on the server and here: NO (%s within %.0f s; the script went on)"), *Tag, *Here, Slot,
					FBSNetTools::SkillReadyHeard != Number ? TEXT("no answer from the server") : TEXT("not ready in this window"), FBSNetTools::SkillReadyMost + 5.f);
			});
	}

	void CommandStartTogether(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* Mine = World ? World->GetFirstPlayerController() : nullptr;
		IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Mine);
		UBSNetPlayerComponent* Part = Mine ? Mine->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
		// (Whole numbers of at most six digits: "2.5" is refused, never cut to 2.)
		const auto Whole = [](const FString& Text)
		{
			bool bDigits = !Text.IsEmpty() && Text.Len() <= 6;
			for (const TCHAR Sign : Text)
			{
				bDigits &= Sign >= TEXT('0') && Sign <= TEXT('9');
			}
			return bDigits ? FCString::Atoi(*Text) : 0;
		};
		const bool bFrom = Args.Num() == 3 && Args[1] == TEXT("from") && Whole(Args[2]) > 0;
		const int32 Players = Args.Num() == 1 || bFrom ? Whole(Args[0]) : 0;
		if (!Keys || !Part || Players < 2 || Players > FBSNetTools::TogetherMostPlayers || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetStartTogether: want <players> (2 to %d) [from <meeting>], in a test script on a client joined to a server started for tests"), FBSNetTools::TogetherMostPlayers);
			// (A script that meant to meet never goes on as if it had.)
			FBSNetTools::QuitScript(World, TEXT("a meeting asked wrongly"));
			return;
		}
		// (This script's meetings are counted from 1 in its world; the server answers with the meeting's number, and only
		// the answer to this one counts. The server keeps the deadline and tells everyone there one outcome: go on, or
		// failed (ClientStartTogether). This script waits a minute longer than that, and only if no answer comes at all
		// does it give up alone, and tells the server so.)
		if (FBSNetTools::TogetherWorld.Get() != World)
		{
			FBSNetTools::TogetherWorld = World;
			FBSNetTools::TogetherAsked = 0;
		}
		// (A player who joins late counts on from where the others are: they have met without him.)
		if (bFrom)
		{
			FBSNetTools::TogetherAsked = Whole(Args[2]) - 1;
		}
		const int32 Meeting = ++FBSNetTools::TogetherAsked;
		FBSNetTools::TogetherAnswer = 0;
		const FString Here = FBSNetTools::Side(World);
		const TWeakObjectPtr<UBSNetPlayerComponent> WeakPart(Part);
		const TWeakObjectPtr<UWorld> WeakWorld(World);
		const float Most = FBSNetTools::TogetherMost + FBSNetTools::TogetherAnswerSlack;
		Part->ServerTest(TEXT("together"), FString::Printf(TEXT("%d %d"), Players, Meeting));
		Keys->HoldTestUntil([]() { return FBSNetTools::TogetherAnswer != 0; }, 0.f, Most,
			FString::Printf(TEXT("%d players' scripts at BSNetStartTogether (meeting %d)"), Players, Meeting),
			[Players, Meeting, Here, WeakPart, WeakWorld, Most]()
			{
				// (Final: an answer that comes after this is not taken.)
				FBSNetTools::TogetherAnswer = -1;
				if (UBSNetPlayerComponent* Gone = WeakPart.Get())
				{
					Gone->ServerTest(TEXT("together"), FString::Printf(TEXT("off %d"), Meeting));
				}
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect together_%d %s %d players' scripts at the line: NO (no answer from the server within %.0f s)"),
					Meeting, *Here, Players, Most);
				FBSNetTools::QuitScript(WeakWorld.Get(), FString::Printf(TEXT("meeting %d had no answer"), Meeting));
			});
	}

	float GOwnRunSpeed = 0.f;
	FVector GCheatFrom = FVector::ZeroVector;   // where this client's hero stood before its last step
	bool bCheatFrom = false;
	double GCheatAt = 0.0;                      // when that step was made, by this world's clock
	// The server's answer to a step needs the way there and back: "putback" looks no sooner than this after the step.
	const double PutBackWait = 1.0;
	FVector GWallFar = FVector::ZeroVector;     // a free place behind the wall BSNetCheat wall found
	bool bWallFound = false;

	/** The level as the hero's capsule meets it, other heroes left out: what the server's own check sweeps against. */
	void LevelQuery(const ACharacter* Hero, FCollisionQueryParams& Params, FCollisionResponseParams& Response)
	{
		Params = FCollisionQueryParams(SCENE_QUERY_STAT(BSNetCheat), false, Hero);
		Hero->GetCapsuleComponent()->InitSweepCollisionParams(Params, Response);
		Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	}

	/** Could the hero stand at this spot of the map? -> his capsule's middle there. */
	bool FreeToStand(const ACharacter* Hero, const FVector& Near, FVector& OutMiddle)
	{
		const UWorld* World = Hero->GetWorld();
		const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
		FCollisionQueryParams Params;
		FCollisionResponseParams Response;
		LevelQuery(Hero, Params, Response);
		FHitResult Ground;
		if (!World->LineTraceSingleByChannel(Ground, Near + FVector(0.0, 0.0, HalfHeight), Near - FVector(0.0, 0.0, HalfHeight + 200.0), Channel, Params, Response)
			|| Ground.bStartPenetrating || Ground.ImpactNormal.Z < 0.8)
		{
			return false;
		}
		OutMiddle = Ground.ImpactPoint + FVector(0.0, 0.0, HalfHeight + 3.0);
		return !World->OverlapBlockingTestByChannel(OutMiddle + FVector(0.0, 0.0, 4.0), FQuat::Identity, Channel, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params, Response);
	}

	/**
	 * The nearest wall round the hero that a step could cross: upright, as high as his chest, with a free place to
	 * stand in front of it and another behind it, a step of no more than MaxStep between the two. (A wall here is
	 * anything solid of the level that stands so: a house's wall, a fence, a market stall.)
	 */
	bool FindWall(const ACharacter* Hero, float Reach, float MaxStep, FVector& OutNear, FVector& OutFar, float& OutYaw, FString& OutWhat)
	{
		const UWorld* World = Hero->GetWorld();
		const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
		FCollisionQueryParams Params;
		FCollisionResponseParams Response;
		LevelQuery(Hero, Params, Response);
		const FVector From = Hero->GetActorLocation();
		const FCollisionShape Ball = FCollisionShape::MakeSphere(20.f);
		float Best = TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < 48; ++Index)
		{
			const float Yaw = Index * 7.5f;
			const FVector Dir = FRotator(0.f, Yaw, 0.f).Vector();
			FHitResult Low;
			FHitResult High;
			if (!World->SweepSingleByChannel(Low, From, From + Dir * Reach, FQuat::Identity, Channel, Ball, Params, Response) || Low.bStartPenetrating
				|| FMath::Abs(Low.ImpactNormal.Z) > 0.2 || Low.Distance >= Best || Low.Distance < Radius + 80.f)
			{
				continue;
			}
			// A wall, not a kerb or a bank: the same sweep 70 cm higher stops at the same distance.
			const FVector Up(0.0, 0.0, 70.0);
			if (!World->SweepSingleByChannel(High, From + Up, From + Up + Dir * Reach, FQuat::Identity, Channel, Ball, Params, Response) || FMath::Abs(High.Distance - Low.Distance) > 30.f)
			{
				continue;
			}
			FVector Near;
			if (!FreeToStand(Hero, Low.ImpactPoint - Dir * (Radius + 45.0), Near))
			{
				continue;
			}
			for (float Through = 40.f; Through <= MaxStep; Through += 20.f)
			{
				FVector Far;
				FHitResult Between;
				if (FreeToStand(Hero, Low.ImpactPoint + Dir * (Through + Radius), Far) && FMath::Abs(Far.Z - Near.Z) < 120.0 && FVector::Dist2D(Near, Far) <= MaxStep
					&& World->SweepSingleByChannel(Between, Near, Far, FQuat::Identity, Channel, Ball, Params, Response) && !Between.bStartPenetrating)
				{
					Best = Low.Distance;
					OutNear = Near;
					OutFar = Far;
					OutYaw = Yaw;
					OutWhat = FString::Printf(TEXT("%s, %.0f cm from where he stood, a free place %.0f cm behind its face"), *GetNameSafe(Low.GetActor()), Low.Distance, Through);
					break;
				}
			}
		}
		return Best < TNumericLimits<float>::Max();
	}

	// BSNetClick other <creature kind> [slot] | thing: a left click in a fight on this joined client, taken as the game
	// takes one (UBSCombatSubsystem::BeginFightClickForTest: the hold, the foe, the count of his orders). "other": the
	// click chose the nearest living creature of that kind (as a click on its body does), with the key of a slot pressed
	// in the same moment if one is given; "thing": it lay on a thing of a quest. The judgement two frames on is the
	// game's own (JudgeFightClick), which sends it to the server, and the server judges it by its own count. Only in a
	// game started for tests. (The click's place on the screen is left out: a game with no window has no pointer.)
	void CommandClick(const TArray<FString>& Args, UWorld* World)
	{
		UBSCombatComponent* Player = UBSCombatSubsystem::GetCombatOf(OwnHero(World));
		UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
		if (!Player || !Combat || !UBSNetPlayerComponent::Local(World) || !FBSNetTools::TestsAllowed() || !Player->AsksServer())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetClick: only on a client joined to a server, in a game started for tests (-BSNetTests)"));
			return;
		}
		const FString How = Args.IsValidIndex(0) ? Args[0] : FString();
		if (How == TEXT("other") && Args.IsValidIndex(1))
		{
			// The nearest living creature of the kind that is not his foe now (BSCombatTargetNearest's way).
			const FName Kind(*Args[1]);
			UBSCombatComponent* Chosen = nullptr;
			if (const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World))
			{
				TArray<ABSCreature*> Near;
				Creatures->GetCreaturesNear(Player->GetUnitLocation(), 4000.f, Near);
				for (ABSCreature* Body : Near)
				{
					UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
					if (Unit && Body->GetCreatureId() == Kind && !Unit->IsDead() && Unit != Player->GetTarget())
					{
						Chosen = Unit;
						break;
					}
				}
			}
			if (!Chosen)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetClick: no living %s within 40 m"), *Args[1]);
				return;
			}
			if (!Combat->BeginFightClickForTest(false))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetClick: the player fights nobody (his plain attack is off)"));
				return;
			}
			Player->SetTarget(Chosen);   // what the click chose (UBSCombatSubsystem::SelectAtScreen)
			if (Args.IsValidIndex(2))
			{
				Combat->UsePlayerSkill(FCString::Atoi(*Args[2]));   // a key pressed in the same moment
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetClick: a click in a fight chose %s%s; the game judges it two frames on"), *Chosen->GetUnitName(),
				Args.IsValidIndex(2) ? *FString::Printf(TEXT(", with slot %s pressed in the same moment"), *Args[2]) : TEXT(""));
		}
		else if (How == TEXT("thing"))
		{
			if (!Combat->BeginFightClickForTest(true))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetClick: the player fights nobody (his plain attack is off)"));
				return;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetClick: a click in a fight on a thing of a quest; the game judges it two frames on"));
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetClick: want other <creature kind> [slot] | thing"));
		}
	}

	void CommandRun(const TArray<FString>& Args, UWorld* World)
	{
		// This client's own measure of its hero's run (UBSHeroMovementComponent::MeasureKeys). mark: from now. check <tag>
		// [key=value ...]: how far he is from the mark, across the ground (way), for how long his keys asked him to move
		// since (keys_ms), the most they could have carried him (most: his top speed in each of those frames, and the
		// way he needs to stop from it), and how much further than that he is (gain: above nothing only if something
		// besides his keys carried him, such as a dash the server ran). Each value against a number: equal, <key>_over,
		// <key>_under; <key>_clean...: judged only in a run whose line is clean or evenly delayed (as BSNetSent's).
		ACharacter* Hero = OwnHero(World);
		UBSHeroMovementComponent* Move = Hero ? Hero->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
		const FString Kind = Args.Num() > 0 ? Args[0] : FString();
		if (!FBSNetTools::TestsAllowed() || !Move || !(Kind == TEXT("mark") || (Kind == TEXT("check") && Args.Num() >= 2)))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetRun: want mark, or check <tag> [gain_over=<cm> keys_ms_over=<ms> ...], in a game started for tests, with a hero of this machine's player"));
			return;
		}
		if (Kind == TEXT("mark"))
		{
			Move->MeasureKeys();
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetRun: %s's run is measured from x=%.0f y=%.0f"), *IBSHeroPawn::NameOf(Hero), Move->GetKeysFrom().X, Move->GetKeysFrom().Y);
			return;
		}
		const FString& Tag = Args[1];
		const FString Here = FBSNetTools::Side(World);
		const FString Name = Word(IBSHeroPawn::NameOf(Hero));
		const double Top = Move->GetMaxSpeed();
		const double Stop = Top * Top / (2.0 * FMath::Max(static_cast<double>(Move->BrakingDecelerationWalking), 1.0));
		TMap<FString, int32> Values;
		Values.Add(TEXT("way"), FMath::RoundToInt32(FVector::Dist2D(Hero->GetActorLocation(), Move->GetKeysFrom())));
		Values.Add(TEXT("keys_ms"), FMath::RoundToInt32(Move->GetKeysSeconds() * 1000.0));
		Values.Add(TEXT("most"), FMath::RoundToInt32(Move->GetKeysWayMost() + Stop));
		Values.Add(TEXT("gain"), Values[TEXT("way")] - Values[TEXT("most")]);
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetRun %s %s %s way=%d keys_ms=%d most=%d gain=%d (measured: %s; his top speed %.0f cm/s, %.0f cm to stop from it)"), *Tag, *Here, *Name, Values[TEXT("way")], Values[TEXT("keys_ms")],
			Values[TEXT("most")], Values[TEXT("gain")], Move->AreKeysMeasured() ? TEXT("yes") : TEXT("NO, no mark was set"), Top, Stop);
		for (int32 Index = 2; Index < Args.Num(); ++Index)
		{
			FString Key;
			FString Value;
			if (!Args[Index].Split(TEXT("="), &Key, &Value))
			{
				continue;
			}
			const bool bOver = Key.RemoveFromEnd(TEXT("_over"));
			const bool bUnder = !bOver && Key.RemoveFromEnd(TEXT("_under"));
			const bool bCleanOnly = Key.RemoveFromEnd(TEXT("_clean"));
			const int32* Is = Move->AreKeysMeasured() ? Values.Find(Key) : nullptr;
			const int32 Want = FCString::Atoi(*Value);
			if (bCleanOnly && Is && !FBSNetTools::IsLineClean())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s %s: skipped (not judged: this run's line loses or unevenly delays packets on purpose; it is %d)"), *Tag, *Here, *Name, *Args[Index], *Is);
			}
			else if (Is && (bOver ? *Is > Want : bUnder ? *Is < Want : *Is == Want))
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s %s: yes (it is %d)"), *Tag, *Here, *Name, *Args[Index], *Is);
			}
			else
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s %s: NO (%s)"), *Tag, *Here, *Name, *Args[Index], Is ? *FString::Printf(TEXT("it is %d"), *Is) : TEXT("no such value, or no mark was set"));
			}
		}
	}

	void CommandClockTest(const TArray<FString>& Args, UWorld* World)
	{
		// This client and the server's clock (the judge's ninth read). hold: the server's word that its clock is void is
		// kept back, when it comes, until this client's hero's next dash begins to be shown here (as if it were still on
		// its way while the show runs; then the show stops); replay: the last answer of the server's clock this client
		// took comes again (as one the server sent before that word, come after it); read: whether this client can read
		// the server's clock now (heard.clock_readable or heard.clock_unreadable); newcomer: this client forgets all it
		// heard of the server's clock, as a client that joins now, and the server forgets that it told this player that
		// its clock is void (its next ask must be answered by that word, once: the judge's tenth read).
		const APlayerController* Controller = World && FBSNetTools::TestsAllowed() && FBSNet::IsJoinedClient(World) ? World->GetFirstPlayerController() : nullptr;
		UBSNetPlayerComponent* Part = Controller ? Controller->FindComponentByClass<UBSNetPlayerComponent>() : nullptr;
		const FString Verb = Args.Num() > 0 ? Args[0] : FString();
		if (!Part || (Verb != TEXT("hold") && Verb != TEXT("replay") && Verb != TEXT("read") && Verb != TEXT("newcomer")))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetClockTest: want hold | replay | read | newcomer, on a client joined to a server started for tests"));
			return;
		}
		if (Verb == TEXT("hold"))
		{
			Part->bTestHoldsClockVoid = true;
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetClockTest: this client will keep the server's word that its clock is void back until its hero's next dash begins to be shown"));
		}
		else if (Verb == TEXT("replay"))
		{
			Part->TestReplayClock();
		}
		else if (Verb == TEXT("newcomer"))
		{
			Part->TestNewcomerClock();
		}
		else
		{
			Part->TestReadClock();
		}
	}

	void CommandGlideEnd(const TArray<FString>& Args, UWorld* World)
	{
		// BSNetGlideEnd <tag> <end word> <cm>: this client's own hero's last glide ended so (wall, landed, ...), where it
		// ended (the capsule's middle) within so many cm across of the middle of this machine's test block (BSNetBlock
		// ... both): the glide met that block, and not something else. This client's own check (online_cheats).
		const APlayerController* Mine = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Hero = Mine ? Mine->GetPawn() : nullptr;
		const UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
		const double Most = Args.Num() == 3 ? FCString::Atod(*Args[2]) : -1.0;
		if (!Glide || Args.Num() != 3 || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed() || !FMath::IsFinite(Most) || Most <= 0.0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetGlideEnd: want <tag> <end word> <cm>, on a client joined to a server started for tests, whose hero has a glider"));
			return;
		}
		const FBSGlideReport& Last = Glide->GetLastReport();
		// (This world's block, and where his capsule's middle ended: within its bounds grown by his capsule and 30 cm,
		// height too, so that another wall within reach across, but above or below the block, fails.)
		const AActor* Block = FBSNetTools::TestBlockHere.Get();
		const bool bBlock = Block && Block->GetWorld() == World;
		const double Across = bBlock ? FVector::Dist2D(Last.EndLocation, FBSNetTools::TestBlockCenter) : -1.0;
		float Radius = 0.f;
		float HalfHeight = 0.f;
		Hero->GetSimpleCollisionCylinder(Radius, HalfHeight);
		const FBox Bounds = bBlock ? Block->GetComponentsBoundingBox(true) : FBox(ForceInit);
		const bool bAgainst = bBlock && Bounds.IsValid && Bounds.ExpandBy(FVector(Radius + 30.0, Radius + 30.0, HalfHeight + 30.0)).IsInsideOrOn(Last.EndLocation);
		// (And what blocks his capsule, grown by 30 cm, where the glide ended is the block and nothing else: another wall
		// there, within the block's bounds too, fails. Looked for as his own capsule meets things, his own and what he
		// carries left out.)
		bool bMetBlock = false;
		TArray<FString> Others;
		if (bBlock)
		{
			const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Hero->GetRootComponent());
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BSNetGlideEnd), false, Hero);
			TArray<AActor*> Carried;
			Hero->GetAttachedActors(Carried, true, true);
			Params.AddIgnoredActors(Carried);
			const FCollisionResponseParams Responses = Body ? FCollisionResponseParams(Body->GetCollisionResponseToChannels()) : FCollisionResponseParams::DefaultResponseParam;
			TArray<FOverlapResult> Touching;
			World->OverlapMultiByChannel(Touching, Last.EndLocation, FQuat::Identity, Body ? Body->GetCollisionObjectType() : ECC_Pawn,
				FCollisionShape::MakeCapsule(Radius + 30.f, HalfHeight + 30.f), Params, Responses);
			for (const FOverlapResult& Each : Touching)
			{
				if (!Each.bBlockingHit)
				{
					continue;
				}
				if (Each.GetActor() == Block)
				{
					bMetBlock = true;
				}
				else
				{
					Others.AddUnique(Each.GetActor() ? Each.GetActor()->GetName() : FString(TEXT("a thing of no actor")));
				}
			}
		}
		const bool bOnlyBlock = bMetBlock && Others.Num() == 0;
		const FString Met = !bBlock ? FString() : bOnlyBlock ? FString(TEXT("; the block is the only solid thing within 30 cm of his capsule there"))
			: FString::Printf(TEXT("; within 30 cm of his capsule there: %s%s"), bMetBlock ? TEXT("the block, and ") : TEXT("not the block; "),
				Others.Num() > 0 ? *FString::Join(Others, TEXT(", ")) : TEXT("nothing else"));
		const bool bYes = !Glide->IsGliding() && Args[1] == UBSGlideComponent::EndWord(Last.Reason) && bBlock && Across <= Most && bAgainst && bOnlyBlock;
		const FString Is = Glide->IsGliding() ? FString(TEXT("he still glides"))
			: FString::Printf(TEXT("it ended %s at x=%.0f y=%.0f z=%.0f, %s"), UBSGlideComponent::EndWord(Last.Reason), Last.EndLocation.X, Last.EndLocation.Y, Last.EndLocation.Z,
				bBlock ? *FString::Printf(TEXT("%.0f cm across from the middle of the test block at x=%.0f y=%.0f, %s its bounds (z=%.0f to %.0f) grown by his capsule"), Across,
					FBSNetTools::TestBlockCenter.X, FBSNetTools::TestBlockCenter.Y, bAgainst ? TEXT("within") : TEXT("outside"), Bounds.Min.Z, Bounds.Max.Z)
					: TEXT("and this client has no test block")) + Met;
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s glide ended %s within %s cm of the test block: yes (%s)"), *Args[0], *FBSNetTools::Side(World), *Args[1], *Args[2], *Is);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s glide ended %s within %s cm of the test block: NO (%s)"), *Args[0], *FBSNetTools::Side(World), *Args[1], *Args[2], *Is);
		}
	}

	void CommandStall(const TArray<FString>& Args, UWorld* World)
	{
		// This client's game stands still for so long (at most 5 s), as a machine that hangs: no frame, no move, no word
		// dealt with meanwhile. What runs by a clock here must go by the real one: a frame after a stall is cut short
		// on the world's clock. With "show <dash>": not now, but a tenth of a second after that dash of its hero (by its
		// number, as the server counts this player's dashes) begins to be shown here (within 30 s), in the middle of the
		// show whatever the line's delay (counted: heard.stall_in_show). With "begin <dash>": right after this client
		// reads the server's clock for that dash's beginning (heard.stall_at_begin). Either is for that one dash: if its
		// show is over sooner, its beginning is never shown or never comes (a word lost on a line that loses packets),
		// its end is heard first, or a later dash begins, the stall is given up (heard.stall_given_up, said with no
		// error: whether that is a fault is the script's own check, which a lossy run may leave unjudged), and no other
		// dash is stalled in its place. (The judge's eighth read: a stall armed for "the next dash" could take a later
		// one when a beginning was lost, or when two came before it looked.)
		const float Seconds = Args.Num() > 0 ? FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 5.f) : 0.f;
		const bool bInShow = Args.Num() >= 3 && Args[1] == TEXT("show");
		const bool bAtBegin = Args.Num() >= 3 && Args[1] == TEXT("begin");
		const int32 Dash = Args.Num() >= 3 ? FCString::Atoi(*Args[2]) : 0;
		if (!FBSNetTools::TestsAllowed() || !FBSNet::IsJoinedClient(World) || Seconds <= 0.f || (Args.Num() >= 2 && ((!bInShow && !bAtBegin) || Dash <= 0)))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetStall: want <seconds> (at most 5) [show <dash> | begin <dash>], on a client joined to a server started for tests"));
			return;
		}
		if (bAtBegin)
		{
			UBSNetUnitComponent::TestDashBeginStall = Seconds;
			UBSNetUnitComponent::TestDashBeginStallFor = Dash;
			UBSNetUnitComponent::TestDashBeginStallUntil = FPlatformTime::Seconds() + 30.0;
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetStall: this client will stand still for %.2f s right after reading the server's clock for its hero's dash %d"), Seconds, Dash);
			return;
		}
		auto Stall = [](const UWorld* Where, float For)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetStall: this client stands still for %.2f s from now (its world's clock says %.2f)"), For, Where->GetTimeSeconds());
			FPlatformProcess::Sleep(For);
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetStall: this client goes on"));
		};
		if (!bInShow)
		{
			Stall(World, Seconds);
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetStall: this client will stand still for %.2f s a tenth of a second after its hero's dash %d begins to be shown"), Seconds, Dash);
		const TWeakObjectPtr<UWorld> WeakWorld(World);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld, Seconds, Stall, Target = Dash, Since = -1.0, Until = FPlatformTime::Seconds() + 30.0](float) mutable -> bool
		{
			UWorld* Where = WeakWorld.Get();
			const double Now = FPlatformTime::Seconds();
			auto GiveUp = [](const TCHAR* Why, int32 For)
			{
				FBSNetRequests::Count(TEXT("heard.stall_given_up"));
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetStall: this client did not stand still: %s (dash %d)"), Why, For);
				return false;
			};
			if (!Where || Now > Until)
			{
				return GiveUp(TEXT("the dash was not shown here for a tenth of a second within 30 s"), Target);
			}
			const ACharacter* Hero = OwnHero(Where);
			const UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero);
			const UBSNetUnitComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetUnitComponent>() : nullptr;
			if (!Unit || !Net)
			{
				return true;
			}
			if (Net->GetBegunDashNumber() > Target)
			{
				return GiveUp(TEXT("a later dash began before the one it was for had been shown for a tenth of a second"), Target);
			}
			const bool bShows = Net->GetActiveDashNumber() == Target && Net->IsDashShowRunning();
			if (!bShows && Net->GetEndedDashNumber() >= Target)
			{
				return GiveUp(TEXT("the end of the dash it was for was heard before it had been shown for a tenth of a second"), Target);
			}
			if (!bShows)
			{
				Since = -1.0;
				return true;
			}
			if (Since < 0.0)
			{
				Since = Now;
			}
			if (Now - Since < 0.1)
			{
				return true;
			}
			FBSNetRequests::Count(TEXT("heard.stall_in_show"));
			Stall(Where, Seconds);
			return false;
		}));
	}

	void CommandLimit(const TArray<FString>& Args, UWorld* World)
	{
		if (UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World))
		{
			Part->ServerTest(TEXT("limit"), Args.IsValidIndex(0) ? Args[0] : FString());
		}
	}

	void CommandCheat(const TArray<FString>& Args, UWorld* World)
	{
		ACharacter* Hero = OwnHero(World);
		IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		const FString What = Args.IsValidIndex(0) ? Args[0] : FString();
		const float Value = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 0.f;
		if (!Hero)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheat: the player has no hero"));
			return;
		}
		// A test of the server's check: it does nothing in single player, and nothing in a game not started for tests.
		if (!UBSNetPlayerComponent::Local(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheat: only on a client joined to a server, in a game started for tests (-BSNetTests)"));
			return;
		}
		if (GOwnRunSpeed <= 0.f)
		{
			GOwnRunSpeed = Body->GetRunSpeed();
		}
		auto StepTo = [Hero](const FVector& To)
		{
			GCheatFrom = Hero->GetActorLocation();
			bCheatFrom = true;
			GCheatAt = Hero->GetWorld() ? Hero->GetWorld()->GetTimeSeconds() : 0.0;
			Hero->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
		};
		if (What == TEXT("speed"))
		{
			// This client's own hero runs that many times too fast: the server's check must set him back.
			Body->SetRunSpeed(GOwnRunSpeed * FMath::Clamp(Value, 0.1f, 20.f));
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client's hero runs at %.0f cm/s (his own speed is %.0f)"), Body->GetRunSpeed(), GOwnRunSpeed);
		}
		else if (What == TEXT("step"))
		{
			// Set forward along his facing with no regard for what stands in the way.
			const FVector To = Hero->GetActorLocation() + FRotator(0.f, Hero->GetActorRotation().Yaw, 0.f).Vector() * Value;
			StepTo(To);
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client set its hero %.0f cm forward, to x=%.0f y=%.0f z=%.0f, through whatever stands there"), Value, To.X, To.Y, To.Z);
			if (Args.IsValidIndex(2))
			{
				// With a tag: this client's own check that the step really put its hero where it was set, a step forward
				// of more than nothing (a later putback proves nothing of a hero that never moved): within a tenth of
				// the step of the very place.
				const float Moved = static_cast<float>(FVector::Dist(Hero->GetActorLocation(), GCheatFrom));
				const float Off = static_cast<float>(FVector::Dist(Hero->GetActorLocation(), To));
				const FString Name = IBSHeroPawn::NameOf(Hero).Replace(TEXT(" "), TEXT("_"));
				if (Value > 0.f && Off <= Value * 0.1f)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s stepped=1: yes (%.0f cm from where he stood, %.0f cm from where he was set)"), *Args[2], *FBSNetTools::Side(World), *Name, Moved, Off);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s stepped=1: NO (a step of %.0f cm; %.0f cm from where he stood, %.0f cm from where he was set)"), *Args[2], *FBSNetTools::Side(World), *Name, Value, Moved, Off);
				}
			}
		}
		else if (What == TEXT("up"))
		{
			// Set straight up into the air: higher than any jump takes him.
			const FVector To = Hero->GetActorLocation() + FVector(0.0, 0.0, Value);
			StepTo(To);
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client set its hero %.0f cm up, to x=%.0f y=%.0f z=%.0f"), Value, To.X, To.Y, To.Z);
		}
		else if (What == TEXT("wall"))
		{
			// Find a wall near him and ask the server to put him in front of it, facing it (an honest move: BSNetPlace).
			FVector Near = FVector::ZeroVector;
			float Yaw = 0.f;
			FString Which;
			UBSNetPlayerComponent* Part = UBSNetPlayerComponent::Local(World);
			bWallFound = Part && FindWall(Hero, Value > 0.f ? Value : 3000.f, 700.f, Near, GWallFar, Yaw, Which);
			// The step itself is short, 1.5 m into the wall or through it: near enough to the server's own run of his
			// moves to pass that rule of the check, so that it is the wall that stops him.
			GWallFar = Near + FRotator(0.f, Yaw, 0.f).Vector() * 150.0;
			if (!bWallFound)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheat wall: no wall a step could cross within %.0f cm of x=%.0f y=%.0f (or this game is not joined to a server)"),
					Value > 0.f ? Value : 3000.f, Hero->GetActorLocation().X, Hero->GetActorLocation().Y);
				return;
			}
			Part->ServerTest(TEXT("place"), FString::Printf(TEXT("%.1f %.1f %.1f %.1f"), Near.X, Near.Y, Near.Z, Yaw));
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat wall: %s; asked the server for the place in front of it, x=%.0f y=%.0f z=%.0f, facing %.0f"), *Which, Near.X, Near.Y, Near.Z, Yaw);
		}
		else if (What == TEXT("through"))
		{
			if (!bWallFound)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetCheat through: no wall was found (BSNetCheat wall first)"));
				return;
			}
			StepTo(GWallFar);
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client set its hero %.0f cm forward into the wall, to x=%.0f y=%.0f z=%.0f"),
				FVector::Dist(GCheatFrom, GWallFar), GWallFar.X, GWallFar.Y, GWallFar.Z);
		}
		else if (What == TEXT("putback"))
		{
			// This client's own check after a step: is its hero where he stood before it again? A line of the same kind
			// as BSNetSee's checks (Tools/Online/net_see.py counts it). It looks no sooner than PutBackWait after the
			// step: under delay and loss the other client's two words, sent a second apart, once came in one frame, and
			// the check ran in the frame of the step itself, before any server could answer (run r30lag, 4 Dec 2026).
			const FString Tag = Args.IsValidIndex(1) ? Args[1] : FString(TEXT("untagged"));
			const float Within = Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 150.f;
			const TWeakObjectPtr<ACharacter> WeakHero(Hero);
			auto Look = [WeakHero, Tag, Within]()
			{
				const ACharacter* Him = WeakHero.Get();
				UWorld* Where = Him ? Him->GetWorld() : nullptr;
				if (!Him || !Where)
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s put_back=1: NO (the hero is gone)"), *Tag);
					return;
				}
				const float Off = bCheatFrom ? static_cast<float>(FVector::Dist(Him->GetActorLocation(), GCheatFrom)) : -1.f;
				const FString Name = IBSHeroPawn::NameOf(Him).Replace(TEXT(" "), TEXT("_"));
				if (bCheatFrom && Off <= Within)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetExpect %s %s %s put_back=1: yes (%.0f cm from where he stood before the step)"), *Tag, *FBSNetTools::Side(Where), *Name, Off);
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("BSNetExpect %s %s %s put_back=1: NO (he is %.0f cm from where he stood before the step)"), *Tag, *FBSNetTools::Side(Where), *Name, Off);
				}
			};
			const double Since = bCheatFrom ? World->GetTimeSeconds() - GCheatAt : PutBackWait;
			if (Since >= PutBackWait)
			{
				Look();
			}
			else
			{
				FTimerHandle Handle;
				World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(Look), static_cast<float>(PutBackWait - Since), false);
				UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat putback: the step was %.2f s ago; the check waits %.2f s more"), Since, PutBackWait - Since);
			}
		}
		else if (What == TEXT("stay"))
		{
			// He does not take the place the server sends him: his client goes on reporting where its own moves put
			// him (UBSHeroMovementComponent::bTestTakesNoPlace), as a client the server's place has not reached yet.
			UBSHeroMovementComponent::bTestTakesNoPlace = true;
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client takes no place the server sends (its hero stays at x=%.0f y=%.0f z=%.0f)"), Hero->GetActorLocation().X, Hero->GetActorLocation().Y, Hero->GetActorLocation().Z);
		}
		else if (What == TEXT("wing"))
		{
			// He reports every move as made under an open wing, in moves as long as a move may be
			// (UBSHeroMovementComponent::bTestReportsWing): right after the server has placed him, moves the server
			// leaves to his client and allows a fall's way, from wherever his client has him. "wing off": no longer;
			// the other cheats stay as they are.
			UBSHeroMovementComponent::bTestReportsWing = !(Args.IsValidIndex(1) && Args[1] == TEXT("off"));
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client %s"), UBSHeroMovementComponent::bTestReportsWing
				? TEXT("reports every move of its hero as made under an open wing, and stands still a tenth of a second in each frame (long moves)") : TEXT("reports its hero's moves without the wing again, at its own pace"));
		}
		else if (What == TEXT("ride"))
		{
			// The request his own call would send (the H key's) for the mount named, whatever his client holds of his right
			// to ride: the server holds a call of his own to his book's right and to his own mount (online_ride_right).
			// "ride <mount> test": the request a test command or the admin panel sends, which only a server for tests takes.
			const FName MountId(Args.IsValidIndex(1) ? *Args[1] : TEXT(""));
			const bool bOwnCall = !(Args.IsValidIndex(2) && Args[2] == TEXT("test"));
			UBSNetHeroComponent* Net = Hero->FindComponentByClass<UBSNetHeroComponent>();
			if (Net)
			{
				Net->TestAskMount(MountId, bOwnCall);
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat ride %s: %s"), *MountId.ToString(), !Net ? TEXT("NO, his hero has no net component")
				: bOwnCall ? TEXT("asked of the server as his own call") : TEXT("asked of the server as a test's call"));
		}
		else if (What == TEXT("rideoff"))
		{
			// The word his client sends when he wants no mount (ServerMountOff), alone: it drops a request that waits on the
			// server, and takes him off a mount the server put him on by BSNetCheat ride (online_ride_right).
			UBSNetHeroComponent* Net = Hero->FindComponentByClass<UBSNetHeroComponent>();
			if (Net)
			{
				Net->TestAskMountOff();
			}
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat rideoff: %s"), Net ? TEXT("sent to the server") : TEXT("NO, his hero has no net component"));
		}
		else if (What == TEXT("afloat"))
		{
			// He takes the server's places again, and reports every move from where he stands as a swimmer's
			// (UBSHeroMovementComponent::bTestReportsAfloat): at a place the server has just put him, a report near that
			// place which a later rule of the check refuses (no water there).
			UBSHeroMovementComponent::bTestTakesNoPlace = false;
			UBSHeroMovementComponent::bTestReportsAfloat = true;
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: this client takes the server's places again, and reports every move of its hero as a swimmer's, where he stands"));
		}
		else
		{
			Body->SetRunSpeed(GOwnRunSpeed);
			UBSHeroMovementComponent* Move = Hero->FindComponentByClass<UBSHeroMovementComponent>();
			UE_LOG(LogBrokenSky, Display, TEXT("BSNetCheat: off, this client's hero runs at his own %.0f cm/s again%s%s"), GOwnRunSpeed,
				UBSHeroMovementComponent::bTestTakesNoPlace ? *FString::Printf(TEXT(", and takes the server's place again (%d let go by meanwhile)"), Move ? Move->PlacesNotTaken : 0) : TEXT(""),
				UBSHeroMovementComponent::bTestReportsAfloat ? TEXT(", and reports his moves as they are again") : TEXT(""));
			UBSHeroMovementComponent::bTestTakesNoPlace = false;
			UBSHeroMovementComponent::bTestReportsWing = false;
			if (UBSHeroMovementComponent::bTestReportsAfloat)
			{
				// (He stood in the air as a swimmer: from now he falls onto whatever is under him, as his own moves have it.)
				UBSHeroMovementComponent::bTestReportsAfloat = false;
				if (Move && Move->MovementMode == MOVE_Flying)
				{
					Move->SetMovementMode(MOVE_Falling);
				}
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GBSNetSee(TEXT("BSNetSee"), TEXT("BSNetSee <tag> [who=<name> key=value ...]: every machine writes its line for each player's hero, and checks the pairs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSee));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSeeWait(TEXT("BSNetSeeWait"), TEXT("BSNetSeeWait <tag>: the script's lines from here wait until every client has written the snapshot <tag> this client asked for (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetSeeWait: want <tag> of a snapshot this client asked for, in a test script"));
				return;
			}
			FBSNetTools::WaitForSnapshot(World, Args[0]);
		}));
	FAutoConsoleCommandWithWorldAndArgs GBSNetGuard(TEXT("BSNetGuard"), TEXT("BSNetGuard <tag> [who=<name> refused_over=0 since=<tag> refused_since=0 ...]: the server's count of places taken and refused for each hero (_since: its rise since the line since=<tag> names, of that hero)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandGuard));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPerf(TEXT("BSNetPerf"), TEXT("BSNetPerf <tag> <seconds>: the server measures its world's ticks and writes the result."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPerf));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPlace(TEXT("BSNetPlace"), TEXT("BSNetPlace <x> <y> <z> [yaw]: the server puts this client's hero there."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPlace));
	FAutoConsoleCommandWithWorldAndArgs GBSNetThrow(TEXT("BSNetThrow"), TEXT("BSNetThrow <cm> [yaw] [up]: the server throws this client's hero as a blow's knockback throws a body, landing about so far off (up: its speed up in cm/s, in place of the knockback's own)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandThrow));
	FAutoConsoleCommandWithWorldAndArgs GBSNetUndying(TEXT("BSNetUndying"), TEXT("BSNetUndying <1 or 0>: this client's hero never loses his last point of health on the server (the tests of a long fall)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandUndying));
	FAutoConsoleCommandWithWorldAndArgs GBSNetGroundPast(TEXT("BSNetGroundPast"), TEXT("BSNetGroundPast <tag> <up cm> <0|1>: does the server's move check find ground for this client's hero inside the other hero's body, so high over where he stands?"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandGroundPast));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPlaceOther(TEXT("BSNetPlaceOther"), TEXT("BSNetPlaceOther <x> <y> <z> [yaw]: the server puts the other player's hero there (one script sets the scene for both)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPlaceOther));
	FAutoConsoleCommandWithWorldAndArgs GBSNetShot(TEXT("BSNetShot"), TEXT("BSNetShot <name>: every client takes a picture now, Saved/Tests/<name>_<its hero>.png."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandShot));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSlomo(TEXT("BSNetSlomo"), TEXT("BSNetSlomo <rate> [force [unguarded]]: the server's world slower (1 is normal; force: as it is, up to 4, which the server's clock guard holds back to 1; unguarded: not for a second, and its clock is void from then on)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSlomo));
	FAutoConsoleCommandWithWorldAndArgs GBSNetBookHold(TEXT("BSNetBookHold"), TEXT("BSNetBookHold <seconds>: on a server for tests, this client's hero's next request for a mount finds his book unknown for so long from its coming (online_ride_right)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandBookHold));
	FAutoConsoleCommandWithWorldAndArgs GBSNetJoinChecks(TEXT("BSNetJoinChecks"), TEXT("BSNetJoinChecks <ms>: the server lets this client's hero's moves pass unchecked until they add up to so many milliseconds, and checks them together (0: one by one)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandJoinChecks));
	FAutoConsoleCommandWithWorldAndArgs GBSNetDropRule(TEXT("BSNetDropRule"), TEXT("BSNetDropRule: the server judges the drop's rule at its edges, with a fixed time between checks (net.drop_rule_checked, net.drop_rule_wrong)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandDropRule));
	FAutoConsoleCommandWithWorldAndArgs GBSNetWatch(TEXT("BSNetWatch"), TEXT("BSNetWatch <0|1|2> [distance height yaw]: this client's camera on the other player's hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandWatch));
	FAutoConsoleCommandWithWorldAndArgs GBSNetWatchOther(TEXT("BSNetWatchOther"), TEXT("BSNetWatchOther <0|1|2> [distance height yaw]: the OTHER client's camera on this client's hero (one script directs both views)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandWatchOther));
	FAutoConsoleCommandWithWorldAndArgs GBSNetOther(TEXT("BSNetOther"), TEXT("BSNetOther <a test word>: the OTHER client runs it on its own console (BSUIExpect plate.Saelis shown)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandOther));
	FAutoConsoleCommandWithWorldAndArgs GBSNetOtherWait(TEXT("BSNetOtherWait"), TEXT("BSNetOtherWait <tag>: the script's lines from here wait until the other client has judged every word this script sent it with BSNetOther (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandOtherWait));
	FAutoConsoleCommandWithWorldAndArgs GBSNetPeopleWait(TEXT("BSNetPeopleWait"), TEXT("BSNetPeopleWait <tag>: the script's lines from here wait until the bodies this client asked for in the background for its people have come (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandPeopleWait));
	FAutoConsoleCommandWithWorldAndArgs GBSNetStartTogether(TEXT("BSNetStartTogether"), TEXT("BSNetStartTogether <players> [from <meeting>]: the script's lines from here wait until that many players' scripts have come to this line; then they all go on at once (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandStartTogether));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSkillReady(TEXT("BSNetSkillReady"), TEXT("BSNetSkillReady <tag> <slot>: the script's lines from here wait until the server has this client's hero's skill in that slot ready by its own timers, and this window by its own (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSkillReady));
	FAutoConsoleCommandWithWorldAndArgs GBSNetUnit(TEXT("BSNetUnit"), TEXT("BSNetUnit <tag> <name> [key=value ...]: every machine writes its line for the unit of that name nearest its player's hero, and checks the pairs."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandUnit));
	FAutoConsoleCommandWithWorldAndArgs GBSNetUnitHere(TEXT("BSNetUnitHere"), TEXT("BSNetUnitHere <tag> <name> [key=value ...]: this machine's own line of BSNetUnit (the server asks each client for it)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandUnitHere));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSpawn(TEXT("BSNetSpawn"), TEXT("BSNetSpawn <creature kind> [forward right]: the server makes one creature of that kind near this client's hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSpawn));
	FAutoConsoleCommandWithWorldAndArgs GBSNetGive(TEXT("BSNetGive"), TEXT("BSNetGive <item> [count] | silver <amount> | level <level>: the server puts it in this client's hero's bag, or sets his level (a test of the bag, trade and lessons)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandGive));
	FAutoConsoleCommandWithWorldAndArgs GBSNetHurt(TEXT("BSNetHurt"), TEXT("BSNetHurt <self|other|a unit's name> <amount> [living]: the server hurts that unit, the nearest of that name, or with 'living' the nearest that still lives (a test of death and standing up)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandHurt));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSkillNear(TEXT("BSNetSkillNear"), TEXT("BSNetSkillNear <slot> <a unit's name> <within cm> <seconds> [theirs]: the server uses that slot for this client's hero the moment a living unit of that name (with 'theirs': another hero's own) stands within that reach of him, as his key would (a scene whose creatures move on their own). A meeting of the scripts waits for it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSkillNear));
	FAutoConsoleCommandWithWorldAndArgs GBSNetAsk(TEXT("BSNetAsk"), TEXT("BSNetAsk <kind> <times> [whole numbers ...]: this client sends that request to the server so many times (a cheater's)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandAsk));
	FAutoConsoleCommandWithWorldAndArgs GBSNetRequests(TEXT("BSNetRequests"), TEXT("BSNetRequests <tag> [taken_over=0 dropped_over=0 unknown_over=0 key_since=n ...]: the server's count of the players' requests (_since: its rise since the last check)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandRequests));
	FAutoConsoleCommandWithWorldAndArgs GBSNetCheat(TEXT("BSNetCheat"), TEXT("BSNetCheat speed <times> | step <cm> [tag] | up <cm> | wall [reach] | through | putback <tag> [cm] | stay | wing [off] | afloat | ride <mount> [test] | rideoff | off: this client cheats, to prove the server's check (stay: it takes no place the server sends; afloat: it takes them again and reports every move as a swimmer's)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandCheat));
	FAutoConsoleCommandWithWorldAndArgs GBSNetClick(TEXT("BSNetClick"), TEXT("BSNetClick other <creature kind> [slot] | thing: a left click in a fight, taken and judged by the game (the server judges its end)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandClick));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSeeHere(TEXT("BSNetSeeHere"), TEXT("BSNetSeeHere <tag> [who=<name> key=value ...]: this machine's own line for each player's hero now, and its check (no other machine's)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSeeHere));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSeeServer(TEXT("BSNetSeeServer"), TEXT("BSNetSeeServer <tag> [who=<name> key=value ...]: the server's own line for each player's hero when the word reaches it, and its check."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSeeServer));
	FAutoConsoleCommandWithWorldAndArgs GBSNetSent(TEXT("BSNetSent"), TEXT("BSNetSent <tag> [kind=count ...]: the requests this client sent since its last BSNetSent, against what the script expects."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandSent));
	FAutoConsoleCommandWithWorldAndArgs GBSNetAim(TEXT("BSNetAim"), TEXT("BSNetAim point <forward cm> <right cm> [up cm] | swing | ahead | unit <name> | none: mixed aiming's aim of this machine's hero's next use of a skill (BSCombatUse), set by hand where no pointer is. slope [reach cm]: the server tries its ground search for a circle on sloping land near this hero."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandAim));
	FAutoConsoleCommandWithWorldAndArgs GBSNetDashWord(TEXT("BSNetDashWord"), TEXT("BSNetDashWord keep | send | bare | early | overdue | endlate <seconds> | other | noclock both|end | ahead <seconds> | after <seconds> | hold <seconds> both|end: this client keeps back its word that it has shown a dash the server ran to its end (the server's clock then ends its wait), sends it as a client does, sends it with a stamp ahead of its moves or later, reads the server's clock as one that has not heard it, or deals with the dash's words late. other: the server deals with that word as the other player would send it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandDashWord));
	FAutoConsoleCommandWithWorldAndArgs GBSNetMoves(TEXT("BSNetMoves"), TEXT("BSNetMoves stop | late [seconds] | wrap <seconds> | join <seconds> | send: this client makes and sends no moves, as one whose movement packets stopped (its requests still go); waits so long between the moves it sends and joins the ones between (join); keeps back the moves it makes while a dash is shown and sends them after its word that the dash was shown; or sends them as a client does."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandMoves));
	FAutoConsoleCommandWithWorldAndArgs GBSNetOwnState(TEXT("BSNetOwnState"), TEXT("BSNetOwnState hold | drop | show: this client keeps its hero's own state back as it comes (a word of the server's that waits for it waits), or shows it again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandOwnState));
	FAutoConsoleCommandWithWorldAndArgs GBSNetBlock(TEXT("BSNetBlock"), TEXT("BSNetBlock <forward cm> <right cm> <height cm> [lift <cm>] [level [below <cm>]] [tilt <degrees>] [ism] [both] | off [both]: the server puts a solid block 2 m square near this client's hero, its foot so high over the ground there (lift; level: its middle at the hero's own height, or so far below it), its top leaning towards him by so many degrees (tilt: its near face hangs over), as an instance of an instanced mesh (ism); only the server has it (a test's rock), or every machine (both), or every machine and it stops nothing for the other players' clients (ghost), or the server and this client (alone). off takes it away."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandBlock));
	FAutoConsoleCommandWithWorldAndArgs GBSNetRun(TEXT("BSNetRun"), TEXT("BSNetRun mark | check <tag> [gain_over=<cm> keys_ms_over=<ms> way_over=<cm> most_under=<cm> ...]: this client measures its own hero's run from the mark: how far he is from it, for how long his keys asked him to move, the most they could have carried him, and how much further he is (gain)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandRun));
	FAutoConsoleCommandWithWorldAndArgs GBSNetShove(TEXT("BSNetShove"), TEXT("BSNetShove <x cm> <y cm> <z cm>: on this client only, every other player's hero is moved so far and set falling, as a wrong step of its own would leave him (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() != 3 || !FBSNet::IsJoinedClient(World) || !UBSNetPlayerComponent::Local(World))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetShove: want <x cm> <y cm> <z cm>, on a client joined to a server"));
				return;
			}
			const FVector By(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
			if (!Args[0].IsNumeric() || !Args[1].IsNumeric() || !Args[2].IsNumeric() || By.ContainsNaN() || By.GetAbsMax() > 1000.0)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetShove: each way is a number of at most 1000 cm"));
				return;
			}
			int32 Moved = 0;
			for (TActorIterator<ACharacter> It(World); It; ++It)
			{
				UBSHeroMovementComponent* Move = It->GetLocalRole() == ROLE_SimulatedProxy && It->GetPlayerState() ? It->FindComponentByClass<UBSHeroMovementComponent>() : nullptr;
				if (Move)
				{
					It->SetActorLocation(It->GetActorLocation() + By, false, nullptr, ETeleportType::TeleportPhysics);
					Move->SetMovementMode(MOVE_Falling);
					++Moved;
					UE_LOG(LogBrokenSky, Display, TEXT("BSNetShove: this client has %s at %s now, falling"), *GetNameSafe(*It), *It->GetActorLocation().ToCompactString());
				}
			}
			if (Moved == 0)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSNetShove: no other player's hero is here"));
			}
		}));
	FAutoConsoleCommandWithWorldAndArgs GBSNetStall(TEXT("BSNetStall"), TEXT("BSNetStall <seconds> [show <dash> | begin <dash>]: this client's game stands still for so long (at most 5 s), as a machine that hangs; with show, a tenth of a second after that dash of its hero begins to be shown; with begin, right after reading the server's clock for that dash's beginning."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandStall));
	FAutoConsoleCommandWithWorldAndArgs GBSNetGlideEnd(TEXT("BSNetGlideEnd"), TEXT("BSNetGlideEnd <tag> <end word> <cm>: this client's own hero's last glide ended so (wall, landed, ...), within so many cm across of the middle of this machine's test block (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandGlideEnd));
	FAutoConsoleCommandWithWorldAndArgs GBSNetClockTest(TEXT("BSNetClockTest"), TEXT("BSNetClockTest hold | replay | read | newcomer: this client keeps the server's word that its clock is void back until its hero's next dash begins to be shown; takes the last answer of the server's clock again; says whether it can read the server's clock now; or forgets all it heard of that clock, as a client that joins now, and the server forgets it told this player."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandClockTest));
	FAutoConsoleCommandWithWorldAndArgs GBSNetLimit(TEXT("BSNetLimit"), TEXT("BSNetLimit [requests a second]: the server's limit of a player's requests for a test (none: the settings')."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CommandLimit));
}

#endif
