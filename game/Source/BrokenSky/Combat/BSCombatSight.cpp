#include "BSCombatSight.h"
#include "BSCombatCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatComb.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	// What is put between them: a house and a rock of the zone, the engine's cube as a wall of stone; a tree, a bush
	// and a fence of the zone that must not hide anyone.
	const TCHAR* const SightHouse = TEXT("/Game/BrokenSky/Environment/Village/Houses/SM_Dawnglade_HouseA.SM_Dawnglade_HouseA");
	const TCHAR* const SightRock = TEXT("/Game/BrokenSky/Environment/Flora/Rocks/SM_Rock_Boulder_01.SM_Rock_Boulder_01");
	const TCHAR* const SightTree = TEXT("/Game/BrokenSky/Environment/Flora/Trees/SM_Tree_Broadleaf_01.SM_Tree_Broadleaf_01");
	const TCHAR* const SightBush = TEXT("/Game/BrokenSky/Environment/Flora/Bushes/SM_Bush_Thicket_01.SM_Bush_Thicket_01");
	const TCHAR* const SightFence = TEXT("/Game/BrokenSky/Environment/Village/Props/SM_Dawnglade_Fence.SM_Dawnglade_Fence");
	const TCHAR* const SightCube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const SightClasses[] = { TEXT("cl_knight"), TEXT("cl_archer"), TEXT("cl_mage"), TEXT("cl_mender"), TEXT("cl_skirmisher") };
	const FName SightKind(TEXT("cr_cliff_wyrmling"));
}

// ------------------------------------------------------------------------------------------------ beginning and end

void UBSCombatSight::Start(UWorld* InWorld, const FString& InClasses, const FString& InPictures, bool bInQuit)
{
	World = InWorld;
	Pictures = InPictures.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : InPictures;
	bQuit = bInQuit;
	Classes.Reset();
	for (const TCHAR* Id : SightClasses)
	{
		if (InClasses.IsEmpty() || InClasses.Equals(TEXT("all"), ESearchCase::IgnoreCase) || InClasses.Equals(Id, ESearchCase::IgnoreCase))
		{
			Classes.Add(FName(Id));
		}
	}
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	const UBSCreatureSubsystem* Creatures = InWorld ? UBSCreatureSubsystem::Get(InWorld) : nullptr;
	const UBSCombatComponent* Player = GetPlayer();
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (!Combat || !Creatures || !Hero || Classes.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSight: NO, it cannot begin (the combat %d, the creatures %d, a hero %d, classes %d)"), Combat ? 1 : 0, Creatures ? 1 : 0, Hero ? 1 : 0, Classes.Num());
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatSight::HandleHit);
	Combat->OnProjectileLaunched.AddUniqueDynamic(this, &UBSCombatSight::HandleShot);
	Home = Hero->GetActorLocation();
	HomeYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	Floor = static_cast<float>(Home.Z) - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Yes = No = 0;
	Faults.Reset();
	Steps.Reset();
	ClassIndex = -1;
	QuitAt = -1.0;
	NoPlayerSince = -1.0;
	LastDue = InWorld->GetTimeSeconds();
	bOn = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSight: begins, %d classes, at x=%.0f y=%.0f facing %.0f, the floor at z=%.0f; a clear line asked from %.0f cm (%s)"), Classes.Num(), Home.X, Home.Y,
		HomeYaw, Floor, UBSCombatSettings::Get()->SightFromRange, UBSCombatSettings::Get()->bPlayerNeedsSight ? TEXT("on") : TEXT("off"));
	BeginClass();
}

void UBSCombatSight::Finish()
{
	Unblock();
	Steps.Reset();
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->SetIsPlayer(true);
		Player->SetAutoAttack(false);
		Player->ClearTarget();
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatSight::HandleHit);
		Combat->OnProjectileLaunched.RemoveDynamic(this, &UBSCombatSight::HandleShot);
	}
	if (Yes + No == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSight: done, NO, nothing was checked"));
	}
	else if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSight: done, %d yes and 0 NO over %d classes"), Yes, Classes.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSight: done, %d yes and %d NO over %d classes; the NO: %s"), Yes, No, Classes.Num(), *FString::Join(Faults, TEXT("; ")));
	}
	if (bQuit && World.IsValid())
	{
		QuitAt = World->GetTimeSeconds() + 3.0;
	}
	else
	{
		bOn = false;
	}
}

void UBSCombatSight::Then(float Seconds, TFunction<void()> Step)
{
	const double Now = World.IsValid() ? World->GetTimeSeconds() : 0.0;
	LastDue = FMath::Max(LastDue, Now) + Seconds;
	Steps.Emplace(LastDue, MoveTemp(Step));
}

void UBSCombatSight::Tick(float DeltaTime)
{
	UWorld* Here = World.Get();
	if (!bOn || !Here)
	{
		return;
	}
	const double Now = Here->GetTimeSeconds();
	if (QuitAt > 0.0)
	{
		if (Now >= QuitAt)
		{
			bOn = false;
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!GetPlayer())
	{
		// Gone for good is a failure of the run, not a wait.
		NoPlayerSince = NoPlayerSince < 0.0 ? Now : NoPlayerSince;
		if (Now - NoPlayerSince > 5.0)
		{
			Say(false, TEXT("player"), TEXT("the player's hero has been gone for 5 s"));
			Finish();
		}
		return;
	}
	NoPlayerSince = -1.0;
	while (bOn && QuitAt < 0.0 && Steps.Num() > 0 && Steps[0].Key <= Now)
	{
		TFunction<void()> Step = MoveTemp(Steps[0].Value);
		Steps.RemoveAt(0);
		Step();
	}
}

UBSCombatComponent* UBSCombatSight::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

void UBSCombatSight::Say(bool bYes, const FString& What, const FString& Text)
{
	if (bYes)
	{
		++Yes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSight %s %s: yes, %s"), *ClassId.ToString(), *What, *Text);
	}
	else
	{
		++No;
		Faults.AddUnique(FString::Printf(TEXT("%s %s"), *ClassId.ToString(), *What));
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSight %s %s: NO, %s"), *ClassId.ToString(), *What, *Text);
	}
}

void UBSCombatSight::Picture(const FString& What) const
{
	if (Pictures.IsEmpty())
	{
		return;
	}
	const FString Name = FString::Printf(TEXT("%s_%d_%s_%s"), *Pictures, ClassIndex + 1, *ClassId.ToString().RightChop(3), *What);
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Name + TEXT(".png"))), true, false);
}

const TCHAR* UBSCombatSight::BlockWord(EBlock What)
{
	switch (What)
	{
	case EBlock::House: return TEXT("house");
	case EBlock::Rock: return TEXT("rock");
	case EBlock::Wall: return TEXT("wall");
	case EBlock::Ground: return TEXT("ground");
	case EBlock::Tree: return TEXT("tree");
	case EBlock::Bush: return TEXT("bush");
	case EBlock::Fence: return TEXT("fence");
	case EBlock::Creature: return TEXT("creature");
	case EBlock::NotPlayer: return TEXT("house_not_the_player");
	default: return TEXT("open");
	}
}

// ------------------------------------------------------------------------------------------------ a class

void UBSCombatSight::BeginClass()
{
	Unblock();
	++ClassIndex;
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	if (ClassIndex >= Classes.Num() || !Creatures || !Hero)
	{
		if (ClassIndex < Classes.Num())
		{
			Say(false, TEXT("prerequisites"), FString::Printf(TEXT("the creatures %d, a hero %d"), Creatures ? 1 : 0, Hero ? 1 : 0));
		}
		Finish();
		return;
	}
	ClassId = Classes[ClassIndex];
	Player->SetIsPlayer(true);
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->SetupHero(ClassId, 4, Player->GetUnitName());
	Player->SetLevel(4, true);
	Cast<IBSHeroPawn>(Hero)->EditIdentity().ClassId = ClassId;
	Player->SetHealthForTest(Player->GetMaxHealth());
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);

	// The skills that ask for a clear line, and one gap from the target that is within the reach of all of them.
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	Asking.Reset();
	UseSlot = CastSlot = 0;
	float Most = 1500.f;
	float Least = 0.f;
	TArray<FString> Names;
	for (int32 Slot = 1; Slot <= 10; ++Slot)
	{
		FBSSkillSpec Skill;
		if (!Player->GetSkillInSlot(Slot, Skill) || Skill.Range <= Settings->SightFromRange || (Skill.Target != EBSSkillTarget::Enemy && Skill.Target != EBSSkillTarget::Ground))
		{
			continue;
		}
		Asking.Add(Skill);
		Names.Add(Skill.Id.ToString());
		Most = FMath::Min(Most, Skill.Range - 100.f);
		Least = FMath::Max(Least, Skill.MinRange + 200.f);
		const bool bStrikes = Skill.Target == EBSSkillTarget::Enemy && Skill.DamageMax > 0.f;
		UseSlot = (!UseSlot && bStrikes) ? Slot : UseSlot;
		CastSlot = (!CastSlot && bStrikes && Skill.CastTime > 0.f && Skill.ProjectileSpeed > 0.f) ? Slot : CastSlot;
	}
	Gap = FMath::Max(Most, Least);
	Creatures->ClearAll();
	Target.Reset();
	Other.Reset();
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	Creatures->AddCamp(SightKind, Home + Way * (Gap + 300.f), 50.f, 2);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSight %s: %d skills ask for a clear line (%s), the target %.0f cm off"), *ClassId.ToString(), Asking.Num(),
		Names.Num() ? *FString::Join(Names, TEXT(", ")) : TEXT("none"), Gap);
	Then(1.5f, [this]() { FindBodies(); });
	if (Asking.Num() == 0)
	{
		Then(0.2f, [this]() { Say(false, TEXT("skills"), TEXT("none of the class's skills asks for a clear line")); BeginClass(); });
		return;
	}
	for (const EBlock What : { EBlock::None, EBlock::House, EBlock::Rock, EBlock::Wall, EBlock::Ground, EBlock::Tree, EBlock::Bush, EBlock::Fence, EBlock::Creature, EBlock::NotPlayer })
	{
		Then(0.3f, [this, What]() { Block(What); });
		Then(0.35f, [this, What]() { CheckCase(What); });
	}

	// The uses, each with the time its shot or its run needs to land.
	FBSSkillSpec Used;
	Player->GetSkillInSlot(UseSlot, Used);
	const float Travel = Used.ProjectileSpeed > 0.f ? Gap / Used.ProjectileSpeed : Gap / FMath::Max(Settings->DashSpeed, 100.f);
	const float Land = Used.CastTime + Travel + Settings->AreaFallSeconds + 1.2f;
	if (UseSlot > 0)
	{
		Then(0.3f, [this]() { Block(EBlock::House); });
		Then(0.35f, [this]() { UseRefused(); });
		Then(0.3f, [this]() { Block(EBlock::Tree, 120.f); });
		Then(0.35f, [this]() { UsePastTree(); });
		Then(0.25f, [this]() { Picture(TEXT("past_the_tree")); });
		Then(Land, [this]() { Say(Hits > 0, TEXT("struck past the tree"), FString::Printf(TEXT("%d blows of %s landed, %d shots flew, with a tree's trunk 120 cm beside the line and its crown over it"), Hits, *Watched.ToString(), Shots)); });
		if (Used.ProjectileSpeed > 0.f)
		{
			Then(0.3f, [this]() { Unblock(); });
			Then(0.35f, [this]() { UseInFlight(); });
			Then(Land, [this]()
			{
				const bool bThrough = Hits > 0 && WallUpAt > 0.0 && FirstHitAt > WallUpAt;
				Say(bThrough, TEXT("in flight"), FString::Printf(TEXT("a wall of stone put up %.2f s after the shot flew, the hit %.2f s after the wall (%d blows): a shot in flight is not stopped"),
					WallUpAt > 0.0 ? WallUpAt - UsedAt : -1.0, (FirstHitAt > 0.0 && WallUpAt > 0.0) ? FirstHitAt - WallUpAt : -1.0, Hits));
				Picture(TEXT("in_flight"));
			});
		}
	}
	if (CastSlot > 0)
	{
		FBSSkillSpec Casting;
		Player->GetSkillInSlot(CastSlot, Casting);
		const float CastLand = Casting.CastTime + Gap / Casting.ProjectileSpeed + 1.2f;
		Then(0.3f, [this]() { Unblock(); });
		Then(0.35f, [this]() { UseCastThrough(); });
		Then(0.5f, [this]() { Block(EBlock::Wall); WallUpAt = World->GetTimeSeconds(); Picture(TEXT("cast_through")); });
		Then(CastLand, [this]()
		{
			Say(Hits > 0, TEXT("cast through"), FString::Printf(TEXT("%s begun in sight, a wall put up 0.5 s into its cast: %d blows landed (a cast is asked at its start only)"), *Watched.ToString(), Hits));
		});
	}
	// The plain attack: the class's first skill by itself, when it is one that asks.
	if (Asking.Num() > 0 && Asking[0].Slot == 1)
	{
		const float Wait = UBSCombatSettings::Get()->AutoAttackSeconds + Asking[0].CastTime + Gap / FMath::Max(Asking[0].ProjectileSpeed, 1000.f) + 1.0f;
		Then(0.3f, [this]() { Block(EBlock::House); });
		Then(0.35f, [this]() { PlainBehind(); });
		Then(Wait, [this, Wait]()
		{
			Say(Hits == 0 && Shots == 0, TEXT("plain attack behind the house"), FString::Printf(TEXT("auto-attack on for %.1f s: %d shots, %d blows (none wanted)"), Wait, Shots, Hits));
			Picture(TEXT("plain_behind_the_house"));
			Unblock();
			Hits = Shots = 0;
		});
		Then(Wait, [this, Wait]()
		{
			Say(Hits > 0, TEXT("plain attack in sight"), FString::Printf(TEXT("the house gone, in %.1f s: %d shots, %d blows"), Wait, Shots, Hits));
			if (UBSCombatComponent* Shooter = GetPlayer())
			{
				Shooter->SetAutoAttack(false);
			}
		});
	}
	Then(0.5f, [this]() { BeginClass(); });
}

void UBSCombatSight::FindBodies()
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	TArray<ABSCreature*> Near;
	if (Creatures)
	{
		Creatures->GetCreaturesNear(Home, 8000.f, Near);
	}
	for (ABSCreature* Body : Near)
	{
		UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
		if (!Unit || Unit->IsDead() || Body->GetCreatureId() != SightKind)
		{
			continue;
		}
		// They stand where they are put.
		Unit->ApplyStun(300.f);
		if (!Target.IsValid())
		{
			Target = Unit;
			TargetZ = static_cast<float>(Body->GetActorLocation().Z);
		}
		else if (!Other.IsValid() && Unit != Target.Get())
		{
			Other = Unit;
		}
	}
	if (!Target.IsValid() || !Other.IsValid())
	{
		Say(false, TEXT("creatures"), FString::Printf(TEXT("%d of 2 Cliff Wyrmlings had a body after 1.5 s"), Target.IsValid() ? (Other.IsValid() ? 2 : 1) : 0));
		return;
	}
	PlaceTarget();
	Unblock();
}

// ------------------------------------------------------------------------------------------------ what stands between them

FVector UBSCombatSight::Middle() const
{
	return FVector(Home.X, Home.Y, Floor) + FRotator(0.f, HomeYaw, 0.f).Vector() * (Gap * 0.5f);
}

void UBSCombatSight::PlaceTarget(float Down) const
{
	UBSCombatComponent* Aim = Target.Get();
	AActor* Body = Aim ? Aim->GetOwner() : nullptr;
	if (!Body)
	{
		return;
	}
	FVector To = Home + FRotator(0.f, HomeYaw, 0.f).Vector() * Gap;
	To.Z = TargetZ - Down;
	Body->SetActorLocationAndRotation(To, FRotator(0.f, HomeYaw + 180.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

AStaticMeshActor* UBSCombatSight::PutMesh(const TCHAR* Path, const FVector& At, float Yaw, const FVector& Scale, float WantHeight, bool bAcross, bool bCentre)
{
	UWorld* Here = World.Get();
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Here || !Mesh)
	{
		Say(false, TEXT("mesh"), FString::Printf(TEXT("%s did not load"), Path));
		return nullptr;
	}
	const FBox Box = Mesh->GetBoundingBox();
	const FVector Size = Box.GetSize();
	// Its long side across the way between them; no deeper along that way than 40% of it, so that neither stands in it.
	const bool bTurn = bAcross && Size.X > Size.Y;
	FVector Scaled = Scale;
	if (WantHeight > 0.f && Size.Z > 1.0 && Size.Z * Scaled.Z < WantHeight)
	{
		Scaled *= WantHeight / (Size.Z * Scaled.Z);
	}
	const double Along = (bTurn ? Size.Y * Scaled.Y : Size.X * Scaled.X);
	if (bCentre && Along > Gap * 0.4)
	{
		Scaled *= Gap * 0.4 / Along;
	}
	const FRotator Rotation(0.f, Yaw + (bTurn ? 90.f : 0.f), 0.f);
	FVector Offset(bCentre ? -Box.GetCenter().X * Scaled.X : 0.0, bCentre ? -Box.GetCenter().Y * Scaled.Y : 0.0, -Box.Min.Z * Scaled.Z);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Actor = Here->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At + Rotation.RotateVector(Offset), Rotation, Params);
	if (!Actor)
	{
		Say(false, TEXT("mesh"), FString::Printf(TEXT("%s could not be put down"), Path));
		return nullptr;
	}
	Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
	Actor->SetActorScale3D(Scaled);
	Actor->SetActorEnableCollision(true);
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSight %s: %s put %.0f cm from the hero, %.0f by %.0f by %.0f cm, collision %s"), *ClassId.ToString(), *Mesh->GetName(),
		FVector::Dist2D(At, Home), Size.X * Scaled.X, Size.Y * Scaled.Y, Size.Z * Scaled.Z, *Actor->GetStaticMeshComponent()->GetCollisionProfileName().ToString());
	return Actor;
}

void UBSCombatSight::Block(EBlock What, float Side)
{
	Unblock();
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->SetIsPlayer(true);
	}
	PlaceTarget();
	const FVector At = Middle() + FRotator(0.f, HomeYaw + 90.f, 0.f).Vector() * Side;
	switch (What)
	{
	case EBlock::House:
	case EBlock::NotPlayer:
		Blocker = PutMesh(SightHouse, At, HomeYaw, FVector::OneVector, 0.f, true, true);
		break;
	case EBlock::Rock:
		Blocker = PutMesh(SightRock, At, HomeYaw, FVector::OneVector, 300.f, true, true);
		break;
	case EBlock::Wall:
		Blocker = PutMesh(SightCube, At, HomeYaw, FVector(0.2f, 4.f, 4.f), 0.f, false, true);
		break;
	case EBlock::Tree:
		Blocker = PutMesh(SightTree, At, HomeYaw, FVector::OneVector, 0.f, false, false);
		break;
	case EBlock::Bush:
		Blocker = PutMesh(SightBush, At, HomeYaw, FVector::OneVector, 0.f, false, true);
		break;
	case EBlock::Fence:
		Blocker = PutMesh(SightFence, At, HomeYaw, FVector::OneVector, 0.f, true, true);
		break;
	case EBlock::Creature:
		if (AActor* Body = Other.IsValid() ? Other->GetOwner() : nullptr)
		{
			FVector To = Middle();
			To.Z = TargetZ;
			Body->SetActorLocationAndRotation(To, FRotator(0.f, HomeYaw + 90.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
		break;
	default:
		break;
	}
}

void UBSCombatSight::Unblock()
{
	if (AStaticMeshActor* Old = Blocker.Get())
	{
		Old->Destroy();
	}
	Blocker.Reset();
	WallUpAt = -1.0;
	// The other wyrmling well aside of the line.
	if (AActor* Body = Other.IsValid() ? Other->GetOwner() : nullptr)
	{
		FVector To = FVector(Home.X, Home.Y, TargetZ) + FRotator(0.f, HomeYaw, 0.f).Vector() * (Gap * 0.5f) + FRotator(0.f, HomeYaw + 90.f, 0.f).Vector() * 800.f;
		Body->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

// ------------------------------------------------------------------------------------------------ the checks

void UBSCombatSight::CheckCase(EBlock What)
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	if (!Player || !Aim || !Hero)
	{
		Say(false, BlockWord(What), TEXT("no hero or no target"));
		return;
	}
	Hero->SetActorRotation(FRotator(0.f, HomeYaw, 0.f));
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);
	Player->SetTarget(Aim);
	// The ground itself: the target under the floor, asked at once (before anything moves it) and put back.
	if (What == EBlock::Ground)
	{
		PlaceTarget(300.f);
	}
	if (What == EBlock::NotPlayer)
	{
		Player->SetIsPlayer(false);
	}
	const bool bSolid = What == EBlock::House || What == EBlock::Rock || What == EBlock::Wall || What == EBlock::Ground;
	FString Seen;
	const bool bClear = Player->HasLineOfSight(Aim, &Seen);
	for (const FBSSkillSpec& Skill : Asking)
	{
		const EBSSkillResult Result = Player->CanUseSkill(Skill.Slot);
		const bool bYes = (bSolid && What != EBlock::NotPlayer) ? Result == EBSSkillResult::NotInSight : Result == EBSSkillResult::Started;
		Say(bYes, FString::Printf(TEXT("%s %s"), BlockWord(What), *Skill.Id.ToString()), FString::Printf(TEXT("%s at %.0f cm (%s wanted; the line from his eyes %s%s)"),
			*UBSCombatComponent::ResultText(Result), Player->GetDistanceTo(Aim), (bSolid && What != EBlock::NotPlayer) ? TEXT("refused") : TEXT("started"),
			bClear ? TEXT("is clear") : TEXT("meets "), bClear ? TEXT("") : *Seen));
	}
	Player->SetIsPlayer(true);
	if (What == EBlock::Ground)
	{
		PlaceTarget();
	}
	Picture(BlockWord(What));
}

void UBSCombatSight::UseRefused()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	if (!Combat || !Player || !Aim)
	{
		Say(false, TEXT("used behind the house"), TEXT("no hero or no target"));
		return;
	}
	Player->SetTarget(Aim);
	FBSSkillSpec Skill;
	Player->GetSkillInSlot(UseSlot, Skill);
	const EBSSkillResult Result = Combat->UsePlayerSkill(UseSlot);
	Say(Result == EBSSkillResult::NotInSight && !Player->IsCasting() && Player->GetGlobalCooldownLeft() <= 0.f, TEXT("used behind the house"),
		FString::Printf(TEXT("%s: %s, casting %d, the global pause %.2f s (refused, nothing begun wanted; the red line \"%s\" in the picture)"), *Skill.Name,
			*UBSCombatComponent::ResultText(Result), Player->IsCasting() ? 1 : 0, Player->GetGlobalCooldownLeft(), *UBSCombatComponent::ResultText(EBSSkillResult::NotInSight)));
	Picture(TEXT("refused_behind_the_house"));
}

void UBSCombatSight::UsePastTree()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	if (!Combat || !Player || !Aim)
	{
		Say(false, TEXT("used past the tree"), TEXT("no hero or no target"));
		return;
	}
	Aim->SetHealthForTest(Aim->GetMaxHealth());
	Player->SetTarget(Aim);
	FBSSkillSpec Skill;
	Player->GetSkillInSlot(UseSlot, Skill);
	Watched = Skill.Id;
	Hits = Shots = 0;
	FirstHitAt = -1.0;
	bWallOnShot = false;
	UsedAt = World->GetTimeSeconds();
	const EBSSkillResult Result = Combat->UsePlayerSkill(UseSlot);
	Say(Result == EBSSkillResult::Started, TEXT("used past the tree"), FString::Printf(TEXT("%s: %s"), *Skill.Name, *UBSCombatComponent::ResultText(Result)));
	Player->SetAutoAttack(false);
}

void UBSCombatSight::UseInFlight()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	if (!Combat || !Player || !Aim || !Hero)
	{
		Say(false, TEXT("in flight"), TEXT("no hero or no target"));
		return;
	}
	// Back where he stood (a charge moved him), every wait over.
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);
	PlaceTarget();
	Aim->SetHealthForTest(Aim->GetMaxHealth());
	Player->SetTarget(Aim);
	FBSSkillSpec Skill;
	Player->GetSkillInSlot(UseSlot, Skill);
	Watched = Skill.Id;
	Hits = Shots = 0;
	FirstHitAt = WallUpAt = -1.0;
	bWallOnShot = true;
	UsedAt = World->GetTimeSeconds();
	const EBSSkillResult Result = Combat->UsePlayerSkill(UseSlot);
	if (Result != EBSSkillResult::Started)
	{
		Say(false, TEXT("in flight"), FString::Printf(TEXT("%s in open air: %s"), *Skill.Name, *UBSCombatComponent::ResultText(Result)));
	}
	Player->SetAutoAttack(false);
}

void UBSCombatSight::UseCastThrough()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	if (!Combat || !Player || !Aim)
	{
		Say(false, TEXT("cast through"), TEXT("no hero or no target"));
		return;
	}
	Aim->SetHealthForTest(Aim->GetMaxHealth());
	Player->SetTarget(Aim);
	FBSSkillSpec Skill;
	Player->GetSkillInSlot(CastSlot, Skill);
	Watched = Skill.Id;
	Hits = Shots = 0;
	FirstHitAt = WallUpAt = -1.0;
	bWallOnShot = false;
	UsedAt = World->GetTimeSeconds();
	const EBSSkillResult Result = Combat->UsePlayerSkill(CastSlot);
	if (Result != EBSSkillResult::Started)
	{
		Say(false, TEXT("cast through"), FString::Printf(TEXT("%s in open air: %s"), *Skill.Name, *UBSCombatComponent::ResultText(Result)));
	}
	Player->SetAutoAttack(false);
}

void UBSCombatSight::PlainBehind()
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCombatComponent* Aim = Target.Get();
	if (!Player || !Aim)
	{
		Say(false, TEXT("plain attack behind the house"), TEXT("no hero or no target"));
		return;
	}
	Aim->SetHealthForTest(Aim->GetMaxHealth());
	Player->SetTarget(Aim);
	Watched = Asking[0].Id;
	Hits = Shots = 0;
	FirstHitAt = -1.0;
	bWallOnShot = false;
	UsedAt = World->GetTimeSeconds();
	Player->SetAutoAttack(true);
}

void UBSCombatSight::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Struck, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (!bOn || Source != GetPlayer() || Struck != Target.Get() || SkillId != Watched)
	{
		return;
	}
	++Hits;
	if (FirstHitAt < 0.0 && World.IsValid())
	{
		FirstHitAt = World->GetTimeSeconds();
	}
	if (Struck)
	{
		Struck->SetHealthForTest(Struck->GetMaxHealth());
	}
}

void UBSCombatSight::HandleShot(UBSCombatComponent* Source, UBSCombatComponent* Aimed, FName SkillId, AActor* Projectile)
{
	if (!bOn || Source != GetPlayer() || SkillId != Watched)
	{
		return;
	}
	++Shots;
	if (bWallOnShot && World.IsValid())
	{
		// The shot is on its way: a wall comes up between them now.
		bWallOnShot = false;
		Block(EBlock::Wall);
		WallUpAt = World->GetTimeSeconds();
	}
}

// ------------------------------------------------------------------------------------------------ the test command

void UBSCombatCheats::BSCombatSight(const FString& InClasses, const FString& Pictures, int32 QuitWhenDone)
{
	if ((Comb && Comb->IsOn()) || (CombKinds && CombKinds->IsOn()) || (Sight && Sight->IsOn()))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSight: NO, a comb or a sight test runs already"));
		return;
	}
	if (!Sight)
	{
		Sight = NewObject<UBSCombatSight>(this);
	}
	Sight->Start(GetWorld(), InClasses, Pictures, QuitWhenDone != 0);
}
