#include "BSCombatBot.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSPlayerKeys.h"
#include "GameFramework/PlayerController.h"
#include "BrokenSky.h"
#include "HAL/PlatformMisc.h"

void FBSCombatBot::Start(UBSCombatSubsystem& Combat, FName InKind, int32 InGoal)
{
	*this = FBSCombatBot();
	bOn = InGoal > 0;
	Kind = InKind;
	Goal = InGoal;
	KillsAtStart = Combat.GetPlayerKills();
	const UBSCombatComponent* Player = Combat.GetPlayerCombat();
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatBot: %s is to kill %d of %s, fighting as a player would"), Player ? *UBSCombatSubsystem::Describe(Player) : TEXT("nobody"), Goal, *Kind.ToString());
}

void FBSCombatBot::Stop(UBSCombatSubsystem& Combat, const UBSCombatComponent* Player, bool bDied)
{
	bOn = false;
	QuitLeft = bQuitWhenDone ? 2.f : -1.f;
	const int32 Kills = Combat.GetPlayerKills() - KillsAtStart;
	const FString Told = FString::Printf(TEXT("%d of %d kills in %.0f s (%d rests, begun under %.0f%% health, %.0f s in all); lowest health %.0f%%; moved out of a rush, an ember, a sweep or a ring %d times; %s"),
		Kills, Goal, Elapsed, Rests, RestShare * 100.f, RestSeconds, LowestShare * 100.f, Dodges, Player ? *UBSCombatSubsystem::Describe(Player) : TEXT(""));
	if (bDied && bMayDie)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatBot: the hero died, as this test means him to. %s"), *Told);
	}
	else if (bMayDie)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatBot: the hero lived, and this test means him to die. %s"), *Told);
	}
	else if (bDied)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatBot: the hero died. %s"), *Told);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatBot: done. %s"), *Told);
	}
}

void FBSBotSeries::Tick(UBSCombatSubsystem& Combat, float DeltaSeconds)
{
	if (!bOn || Combat.IsBotOn())
	{
		return;
	}
	WaitLeft -= DeltaSeconds;
	if (WaitLeft > 0.f)
	{
		return;
	}
	UBSCombatComponent* Player = Combat.GetPlayerCombat();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	UWorld* World = Combat.GetWorld();
	if (!Hero || !World)
	{
		return;
	}
	// How the class before fared.
	if (Index >= 0 && Classes.IsValidIndex(Index))
	{
		if (Player->IsDead() || Combat.GetPlayerKills() - KillsAtStart < Goal)
		{
			Died += (Died.IsEmpty() ? TEXT("") : TEXT(", ")) + Classes[Index].ToString();
		}
		else
		{
			++Done;
		}
	}
	if (Player->IsDead())
	{
		Combat.ReleasePlayer();
	}
	++Index;
	if (!Classes.IsValidIndex(Index))
	{
		bOn = false;
		if (Died.IsEmpty())
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSeries: done. %d of %d classes killed %d of %s at level %d and none died"), Done, Classes.Num(), Goal, *Kind.ToString(), Level);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSCombatSeries: done. %d of %d classes killed %d of %s at level %d; not these: %s"), Done, Classes.Num(), Goal, *Kind.ToString(), Level, *Died);
		}
		if (bQuitWhenDone)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	// The zone's camps anew, the hero at the place, of the class and the level, whole.
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(&Combat))
	{
		Creatures->ClearAll();
		Creatures->StartDesignCamps();
	}
	FVector Ground(Start.X, Start.Y, Hero->GetActorLocation().Z);
	FHitResult Hit;
	const FCollisionQueryParams Params(TEXT("BSCombatSeries"), false, Hero);
	if (World->LineTraceSingleByObjectType(Hit, FVector(Start.X, Start.Y, 100000.0), FVector(Start.X, Start.Y, -100000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Ground = Hit.ImpactPoint;
	}
	Hero->SetActorLocation(Ground + FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight() + 3.0), false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetupHero(Classes[Index], Level, Player->GetUnitName());
	Cast<IBSHeroPawn>(Hero)->EditIdentity().ClassId = Player->GetClassId();
	Player->SetLevel(Level);
	Player->RestoreState(0, 1.f);   // no experience from the class before: he stays at this level for some kills
	Player->ClearTarget();
	KillsAtStart = Combat.GetPlayerKills();
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatSeries: %d of %d, %s at x=%.0f y=%.0f"), Index + 1, Classes.Num(), *UBSCombatSubsystem::Describe(Player), Ground.X, Ground.Y);
	Combat.StartBot(Kind, Goal, false, RestShare, false, 420.f, 6.f);
	WaitLeft = 3.f;
}

void FBSCombatBot::Tick(UBSCombatSubsystem& Combat, float DeltaSeconds)
{
	UBSCombatComponent* Player = Combat.GetPlayerCombat();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	IBSPlayerKeys* Keys = Hero ? Cast<IBSPlayerKeys>(Hero->GetController()) : nullptr;
	if (QuitLeft > 0.f)
	{
		QuitLeft -= DeltaSeconds;
		if (QuitLeft <= 0.f)
		{
			FPlatformMisc::RequestExit(false);
		}
	}
	if (!bOn || !Hero || !Keys)
	{
		return;
	}
	// A moment for the camps' bodies to be made before he looks for one.
	if (StartWait > 0.f)
	{
		StartWait -= DeltaSeconds;
		return;
	}
	Elapsed += DeltaSeconds;
	LowestShare = FMath::Min(LowestShare, Player->GetHealthShare());
	if (Player->IsDead())
	{
		Stop(Combat, Player, true);
		return;
	}
	if (Combat.GetPlayerKills() - KillsAtStart >= Goal)
	{
		Stop(Combat, Player, false);
		return;
	}
	if (TimeLimit > 0.f && Elapsed > TimeLimit)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatBot: given up after %.0f s with %d of %d kills"), Elapsed, Combat.GetPlayerKills() - KillsAtStart, Goal);
		Stop(Combat, Player, false);
		return;
	}
	if (bResting)
	{
		RestSeconds += DeltaSeconds;
	}
	// A person's hands: a decision ten times a second.
	ThinkLeft -= DeltaSeconds;
	DodgeLeft -= DeltaSeconds;
	if (ThinkLeft > 0.f)
	{
		return;
	}
	ThinkLeft = 0.1f;

	// Whatever is at the hero already comes first; else the target it has; else the nearest of the kind.
	TArray<UBSCombatComponent*> Near;
	Combat.GetHostilesNear(Player, 2000.f, Near);
	UBSCombatComponent* Target = Player->GetTarget();
	if (Target && (Target->IsDead() || Target->IsEvading()))
	{
		Target = nullptr;
	}
	// Whatever bites him comes first; one that only waits its turn a few steps off is left until those are down.
	auto IsAtHim = [Player](const UBSCombatComponent* Unit)
	{
		const IBSCombatBrain* Beast = Cast<IBSCombatBrain>(Unit->GetOwner());
		return Unit->GetTarget() == Player && !(Beast && Beast->IsWaiting());
	};
	if (!Target || !IsAtHim(Target))
	{
		UBSCombatComponent* const* Biting = Near.FindByPredicate(IsAtHim);
		UBSCombatComponent* const* Waiting = Near.FindByPredicate([Player](const UBSCombatComponent* Unit) { return Unit->GetTarget() == Player; });
		Target = Biting ? *Biting : (!Target && Waiting) ? *Waiting : Target;
	}

	// What a creature near him shows or does (a rush, an ember, a tail's sweep, a stamp, a flare): he goes the way the
	// creature itself says is out of it, and keeps going until it says he is clear.
	// His ground is where he stood when the first of them came at him.
	const bool bAtHim = Near.ContainsByPredicate([Player](const UBSCombatComponent* Unit) { return Unit->GetTarget() == Player; });
	const FVector Here = Player->GetUnitLocation();
	if (bAtHim && !bHasAnchor)
	{
		Anchor = Here;
	}
	bHasAnchor = bAtHim;
	const FVector Back = bHasAnchor ? (Anchor - Here).GetSafeNormal2D() : FVector::ZeroVector;
	const float Strayed = bHasAnchor ? static_cast<float>(FVector::Dist2D(Anchor, Here)) : 0.f;
	for (UBSCombatComponent* Unit : Near)
	{
		const IBSCombatBrain* Beast = Cast<IBSCombatBrain>(Unit->GetOwner());
		FVector Way;
		bool bEitherSide = false;
		if (!Beast || !Beast->GetDodge(Player, Way, &bEitherSide))
		{
			continue;
		}
		if (DodgeLeft > 0.f)
		{
			// Already on his way out: the same side until he is out (a side chosen anew each moment is no side at all).
			if (FVector::DotProduct(Way, DodgeWay) < 0.0 && bEitherSide)
			{
				Way = -Way;
			}
		}
		else if (bEitherSide && Strayed > 100.f && FVector::DotProduct(Way, Back) < -0.3)
		{
			// Out of a line either side will do: he takes the one that leads back towards his ground.
			Way = -Way;
		}
		DodgeWay = Way;
		if (DodgeLeft <= 0.f)
		{
			++Dodges;
		}
		DodgeLeft = 0.3f;
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(Way.Rotation().Yaw));
		Keys->BSDrive(1.f, 0.f, 0.f, 0.15f);
		return;
	}
	// Carried too far from his ground: back to it before anything else (whatever fights him comes along).
	if (bHasAnchor && DodgeLeft <= 0.f && Strayed > AnchorLeash && !Player->IsCasting() && !Player->IsDashing())
	{
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>(Back.Rotation().Yaw));
		Keys->BSDrive(1.f, 0.f, 0.f, 0.15f);
		return;
	}
	if (DodgeLeft > 0.f)
	{
		return;
	}

	// Between fights (nothing is at him and he has no living target): he stands until his health is back.
	if (!Target && Player->GetHealthShare() < (bResting ? RestToShare : RestShare))
	{
		if (!bResting)
		{
			bResting = true;
			++Rests;
			Player->ClearTarget();
			Player->SetAutoAttack(false);
		}
		return;
	}
	bResting = false;

	if (!Target)
	{
		const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(&Combat);
		ABSCreature* Next = Creatures ? Creatures->FindNearestOfKind(Kind, Player->GetUnitLocation(), 15000.f) : nullptr;
		Target = Next ? Next->GetCombat() : nullptr;
		if (!Target)
		{
			return;   // none within 150 m: it waits for one to come back
		}
	}
	if (Player->GetTarget() != Target)
	{
		Player->SetTarget(Target);
		Player->SetAutoAttack(true);
	}

	// Face it. What is ready, from the last slot down: a heal, a ward or a circle of calm only when hurt, a leap
	// back only from something at arm's length, a ring only with something inside it.
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(static_cast<float>((Target->GetUnitLocation() - Player->GetUnitLocation()).Rotation().Yaw));
	const float Distance = Player->GetDistanceTo(Target);
	if (Player->IsCasting() || Player->IsDashing())
	{
		return;
	}
	// From his race's ability (slot 7) and the tree's two (5 and 6, task skills-001) down to the first.
	const bool bHeld = Player->IsRooted() || Player->GetSpeedShare() < 1.f;
	for (int32 Slot = FMath::Max(6, UBSCombatSettings::Get()->RacialSlot); Slot >= 1; --Slot)
	{
		FBSSkillSpec Skill;
		if (!Player->GetSkillInSlot(Slot, Skill) || !Skill.bBuilt)
		{
			continue;
		}
		const bool bMends = (Skill.HealMax > 0.f && Skill.DamageMax <= 0.f) || Skill.Absorb > 0.f || Skill.HealPerSecond > 0.f || Skill.DamageTakenMultiplier > 0.f
			|| Skill.HealShareOfMax > 0.f || Skill.AbsorbShareOfMax > 0.f;
		if (bMends && Player->GetHealthShare() >= HealShare && !(Skill.bFreesHolds && bHeld))
		{
			continue;
		}
		// A move forward (Rune Step, Long Stride) would carry him past what he fights: only out of a hold.
		if ((Skill.MoveDistance < 0.f && Distance > 300.f) || (Skill.MoveDistance > 0.f && !(Skill.bFreesHolds && bHeld))
			|| (Skill.Target == EBSSkillTarget::SelfArea && Skill.DamageMax > 0.f && Distance > Skill.Radius * 0.8f)
			|| ((Skill.Target == EBSSkillTarget::Cone || Skill.Target == EBSSkillTarget::Line) && Distance > Skill.Range))
		{
			continue;
		}
		if (Player->CanUseSkill(Slot) == EBSSkillResult::Started)
		{
			Player->UseSkill(Slot);
			return;
		}
	}

	// Nothing to use from here: into the first skill's range (a bow from most of its range, a blade from arm's length).
	FBSSkillSpec First;
	const float Range = Player->GetSkillInSlot(1, First) ? First.Range : 200.f;
	const float Want = Range > 600.f ? Range * 0.8f : FMath::Min(Range * 0.7f, 170.f);
	// Nearer, too, while something solid hides it: his ranged skills ask for a clear line (22 Nov 2026).
	if (Distance > Want || Player->CanUseSkill(1) == EBSSkillResult::NotInSight)
	{
		Keys->BSDrive(1.f, 0.f, 0.f, 0.15f);
	}
}
