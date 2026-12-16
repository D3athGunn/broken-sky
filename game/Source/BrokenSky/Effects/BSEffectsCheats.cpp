#include "BSEffectsCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "BSEffectsSubsystem.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "UObject/UObjectIterator.h"

void UBSEffectsCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSEffectsCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSEffectsCheats>(Manager));
		}
	}));
}

UBSEffectsSubsystem* UBSEffectsCheats::GetEffects() const
{
	return UBSEffectsSubsystem::Get(this);
}

void UBSEffectsCheats::BSVfx(int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->SetEnabled(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfx: effects, holds and trembles %s"), On != 0 ? TEXT("on") : TEXT("OFF"));
	}
}

void UBSEffectsCheats::BSVfxStats(int32 Reset)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfx: %s"), *Effects->DescribeStats());
		if (Reset != 0)
		{
			Effects->ResetStats();
		}
	}
}

void UBSEffectsCheats::BSVfxParticles()
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(this, EGetWorldErrorMode::ReturnNull) : nullptr;
	int32 Components = 0;
	int32 Emitters = 0;
	int32 Particles = 0;
	for (TObjectIterator<UNiagaraComponent> It; It; ++It)
	{
		UNiagaraComponent* Component = *It;
		if (!IsValid(Component) || Component->GetWorld() != World || !Component->IsActive())
		{
			continue;
		}
		FNiagaraSystemInstanceControllerPtr Controller = Component->GetSystemInstanceController();
		FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
		if (!Instance)
		{
			continue;
		}
		// A console command can run while the system's own tick is still at work on a worker thread: wait for that
		// tick to end before the emitters are read (the judge's read, 11 Dec 2026). Every emitter of the game is
		// simulated on the CPU (Tools/VFX/niagara_fx.py sets no GPU target), so the counts are exact, not a readback.
		Instance->WaitForConcurrentTickAndFinalize();
		// Finishing that tick can end the system (its last particle gone): then it no longer plays and is not counted.
		// The controller held here keeps the instance alive while it is read.
		if (!Component->IsActive() || Instance->IsComplete())
		{
			continue;
		}
		++Components;
		for (const FNiagaraEmitterInstanceRef& Emitter : Instance->GetEmitters())
		{
			if (Emitter->IsComplete())
			{
				continue;
			}
			++Emitters;
			Particles += Emitter->GetNumParticles();
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxParticles: %d Niagara components playing, %d emitters running, %d particles"), Components, Emitters, Particles);
}

void UBSEffectsCheats::BSVfxLog(int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->SetLogEvents(On != 0);
	}
}

void UBSEffectsCheats::BSVfxPlay(FName Row, const FString& Moment, float Forward, float Seconds, FName Tint)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	EBSFxMoment Which = EBSFxMoment::Impact;
	if (!Effects || !Player || !Player->GetOwner())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxPlay: no effects or no hero in this level"));
		return;
	}
	if (!FBSEffectsData::ParseMoment(Moment, Which))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxPlay: '%s' is no moment (cast, swing, release, travel, impact, tell, rush, begin, ground)"), *Moment);
		return;
	}
	if (!Effects->GetData().Find(Row))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxPlay: no row '%s' in effects.json"), *Row.ToString());
		return;
	}
	UBSCombatComponent* Target = Player->GetTarget();
	const FVector Place = Player->GetUnitLocation() + Player->GetOwner()->GetActorForwardVector() * Forward;
	if (!Tint.IsNone() && !Effects->HasNiagaraTint(Effects->GetData().Find(Row), Which, Tint))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxPlay: %s of %s has nothing made in %s (effects_niagara.json, \"tint\")"), *Moment, *Row.ToString(), *Tint.ToString());
		return;
	}
	const bool bPlayed = Effects->PlayMoment(Row, Which, Player, Target, Target ? nullptr : &Place, Seconds, 1.f, Tint);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxPlay: %s of %s%s %s"), *Moment, *Row.ToString(), Tint.IsNone() ? TEXT("") : *(TEXT(" in ") + Tint.ToString()),
		bPlayed ? TEXT("plays") : TEXT("did NOT play (the row has no such part, or effects are off)"));
}

void UBSEffectsCheats::BSVfxAt(FName Row, float Forward, float Right, float Up, float Strength)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const AActor* Hero = Player ? Player->GetOwner() : nullptr;
	if (!Effects || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxAt: no effects or no hero in this level"));
		return;
	}
	if (!Effects->GetData().Find(Row))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxAt: no row '%s' in effects.json"), *Row.ToString());
		return;
	}
	const FVector Place = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Right + FVector(0.f, 0.f, Up);
	const bool bPlayed = Effects->PlayAt(Row, Place, Strength);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxAt: %s %s at %s, %.2f times its size"), *Row.ToString(), bPlayed ? TEXT("plays") : TEXT("did NOT play"), *Place.ToCompactString(), Strength);
}

void UBSEffectsCheats::BSVfxWater(FName Kind, float Strength, float Forward)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (!Effects || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxWater: no effects or no hero in this level"));
		return;
	}
	// As swimming reports it: on the surface. Here the surface is taken to be at his feet.
	const FVector Place = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 3.f);
	Effects->PlayWater(Kind, Place, Strength);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxWater: %s of strength %.2f at %s"), *Kind.ToString(), Strength, *Place.ToCompactString());
}

void UBSEffectsCheats::BSVfxCritChance(float Share)
{
	GetMutableDefault<UBSCombatSettings>()->CritChance = FMath::Clamp(Share, 0.f, 1.f);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCritChance: a hero's blow is critical %.0f%% of the time until the game ends"), FMath::Clamp(Share, 0.f, 1.f) * 100.f);
}

void UBSEffectsCheats::BSVfxCrowd(FName Row, const FString& Moment, int32 Count, float Radius)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	EBSFxMoment Which = EBSFxMoment::Impact;
	if (!Effects || !Player || !FBSEffectsData::ParseMoment(Moment, Which) || !Effects->GetData().Find(Row))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxCrowd: no effects, no hero, no such moment or no such row"));
		return;
	}
	int32 Played = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Rings of twelve, each ring farther out: the far ones are the ones the cap lets go.
		const float Angle = Index * 0.5236f + (Index / 12) * 0.2f;
		const float Distance = Radius * (0.35f + 0.65f * static_cast<float>(Index / 12 + 1) / static_cast<float>(FMath::Max(Count / 12, 1)));
		const FVector Place = Player->GetUnitLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Distance;
		Played += Effects->PlayMoment(Row, Which, nullptr, nullptr, &Place, 1.5f) ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCrowd: %d of %d %s of %s begun | %s"), Played, Count, *Moment, *Row.ToString(), *Effects->DescribeStats());
}

void UBSEffectsCheats::BSVfxShake(const FString& Level)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->ShakeCamera(FBSEffectsData::ParseShake(Level));
	}
}

void UBSEffectsCheats::BSVfxHold(float Milliseconds)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Effects || !Player)
	{
		return;
	}
	Effects->HoldUnit(Player, Milliseconds / 1000.f);
	if (UBSCombatComponent* Target = Player->GetTarget())
	{
		Effects->HoldUnit(Target, Milliseconds / 1000.f, (Target->GetUnitLocation() - Player->GetUnitLocation()).GetSafeNormal2D());
	}
}

void UBSEffectsCheats::BSVfxShakeOn(int32 On)
{
	UBSEffectsSubsystem::SetCameraShakeOn(On != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfx: the camera's tremble is %s for this player"), UBSEffectsSubsystem::IsCameraShakeOn() ? TEXT("on") : TEXT("off"));
}

void UBSEffectsCheats::BSVfxHoldOn(int32 On)
{
	UBSEffectsSubsystem::SetHitHoldOn(On != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfx: the hold of a blow is %s for this player"), UBSEffectsSubsystem::IsHitHoldOn() ? TEXT("on") : TEXT("off"));
}

void UBSEffectsCheats::BSVfxGear()
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (Effects && Combat)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGear: %s"), *Effects->DescribeGear(Combat->GetPlayerCombat()));
	}
}

void UBSEffectsCheats::BSVfxNiagara(int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		if (On >= 0)
		{
			Effects->SetNiagara(On != 0);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxNiagara: %s"), *Effects->DescribeNiagara());
	}
}

void UBSEffectsCheats::BSVfxCasters(int32 Count, float Seconds, float Cycle, FName Only)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		const int32 Casters = Effects->StartCasters(Count, Seconds, Cycle, Only);
		if (Casters < Count)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSVfxCasters: NO, only %d of %d casters (too few units near the player, or no skill row of the palette asked for)"), Casters, Count);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCasters: %d casters for %.0f s, a cast each %.1f s, %s | %s"), Casters, Seconds, Cycle,
				Only.IsNone() ? TEXT("every class's skills") : *FString::Printf(TEXT("only the skills of %s"), *Only.ToString()), *Effects->DescribeNiagara());
		}
	}
}

void UBSEffectsCheats::BSVfxReload()
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->Reload();
	}
}

void UBSEffectsCheats::BSVfxSheet()
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/vfx_sheet.png"));
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxSheet: %s %s"), Effects->GetAtlas().WritePng(Path) ? TEXT("wrote") : TEXT("could NOT write"), *Path);
	}
}

void UBSEffectsCheats::BSVfxWorld(int32 Reset)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxWorld: %s"), *Effects->DescribeWorld());
		if (Reset != 0)
		{
			Effects->ResetWorldStats();
		}
	}
}

void UBSEffectsCheats::BSVfxWorldExpect(const FString& Counter, int32 Least, int32 Most)
{
	const UBSEffectsSubsystem* Effects = GetEffects();
	if (!Effects)
	{
		return;
	}
	const int32 Number = Effects->WorldCount(Counter);
	const bool bYes = Number >= Least && (Most < 0 || Number <= Most);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxWorldExpect %s: %d, wanted %s: %s"), *Counter, Number,
		Most < 0 ? *FString::Printf(TEXT("at least %d"), Least) : Least == Most ? *FString::Printf(TEXT("%d"), Least) : *FString::Printf(TEXT("%d to %d"), Least, Most),
		Number < 0 ? TEXT("NO (no such counter)") : bYes ? TEXT("yes") : TEXT("NO"));
}

void UBSEffectsCheats::BSVfxBurst(FName Row, float Forward, float Right, float Up, float Strength)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (!Effects || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxBurst: no effects or no hero in this level"));
		return;
	}
	const FVector Place = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Right
		+ FVector(0.f, 0.f, Up - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const int32 Made = Effects->WorldBurst(Row, Place, Hero->GetActorForwardVector(), Strength, true);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxBurst: %s at %s, %.2f times its size: %d pieces%s"), *Row.ToString(), *Place.ToCompactString(), Strength, Made,
		Made > 0 ? TEXT("") : TEXT(" (no such row, or it has no impact part)"));
}

void UBSEffectsCheats::BSVfxWorldSame(const FString& First, const FString& Second, int32 Least)
{
	const UBSEffectsSubsystem* Effects = GetEffects();
	if (!Effects)
	{
		return;
	}
	const int32 A = Effects->WorldCount(First);
	const int32 B = Effects->WorldCount(Second);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxWorldSame %s and %s: %d and %d, wanted the same and at least %d: %s"), *First, *Second, A, B, Least,
		(A < 0 || B < 0) ? TEXT("NO (no such counter)") : (A == B && A >= Least) ? TEXT("yes") : TEXT("NO"));
}

void UBSEffectsCheats::BSVfxGround()
{
	const UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (Effects)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGround: %s"), *Effects->DescribeGround(Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr));
	}
}

void UBSEffectsCheats::BSVfxGroundMode()
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGroundMode: %s"), *Effects->DescribeGroundPictures());
	}
}

void UBSEffectsCheats::BSVfxGroundProbe(int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		if (On >= 0)
		{
			if (On == 0)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGroundProbe: %s"), *Effects->DescribeGroundProbe());
			}
			Effects->SetGroundProbe(On != 0);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGroundProbe: %s"), *Effects->DescribeGroundProbe());
	}
}

void UBSEffectsCheats::BSVfxGroundExpect(int32 AtLeast, float AfterMost, float WallMost)
{
	const UBSEffectsSubsystem* Effects = GetEffects();
	if (!Effects)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxGroundExpect %d %.1f: NO (no effects in this level)"), AtLeast, AfterMost);
		return;
	}
	int32 Count = 0;
	float Before = 0.f;
	float After = 0.f;
	float Worst = 0.f;
	float WorstWall = 0.f;
	Effects->GetGroundProbe(Count, Before, After, Worst, WorstWall);
	// Two limits: the ground may hide next to nothing of any picture, and the rule "not up a wall" may leave no more
	// than WallMost of one off steep faces, so that a ring stays readable where the ground is broken.
	const bool bYes = Count >= AtLeast && Worst * 100.f <= AfterMost && WorstWall * 100.f <= WallMost;
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGroundExpect %d %.1f %.1f: yes (%s)"), AtLeast, AfterMost, WallMost, *Effects->DescribeGroundProbe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxGroundExpect %d %.1f %.1f: NO (%s)"), AtLeast, AfterMost, WallMost, *Effects->DescribeGroundProbe());
	}
}

void UBSEffectsCheats::BSVfxGroundWalk(float Reach, int32 Count)
{
	const UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const AActor* Hero = Player ? Player->GetOwner() : nullptr;
	if (!Effects || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxGroundWalk %.0f %d: NO (no effects or no hero in this level)"), Reach, Count);
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxGroundWalk %.0f %d: %s"), Reach, Count, *Effects->TimeGroundWalk(Hero->GetActorLocation(), Reach, Count));
}

void UBSEffectsCheats::BSVfxRowsOff(const FString& Prefix)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->SetRowsOff(Prefix.IsEmpty() || Prefix == TEXT("none") ? FString() : Prefix);
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxRowsOff: %s"), Effects->GetRowsOff().IsEmpty() ? TEXT("every row plays") : *FString::Printf(TEXT("rows that begin with %s are not played"), *Effects->GetRowsOff()));
	}
}

void UBSEffectsCheats::BSVfxCircle(FName Row, float Radius, float Seconds, float Forward, int32 Own)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (!Effects || !Player || !Player->GetOwner())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSVfxCircle: no effects or no hero in this level"));
		return;
	}
	const FVector Place = Player->GetUnitLocation() + Player->GetOwner()->GetActorForwardVector() * Forward;
	const bool bPlayed = Effects->PlayGroundCircle(Own != 0 ? Player : nullptr, Row, Place, Radius, Seconds);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCircle: the circle of %s, %.0f cm for %.1f s, %s"), *Row.ToString(), Radius, Seconds,
		bPlayed ? TEXT("plays") : TEXT("did NOT play (no such row, or it has no ground part, or effects are off)"));
}

void UBSEffectsCheats::BSVfxPlaces()
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxPlaces: %s"), *Effects->DescribeStands());
	}
}

void UBSEffectsCheats::BSVfxPlace(FName Id, int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		const int32 Changed = Effects->SwitchStand(Id, On);
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxPlace: %d place(s) %s"), Changed, On > 0 ? TEXT("switched on by hand") : On == 0 ? TEXT("switched off by hand") : TEXT("given back to the world's state"));
	}
}

void UBSEffectsCheats::BSVfxStand(FName Row, float Forward, float Right, float Up, float Far, float Strength)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (!Effects || !Hero)
	{
		return;
	}
	const FVector Place = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Right
		+ FVector(0.f, 0.f, Up - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const bool bMade = Effects->AddStand(FName(*FString::Printf(TEXT("test_%s"), *Row.ToString())), Row, Place, Hero->GetActorRotation().Yaw, Far, Strength);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxStand: %s at %s, seen from %.0f m: %s"), *Row.ToString(), *Place.ToCompactString(), Far / 100.f, bMade ? TEXT("stands") : TEXT("NO such row"));
}

void UBSEffectsCheats::BSVfxStandClear()
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		// Taken away first, then said: a log line that is not written must not skip the cleanup.
		const int32 Cleared = Effects->ClearTestStands();
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxStandClear: %d places of the tests' own taken away"), Cleared);
	}
}

void UBSEffectsCheats::BSVfxRiders(int32 Count, float Radius, int32 Mixed)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	if (!Effects)
	{
		return;
	}
	if (Count <= 0)
	{
		Effects->EndCrowd();
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxRiders 0: the test's crowd is sent away"));
		return;
	}
	// The stable's six in turn: hooves, claws and pads all in the crowd.
	static const TArray<FName> Six = { TEXT("RidingHorse"), TEXT("WhiteStag"), TEXT("WarBoar"), TEXT("Wyrmling"), TEXT("DuskLizard"), TEXT("RiftStrider") };
	static const TArray<FName> Horses = { TEXT("RidingHorse") };
	const int32 Came = Effects->StartCrowd(Count, Radius, Mixed != 0 ? Six : Horses);
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxRiders %d %.0f %d: %d heroes came, in rings 6 to %.0f m round the player, to ride round him"), Count, Radius, Mixed, Came, Radius / 100.f);
}

void UBSEffectsCheats::BSVfxProbe(FName Mesh, float Cell)
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxProbe: %s"), *Effects->ProbeMesh(Mesh, FMath::Max(Cell, 5.f)));
	}
}

void UBSEffectsCheats::BSVfxLife()
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLife: %s"), *Effects->DescribeLife());
	}
}

void UBSEffectsCheats::BSVfxLifeOn(int32 On)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		Effects->SetLifeOn(On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeOn %d: small life is %s"), On, On != 0 ? TEXT("on") : TEXT("off, and every piece of it is gone"));
	}
}

void UBSEffectsCheats::BSVfxLifeWhere(int32 Count)
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeWhere: %s"), *Effects->DescribeLifeWhere(FMath::Clamp(Count, 1, 64)));
	}
}

void UBSEffectsCheats::BSVfxLifeProbe(const FString& Label, int32 Count)
{
	if (const UBSEffectsSubsystem* Effects = GetEffects())
	{
		// One line per piece: a test's reader pairs them with the picture of the same label.
		TArray<FString> Lines;
		Effects->ProbeLife(Label, FMath::Clamp(Count, 1, 200)).ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeProbe %s"), *Line);
		}
	}
}

void UBSEffectsCheats::BSVfxLifeDebug(const FString& What, float Value)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeDebug %s %g: %s"), *What, Value, *Effects->SetLifeDebug(What, Value));
	}
}

void UBSEffectsCheats::BSVfxLifeStandIn(const FString& Mesh, float Forward, float Right, float Top, float HalfWidth)
{
	UBSEffectsSubsystem* Effects = GetEffects();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const ACharacter* Hero = Player ? Cast<ACharacter>(Player->GetOwner()) : nullptr;
	if (!Effects || !Hero || Mesh.IsEmpty())
	{
		return;
	}
	const FVector Foot = Hero->GetActorLocation() + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Right
		- FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeStandIn: %s"), *Effects->AddMeshStandIn(Mesh, Foot, Top, HalfWidth));
}

void UBSEffectsCheats::BSVfxLifeFindersOf(const FString& Map)
{
	if (UBSEffectsSubsystem* Effects = GetEffects())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxLifeFindersOf %s: %s"), *Map, *Effects->ReadFindersOf(Map));
	}
}
