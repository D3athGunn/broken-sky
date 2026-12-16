#include "BSWornCheats.h"
#include "BSWornComponent.h"
#include "BrokenSky.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "Player/BSHeroCharacter.h"
#include "BSGameSettings.h"
#include "BSGearSettings.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "BSItemTypes.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "RHIStats.h"
#include "DynamicRHI.h"

void UBSWornCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSWornCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSWornCheats>(Manager));
		}
	}));
}

void UBSWornSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UBSWornCheats::RegisterWithCheatManagers();
}

void UBSWornSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* Camera = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	if (!Camera)
	{
		bHasCamera = false;
		return;
	}
	const FVector Now = Camera->GetCameraLocation();
	const float Cut = UBSWornSettings::Get()->CameraCutDistance;
	const bool bCut = bHasCamera && Cut > 0.f && (Camera->bGameCameraCutThisFrame || FVector::DistSquared(Now, LastCamera) > FMath::Square(Cut));
	LastCamera = Now;
	bHasCamera = true;
	if (bCut)
	{
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			if (UBSWornComponent* Worn = It->FindComponentByClass<UBSWornComponent>())
			{
				Worn->CameraCut();
			}
		}
	}
}

namespace
{
	UBSWornComponent* WornOf(const UCheatManagerExtension* Cheats, bool bMake)
	{
		const APlayerController* Controller = Cheats ? Cheats->GetPlayerController() : nullptr;
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Pawn)
		{
			return nullptr;
		}
		UBSWornComponent* Worn = Pawn->FindComponentByClass<UBSWornComponent>();
		if (!Worn && bMake)
		{
			Worn = NewObject<UBSWornComponent>(Pawn);
			Worn->RegisterComponent();
		}
		return Worn;
	}

	/** A hero (the player's or an AI player: both have a hero's body, IBSHeroPawn) whose body is on the heroes' skeleton. */
	bool IsHeroBody(const ACharacter* Character)
	{
		const USkeletalMeshComponent* Body = IBSHeroPawn::CharacterOf(Character) ? Character->GetMesh() : nullptr;
		const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
		return Mesh && Mesh->GetSkeleton() && Mesh->GetSkeleton()->GetName() == TEXT("SKEL_Hero");
	}

	struct FWornTally
	{
		int32 Heroes = 0, HeroesDrawn = 0, Worn = 0, Pieces = 0, PiecesDrawn = 0, Far = 0, Missing = 0, Shadows = 0;
		TSet<FString> MissingOn;
	};

	FWornTally Tally(UWorld* World)
	{
		FWornTally Out;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			if (!IsHeroBody(*It))
			{
				continue;
			}
			++Out.Heroes;
			Out.HeroesDrawn += It->GetMesh()->WasRecentlyRendered(0.25f) ? 1 : 0;
			if (const UBSWornComponent* Worn = It->FindComponentByClass<UBSWornComponent>())
			{
				int32 W = 0, P = 0, D = 0, F = 0, M = 0, S = 0;
				Worn->Count(W, P, D, F, M, S);
				Out.Shadows += S;
				Out.Worn += W;
				Out.Pieces += P;
				Out.PiecesDrawn += D;
				Out.Far += F;
				Out.Missing += M;
				if (M > 0)
				{
					Out.MissingOn.Add(GetNameSafe(It->GetMesh()->GetSkeletalMeshAsset()));
				}
			}
		}
		return Out;
	}

	FString DescribeTally(const FWornTally& T)
	{
		return FString::Printf(TEXT("%d heroes, %d of them drawn | %d worn items: %d are components now, %d of those drawn, %d with a shadow of their own, %d not made (beyond the piece's distance), %d with no mesh for their body%s"),
			T.Heroes, T.HeroesDrawn, T.Worn, T.Pieces, T.PiecesDrawn, T.Shadows, T.Far, T.Missing,
			T.MissingOn.Num() > 0 ? *(TEXT(" (") + FString::Join(T.MissingOn.Array(), TEXT(", ")) + TEXT(")")) : TEXT(""));
	}
}

void UBSWornCheats::BSWorn(FName ItemId, int32 On)
{
	UBSWornComponent* Worn = WornOf(this, true);
	if (!Worn)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWorn: no hero to dress"));
		return;
	}
	const FBSWornLook* Look = UBSWornSettings::Get()->FindLook(ItemId);
	if (!Look)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWorn: %s has no +WornLooks= row"), *ItemId.ToString());
		return;
	}
	Worn->SetWorn(On != 0 ? ItemId : NAME_None, Look->Slot);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWorn %s %d: %s"), *ItemId.ToString(), On, *Worn->Describe());
}

void UBSWornCheats::BSWornStatus()
{
	const UBSWornComponent* Worn = WornOf(this, false);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornStatus: %s"), Worn ? *Worn->Describe() : TEXT("nothing worn that shows"));
}

void UBSWornCheats::BSWornParts(int32 Bare, int32 Under)
{
	const UBSWornComponent* Worn = WornOf(this, false);
	const ACharacter* Hero = Worn ? Cast<ACharacter>(Worn->GetOwner()) : nullptr;
	const FString Body = GetNameSafe((Hero && Hero->GetMesh()) ? Hero->GetMesh()->GetSkeletalMeshAsset() : nullptr);
	int32 Parts = 0, NowBare = 0, NowUnder = 0, Wrong = 0;
	FString Line;
	if (!Worn || !Worn->CountParts(Parts, NowBare, NowUnder, &Line, &Wrong))
	{
		if (Bare >= 0 || Under >= 0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSWornParts DOES NOT HOLD: %s is a whole body, no parts beside it (asked: %d bare, %d under)"), *Body, Bare, Under);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSWornParts: %s is a whole body, no parts beside it"), *Body);
		}
		return;
	}
	// How many skinned components follow his body's pose now (parts, worn pieces), for the cost.
	int32 Followers = 0;
	TInlineComponentArray<USkeletalMeshComponent*> Skinned(Hero);
	for (const USkeletalMeshComponent* Component : Skinned)
	{
		Followers += (Component && Component->LeaderPoseComponent.Get() == Hero->GetMesh()) ? 1 : 0;
	}
	// (A cuff drawn under a worn piece, or not drawn with both its places bare, fails too: it is not in the counts.)
	const bool bEvery = NowBare + NowUnder == Parts && Wrong == 0;
	const bool bAsAsked = (Bare < 0 || Bare == NowBare) && (Under < 0 || Under == NowUnder);
	if (bEvery && bAsAsked)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSWornParts holds: %s, %d parts beside the head, %d bare, %d under a worn piece, %d components follow the head: %s"),
			*Body, Parts, NowBare, NowUnder, Followers, *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWornParts DOES NOT HOLD: %s, %d parts beside the head, %d bare, %d under a worn piece (asked: %d bare, %d under): %s"),
			*Body, Parts, NowBare, NowUnder, Bare, Under, *Line);
	}
}

void UBSWornCheats::BSWornAll(FName ItemId, int32 On)
{
	const FBSWornLook* Look = UBSWornSettings::Get()->FindLook(ItemId);
	UWorld* World = GetWorld();
	if (!Look || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWornAll: %s has no +WornLooks= row"), *ItemId.ToString());
		return;
	}
	int32 Heroes = 0, Refused = 0;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		if (!IsHeroBody(*It))
		{
			continue;
		}
		UBSWornComponent* Worn = It->FindComponentByClass<UBSWornComponent>();
		if (!Worn)
		{
			Worn = NewObject<UBSWornComponent>(*It);
			Worn->RegisterComponent();
		}
		++Heroes;
		Refused += Worn->SetWorn(On != 0 ? ItemId : NAME_None, Look->Slot) ? 0 : 1;
	}
	// What the heroes now wear, counted afresh: a body with no mesh for the piece is a fault, not a dressed hero.
	const FWornTally T = Tally(World);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornAll %s %d: %d heroes, %d refused | %s"), *ItemId.ToString(), On, Heroes, Refused, *DescribeTally(T));
}

void UBSWornCheats::BSWornCount()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const UBSWornSettings* Settings = UBSWornSettings::Get();
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornCount: %s | last frame %d draws | draw distance %.0f cm where a row gives none, a piece's own shadow within %.0f cm, made only near: %s"),
		*DescribeTally(Tally(World)), GNumDrawCallsRHI[0], Settings->MaxDrawDistance, Settings->ShadowDistance, Settings->bMakeOnlyNear ? TEXT("yes") : TEXT("no"));
	// What the pieces and bare parts cost each frame is by their number (armour-002): every skinned component that
	// follows a body's pose, how many have a tick of their own, and how many were drawn in the last fifth of a second.
	int32 Followers = 0, FollowersTick = 0, FollowersDrawn = 0, Others = 0, OthersTick = 0, OthersDrawn = 0;
	for (TObjectIterator<USkeletalMeshComponent> It; It; ++It)
	{
		const USkeletalMeshComponent* Mesh = *It;
		if (!IsValid(Mesh) || Mesh->IsTemplate() || Mesh->GetWorld() != World || !Mesh->IsRegistered())
		{
			continue;
		}
		const bool bFollows = Mesh->LeaderPoseComponent.IsValid();
		(bFollows ? Followers : Others) += 1;
		(bFollows ? FollowersTick : OthersTick) += Mesh->IsComponentTickEnabled() ? 1 : 0;
		(bFollows ? FollowersDrawn : OthersDrawn) += Mesh->WasRecentlyRendered(0.2f) ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornCount: skinned components: %d follow a body's pose (%d with a tick of their own, %d drawn in the last 0.2 s); %d others (%d with a tick, %d drawn)"),
		Followers, FollowersTick, FollowersDrawn, Others, OthersTick, OthersDrawn);
}

void UBSWornCheats::BSWornCost(FName Label, float Seconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	struct FCostRun
	{
		TWeakObjectPtr<UWorld> World;
		FString Label;
		double Left = 5.0;
		TArray<float> Frame, Game, Render, Gpu, Draws, Prims;
	};
	TSharedRef<FCostRun> Run = MakeShared<FCostRun>();
	Run->World = World;
	Run->Label = Label.IsNone() ? FString(TEXT("now")) : Label.ToString();
	Run->Left = FMath::Max(0.5f, Seconds);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run](float) -> bool
	{
		// The engine's counters of the frame before (what `stat unit` and `stat rhi` show), real seconds.
		Run->Frame.Add(static_cast<float>(FApp::GetDeltaTime() * 1000.0));
		Run->Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
		Run->Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
		Run->Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
		Run->Draws.Add(static_cast<float>(GNumDrawCallsRHI[0]));
		Run->Prims.Add(static_cast<float>(GNumPrimitivesDrawnRHI[0]));
		Run->Left -= FApp::GetDeltaTime();
		if (Run->Left > 0.0)
		{
			return true;
		}
		auto Median = [](TArray<float>& Values) { Values.Sort(); return Values.Num() ? Values[Values.Num() / 2] : 0.f; };
		const float Worst = Run->Frame.Num() ? FMath::Max(Run->Frame) : 0.f;
		const int32 Frames = Run->Frame.Num();
		const float DrawsLow = Run->Draws.Num() ? FMath::Min(Run->Draws) : 0.f;
		const float DrawsHigh = Run->Draws.Num() ? FMath::Max(Run->Draws) : 0.f;
		FString Passes;
#if HAS_GPU_STATS
		{
			FRHIDrawStatsCategory::FManager& Manager = FRHIDrawStatsCategory::GetManager();
			FScopeLock Lock(&Manager.DisplayCountsCS);
			for (int32 Category = 0; Category < Manager.NumCategory; ++Category)
			{
				if (Manager.Array[Category] && Manager.DisplayCounts[Category][0] > 0)
				{
					Passes += FString::Printf(TEXT(" %s=%d"), *Manager.Array[Category]->Name.ToString(), Manager.DisplayCounts[Category][0]);
				}
			}
		}
#endif
		const FString Heroes = Run->World.IsValid() ? DescribeTally(Tally(Run->World.Get())) : FString(TEXT("no world"));
		UE_LOG(LogBrokenSky, Display, TEXT("BSWornCost %s: frames=%d | draws=%.0f (%.0f to %.0f) triangles=%.0f | frame_ms=%.2f worst_ms=%.2f game_ms=%.2f render_ms=%.2f gpu_ms=%.2f | by pass (most in half a second):%s | %s"),
			*Run->Label, Frames, Median(Run->Draws), DrawsLow, DrawsHigh, Median(Run->Prims), Median(Run->Frame), Worst, Median(Run->Game), Median(Run->Render), Median(Run->Gpu),
			Passes.IsEmpty() ? TEXT(" none kept") : *Passes, *Heroes);
		return false;
	}));
}

void UBSWornCheats::BSWornDye(float R, float G, float B, float R2, float G2, float B2)
{
	UBSWornComponent* Worn = WornOf(this, false);
	if (!Worn)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWornDye: the hero wears nothing that shows"));
		return;
	}
	const FLinearColor Main(R, G, B), Trim(R2, G2, B2);
	Worn->SetColours(EBSEquipSlot::Tabard, Main, Trim);
	Worn->SetColours(EBSEquipSlot::Back, Main * 0.8f, Trim);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornDye: tabard and cloak in (%.2f %.2f %.2f) with trim (%.2f %.2f %.2f) | %s"), R, G, B, R2, G2, B2, *Worn->Describe());
}

void UBSWornCheats::BSWornUndye()
{
	if (UBSWornComponent* Worn = WornOf(this, false))
	{
		Worn->ClearColours(EBSEquipSlot::Tabard);
		Worn->ClearColours(EBSEquipSlot::Back);
		UE_LOG(LogBrokenSky, Display, TEXT("BSWornUndye: tabard and cloak in their textures' own colours | %s"), *Worn->Describe());
	}
}

void UBSWornCheats::BSWornShadow(float Centimetres)
{
	GetMutableDefault<UBSWornSettings>()->ShadowDistance = FMath::Max(0.f, Centimetres);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornShadow: a worn piece with a shadow of its own casts it within %.0f cm (from the next look, a fifth of a second)"), FMath::Max(0.f, Centimetres));
}

void UBSWornCheats::BSWornCrowd(int32 Dress)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	static const FName AIPlayerTag(TEXT("AIPlayer"));
	const UBSWornSettings* Settings = UBSWornSettings::Get();
	TArray<EBSEquipSlot> Slots;
	for (const FBSWornLook& Look : Settings->WornLooks)
	{
		Slots.AddUnique(Look.Slot);
	}
	int32 AIPlayers = 0, InGuild = 0, GuildDyed = 0, FreeDyed = 0, Undyed = 0, NoColoursRow = 0;
	TMap<FName, int32> Wearers;
	TMap<FName, int32> ClassHeroes;
	TMap<FString, int32> ByClassItem;
	TSet<FString> GuildsWithout;
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		UBSWornComponent* Worn = It->ActorHasTag(AIPlayerTag) ? It->FindComponentByClass<UBSWornComponent>() : nullptr;
		if (!Worn)
		{
			continue;
		}
		if (Dress == 0 || Dress == 1)
		{
			Worn->UndressCrowd();
		}
		if (Dress == 1)
		{
			Worn->DressAsCrowd();
		}
		++AIPlayers;
		const FBSHeroIdentity& Who = It->Identity;
		const bool bGuild = !Who.Guild.IsEmpty();
		InGuild += bGuild ? 1 : 0;
		const bool bGuildRow = Settings->FindGuildColours(Who.Guild) != nullptr;
		if (bGuild && !bGuildRow)
		{
			GuildsWithout.Add(Who.Guild);
		}
		++ClassHeroes.FindOrAdd(Who.ClassId);
		for (const EBSEquipSlot Slot : Slots)
		{
			const FName Item = Worn->GetWorn(Slot);
			if (Item.IsNone())
			{
				continue;
			}
			++Wearers.FindOrAdd(Item);
			++ByClassItem.FindOrAdd(Who.ClassId.ToString() + TEXT(" ") + Item.ToString());
			if (Worn->IsDyed(Slot))
			{
				(bGuildRow ? GuildDyed : FreeDyed) += 1;
			}
			else
			{
				++Undyed;
			}
		}
	}
	TArray<FString> Items, Classes;
	for (const TPair<FName, int32>& Pair : Wearers)
	{
		Items.Add(FString::Printf(TEXT("%s %d (%.0f%%)"), *Pair.Key.ToString(), Pair.Value, AIPlayers > 0 ? 100.f * Pair.Value / AIPlayers : 0.f));
	}
	for (const TPair<FName, int32>& Pair : ClassHeroes)
	{
		TArray<FString> Parts;
		for (const TPair<FName, int32>& Item : Wearers)
		{
			if (const int32* Count = ByClassItem.Find(Pair.Key.ToString() + TEXT(" ") + Item.Key.ToString()))
			{
				Parts.Add(FString::Printf(TEXT("%s %d"), *Item.Key.ToString().Replace(TEXT("it_"), TEXT("")), *Count));
			}
		}
		Classes.Add(FString::Printf(TEXT("%s %d (%s)"), *Pair.Key.ToString(), Pair.Value, *FString::Join(Parts, TEXT(", "))));
	}
	Items.Sort();
	Classes.Sort();
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornCrowd %d: %d AI players, %d in a guild | %s | pieces dyed in a guild's colours %d, in free colours %d, undyed %d%s | by class: %s | %s"),
		Dress, AIPlayers, InGuild, Items.Num() > 0 ? *FString::Join(Items, TEXT(", ")) : TEXT("nothing worn"), GuildDyed, FreeDyed, Undyed,
		GuildsWithout.Num() > 0 ? *(TEXT(" | guilds with no colours row: ") + FString::Join(GuildsWithout.Array(), TEXT(", "))) : TEXT(""),
		*FString::Join(Classes, TEXT("; ")), *DescribeTally(Tally(World)));
}

void UBSWornCheats::BSWeaponFx(int32 On)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("bs.WeaponEffects")))
	{
		Var->Set(On != 0 ? 1 : 0, ECVF_SetByConsole);
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Heroes = 0, Effects = 0;
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		++Heroes;
		Effects += It->RefreshGearEffects();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSWeaponFx: weapons' effects %s; %d heroes, %d effects drawn"),
		UBSGearSettings::WeaponEffectsOn() ? TEXT("on") : TEXT("off"), Heroes, Effects);
}

void UBSWornCheats::BSWeaponCrowd(int32 MostTier)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	static const FName AIPlayerTag(TEXT("AIPlayer"));
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	TMap<int32, int32> ByTier;
	TMap<int32, int32> ShieldsByTier;
	int32 AIPlayers = 0, Unarmed = 0, Knights = 0, KnightsWithout = 0, OthersWithOne = 0, OverTier = 0, OverLevel = 0;
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		UBSWornComponent* Worn = It->ActorHasTag(AIPlayerTag) ? It->FindComponentByClass<UBSWornComponent>() : nullptr;
		if (!Worn)
		{
			continue;
		}
		++AIPlayers;
		const FName Weapon = Worn->ArmAsCrowd(FMath::Clamp(MostTier, 0, 4));
		const FBSItemSpec* Spec = Items && !Weapon.IsNone() ? Items->FindItem(Weapon) : nullptr;
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(*It);
		if (Body && Body->GetIdentity().ClassId == FName(TEXT("cl_knight")))
		{
			// A knight carries one of the shields by the players' rules (shields-001).
			++Knights;
			const FBSItemSpec* Shield = Items && !Worn->GetCrowdShield().IsNone() ? Items->FindItem(Worn->GetCrowdShield()) : nullptr;
			if (Shield)
			{
				ShieldsByTier.FindOrAdd(Shield->Tier)++;
				// never above the tier asked for, nor above his level (the players' rules)
				OverTier += (MostTier > 0 && Shield->Tier > MostTier) ? 1 : 0;
				OverLevel += Shield->Level > FMath::Max(Body->GetIdentity().Level, 1) ? 1 : 0;
			}
			else
			{
				++KnightsWithout;
			}
		}
		else if (!Worn->GetCrowdShield().IsNone())
		{
			++OthersWithOne;
		}
		if (!Spec)
		{
			++Unarmed;
			continue;
		}
		ByTier.FindOrAdd(Spec->Tier)++;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSWeaponCrowd: %d AI players armed up to tier %d: tier 1 %d, tier 2 %d, tier 3 %d, tier 4 %d; %d keep their class's row"),
		AIPlayers, MostTier, ByTier.FindRef(1), ByTier.FindRef(2), ByTier.FindRef(3), ByTier.FindRef(4), Unarmed);
	UE_LOG(LogBrokenSky, Display, TEXT("BSWeaponCrowd: %d AI knights carry the shields: tier 1 %d, tier 2 %d, tier 3 %d; %d without one"),
		Knights, ShieldsByTier.FindRef(1), ShieldsByTier.FindRef(2), ShieldsByTier.FindRef(3), KnightsWithout);
	// The test's own check (the judge's read, 5 Dec): a zone with no AI knight proves nothing.
	if (Knights == 0 || KnightsWithout > 0 || OthersWithOne > 0 || OverTier > 0 || OverLevel > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWeaponCrowd: %d AI knights, %d without a shield, %d of other classes with one, %d above tier %d, %d above their level"),
			Knights, KnightsWithout, OthersWithOne, OverTier, MostTier, OverLevel);
	}
}

void UBSWornCheats::BSWeaponStand(int32 Count, int32 MostTier, float Distance)
{
	UWorld* World = GetWorld();
	APlayerController* PC = GetPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const IBSHeroPawn* PlayerBody = Cast<IBSHeroPawn>(Player);
	if (!World || !PlayerBody)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWeaponStand: the player has no hero"));
		return;
	}
	static const FName StandTag(TEXT("WeaponStand"));
	int32 Gone = 0;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		if (It->ActorHasTag(StandTag))
		{
			It->Destroy();
			++Gone;
		}
	}
	if (Count <= 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSWeaponStand: %d sent away"), Gone);
		return;
	}
	static const FName Order[] = { TEXT("cl_knight"), TEXT("cl_archer"), TEXT("cl_mage"), TEXT("cl_mender"), TEXT("cl_skirmisher") };
	FRotator View = PC->GetControlRotation();
	View.Pitch = 0.f;
	View.Roll = 0.f;
	const FVector Ahead = View.Vector();
	const FVector Side = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
	const float Spacing = 140.f;
	const float HalfHeight = Player->GetSimpleCollisionHalfHeight();
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	TArray<FString> Words;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FBSHeroIdentity Who = PlayerBody->GetIdentity();
		Who.ClassId = Order[Index % UE_ARRAY_COUNT(Order)];
		Who.Level = 10;   // the highest level (classes.json max_level): every weapon is his to carry
		Who.Name = FString::Printf(TEXT("Stand %d"), Index + 1);
		FVector Where = Player->GetActorLocation() + Ahead * Distance + Side * (Spacing * (static_cast<float>(Index) - 0.5f * static_cast<float>(Count - 1)));
		FHitResult Hit;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(BSWeaponStand), false, Player);
		if (World->LineTraceSingleByChannel(Hit, Where + FVector(0.f, 0.f, 1000.f), Where - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Query))
		{
			Where = Hit.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 2.f);
		}
		const FTransform At(FRotator(0.f, View.Yaw + 180.f, 0.f), Where);
		APawn* Hero = World->SpawnActorDeferred<APawn>(Player->GetClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		if (!Body)
		{
			if (Hero)
			{
				Hero->Destroy();
			}
			continue;
		}
		Body->EditIdentity() = Who;
		Hero->AutoPossessAI = EAutoPossessAI::Disabled;
		Hero->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		Hero->Tags.Add(StandTag);
		Hero->FinishSpawning(At);
		UBSWornComponent* Worn = Hero->FindComponentByClass<UBSWornComponent>();
		const FName Weapon = Worn ? Worn->ArmAsCrowd(FMath::Clamp(MostTier, 0, 4)) : FName();
		Body->SetWeaponsDrawn(true);
		const FBSItemSpec* Spec = Items && !Weapon.IsNone() ? Items->FindItem(Weapon) : nullptr;
		Words.Add(FString::Printf(TEXT("%s %s (tier %d)%s"), *Who.ClassId.ToString(), Weapon.IsNone() ? TEXT("none") : *Weapon.ToString(), Spec ? Spec->Tier : 0,
			Worn && !Worn->GetCrowdShield().IsNone() ? *(TEXT(" and ") + Worn->GetCrowdShield().ToString()) : TEXT("")));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSWeaponStand: %d stand %.0f cm ahead (%d sent away first): %s"), Words.Num(), Distance, Gone, *FString::Join(Words, TEXT(", ")));
}

void UBSWornCheats::BSShieldStand(int32 Count, int32 Tier, float Distance, int32 Drawn)
{
	UWorld* World = GetWorld();
	APlayerController* PC = GetPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const IBSHeroPawn* PlayerBody = Cast<IBSHeroPawn>(Player);
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (!World || !PlayerBody || !Items)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShieldStand: the player has no hero"));
		return;
	}
	static const FName StandTag(TEXT("ShieldStand"));
	int32 Gone = 0;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		if (It->ActorHasTag(StandTag))
		{
			It->Destroy();
			++Gone;
		}
	}
	if (Count <= 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSShieldStand: %d sent away"), Gone);
		return;
	}
	// the shields of that tier, in the items' order.
	TArray<FName> Shields;
	for (const FName& ItemId : Items->GetItemOrder())
	{
		const FBSItemSpec* Spec = Items->FindItem(ItemId);
		const FBSWeaponLook* Look = UBSGearSettings::LookOf(ItemId);
		if (Spec && Look && Look->bOffHand && Spec->Tier == Tier)
		{
			Shields.Add(ItemId);
		}
	}
	if (Shields.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShieldStand: no shield of tier %d has a look"), Tier);
		return;
	}
	FRotator View = PC->GetControlRotation();
	View.Pitch = 0.f;
	View.Roll = 0.f;
	const FVector Ahead = View.Vector();
	const FVector Side = FRotationMatrix(View).GetUnitAxis(EAxis::Y);
	const float Spacing = 140.f;
	const float HalfHeight = Player->GetSimpleCollisionHalfHeight();
	TArray<FString> Words;
	int32 Lit = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FBSHeroIdentity Who = PlayerBody->GetIdentity();
		Who.ClassId = TEXT("cl_knight");
		Who.Level = 10;   // every shield is his to carry
		Who.Name = FString::Printf(TEXT("Shield Stand %d"), Index + 1);
		FVector Where = Player->GetActorLocation() + Ahead * Distance + Side * (Spacing * (static_cast<float>(Index) - 0.5f * static_cast<float>(Count - 1)));
		FHitResult Hit;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(BSShieldStand), false, Player);
		if (World->LineTraceSingleByChannel(Hit, Where + FVector(0.f, 0.f, 1000.f), Where - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Query))
		{
			Where = Hit.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 2.f);
		}
		const FTransform At(FRotator(0.f, View.Yaw + 180.f, 0.f), Where);
		APawn* Hero = World->SpawnActorDeferred<APawn>(Player->GetClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		if (!Body)
		{
			if (Hero)
			{
				Hero->Destroy();
			}
			continue;
		}
		Body->EditIdentity() = Who;
		Hero->AutoPossessAI = EAutoPossessAI::Disabled;
		Hero->AutoPossessPlayer = EAutoReceiveInput::Disabled;
		Hero->Tags.Add(StandTag);
		Hero->FinishSpawning(At);
		UBSWornComponent* Worn = Hero->FindComponentByClass<UBSWornComponent>();
		const FName Shield = Shields[Index % Shields.Num()];
		// A common sword: its tier carries no effect, so what the row costs is the shields'.
		if (Worn)
		{
			Worn->ArmAsCrowd(1, Shield);
		}
		Body->SetWeaponsDrawn(Drawn > 0);
		TInlineComponentArray<UStaticMeshComponent*> Pieces(Hero);
		bool bLit = false;
		for (const UStaticMeshComponent* Piece : Pieces)
		{
			bLit |= Piece && Piece->GetOverlayMaterial() != nullptr;
		}
		Lit += bLit ? 1 : 0;
		Words.Add(FString::Printf(TEXT("%s%s"), Worn ? *Worn->GetCrowdShield().ToString() : TEXT("none"), bLit ? TEXT(" (lit)") : TEXT("")));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSShieldStand: %d knights stand %.0f cm ahead (%d sent away first), shields %s, %d show an overlay: %s"),
		Words.Num(), Distance, Gone, Drawn > 0 ? TEXT("drawn") : TEXT("put away"), Lit, *FString::Join(Words, TEXT(", ")));
}

void UBSWornCheats::BSGearShow()
{
	UWorld* World = GetWorld();
	APlayerController* PC = GetPlayerController();
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const IBSHeroPawn* PlayerBody = Cast<IBSHeroPawn>(Player);
	const UBSInventoryComponent* Bag = Player ? Player->FindComponentByClass<UBSInventoryComponent>() : nullptr;
	if (!World || !Bag || !PlayerBody)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGearShow: the player has no hero with a bag"));
		return;
	}
	TArray<FName> Ids;
	Bag->GetShownList(Ids);
	static const FName AIPlayerTag(TEXT("AIPlayer"));
	ABSHeroCharacter* Best = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		if (*It == Player || !It->ActorHasTag(AIPlayerTag))
		{
			continue;
		}
		// His own class first, then the nearest.
		const double Score = FVector::DistSquared(It->GetActorLocation(), Player->GetActorLocation()) + (It->GetIdentity().ClassId == PlayerBody->GetIdentity().ClassId ? 0.0 : 1e14);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = *It;
		}
	}
	FString Words;
	for (int32 Index = 0; Index < Ids.Num(); ++Index)
	{
		if (!Ids[Index].IsNone())
		{
			Words += FString::Printf(TEXT("%s%s=%s"), Words.IsEmpty() ? TEXT("") : TEXT(", "), UBSInventoryComponent::SlotWord(static_cast<EBSEquipSlot>(Index)), *Ids[Index].ToString());
		}
	}
	if (!Best)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGearShow: the list is %s; no AI player is in the world to show it"), *Words);
		return;
	}
	Best->ShowGearList(Ids);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGearShow: the player's list %s, shown on %s (%s, %.0f m off)"), *Words, *Best->GetIdentity().Name, *Best->GetIdentity().ClassId.ToString(),
		FVector::Dist(Best->GetActorLocation(), Player->GetActorLocation()) / 100.0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGearShow player: %s"), *PlayerBody->DescribeGear());
	UE_LOG(LogBrokenSky, Display, TEXT("BSGearShow shown: %s"), *Best->DescribeGear());
}


void UBSWornCheats::BSWornRemove(int32 On)
{
	const APlayerController* Controller = GetPlayerController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSWornRemove: no hero"));
		return;
	}
	auto Skinned = [Pawn]()
	{
		TArray<USkeletalMeshComponent*> Found;
		Pawn->GetComponents(Found);
		return Found.FilterByPredicate([](const USkeletalMeshComponent* Each) { return IsValid(Each); }).Num();
	};
	const int32 Before = Skinned();
	UBSWornComponent* Worn = Pawn->FindComponentByClass<UBSWornComponent>();
	const TCHAR* Did = TEXT("nothing to do");
	if (On == 0 && Worn)
	{
		Worn->DestroyComponent();
		Did = TEXT("the worn component taken off");
	}
	else if (On != 0 && !Worn)
	{
		Worn = NewObject<UBSWornComponent>(Pawn, TEXT("Worn"));
		Worn->RegisterComponent();
		Did = TEXT("a worn component put on");
	}
	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	UE_LOG(LogBrokenSky, Display, TEXT("BSWornRemove %d: %s | skinned components %d before, %d after (the body and the pieces) | followers of the body: %d"),
		On, Did, Before, Skinned(), Body ? Body->GetFollowerPoseComponents().Num() : -1);
}

void UBSWornCheats::BSGearRun(float Most)
{
	const APlayerController* Controller = GetPlayerController();
	IBSHeroPawn* Hero = Controller ? Cast<IBSHeroPawn>(Controller->GetPawn()) : nullptr;
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGearRun: no hero"));
		return;
	}
	Hero->SetGearRunMost(FMath::Clamp(Most, 0.f, 1.f));
	UE_LOG(LogBrokenSky, Display, TEXT("BSGearRun: a stowed piece goes %.0f%% of the way to its run socket in a run"), Hero->GetGearRunMost() * 100.f);
}
