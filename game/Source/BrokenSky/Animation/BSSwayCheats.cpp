#include "BSSwayCheats.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSSwayAnimInstance.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "UObject/UObjectIterator.h"

void UBSSwayCheats::RegisterWithCheatManagers(UWorld* World)
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			if (Manager && !Manager->FindCheatManagerExtension(UBSSwayCheats::StaticClass()))
			{
				Manager->AddCheatManagerExtension(NewObject<UBSSwayCheats>(Manager));
			}
		}));
	}
	// a controller that was there before the first body: its manager was made already
	if (World && World->IsGameWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			UCheatManager* Manager = Controller ? Controller->CheatManager : nullptr;
			if (Manager && !Manager->FindCheatManagerExtension(UBSSwayCheats::StaticClass()))
			{
				Manager->AddCheatManagerExtension(NewObject<UBSSwayCheats>(Manager));
			}
		}
	}
}

void UBSSwayCheats::BeginDestroy()
{
	if (CameraTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(CameraTicker);
		CameraTicker.Reset();
	}
	Super::BeginDestroy();
}

namespace
{
	ACharacter* SwayHero(const UCheatManagerExtension* Cheats)
	{
		const APlayerController* Controller = Cheats ? Cheats->GetPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	UBSSwayAnimInstance* SwayOf(const USkeletalMeshComponent* Mesh)
	{
		return Mesh ? Cast<UBSSwayAnimInstance>(Mesh->GetAnimInstance()) : nullptr;   // Cast kept: the sway's own test commands read the solver's state (same folder)
	}

	UBSSwayAnimInstance* SwayOfMount(const ACharacter* Hero)
	{
		const UBSMountComponent* Mount = Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
		return Mount && Mount->GetState() != EBSMountState::OnFoot ? SwayOf(Mount->GetMountMesh()) : nullptr;
	}
}

void UBSSwayCheats::BSSway(int32 Mode)
{
	FBSSwayLibrary::Get();
	FBSSwayLibrary::Mode = FMath::Clamp(Mode, 0, 2);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSway: mode %d (%s)"), FBSSwayLibrary::Mode,
		FBSSwayLibrary::Mode == 0 ? TEXT("the clips alone") : FBSSwayLibrary::Mode == 1 ? TEXT("the sway") : TEXT("the graph's trail nodes, as before"));
}

void UBSSwayCheats::BSSwayReload()
{
	const int32 Count = FBSSwayLibrary::Get().Load();
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayReload: %d profiles"), Count);
}

void UBSSwayCheats::BSSwayLog(int32 On)
{
	FBSSwayLibrary::bLog = On != 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayLog: %s"), FBSSwayLibrary::bLog ? TEXT("on") : TEXT("off"));
}

void UBSSwayCheats::BSSwayMark()
{
	const ACharacter* Hero = SwayHero(this);
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayMark: the player has no hero"));
		return;
	}
	for (UBSSwayAnimInstance* Body : { SwayOf(Hero->GetMesh()), SwayOfMount(Hero), SwayOf(Watched.Get()) })
	{
		if (Body)
		{
			Body->WatchSway(true);
			Body->MarkSwayStats();
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayMark: counted afresh from here"));
}

void UBSSwayCheats::BSSwayStatus()
{
	const ACharacter* Hero = SwayHero(this);
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayStatus: the player has no hero"));
		return;
	}
	int32 Which = 0;
	for (UBSSwayAnimInstance* Body : { SwayOf(Hero->GetMesh()), SwayOfMount(Hero), SwayOf(Watched.Get()) })
	{
		const TCHAR* Who = Which == 0 ? TEXT("hero") : Which == 1 ? TEXT("mount") : TEXT("watched");
		++Which;
		if (!Body)
		{
			continue;
		}
		Body->WatchSway(true);
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwayStatus %s: %s"), Who, *Body->DescribeSway());
		for (const FBSSwayChainStats& Stat : Body->GetSwayStats())
		{
			if (Stat.bLive)
			{
				UE_LOG(LogBrokenSky, Display,
					TEXT("BSSwayStatus %s.%s: lag=%.1f lag_max=%.1f deg, offset=%.1f offset_max=%.1f cm, deep_max=%.1f cm, swing=%.1f cm at_rest=%d, stood=%.2f s, rest_after_stop=%.2f s, at_limit=%d of %d frames, under=%.1f (%.1f to %.1f) deg, stream=%.2f at %.0f cm/s"),
					Who, *Stat.Name.ToString(), Stat.LagDeg, Stat.LagMaxDeg, Stat.OffsetCm, Stat.OffsetMaxCm, Stat.DeepMaxCm, Stat.SwingCm, Stat.bAtRest ? 1 : 0,
					Stat.StoodFor, Stat.RestAfterStop, Stat.FramesAtLimit, Stat.Frames, Stat.UnderDeg, Stat.UnderMinDeg, Stat.UnderMaxDeg, Stat.Stream, Stat.Speed);
			}
		}
	}
}

UBSSwayAnimInstance* UBSSwayCheats::FindBody(const FString& Chain, FString& OutChain, FString& OutWho) const
{
	const ACharacter* Hero = SwayHero(this);
	OutChain = Chain;
	OutWho = TEXT("hero");
	if (!Hero)
	{
		return nullptr;
	}
	if (Chain.StartsWith(TEXT("mount.")))
	{
		OutChain = Chain.RightChop(6);
		OutWho = TEXT("mount");
		return SwayOfMount(Hero);
	}
	if (Chain.StartsWith(TEXT("watched.")))
	{
		OutChain = Chain.RightChop(8);
		OutWho = TEXT("watched body (BSSwayWatch)");
		return SwayOf(Watched.Get());
	}
	return SwayOf(Hero->GetMesh());
}

void UBSSwayCheats::BSSwayExpect(const FString& Chain, const FString& What, float Min, float Max)
{
	FString Name;
	FString Who;
	UBSSwayAnimInstance* Body = FindBody(Chain, Name, Who);
	if (!Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect %s %s: NO (there is no %s with a sway)"), *Chain, *What, *Who);
		return;
	}
	Body->WatchSway(true);
	const FBSSwayChainStats* Found = nullptr;
	for (const FBSSwayChainStats& Stat : Body->GetSwayStats())
	{
		if (Stat.Name == FName(*Name))
		{
			Found = &Stat;
		}
	}
	const FString Key = What.ToLower();
	if (Key == TEXT("live"))
	{
		const float Live = Found && Found->bLive ? 1.f : 0.f;
		const bool bYes = Live >= Min && Live <= Max;
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwayExpect %s live=%.0f on %s (wanted %.0f to %.0f): %s"), *Chain, Live,
			*GetNameSafe(Body->GetSkelMeshComponent() ? Body->GetSkelMeshComponent()->GetSkeletalMeshAsset() : nullptr), Min, Max, bYes ? TEXT("yes") : TEXT("NO"));
		if (!bYes)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect %s live: NO"), *Chain);
		}
		return;
	}
	if (!Found || !Found->bLive)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect %s %s: NO (the chain does not sway on this body: %s)"), *Chain, *What, *Body->DescribeSway());
		return;
	}
	float Value = 0.f;
	FString Note;
	if (Key == TEXT("lag")) { Value = Found->LagDeg; }
	else if (Key == TEXT("lag_max")) { Value = Found->LagMaxDeg; }
	else if (Key == TEXT("offset")) { Value = Found->OffsetCm; }
	else if (Key == TEXT("offset_max")) { Value = Found->OffsetMaxCm; }
	else if (Key == TEXT("deep_max")) { Value = Found->DeepMaxCm; }
	else if (Key == TEXT("under")) { Value = Found->UnderDeg; }
	else if (Key == TEXT("under_min")) { Value = Found->UnderMinDeg; }
	else if (Key == TEXT("under_max")) { Value = Found->UnderMaxDeg; }
	else if (Key == TEXT("stream")) { Value = Found->Stream; }
	else if (Key == TEXT("tip_up")) { Value = Found->TipUpCm; }
	else if (Key == TEXT("limit_share")) { Value = Found->Frames > 0 ? static_cast<float>(Found->FramesAtLimit) / static_cast<float>(Found->Frames) : 0.f; }
	else if (Key == TEXT("rest"))
	{
		Value = Found->RestAfterStop;
		if (!Found->bAtRest || Found->RestFor < 0.2f)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect %s rest: NO (it still swings %.2f s after the body stood: a swing of %.1f cm, %.1f cm from its place)"), *Chain, Found->StoodFor, Found->SwingCm, Found->OffsetCm);
			return;
		}
		Note = FString::Printf(TEXT(", the body has stood %.2f s"), Found->StoodFor);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect: no such number '%s' (live, lag, lag_max, offset, offset_max, deep_max, rest, limit_share, under, under_min, under_max, stream, tip_up)"), *What);
		return;
	}
	const bool bYes = Value >= Min && Value <= Max;
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayExpect %s %s=%.2f (wanted %.2f to %.2f)%s: %s"), *Chain, *Key, Value, Min, Max, *Note, bYes ? TEXT("yes") : TEXT("NO"));
	if (!bYes)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayExpect %s %s: NO"), *Chain, *Key);
	}
}

void UBSSwayCheats::BSSwayCost()
{
	const int64 Solves = FBSSwayLibrary::SolveCount.Exchange(0);
	const int64 Cycles = FBSSwayLibrary::SolveCycles.Exchange(0);
	const int64 Chains = FBSSwayLibrary::ChainCount.Exchange(0);
	const int64 Frames = FMath::Max<int64>(static_cast<int64>(GFrameCounter) - CostFrame, 1);
	CostFrame = static_cast<int64>(GFrameCounter);
	const double Micro = static_cast<double>(Cycles) * FPlatformTime::GetSecondsPerCycle64() * 1.0e6;
	UE_LOG(LogBrokenSky, Display,
		TEXT("BSSwayCost frames=%lld bodies_per_frame=%.1f chains_per_frame=%.1f microseconds_per_body=%.2f microseconds_per_frame=%.1f (all of it on the animation's worker threads)"),
		Frames, static_cast<double>(Solves) / Frames, static_cast<double>(Chains) / Frames, Solves > 0 ? Micro / Solves : 0.0, Micro / Frames);
}

void UBSSwayCheats::BSSwayWho()
{
	const UWorld* World = GetWorld();
	int32 Bodies = 0;
	int32 WithProfile = 0;
	int32 WithSkin = 0;
	int32 Swaying = 0;
	TMap<FName, int32> ByProfile;
	for (TObjectIterator<UBSSwayAnimInstance> It; It; ++It)
	{
		const UBSSwayAnimInstance* Body = *It;
		if (!Body || Body->GetWorld() != World || !Body->GetSkelMeshComponent() || Body->HasAnyFlags(RF_ClassDefaultObject))
		{
			continue;
		}
		++Bodies;
		if (const FBSSwayProfile* Profile = Body->GetSwayProfileData())
		{
			++WithProfile;
			if (Body->GetSwayLiveChains() != 0)
			{
				++WithSkin;
				if (Body->GetSwayWeight() > 0.f)
				{
					++Swaying;
					ByProfile.FindOrAdd(Profile->Name)++;
				}
			}
		}
	}
	FString Split;
	for (const TPair<FName, int32>& Entry : ByProfile)
	{
		Split += FString::Printf(TEXT(" %s=%d"), *Entry.Key.ToString(), Entry.Value);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayWho bodies=%d with_profile=%d with_skin_on_a_chain=%d swaying_now=%d%s"), Bodies, WithProfile, WithSkin, Swaying, *Split);
}

bool UBSSwayCheats::TickCamera(float DeltaSeconds)
{
	const AActor* Hero = Watched.IsValid() ? Watched->GetOwner() : SwayHero(this);
	if (!Hero || !Camera)
	{
		return true;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const FVector Eye = Feet + FRotator(0.f, Hero->GetActorRotation().Yaw + CamYaw, 0.f).Vector() * CamDistance + FVector(0.0, 0.0, CamUp);
	const FVector At = Feet + FVector(0.0, 0.0, CamAtUp);
	Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	return true;
}

void UBSSwayCheats::BSSwayCam(float Yaw, float Distance, float Up, float AtUp)
{
	APlayerController* Controller = GetPlayerController();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	Watched.Reset();
	if (Distance <= 0.f)
	{
		if (CameraTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(CameraTicker);
			CameraTicker.Reset();
		}
		Controller->SetViewTarget(Controller->GetPawn());
		if (Camera)
		{
			Camera->Destroy();
			Camera = nullptr;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwayCam: the game's own camera again"));
		return;
	}
	CamYaw = Yaw;
	CamDistance = Distance;
	CamUp = Up;
	CamAtUp = AtUp;
	StartCamera();
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayCam: a camera that goes with the hero, %.0f degrees round from his front, %.0f cm from him, %.0f cm up"), Yaw, Distance, Up);
}

void UBSSwayCheats::StartCamera()
{
	APlayerController* Controller = GetPlayerController();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	if (!Camera)
	{
		Camera = World->SpawnActor<ACameraActor>();
		if (Camera && Camera->GetCameraComponent())
		{
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Camera->GetCameraComponent()->SetFieldOfView(60.f);
		}
	}
	if (!CameraTicker.IsValid())
	{
		CameraTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSSwayCheats::TickCamera));
	}
	TickCamera(0.f);
	Controller->SetViewTarget(Camera);
}

void UBSSwayCheats::BSSwayWatch(const FString& MeshPart, const FString& Chain, float Yaw, float Distance, float Up, float AtUp, int32 Moving)
{
	const ACharacter* Hero = SwayHero(this);
	const UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayWatch: the player has no hero"));
		return;
	}
	const UBSSwayAnimInstance* Mount = SwayOfMount(Hero);
	USkeletalMeshComponent* Best = nullptr;
	double BestSquared = 0.0;
	double BestSpeed = 0.0;
	int32 Fitting = 0;
	const double Since = World->GetTimeSeconds() - SeenWhen;
	for (TObjectIterator<UBSSwayAnimInstance> It; It; ++It)
	{
		UBSSwayAnimInstance* Body = *It;
		USkeletalMeshComponent* Mesh = Body ? Body->GetSkelMeshComponent() : nullptr;
		const AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
		const FBSSwayProfile* Profile = Body ? Body->GetSwayProfileData() : nullptr;
		if (!Owner || !Profile || Body->GetWorld() != World || Body->HasAnyFlags(RF_ClassDefaultObject) || Mesh == Hero->GetMesh() || Body == Mount || !Mesh->IsVisible())
		{
			continue;
		}
		if (MeshPart != TEXT("*") && !GetNameSafe(Mesh->GetSkeletalMeshAsset()).Contains(MeshPart))
		{
			continue;
		}
		bool bHasChain = Chain == TEXT("*") && Body->GetSwayLiveChains() != 0;
		for (int32 Index = 0; Index < Profile->Chains.Num(); ++Index)
		{
			bHasChain = bHasChain || (Profile->Chains[Index].Name == FName(*Chain) && (Body->GetSwayLiveChains() & (1u << Index)));
		}
		// how fast he goes: his own word for it, or what he has covered since BSSwaySeen (a body that is put along a
		// route step by step has no speed of its own to give)
		double Speed = Owner->GetVelocity().Size();
		if (const FVector* Was = SeenAt.Find(Owner))
		{
			Speed = Since > 0.2 ? FMath::Max(Speed, FVector::Dist(*Was, Owner->GetActorLocation()) / Since) : Speed;
		}
		const bool bMoves = Speed > 30.0;
		if (!bHasChain || (Moving == 1 && !bMoves))
		{
			continue;
		}
		++Fitting;
		// nearest first; with Moving 2 anyone who moves comes before anyone who stands
		const double Squared = FVector::DistSquared(Owner->GetActorLocation(), Hero->GetActorLocation()) + (Moving == 2 && !bMoves ? 1.0e14 : 0.0);
		if (!Best || Squared < BestSquared)
		{
			Best = Mesh;
			BestSquared = Squared;
			BestSpeed = Speed;
		}
	}
	if (!Best)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayWatch %s %s: NO (no body in the level%s whose mesh is so named and has skin on that chain)"), *MeshPart, *Chain, Moving != 0 ? TEXT(" that moves") : TEXT(""));
		return;
	}
	Watched = Best;
	CamYaw = Yaw;
	CamDistance = Distance;
	CamUp = Up;
	CamAtUp = AtUp;
	StartCamera();
	if (UBSSwayAnimInstance* Body = SwayOf(Best))
	{
		Body->WatchSway(true);
		Body->MarkSwayStats();
		UE_LOG(LogBrokenSky, Display, TEXT("BSSwayWatch %s %s: the camera goes with %s (%s), %.0f cm from the hero, moving at %.0f cm/s; %d bodies fitted"),
			*MeshPart, *Chain, *GetNameSafe(Best->GetOwner()), *Body->DescribeSway(), FVector::Dist(Best->GetOwner()->GetActorLocation(), Hero->GetActorLocation()), BestSpeed, Fitting);
	}
}

void UBSSwayCheats::BSSwaySet(const FString& Profile, const FString& Chain, const FString& Field, float First, float Last)
{
	const bool bOne = Last < -90000.f || Last == First;
	const int32 Changed = FBSSwayLibrary::Get().SetChainNumber(Profile, Chain, Field, First, bOne ? First : Last);
	if (Changed == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwaySet %s %s %s: NO (no such profile or chain in sway.json)"), *Profile, *Chain, *Field);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwaySet %s %s %s = %g%s on %d chains (in this game only; the file is as it was)"), *Profile, *Chain, *Field, First,
		bOne ? TEXT("") : *FString::Printf(TEXT(" to %g"), Last), Changed);
}

void UBSSwayCheats::BSSwayMesh(const FString& Mesh)
{
	ACharacter* Hero = SwayHero(this);
	if (!Hero || !Hero->GetMesh())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayMesh: the player has no hero"));
		return;
	}
	FString Path = Mesh;
	if (!Path.StartsWith(TEXT("/")))
	{
		Path = FString::Printf(TEXT("/Game/BrokenSky/Characters/%s"), *Mesh);
	}
	if (!Path.Contains(TEXT(".")))
	{
		Path = FString::Printf(TEXT("%s.%s"), *Path, *FPaths::GetBaseFilename(Path));
	}
	USkeletalMesh* Asset = LoadObject<USkeletalMesh>(nullptr, *Path);
	if (!Asset)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayMesh: no skeletal mesh at %s"), *Path);
		return;
	}
	Hero->GetMesh()->SetSkeletalMesh(Asset);
	const UBSSwayAnimInstance* Body = SwayOf(Hero->GetMesh());
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayMesh: the hero's body is %s (%s)"), *Asset->GetName(), Body ? TEXT("with the game's animation class") : TEXT("no animation class of the game on it"));
}

void UBSSwayCheats::BSSwaySeen()
{
	const UWorld* World = GetWorld();
	SeenAt.Reset();
	SeenWhen = World ? World->GetTimeSeconds() : 0.0;
	for (TObjectIterator<UBSSwayAnimInstance> It; It; ++It)
	{
		const USkeletalMeshComponent* Mesh = It->GetWorld() == World && !It->HasAnyFlags(RF_ClassDefaultObject) ? It->GetSkelMeshComponent() : nullptr;
		if (const AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr)
		{
			SeenAt.Add(Owner, Owner->GetActorLocation());
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwaySeen: %d bodies noted where they are"), SeenAt.Num());
}

void UBSSwayCheats::BSSwayNote(const FString& Text)
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayNote ==== %s"), *Text);
}

void UBSSwayCheats::BSSwayJolt(float Forward)
{
	ACharacter* Hero = SwayHero(this);
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSwayJolt: the player has no hero"));
		return;
	}
	const FVector To = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward;
	Hero->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSwayJolt: the hero is %.0f cm ahead in one frame"), Forward);
}
