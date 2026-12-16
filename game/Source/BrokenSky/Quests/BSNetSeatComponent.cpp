// Online (piece I, lane light): a hero on a seat, seen by every other player. See BSNetSeatComponent.h.

#include "BSNetSeatComponent.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BSGlideComponent.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSQuestSettings.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"

// Another player's seat as before piece I, for a picture of then beside one of now: 1 shows him standing at it.
static TAutoConsoleVariable<int32> CVarBSOldWaySeatsSeen(TEXT("bs.OldWay.SeatsSeen"), 0,
	TEXT("1: this machine shows another player's hero standing at his seat, as before online piece I (12 Dec 2026). 0: seated."), ECVF_Cheat);

// (Named apart from Quests/BSQuestSeats.cpp's own, with which a unity build may join this file.)
namespace BSNetSeatLocal
{
	// The animation lane's seat clips, as single player plays them (Quests/BSQuestSeats.cpp).
	const FName NetClipSeatDown(TEXT("SitSeatDown"));
	const FName NetClipSeat(TEXT("SitSeat"));
	const FName NetClipSeatUp(TEXT("SitSeatUp"));
	const FName NetClipDeath(TEXT("Death"));

	/** His body is his own to sit with, on this machine: alive, on his own feet, no wing open, not swimming. (As the
	 *  seats' own rule has it, Quests/BSQuestSeats.cpp, for another player's hero.) */
	bool BodyFree(const ACharacter* Hero)
	{
		const UBSCombatComponent* Unit = Hero ? Hero->FindComponentByClass<UBSCombatComponent>() : nullptr;
		const UBSMountComponent* Mount = Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
		const UBSGlideComponent* Glide = Hero ? Hero->FindComponentByClass<UBSGlideComponent>() : nullptr;
		const UBSSwimComponent* Swim = Hero ? Hero->FindComponentByClass<UBSSwimComponent>() : nullptr;
		return Hero && !(Unit && Unit->IsDead()) && !(Mount && Mount->GetState() != EBSMountState::OnFoot) && !(Glide && Glide->IsGliding()) && !(Swim && Swim->IsSwimming());
	}

	bool Dead(const ACharacter* Hero)
	{
		const UBSCombatComponent* Unit = Hero ? Hero->FindComponentByClass<UBSCombatComponent>() : nullptr;
		return Unit && Unit->IsDead();
	}

	IBSActionAnimator* AnimOf(const ACharacter* Hero)
	{
		return (Hero && Hero->GetMesh()) ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	}

	/** One of the seat's clips plays on his body. */
	bool PlaysSeatClip(const IBSActionAnimator* Anim)
	{
		return Anim && (Anim->IsActionPlaying(NetClipSeat) || Anim->IsActionPlaying(NetClipSeatDown) || Anim->IsActionPlaying(NetClipSeatUp));
	}

	/** His body's lift on a seat of this height, as his own client gives it (UpdateSeat): the seat clips are made for one
	 *  height of seat and one length of leg. Read from this copy of him each time (a hero just come into view has his
	 *  body's measures a moment later). */
	float LiftFor(const ACharacter* Hero, float Height)
	{
		const UBSQuestSettings* Settings = UBSQuestSettings::Get();
		const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
		return (Height - Settings->SeatClipHeight * (Pawn ? Pawn->GetStrideScale() : 1.f)) * Settings->SeatFitShare;
	}

	/** For the log: the clip his body plays over everything now. */
	FString PlayingNow(const ACharacter* Hero)
	{
		const UAnimInstance* Anim = (Hero && Hero->GetMesh()) ? Hero->GetMesh()->GetAnimInstance() : nullptr;
		const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		if (!Montage || Montage->SlotAnimTracks.IsEmpty() || Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
		{
			return TEXT("no clip");
		}
		return GetNameSafe(Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference());
	}

	/** For the log: his hero's name, or the body's while his name has not come yet (a hero just come into view). */
	FString WhoOf(const AActor* Hero)
	{
		const FString Name = IBSHeroPawn::NameOf(Hero);
		return Name.IsEmpty() ? GetNameSafe(Hero) : Name;
	}
}

UBSNetSeatComponent::UBSNetSeatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // only while a client shows him on a seat
	PrimaryComponentTick.TickGroup = TG_PostPhysics;      // after the movement's own smoothing of his body's place
	SetIsReplicatedByDefault(true);
}

void UBSNetSeatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// To every other player's machine: his own client sits him down itself (UBSQuestSubsystem::UpdateSeat).
	DOREPLIFETIME_CONDITION(UBSNetSeatComponent, State, COND_SkipOwner);
}

UBSNetSeatComponent* UBSNetSeatComponent::Ensure(AActor* Hero)
{
	if (!Hero || !Hero->HasAuthority())
	{
		return nullptr;
	}
	if (UBSNetSeatComponent* Found = Of(Hero))
	{
		return Found;
	}
	// (Made on the server the first time he sits, and sent to the other players' machines as a part of his hero: a
	// machine that sees him later gets it, and his seat, with the hero.)
	UBSNetSeatComponent* Made = NewObject<UBSNetSeatComponent>(Hero, TEXT("NetSeat"));
	Made->SetIsReplicated(true);
	Made->RegisterComponent();
	return Made;
}

UBSNetSeatComponent* UBSNetSeatComponent::Of(const AActor* Hero)
{
	return Hero ? Hero->FindComponentByClass<UBSNetSeatComponent>() : nullptr;
}

void UBSNetSeatComponent::SetSeat(FName Seat, float Height, bool bRise)
{
	if (State.Seat == Seat && (Seat.IsNone() || FMath::IsNearlyEqual(State.Height, Height)))
	{
		return;
	}
	State.Seat = Seat;
	State.Height = Seat.IsNone() ? 0.f : Height;
	State.bRise = Seat.IsNone() && bRise;
	++State.Serial;
	UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s %s (state %d)"), *BSNetSeatLocal::WhoOf(GetOwner()),
		Seat.IsNone() ? (bRise ? TEXT("gets up") : TEXT("is taken off his seat")) : *FString::Printf(TEXT("is shown on %s, %.1f cm high"), *Seat.ToString(), Height), State.Serial);
}

FName UBSNetSeatComponent::GetShownSeat() const
{
	return Shown == EShown::Seated ? State.Seat : NAME_None;
}

FVector UBSNetSeatComponent::GetRestOffset() const
{
	const ACharacter* Hero = GetHero();
	return Hero ? Hero->GetBaseTranslationOffset() - FVector(0.0, 0.0, BaseLift) : FVector::ZeroVector;
}

ACharacter* UBSNetSeatComponent::GetHero() const
{
	return Cast<ACharacter>(GetOwner());
}

void UBSNetSeatComponent::OnRep_State()
{
	ACharacter* Hero = GetHero();
	const UWorld* World = GetWorld();
	if (!Hero || !World || World->GetNetMode() != NM_Client)
	{
		return;
	}
	const bool bOnSeat = Shown == EShown::Waiting || Shown == EShown::GoingDown || Shown == EShown::Seated;
	if (!State.Seat.IsNone())
	{
		if (State.Serial == ShownSerial)
		{
			return;   // the same sit (a word of it again)
		}
		// A new sit: from its start; seated at once when the seat came with his hero (before his play began here: the first
		// word of a hero come into view holds all that is true of him then), or when he stood up and sat down again between
		// two words of the server's (he is seen seated already). Not by the server's clock: a client reckons that as a mean,
		// and in a test it was 1.6 s out at the first sit.
		BeginShown(bOnSeat || !Hero->HasActorBegunPlay());
	}
	else if (bOnSeat)
	{
		// He got up: the others see him rise. Taken off it otherwise, or by what this machine sees has his body by now: that
		// plays instead.
		IBSActionAnimator* Anim = BSNetSeatLocal::AnimOf(Hero);
		const bool bMayRise = State.bRise && Shown != EShown::Waiting && BSNetSeatLocal::BodyFree(Hero);
		const float Up = (bMayRise && Anim) ? Anim->PlayAction(BSNetSeatLocal::NetClipSeatUp, 1.f, 0.05f, 0.2f) : 0.f;
		UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s is seen %s (%s until now)"), *BSNetSeatLocal::WhoOf(Hero), Up > 0.1f ? TEXT("getting up") : TEXT("off his seat at once"), ShownWord());
		if (Up > 0.1f)
		{
			Shown = EShown::Rising;
			SeatedLift = AppliedLift;   // (from where his body is: he may get up before he is all the way down)
			Total = FMath::Max(Up - 0.05f, 0.05f);
			Left = Total;
			EndedWith = EBSSeatShownWay::Rise;
		}
		else
		{
			EndShown(EBSSeatShownWay::Stop);
		}
	}
}

void UBSNetSeatComponent::BeginShown(bool bLate)
{
	ACharacter* Hero = GetHero();
	IBSActionAnimator* Anim = BSNetSeatLocal::AnimOf(Hero);
	ShownSerial = State.Serial;
	HearBodyChanged();
	bLoopStarted = false;
	const bool bBodyFree = BSNetSeatLocal::BodyFree(Hero);
	const bool bOldWay = CVarBSOldWaySeatsSeen.GetValueOnGameThread() != 0;
	if ((!bBodyFree || bOldWay) && Shown != EShown::None && Shown != EShown::Waiting)
	{
		// (A stand and a new sit came as one word, and what has his body came with it: the last sit's clip ends first.)
		EndShown(EBSSeatShownWay::Stop);
	}
	EndedWith = EBSSeatShownWay::None;
	SeatedLift = BSNetSeatLocal::LiftFor(Hero, State.Height);
	if (bOldWay)
	{
		// (The test's switch: nothing of the seat is shown, from its first frame. TickComponent shows it once it is off.)
		Shown = EShown::None;
		bOldWayHolds = true;
		SetComponentTickEnabled(true);
		return;
	}
	if (!bBodyFree)
	{
		// (A word of his seat may come before the word that he is off his horse: shown when this machine sees his body
		// free, TickComponent, if he sits then.)
		Shown = EShown::Waiting;
		bWaitLate = bLate;
		SetComponentTickEnabled(true);
		UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s sits on %s, but his body is taken here (dead, on a mount, gliding or swimming): shown when it is free"), *BSNetSeatLocal::WhoOf(Hero), *State.Seat.ToString());
		return;
	}
	const float Down = (!bLate && Anim) ? Anim->PlayAction(BSNetSeatLocal::NetClipSeatDown, 1.f, 0.1f, 0.f) : 0.f;
	if (Down > 0.1f)
	{
		Shown = EShown::GoingDown;
		DownAgain = 0;
		Total = Down - 0.05f;   // SitSeatDown's last frame is SitSeat's first
		Left = Total;
		BegunWith = EBSSeatShownWay::Down;
	}
	else
	{
		// Seated at once: the loop now, or on the first frame his body can play it (TickComponent).
		bLoopStarted = Anim && Anim->PlayAction(BSNetSeatLocal::NetClipSeat, 1.f, bLate ? 0.f : 0.4f, 0.4f, 0) > 0.f;
		Shown = EShown::Seated;
		BegunWith = EBSSeatShownWay::Loop;
		Show(SeatedLift);
	}
	SetComponentTickEnabled(true);
	UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s is seen %s on %s (state %d, his hero on this machine for %.1f s; the seat %.1f cm high: his body raised %.1f cm for now)"), *BSNetSeatLocal::WhoOf(Hero),
		BegunWith == EBSSeatShownWay::Down ? TEXT("sitting down") : (bLate ? TEXT("seated since before this machine saw him") : TEXT("seated (his body could play no clip of sitting down)")),
		*State.Seat.ToString(), State.Serial, Hero ? Hero->GetGameTimeSinceCreation() : 0.f, State.Height, SeatedLift);
}

void UBSNetSeatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ACharacter* Hero = GetHero();
	const bool bOldWay = CVarBSOldWaySeatsSeen.GetValueOnGameThread() != 0;
	if (bOldWay && Shown != EShown::None && Shown != EShown::Waiting)
	{
		EndShown(EBSSeatShownWay::Stop);
		bOldWayHolds = true;
	}
	if (bOldWayHolds)
	{
		// (The switch is on, or was: the seat is shown again once it is off, if he still sits.)
		SettleAtRest();
		SetComponentTickEnabled(true);
		if (!bOldWay)
		{
			bOldWayHolds = false;
			if (!State.Seat.IsNone())
			{
				BeginShown(true);
			}
		}
		return;
	}
	if (!Hero || Shown == EShown::None)
	{
		// Off the seat. (Ticking still: a mount took his body while it was raised, and gives it back as it took it. The
		// seat's share is taken off it then.)
		SettleAtRest();
		return;
	}
	// Something took his body on this machine before the server's word that he is off the seat: the seat's showing ends
	// now, so that no clip of it plays over a death or in the saddle.
	const bool bFree = BSNetSeatLocal::BodyFree(Hero);
	if (Shown == EShown::Waiting)
	{
		SettleAtRest();
		SetComponentTickEnabled(true);
		if (bFree)
		{
			BeginShown(bWaitLate);
		}
		return;
	}
	if (!bFree)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s is seen taken off his seat (dead, on a mount, gliding or swimming; %s until now)"), *BSNetSeatLocal::WhoOf(Hero), ShownWord());
		EndShown(EBSSeatShownWay::Stop);
		if (!State.Seat.IsNone())
		{
			// (The server's word that he is off it follows. Should he sit there still when his body is free: seated at once.)
			Shown = EShown::Waiting;
			bWaitLate = true;
			SetComponentTickEnabled(true);
		}
		return;
	}
	HearBodyPlaced();
	HearBodyChanged();
	IBSActionAnimator* Anim = BSNetSeatLocal::AnimOf(Hero);
	if (Shown != EShown::Rising)
	{
		SeatedLift = BSNetSeatLocal::LiftFor(Hero, State.Height);
	}
	float Lift = SeatedLift;
	switch (Shown)
	{
	case EShown::GoingDown:
		Left -= DeltaTime;
		if (Anim && Total - Left < 0.35f && DownAgain < 3 && !Anim->IsActionPlaying(BSNetSeatLocal::NetClipSeatDown))
		{
			// The server puts him on the seat's point two centimetres above the ground, so on this machine he falls and lands in
			// the next frames, and the clip of landing takes the whole body's slot from the clip of sitting down (12 Dec 2026:
			// A_Hero_JumpLand, 0.02 s after it began). Asked for again. His own client has him on the point before he sits down.
			const FString Instead = BSNetSeatLocal::PlayingNow(Hero);
			const float Down = Anim->PlayAction(BSNetSeatLocal::NetClipSeatDown, 1.f, 0.1f, 0.f);
			++DownAgain;
			UE_LOG(LogBrokenSky, Display, TEXT("Online seat: %s's clip of sitting down was taken off his body after %.2f s by %s: %s"), *BSNetSeatLocal::WhoOf(Hero), Total - Left, *Instead, Down > 0.1f ? TEXT("begun again") : TEXT("it does not play now"));
			if (Down > 0.1f)
			{
				Total = Down - 0.05f;
				Left = Total;
			}
		}
		Lift = SeatedLift * (1.f - FMath::Max(Left, 0.f) / Total);
		if (Left <= 0.f)
		{
			bLoopStarted = Anim && Anim->PlayAction(BSNetSeatLocal::NetClipSeat, 1.f, 0.05f, 0.2f, 0) > 0.f;
			Shown = EShown::Seated;
			Lift = SeatedLift;
		}
		break;
	case EShown::Seated:
		// The loop is asked for until it first plays (a body that came without its clips), never after: whatever replaces
		// it then (a death, a mount) plays, and the server's word that he is off the seat follows.
		if (!bLoopStarted && Anim)
		{
			bLoopStarted = Anim->IsActionPlaying(BSNetSeatLocal::NetClipSeat) || Anim->PlayAction(BSNetSeatLocal::NetClipSeat, 1.f, 0.f, 0.4f, 0) > 0.f;
		}
		break;
	case EShown::Rising:
		Left -= DeltaTime;
		Lift = SeatedLift * FMath::Max(Left, 0.f) / Total;
		if (Left <= 0.f)
		{
			// (The clip of getting up blends out by itself, and no longer counts as playing by now. On one of the crowd whom
			// nobody looked at for a while it stood still, since those bodies are posed only while they are drawn: what is left
			// of it would show a hero getting up from the air. It ends here: at once unseen, in a blend if he is looked at.)
			if (Anim && Anim->IsActionPlaying(BSNetSeatLocal::NetClipSeatUp))
			{
				Anim->StopAction(Hero->GetMesh()->WasRecentlyRendered(0.2f) ? 0.2f : 0.f);
			}
			EndShown(EBSSeatShownWay::Rise);
			return;
		}
		break;
	default:
		break;
	}
	Show(Lift);
}

const TCHAR* UBSNetSeatComponent::ShownWord() const
{
	return Shown == EShown::Waiting ? TEXT("waiting") : Shown == EShown::GoingDown ? TEXT("sitting down") : Shown == EShown::Seated ? TEXT("seated") : Shown == EShown::Rising ? TEXT("getting up") : TEXT("on his feet");
}

void UBSNetSeatComponent::HearBodyPlaced()
{
	const ACharacter* Hero = GetHero();
	const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	if (!Mesh || FMath::IsNearlyZero(AppliedLift, 0.05f) || Mesh->GetAttachParent() != Hero->GetRootComponent())
	{
		return;
	}
	// To a tenth of a millimetre where it rests without a seat, in all three. (Should the movement's smoothing pass that very
	// place on its way, nothing is added twice: Show puts his body at its base's height then, where the smoothing goes too.
	// And should the smoothing have moved a body just put back, it moved it to the base, which still has the seat's share:
	// that is the place AppliedLift says.) (12 Dec 2026, the crowd's test with delay and loss: a hero came with his seat in the default
	// body and was raised 3 cm for its legs; his own body came as he got up and was put at its rest, the 3 cm were taken
	// off once more, and he walked on 3 cm in the ground.)
	if (Mesh->GetRelativeLocation().Equals(GetRestOffset(), 0.01))
	{
		AppliedLift = 0.f;
	}
}

void UBSNetSeatComponent::HearBodyChanged()
{
	const ACharacter* Hero = GetHero();
	const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	const UObject* Body = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	const UObject* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
	if (LastBody.Get() != Body || LastAnim.Get() != Anim)
	{
		bLoopStarted = false;
		LastBody = Body;
		LastAnim = Anim;
	}
}

void UBSNetSeatComponent::Show(float Lift)
{
	HearBodyPlaced();
	// His body raised onto the seat's top by the seat's own share only: the lift's change is added to wherever the
	// movement's smoothing has his body, and his body's rest on the capsule (the smoothing's target) is raised with it,
	// so a correction while he sits smooths to the raised place. Off the seat both have the seat's share taken off again,
	// and whatever else changed them meanwhile stays.
	ACharacter* Hero = GetHero();
	USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const bool bOnCapsule = Mesh->GetAttachParent() == Hero->GetRootComponent();
	// (The two differ only when a mount took his body while it was raised: it gives it back as it took it, or the movement's
	// smoothing has placed it by its rest since.)
	const bool bGivenBack = !FMath::IsNearlyEqual(AppliedLift, BaseLift);
	const float BaseChange = (bOnCapsule ? Lift : 0.f) - BaseLift;
	if (!FMath::IsNearlyZero(BaseChange))
	{
		Hero->CacheInitialMeshOffset(Hero->GetBaseTranslationOffset() + FVector(0.0, 0.0, BaseChange), Hero->GetBaseRotationOffsetRotator());
		BaseLift = bOnCapsule ? Lift : 0.f;
	}
	if (!bOnCapsule)
	{
		// On a mount: his body is the mount's to place. It kept where the body was as its place on foot, so what the seat
		// had raised it by (AppliedLift) is still to be taken off when he is on his own feet again.
		return;
	}
	const float Change = Lift - AppliedLift;
	if (bGivenBack)
	{
		// Put at its rest's height, whichever of the two it is: the seat's share must not be taken off twice.
		FVector Place = Mesh->GetRelativeLocation();
		Place.Z = Hero->GetBaseTranslationOffset().Z;
		Mesh->SetRelativeLocation(Place);
	}
	else if (!FMath::IsNearlyZero(Change))
	{
		Mesh->SetRelativeLocation(Mesh->GetRelativeLocation() + FVector(0.0, 0.0, Change));
	}
	AppliedLift = Lift;
}

void UBSNetSeatComponent::SettleAtRest()
{
	Show(0.f);
	const bool bSettled = FMath::IsNearlyZero(AppliedLift) || !GetHero() || !GetHero()->GetMesh();
	SetComponentTickEnabled(!bSettled);
}

void UBSNetSeatComponent::EndShown(EBSSeatShownWay Way)
{
	if (Way == EBSSeatShownWay::Stop)
	{
		// Only a seat clip is stopped, and nothing of a dead body's that has its death to play: that takes the seat clip's
		// place by itself.
		IBSActionAnimator* Anim = BSNetSeatLocal::AnimOf(GetHero());
		const bool bDeathPlays = BSNetSeatLocal::Dead(GetHero()) && Anim && Anim->HasNamedClip(BSNetSeatLocal::NetClipDeath);
		if (!bDeathPlays && BSNetSeatLocal::PlaysSeatClip(Anim))
		{
			Anim->StopAction(0.2f);
		}
	}
	Shown = EShown::None;
	EndedWith = Way;
	SettleAtRest();
}

void UBSNetSeatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Shown = EShown::None;
	Super::EndPlay(EndPlayReason);
}
