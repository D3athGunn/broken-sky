// Creatures: hoof falls of the bodies on a mount's skeleton (boar, sheep, stag) and the tell of a rush, for the
// creatures near the player's hero only.

#include "BSAudioSubsystem.h"
#include "BSCombatSettings.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSActionAnimator.h"
#include "BrokenSky.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

namespace
{
	const FName CreatureEventStep(TEXT("creature.step"));
	const FName CreatureEventPaw(TEXT("creature.paw"));
	const FName CreatureEventTell(TEXT("creature.tell"));
	const FName CreatureEventRush(TEXT("creature.rush"));
	const FName CreatureEventDeath(TEXT("creature.death"));
	const FName CreatureGaitWalk(TEXT("walk"));
	const FName CreatureGaitGallop(TEXT("gallop"));
	const FName CreatureGaitPaw(TEXT("paw"));

	/** As in BSAudioFootsteps.cpp: a stride that went from Previous to Current passed Marker. */
	bool CreatureStridePassed(float Previous, float Current, float Marker)
	{
		const float Step = FMath::Frac(Current - Previous + 1.f);
		if (Step <= 0.f || Step > 0.95f)
		{
			return false;
		}
		const float ToMarker = FMath::Frac(Marker - Previous + 1.f);
		return ToMarker > 0.f ? ToMarker <= Step : false;
	}
}

void UBSAudioSubsystem::RefreshCreatures()
{
	for (FBSCreatureSounds& State : Creatures)
	{
		State.bSeen = false;
	}
	const UBSCreatureSubsystem* Zoo = (Settings->bCreatures && bHasListener) ? UBSCreatureSubsystem::Get(this) : nullptr;
	if (!Zoo)
	{
		Creatures.Reset();
		return;
	}
	TArray<ABSCreature*> Near;
	Zoo->GetCreaturesNear(ListenerLocation, Settings->CreatureRadius, Near);
	for (ABSCreature* Creature : Near)
	{
		if (!Creature)
		{
			continue;
		}
		FBSCreatureSounds* State = Creatures.FindByPredicate([Creature](const FBSCreatureSounds& Known) { return Known.Creature.Get() == Creature; });
		if (!State)
		{
			// New in earshot: nothing sounds for what it already does.
			State = &Creatures.AddDefaulted_GetRef();
			State->Creature = Creature;
			State->LastRush = static_cast<uint8>(Creature->GetRushPhase());
			State->bWasDead = Creature->GetState() == EBSCreatureState::Dead;
			State->LastState = static_cast<uint8>(Creature->GetState());
			const FName Id = Creature->GetCreatureId();
			for (const FBSCreatureLook& Row : UBSCombatSettings::Get()->CreatureLooks)
			{
				if (Row.Id == Id)
				{
					State->Clips = Row.Clips;
					break;
				}
			}
		}
		State->bSeen = true;
	}
	Creatures.RemoveAllSwap([](const FBSCreatureSounds& State) { return !State.bSeen || !State.Creature.IsValid(); });
}

void UBSAudioSubsystem::HearHowls()
{
	const UBSCreatureSubsystem* Zoo = (Settings->bCreatures && bHasListener) ? UBSCreatureSubsystem::Get(this) : nullptr;
	if (!Zoo)
	{
		HowlsHeard.Reset();
		return;
	}
	TArray<ABSCreature*> Near;
	Zoo->GetCreaturesNear(ListenerLocation, Settings->HowlRadius, Near);
	TMap<TWeakObjectPtr<const ABSCreature>, uint8> InEarshot;
	for (const ABSCreature* Creature : Near)
	{
		const FName* Voice = Creature ? Data.CreatureVoices.Find(Creature->GetCreatureId()) : nullptr;
		if (!Voice)
		{
			continue;
		}
		const uint8 Howls = Creature->GetHowlCount();
		const uint8* Before = HowlsHeard.Find(Creature);
		InEarshot.Add(Creature, Howls);
		if (!Before || *Before == Howls)
		{
			continue;   // new in earshot: nothing sounds for what it already did
		}
		const FName Howl(*FString::Printf(TEXT("creature.howl.%s"), *Voice->ToString()));
		if (!Data.Events.Contains(Howl))
		{
			continue;
		}
		// At most so many at once over the whole world, each a little after the last; one more is dropped.
		HowlStarts.RemoveAll([this](double Began) { return Now - Began >= Settings->HowlHeardSeconds; });
		double Last = -1.e9;
		for (const double Began : HowlStarts)
		{
			Last = FMath::Max(Last, Began);
		}
		if (HowlStarts.Num() >= Settings->HowlsAtOnce || Now - Last < Settings->HowlGapSeconds)
		{
			Count(TEXT("creature.howl.dropped"));
			continue;
		}
		if (PlayIfKnown(Howl, Creature, true))
		{
			HowlStarts.Add(Now);
			Count(TEXT("creature.howl"));
		}
	}
	HowlsHeard = MoveTemp(InEarshot);
}

bool UBSAudioSubsystem::PlayIfKnown(FName Event, const ABSCreature* Creature, bool bNoLimit)
{
	// A voice the sound set does not have yet (a grunt, a squeal): it plays the day the data names it.
	if (!Creature || !Data.Events.Contains(Event))
	{
		return false;
	}
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = Creature->GetActorLocation();
	Request.Owner = Creature;
	Request.bPlayer = false;
	Request.bCreature = true;
	Request.bNoLimit = bNoLimit;
	Request.Group = EBSVoiceGroup::Other;
	return Play(Request);
}

void UBSAudioSubsystem::UpdateCreature(FBSCreatureSounds& State, float DeltaTime)
{
	const ABSCreature* Creature = State.Creature.Get();
	if (!Creature)
	{
		return;
	}
	const FVector At = Creature->GetActorLocation();
	const FVector Feet = At - FVector(0.f, 0.f, Creature->GetSimpleCollisionHalfHeight());
	State.Distance = static_cast<float>(FVector::Dist(At, ListenerLocation));
	const FBSMountHoofTimes* Times = State.Clips.IsNone() ? nullptr : Data.Mounts.Find(State.Clips);

	const bool bDead = Creature->GetState() == EBSCreatureState::Dead;
	if (bDead && !State.bWasDead)
	{
		PlayIfKnown(CreatureEventDeath, Creature, false);
	}
	State.bWasDead = bDead;

	// Its own voice where the sound set has one (wolf-001: creature.growl.wolf): a growl as it warns someone off or
	// turns on them. (Its howl is heard from further: HearHowls.)
	const FName* Voice = Data.CreatureVoices.Find(Creature->GetCreatureId());
	const EBSCreatureState StateNow = Creature->GetState();
	const EBSCreatureState Before = static_cast<EBSCreatureState>(State.LastState);
	if (Voice && !bDead && StateNow != Before && (StateNow == EBSCreatureState::Warn || (StateNow == EBSCreatureState::Fight && Before != EBSCreatureState::Warn)))
	{
		const FName Growl(*FString::Printf(TEXT("creature.growl.%s"), *Voice->ToString()));
		if (PlayIfKnown(Growl, Creature, false))
		{
			Count(TEXT("creature.growl"));
		}
	}
	State.LastState = static_cast<uint8>(StateNow);

	// ---- The tell of a rush: it paws the ground at the times its clip has, and that is never dropped by a limit.
	const EBSRushPhase Rush = Creature->GetRushPhase();
	const EBSRushPhase LastRush = static_cast<EBSRushPhase>(State.LastRush);
	if (Rush == EBSRushPhase::Tell)
	{
		if (LastRush != EBSRushPhase::Tell)
		{
			State.TellSeconds = 0.f;
			State.NextPaw = 0;
			Count(TEXT("rush.tell"));
			PlayIfKnown(CreatureEventTell, Creature, true);
		}
		else
		{
			State.TellSeconds += DeltaTime;
		}
		static const TArray<float> DefaultPaws = { 0.22f, 0.52f };
		const TArray<float>& Paws = (Times && Times->TellPaws.Num() > 0) ? Times->TellPaws : DefaultPaws;
		while (State.NextPaw < Paws.Num() && State.TellSeconds >= Paws[State.NextPaw])
		{
			FBSSoundRequest Request;
			Request.Event = CreatureEventPaw;
			Request.Gait = CreatureGaitPaw;
			Request.Location = Feet + Creature->GetActorForwardVector() * 50.f;
			Request.Surface = SurfaceUnder(Request.Location, Creature);
			Request.Owner = Creature;
			Request.bPlayer = false;
			Request.bCreature = true;
			Request.bNoLimit = true;
			Request.Group = EBSVoiceGroup::Hooves;
			Play(Request);
			++State.NextPaw;
		}
	}
	else if (Rush == EBSRushPhase::Rush && LastRush != EBSRushPhase::Rush)
	{
		Count(TEXT("rush.go"));
		PlayIfKnown(CreatureEventRush, Creature, true);
	}
	State.LastRush = static_cast<uint8>(Rush);

	// ---- Hoof falls, as a mount's: the stride's phase and the hoof-down times of the gait that leads.
	const USkeletalMeshComponent* Mesh = Creature->GetMesh();
	const IBSActionAnimator* Animator = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
	FBSAnimGait Stride;
	const FBSAnimGait* Anim = (Animator && Animator->GetGait(Stride) && Stride.bMount) ? &Stride : nullptr;
	if (!Anim || !Times || bDead)
	{
		State.LastPhase = -1.f;
		return;
	}
	const float Phase = Anim->Phase;
	const bool bRushing = Rush == EBSRushPhase::Rush;
	FName Gait(TEXT("Walk"));
	float Best = Anim->WalkWeight;
	if (Anim->TrotWeight > Best) { Best = Anim->TrotWeight; Gait = TEXT("Trot"); }
	if (Anim->GallopWeight > Best) { Best = Anim->GallopWeight; Gait = TEXT("Gallop"); }
	if (Anim->BackWeight > Best) { Best = Anim->BackWeight; Gait = TEXT("Back"); }
	const TArray<float>* Phases = nullptr;
	if (bRushing)
	{
		Phases = Times->GaitPhases.Find(TEXT("Charge"));
	}
	if (!Phases)
	{
		Phases = Times->GaitPhases.Find(Gait);
	}
	if (!Phases && Gait == TEXT("Walk"))
	{
		Phases = Times->GaitPhases.Find(TEXT("WalkLoose"));	// a creature's own walk
	}
	const float Speed = static_cast<float>(Creature->GetVelocity().Size2D());
	if (Phases && State.LastPhase >= 0.f && (1.f - Anim->IdleWeight) >= Settings->MinGaitWeight && Speed >= Settings->MinStepSpeed)
	{
		int32 Landed = 0;
		for (const float Marker : *Phases)
		{
			Landed += CreatureStridePassed(State.LastPhase, Phase, Marker) ? 1 : 0;
		}
		if (Landed > 0)
		{
			const FName SoundGait = (bRushing || Gait == TEXT("Gallop")) ? CreatureGaitGallop : CreatureGaitWalk;
			Count(FString(TEXT("falls.creature.")) + SoundGait.ToString(), Landed);
			FBSSoundRequest Request;
			Request.Event = CreatureEventStep;
			Request.Gait = SoundGait;
			Request.Location = Feet;
			// A creature in a ford splashes as a mount does.
			const FName Wet = WaterSurfaceAt(Feet);
			Request.Surface = Wet.IsNone() ? SurfaceUnder(Feet, Creature) : Wet;
			Request.Owner = Creature;
			Request.bPlayer = false;
			Request.bCreature = true;
			Request.Gain = (bRushing ? Settings->RushHoofGain : 1.f) * (Landed > 1 ? Settings->MergedHoofGain : 1.f);
			Request.Group = EBSVoiceGroup::Hooves;
			Play(Request);
		}
	}
	State.LastPhase = Phase;
}
