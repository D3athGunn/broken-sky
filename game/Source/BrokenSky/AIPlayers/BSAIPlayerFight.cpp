// The AI players of the player's party fight beside him (combat piece D, 21 Nov 2026).
//
// An AI player who joins the player's party becomes a unit of combat: his body gets the same combat component the
// player's hero has (UBSCombatSubsystem::MakeHeroUnit), of his own class and level, so his four skills go by the
// same rules, and whatever listens to combat (effects, sound, floating numbers, the frames) hears him as it hears
// the player. Everybody else stays as he was: a body with no combat component, no cost in a fight.
//
// What a member does, in a sentence each:
//   - He follows the player as before until there is something to fight.
//   - He fights what the player fights (the player's target, once the player has struck it, casts at it or it
//     fights); with no such target, what fights him, else what fights the player, else whatever fights the party.
//   - He uses what is ready from slot 4 down, each for what it is for: a guard when he is low or to draw a
//     creature off another, a heal on whoever of the party is lowest, a ward on one who is bitten, a leap back
//     from something at arm's length, a ring with something in it, the rest at his target; and he steps out of
//     what a creature shows (ABSCreature::GetDodge), as the test's player does.
//   - He can die, lies where he fell, and stands again beside the player when the fight is over.
//
// On a server the same code plays for each real players' party that an AI player fills: "the player" is then that party's
// leader, and the player's places hold his values (BSAIPlayerPartyOnline.cpp, FHeroPartyScope).
//
// The creatures' side (whom a creature fights, each hero's own turn) is in BSCreature.cpp, "whom it fights".

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCombatBrain.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSInventoryComponent.h"
#include "BSItemSubsystem.h"
#include "Gear/BSWornComponent.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformTime.h"

namespace
{
	FVector2D FightFlat(const FVector& V)
	{
		return FVector2D(V.X, V.Y);
	}

	float FightYawOf(const FVector2D& Dir)
	{
		return FMath::RadiansToDegrees(static_cast<float>(FMath::Atan2(Dir.Y, Dir.X)));
	}

	bool IsHealSkill(const FBSSkillSpec& Skill)
	{
		return Skill.HealMax > 0.f && Skill.DamageMax <= 0.f;
	}

	/** True if the unit knows a skill that mends another: a heal or a ward. */
	bool CanMend(const UBSCombatComponent* Unit)
	{
		for (int32 Slot = 1; Slot <= 6; ++Slot)
		{
			FBSSkillSpec Skill;
			if (Unit->GetSkillInSlot(Slot, Skill) && Skill.bBuilt && Unit->IsSkillKnown(Skill.Id) && IsHealSkill(Skill))
			{
				return true;
			}
		}
		return false;
	}
}

// ------------------------------------------------------------------------------------------------ units

void UBSAIPlayerSubsystem::GetPartyUnits(TArray<UBSCombatComponent*>& OutUnits) const
{
	OutUnits.Reset();
	if (UBSCombatComponent* Player = PartyLeaderUnit())
	{
		OutUnits.Add(Player);
	}
	if (HeroParties.IsValidIndex(HeroPartyIn))
	{
		// On a server the party may have more players than its leader: they are fought for and mended as he is.
		for (const TWeakObjectPtr<APawn>& Hero : HeroParties[HeroPartyIn].Heroes)
		{
			if (UBSCombatComponent* Unit = UBSCombatSubsystem::GetCombatOf(Hero.Get()))
			{
				OutUnits.AddUnique(Unit);
			}
		}
	}
	for (int32 Id : PlayerParty.Members)
	{
		if (Players.IsValidIndex(Id) && Players[Id].Unit.IsValid())
		{
			OutUnits.Add(Players[Id].Unit.Get());
		}
	}
}

UBSCombatComponent* UBSAIPlayerSubsystem::EnsureMemberUnit(FBSAIPlayer& P)
{
	if (P.Unit.IsValid())
	{
		return P.Unit.Get();
	}
	ABSHeroCharacter* Hero = P.Hero.Get();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = PartyLeaderUnit();
	if (!Hero || !Combat || !Player || !P.bInPlayerParty)
	{
		return nullptr;
	}
	const int32 Level = P.FightLevel > 0 ? P.FightLevel : FMath::Max(P.Entry.Identity.Level, 1);
	UBSCombatComponent* Unit = Combat->MakeHeroUnit(Hero, P.Entry.Identity.ClassId, Level, P.Entry.Identity.Name);
	if (!Unit)
	{
		return nullptr;
	}
	Hero->Identity.Level = Unit->GetLevel();
	// The weapon in his hand counts as a player's does (weapons-001: by the same rules as players): its own power (weapons-002) and
	// its own stats (the Dawnsun Staff's healing). He joins a party long after he was armed (UBSWornComponent::ArmAsCrowd).
	const UBSWornComponent* Worn = Hero->FindComponentByClass<UBSWornComponent>();
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
	if (const FBSItemSpec* Weapon = (Worn && Items && !Worn->GetCrowdWeapon().IsNone()) ? Items->FindItem(Worn->GetCrowdWeapon()) : nullptr)
	{
		FBSGearTotals Totals;
		for (const FBSItemStat& Stat : Weapon->Stats)
		{
			Totals.Stats[static_cast<int32>(Stat.Stat)] += Stat.Value;
		}
		// His shield's stats too (shields-001), as a player's worn shield counts.
		if (const FBSItemSpec* Shield = !Worn->GetCrowdShield().IsNone() ? Items->FindItem(Worn->GetCrowdShield()) : nullptr)
		{
			for (const FBSItemStat& Stat : Shield->Stats)
			{
				Totals.Stats[static_cast<int32>(Stat.Stat)] += Stat.Value;
			}
		}
		Unit->SetGearPower(UBSInventoryComponent::WeaponPowerOf(Weapon));
		Unit->SetGearBonus(UBSInventoryComponent::BonusOf(Totals));
	}
	Unit->SetCreditTo(Player);
	if (P.bFallen)
	{
		// He comes back into the world on his feet (his body went while he lay).
		P.bFallen = false;
		P.HealthShare = Settings->MemberReviveShare;
		++P.FightRises;
	}
	Unit->RestoreState(0, FMath::Clamp(P.HealthShare, 0.01f, 1.f));
	P.Unit = Unit;
	P.FightFoe = nullptr;
	P.FightFriend = nullptr;
	P.bFighting = false;
	if (Settings->bFightLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("AI fight: %s of the player's party is a unit of combat: %s"), *P.Entry.Identity.Name, *UBSCombatSubsystem::Describe(Unit));
	}
	return Unit;
}

void UBSAIPlayerSubsystem::DropMemberUnit(FBSAIPlayer& P)
{
	if (UBSCombatComponent* Unit = P.Unit.Get())
	{
		if (Unit->IsDead())
		{
			Unit->Revive(FVector::ZeroVector, 1.f);   // he walks off on his feet
		}
		UBSCombatSubsystem::GiveUpUnit(*Unit);
	}
	P.Unit = nullptr;
	P.FightFoe = nullptr;
	P.FightFriend = nullptr;
	P.bFighting = false;
	P.bFallen = false;
	P.HealthShare = 1.f;
	P.FightLevel = 0;
}

bool UBSAIPlayerSubsystem::GetPartyMemberState(int32 Id, FBSAIPartyMemberState& OutState) const
{
	if (!Players.IsValidIndex(Id) || !Players[Id].bInPlayerParty)
	{
		return false;
	}
	const FBSAIPlayer& P = Players[Id];
	OutState.Name = P.Entry.Identity.Name;
	OutState.ClassId = P.Entry.Identity.ClassId;
	OutState.bHasBody = P.Hero.IsValid();
	if (const UBSCombatComponent* Unit = P.Unit.Get())
	{
		OutState.Level = Unit->GetLevel();
		OutState.ClassId = Unit->GetClassId();
		OutState.MaxHealth = FMath::Max(Unit->GetMaxHealth(), 1.f);
		OutState.Health = Unit->GetHealth();
		OutState.bDead = Unit->IsDead();
		OutState.bInCombat = Unit->IsInCombat();
		return true;
	}
	// No body: the design's health for his class and level, and the share he had when his body went.
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	OutState.Level = P.FightLevel > 0 ? P.FightLevel : FMath::Max(P.Entry.Identity.Level, 1);
	OutState.MaxHealth = Combat ? FMath::Max(Combat->GetData().HeroMaxHealth(Combat->GetData().FindClass(OutState.ClassId), OutState.Level), 1.f) : 100.f;
	OutState.bDead = P.bFallen;
	OutState.Health = P.bFallen ? 0.f : FMath::RoundToFloat(OutState.MaxHealth * FMath::Clamp(P.HealthShare, 0.f, 1.f));
	OutState.bInCombat = false;
	return true;
}

// ------------------------------------------------------------------------------------------------ once a frame

void UBSAIPlayerSubsystem::UpdatePartyFight(float DeltaTime)
{
	PartyThreats.Reset();
	PartyAssist = nullptr;
	bPlayerFights = false;
	if (PlayerParty.Members.Num() == 0 || !Settings->bPartyFights || !PartRunsHere(EBSAIOnlinePart::PartyFight))
	{
		return;   // no party (a server has no player of its own, BSAIPlayerOnline.cpp): nothing of this runs
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = PartyLeaderUnit();
	if (!Combat || !Player)
	{
		return;
	}
	const uint64 Began = FPlatformTime::Cycles64();
	if (!bFightHooked)
	{
		bFightHooked = true;
		Combat->OnDamage.AddUniqueDynamic(this, &UBSAIPlayerSubsystem::HandleFightDamage);
		Combat->OnHeal.AddUniqueDynamic(this, &UBSAIPlayerSubsystem::HandleFightHeal);
	}

	// What the player fights: his target, once he has struck it, casts at it, or it fights.
	UBSCombatComponent* Aimed = Player->GetTarget();
	if (!Player->IsDead() && Aimed && !Aimed->IsDead() && !Aimed->IsEvading() && Player->IsHostileTo(Aimed)
		&& (Aimed->IsInCombat() || (Player->IsCasting() && Player->IsAutoAttacking())))
	{
		PartyAssist = Aimed;
	}
	bPlayerFights = Player->IsInCombat() && !Player->IsDead();

	// Every member with a body is a unit; his health is kept for when he has none.
	const float Regen = UBSCombatSettings::Get()->RegenShare;
	for (int32 Id : PlayerParty.Members)
	{
		FBSAIPlayer& P = Players[Id];
		UBSCombatComponent* Unit = EnsureMemberUnit(P);
		if (Unit)
		{
			P.HealthShare = Unit->GetHealthShare();
			if (Unit->IsDead() && !P.bFallen)
			{
				P.bFallen = true;
				P.FallenAt = Now;
				P.bFighting = false;
				P.FightFoe = nullptr;
				P.FightFriend = nullptr;
				++P.FightFalls;
				if (Settings->bFightLog)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("AI fight: %s has fallen at x=%.0f y=%.0f; he stands again beside the player %.0f s after the fight"), *P.Entry.Identity.Name, P.Pos.X, P.Pos.Y,
						Settings->MemberReviveSeconds);
				}
			}
			else if (!Unit->IsDead())
			{
				P.bFallen = false;
			}
		}
		else if (P.bFallen)
		{
			// Too far to have a body: he gets up by himself.
			if (Now - P.FallenAt >= Settings->MemberReviveSeconds)
			{
				P.bFallen = false;
				P.HealthShare = Settings->MemberReviveShare;
				++P.FightRises;
			}
		}
		else
		{
			P.HealthShare = FMath::Min(P.HealthShare + Regen * DeltaTime, 1.f);
		}
		if (P.HealthShare < P.FightLowest)
		{
			P.FightLowest = P.HealthShare;
			P.FightHighestAfterLow = P.HealthShare;
		}
		else
		{
			P.FightHighestAfterLow = FMath::Max(P.FightHighestAfterLow, P.HealthShare);
		}
	}

	// What fights the party: every creature near the player whose target is the player or a member.
	TArray<UBSCombatComponent*> Party;
	GetPartyUnits(Party);
	TArray<UBSCombatComponent*> Near;
	Combat->GetHostilesNear(Player, Settings->FightReach, Near);
	for (UBSCombatComponent* Unit : Near)
	{
		UBSCombatComponent* At = Unit->GetTarget();
		if (At && Unit->IsInCombat() && !Unit->IsEvading() && Party.Contains(At))
		{
			PartyThreats.Add(Unit);
		}
	}

	// The fallen stand again beside the player when the fight is over.
	const bool bCalm = PartyThreats.Num() == 0 && !Player->IsInCombat();
	if (!bCalm)
	{
		PartyCalmSince = Now;
	}
	const bool bSomethingToFight = PartyThreats.Num() > 0 || PartyAssist.IsValid();
	for (int32 Id : PlayerParty.Members)
	{
		FBSAIPlayer& P = Players[Id];
		UBSCombatComponent* Unit = P.Unit.Get();
		ABSHeroCharacter* Hero = P.Hero.Get();
		if (!Unit || !Hero)
		{
			continue;
		}
		if (Unit->IsDead())
		{
			P.FightIdle = 0.f;
			if (bCalm && !Player->IsDead() && Now - PartyCalmSince >= 1.0 && Now - P.FallenAt >= Settings->MemberReviveSeconds)
			{
				FVector Slot = FormationSlot(P, PlayerPos, PlayerYaw, false);
				KeepSlotOpen(Slot, PlayerPos);
				FVector Ground = Slot;
				if (!TraceGroundNear(Slot, static_cast<float>(PlayerPos.Z), Ground))
				{
					Ground = PlayerPos;
				}
				Unit->Revive(Ground, Settings->MemberReviveShare);
				P.bFallen = false;
				++P.FightRises;
				P.Pos = Ground;
				P.Target = Ground;
				P.HealthShare = Unit->GetHealthShare();
				if (ABSAIPlayerController* Controller = P.Controller.Get())
				{
					Controller->SetHeadingYaw(PlayerYaw);
					Hero->SetFacingYaw(PlayerYaw);
				}
				if (Settings->bFightLog)
				{
					UE_LOG(LogBrokenSky, Display, TEXT("AI fight: %s stands again beside the player at x=%.0f y=%.0f with %.0f of %.0f health, %.1f s after he fell"), *P.Entry.Identity.Name, Ground.X, Ground.Y,
						Unit->GetHealth(), Unit->GetMaxHealth(), Now - P.FallenAt);
				}
			}
			continue;
		}
		// A test's count: how long he stood with nothing begun while the player was in combat with something left to fight.
		if (bPlayerFights && bSomethingToFight)
		{
			const bool bActs = Hero->GetVelocity().SizeSquared2D() > FMath::Square(40.0) || Unit->IsCasting() || Unit->IsDashing() || Unit->GetGlobalCooldownLeft() > 0.f;
			P.FightSeconds += DeltaTime;
			P.FightIdle = bActs ? 0.f : P.FightIdle + DeltaTime;
			P.FightWorstIdle = FMath::Max(P.FightWorstIdle, P.FightIdle);
		}
		else
		{
			P.FightIdle = 0.f;
		}
	}

	const double Ms = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began);
	FightMs += Ms;
	FightWorstMs = FMath::Max(FightWorstMs, Ms);
	++FightFrames;
}

void UBSAIPlayerSubsystem::HandleFightDamage(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled)
{
	auto Count = [this, Source, Target, Amount](const TArray<int32>& Members)
	{
		for (int32 Id : Members)
		{
			FBSAIPlayer& P = Players[Id];
			if (!P.Unit.IsValid())
			{
				continue;
			}
			if (P.Unit.Get() == Source)
			{
				P.FightDealt += Amount;
			}
			if (P.Unit.Get() == Target)
			{
				P.FightTaken += Amount;
			}
		}
	};
	Count(PlayerParty.Members);
	// (A server's parties, whichever is in hand while this blow falls: the one in hand has its members in the line above.)
	for (const FHeroParty& Its : HeroParties)
	{
		Count(Its.Party.Members);
	}
}

void UBSAIPlayerSubsystem::HandleFightHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	if (Amount <= 0.f)
	{
		return;   // it landed on one who was whole
	}
	auto Count = [this, Source, Amount](const TArray<int32>& Members)
	{
		for (int32 Id : Members)
		{
			FBSAIPlayer& P = Players[Id];
			if (P.Unit.IsValid() && P.Unit.Get() == Source)
			{
				P.FightMended += Amount;
				++P.FightMends;
			}
		}
	};
	Count(PlayerParty.Members);
	for (const FHeroParty& Its : HeroParties)
	{
		Count(Its.Party.Members);
	}
}

// ------------------------------------------------------------------------------------------------ a member's fight

void UBSAIPlayerSubsystem::PickFight(FBSAIPlayer& P, UBSCombatComponent* Unit)
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = PartyLeaderUnit();

	// Whom he mends: whoever of the party is lowest, once that one is hurt enough; only one who can mend looks.
	P.FightFriend = nullptr;
	if ((bPlayerFights || PartyThreats.Num() > 0) && CanMend(Unit))
	{
		TArray<UBSCombatComponent*> Party;
		GetPartyUnits(Party);
		float Lowest = Settings->FightHealBelow;
		for (UBSCombatComponent* Mate : Party)
		{
			if (!Mate->IsDead() && Mate->GetHealthShare() < Lowest && Unit->GetDistanceTo(Mate) <= 4000.f)
			{
				Lowest = Mate->GetHealthShare();
				P.FightFriend = Mate;
			}
		}
	}

	// Whom he fights: what the player fights; else what he fought, while it still fights the party; else what
	// fights him, what fights the player, whatever fights the party (the nearest to him of each).
	UBSCombatComponent* Old = P.FightFoe.Get();
	UBSCombatComponent* Pick = PartyAssist.Get();
	if (!Pick && Old && !Old->IsDead() && !Old->IsEvading() && PartyThreats.Contains(Old))
	{
		Pick = Old;
	}
	if (!Pick)
	{
		int32 BestRank = 99;
		float BestDistance = 1.e9f;
		for (const TWeakObjectPtr<UBSCombatComponent>& Weak : PartyThreats)
		{
			UBSCombatComponent* Threat = Weak.Get();
			if (!Threat || Threat->IsDead())
			{
				continue;
			}
			const IBSCombatBrain* Beast = Cast<IBSCombatBrain>(Threat->GetOwner());
			// One that only waits its turn a few steps off is left until those that bite are down.
			const int32 Rank = (Threat->GetTarget() == Unit ? 0 : Threat->GetTarget() == Player ? 1 : 2) + ((Beast && Beast->IsWaiting()) ? 3 : 0);
			const float Distance = Unit->GetDistanceTo(Threat);
			if (Rank < BestRank || (Rank == BestRank && Distance < BestDistance))
			{
				BestRank = Rank;
				BestDistance = Distance;
				Pick = Threat;
			}
		}
	}
	if (Pick != Old && Settings->bFightLog && Combat)
	{
		Combat->Note(FString::Printf(TEXT("%s (party) takes %s%s"), *P.Entry.Identity.Name, Pick ? *Pick->GetUnitName() : TEXT("nothing: the fight is over for him"),
			Pick && Pick == PartyAssist.Get() ? TEXT(", the player's target") : Pick && Pick->GetTarget() == Unit ? TEXT(", which fights him") : TEXT("")));
	}
	P.FightFoe = Pick;
}

bool UBSAIPlayerSubsystem::UseFightSkill(FBSAIPlayer& P, UBSCombatComponent* Unit, ABSHeroCharacter* Hero)
{
	UBSCombatComponent* Foe = P.FightFoe.Get();
	UBSCombatComponent* Friend = P.FightFriend.Get();
	const UBSCombatSettings* Rules = UBSCombatSettings::Get();
	const float MyShare = Unit->GetHealthShare();

	// What is at him, and what is at another of the party near him.
	bool bAtMe = false;
	bool bAtArm = false;
	bool bAtAnother = false;
	bool bInRing = false;
	const UBSCombatComponent* ArmThreat = nullptr;
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : PartyThreats)
	{
		const UBSCombatComponent* Threat = Weak.Get();
		if (!Threat || Threat->IsDead())
		{
			continue;
		}
		const float Distance = Unit->GetDistanceTo(Threat);
		if (Threat->GetTarget() == Unit)
		{
			bAtMe = true;
			if (Distance <= 300.f && !bAtArm)
			{
				bAtArm = true;
				ArmThreat = Threat;
			}
		}
		else if (Distance <= Rules->GuardDrawRadius * 0.8f)
		{
			bAtAnother = true;
		}
	}

	// From the last slot down: his race's ability (slot 7), the tree's two (5 and 6, task skills-001), then the four.
	const bool bHeld = Unit->IsRooted() || Unit->GetSpeedShare() < 1.f;
	for (int32 Slot = FMath::Max(6, Rules->RacialSlot); Slot >= 1; --Slot)
	{
		FBSSkillSpec Skill;
		if (!Unit->GetSkillInSlot(Slot, Skill) || !Skill.bBuilt || !Unit->IsSkillKnown(Skill.Id))
		{
			continue;
		}
		// Whom the skill is for; none: whatever his target is.
		UBSCombatComponent* At = nullptr;
		bool bOnSelf = false;
		if (Skill.DamageDoneMultiplier > 0.f)
		{
			// A burst (Sharp Hour): when he fights something in reach of his first skill.
			FBSSkillSpec First;
			if (!Foe || !Unit->GetSkillInSlot(1, First) || Unit->GetDistanceTo(Foe) > First.Range)
			{
				continue;
			}
		}
		else if (Skill.HealShareOfMax > 0.f || Skill.AbsorbShareOfMax > 0.f)
		{
			// A heal or a shell of his own (Shrug It Off, Mud Coat): when he is low and something is at him; and the
			// one that frees him when he is held or slowed.
			if (!((bAtMe && MyShare < Settings->FightGuardBelow) || (Skill.bFreesHolds && bHeld)))
			{
				continue;
			}
		}
		else if (Skill.MoveDistance > 0.f)
		{
			// A move forward (Rune Step, Long Stride): away from something at arm's length that fights him, or out of a
			// hold; he turns his back to it first, and goes only onto ground about as high as his own.
			const UBSCombatComponent* From = ArmThreat ? ArmThreat : (bHeld ? Foe : nullptr);
			if (!From || (!bAtArm && !(Skill.bFreesHolds && bHeld)))
			{
				continue;
			}
			// Turned only for a move that will begin now: one on its cooldown must not leave him facing away from what
			// he fights (the judge's read of the merge, 3 Dec 2026).
			if (Unit->CanUseSkill(Slot) != EBSSkillResult::Started)
			{
				continue;
			}
			const FVector Feet = P.Pos;
			FVector2D Away = FightFlat(Feet - From->GetUnitLocation()).GetSafeNormal();
			if (Away.IsNearlyZero())
			{
				Away = FightFlat(-Hero->GetActorForwardVector()).GetSafeNormal();
			}
			const FVector Landing = Feet + FVector(Away.X, Away.Y, 0.0) * Skill.MoveDistance;
			FVector Ground;
			if (!TraceGroundNear(Landing, static_cast<float>(Feet.Z), Ground) || FMath::Abs(Ground.Z - Feet.Z) > 200.0)
			{
				continue;
			}
			FVector2D Out = Away;
			FBSAIPlayer There = P;
			There.Pos = Landing;
			KeepFromCliffs(There, Out, false);
			if (!Out.Equals(Away, 0.01))
			{
				continue;   // the landing is at a marked cliff
			}
			const float Yaw = FightYawOf(Away);
			Hero->SetActorRotation(FRotator(0.f, Yaw, 0.f));
			if (IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero))
			{
				Pawn->SetFacingYaw(Yaw);
			}
		}
		else if (Skill.DamageTakenMultiplier > 0.f)
		{
			// A guard: when he is low and something is at him, or at once to draw what fights another of the party.
			if (!((bAtMe && MyShare < Settings->FightGuardBelow) || bAtAnother))
			{
				continue;
			}
		}
		else if (IsHealSkill(Skill))
		{
			if (!Friend || Unit->GetDistanceTo(Friend) > Skill.Range)
			{
				continue;
			}
			At = Friend;
		}
		else if (Skill.Absorb > 0.f)
		{
			// A ward: on one of the party who is being fought and is hurt, the lowest, who has none.
			TArray<UBSCombatComponent*> Party;
			GetPartyUnits(Party);
			float Lowest = Settings->FightWardBelow;
			for (UBSCombatComponent* Mate : Party)
			{
				const bool bFought = PartyThreats.ContainsByPredicate([Mate](const TWeakObjectPtr<UBSCombatComponent>& Threat) { return Threat.IsValid() && Threat->GetTarget() == Mate; });
				if (bFought && !Mate->IsDead() && Mate->GetAbsorb() <= 0.f && Mate->GetHealthShare() < Lowest && Unit->GetDistanceTo(Mate) <= Skill.Range)
				{
					Lowest = Mate->GetHealthShare();
					At = Mate;
				}
			}
			if (!At)
			{
				continue;
			}
		}
		else if (Skill.HealPerSecond <= 0.f && Skill.DamagePerSecond > 0.f)
		{
			// A circle on the ground that only hurts (High Volley): under what he fights.
			if (!Foe || Unit->GetDistanceTo(Foe) > Skill.Range)
			{
				continue;
			}
			At = Foe;
		}
		else if (Skill.HealPerSecond > 0.f || Skill.DamagePerSecond > 0.f)
		{
			// A circle on the ground: under what he fights, when one of the party who is hurt stands in it.
			if (!Foe || Unit->GetDistanceTo(Foe) > Skill.Range)
			{
				continue;
			}
			TArray<UBSCombatComponent*> Party;
			GetPartyUnits(Party);
			const FVector Middle = Foe->GetUnitLocation();
			const bool bWorthIt = Party.ContainsByPredicate([&](const UBSCombatComponent* Mate)
			{
				return !Mate->IsDead() && Mate->GetHealthShare() < 0.9f && FVector::DistSquared2D(Mate->GetUnitLocation(), Middle) <= FMath::Square(static_cast<double>(Skill.Radius) * 0.8);
			});
			if (!bWorthIt)
			{
				continue;
			}
			At = Foe;
		}
		else if (Skill.MoveDistance != 0.f)
		{
			// A leap: from something at arm's length that fights him, and only onto ground about as high as his own.
			if (!bAtArm)
			{
				continue;
			}
			const FVector Feet = P.Pos;
			const FVector Landing = Feet + Hero->GetActorForwardVector().GetSafeNormal2D() * Skill.MoveDistance;
			FVector Ground;
			if (!TraceGroundNear(Landing, static_cast<float>(Feet.Z), Ground) || FMath::Abs(Ground.Z - Feet.Z) > 200.0)
			{
				continue;
			}
			FVector2D Out = FightFlat(Landing - Feet).GetSafeNormal();
			const FVector2D Asked = Out;
			FBSAIPlayer There = P;
			There.Pos = Landing;
			KeepFromCliffs(There, Out, false);
			if (!Out.Equals(Asked, 0.01))
			{
				continue;   // the landing is at a marked cliff
			}
		}
		else if (Skill.Target == EBSSkillTarget::SelfArea)
		{
			// A ring round himself: with something he may strike inside it.
			bInRing = PartyThreats.ContainsByPredicate([&](const TWeakObjectPtr<UBSCombatComponent>& Threat) { return Threat.IsValid() && !Threat->IsDead() && Unit->GetDistanceTo(Threat.Get()) <= Skill.Radius * 0.8f; });
			if (!bInRing)
			{
				continue;
			}
		}
		else if (Skill.Target == EBSSkillTarget::Cone || Skill.Target == EBSSkillTarget::Line)
		{
			if (!Foe || Unit->GetDistanceTo(Foe) > Skill.Range * 0.9f)
			{
				continue;
			}
			const FVector To = (Foe->GetUnitLocation() - Unit->GetUnitLocation()).GetSafeNormal2D();
			if (FVector::DotProduct(Hero->GetActorForwardVector().GetSafeNormal2D(), To) < 0.94)
			{
				continue;   // not turned to it yet: the fan would go wide
			}
			At = Foe;
		}
		else
		{
			if (!Foe)
			{
				continue;
			}
			At = Foe;
		}
		bOnSelf = At == Unit;
		if (bOnSelf)
		{
			Unit->ClearTarget();   // a friend's skill with no friend chosen is for himself
		}
		else if (At && Unit->GetTarget() != At)
		{
			Unit->SetTarget(At);
		}
		if (Unit->CanUseSkill(Slot) == EBSSkillResult::Started && Unit->UseSkill(Slot) == EBSSkillResult::Started)
		{
			++P.FightSkills;
			++P.FightSkillCounts.FindOrAdd(Skill.Id);
			return true;
		}
	}
	// His target is what he fights, so that his swings go on by themselves between skills.
	if (Foe && Unit->GetTarget() != Foe && !Unit->IsCasting())
	{
		Unit->SetTarget(Foe);
	}
	return false;
}

bool UBSAIPlayerSubsystem::FightMove(FBSAIPlayer& P, ABSHeroCharacter* Hero, ABSAIPlayerController* Controller, float DeltaTime)
{
	UBSCombatComponent* Unit = P.Unit.Get();
	if (!Unit)
	{
		return false;
	}
	NoteShutRan(EBSAIOnlinePart::PartyFight, P.Entry.Identity.Name, TEXT("fights in the party"));
	P.Pos = Controller->GetFeet();
	P.Yaw = Hero->GetActorRotation().Yaw;
	P.Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	if (Unit->IsDead())
	{
		// He lies where he fell: nothing drives his body until he stands again.
		P.bMounted = false;
		return true;
	}

	if (Now >= P.NextFightThink)
	{
		P.NextFightThink = Now + Settings->FightThinkSeconds;
		PickFight(P, Unit);
	}
	UBSCombatComponent* Foe = P.FightFoe.Get();
	UBSCombatComponent* Friend = P.FightFriend.Get();
	if (Foe && (Foe->IsDead() || Foe->IsEvading()))
	{
		Foe = nullptr;
		P.FightFoe = nullptr;
		P.NextFightThink = 0.0;
	}
	if (Friend && Friend->IsDead())
	{
		Friend = nullptr;
		P.FightFriend = nullptr;
	}
	const bool bBusy = Unit->IsCasting() || Unit->IsDashing();
	if (!Foe && !Friend && !bBusy)
	{
		if (P.bFighting)
		{
			P.bFighting = false;
			Unit->SetAutoAttack(false);
			Unit->ClearTarget();
			P.Target = P.Pos;
		}
		return false;   // the follower's walking again
	}
	if (!P.bFighting)
	{
		P.bFighting = true;
		P.FightAnchor = P.Pos;
		P.FightDodgeLeft = 0.f;
		P.Pose = EBSAIPose::Standing;
		Controller->Pose = EBSAIPose::Standing;
		if (Controller->IsOnSeat())
		{
			ReleaseSeat(P);
			Controller->LeaveSeatNow();
		}
	}

	// Fighting is done on foot.
	UBSMountComponent* Mount = Hero->GetMountComponent();
	if (Mount && Mount->GetState() != EBSMountState::OnFoot)
	{
		SyncMount(P, Hero, false);
		Controller->Stand(P.Yaw, Settings->FaceTurnRate, DeltaTime);
		return true;
	}
	P.bMounted = false;

	const FVector Here = Hero->GetActorLocation();
	const float Top = Hero->GetTopSpeed();
	auto DriveTo = [&](FVector2D Way)
	{
		if (Way.IsNearlyZero())
		{
			return;
		}
		Way.Normalize();
		KeepFromCliffs(P, Way, false);
		if (!Way.IsNearlyZero())
		{
			Way.Normalize();
			Controller->Drive(Way, Top, Settings->FightTurnRate, DeltaTime);
		}
	};

	// Out of what a creature shows or does: the way the creature itself says, the same side until he is out.
	P.FightDodgeLeft = FMath::Max(P.FightDodgeLeft - DeltaTime, 0.f);
	if (!Unit->IsDashing())
	{
		for (const TWeakObjectPtr<UBSCombatComponent>& Weak : PartyThreats)
		{
			const IBSCombatBrain* Beast = Weak.IsValid() ? Cast<IBSCombatBrain>(Weak->GetOwner()) : nullptr;
			FVector Way;
			bool bEitherSide = false;
			if (!Beast || !Beast->GetDodge(Unit, Way, &bEitherSide))
			{
				continue;
			}
			FVector2D Out = FightFlat(Way);
			if (P.FightDodgeLeft > 0.f && bEitherSide && FVector2D::DotProduct(Out, P.FightDodgeWay) < 0.0)
			{
				Out = -Out;
			}
			P.FightDodgeWay = Out;
			P.FightDodgeLeft = 0.3f;
			DriveTo(Out);
			return true;
		}
	}
	if (P.FightDodgeLeft > 0.f && !bBusy)
	{
		DriveTo(P.FightDodgeWay);
		return true;
	}

	// In a cast or carried by a charge: he stands and looks at whom it is for.
	if (bBusy)
	{
		const UBSCombatComponent* At = Unit->GetTarget();
		Controller->Stand((At && At != Unit) ? FightYawOf(FightFlat(At->GetUnitLocation() - Here)) : P.Yaw, Settings->FightTurnRate, DeltaTime);
		return true;
	}

	// What is ready and fits, when the pause after the last skill is over.
	if (Unit->GetGlobalCooldownLeft() <= 0.f && !Unit->IsStunned())
	{
		UseFightSkill(P, Unit, Hero);
	}

	// Where he stands: a mender in reach of the one he mends; else in reach of what he fights with his first skill
	// (a bow from most of its range, a blade from arm's length).
	FBSSkillSpec First;
	const float Range = Unit->GetSkillInSlot(1, First) ? First.Range : 200.f;
	const float Want = Range > 600.f ? Range * 0.8f : FMath::Min(Range * 0.7f, 170.f);
	if (Unit->IsCasting() || Unit->IsDashing() || Unit->IsRooted())
	{
		const UBSCombatComponent* At = Unit->GetTarget();
		Controller->Stand((At && At != Unit) ? FightYawOf(FightFlat(At->GetUnitLocation() - Here)) : P.Yaw, Settings->FightTurnRate, DeltaTime);
	}
	else if (Friend && Friend != Unit && Unit->GetDistanceTo(Friend) > 2400.f)
	{
		DriveTo(FightFlat(Friend->GetUnitLocation() - Here));
	}
	else if (Friend)
	{
		// One of the party needs mending and is in reach: he stands (a heal is cast standing still) and looks at him.
		Controller->Stand(Friend != Unit ? FightYawOf(FightFlat(Friend->GetUnitLocation() - Here)) : Foe ? FightYawOf(FightFlat(Foe->GetUnitLocation() - Here)) : P.Yaw, Settings->FightTurnRate, DeltaTime);
	}
	else if (Foe && Unit->GetDistanceTo(Foe) > Want)
	{
		DriveTo(FightFlat(Foe->GetUnitLocation() - Here));
	}
	else
	{
		const UBSCombatComponent* Face = Foe ? Foe : Friend;
		Controller->Stand((Face && Face != Unit) ? FightYawOf(FightFlat(Face->GetUnitLocation() - Here)) : P.Yaw, Settings->FightTurnRate, DeltaTime);
	}
	P.StuckMark = P.Pos;
	P.StuckCheck = Now + 0.5;
	P.StuckSeconds = 0.f;
	P.StuckStage = 0;
	return true;
}

// ------------------------------------------------------------------------------------------------ a test's hands and its verdict

int32 UBSAIPlayerSubsystem::PutInPartyByClass(FName ClassId, int32 Level, FString* OutName)
{
	if (!bRunning || !bHasPlayer)
	{
		return INDEX_NONE;
	}
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline || P.bInPlayerParty || P.Party != INDEX_NONE || P.bGliding || P.Activity == EBSAIActivity::LoggingOut || (!ClassId.IsNone() && P.Entry.Identity.ClassId != ClassId))
		{
			continue;
		}
		const double Distance = FVector::DistSquared2D(P.Pos, PlayerPos);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = P.Id;
		}
	}
	if (Best == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	FBSAIPlayer& P = Players[Best];
	if (!SetInPlayerParty(Best, true))
	{
		return INDEX_NONE;
	}
	if (Level > 0)
	{
		P.FightLevel = Level;
		P.Entry.Identity.Level = Level;   // his name plate and his frame say the level he fights at
	}
	PlaceBesidePlayer(P);
	if (OutName)
	{
		*OutName = P.Entry.Identity.Name;
	}
	return Best;
}

void UBSAIPlayerSubsystem::PlaceBesidePlayer(FBSAIPlayer& P)
{
	// Beside the player, on his feet.
	FVector Slot = FormationSlot(P, PlayerPos, PlayerYaw, false);
	KeepSlotOpen(Slot, PlayerPos);
	FVector Ground = Slot;
	if (!TraceGroundNear(Slot, static_cast<float>(PlayerPos.Z), Ground))
	{
		TraceGround(Slot, Ground);
	}
	P.Pos = Ground;
	P.Yaw = PlayerYaw;
	P.Target = Ground;
	P.bMounted = false;
	P.bHasGroundZ = false;
	P.Path.Reset();
	P.NextRepath = 0.0;
	P.PlayerDistance = static_cast<float>(FVector::Dist2D(Ground, PlayerPos));
	if (ABSHeroCharacter* Hero = P.Hero.Get())
	{
		Hero->Identity.Level = P.Entry.Identity.Level;
		if (UBSMountComponent* HeldMount = Hero->GetMountComponent()) { HeldMount->DismountAtOnce(); }
		if (ABSAIPlayerController* Controller = P.Controller.Get())
		{
			Controller->LeaveSeatNow();
			Controller->PlaceKinematic(Ground, PlayerYaw, FVector::ZeroVector);
		}
	}
	NextLevels = 0.0;
}

int32 UBSAIPlayerSubsystem::BringPartyHere()
{
	if (!bHasPlayer)
	{
		return 0;
	}
	for (int32 Id : PlayerParty.Members)
	{
		PlaceBesidePlayer(Players[Id]);
	}
	return PlayerParty.Members.Num();
}

UBSCombatComponent* UBSAIPlayerSubsystem::GetMemberUnit(int32 Place) const
{
	if (!PlayerParty.Members.IsValidIndex(Place - 1) || !Players.IsValidIndex(PlayerParty.Members[Place - 1]))
	{
		return nullptr;
	}
	UBSCombatComponent* Unit = Players[PlayerParty.Members[Place - 1]].Unit.Get();
	return (Unit && !Unit->IsDead()) ? Unit : nullptr;
}

void UBSAIPlayerSubsystem::ExpectPartyUsed(int32 Place, FName SkillId, int32 AtLeast) const
{
	// The member at this place (1 the first), and what he used since the fight's counts were last reset (BSAIPartyFight 1).
	// At least once: a count of 0 would pass for any skill, a name he does not have too.
	if (AtLeast < 1 || SkillId.IsNone())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectUsed %d %s %d: NO, say a skill (or race) and a count of 1 or more"), Place, *SkillId.ToString(), AtLeast);
		return;
	}
	if (!PlayerParty.Members.IsValidIndex(Place - 1) || !Players.IsValidIndex(PlayerParty.Members[Place - 1]))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectUsed %d %s %d: NO, the party has no member at that place"), Place, *SkillId.ToString(), AtLeast);
		return;
	}
	const FBSAIPlayer& P = Players[PlayerParty.Members[Place - 1]];
	// The word "race": his race's ability, whichever race he is (the members' names, and with them their races, are
	// not the same from run to run).
	FName Wanted = SkillId;
	if (SkillId == FName(TEXT("race")))
	{
		const UBSCombatComponent* Unit = P.Unit.Get();
		const FBSRaceSpec* Race = Unit ? Unit->GetRace() : nullptr;
		if (!Race || Race->Ability.Id.IsNone())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectUsed %d race %d: NO, %s has no race's ability"), Place, AtLeast, *P.Entry.Identity.Name);
			return;
		}
		Wanted = Race->Ability.Id;
	}
	const FString What = Wanted == SkillId ? SkillId.ToString() : FString::Printf(TEXT("race (%s)"), *Wanted.ToString());
	const int32 Count = P.FightSkillCounts.FindRef(Wanted);
	if (Count >= AtLeast)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectUsed %d %s %d: yes, %s used it %d times"), Place, *What, AtLeast, *P.Entry.Identity.Name, Count);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectUsed %d %s %d: NO, %s used it %d times"), Place, *What, AtLeast, *P.Entry.Identity.Name, Count);
	}
}

bool UBSAIPlayerSubsystem::SetMemberHealth(int32 Place, float Share)
{
	if (!PlayerParty.Members.IsValidIndex(Place - 1))
	{
		return false;
	}
	FBSAIPlayer& P = Players[PlayerParty.Members[Place - 1]];
	UBSCombatComponent* Unit = P.Unit.Get();
	if (!Unit || Unit->IsDead())
	{
		return false;
	}
	if (Share <= 0.f)
	{
		// Struck dead, by what fights him if anything does.
		UBSCombatComponent* By = nullptr;
		for (const TWeakObjectPtr<UBSCombatComponent>& Threat : PartyThreats)
		{
			if (Threat.IsValid() && Threat->GetTarget() == Unit)
			{
				By = Threat.Get();
				break;
			}
		}
		Unit->ApplyDamage(Unit->GetMaxHealth() * 10.f, By, TEXT("a_tests_hand"));
		return true;
	}
	Unit->SetHealthForTest(Unit->GetMaxHealth() * FMath::Clamp(Share, 0.01f, 1.f));
	return true;
}

void UBSAIPlayerSubsystem::LogPartyFight(bool bReset)
{
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = PartyLeaderUnit();
	UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyFight: %d with the player (%s); %d creatures fight the party now; the player's target to assist: %s; cost over %d frames: the party's upkeep %.4f ms a frame (the worst frame %.3f ms), the members' own fighting and following %.4f ms a frame"),
		PlayerParty.Members.Num(), Player ? *UBSCombatSubsystem::Describe(Player) : TEXT("no player"), PartyThreats.Num(), PartyAssist.IsValid() ? *PartyAssist->GetUnitName() : TEXT("none"),
		FightFrames, FightFrames > 0 ? FightMs / FightFrames : 0.0, FightWorstMs, FightFrames > 0 ? FightMoveMs / FightFrames : 0.0);
	for (int32 Id : PlayerParty.Members)
	{
		FBSAIPlayer& P = Players[Id];
		FBSAIPartyMemberState State;
		GetPartyMemberState(Id, State);
		// His race and his way (task skills-001): his race's ability is on slot 7, his way is by his name.
		FString Part;
		if (const UBSCombatComponent* Unit = P.Unit.Get())
		{
			const FBSRaceSpec* Race = Unit->GetRace();
			Part = FString::Printf(TEXT(" (%s, %s, the way %s)"), Race ? *Race->Id.ToString() : TEXT("no race"), Race ? *Race->Ability.Id.ToString() : TEXT("no ability"),
				*Unit->GetBranch().ToString());
		}
		FString Used;
		for (const TPair<FName, int32>& Pair : P.FightSkillCounts)
		{
			Used += FString::Printf(TEXT("%s%s %d"), Used.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key.ToString(), Pair.Value);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIPartyFight: %s, level %d %s%s, %.0f/%.0f%s%s: dealt %.0f, took %.0f, mended %.0f in %d heals that landed on someone below full health; health fell to %.0f%% and was at %.0f%% after; fell %d times, stood again %d; idle at most %.1f s of %.0f s the player fought; %d skills (%s); %s"),
			*State.Name, State.Level, *State.ClassId.ToString(), *Part, State.Health, State.MaxHealth, State.bDead ? TEXT(" dead") : TEXT(""), State.bHasBody ? TEXT("") : TEXT(" (no body)"),
			P.FightDealt, P.FightTaken, P.FightMended, P.FightMends, P.FightLowest * 100.f, P.FightHighestAfterLow * 100.f, P.FightFalls, P.FightRises, P.FightWorstIdle, P.FightSeconds, P.FightSkills,
			Used.IsEmpty() ? TEXT("none") : *Used, P.bFighting ? *FString::Printf(TEXT("fights %s"), P.FightFoe.IsValid() ? *P.FightFoe->GetUnitName() : TEXT("for a friend")) : TEXT("follows"));
		if (bReset)
		{
			P.FightDealt = P.FightTaken = P.FightMended = 0.f;
			P.FightMends = P.FightSkills = P.FightFalls = P.FightRises = 0;
			P.FightLowest = P.HealthShare;
			P.FightHighestAfterLow = P.HealthShare;
			P.FightIdle = P.FightWorstIdle = P.FightSeconds = 0.f;
			P.FightSkillCounts.Reset();
		}
	}
	if (bReset)
	{
		FightMs = FightWorstMs = FightMoveMs = 0.0;
		FightFrames = 0;
	}
}

void UBSAIPlayerSubsystem::ExpectPartyFight(int32 Members, float MaxIdle, int32 Falls)
{
	auto Say = [](bool bYes, const FString& Text)
	{
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAIExpectPartyFight: yes, %s"), *Text);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIExpectPartyFight: NO, %s"), *Text);
		}
	};
	const int32 Count = PlayerParty.Members.Num();
	Say(Count == Members, FString::Printf(TEXT("%d AI players are in the player's party (%d asked)"), Count, Members));

	int32 Dealt = 0;
	int32 Menders = 0;
	int32 Mends = 0;
	float Mended = 0.f;
	float WorstIdle = 0.f;
	int32 Fallen = 0;
	int32 Risen = 0;
	int32 FellAndRose = 0;
	FString DealtBy;
	FString IdleBy;
	FString Bars;
	for (int32 Id : PlayerParty.Members)
	{
		const FBSAIPlayer& P = Players[Id];
		Dealt += P.FightDealt > 0.f ? 1 : 0;
		DealtBy += FString::Printf(TEXT("%s%s %.0f"), DealtBy.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, P.FightDealt);
		const bool bMender = P.Unit.IsValid() && CanMend(P.Unit.Get());
		Menders += bMender ? 1 : 0;
		Mends += P.FightMends;
		Mended += P.FightMended;
		if (P.FightWorstIdle > WorstIdle)
		{
			WorstIdle = P.FightWorstIdle;
			IdleBy = P.Entry.Identity.Name;
		}
		Fallen += P.FightFalls;
		Risen += P.FightRises;
		const bool bFellRose = P.FightLowest < 0.995f && P.FightHighestAfterLow > P.FightLowest + 0.02f;
		FellAndRose += bFellRose ? 1 : 0;
		Bars += FString::Printf(TEXT("%s%s down to %.0f%% and up to %.0f%%"), Bars.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, P.FightLowest * 100.f, P.FightHighestAfterLow * 100.f);
	}
	Say(Dealt == Count && Count > 0, FString::Printf(TEXT("%d of %d members dealt damage (%s)"), Dealt, Count, *DealtBy));
	if (Menders > 0)
	{
		Say(Mends > 0, FString::Printf(TEXT("the party's mender landed %d heals on someone below full health, %.0f health in all"), Mends, Mended));
	}
	if (MaxIdle > 0.f)
	{
		Say(WorstIdle <= MaxIdle, FString::Printf(TEXT("no member stood idle for more than %.1f s while the player was in combat with something left to fight (the longest: %.1f s%s%s)"), MaxIdle, WorstIdle,
			IdleBy.IsEmpty() ? TEXT("") : TEXT(", "), *IdleBy));
	}
	Say(FellAndRose > 0, FString::Printf(TEXT("the health of %d of %d members fell and rose again (%s)"), FellAndRose, Count, *Bars));
	if (Falls >= 0)
	{
		Say(Fallen >= Falls && Risen >= Falls, FString::Printf(TEXT("%d members fell and %d stood again (%d asked)"), Fallen, Risen, Falls));
	}
}
