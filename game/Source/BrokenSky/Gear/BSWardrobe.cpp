#include "BSWardrobe.h"
#include "BrokenSky.h"
#include "BSGameSettings.h"
#include "BSGearSettings.h"
#include "BSLoadingSubsystem.h"
#include "BSWornComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

static TAutoConsoleVariable<int32> CVarLoadAhead(TEXT("bs.LoadAhead"), 1,
	TEXT("1: a client joined to a server loads bodies, mounts, weapons and armour in the background. 0: in the frame they are needed, as before 14 Dec 2026 (for a measure)."));

bool UBSWardrobe::LoadsAhead()
{
	return CVarLoadAhead.GetValueOnGameThread() != 0;
}

void UBSWardrobe::BodiesAndMounts(TArray<FSoftObjectPath>& Out)
{
	const UBSGameSettings* Settings = UBSGameSettings::Get();
	auto Add = [&Out](const FSoftObjectPath& Path)
	{
		if (!Path.IsNull())
		{
			Out.AddUnique(Path);
		}
	};
	Add(Settings->HeroMesh);
	Add(Settings->HeroAnimClass);
	for (const FBSHeroBody& Body : Settings->HeroBodies)
	{
		Add(Body.Mesh);
	}
	for (const FBSHeroBody& Body : Settings->PersonBodies)
	{
		Add(Body.Mesh);
	}
	for (const FBSMountSpec& Spec : Settings->Mounts)
	{
		Add(Spec.Mesh);
		Add(Spec.AnimClass);
	}
	for (const FBSClassGear& Gear : Settings->ClassGear)
	{
		Add(Gear.MainHand.Mesh);
		Add(Gear.OffHand.Mesh);
		Add(Gear.Worn.Mesh);
	}
	// Every weapon's mesh and effect (weapons-001): a hero or an AI player may take up any of them in play.
	for (const FBSWeaponLook& Look : UBSGearSettings::Get()->WeaponLooks)
	{
		Add(Look.Mesh);
		Add(Look.Effect);
	}
}

bool UBSWardrobe::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBSWardrobe::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client || !FApp::CanEverRender() || !LoadsAhead())
	{
		return;
	}
	TArray<FSoftObjectPath> Paths;
	BodiesAndMounts(Paths);
	for (const FBSHeroBody& Body : UBSGameSettings::Get()->HeroBodies)
	{
		UBSWornComponent::PartPaths(Body.Mesh, Paths);
	}
	const int32 Files = Paths.Num();
	const double Began = FPlatformTime::Seconds();
	Held = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateLambda([Files, Began]()
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Wardrobe: %d bodies, parts, mounts and weapons of this world are in memory after %.1f s"), Files, FPlatformTime::Seconds() - Began);
	}));
	// In single player the loading screen stands until they are in memory, for the game mode loads them before play. So here
	// too, for a while: on a cold disk a hero who came before his body had would hold the game for seconds.
	if (UBSLoadingSubsystem* Screen = UGameInstance::GetSubsystem<UBSLoadingSubsystem>(InWorld.GetGameInstance()))
	{
		Screen->HoldWhile([Weak = TWeakPtr<FStreamableHandle>(Held), From = 0.0]() mutable
		{
			const double Now = FPlatformTime::Seconds();
			From = From > 0.0 ? From : Now;
			const TSharedPtr<FStreamableHandle> Load = Weak.Pin();
			return Load.IsValid() && Load->IsLoadingInProgress() && Now - From < HoldScreenSeconds;
		});
	}
}
