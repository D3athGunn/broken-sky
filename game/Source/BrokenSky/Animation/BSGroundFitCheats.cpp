#include "BSGroundFitCheats.h"
#include "BSGroundClimb.h"
#include "BSGroundFitAnimInstance.h"
#include "BSCombatComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

void UBSGroundFitCheats::RegisterWithCheatManagers(UWorld* World)
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			if (Manager && !Manager->FindCheatManagerExtension(UBSGroundFitCheats::StaticClass()))
			{
				Manager->AddCheatManagerExtension(NewObject<UBSGroundFitCheats>(Manager));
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
			if (Manager && !Manager->FindCheatManagerExtension(UBSGroundFitCheats::StaticClass()))
			{
				Manager->AddCheatManagerExtension(NewObject<UBSGroundFitCheats>(Manager));
			}
		}
	}
}

void UBSGroundFitCheats::ReleaseHold()
{
	// GROUND7 (the reviewer, 22 Nov): the picture's hold is given back from every way out (the frames counted down, a
	// third of a second of the clock at the latest, the command switched off or asked again, this object destroyed),
	// to the world it was taken from. Until then only three later ticks past an early return gave it back.
	if (HeldFrames <= 0)
	{
		return;
	}
	HeldFrames = 0;
	if (UWorld* World = HeldWorld.Get())
	{
		UGameplayStatics::SetGlobalTimeDilation(World, HeldDilation);
	}
	HeldWorld.Reset();
}

void UBSGroundFitCheats::BSGroundTime()
{
	const UWorld* World = GetWorld();
	const float Dilation = World ? UGameplayStatics::GetGlobalTimeDilation(World) : 0.f;
	const bool bYes = World && HeldFrames == 0 && Dilation > 0.99f && Dilation < 1.01f;
	const FString Line = FString::Printf(TEXT("BSGroundTime: the world runs at %.4f of its speed, %d frames held for a picture, %d pictures taken: %s"), Dilation, HeldFrames, ShotsTaken, bYes ? TEXT("yes") : TEXT("NO"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}

void UBSGroundFitCheats::BeginDestroy()
{
	ReleaseHold();
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
		Ticker.Reset();
	}
	Super::BeginDestroy();
}

namespace
{
	ACharacter* BSGroundHero(const UCheatManagerExtension* Cheats)
	{
		const APlayerController* Controller = Cheats ? Cheats->GetPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	UBSGroundFitAnimInstance* BSGroundOf(const USkeletalMeshComponent* Mesh)
	{
		return Mesh ? Cast<UBSGroundFitAnimInstance>(Mesh->GetAnimInstance()) : nullptr;   // Cast kept: the ground fit's own test commands read the solver's state (same folder)
	}

	USkeletalMeshComponent* BSGroundMountMesh(const ACharacter* Hero)
	{
		const UBSMountComponent* Mount = Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
		return Mount && Mount->GetState() != EBSMountState::OnFoot ? Mount->GetMountMesh() : nullptr;
	}

	FString BSGroundThing(const FHitResult& Hit)
	{
		if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent()))
		{
			if (Mesh->GetStaticMesh())
			{
				return Mesh->GetStaticMesh()->GetName();
			}
		}
		return Hit.GetComponent() ? Hit.GetComponent()->GetClass()->GetName() : FString(TEXT("nothing"));
	}

	void BSGroundIgnoreRigs(FCollisionQueryParams& Params)
	{
		for (const TWeakObjectPtr<AActor>& Rig : FBSGroundLibrary::SimpleOnlyActors)
		{
			if (Rig.IsValid())
			{
				Params.AddIgnoredActor(Rig.Get());
			}
		}
	}

	AStaticMeshActor* BSGroundBox(UWorld* World, const FVector& Centre, const FRotator& Turn, const FVector& Size, bool bSeen, bool bWalked)
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Centre, Turn);
		if (!Actor || !Cube)
		{
			return nullptr;
		}
		Actor->SetMobility(EComponentMobility::Movable);
		UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
		Mesh->SetStaticMesh(Cube);
		Actor->SetActorScale3D(Size / 100.0);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetCollisionObjectType(ECC_WorldStatic);
		Mesh->SetCollisionResponseToAllChannels(ECR_Block);
		if (!bWalked)
		{
			Mesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		Actor->SetActorHiddenInGame(!bSeen);
		return Actor;
	}
}

void UBSGroundFitCheats::BSGround(int32 Mode)
{
	FBSGroundLibrary::Get();
	FBSGroundLibrary::Mode = FMath::Clamp(Mode, 0, 3);
	static const TCHAR* Names[] = { TEXT("the clips alone"), TEXT("the fit"), TEXT("the body alone, no feet"), TEXT("the feet alone, no pitch") };
	UE_LOG(LogBrokenSky, Display, TEXT("BSGround: mode %d (%s)"), FBSGroundLibrary::Mode, Names[FBSGroundLibrary::Mode]);
}

void UBSGroundFitCheats::BSGroundReload()
{
	const int32 Count = FBSGroundLibrary::Get().Load();
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundReload: %d profiles"), Count);
}

void UBSGroundFitCheats::BSGroundClimb(int32 On)
{
	GetMutableDefault<UBSGroundClimbSettings>()->bSlowerOnClimb = On != 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundClimb: slower on a climb is %s until the game ends"), On != 0 ? TEXT("on") : TEXT("off"));
}

void UBSGroundFitCheats::BSGroundClimbLoss(float OnFoot, float Mounted)
{
	UBSGroundClimbSettings* Climb = GetMutableDefault<UBSGroundClimbSettings>();
	Climb->LossOnFoot = FMath::Clamp(OnFoot, 0.f, 0.5f);
	Climb->LossMounted = FMath::Clamp(Mounted, 0.f, 0.5f);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundClimbLoss: on the steepest climb a hero on foot loses %.2f of his speed and a mount %.2f, until the game ends"), Climb->LossOnFoot, Climb->LossMounted);
}

void UBSGroundFitCheats::BSGroundTrace(int32 On)
{
	bTrace = On != 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundTrace: %s"), bTrace ? TEXT("a line a frame while measured") : TEXT("off"));
}

void UBSGroundFitCheats::BSGroundShotOver(float Cm, int32 Most, const FString& Name)
{
	ReleaseHold();
	// a picture holds the world's time for three frames: not in a game that is given to players
#if UE_BUILD_SHIPPING
	const bool bMay = false;
#else
	const bool bMay = true;
#endif
	ShotOverCm = Cm;
	ShotsLeft = (bMay && Cm > 0.f) ? Most : 0;
	ShotsTaken = 0;
	ShotName = Name;
	LastShotAt = -1.0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundShotOver: %s"), ShotsLeft > 0 ? *FString::Printf(TEXT("a picture of a frame with a planted foot more than %.1f cm off, %d at most, as %s_<n>"), Cm, Most, *Name) : TEXT("off"));
}

void UBSGroundFitCheats::BSGroundNose()
{
	const ACharacter* Hero = BSGroundHero(this);
	const USkeletalMeshComponent* Mount = Hero ? BSGroundMountMesh(Hero) : nullptr;
	const UBSGroundFitAnimInstance* Body = BSGroundOf(Mount);
	const FBSGroundProfile* Profile = Body ? Body->GetGroundProfileData() : nullptr;
	if (!Profile)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundNose: on foot (or the mount has no profile)"));
		return;
	}
	FString What;
	const float Back = Body->GetNoseBackCm();
	const float Inside = UBSGroundFitAnimInstance::NoseBackWanted(Hero, Mount, *Profile, Back, &What) - Back;
	const bool bYes = Inside <= 3.f;
	const FString Line = FString::Printf(TEXT("BSGroundNose %s: drawn back %.1f cm of %.0f at most; %s; the body stands %.1f cm in the wall: %s"), *Profile->Name.ToString(), Back, Profile->NoseBackMaxCm, *What,
		FMath::Max(Inside, 0.f), bYes ? TEXT("yes") : TEXT("NO"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}

void UBSGroundFitCheats::BSGroundSet(const FString& Key, float Value)
{
	if (FBSGroundLibrary::Get().SetSetting(Key, Value))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundSet: %s is %g until the file is read again"), *Key, Value);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundSet: ground.json's settings have no number '%s'"), *Key);
	}
}

void UBSGroundFitCheats::BSGroundLog(int32 On)
{
	FBSGroundLibrary::bLog = On != 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundLog: %s"), FBSGroundLibrary::bLog ? TEXT("on") : TEXT("off"));
}

void UBSGroundFitCheats::BSGroundStatus()
{
	const ACharacter* Hero = BSGroundHero(this);
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundStatus: the player has no hero"));
		return;
	}
	const UBSGroundFitAnimInstance* Body = BSGroundOf(Hero->GetMesh());
	const UBSGroundFitAnimInstance* Mount = BSGroundOf(BSGroundMountMesh(Hero));
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundStatus: hero %s"), Body ? *Body->DescribeGround() : TEXT("has no animation class of the game"));
	if (Mount)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundStatus: mount %s"), *Mount->DescribeGround());
	}
}

void UBSGroundFitCheats::BSGroundBones()
{
	const ACharacter* Hero = BSGroundHero(this);
	if (!Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundBones: the player has no hero"));
		return;
	}
	for (const USkeletalMeshComponent* Mesh : { static_cast<const USkeletalMeshComponent*>(Hero->GetMesh()), static_cast<const USkeletalMeshComponent*>(BSGroundMountMesh(Hero)) })
	{
		const UBSGroundFitAnimInstance* Body = BSGroundOf(Mesh);
		const FBSGroundProfile* Profile = Body ? Body->GetGroundProfileData() : nullptr;
		if (!Profile)
		{
			continue;
		}
		const FTransform ToMesh = Mesh->GetComponentTransform().Inverse();
		auto Line = [&](FName Bone)
		{
			if (Bone.IsNone() || Mesh->GetBoneIndex(Bone) == INDEX_NONE)
			{
				return FString::Printf(TEXT("%s (NOT ON THIS MESH)"), *Bone.ToString());
			}
			const FVector At = ToMesh.TransformPosition(Mesh->GetBoneLocation(Bone));
			return FString::Printf(TEXT("%s<%s (%.1f %.1f %.1f)"), *Bone.ToString(), *Mesh->GetParentBone(Bone).ToString(), At.X, At.Y, At.Z);
		};
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundBones: %s profile %s scale %.2f body %s"), *GetNameSafe(Mesh->GetSkeletalMeshAsset()), *Profile->Name.ToString(),
			Mesh->GetComponentScale().Z, *Line(Profile->Body));
		FString Upper;
		for (int32 Bone = 0; Bone < Mesh->GetNumBones(); ++Bone)
		{
			const FString Name = Mesh->GetBoneName(Bone).ToString();
			if (Name.Contains(TEXT("Neck")) || Name.Contains(TEXT("Head")) || Name.Contains(TEXT("Spine")))
			{
				Upper += FString::Printf(TEXT(" %s<%s"), *Name, *Mesh->GetParentBone(Mesh->GetBoneName(Bone)).ToString());
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundBones:   spine, neck and head:%s"), *Upper);
		for (const FBSGroundLegSpec& Leg : Profile->Legs)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSGroundBones:   %s: %s | %s | %s | contact %s"), *Leg.Name.ToString(), *Line(Leg.Upper), *Line(Leg.Lower), *Line(Leg.End), *Line(Leg.Contact));
		}
	}
}

void UBSGroundFitCheats::EnsureTicker()
{
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSGroundFitCheats::TickWatch));
	}
}

void UBSGroundFitCheats::BSGroundMark(int32 On)
{
	if (On == 0)
	{
		// measuring ends (before a cost is timed: a watched body gathers its legs whether it is fitted or not)
		bWatching = false;
		FBSGroundLibrary::bWatch = false;
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundMark: measuring is off"));
		return;
	}
	HeroWatch = FWatch();
	MountWatch = FWatch();
	bWatching = true;
	FBSGroundLibrary::bWatch = true;
	EnsureTicker();
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundMark: measured afresh from here"));
}

void UBSGroundFitCheats::Measure(const USkeletalMeshComponent* Mesh, const UBSGroundFitAnimInstance* Body, FWatch& Watch) const
{
	const FBSGroundProfile* Profile = Body ? Body->GetGroundProfileData() : nullptr;
	const UWorld* World = GetWorld();
	const ACharacter* Owner = Mesh ? Cast<ACharacter>(Mesh->GetOwner()) : nullptr;
	if (Body)
	{
		// a landing's sink and a turn's lean are there before the fit is whole again
		Watch.LeanMax = FMath::Max(Watch.LeanMax, FMath::Abs(Body->GetLeanDeg()));
		Watch.SinkMax = FMath::Max(Watch.SinkMax, Body->GetLandSinkCm());
	}
	if (!Profile || !World || !Owner || (FBSGroundLibrary::Mode != 0 && Body->GetGroundFitWeight() < 0.999f) || Mesh->GetAttachParent() != Owner->GetRootComponent())
	{
		return;
	}
	++Watch.Frames;
	Watch.OverNow = 0.f;
	const double Scale = Mesh->GetComponentScale().Z;
	FCollisionQueryParams Fine(SCENE_QUERY_STAT(BSGroundMeasure), true);
	Fine.AddIgnoredActor(Owner);
	BSGroundIgnoreRigs(Fine);
	FCollisionQueryParams Coarse(SCENE_QUERY_STAT(BSGroundMeasureLine), false);
	Coarse.AddIgnoredActor(Owner);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);

	// the feet, on the pose that was drawn
	const auto& Legs = Body->GetGroundLegs();
	FString Traced;
	for (int32 Index = 0; Index < Profile->Legs.Num() && Index < Legs.Num(); ++Index)
	{
		const FBSGroundLegSpec& Spec = Profile->Legs[Index];
		if (!Legs[Index].bKnown || Mesh->GetBoneIndex(Spec.Contact) == INDEX_NONE)
		{
			continue;
		}
		const FVector At = Mesh->GetBoneLocation(Spec.Contact);
		// The foot stands on the higher of the ground behind it and ahead of it, as the fit has it. Where the surface is a
		// riser's width away the answer turns on a hair, so the ground is read three times, 3 cm apart along the facing,
		// and the reading that puts the foot nearest its surface counts.
		const FVector Forward = Owner->GetActorForwardVector().GetSafeNormal2D();
		const double FootOver = At.Z - Legs[Index].ClipContact.Z * Scale;
		double Ground = -1.0e9;
		for (const double Shift : { -3.0, 0.0, 3.0 })
		{
			// a foot the fit holds on a tread is read where it stands, and nowhere else
			if (Legs[Index].bHeld && Shift != 0.0)
			{
				continue;
			}
			double Read = -1.0e9;
			for (const float Along : { Spec.HeelCm, Spec.BallCm })
			{
				const FVector Over = At + Forward * (Along * Scale + Shift);
				FHitResult Hit;
				double Tread = 0.0;
				double StairLine = 0.0;
				if (FBSGroundLibrary::Get().StairAt(Over, At.Z, 80.0, Tread, StairLine))
				{
					// a told flight of stairs: no trace finds its treads, so the feet are measured against what the data says
					Read = FMath::Max(Read, Tread);
				}
				else if (World->LineTraceSingleByObjectType(Hit, Over + FVector(0.0, 0.0, 70.0), Over - FVector(0.0, 0.0, 150.0), Solid, Fine) && !Hit.bStartPenetrating)
				{
					// a sloping face is read where the bone is, not where the probe is (5 cm ahead on 30 degrees is 3 cm higher)
					double Z = Hit.ImpactPoint.Z;
					if (Hit.ImpactNormal.Z > 0.7)
					{
						Z -= FMath::Clamp((Hit.ImpactNormal.X * (At.X - Hit.ImpactPoint.X) + Hit.ImpactNormal.Y * (At.Y - Hit.ImpactPoint.Y)) / Hit.ImpactNormal.Z, -25.0, 25.0);
					}
					Read = FMath::Max(Read, Z);
				}
			}
			if (Read > -1.0e8 && (Ground < -1.0e8 || FMath::Abs(FootOver - Read) < FMath::Abs(FootOver - Ground)))
			{
				Ground = Read;
			}
		}
		if (Ground < -1.0e8)
		{
			continue;
		}
		// fitted, a foot is as high over the ground under it as its clip has it over the clip's own floor
		const float Gap = static_cast<float>(FootOver - Ground);
		if (bTrace)
		{
			Traced += FString::Printf(TEXT(" %s[%s%s%s up=%.1f want=%.1f off=%.1f gap=%.1f place=%.1f short=%.1f z=%.0f g=%.0f c=%.0f]"), *Spec.Name.ToString(), Legs[Index].bPlanted ? TEXT("P") : TEXT("-"),
				Legs[Index].bHeld ? TEXT("H") : TEXT("-"), Legs[Index].bTold ? TEXT("T") : TEXT("-"), Legs[Index].ClipContact.Z - Legs[Index].SoleCm, Legs[Index].WantedCm, Legs[Index].OffCm, Gap,
				Legs[Index].PlaceCm, Legs[Index].ShortCm, At.Z, Legs[Index].GroundZ, Ground);
		}
		Watch.AskGapMax = FMath::Max(Watch.AskGapMax, Legs[Index].AskGapCm);
		// how long a foot that the clip puts down takes to come within 2 cm of its ground
		bool bSettling = false;
		if (Index < 4)
		{
			// a riser passes under a low foot: the fit's own ground under it is another than the frame before
			const bool bRiser = Legs[Index].bPlanted && Watch.bGroundBefore[Index] && FMath::Abs(Legs[Index].GroundZ - Watch.GroundBefore[Index]) > 5.f;
			Watch.GroundBefore[Index] = Legs[Index].GroundZ;
			Watch.bGroundBefore[Index] = true;
			// a planted foot's jump: how far it went up or down from one frame to the next (jump_max)
			if (Legs[Index].bPlanted && Watch.bZBefore[Index])
			{
				Watch.JumpMax = FMath::Max(Watch.JumpMax, static_cast<float>(FMath::Abs(At.Z - Watch.ZBefore[Index])));
			}
			Watch.ZBefore[Index] = At.Z;
			Watch.bZBefore[Index] = Legs[Index].bPlanted;
			if (!Legs[Index].bPlanted)
			{
				Watch.bDown[Index] = false;
				Watch.WindowLeft[Index] = 0.f;
				Watch.SettleSpent[Index] = 0.f;
			}
			else
			{
				const bool bCameDown = !Watch.bDown[Index];
				if (bCameDown || bRiser)
				{
					// GROUND7 (the reviewer, 22 Nov): a riser under a foot that has not come to its ground yet does not
					// start its time again, and a foot is given two windows at most before it has come to its ground: a
					// foot that went between two treads frame after frame was never timed and never counted
					if (bCameDown || Watch.bSettled[Index])
					{
						Watch.DownFor[Index] = 0.f;
					}
					Watch.bDown[Index] = true;
					Watch.bSettled[Index] = false;
					Watch.WindowLeft[Index] = SettleWindow;
				}
				if (Watch.WindowLeft[Index] > 0.f && Watch.SettleSpent[Index] < 2.f * SettleWindow)
				{
					bSettling = true;
					Watch.WindowLeft[Index] -= World->GetDeltaSeconds();
					Watch.SettleSpent[Index] += World->GetDeltaSeconds();
					Watch.SettlingWorst = FMath::Max(Watch.SettlingWorst, FMath::Abs(Gap));
				}
				else if (FMath::Abs(Gap) <= 2.f)
				{
					Watch.SettleSpent[Index] = 0.f;
				}
				if (!Watch.bSettled[Index])
				{
					if (FMath::Abs(Gap) <= 2.f)
					{
						Watch.bSettled[Index] = true;
					}
					else
					{
						Watch.DownFor[Index] += World->GetDeltaSeconds();
					}
					Watch.SettleMax = FMath::Max(Watch.SettleMax, Watch.DownFor[Index]);
				}
			}
		}
		if (bSettling)
		{
			++Watch.Settling;
			continue;
		}
		Watch.UnderMax = FMath::Max(Watch.UnderMax, static_cast<float>(Legs[Index].SoleCm * Scale - (At.Z - Ground)));
		if (Legs[Index].bPlanted)
		{
			++Watch.Planted;
			Watch.GapSum += FMath::Abs(Gap);
			Watch.GapMax = FMath::Max(Watch.GapMax, FMath::Abs(Gap));
			Watch.PlantedOff += FMath::Abs(Gap) > 2.f ? 1 : 0;
			Watch.ShortMax = FMath::Max(Watch.ShortMax, Legs[Index].ShortCm);
			if (FMath::Abs(Gap) > Watch.OverNow)
			{
				Watch.OverNow = FMath::Abs(Gap);
				Watch.OverText = FString::Printf(TEXT("%s %s gap=%.1f under=%.1f %s%s clip_up=%.1f off=%.1f place=%.1f short=%.1f bone_z=%.1f ground_read=%.1f ground_fit=%.1f at (%.0f %.0f) body (%.0f %.0f %.0f) yaw %.0f"),
					*Profile->Name.ToString(), *Spec.Name.ToString(), Gap, static_cast<float>(Legs[Index].SoleCm * Scale - (At.Z - Ground)), Legs[Index].bHeld ? TEXT("held") : TEXT("free"),
					Legs[Index].bTold ? TEXT(" told") : TEXT(""), Legs[Index].ClipContact.Z - Legs[Index].SoleCm, Legs[Index].OffCm, Legs[Index].PlaceCm, Legs[Index].ShortCm, At.Z, Ground,
					Legs[Index].GroundZ, At.X, At.Y, Owner->GetActorLocation().X, Owner->GetActorLocation().Y, Owner->GetActorLocation().Z, Owner->GetActorRotation().Yaw);
			}
		}
	}
	Watch.DropMax = FMath::Max(Watch.DropMax, Body->GetGroundDropCm());
	if (bTrace)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundTrace %s %.3f dt=%.3f drop=%.1f stride=%.2f%s"), *Profile->Name.ToString(), World->GetTimeSeconds(), World->GetDeltaSeconds(), Body->GetGroundDropCm(),
			Body->GetStrideShare(), *Traced);
	}

	// the ground's pitch and roll under the body, by two traces each of our own
	const FVector Origin = Mesh->GetComponentLocation();
	const FVector Forward = Owner->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	auto Height = [&](const FVector& Over, double& OutZ)
	{
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, Over + FVector(0.0, 0.0, 200.0), Over - FVector(0.0, 0.0, 250.0), Solid, Coarse) && !Hit.bStartPenetrating)
		{
			OutZ = Hit.ImpactPoint.Z;
			return true;
		}
		return false;
	};
	const double Half = Profile->SpanCm * Scale * 0.5;
	const double Side = Profile->HalfWidthCm * Scale;
	double Front = 0.0;
	double Back = 0.0;
	double Left = 0.0;
	double Rightward = 0.0;
	if (Height(Origin + Forward * Half, Front) && Height(Origin - Forward * Half, Back))
	{
		Watch.GroundPitch = FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Front - Back, 2.0 * Half)));
		Watch.PitchErrNow = FMath::Abs(Body->GetBodyPitchDeg() - Profile->BodyPitchFor(Watch.GroundPitch) * FBSGroundLibrary::Get().GetSettings().BodyPitchScale);
		Watch.PitchErrSum += Watch.PitchErrNow;
	}
	if (Height(Origin + Right * Side, Rightward) && Height(Origin - Right * Side, Left))
	{
		Watch.GroundRoll = FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Rightward - Left, 2.0 * Side)));
		// the body takes the ground's roll up to its limit; a lean into a turn is its own and not the ground's
		Watch.RollErrSum += FMath::Abs(Body->GetBodyRollDeg() + Body->GetLeanDeg() - FMath::Clamp(Watch.GroundRoll, -Profile->RollLimitDeg, Profile->RollLimitDeg) * Profile->RollShare);
	}
}

bool UBSGroundFitCheats::TickWatch(float DeltaSeconds)
{
	if (HeldFrames > 0)
	{
		// a frame held for its picture is not measured twice; the hold ends before anything else can end this tick
		// (no hero, no world), and by the clock if the frames do not come
		if (HeldFrames == 1 || !HeldWorld.IsValid() || FPlatformTime::Seconds() - HeldSince > 0.33)
		{
			ReleaseHold();
		}
		else
		{
			--HeldFrames;
		}
		return true;
	}
	const ACharacter* Hero = BSGroundHero(this);
	UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		return true;
	}
	if (bWatching)
	{
		Measure(Hero->GetMesh(), BSGroundOf(Hero->GetMesh()), HeroWatch);
		const APlayerController* Player = World->GetFirstPlayerController();
		if (Player && Player->PlayerCameraManager)
		{
			const float Away = static_cast<float>(FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), Hero->GetActorLocation()));
			for (FWatch* Watch : { &HeroWatch, &MountWatch })
			{
				Watch->CamMin = FMath::Min(Watch->CamMin, Away);
				Watch->CamMax = FMath::Max(Watch->CamMax, Away);
			}
		}
		if (const USkeletalMeshComponent* Mount = BSGroundMountMesh(Hero))
		{
			Measure(Mount, BSGroundOf(Mount), MountWatch);
		}
		const FWatch* Worst = MountWatch.OverNow > HeroWatch.OverNow ? &MountWatch : &HeroWatch;
		if (ShotsLeft > 0 && Worst->OverNow > ShotOverCm && World->GetTimeSeconds() - LastShotAt > 0.33)
		{
			// the game stands still for three frames: the picture the viewport takes next shows the pose that was measured
			--ShotsLeft;
			++ShotsTaken;
			LastShotAt = World->GetTimeSeconds();
			HeldDilation = UGameplayStatics::GetGlobalTimeDilation(World);
			if (HeldDilation < 0.001f)
			{
				// a hold of ours that was never given back is not kept as the speed to give back
				HeldDilation = 1.f;
			}
			HeldWorld = World;
			HeldSince = FPlatformTime::Seconds();
			UGameplayStatics::SetGlobalTimeDilation(World, 0.0001f);
			HeldFrames = 3;
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), FString::Printf(TEXT("%s_%d.png"), *ShotName, ShotsTaken)));
			FScreenshotRequest::RequestScreenshot(File, true, false);
			UE_LOG(LogBrokenSky, Display, TEXT("BSGroundOver %s_%d at %.3f: %s"), *ShotName, ShotsTaken, World->GetTimeSeconds(), *Worst->OverText);
		}
		HeroWatch.OverNow = 0.f;
		MountWatch.OverNow = 0.f;
	}
	if (PathSeconds > 0.f)
	{
		Paths.FindOrAdd(PathLabel).Add(Hero->GetActorLocation());
		PathSeconds -= World->GetDeltaSeconds();
		if (PathSeconds <= 0.f)
		{
			const TArray<FVector>& Path = Paths[PathLabel];
			UE_LOG(LogBrokenSky, Display, TEXT("BSGroundPath: '%s' has %d points, from (%.1f %.1f %.1f) to (%.1f %.1f %.1f)"), *PathLabel, Path.Num(),
				Path[0].X, Path[0].Y, Path[0].Z, Path.Last().X, Path.Last().Y, Path.Last().Z);
		}
	}
	return true;
}

void UBSGroundFitCheats::BSGroundExpect(const FString& Who, const FString& What, float Min, float Max)
{
	const ACharacter* Hero = BSGroundHero(this);
	const bool bMount = Who == TEXT("mount");
	const USkeletalMeshComponent* Mesh = Hero ? (bMount ? BSGroundMountMesh(Hero) : Hero->GetMesh()) : nullptr;
	const UBSGroundFitAnimInstance* Body = BSGroundOf(Mesh);
	if (!Body)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundExpect %s %s: NO, there is no such body"), *Who, *What);
		return;
	}
	const FWatch& Watch = bMount ? MountWatch : HeroWatch;
	const float Frames = static_cast<float>(FMath::Max(Watch.Frames, 1));
	float Value = 0.f;
	const TCHAR* Unit = TEXT("");
	if (What == TEXT("weight")) { Value = Body->GetGroundFitWeight(); }
	else if (What == TEXT("pitch")) { Value = Body->GetBodyPitchDeg(); Unit = TEXT(" degrees"); }
	else if (What == TEXT("roll")) { Value = Body->GetBodyRollDeg(); Unit = TEXT(" degrees"); }
	else if (What == TEXT("ground_pitch")) { Value = Watch.GroundPitch; Unit = TEXT(" degrees"); }
	else if (What == TEXT("ground_roll")) { Value = Watch.GroundRoll; Unit = TEXT(" degrees"); }
	else if (What == TEXT("pitch_err")) { Value = static_cast<float>(Watch.PitchErrSum) / Frames; Unit = TEXT(" degrees"); }
	else if (What == TEXT("roll_err")) { Value = static_cast<float>(Watch.RollErrSum) / Frames; Unit = TEXT(" degrees"); }
	else if (What == TEXT("pitch_err_now")) { Value = Watch.PitchErrNow; Unit = TEXT(" degrees"); }
	else if (What == TEXT("gap_max")) { Value = Watch.GapMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("gap_mean")) { Value = static_cast<float>(Watch.GapSum) / FMath::Max(Watch.Planted, 1); Unit = TEXT(" cm"); }
	else if (What == TEXT("gap_share")) { Value = static_cast<float>(Watch.PlantedOff) / FMath::Max(Watch.Planted, 1); }
	else if (What == TEXT("under_max")) { Value = Watch.UnderMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("short_max")) { Value = Watch.ShortMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("ask_gap_max")) { Value = Watch.AskGapMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("lean")) { Value = Body->GetLeanDeg(); Unit = TEXT(" degrees"); }
	else if (What == TEXT("lean_max")) { Value = Watch.LeanMax; Unit = TEXT(" degrees"); }
	else if (What == TEXT("sink_max")) { Value = Watch.SinkMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("cam_min")) { Value = Watch.CamMin; Unit = TEXT(" cm"); }
	else if (What == TEXT("cam_max")) { Value = Watch.CamMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("settle_max")) { Value = Watch.SettleMax; Unit = TEXT(" s"); }
	else if (What == TEXT("climb_share")) { Value = Body->GetClimbSpeedShare(); }
	else if (What == TEXT("drop")) { Value = Body->GetGroundDropCm(); Unit = TEXT(" cm"); }
	else if (What == TEXT("drop_max")) { Value = Watch.DropMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("planted")) { Value = static_cast<float>(Watch.Planted); }
	else if (What == TEXT("jump_max")) { Value = Watch.JumpMax; Unit = TEXT(" cm"); }
	else if (What == TEXT("settling_worst")) { Value = Watch.SettlingWorst; Unit = TEXT(" cm"); }
	else if (What == TEXT("settling")) { Value = static_cast<float>(Watch.Settling); }
	else if (What == TEXT("settling_share")) { Value = static_cast<float>(Watch.Settling) / FMath::Max(Watch.Settling + Watch.Planted, 1); }
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundExpect %s %s: NO, nothing is called that"), *Who, *What);
		return;
	}
	const bool bYes = Value >= Min - 1.e-4f && Value <= Max + 1.e-4f;
	const FString Line = FString::Printf(TEXT("BSGroundExpect %s %s: %.2f%s, wanted %.2f to %.2f (%d frames, %d planted feet measured: mean %.2f cm off, %.1f percent more than 2 cm off; %d more settling, the worst of them %.1f cm off): %s"), *Who, *What, Value, Unit, Min, Max,
		Watch.Frames, Watch.Planted, static_cast<float>(Watch.GapSum) / FMath::Max(Watch.Planted, 1), 100.f * Watch.PlantedOff / FMath::Max(Watch.Planted, 1), Watch.Settling, Watch.SettlingWorst, bYes ? TEXT("yes") : TEXT("NO"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}

void UBSGroundFitCheats::BSGroundCost()
{
	static uint64 LastFrame = 0;
	const uint64 Frame = GFrameCounter;
	const double Frames = static_cast<double>(FMath::Max<uint64>(Frame - LastFrame, 1));
	LastFrame = Frame;
	const int64 Traces = FBSGroundLibrary::TraceCount.Exchange(0);
	const int64 TraceCycles = FBSGroundLibrary::TraceCycles.Exchange(0);
	const int64 Bodies = FBSGroundLibrary::TraceBodies.Exchange(0);
	const int64 Far = FBSGroundLibrary::FarCount.Exchange(0);
	const int64 Solves = FBSGroundLibrary::SolveCount.Exchange(0);
	const int64 SolveCycles = FBSGroundLibrary::SolveCycles.Exchange(0);
	const double ToMicro = FPlatformTime::GetSecondsPerCycle64() * 1.0e6;
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundCost: over %.0f frames, per frame: game thread %.1f microseconds for %.1f traces under %.2f bodies (%.2f far bodies took the capsule's floor), ")
		TEXT("workers %.1f microseconds for %.2f solves (%.1f a solve, %.1f a trace)"),
		Frames, TraceCycles * ToMicro / Frames, Traces / Frames, Bodies / Frames, Far / Frames,
		SolveCycles * ToMicro / Frames, Solves / Frames, Solves > 0 ? SolveCycles * ToMicro / Solves : 0.0, Traces > 0 ? TraceCycles * ToMicro / Traces : 0.0);
	const int64 Away = FBSGroundLine::WorkerTraces.Exchange(0);
	const int64 AwayCycles = FBSGroundLine::WorkerCycles.Exchange(0);
	const int64 AwayBodies = FBSGroundLine::WorkerBodies.Exchange(0);
	const int64 AwayFar = FBSGroundLine::WorkerFar.Exchange(0);
	if (Away > 0 || AwayFar > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundCost: of everybody else's bodies on a client, on their poses' own threads, per frame: %.1f microseconds for %.1f traces under %.2f bodies (%.1f a trace; %.2f far bodies took the capsule's floor)"),
			AwayCycles * ToMicro / Frames, Away / Frames, AwayBodies / Frames, Away > 0 ? AwayCycles * ToMicro / Away : 0.0, AwayFar / Frames);
	}
	FBSGroundLine::FTally All;
	for (const TPair<uint32, FBSGroundLine::FTally>& One : FBSGroundLine::TakeTally())
	{
		All.Frames += One.Value.Frames;
		All.Differed += One.Value.Differed;
		All.Most = FMath::Max(All.Most, One.Value.Most);
	}
	if (All.Frames > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundCost: asked both ways for %lld bodies' frames: %lld differed, the most by %g"), All.Frames, All.Differed, All.Most);
	}
}

void UBSGroundFitCheats::BSGroundExpectSame(const FString& Who, int32 Frames, int32 OnStair)
{
	// (the body of Who is counted, and everybody's numbers must be the same)
	const UWorld* World = GetWorld();
	FBSGroundLine::FTally His;
	int64 Compared = 0;
	int64 Differed = 0;
	double Most = 0.0;
	const TMap<uint32, FBSGroundLine::FTally> Tally = FBSGroundLine::TakeTally();
	for (const TPair<uint32, FBSGroundLine::FTally>& One : Tally)
	{
		Compared += One.Value.Frames;
		Differed += One.Value.Differed;
		Most = FMath::Max(Most, One.Value.Most);
	}
	for (TActorIterator<ACharacter> It(World); World && It; ++It)
	{
		const UBSCombatComponent* Unit = It->FindComponentByClass<UBSCombatComponent>();
		const FBSGroundLine::FTally* Found = Unit && Unit->GetUnitName() == Who ? Tally.Find(It->GetUniqueID()) : nullptr;
		if (Found)
		{
			His = *Found;
			break;
		}
	}
	const bool bYes = Frames >= 0 && His.Frames >= Frames && His.OnStair >= OnStair && Compared > 0 && Differed == 0;
	const FString Line = FString::Printf(TEXT("BSGroundExpectSame %s: asked both ways for %lld of his frames (at least %d wanted) and %lld of everybody's, %lld differed (none wanted), the most by %g; on a told flight, where the game thread asks, %lld (at least %d wanted): %s"),
		*Who, His.Frames, Frames, Compared, Differed, Most, His.OnStair, OnStair, bYes ? TEXT("yes") : TEXT("NO"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}

void UBSGroundFitCheats::BSGroundWho()
{
	const UWorld* World = GetWorld();
	int32 Bodies = 0;
	int32 WithProfile = 0;
	int32 Fitted = 0;
	int32 WithFeet = 0;
	for (TObjectIterator<UBSGroundFitAnimInstance> It; It; ++It)
	{
		if (It->GetWorld() != World || !It->GetSkelMeshComponent())
		{
			continue;
		}
		++Bodies;
		WithProfile += It->GetGroundProfileData() ? 1 : 0;
		Fitted += It->GetGroundFitWeight() > 0.f ? 1 : 0;
		WithFeet += (It->GetGroundFitWeight() > 0.f && It->GetGroundFeetWeight() > 0.f) ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundWho: %d bodies with the game's animation class, %d with a profile, %d fitted now, %d of them with their feet"), Bodies, WithProfile, Fitted, WithFeet);
}

void UBSGroundFitCheats::BSGroundProbe(float Ahead, float Step, float Side, float Behind)
{
	const ACharacter* Hero = BSGroundHero(this);
	const UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundProbe: the player has no hero"));
		return;
	}
	const FVector Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	const double Bottom = Hero->GetActorLocation().Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Start(Hero->GetActorLocation().X, Hero->GetActorLocation().Y, Bottom);
	FCollisionQueryParams Coarse(SCENE_QUERY_STAT(BSGroundProbe), false);
	Coarse.AddIgnoredActor(Hero);
	FCollisionQueryParams Fine(SCENE_QUERY_STAT(BSGroundProbeFine), true);
	Fine.AddIgnoredActor(Hero);
	BSGroundIgnoreRigs(Fine);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundProbe: from %.0f cm behind to %.0f cm ahead, %.0f cm to the right; heights over the capsule's bottom (%.1f): along: simple / complex"), Behind, Ahead, Side, Bottom);
	FString Line;
	int32 OnLine = 0;
	TSet<FString> Things;
	Step = FMath::Max(Step, 1.f);
	for (float Along = -Behind; Along <= Ahead + 0.01f; Along += Step)
	{
		const FVector At = Start + Forward * Along + Right * Side;
		const double Slack = FMath::Abs(Along) * 1.3 + 150.0;
		FHitResult Simple;
		FHitResult Complex;
		const bool bSimple = World->LineTraceSingleByObjectType(Simple, At + FVector(0.0, 0.0, Slack), At - FVector(0.0, 0.0, Slack), Solid, Coarse);
		const bool bComplex = World->LineTraceSingleByObjectType(Complex, At + FVector(0.0, 0.0, Slack), At - FVector(0.0, 0.0, Slack), Solid, Fine);
		double Tread = 0.0;
		double StairLine = 0.0;
		const bool bStair = FBSGroundLibrary::Get().StairAt(At, bSimple ? Simple.ImpactPoint.Z : At.Z, 120.0, Tread, StairLine);
		Line += FString::Printf(TEXT(" %+.0f: %s / %s%s;"), Along,
			bSimple ? *FString::Printf(TEXT("%+.1f"), Simple.ImpactPoint.Z - Bottom) : TEXT("none"),
			bComplex ? *FString::Printf(TEXT("%+.1f"), Complex.ImpactPoint.Z - Bottom) : TEXT("none"),
			bStair ? *FString::Printf(TEXT(" / tread %+.1f"), Tread - Bottom) : TEXT(""));
		if (bStair)
		{
			Things.Add(TEXT("a told flight of stairs"));
		}
		if (bSimple)
		{
			Things.Add(TEXT("simple ") + BSGroundThing(Simple));
		}
		if (bComplex)
		{
			Things.Add(TEXT("complex ") + BSGroundThing(Complex));
		}
		if (++OnLine == 8)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSGroundProbe:%s"), *Line);
			Line.Reset();
			OnLine = 0;
		}
	}
	if (OnLine > 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGroundProbe:%s"), *Line);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundProbe: hit: %s"), *FString::Join(Things.Array(), TEXT(", ")));
}

void UBSGroundFitCheats::BSGroundGo(float X, float Y, float Yaw)
{
	ACharacter* Hero = BSGroundHero(this);
	UWorld* World = GetWorld();
	if (!Hero || !World)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundGo: the player has no hero"));
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGroundGo), false);
	Params.AddIgnoredActor(Hero);
	if (!World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 100000.0), FVector(X, Y, -100000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundGo: no ground at %.0f %.0f"), X, Y);
		return;
	}
	const FVector At = Hit.ImpactPoint + FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0);
	Hero->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(Yaw);
	Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
	if (AController* Controller = Hero->GetController())
	{
		Controller->SetControlRotation(FRotator(Controller->GetControlRotation().Pitch, Yaw, 0.f));
	}
	Hero->GetCharacterMovement()->StopMovementImmediately();
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundGo: on the ground at (%.0f %.0f %.0f), on %s"), At.X, At.Y, Hit.ImpactPoint.Z, *BSGroundThing(Hit));
}

void UBSGroundFitCheats::BSGroundStair(float X, float Y, float Z, float Yaw, int32 Steps, float Rise, float Run, float Width, int32 Ramp)
{
	UWorld* World = GetWorld();
	if (!World || Steps < 1)
	{
		return;
	}
	const FRotator Turn(0.f, Yaw, 0.f);
	const FVector Foot(X, Y, Z);
	const FVector Along = Turn.RotateVector(FVector::ForwardVector);
	const bool bRamp = Ramp != 0;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		// each tread is the top of a block that stands on the floor
		const float Top = (Index + 1) * Rise;
		AStaticMeshActor* Block = BSGroundBox(World, Foot + Along * ((Index + 0.5f) * Run) + FVector(0.f, 0.f, Top * 0.5f), Turn, FVector(Run, Width, Top), true, !bRamp);
		if (Block && bRamp && Index < Steps - 1)
		{
			// seen and not felt, like a city flight's treads: no trace finds them
			Block->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Rigs.Add(Block);
	}
	// the landing at the head: walked on always
	const float Head = Steps * Rise;
	Rigs.Add(BSGroundBox(World, Foot + Along * (Steps * Run + 400.f) + FVector(0.f, 0.f, Head * 0.5f), Turn, FVector(800.f, Width, Head), true, true));
	if (bRamp)
	{
		// the ramp along the treads' edges, from one run before the foot to the last tread's edge: not seen, walked on,
		// and only the body's line (the simple collision) knows it
		const FVector From = Foot - Along * Run;
		const FVector To = Foot + Along * ((Steps - 1) * Run) + FVector(0.f, 0.f, Head);
		const float Length = static_cast<float>((To - From).Size());
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Head, Steps * Run));
		const FRotator Slope(Pitch, Yaw, 0.f);
		AActor* Slab = BSGroundBox(World, (From + To) * 0.5 - Slope.RotateVector(FVector(0.f, 0.f, 5.f)), Slope, FVector(Length, Width, 10.f), false, true);
		Rigs.Add(Slab);
		// the flight is told to the fit as the city's are (ground_stairs.json): its head edge is the last tread's riser
		FBSGroundStair Stair;
		Stair.Name = TEXT("test");
		Stair.Head = Foot + Along * ((Steps - 1) * Run) + FVector(0.f, 0.f, Head);
		Stair.Down = FVector2D(-Along.X, -Along.Y);
		Stair.Steps = Steps;
		Stair.RiseCm = Rise;
		Stair.GoingCm = Run;
		Stair.HalfWidthCm = Width * 0.5f;
		FBSGroundLibrary::Get().Stairs.Add(Stair);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundStair: %d steps of %.0f by %.0f cm, %.0f wide, from (%.0f %.0f %.0f) along %.0f degrees, %s"), Steps, Rise, Run, Width, X, Y, Z, Yaw,
		bRamp ? TEXT("walked on a ramp along the treads' edges") : TEXT("walked on the steps themselves"));
}

void UBSGroundFitCheats::BSGroundSlab(float X, float Y, float Z, float Yaw, float Pitch, float Roll, float Length, float Width)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FRotator Turn(Pitch, Yaw, Roll);
	const FVector Middle = FVector(X, Y, Z) + Turn.RotateVector(FVector(Length * 0.5f, 0.f, 0.f));
	Rigs.Add(BSGroundBox(World, Middle - Turn.RotateVector(FVector(0.f, 0.f, 10.f)), Turn, FVector(Length, Width, 20.f), true, true));
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundSlab: %.0f by %.0f cm from (%.0f %.0f %.0f) along %.0f degrees, pitched %.1f and rolled %.1f"), Length, Width, X, Y, Z, Yaw, Pitch, Roll);
}

void UBSGroundFitCheats::BSGroundClear()
{
	for (AActor* Rig : Rigs)
	{
		if (Rig)
		{
			Rig->Destroy();
		}
	}
	Rigs.Reset();
	FBSGroundLibrary::SimpleOnlyActors.Reset();
	FBSGroundLibrary& Library = FBSGroundLibrary::Get();
	Library.Stairs.SetNum(FMath::Min(Library.Stairs.Num(), Library.GetLoadedStairs()));
	UE_LOG(LogBrokenSky, Display, TEXT("BSGroundClear: the test stairs and slabs are gone"));
}

void UBSGroundFitCheats::BSGroundPath(const FString& Label, float Seconds)
{
	PathLabel = Label;
	PathSeconds = Seconds;
	Paths.FindOrAdd(Label).Reset();
	EnsureTicker();
}

void UBSGroundFitCheats::BSGroundPathSame(const FString& A, const FString& B, float MaxCm)
{
	const TArray<FVector>* First = Paths.Find(A);
	const TArray<FVector>* Second = Paths.Find(B);
	if (!First || !Second || First->Num() < 2 || Second->Num() < 2)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGroundPathSame %s %s: NO, a path is missing"), *A, *B);
		return;
	}
	// every point of the first against the second's line (the two were not sampled at the same instants)
	double Worst = 0.0;
	for (const FVector& Point : *First)
	{
		double Nearest = 1.0e12;
		for (int32 Index = 0; Index + 1 < Second->Num(); ++Index)
		{
			// The second's line goes on two metres past its ends: one run gets a little farther than the other in the same
			// seconds (a long frame), and that is not a path that differs (21 Nov: 15.1 cm of it read as a NO).
			FVector From = (*Second)[Index];
			FVector To = (*Second)[Index + 1];
			const FVector Way = (To - From).GetSafeNormal();
			if (Index == 0)
			{
				From -= Way * 200.0;
			}
			if (Index + 2 == Second->Num())
			{
				To += Way * 200.0;
			}
			Nearest = FMath::Min(Nearest, FMath::PointDistToSegmentSquared(Point, From, To));
		}
		Worst = FMath::Max(Worst, FMath::Sqrt(Nearest));
	}
	const double EndGap = FVector::Dist(First->Last(), Second->Last());
	const bool bYes = Worst <= MaxCm;
	const FString Line = FString::Printf(TEXT("BSGroundPathSame %s %s: the capsule's path with the fit lies %.2f cm at most from its path without (%d and %d points; the ends %.1f cm apart), wanted under %.1f: %s"),
		*A, *B, Worst, First->Num(), Second->Num(), EndGap, MaxCm, bYes ? TEXT("yes") : TEXT("NO"));
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
	}
}
