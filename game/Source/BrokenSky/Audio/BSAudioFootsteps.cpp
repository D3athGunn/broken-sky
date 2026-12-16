// Steps, hooves, jumps and the mount's own sounds: read from what the animation mixers show, for the player's hero
// and for the AI players in earshot.

#include "BSAudioSubsystem.h"
#include "BSGlideComponent.h"
#include "BSActionAnimator.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	const FName EventHeroStep(TEXT("hero.step"));
	const FName EventHeroJump(TEXT("hero.jump"));
	const FName EventHeroLand(TEXT("hero.land"));
	const FName EventHeroCloth(TEXT("hero.cloth"));
	const FName EventHeroArmour(TEXT("hero.armour"));
	const FName EventMountStep(TEXT("mount.step"));
	const FName EventMountSnort(TEXT("mount.snort"));
	const FName EventMountWhinny(TEXT("mount.whinny"));
	const FName EventMountAppear(TEXT("mount.appear"));
	const FName EventMountGetOn(TEXT("mount.get_on"));
	const FName EventMountGetOff(TEXT("mount.get_off"));

	const FName GaitWalk(TEXT("walk"));
	const FName GaitRun(TEXT("run"));
	const FName GaitGallop(TEXT("gallop"));

	/**
	 * True when a stride that went from Previous to Current (both 0 to 1, forwards, wrapping at 1) passed Marker.
	 * The mixers only ever move a stride forwards, so nearly a whole stride in one frame is a very long frame (a
	 * picture being taken, a loaded machine), and every boot that landed in it is heard; the last twentieth is
	 * taken for rounding the other way and passes nothing.
	 */
	bool Passed(float Previous, float Current, float Marker)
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

void UBSAudioSubsystem::UpdatePlayer()
{
	const UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;

	if (Hero != PlayerHero.Get() || Controller != ListenerController.Get())
	{
		PlayerHero = Hero;
		PlayerGlide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
		ListenerController = Controller;
		if (Controller)
		{
			// Distance is heard from the hero, direction from the camera: his own steps are as near with the camera far out.
			if (Hero && Settings->bListenAtHero)
			{
				Controller->SetAudioListenerAttenuationOverride(Hero->GetRootComponent(), FVector::ZeroVector);
			}
			else
			{
				Controller->ClearAudioListenerAttenuationOverride();
			}
		}
		NextHeardRefresh = 0.0;
	}

	if (Hero)
	{
		ListenerLocation = Hero->GetActorLocation();
		bHasListener = true;
	}
	else if (Controller && Controller->PlayerCameraManager)
	{
		ListenerLocation = Controller->PlayerCameraManager->GetCameraLocation();
		bHasListener = true;
	}
	else
	{
		bHasListener = false;
	}
}

void UBSAudioSubsystem::RefreshHeard()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FBSHeroSounds& State : Heard)
	{
		State.bSeen = false;
	}
	const ACharacter* Player = PlayerHero.Get();
	const float Earshot = FMath::Max(Settings->AIStepRadius, Settings->AIMountRadius);
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		ABSHeroCharacter* Hero = *It;
		const bool bPlayer = (Hero == Player);
		const float Distance = bHasListener ? static_cast<float>(FVector::Dist(Hero->GetActorLocation(), ListenerLocation)) : 0.f;
		if (!bPlayer && (!bHasListener || Distance > Earshot))
		{
			continue;
		}
		FBSHeroSounds* State = Heard.FindByPredicate([Hero](const FBSHeroSounds& Known) { return Known.Hero.Get() == Hero; });
		if (!State)
		{
			// New in earshot: nothing sounds for what it already is (a mount it sits on did not just appear).
			State = &Heard.AddDefaulted_GetRef();
			State->Hero = Hero;
			State->LastMountState = Hero->GetMountComponent()->GetState();
			State->NextSnort = Now + Random.FRandRange(Settings->SnortMinSeconds, Settings->SnortMaxSeconds);
			const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
			State->bWasInAir = State->bMountWasInAir = Move && Move->IsFalling();
		}
		State->bSeen = true;
		State->bPlayer = bPlayer;
		State->Distance = Distance;
	}
	Heard.RemoveAllSwap([](const FBSHeroSounds& State) { return !State.bSeen || !State.Hero.IsValid(); });
}

void UBSAudioSubsystem::UpdateHero(FBSHeroSounds& State, float DeltaTime)
{
	ABSHeroCharacter* Hero = State.Hero.Get();
	if (!Hero)
	{
		return;
	}
	if (!State.bPlayer && bHasListener)
	{
		State.Distance = static_cast<float>(FVector::Dist(Hero->GetActorLocation(), ListenerLocation));
	}

	const EBSMountState MountState = Hero->GetMountComponent()->GetState();
	if (MountState != State.LastMountState)
	{
		OnMountState(State, Hero, MountState);
		State.LastMountState = MountState;
	}

	if (MountState == EBSMountState::OnFoot)
	{
		const USkeletalMeshComponent* Mesh = Hero->GetMesh();
		const IBSActionAnimator* Animator = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
		FBSAnimGait Stride;
		UpdateOnFoot(State, Hero, (Animator && Animator->GetGait(Stride) && !Stride.bMount) ? &Stride : nullptr, DeltaTime);
		State.LastMountPhase = -1.f;
		State.bMountWasInAir = false;
	}
	else
	{
		UpdateMounted(State, Hero, DeltaTime);
		State.LastPhase = -1.f;
		State.LastIdleWeight = 1.f;
		State.bWasInAir = false;
	}
}

// ------------------------------------------------------------------------------------------------ on foot

FVector UBSAudioSubsystem::BootLocation(const ABSHeroCharacter* Hero, bool bLeft) const
{
	const USkeletalMeshComponent* Mesh = Hero->GetMesh();
	const FName Bone = bLeft ? Settings->LeftFootBone : Settings->RightFootBone;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (Mesh && !Bone.IsNone() && Mesh->GetBoneIndex(Bone) != INDEX_NONE)
	{
		// The boot's place on the map, at the height of the ground under the capsule (the ankle is above the sole).
		const FVector At = Mesh->GetSocketLocation(Bone);
		return FVector(At.X, At.Y, Feet.Z);
	}
	return Feet + Hero->GetActorRightVector() * (bLeft ? -Settings->FootSideOffset : Settings->FootSideOffset);
}

void UBSAudioSubsystem::UpdateOnFoot(FBSHeroSounds& State, ABSHeroCharacter* Hero, const FBSAnimGait* Anim, float DeltaTime)
{
	const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const bool bInAir = Move && Move->IsFalling();
	const FVector Velocity = Hero->GetVelocity();
	const float Speed = static_cast<float>(Velocity.Size2D());
	const bool bInEarshot = State.bPlayer || State.Distance <= Settings->AIStepRadius;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());

	auto Simple = [&](FName Event, float Gain = 1.f)
	{
		FBSSoundRequest Request;
		Request.Event = Event;
		Request.Location = Feet;
		Request.Owner = Hero;
		Request.bPlayer = State.bPlayer;
		Request.Gain = Gain;
		Request.Group = EBSVoiceGroup::Other;
		Play(Request);
	};
	auto Rustle = [&]()
	{
		if (Now >= State.NextCloth && bInEarshot)
		{
			State.NextCloth = Now + Settings->ClothMinInterval;
			Simple(Settings->PlateClasses.Contains(Hero->Identity.ClassId) ? EventHeroArmour : EventHeroCloth);
		}
	};

	// Afloat he makes no step, no jump and no landing: his strokes are the water's own events.
	const UBSSwimComponent* Swim = Hero->GetSwimComponent();
	if (Settings->bWater && Swim && Swim->IsSwimming())
	{
		State.bWasInAir = false;
		State.AirSeconds = 0.f;
		State.LastPhase = -1.f;
		State.LastIdleWeight = 1.f;
		return;
	}
	// Water at his feet: a step is a step in water, and a landing is the splash the water itself reports.
	const FName Wet = WaterSurfaceOf(Hero);

	// The jump and the landing.
	if (bInAir && !State.bWasInAir)
	{
		State.AirSeconds = 0.f;
		// A jump, not a walk off a ledge: he rises, or (seen late, in a long frame) the movement says he jumped.
		if ((Velocity.Z > Settings->JumpMinRiseSpeed || Hero->JumpCurrentCount > 0) && bInEarshot)
		{
			Simple(EventHeroJump);
		}
	}
	if (bInAir)
	{
		State.AirSeconds += DeltaTime;
	}
	else if (State.bWasInAir && State.AirSeconds >= Settings->MinAirSeconds && bInEarshot && !IsGlideLanding(Hero) && Wet.IsNone())
	{
		// A glide's landing has its own sound (glider.land, from the glide's end): the jump's thud stays out of it.
		Simple(EventHeroLand);
	}
	State.bWasInAir = bInAir;

	// Steps: one as each boot lands, read from the stride's phase.
	if (Anim)
	{
		const float Phase = Anim->Phase;
		// Coming out of standing the mixer sets the phase to where the gait is entered: that frame walks nowhere.
		const bool bStriding = !bInAir && Speed >= Settings->MinStepSpeed && State.LastIdleWeight < 0.9f && State.LastPhase >= 0.f;
		if (bStriding && bInEarshot)
		{
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				const bool bLeft = (Foot == 0);
				if (Passed(State.LastPhase, Phase, bLeft ? Settings->LeftBootPhase : Settings->RightBootPhase))
				{
					FBSSoundRequest Request;
					Request.Event = EventHeroStep;
					Request.Gait = Speed >= Settings->RunStepSpeed ? GaitRun : GaitWalk;
					Request.Location = BootLocation(Hero, bLeft);
					Request.Surface = Wet.IsNone() ? SurfaceUnder(Request.Location, Hero) : Wet;
					Request.Owner = Hero;
					Request.bPlayer = State.bPlayer;
					Request.Group = EBSVoiceGroup::Steps;
					Play(Request);
					if (OnFootfall.IsBound())
					{
						FBSFootfall Fall;
						Fall.Hero = Hero;
						Fall.bPlayer = State.bPlayer;
						Fall.Surface = Request.Surface;
						Fall.Gait = Request.Gait;
						Fall.Num = 1;
						Fall.Places[0] = Request.Location;
						OnFootfall.Broadcast(Fall);
					}
				}
			}
		}
		if (State.LastIdleWeight > 0.9f && Anim->IdleWeight <= 0.9f && Speed >= Settings->MinStepSpeed && !bInAir)
		{
			Rustle();	// a start from standing
		}
		State.LastPhase = Phase;
		State.LastIdleWeight = Anim->IdleWeight;
	}
	else
	{
		State.LastPhase = -1.f;
	}

	if (!bInAir && Speed >= Settings->ClothTurnMinSpeed && FMath::Abs(Hero->GetTurnRate()) >= Settings->ClothTurnRate)
	{
		Rustle();	// a sharp turn at speed
	}
}

// ------------------------------------------------------------------------------------------------ mounted

FVector UBSAudioSubsystem::HoofLocation(const ABSHeroCharacter* Hero, int32 Leg) const
{
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const USkeletalMeshComponent* Mesh = Hero->GetMountComponent()->GetMountMesh();
	if (Mesh && Settings->HoofBones.IsValidIndex(Leg) && !Settings->HoofBones[Leg].IsNone() && Mesh->GetBoneIndex(Settings->HoofBones[Leg]) != INDEX_NONE)
	{
		const FVector At = Mesh->GetSocketLocation(Settings->HoofBones[Leg]);
		return FVector(At.X, At.Y, Feet.Z);
	}
	// Legs in order: left front, right front, left hind, right hind.
	const float Forward = Leg < 2 ? Settings->HoofForwardOffset : -Settings->HoofForwardOffset;
	const float Side = (Leg % 2 == 0) ? -Settings->HoofSideOffset : Settings->HoofSideOffset;
	return Feet + Hero->GetActorForwardVector() * Forward + Hero->GetActorRightVector() * Side;
}

void UBSAudioSubsystem::PlayHoofFalls(FBSHeroSounds& State, ABSHeroCharacter* Hero, const TArray<int32>& Legs, FName Gait, float Gain)
{
	if (Legs.Num() == 0)
	{
		return;
	}
	FVector Where = FVector::ZeroVector;
	for (const int32 Leg : Legs)
	{
		Where += HoofLocation(Hero, Leg);
	}
	Where /= static_cast<double>(Legs.Num());

	// Every hoof that lands is counted; hooves landing in one frame are heard as one fall.
	Count(FString(State.bPlayer ? TEXT("falls.player.") : TEXT("falls.ai.")) + Gait.ToString(), Legs.Num());

	FBSSoundRequest Request;
	Request.Event = EventMountStep;
	Request.Gait = Gait;
	Request.Location = Where;
	// A mount in water splashes, whatever the bed is made of (the data plays the deep as the shallows for hooves).
	const FName Wet = WaterSurfaceOf(Hero);
	Request.Surface = Wet.IsNone() ? SurfaceUnder(Where, Hero) : Wet;
	Request.Owner = Hero;
	Request.bPlayer = State.bPlayer;
	Request.Gain = Gain * (Legs.Num() > 1 ? Settings->MergedHoofGain : 1.f);
	Request.Group = EBSVoiceGroup::Hooves;
	Play(Request);
	if (OnFootfall.IsBound())
	{
		FBSFootfall Fall;
		Fall.Hero = Hero;
		Fall.bPlayer = State.bPlayer;
		Fall.bMount = true;
		Fall.Surface = Request.Surface;
		Fall.Gait = Gait;
		for (const int32 Leg : Legs)
		{
			if (Fall.Num < 4)
			{
				Fall.Places[Fall.Num++] = HoofLocation(Hero, Leg);
			}
		}
		OnFootfall.Broadcast(Fall);
	}
}

void UBSAudioSubsystem::UpdateMounted(FBSHeroSounds& State, ABSHeroCharacter* Hero, float DeltaTime)
{
	const UBSMountComponent* Mount = Hero->GetMountComponent();
	const USkeletalMeshComponent* MountMesh = Mount->GetMountMesh();
	const IBSActionAnimator* Animator = MountMesh ? Cast<IBSActionAnimator>(MountMesh->GetAnimInstance()) : nullptr;
	FBSAnimGait Stride;
	const FBSAnimGait* Anim = (Animator && Animator->GetGait(Stride) && Stride.bMount) ? &Stride : nullptr;
	const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const bool bInAir = Move && Move->IsFalling();
	const float Speed = static_cast<float>(Hero->GetVelocity().Size2D());
	const bool bInEarshot = State.bPlayer || State.Distance <= Settings->AIMountRadius;
	const FName MountId = Mount->GetSpec().Id;

	const FBSMountHoofTimes* Times = Data.Mounts.Find(MountId);
	if (!Times && Data.Mounts.Num() > 0)
	{
		// A mount with no clip data of its own yet strides like the first one that has.
		Times = &Data.Mounts.CreateConstIterator()->Value;
	}

	// Coming down from a jump: the front hooves, then the hind ones.
	if (bInAir && !State.bMountWasInAir)
	{
		State.MountAirSeconds = 0.f;
	}
	if (bInAir)
	{
		State.MountAirSeconds += DeltaTime;
	}
	else if (State.bMountWasInAir && State.MountAirSeconds >= Settings->MinAirSeconds && bInEarshot)
	{
		static const TArray<int32> Front = { 0, 1 };
		PlayHoofFalls(State, Hero, Front, GaitGallop, Settings->LandingHoofGain);

		Count(FString(State.bPlayer ? TEXT("falls.player.") : TEXT("falls.ai.")) + GaitGallop.ToString(), 2);
		FBSSoundRequest Hind;
		Hind.Event = EventMountStep;
		Hind.Gait = GaitGallop;
		const FName HindWet = WaterSurfaceOf(Hero);
		Hind.Surface = HindWet.IsNone() ? SurfaceUnder(HoofLocation(Hero, 2), Hero) : HindWet;
		Hind.Owner = Hero;
		Hind.bPlayer = State.bPlayer;
		Hind.Gain = Settings->LandingHoofGain * Settings->MergedHoofGain;
		Hind.Group = EBSVoiceGroup::Hooves;
		PlayLater(Hind, Times ? Times->LandHindDelay : 0.08f, true);
	}
	State.bMountWasInAir = bInAir;

	// The stride: a fall as each hoof lands, at the times the gait's clip has them.
	if (Anim)
	{
		const float Phase = Anim->Phase;
		FName Gait(TEXT("Walk"));
		float Best = Anim->WalkWeight;
		if (Anim->TrotWeight > Best) { Best = Anim->TrotWeight; Gait = TEXT("Trot"); }
		if (Anim->GallopWeight > Best) { Best = Anim->GallopWeight; Gait = TEXT("Gallop"); }
		if (Anim->BackWeight > Best) { Best = Anim->BackWeight; Gait = TEXT("Back"); }
		const float MovingWeight = 1.f - Anim->IdleWeight;

		if (Times && !bInAir && bInEarshot && MovingWeight >= Settings->MinGaitWeight && State.LastMountPhase >= 0.f && Mount->IsMounted())
		{
			if (const TArray<float>* Phases = Times->GaitPhases.Find(Gait))
			{
				TArray<int32> Landed;
				for (int32 Leg = 0; Leg < Phases->Num(); ++Leg)
				{
					if (Passed(State.LastMountPhase, Phase, (*Phases)[Leg]))
					{
						Landed.Add(Leg);
					}
				}
				// The sound set has a walk and a gallop: the trot and backing take the walk's.
				PlayHoofFalls(State, Hero, Landed, Gait == TEXT("Gallop") ? GaitGallop : GaitWalk, 1.f);
			}
		}
		State.LastMountPhase = Phase;
		State.LastGait = Gait;
	}
	else
	{
		State.LastMountPhase = -1.f;
	}

	// A snort now and then, standing or at a walk.
	if (Now >= State.NextSnort)
	{
		const bool bQuiet = Mount->IsMounted() && !bInAir && Speed <= Settings->SnortMaxSpeed;
		if (bQuiet && bInEarshot && Settings->HorseMountIds.Contains(MountId))
		{
			FBSSoundRequest Request;
			Request.Event = EventMountSnort;
			Request.Location = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 90.f;
			Request.Owner = Hero;
			Request.bPlayer = State.bPlayer;
			Request.Group = EBSVoiceGroup::Other;
			Play(Request);
			State.NextSnort = Now + Random.FRandRange(Settings->SnortMinSeconds, FMath::Max(Settings->SnortMaxSeconds, Settings->SnortMinSeconds));
		}
		else
		{
			State.NextSnort = Now + 3.0;
		}
	}
}

void UBSAudioSubsystem::OnMountState(FBSHeroSounds& State, ABSHeroCharacter* Hero, EBSMountState NewState)
{
	const bool bInEarshot = State.bPlayer || State.Distance <= Settings->AIMountRadius;
	const FName MountId = Hero->GetMountComponent()->GetSpec().Id;

	FBSSoundRequest Request;
	Request.Location = Hero->GetActorLocation();
	Request.Owner = Hero;
	Request.bPlayer = State.bPlayer;
	Request.Group = EBSVoiceGroup::Other;

	if (State.LastMountState == EBSMountState::OnFoot && NewState != EBSMountState::OnFoot)
	{
		// The mount is called: it appears, he climbs on, and one time in three a horse has something to say.
		State.LastMountPhase = -1.f;
		State.bMountWasInAir = false;
		State.NextSnort = Now + Random.FRandRange(Settings->SnortMinSeconds, FMath::Max(Settings->SnortMaxSeconds, Settings->SnortMinSeconds));
		if (!bInEarshot)
		{
			return;
		}
		Request.Event = EventMountAppear;
		Play(Request);
		Request.Event = EventMountGetOn;
		PlayLater(Request, Settings->GetOnDelay, true);
		if (Settings->HorseMountIds.Contains(MountId) && Random.FRand() < Settings->WhinnyChance)
		{
			Request.Event = EventMountWhinny;
			PlayLater(Request, Settings->WhinnyDelay, true);
		}
	}
	else if (NewState == EBSMountState::GettingOff && bInEarshot)
	{
		Request.Event = EventMountGetOff;
		Play(Request);
	}
}
