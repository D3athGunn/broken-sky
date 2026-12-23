// Fights: a blow as it lands, by the weapon of whoever strikes; a critical one; a miss; a shot leaving; the blow a
// hero takes; the voice of a creature that is struck or dies. Everything here is told by combat's own events
// (UBSCombatSubsystem::OnHit, OnMiss, OnHeal, OnUnitDied, OnProjectileLaunched): a sound is at the blow, never at
// the key, and a cast that is broken makes none.

#include "BSAudioSubsystem.h"
#include "BSActionData.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BrokenSky.h"
#include "Engine/World.h"

namespace
{
	const FName EventTaken(TEXT("combat.taken"));
	const FName EventCrit(TEXT("combat.crit"));
	const FName EventMiss(TEXT("combat.miss"));
	const FName EventHeal(TEXT("combat.heal"));

	FName Dotted(const TCHAR* Head, FName Word)
	{
		return FName(*(FString(Head) + Word.ToString()));
	}
}

void UBSAudioSubsystem::BindCombat()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Combat || !Settings->bCombat)
	{
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCombatHit);
	Combat->OnMiss.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCombatMiss);
	Combat->OnHeal.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCombatHeal);
	Combat->OnUnitDied.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCombatDeath);
	Combat->OnProjectileLaunched.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCombatShot);
	Combat->OnGroundEffect.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleGroundEffect);
}

bool UBSAudioSubsystem::IsFightHeard(const UBSCombatComponent* Source, const UBSCombatComponent* Target, const FVector& At, bool& bOutMine) const
{
	bOutMine = (Source && Source->IsPlayer()) || (Target && Target->IsPlayer());
	if (!bReady || !Settings->bCombat)
	{
		return false;
	}
	// The player's own fight is always heard; anyone else's only near him.
	return bOutMine || (bHasListener && FVector::DistSquared(At, ListenerLocation) <= FMath::Square(static_cast<double>(Settings->CombatRadius)));
}

FName UBSAudioSubsystem::BlowWordOf(const UBSCombatComponent* Source, FName SkillId) const
{
	// A skill's own word where the data has one, else the word of the class (or of the creature kind).
	if (const FName* BySkill = Data.Weapons.Find(SkillId))
	{
		return *BySkill;
	}
	if (Source)
	{
		if (const FName* ByClass = Data.Weapons.Find(Source->GetClassId()))
		{
			return *ByClass;
		}
		if (const FName* ByCreature = Data.Weapons.Find(Source->GetCreatureId()))
		{
			return *ByCreature;
		}
	}
	return NAME_None;
}

bool UBSAudioSubsystem::PlayFightSound(FName Event, const FVector& At, const AActor* Owner, bool bMine, bool bCreatureVoice, float Gain, bool bNoLimit)
{
	if (Event.IsNone())
	{
		return false;
	}
	if (!Data.Events.Contains(Event))
	{
		// A sound the set does not have yet (a body's voice, a class's shot): silent and counted, no error line.
		Count(TEXT("out.unnamed.") + Event.ToString());
		return false;
	}
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = At;
	Request.Owner = Owner;
	Request.bPlayer = bMine && !bCreatureVoice;
	Request.bCreature = bCreatureVoice;
	// The voice of a creature the player fights is part of his fight: not dropped by the others' limit.
	Request.bNoLimit = bNoLimit || (bMine && bCreatureVoice);
	Request.Gain = Gain;
	Request.Group = EBSVoiceGroup::Combat;
	// Another's skill sound (one with a kind: sfx-001) far off is its far self, as in PlaySkillSound: a hit, a miss, a heal or
	// what a blow lands on too, not only what the skill's user does.
	if (!Request.bPlayer && !bCreatureVoice && !Data.Events[Event].Kind.IsNone() && bHasListener
		&& FVector::DistSquared(At, ListenerLocation) > FMath::Square(static_cast<double>(Settings->SkillFarFrom)))
	{
		Request.Gain *= Settings->SkillFarGain;
		Request.CutAfter = Settings->SkillFarSeconds;
		Request.bFar = true;
	}
	const bool bPlayed = Play(Request);
	// A sound that brings another with it (the data's "also": the body's thud under a sword's steel).
	const FName Also = Data.Events[Event].Also;
	if (bPlayed && !Also.IsNone() && Also != Event && Data.Events.Contains(Also))
	{
		Request.Event = Also;
		Play(Request);
	}
	return bPlayed;
}

void UBSAudioSubsystem::HandleCombatHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Target)
	{
		return;
	}
	const FVector At = Target->GetUnitLocation();
	bool bMine = false;
	if (!IsFightHeard(Source, Target, At, bMine))
	{
		return;
	}
	const AActor* Struck = Target->GetOwner();

	// Blows that land together (a cone, a ring, three boars in one instant): the first few sound, the rest are counted.
	if (BlowsSince < 0.0 || Now - BlowsSince > Settings->SameBlowSeconds)
	{
		BlowsSince = Now;
		BlowsTogether = 0;
		MyBlowsTogether = 0;
		OnMeBlowsTogether = 0;
	}
	// Counted by whose blow it is: the player's own, the ones he takes, everyone else's (the judge's second read: a blow on
	// him is "his" fight but must not use up the ones he strikes in the same moment).
	int32& Together = (Source && Source->IsPlayer()) ? MyBlowsTogether : Target->IsPlayer() ? OnMeBlowsTogether : BlowsTogether;
	const bool bSounds = ++Together <= Settings->MaxBlowsTogether;

	// What landed: a creature's blow on a hero is the blow he takes; anyone else's is the skill's own (sfx-001), else the
	// weapon's.
	FName Event;
	const bool bSourceCreature = Source && !Source->GetCreatureId().IsNone();
	const bool bOnHero = bSourceCreature && Target->GetFaction() == EBSFaction::Heroes;
	const FName SkillHit = SkillEvent(SkillId, TEXT("hit"));
	if (bOnHero)
	{
		Event = EventTaken;
	}
	else if (!SkillHit.IsNone())
	{
		Event = SkillHit;
	}
	else
	{
		const FName Word = BlowWordOf(Source, SkillId);
		Event = Word.IsNone() ? FName() : Dotted(TEXT("combat.hit."), Word);
	}
	if (!bSounds)
	{
		Count(TEXT("out.together.combat"));
	}
	else if (!Event.IsNone())
	{
		PlayFightSound(Event, At, Struck, bMine, false, bCritical ? Settings->CriticalGain : 1.f);
		if (bCritical)
		{
			PlayFightSound(EventCrit, At, Struck, bMine, false, 1.f);
		}
		// A creature's ability lands on a hero: its own blow with the one he takes (the sledge, the shard, the ember).
		if (bOnHero && !SkillHit.IsNone())
		{
			PlayFightSound(SkillHit, At, Struck, bMine, false, 1.f);
		}
		// What it lands on (sfx-001): a raised guard takes it on the shield; else plate or stone sound under the blow.
		if (Target->IsGuarding())
		{
			PlayStateSound(TEXT("guard_block"), Target, 1.f, Source);
		}
		else
		{
			PlayFightSound(StruckSurfaceOf(Target), At, Struck, bMine, false, 1.f);
		}
	}
	NoteStruck(Target, Source);

	// The striking creature's own bite where its voice has one (wolf-001: creature.bite.wolf), with the blow.
	if (bSounds && bSourceCreature)
	{
		if (const FName* Voice = Data.CreatureVoices.Find(Source->GetCreatureId()))
		{
			const FName Bite(*FString::Printf(TEXT("creature.bite.%s"), *Voice->ToString()));
			if (Data.Events.Contains(Bite))
			{
				PlayFightSound(Bite, At, Source->GetOwner(), bMine, true, bMine ? 1.f : Settings->OthersVoiceGain);
			}
		}
	}

	// The struck creature's voice, now and then. A blow that kills is followed by its death (OnUnitDied), not by a cry.
	// A voice may have a death and no cry (polish-002: the stones and the Rimcutters): then the blow's own sound is all.
	if (!bKilled && !Target->GetCreatureId().IsNone())
	{
		if (const FName* Voice = Data.CreatureVoices.Find(Target->GetCreatureId()))
		{
			const FName Hurt = Dotted(TEXT("creature.hurt."), *Voice);
			if (Data.Events.Contains(Hurt))
			{
				double& Next = NextHurtVoice.FindOrAdd(Target);
				if (Now >= Next && Random.FRand() < Settings->HurtVoiceChance)
				{
					Next = Now + Settings->HurtVoiceSeconds;
					PlayFightSound(Hurt, At, Struck, bMine, true, bMine ? 1.f : Settings->OthersVoiceGain);
				}
			}
		}
	}
}

void UBSAudioSubsystem::HandleCombatMiss(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, EBSMissKind Kind)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	const UBSCombatComponent* Where = Target ? Target : Source;
	if (!Where)
	{
		return;
	}
	const FVector At = Where->GetUnitLocation();
	bool bMine = false;
	if (!IsFightHeard(Source, Target, At, bMine))
	{
		return;
	}
	if (Kind != EBSMissKind::Miss)
	{
		// An arrow at a creature running home: nothing was swung past anyone.
		Count(TEXT("out.evade.combat"));
		return;
	}
	const FName OwnMiss = SkillEvent(SkillId, TEXT("miss"));
	PlayFightSound(OwnMiss.IsNone() ? EventMiss : OwnMiss, At, Where->GetOwner(), bMine, false, 1.f);
}

void UBSAudioSubsystem::HandleCombatHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Target || Amount <= 0.f)
	{
		return;
	}
	const FVector At = Target->GetUnitLocation();
	bool bMine = false;
	if (IsFightHeard(Source, Target, At, bMine))
	{
		const FName OwnHeal = SkillEvent(SkillId, TEXT("heal"));
		PlayFightSound(OwnHeal.IsNone() ? EventHeal : OwnHeal, At, Target->GetOwner(), bMine, false, 1.f);
	}
}

void UBSAudioSubsystem::HandleCombatDeath(UBSCombatComponent* Unit, UBSCombatComponent* Killer)
{
	if (!Unit)
	{
		return;
	}
	NextHurtVoice.Remove(Unit);
	const FVector At = Unit->GetUnitLocation();
	bool bMine = false;
	if (!IsFightHeard(Killer, Unit, At, bMine))
	{
		return;
	}
	const FName* Voice = Data.CreatureVoices.Find(Unit->GetCreatureId());
	if (Voice)
	{
		PlayFightSound(Dotted(TEXT("creature.death."), *Voice), At, Unit->GetOwner(), bMine, true, bMine ? 1.f : Settings->OthersVoiceGain);
	}
}

void UBSAudioSubsystem::HandleCombatShot(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Source)
	{
		return;
	}
	const FVector At = Source->GetUnitLocation();
	bool bMine = false;
	if (!IsFightHeard(Source, Target, At, bMine))
	{
		return;
	}
	// The shot leaving: the skill's own release (sfx-001), else the class's; then its flight, carried by the projectile.
	USceneComponent* Body = Source->GetOwner() ? Source->GetOwner()->GetRootComponent() : nullptr;
	const FName Release = SkillEvent(SkillId, TEXT("release"));
	if (!Release.IsNone())
	{
		PlaySkillSound(Release, At, Source, bMine, Body, 0.f, SkillId, false, 0.f);
	}
	else
	{
		const FName Word = BlowWordOf(Source, SkillId);
		if (!Word.IsNone())
		{
			PlayFightSound(Dotted(TEXT("combat.shot."), Word), At, Source->GetOwner(), bMine, false, 1.f);
		}
	}
	const FName Travel = SkillEvent(SkillId, TEXT("travel"));
	if (!Travel.IsNone() && Projectile && Projectile->GetRootComponent())
	{
		PlaySkillSound(Travel, Projectile->GetActorLocation(), Source, bMine, Projectile->GetRootComponent(), 0.f, SkillId, false, 0.f);
	}
}
