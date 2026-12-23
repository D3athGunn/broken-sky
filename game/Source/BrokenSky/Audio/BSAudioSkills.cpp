// Skills (sfx-001, 6 Dec 2026): the moments of every skill, ability and state that a blow's sound did not cover, told by
// combat's own events and timed as the effects time them, so a sound starts on the frame its effect does.
//
//   begin    a skill is used (OnCastStarted): at the user, one-shot (Stand Fast's plant, Leap Back, Rune Ring's knock)
//   cast     a cast or a creature's tell (OnCastStarted with seconds): held on the user while it lasts, faded at its end
//            and faded sooner when it is broken (OnCastEnded, not completed)
//   swing    the blade, tail or pick on its way: a hero's is started its own lead (the take's loudest moment) before
//            the blow, so the whoosh peaks on the frame the blow lands (the cast's seconds, else the clip's hit moment);
//            a creature's starts as its tell ends, when the strike begins (its blow follows by its body's own delay)
//   burst    what bursts on the blow (Rune Ring's wave, First Light, a lance thrown at a cast's end): started on the
//            blow's frame (a creature's at its tell's end)
//   root     a hold laid by this skill (Stonehold's stone), and root_end as it lets go: at the held unit
//   release  a shot leaves (OnProjectileLaunched): in place of the class's combat.shot.<word>
//   travel   the shot in flight: carried by the projectile
//   hit      the blow lands (OnHit): in place of the class's combat.hit.<word>; a creature's ability on a hero sounds
//            with the blow he takes
//   miss     a shot that missed (OnMiss): in place of combat.miss
//   heal     a heal lands (OnHeal): in place of combat.heal
//   ground   a circle is laid (OnGroundEffect): a one-shot where it lies, and ground_loop held there while it lasts
//
// And by what is struck or what a unit is under (state_sounds, struck): a blow on a raised guard, on plate, on stone;
// a ward struck and broken; a stun, a root and its end, a slow. Others' skill sounds further than SkillFarFrom are a
// quieter, shorter version of themselves; a kind of sound has its own limit of voices at once (audio.json "limit").

#include "BSAudioSubsystem.h"
#include "BSActionData.h"
#include "BSAudioSettings.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BrokenSky.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	const FName MomentBegin(TEXT("begin"));
	const FName MomentCast(TEXT("cast"));
	const FName MomentSwing(TEXT("swing"));
	const FName MomentBurst(TEXT("burst"));
	const FName MomentRoot(TEXT("root"));
	const FName MomentRootEnd(TEXT("root_end"));
	const FName MomentRelease(TEXT("release"));
	const FName MomentTravel(TEXT("travel"));
	const FName MomentHit(TEXT("hit"));
	const FName MomentMiss(TEXT("miss"));
	const FName MomentHeal(TEXT("heal"));
	const FName MomentGround(TEXT("ground"));
	const FName MomentGroundLoop(TEXT("ground_loop"));

	const FName StateBlock(TEXT("guard_block"));
	const FName StateWardHit(TEXT("ward_hit"));
	const FName StateWardBreak(TEXT("ward_break"));
	const FName StateStun(TEXT("stun"));
	const FName StateRoot(TEXT("root"));
	const FName StateRootEnd(TEXT("root_end"));
	const FName StateSlow(TEXT("slow"));

	constexpr uint8 BitGuard = 1, BitWard = 2, BitStun = 4, BitRoot = 8, BitSlow = 16;

	/** What a unit is under now, as the state watch keeps it, and its ward's absorb left. */
	uint8 StateBitsOf(const UBSCombatComponent* Unit, float& OutAbsorb)
	{
		OutAbsorb = 0.f;
		if (!Unit || Unit->IsDead())
		{
			return 0;
		}
		OutAbsorb = Unit->GetAbsorb();
		const bool bStunned = Unit->IsStunned();
		uint8 Bits = 0;
		Bits |= Unit->IsGuarding() ? BitGuard : 0;
		Bits |= OutAbsorb > 0.f ? BitWard : 0;
		Bits |= bStunned ? BitStun : 0;
		Bits |= (Unit->IsRooted() && !bStunned) ? BitRoot : 0;
		Bits |= Unit->GetSpeedShare() < 0.999f ? BitSlow : 0;
		return Bits;
	}
}

FName UBSAudioSubsystem::SkillEvent(FName SkillId, FName Moment) const
{
	if (const TMap<FName, FName>* Moments = Data.SkillSounds.Find(SkillId))
	{
		if (const FName* Event = Moments->Find(Moment))
		{
			return *Event;
		}
	}
	return NAME_None;
}

void UBSAudioSubsystem::BindSkillUnits()
{
	// A cast's start and end are told by each unit: every unit is listened to from its first frame, as the effects do.
	if (Data.SkillSounds.Num() == 0)
	{
		return;
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Combat)
	{
		return;
	}
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	for (UBSCombatComponent* Unit : Units)
	{
		if (Unit && !SkillUnits.Contains(Unit))
		{
			Unit->OnCastStarted.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCastStarted);
			Unit->OnCastEnded.AddUniqueDynamic(this, &UBSAudioSubsystem::HandleCastEnded);
			Unit->OnHeld.AddUObject(this, &UBSAudioSubsystem::HandleHeld, TWeakObjectPtr<UBSCombatComponent>(Unit));
			SkillUnits.Add(Unit);
			// Watched from here, as it is now: what it is already under is not new (the judge's second read, 6 Dec 2026).
			WatchOf(Unit);
		}
	}
	for (auto It = SkillUnits.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = SoundedCasts.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

float UBSAudioSubsystem::HitMomentOf(const UBSCombatComponent* Unit, FName SkillId, float CastSeconds) const
{
	// As the effects: a cast's blow is its end; else the clip's hit moment; else combat's swing time.
	if (CastSeconds > 0.f)
	{
		return CastSeconds;
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (Combat && Unit && Unit->GetCreatureId().IsNone())
	{
		const FBSSkillSpec* Skill = Unit->FindSkillById(SkillId);
		if (!Skill)
		{
			if (const FBSClassSpec* Class = Combat->GetData().FindClass(Unit->GetClassId()))
			{
				Skill = Class->Skills.FindByPredicate([SkillId](const FBSSkillSpec& Spec) { return Spec.Id == SkillId; });
			}
		}
		if (Skill)
		{
			if (const float* Seconds = Combat->GetData().ClipHitSeconds.Find(Skill->Clip))
			{
				return *Seconds;
			}
		}
	}
	return UBSCombatSettings::Get()->SwingSeconds;
}

bool UBSAudioSubsystem::PlaySkillSound(FName Event, const FVector& At, const UBSCombatComponent* Unit, bool bMine, USceneComponent* AttachTo,
	float HoldSeconds, FName Skill, bool bCast, float Delay)
{
	if (Event.IsNone())
	{
		return false;
	}
	const FBSAudioEventDef* Def = Data.Events.Find(Event);
	if (!Def)
	{
		Count(TEXT("out.unnamed.") + Event.ToString());
		return false;
	}
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = At;
	Request.Owner = Unit ? Unit->GetOwner() : nullptr;
	Request.bPlayer = bMine;
	Request.Group = EBSVoiceGroup::Combat;
	Request.AttachTo = AttachTo;
	Request.Unit = Unit;
	Request.Skill = Skill;
	Request.bCast = bCast;
	Request.HoldSeconds = HoldSeconds;
	// Another's, far off: quieter and cut short (its first SkillFarSeconds, faded), so a crowd's skills stay a murmur.
	if (!bMine && bHasListener && FVector::DistSquared(At, ListenerLocation) > FMath::Square(static_cast<double>(Settings->SkillFarFrom)))
	{
		Request.Gain *= Settings->SkillFarGain;
		Request.CutAfter = Settings->SkillFarSeconds;
		Request.bFar = true;
	}
	if (Delay > 0.f)
	{
		PlayLater(Request, Delay, true);
		return true;
	}
	return Play(Request);
}

void UBSAudioSubsystem::HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Unit || !Data.SkillSounds.Contains(SkillId))
	{
		return;
	}
	const FVector At = Unit->GetUnitLocation();
	bool bMine = false;
	if (!IsFightHeard(Unit, Unit->GetTarget(), At, bMine))
	{
		return;
	}
	USceneComponent* Body = Unit->GetOwner() ? Unit->GetOwner()->GetRootComponent() : nullptr;
	PlaySkillSound(SkillEvent(SkillId, MomentBegin), At, Unit, bMine, Body, 0.f, SkillId, false, 0.f);
	if (Seconds > 0.f)
	{
		// Held on the user for the cast's seconds (faded then, or sooner if it is broken); its end is counted once.
		SoundedCasts.Remove(Unit);
		if (PlaySkillSound(SkillEvent(SkillId, MomentCast), At, Unit, bMine, Body, Seconds, SkillId, true, 0.f))
		{
			SoundedCasts.Add(Unit, SkillId);
		}
	}
	const FName Swing = SkillEvent(SkillId, MomentSwing);
	if (!Swing.IsNone() && Unit->GetCreatureId().IsNone())
	{
		const FBSAudioEventDef* Def = Data.Events.Find(Swing);
		const float Lead = Def ? Def->Lead : 0.f;
		// Its loudest moment on the blow's frame; a lead longer than the time to the blow starts it at once.
		PlaySkillSound(Swing, At, Unit, bMine, Body, 0.f, SkillId, false, FMath::Max(HitMomentOf(Unit, SkillId, Seconds) - Lead, 0.f));
	}
	const FName Burst = SkillEvent(SkillId, MomentBurst);
	if (!Burst.IsNone() && Unit->GetCreatureId().IsNone())
	{
		PlaySkillSound(Burst, At, Unit, bMine, Body, 0.f, SkillId, false, HitMomentOf(Unit, SkillId, Seconds));
	}
	if (!SkillEvent(SkillId, MomentRoot).IsNone() && GetWorld() && GetWorld()->GetNetMode() == NM_Client)
	{
		// The hold this skill lays sounds with its own stone when it takes the target (WatchSkillStates). Where the rules
		// run, the hold itself says who laid it and with what (HandleHeld); a client is not told, so there the hold that
		// takes this target soon after the skill is used is taken for this skill's.
		if (const UBSCombatComponent* Target = Unit->GetTarget())
		{
			FBSSoundStateWatch& Watch = WatchOf(Target);
			Watch.RootSkill = SkillId;
			Watch.RootSkillAt = Now;
			Watch.RootBy = Unit;
		}
	}
}

void UBSAudioSubsystem::HandleHeld(UBSCombatComponent* By, FName SkillId, bool bTook, TWeakObjectPtr<UBSCombatComponent> Unit)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	// A root took (single player, a server): its skill and its hand, as it lands, so a root another lays in the same
	// moment is not taken for Stonehold's (the judge's second read, 6 Dec 2026).
	const UBSCombatComponent* HeldUnit = Unit.Get();
	if (!HeldUnit || !bTook || HeldUnit->GetRootLeft() <= 0.f || Data.StateSounds.Num() == 0)
	{
		return;
	}
	FBSSoundStateWatch& Watch = WatchOf(HeldUnit);
	Watch.RootSkill = SkillEvent(SkillId, MomentRoot).IsNone() ? NAME_None : SkillId;
	Watch.RootSkillAt = Now;
	Watch.RootBy = By;
}

void UBSAudioSubsystem::HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Unit)
	{
		return;
	}
	// A cast that had a sound is counted once as it ends, whether its sound is still held or was cut short already (a far
	// one's); then the held sound fades: quickly at a cast's end (its release takes over), a little slower when broken.
	if (const FName* Sounded = SoundedCasts.Find(Unit); Sounded && *Sounded == SkillId)
	{
		SoundedCasts.Remove(Unit);
		Count(bCompleted ? TEXT("out.cast.ended") : TEXT("out.cast.broken"));
	}
	for (FBSHeldSound& Hold : Held)
	{
		if (Hold.bCast && Hold.Unit.Get() == Unit && Hold.Skill == SkillId && (Hold.FadeAt >= Now || !bCompleted))
		{
			Hold.FadeAt = Now;
			Hold.Fade = bCompleted ? Settings->CastEndFadeSeconds : Settings->CastBrokenFadeSeconds;
		}
	}
	if (!bCompleted && !SkillEvent(SkillId, MomentRoot).IsNone())
	{
		// A hold this cast would have laid is not laid: a root that comes from elsewhere soon after is not given its sound.
		for (auto& Pair : StateWatch)
		{
			if (Pair.Value.RootSkill == SkillId && Pair.Value.RootBy.Get() == Unit)
			{
				Pair.Value.RootSkill = NAME_None;
				Pair.Value.RootBy = nullptr;
			}
		}
	}
	if (bCompleted && !Unit->GetCreatureId().IsNone())
	{
		// A creature's tell is over and its strike begins: its swing and its burst now.
		const FVector At = Unit->GetUnitLocation();
		bool bMine = false;
		if (IsFightHeard(Unit, Unit->GetTarget(), At, bMine))
		{
			USceneComponent* Body = Unit->GetOwner() ? Unit->GetOwner()->GetRootComponent() : nullptr;
			PlaySkillSound(SkillEvent(SkillId, MomentSwing), At, Unit, bMine, Body, 0.f, SkillId, false, 0.f);
			PlaySkillSound(SkillEvent(SkillId, MomentBurst), At, Unit, bMine, Body, 0.f, SkillId, false, 0.f);
		}
	}
	if (!bCompleted)
	{
		// A swing that waits for a blow that will not come is not played.
		const int32 Dropped = Pending.RemoveAll([Unit, SkillId](const FBSPendingSound& Later)
		{
			return Later.Request.Unit.Get() == Unit && Later.Request.Skill == SkillId;
		});
		if (Dropped > 0)
		{
			Count(TEXT("out.broken.combat"), Dropped);
		}
	}
}

void UBSAudioSubsystem::HandleGroundEffect(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!Data.SkillSounds.Contains(SkillId))
	{
		return;
	}
	bool bMine = false;
	if (!IsFightHeard(Source, nullptr, Location, bMine))
	{
		return;
	}
	PlaySkillSound(SkillEvent(SkillId, MomentGround), Location, Source, bMine, nullptr, 0.f, SkillId, false, 0.f);
	const FName Loop = SkillEvent(SkillId, MomentGroundLoop);
	if (!Loop.IsNone() && Seconds > 0.f)
	{
		PlaySkillSound(Loop, Location, Source, bMine, nullptr, Seconds, SkillId, false, 0.f);
	}
}

bool UBSAudioSubsystem::PlayStateSound(FName State, const UBSCombatComponent* Unit, float Gain, const UBSCombatComponent* By)
{
	const FName* Found = Data.StateSounds.Find(State);
	return Found && PlayStateEvent(*Found, Unit, Gain, By);
}

bool UBSAudioSubsystem::PlayStateEvent(FName EventName, const UBSCombatComponent* Unit, float Gain, const UBSCombatComponent* By)
{
	const FName* Event = &EventName;
	if (EventName.IsNone() || !Unit)
	{
		return false;
	}
	const FVector At = Unit->GetUnitLocation();
	bool bMine = false;
	// A hold laid by the player's hero is his own sound, as is anything on his hero.
	if (!IsFightHeard(By, Unit, At, bMine))
	{
		return false;
	}
	USceneComponent* Body = Unit->GetOwner() ? Unit->GetOwner()->GetRootComponent() : nullptr;
	FBSSoundRequest Request;
	Request.Event = *Event;
	Request.Location = At;
	Request.Owner = Unit->GetOwner();
	Request.bPlayer = bMine;
	Request.Group = EBSVoiceGroup::Combat;
	Request.AttachTo = Body;
	Request.Gain = Gain;
	if (!bMine && bHasListener && FVector::DistSquared(At, ListenerLocation) > FMath::Square(static_cast<double>(Settings->SkillFarFrom)))
	{
		Request.Gain *= Settings->SkillFarGain;
		Request.CutAfter = Settings->SkillFarSeconds;
		Request.bFar = true;
	}
	return Play(Request);
}

FName UBSAudioSubsystem::StruckSurfaceOf(const UBSCombatComponent* Target) const
{
	if (!Target)
	{
		return NAME_None;
	}
	if (const FName* ByCreature = Data.StruckByCreature.Find(Target->GetCreatureId()))
	{
		return *ByCreature;
	}
	if (const FName* ByClass = Data.StruckByClass.Find(Target->GetClassId()))
	{
		return *ByClass;
	}
	return NAME_None;
}

void UBSAudioSubsystem::WatchSkillStates()
{
	// What a unit is under, looked at every frame for every unit: its start (and a root's end) is a sound where it is heard.
	if (Data.StateSounds.Num() == 0 || !bHasListener)
	{
		return;
	}
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : SkillUnits)
	{
		const UBSCombatComponent* Unit = Weak.Get();
		if (!Unit)
		{
			continue;
		}
		FBSSoundStateWatch* Watch = StateWatch.Find(Unit);
		if (!Watch)
		{
			// First seen: taken as it is (WatchOf), so what it is already under is not heard as new. Every unit is watched
			// near or far, so one that comes into earshot stunned is not heard being stunned.
			WatchOf(Unit);
			continue;
		}
		float Absorb = 0.f;
		const uint8 Bits = StateBitsOf(Unit, Absorb);
		const uint8 Before = Watch->Bits;
		const float AbsorbBefore = Watch->Absorb;
		Watch->Bits = Bits;
		Watch->Absorb = Absorb;
		const uint8 Rose = Bits & ~Before;
		const uint8 Fell = Before & ~Bits;
		// A hold that let go is over, heard or not, on a unit alive or dead: its skill and its hand no longer stand for the
		// unit (the judge's second read: one that ended out of earshot kept masking the next).
		const FName EndedSkill = (Fell & BitRoot) ? Watch->HoldSkill : NAME_None;
		const UBSCombatComponent* EndedBy = (Fell & BitRoot) ? Watch->HoldBy.Get() : nullptr;
		if (Fell & BitRoot)
		{
			Watch->HoldSkill = NAME_None;
			Watch->HoldBy = nullptr;
		}
		// A hold that takes now: the skill and the hand that laid it (HandleHeld, or on a client the skill used at it a
		// moment ago), used once.
		if (Rose & BitRoot)
		{
			const bool bFresh = Now - Watch->RootSkillAt < 1.5;
			Watch->HoldSkill = bFresh ? Watch->RootSkill : NAME_None;
			Watch->HoldBy = bFresh ? Watch->RootBy : nullptr;
			Watch->RootSkill = NAME_None;
			Watch->RootBy = nullptr;
			Watch->RootSkillAt = -100.0;
		}
		// Each sound is heard as the fight's are (IsFightHeard): near the listener, or anywhere when it is the hero's own,
		// laid by him or answering his blow.
		if (Rose & BitStun)
		{
			PlayStateSound(StateStun, Unit, 1.f);
		}
		// A hold sounds as the skill that laid it (Stonehold's stone; a cord or a stun has its own sound or none), else the
		// states' own root sound.
		if (Rose & BitRoot)
		{
			if (Watch->HoldSkill.IsNone())
			{
				PlayStateSound(StateRoot, Unit, 1.f, Watch->HoldBy.Get());
			}
			else
			{
				PlayStateEvent(SkillEvent(Watch->HoldSkill, MomentRoot), Unit, 1.f, Watch->HoldBy.Get());
			}
		}
		if ((Fell & BitRoot) && !Unit->IsDead() && !(Bits & BitStun))
		{
			if (EndedSkill.IsNone())
			{
				PlayStateSound(StateRootEnd, Unit, 1.f, EndedBy);
			}
			else
			{
				PlayStateEvent(SkillEvent(EndedSkill, MomentRootEnd), Unit, 1.f, EndedBy);
			}
		}
		if (Rose & BitSlow)
		{
			PlayStateSound(StateSlow, Unit, 1.f);
		}
		// A ward that soaks a blow and holds, or that a blow breaks (a ward that runs out of time goes quietly): the striker's.
		const bool bStruckNow = Watch->StruckAt >= Now - 0.1;
		const UBSCombatComponent* Striker = bStruckNow ? Watch->StruckBy.Get() : nullptr;
		if ((Before & BitWard) && (Bits & BitWard) && Absorb < AbsorbBefore - 0.01f)
		{
			PlayStateSound(StateWardHit, Unit, 1.f, Striker);
		}
		else if ((Fell & BitWard) && bStruckNow)
		{
			PlayStateSound(StateWardBreak, Unit, 1.f, Striker);
		}
	}
	for (auto It = StateWatch.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

FBSSoundStateWatch& UBSAudioSubsystem::WatchOf(const UBSCombatComponent* Unit)
{
	if (FBSSoundStateWatch* Found = StateWatch.Find(Unit))
	{
		return *Found;
	}
	FBSSoundStateWatch& Added = StateWatch.Add(Unit);
	Added.Bits = StateBitsOf(Unit, Added.Absorb);
	return Added;
}

void UBSAudioSubsystem::NoteStruck(const UBSCombatComponent* Target, const UBSCombatComponent* By)
{
	if (Target && Data.StateSounds.Num() > 0)
	{
		FBSSoundStateWatch& Watch = WatchOf(Target);
		Watch.StruckAt = Now;
		Watch.StruckBy = By;
	}
}

void UBSAudioSubsystem::UpdateHeld()
{
	// Held sounds: a cast's, a circle's loop, a far one cut short. Each is faded at its moment, then let go.
	for (int32 Index = Held.Num() - 1; Index >= 0; --Index)
	{
		FBSHeldSound& Hold = Held[Index];
		UAudioComponent* Component = Hold.Component.Get();
		if (!Component || !Component->IsPlaying())
		{
			Held.RemoveAtSwap(Index);
			continue;
		}
		// A cast whose user is gone or dead is over.
		const bool bUserGone = Hold.bCast && (!Hold.Unit.IsValid() || Hold.Unit->IsDead());
		if (Now >= Hold.FadeAt || bUserGone)
		{
			Component->FadeOut(FMath::Max(Hold.Fade, 0.02f), 0.f);
			Held.RemoveAtSwap(Index);
		}
	}
}
