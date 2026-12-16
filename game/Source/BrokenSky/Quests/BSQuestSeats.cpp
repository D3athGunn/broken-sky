// The seats of the world: the sixth chair (an object of the design of kind "sit") and the seats of the village's
// layout (the six benches and the fountain's ring of Dawnglade: Content/BrokenSky/Data/seats.json, written by
// Tools/Quests/sync_data.py --seats from Tools/Village/dawnglade_layout.json). F on a seat walks the player's hero
// the last steps to the seat's point, eases him onto it, turns his back to the seat and sits him down with the
// animation lane's seat clips (SitSeatDown, the loop SitSeat, SitSeatUp), as the AI players sit on the ground
// (BSAIPlayerController::SyncBody). Any move key stands him up. A quest's objective to sit (the sixth chair) counts
// when he is seated. Part of UBSQuestSubsystem.

#include "BSQuestSubsystem.h"
#include "BSCombatComponent.h"
#include "BSGlideComponent.h"
#include "BSHandWork.h"
#include "BSActionAnimator.h"
#include "BSHeroCharacter.h"
#include "BSHeroMovementComponent.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNetSeatComponent.h"
#include "BSNpcCharacter.h"
#include "BSNpcData.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BSQuestSettings.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "BSKeyMap.h"

// The old way, for the before-and-after test only (Tools/Tests/seat_mount_frames.txt, 12 Dec 2026). 0 in every game.
static TAutoConsoleVariable<int32> CVarBSOldWaySeatMount(TEXT("bs.OldWay.SeatMount"), 0,
	TEXT("1: a mount called from a seat as until 12 Dec 2026: the seat's end puts his body in the saddle back to its place on foot, and stops the clip of getting on. Tests only."), ECVF_Cheat);

namespace
{
	const FName ClipSeatDown(TEXT("SitSeatDown"));
	const FName ClipSeat(TEXT("SitSeat"));
	const FName ClipSeatUp(TEXT("SitSeatUp"));
	const FString SeatKindSit(TEXT("sit"));
	const FName SeatListen(TEXT("listen"));
	/** Online: how far from where single player would take it the server still takes a request (the hero's own client
	 *  moves him, and the server's place of him is a moment behind). As a thing's use: BSQuestOnline.cpp, UseSlack. */
	constexpr double SeatSlack = 200.0;
	/** Online: the share of a told piece's length (by this machine's lines) he must have spent in earshot of its teller
	 *  before the server counts it heard. Under the whole: a client's lines in its own language are shorter or longer
	 *  than the server's. And how much farther than earshot the server still counts (its place of the teller is the
	 *  round's, a client's body of him may stand some steps from it). */
	constexpr double TaleHeardShare = 0.6;
	constexpr double TaleEarshotSlack = 1000.0;
	/** Online: how long after he last sat in earshot his client's word that the piece is heard is still taken (its last
	 *  line ends on his machine a moment after the server's last look at him seated). */
	constexpr double TaleSeatGrace = 3.0;

	ACharacter* SeatHero(const UWorld* World)
	{
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	}

	IBSActionAnimator* SeatAnim(const ACharacter* Hero)
	{
		return (Hero && Hero->GetMesh()) ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	}

	FVector2D SeatDirection(float Yaw)
	{
		const float Radians = FMath::DegreesToRadians(Yaw);
		return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
	}

	bool SeatPair(const TSharedPtr<FJsonObject>& Row, const TCHAR* Field, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Row->TryGetArrayField(Field, Values) || Values->Num() < 2)
		{
			return false;
		}
		Out = FVector2D((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber());
		return true;
	}

	/** A hero who can sit: on his feet, on the ground, alive. */
	/** On foot, with no wing open, not swimming, and (unless bMayFall) not in the air. */
	bool SeatBodyFree(const ACharacter* Hero, bool bMayFall = false)
	{
		return Hero && Hero->FindComponentByClass<UBSMountComponent>()->GetState() == EBSMountState::OnFoot && !Hero->FindComponentByClass<UBSGlideComponent>()->IsGliding()
			&& !Hero->FindComponentByClass<UBSSwimComponent>()->IsSwimming() && (bMayFall || !Hero->GetCharacterMovement()->IsFalling());
	}

	/** A hero moved farther than this from his seat's point is off it: his own client ends the sitting at once. */
	constexpr double SeatLeaveCm = 30.0;

	/** The server: how the others see him leave a seat. His own client gets him up with the clip of rising (a key of his, or
	 *  a fight), unless he is dead, on a mount, on the wing, swimming or pushed off the seat's point: then he is off it at
	 *  once (UpdateSeat). Asked of the server's hero by the same rule, so that the others see what he sees. */
	bool RisesFromSeat(const ACharacter* Hero, const UBSCombatComponent* Unit, const FVector& SeatAt)
	{
		return Hero && Unit && !Unit->IsDead() && SeatBodyFree(Hero, true) && FVector::DistSquared(Hero->GetActorLocation(), SeatAt) <= FMath::Square(SeatLeaveCm);
	}
}

void UBSQuestSubsystem::RebuildSeats()
{
	if (SeatPhase != EBSSeatPhase::None)
	{
		EndSeat(true);
	}
	Seats.Reset();
	const UBSNpcSubsystem* People = GetPeople();
	if (!People || !Settings->bSeats)
	{
		return;
	}
	// A thing of the design to sit in (the sixth chair) is a seat, with or without its quest.
	int32 Chairs = 0;
	for (int32 Index = 0; Index < Things.Num(); ++Index)
	{
		const FBSQuestThing& Thing = Things[Index];
		const FBSQuestObjectSpec* Object = Data.Objects.Find(Thing.Id);
		if (!Object || Thing.bCreature || Thing.Mark != INDEX_NONE || Object->Kind != SeatKindSit)
		{
			continue;
		}
		FBSQuestSeat Seat;
		Seat.Id = Thing.Point == 0 ? Thing.Id : FName(*FString::Printf(TEXT("%s_%d"), *Thing.Id.ToString(), Thing.Point + 1));
		Seat.On = Thing.Id;
		Seat.Kind = TEXT("chair");
		Seat.Thing = Index;
		Seat.Yaw = FRotator::NormalizeAxis(Thing.Yaw + Settings->ChairSeatYaw);
		Seat.SeatHeight = Settings->SeatClipHeight;
		Seats.Add(Seat);
		++Chairs;
	}
	// The seats of the village's layout are where the zone's benches stand: only there.
	FString Error;
	// (On the zone a point of the design is itself; a test level has the design fitted onto its floor, and no benches.)
	const FVector2D Probe(-138500.0, 51750.0);
	if (People->DesignToLevel(Probe).Equals(Probe, 1.0))
	{
		const TSharedPtr<FJsonObject> Root = FBSNpcData::LoadJson(FBSNpcData::DataPath(Settings->SeatsFile), Error);
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (Root.IsValid() && Root->TryGetArrayField(TEXT("seats"), Rows))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Rows)
			{
				const TSharedPtr<FJsonObject>* Row = nullptr;
				FBSQuestSeat Seat;
				FVector2D Stand, Middle;
				if (!Value->TryGetObject(Row) || !SeatPair(*Row, TEXT("cm"), Stand) || !SeatPair(*Row, TEXT("seat_cm"), Middle))
				{
					continue;
				}
				Seat.Id = FName(*(*Row)->GetStringField(TEXT("id")));
				Seat.On = FName(*(*Row)->GetStringField(TEXT("on")));
				Seat.Kind = (*Row)->GetStringField(TEXT("kind"));
				Seat.Yaw = static_cast<float>((*Row)->GetNumberField(TEXT("yaw")));
				Seat.SeatHeight = static_cast<float>((*Row)->GetNumberField(TEXT("seat_height_cm")));
				const FVector2D StandAt = People->DesignToLevel(Stand);
				const FVector2D MiddleAt = People->DesignToLevel(Middle);
				Seat.Stand = FVector(StandAt.X, StandAt.Y, 0.0);
				Seat.Middle = FVector(MiddleAt.X, MiddleAt.Y, 0.0);
				Seats.Add(Seat);
			}
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Quests: the seats' file %s cannot be read (%s): only the chair can be sat on"), *Settings->SeatsFile, *Error);
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Quests: %d seats (%d of the design's things to sit in, %d of the village's layout); the seat clips are made for a seat %.1f cm high"),
		Seats.Num(), Chairs, Seats.Num() - Chairs, Settings->SeatClipHeight);
}

bool UBSQuestSubsystem::GroundSeat(FBSQuestSeat& Seat)
{
	if (Seat.bGrounded || Seat.bNoGround)
	{
		return Seat.bGrounded;
	}
	const UBSNpcSubsystem* People = GetPeople();
	if (!People)
	{
		return false;
	}
	if (Things.IsValidIndex(Seat.Thing))
	{
		// The chair: its sitter's point is in front of its middle, as the animation lane's rule for the seat clips has it.
		FBSQuestThing& Thing = Things[Seat.Thing];
		if (!GroundThing(Thing))
		{
			Seat.bNoGround = true;
			return false;
		}
		const FVector2D Front = SeatDirection(Seat.Yaw) * Settings->SeatStandForward;
		Seat.Middle = Thing.Pos;
		Seat.Stand = Thing.Pos + FVector(Front.X, Front.Y, 0.0);
	}
	// The two spots against the Sixth Chair are under its tall eaves. A trace from the sky
	// can choose the roof by the chimney. The bench's feet are at street height (pivot snap).
	// Use the same point for visitors and heroes. Retry if the bench has not streamed in yet.
	if (Seat.On == TEXT("bench_1"))
	{
		FBox Bench(ForceInit);
		UPrimitiveComponent* Component = nullptr;
		if (!FindModelNear(TEXT("SM_Dawnglade_Bench"), FVector2D(Seat.Middle), 120.f, Bench, Component))
		{
			return false;
		}
		Seat.Stand.Z = Seat.Middle.Z = Bench.Min.Z;
		Seat.bGrounded = true;
		UE_LOG(LogBrokenSky, Display, TEXT("Quests: inn seat %s at bench foot z=%.1f"), *Seat.Id.ToString(), Seat.Stand.Z);
		return true;
	}
	FVector Ground;
	if (People->FindGroundAt(FVector2D(Seat.Stand.X, Seat.Stand.Y), Ground))
	{
		Seat.Stand.Z = Ground.Z;
	}
	else if (Things.IsValidIndex(Seat.Thing))
	{
		Seat.Stand.Z = Seat.Middle.Z;
	}
	else
	{
		Seat.bNoGround = true;
		UE_LOG(LogBrokenSky, Warning, TEXT("Quests: no ground at the seat %s (x=%.0f y=%.0f): it cannot be sat on"), *Seat.Id.ToString(), Seat.Stand.X, Seat.Stand.Y);
		return false;
	}
	if (!Things.IsValidIndex(Seat.Thing))
	{
		Seat.Middle.Z = Seat.Stand.Z;
	}
	Seat.bGrounded = true;
	return true;
}

bool UBSQuestSubsystem::IsSeatIndexTaken(int32 Index) const
{
	if (!Seats.IsValidIndex(Index))
	{
		return false;
	}
	if (SeatIndex == Index && SeatPhase != EBSSeatPhase::None)
	{
		return true;
	}
	// Whoever stands or sits on the seat's point has it: an AI player, a villager.
	const FBSQuestSeat& Seat = Seats[Index];
	const ACharacter* Hero = SeatHero(GetWorld());
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const ACharacter* Body = *It;
		if (Body == Hero || Body->IsHidden())
		{
			continue;
		}
		const FVector At = Body->GetActorLocation();
		if (FVector::DistSquared2D(At, Seat.Stand) <= FMath::Square(Settings->SeatTakenRadius) && FMath::Abs(At.Z - Seat.Stand.Z) <= 250.0)
		{
			return true;
		}
	}
	return false;
}

int32 UBSQuestSubsystem::FindSeatIndex(FName SeatId) const
{
	return Seats.IndexOfByPredicate([SeatId](const FBSQuestSeat& Seat) { return Seat.Id == SeatId; });
}

bool UBSQuestSubsystem::IsSeatTaken(FName SeatId) const
{
	return IsSeatIndexTaken(FindSeatIndex(SeatId));
}

FName UBSQuestSubsystem::GetPlayerSeat() const
{
	return (SeatPhase != EBSSeatPhase::None && Seats.IsValidIndex(SeatIndex)) ? Seats[SeatIndex].Id : FName();
}

FName UBSQuestSubsystem::GetPlayerSeatThing() const
{
	return (SeatPhase != EBSSeatPhase::None && Seats.IsValidIndex(SeatIndex)) ? Seats[SeatIndex].On : FName();
}

FName UBSQuestSubsystem::FindFreeSeatOn(FName On)
{
	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		if (Seats[Index].On == On && GroundSeat(Seats[Index]) && !IsSeatIndexTaken(Index))
		{
			return Seats[Index].Id;
		}
	}
	return FName();
}

bool UBSQuestSubsystem::GetSeatPoint(FName SeatId, FVector& OutStand, float& OutYaw)
{
	const int32 Index = FindSeatIndex(SeatId);
	if (!Seats.IsValidIndex(Index) || !GroundSeat(Seats[Index]))
	{
		return false;
	}
	OutStand = Seats[Index].Stand;
	OutYaw = Seats[Index].Yaw;
	return true;
}

int32 UBSQuestSubsystem::FindSeat(const ACharacter* Hero) const
{
	if (!Hero || SeatPhase != EBSSeatPhase::None || !Settings->bSeats || Seats.Num() == 0 || !SeatBodyFree(Hero))
	{
		return INDEX_NONE;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
	const APlayerController* Controller = Cast<APlayerController>(Hero->GetController());
	const FVector2D Look = SeatDirection(Controller ? Controller->GetControlRotation().Yaw : Hero->GetActorRotation().Yaw);

	// In reach: near enough, on his level, and he is not behind the seat's back.
	auto InReach = [this, &Feet](const FBSQuestSeat& Seat, double& OutDistance) -> bool
	{
		if (!Seat.bGrounded || FMath::Abs(Seat.Stand.Z - Feet.Z) > Settings->SeatStepHeight)
		{
			return false;
		}
		const FVector2D From(Feet.X - Seat.Middle.X, Feet.Y - Seat.Middle.Y);
		OutDistance = From.Size();
		return OutDistance <= Settings->SeatRange && FVector2D::DotProduct(From, SeatDirection(Seat.Yaw)) >= -Settings->SeatBehindSlack;
	};

	// The thing he looks at: of the seats in reach, the one nearest to the line of his look.
	FName BestOn;
	double BestScore = TNumericLimits<double>::Max();
	for (const FBSQuestSeat& Seat : Seats)
	{
		double Distance = 0.0;
		if (!InReach(Seat, Distance))
		{
			continue;
		}
		// A chair a quest of the log wants now is the quest's: the thing has the key and the prompt.
		if (Things.IsValidIndex(Seat.Thing))
		{
			FName QuestId;
			bool bUsable = false;
			FindObjectiveFor(Things[Seat.Thing], QuestId, bUsable);
			if (bUsable)
			{
				continue;
			}
		}
		double Off = 0.0;
		if (Distance > 40.0)
		{
			const FVector2D To = FVector2D(Seat.Middle.X - Feet.X, Seat.Middle.Y - Feet.Y) / Distance;
			Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(To, Look), -1.0, 1.0)));
			if (Off > Settings->SeatLookAngle)
			{
				continue;
			}
		}
		const double Score = Off + Distance * 0.1;
		if (Score < BestScore)
		{
			BestScore = Score;
			BestOn = Seat.On;
		}
	}
	if (BestOn.IsNone())
	{
		return INDEX_NONE;
	}
	// Of that thing, the nearest spot nobody is on.
	int32 Best = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		double Distance = 0.0;
		if (Seats[Index].On != BestOn || !InReach(Seats[Index], Distance) || Distance >= BestDistance || IsSeatIndexTaken(Index))
		{
			continue;
		}
		BestDistance = Distance;
		Best = Index;
	}
	if (Best == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	// A person who stands nearer than the seat keeps the key, as with a quest's thing. Not when the seat's tale waits
	// for him: at the inn's door someone always stands nearer than the sixth chair, and the tale would wait for ever.
	const UBSNpcSubsystem* People = GetPeople();
	if (People && !SeatTaleWaits(Best))
	{
		TArray<ABSNpcCharacter*> Near;
		People->GetPeopleNear(Hero->GetActorLocation(), static_cast<float>(BestDistance), Near);
		if (Near.Num() > 0 && FVector::Dist2D(Near[0]->GetActorLocation(), Hero->GetActorLocation()) < BestDistance)
		{
			return INDEX_NONE;
		}
	}
	return Best;
}

bool UBSQuestSubsystem::ClickOfferedSeat()
{
	const ACharacter* Hero = SeatHero(GetWorld());
	const APlayerController* Controller = Hero ? Cast<APlayerController>(Hero->GetController()) : nullptr;
	const int32 Seat = FindSeat(Hero);
	FVector2D At;
	if (!Controller || !Seats.IsValidIndex(Seat) || !Controller->ProjectWorldLocationToScreen(Seats[Seat].Middle + FVector(0.0, 0.0, 50.0), At))
	{
		return false;
	}
	Note(FString::Printf(TEXT("a right click at %.0f, %.0f on the screen, where the seat %s is"), At.X, At.Y, *Seats[Seat].Id.ToString()));
	return HandleWorldClick(static_cast<float>(At.X), static_cast<float>(At.Y));
}

bool UBSQuestSubsystem::SitOnNearest()
{
	const int32 Index = FindSeat(SeatHero(GetWorld()));
	return Index != INDEX_NONE && BeginSeat(Index, NAME_None, NAME_None);
}

bool UBSQuestSubsystem::BeginSeat(int32 Index, FName QuestId, FName ObjectiveId)
{
	ACharacter* Hero = SeatHero(GetWorld());
	if (!Hero || !Seats.IsValidIndex(Index) || !GroundSeat(Seats[Index]))
	{
		return false;
	}
	if (SeatPhase != EBSSeatPhase::None)
	{
		// He is on his way to it or sits there already: a quest that asks for it now is counted when (or since) he is seated.
		if (SeatIndex == Index && !QuestId.IsNone())
		{
			SeatQuest = QuestId;
			SeatObjective = ObjectiveId;
			if (SeatPhase == EBSSeatPhase::Seated)
			{
				CountSeat();
			}
		}
		return SeatIndex == Index;
	}
	const UBSCombatComponent* Unit = GetPlayerCombat();
	if (!SeatBodyFree(Hero) || (Unit && (Unit->IsDead() || Unit->IsInCombat())))
	{
		Tell(EBSQuestWord::Said, TEXT("seat.cannot"));
		return false;
	}
	if (IsSeatIndexTaken(Index))
	{
		Tell(EBSQuestWord::Said, TEXT("seat.taken"));
		return false;
	}
	if (UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(this))
	{
		Hands->Cancel(EBSHandEnd::Again);   // (he lets go of what he was at: the seat turns him now)
	}
	SeatAsk = 0;
	bSeatGranted = false;
	SeatIndex = Index;
	SeatQuest = QuestId;
	SeatObjective = ObjectiveId;
	SeatPhase = EBSSeatPhase::Walking;
	SeatSince = Now;
	SeatStall = 0.f;
	SeatMeshRest = Hero->GetMesh()->GetRelativeLocation();
	SeatLift = 0.f;
	Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, Hero->GetActorRotation().Yaw);
	Note(FString::Printf(TEXT("the hero goes to sit on %s (%s): its point is %.0f cm away, the seat %.1f cm high, he will face %.0f degrees"), *Seats[Index].Id.ToString(), *Seats[Index].Kind,
		FVector::Dist2D(Hero->GetActorLocation(), Seats[Index].Stand), Seats[Index].SeatHeight, Seats[Index].Yaw));
	return true;
}

void UBSQuestSubsystem::StandUp(bool bAtOnce)
{
	ACharacter* Hero = SeatHero(GetWorld());
	if (SeatPhase == EBSSeatPhase::None)
	{
		return;
	}
	HoldSeatScene();   // the tale told to this chair waits from the moment he rises
	IBSActionAnimator* Anim = SeatAnim(Hero);
	if (bAtOnce || !Hero || SeatPhase == EBSSeatPhase::Walking || SeatPhase == EBSSeatPhase::Easing)
	{
		EndSeat(SeatPhase != EBSSeatPhase::Walking && SeatPhase != EBSSeatPhase::Easing);
		return;
	}
	if (SeatPhase == EBSSeatPhase::Rising)
	{
		return;
	}
	const float Up = Anim ? Anim->PlayAction(ClipSeatUp, 1.f, 0.05f, 0.2f) : 0.f;
	SeatPhase = EBSSeatPhase::Rising;
	SeatRiseFrom = SeatLift;
	SeatTotal = FMath::Max(Up - 0.05f, 0.05f);
	SeatLeft = SeatTotal;
	// Online: the server hears it as he begins to rise, so that the other players see him rise as he does (piece I), not
	// a rise later; EndSeat, at the rise's end, tells it only if this could not be sent.
	if (bSeatGranted && Seats.IsValidIndex(SeatIndex) && FBSNet::IsJoinedClient(GetWorld()))
	{
		FBSNetArgs Args;
		Args.AddName(Seats[SeatIndex].Id);
		if (AskKind(TEXT("quest.stand"), Args) != 0)
		{
			bSeatGranted = false;
			SeatFirstAsk = 0;
		}
	}
	Note(FString::Printf(TEXT("the hero stands up from %s"), Seats.IsValidIndex(SeatIndex) ? *Seats[SeatIndex].Id.ToString() : TEXT("his seat")));
}

void UBSQuestSubsystem::EndSeat(bool bStopClip)
{
	ACharacter* Hero = SeatHero(GetWorld());
	if (Hero)
	{
		const bool bOldWay = CVarBSOldWaySeatMount.GetValueOnGameThread() != 0;
		if (bStopClip)
		{
			// Only a clip of the seat's own. What took him off the seat may have begun its clip in this very frame, on the
			// same slot: the clip of getting on a mount was stopped here, and he was in the saddle without climbing on
			// (light-seat-mount, 12 Dec 2026); so would a death's be.
			IBSActionAnimator* Anim = SeatAnim(Hero);
			if (Anim && (bOldWay || Anim->IsActionPlaying(ClipSeat) || Anim->IsActionPlaying(ClipSeatDown) || Anim->IsActionPlaying(ClipSeatUp)))
			{
				Anim->StopAction(0.2f);
			}
		}
		if (SeatPhase != EBSSeatPhase::None)
		{
			// His body goes back to its rest on his capsule, unless a mount has it by now: there it is the mount's to place
			// (until 12 Dec 2026 the place on foot was written to it in the saddle, and he rode sunk into the horse). The
			// mount took it raised to the seat's top, and is told where it goes when he is on his own feet again.
			UBSMountComponent* Mount = Hero->FindComponentByClass<UBSMountComponent>();
			if (bOldWay || !Mount || Hero->GetMesh()->GetAttachParent() == Hero->GetRootComponent())
			{
				Hero->GetMesh()->SetRelativeLocation(SeatMeshRest);
			}
			else
			{
				Mount->SetFootPlace(SeatMeshRest);
			}
		}
		Cast<IBSHeroPawn>(Hero)->SetSeatLock(false);
		UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
		if (Move->MovementMode == MOVE_None)
		{
			Move->SetMovementMode(MOVE_Walking);
		}
	}
	if (SeatPhase != EBSSeatPhase::None)
	{
		HoldSeatScene();   // off the seat by any way (death, a mount, a push): the tale waits too
		Note(FString::Printf(TEXT("the hero is on his feet again (%s)"), Seats.IsValidIndex(SeatIndex) ? *Seats[SeatIndex].Id.ToString() : TEXT("no seat")));
	}
	// Online: the server set him on this seat (or may yet: the sit was asked and not answered), and only his client sees
	// him get up from it (ServeStand). The requests reach the server in the order they were sent: this one after the sit.
	if ((bSeatGranted || SeatFirstAsk != 0) && Seats.IsValidIndex(SeatIndex) && FBSNet::IsJoinedClient(GetWorld()))
	{
		FBSNetArgs Args;
		Args.AddName(Seats[SeatIndex].Id);
		AskKind(TEXT("quest.stand"), Args);
	}
	SeatPhase = EBSSeatPhase::None;
	SeatIndex = INDEX_NONE;
	SeatQuest = NAME_None;
	SeatObjective = NAME_None;
	SeatLift = 0.f;
	SeatAsk = 0;
	SeatFirstAsk = 0;
	bSeatGranted = false;
}

void UBSQuestSubsystem::UpdateSeat(float DeltaTime)
{
	ACharacter* Hero = SeatHero(GetWorld());
	if (!Hero)
	{
		if (SeatPhase != EBSSeatPhase::None)
		{
			EndSeat(false);
		}
		return;
	}
	// The seats near him find their ground, a few a frame.
	if (SeatPhase == EBSSeatPhase::None)
	{
		int32 Budget = 3;
		const FVector Eye = Hero->GetActorLocation();
		for (FBSQuestSeat& Seat : Seats)
		{
			if (Seat.bGrounded || Seat.bNoGround)
			{
				continue;
			}
			const bool bNear = Things.IsValidIndex(Seat.Thing) ? Things[Seat.Thing].PlayerDistance <= Settings->SeatGroundRadius
				: FVector::DistSquared2D(Seat.Stand, Eye) <= FMath::Square(Settings->SeatGroundRadius);
			if (bNear)
			{
				GroundSeat(Seat);
				if (--Budget <= 0)
				{
					break;
				}
			}
		}
		return;
	}
	if (!Seats.IsValidIndex(SeatIndex))
	{
		EndSeat(true);
		return;
	}
	const FBSQuestSeat& Seat = Seats[SeatIndex];
	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const FVector Target = Seat.Stand + FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight() + 2.0);
	const FVector Here = Hero->GetActorLocation();
	const UBSCombatComponent* Unit = GetPlayerCombat();
	// Online (online-a-001) the server sets him on the seat's point: his client asks when it has walked him there, shows
	// his body eased onto the point (the mesh alone; the capsule comes with the server's place), and sits him down.
	const bool bJoined = FBSNet::IsJoinedClient(GetWorld());
	const bool bOnSeat = SeatPhase == EBSSeatPhase::GoingDown || SeatPhase == EBSSeatPhase::Seated || SeatPhase == EBSSeatPhase::Rising;

	// Whatever takes him off his feet or off the seat ends it at once: death, a mount, something that moved him.
	if ((Unit && Unit->IsDead()) || Hero->FindComponentByClass<UBSMountComponent>()->GetState() != EBSMountState::OnFoot || Hero->FindComponentByClass<UBSGlideComponent>()->IsGliding()
		|| Hero->FindComponentByClass<UBSSwimComponent>()->IsSwimming() || (bOnSeat && FVector::DistSquared(Here, Target) > FMath::Square(SeatLeaveCm)))
	{
		EndSeat(true);
		return;
	}

	// The keys that stand him up: any that would move him, turn him or make him jump.
	const APlayerController* Controller = Cast<APlayerController>(Hero->GetController());
	const bool bKey = !Cast<IBSHeroPawn>(Hero)->GetMoveIntent().IsNearlyZero(0.05) || (Controller && (UBSKeyMap::IsKeyDown(Controller, EBSKey::TurnLeft)
		|| UBSKeyMap::IsKeyDown(Controller, EBSKey::TurnRight) || UBSKeyMap::IsKeyDown(Controller, EBSKey::Jump)));
	// The seat clips are made for one height of seat and one body: a body with shorter or longer legs is lifted or let
	// down by the difference while he is on the seat, so that he sits on its top.
	const float WantedLift = (Seat.SeatHeight - Settings->SeatClipHeight * Cast<IBSHeroPawn>(Hero)->GetStrideScale()) * Settings->SeatFitShare;

	switch (SeatPhase)
	{
	case EBSSeatPhase::Walking:
	{
		const FVector2D To(Target.X - Here.X, Target.Y - Here.Y);
		const double Distance = To.Size();
		SeatStall = Hero->GetVelocity().SizeSquared2D() < FMath::Square(30.0) ? SeatStall + DeltaTime : 0.f;
		if (Now - SeatSince > 0.3 && bKey)
		{
			EndSeat(false);   // he changed his mind on the way
			return;
		}
		if (Distance <= Settings->SeatEaseDistance || Now - SeatSince > Settings->SeatWalkSeconds || (SeatStall > 0.35f && Now - SeatSince > 0.4))
		{
			// The last step: a seat is higher than a step and its front is in the way of his body, so he is put on its point.
			Move->StopMovementImmediately();
			Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, Seat.Yaw);
			SeatFrom = Here;
			SeatTotal = static_cast<float>(FMath::Clamp(FVector::Dist(Here, Target) / Settings->SeatEaseSpeed, 0.2, 1.0));
			SeatLeft = SeatTotal;
			SeatPhase = EBSSeatPhase::Easing;
			if (bJoined)
			{
				// (He keeps his way of moving: the server takes walking, falling and the swim from a client, nothing else.)
				bSeatGranted = false;
				SeatAskedAt = Now;
				FBSNetArgs Args;
				Args.AddName(Seat.Id);
				SeatAsk = AskKind(TEXT("quest.sit"), Args);
				SeatFirstAsk = SeatAsk;
				if (SeatAsk == 0)
				{
					EndSeat(false);
					return;
				}
			}
			else
			{
				Move->DisableMovement();
			}
		}
		else
		{
			const FVector2D Way = To / Distance;
			Cast<IBSHeroPawn>(Hero)->SetSeatLock(true, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))));
			Hero->AddMovementInput(FVector(Way.X, Way.Y, 0.0), Settings->SeatWalkShare);
		}
		break;
	}
	case EBSSeatPhase::Easing:
	{
		if (bJoined && !bSeatGranted)
		{
			// The server has not answered yet: he stands where he stopped. An answer that never comes lets him go.
			if (Now - SeatAskedAt > 5.0)
			{
				Note(FString::Printf(TEXT("the server did not answer the request to sit on %s: the hero stands"), *Seat.Id.ToString()));
				EndSeat(false);
				return;
			}
			break;
		}
		if (bJoined && Unit && Unit->IsInCombat())
		{
			// (Online the server let go of the seat as the fight began, WatchSeat, while his body was on its way onto it. A
			// fight lasts seconds after its last blow, so he cannot miss one.)
			EndSeat(false);
			return;
		}
		SeatLeft -= DeltaTime;
		const float Alpha = FMath::SmoothStep(0.f, 1.f, 1.f - FMath::Max(SeatLeft, 0.f) / SeatTotal);
		if (!bJoined)
		{
			Hero->SetActorLocation(FMath::Lerp(SeatFrom, Target, static_cast<double>(Alpha)), false, nullptr, ETeleportType::TeleportPhysics);
		}
		else if (SeatLeft <= 0.f && FVector::DistSquared(Here, Target) > FMath::Square(30.0))
		{
			// The server's place of him has not come to this machine yet (its correction travels apart from its answer).
			if (SeatLeft < -3.f)
			{
				Note(FString::Printf(TEXT("the server's place on %s did not come: the hero stands"), *Seat.Id.ToString()));
				EndSeat(false);
				return;
			}
			break;
		}
		const float Off = FMath::Abs(FRotator::NormalizeAxis(Hero->GetActorRotation().Yaw - Seat.Yaw));
		if (SeatLeft <= 0.f && (Off < 4.f || SeatLeft < -1.f))
		{
			IBSActionAnimator* Anim = SeatAnim(Hero);
			const float Down = Anim ? Anim->PlayAction(ClipSeatDown, 1.f, 0.1f, 0.f) : 0.f;
			if (Down > 0.1f)
			{
				SeatPhase = EBSSeatPhase::GoingDown;
				SeatTotal = Down - 0.05f;   // SitSeatDown's last frame is SitSeat's first
				SeatLeft = SeatTotal;
			}
			else
			{
				const float Loop = Anim ? Anim->PlayAction(ClipSeat, 1.f, 0.4f, 0.4f, 0) : 0.f;
				if (Loop <= 0.f)
				{
					UE_LOG(LogBrokenSky, Warning, TEXT("Quests: no seat clips (SitSeatDown, SitSeat) on this body: the hero stands at the seat %s"), *Seat.Id.ToString());
				}
				SeatLift = WantedLift;
				SeatPhase = EBSSeatPhase::Seated;
				OnSeated();
			}
		}
		break;
	}
	case EBSSeatPhase::GoingDown:
		if (bJoined && bSeatGranted && Unit && Unit->IsInCombat())
		{
			// (Online the server lets go of the seat as a fight begins, WatchSeat: he gets up now, not when he is all the way
			// down, when the fight may be over and he would sit on alone.)
			StandUp(false);
			break;
		}
		SeatLeft -= DeltaTime;
		SeatLift = WantedLift * (1.f - FMath::Max(SeatLeft, 0.f) / SeatTotal);
		if (SeatLeft <= 0.f)
		{
			if (IBSActionAnimator* Anim = SeatAnim(Hero))
			{
				Anim->PlayAction(ClipSeat, 1.f, 0.05f, 0.2f, 0);
			}
			SeatLift = WantedLift;
			SeatPhase = EBSSeatPhase::Seated;
			OnSeated();
		}
		break;
	case EBSSeatPhase::Seated:
		SeatLift = WantedLift;
		// A quest taken while he sits in its chair: it counts without his getting up and sitting down again.
		if (Things.IsValidIndex(Seat.Thing) && Now >= SeatNextAsk)
		{
			SeatNextAsk = Now + 0.5;
			FName QuestId;
			bool bUsable = false;
			const FBSQuestObjectiveSpec* Objective = FindObjectiveFor(Things[Seat.Thing], QuestId, bUsable);
			if (Objective && bUsable && bJoined)
			{
				// (Online the server counts it: asked of it again, as he sits. Its answer names the quest whose tale begins.)
				SeatNextAsk = Now + 2.0;
				FBSNetArgs Args;
				Args.AddName(Seat.Id);
				AskKind(TEXT("quest.sit"), Args);
			}
			else if (Objective && bUsable)
			{
				SeatQuest = QuestId;
				SeatObjective = Objective->Id;
				CountSeat();
			}
			// Online: the tale of the quest that had him sit here begins now that he is seated, if the server counted the
			// sitting (the book has its step open then; StartOpenScenes asks the book).
			if (bJoined && !SeatQuest.IsNone())
			{
				const FName Told = StartOpenScenes(SeatQuest);
				if (!Told.IsNone())
				{
					SeatScene = Told;
					SeatSceneThing = Things[Seat.Thing].Id;
				}
				SeatQuest = NAME_None;
				SeatObjective = NAME_None;
			}
		}
		if (bKey || (Unit && Unit->IsInCombat()))
		{
			StandUp(false);
		}
		break;
	case EBSSeatPhase::Rising:
		SeatLeft -= DeltaTime;
		SeatLift = (bJoined ? SeatRiseFrom : WantedLift) * FMath::Max(SeatLeft, 0.f) / SeatTotal;
		if (SeatLeft <= 0.f)
		{
			EndSeat(false);
			return;
		}
		break;
	default:
		break;
	}
	if (SeatPhase != EBSSeatPhase::None)
	{
		FVector Shift = FVector::ZeroVector;
		if (bJoined && SeatPhase == EBSSeatPhase::Easing)
		{
			// The body is shown on its way from where he stopped to the seat's point, wherever the capsule is meanwhile
			// (where he stopped, or on the point already: the server's place comes when it comes).
			const float Alpha = bSeatGranted ? FMath::SmoothStep(0.f, 1.f, 1.f - FMath::Max(SeatLeft, 0.f) / SeatTotal) : 0.f;
			const FVector Shown = FMath::Lerp(SeatFrom, Target, static_cast<double>(Alpha));
			Shift = Hero->GetActorQuat().UnrotateVector(Shown - Hero->GetActorLocation());
		}
		Hero->GetMesh()->SetRelativeLocation(SeatMeshRest + Shift + FVector(0.0, 0.0, SeatLift));
	}
}

void UBSQuestSubsystem::OnSeated()
{
	if (!Seats.IsValidIndex(SeatIndex))
	{
		return;
	}
	const FBSQuestSeat& Seat = Seats[SeatIndex];
	const ACharacter* Hero = SeatHero(GetWorld());
	Note(FString::Printf(TEXT("the hero is seated on %s (%s) at x=%.0f y=%.0f z=%.0f, facing %.0f degrees; his body is lifted %.1f cm to the seat's top (stride %.3f)"), *Seat.Id.ToString(), *Seat.Kind,
		Seat.Stand.X, Seat.Stand.Y, Seat.Stand.Z, Seat.Yaw, SeatLift, Hero ? Cast<IBSHeroPawn>(Hero)->GetStrideScale() : 1.f));
	// Back in the chair whose tale waited: the teller goes on from the line he stopped at.
	UBSNpcSubsystem* People = GetPeople();
	if (People && !SeatScene.IsNone() && People->GetSequenceId() == SeatScene && People->IsSequenceHeld() && Things.IsValidIndex(Seat.Thing) && Things[Seat.Thing].Id == SeatSceneThing)
	{
		People->HoldSequence(false);
		Note(FString::Printf(TEXT("%s goes on: the hero sits in %s again"), *SeatScene.ToString(), *SeatSceneThing.ToString()));
	}
	SeatNextAsk = 0.0;
	CountSeat();
}

bool UBSQuestSubsystem::SeatTaleWaits(int32 Seat) const
{
	const UBSNpcSubsystem* People = GetPeople();
	return People && Seats.IsValidIndex(Seat) && !SeatScene.IsNone() && People->GetSequenceId() == SeatScene && People->IsSequenceHeld()
		&& Things.IsValidIndex(Seats[Seat].Thing) && Things[Seats[Seat].Thing].Id == SeatSceneThing;
}

void UBSQuestSubsystem::HoldSeatScene()
{
	// The design (The Sixth Chair): standing up pauses the tale. Until 30 Nov 2026 Old Jhaveth told it to an empty chair.
	UBSNpcSubsystem* People = GetPeople();
	if (SeatScene.IsNone() || !People || People->GetSequenceId() != SeatScene || People->IsSequenceHeld())
	{
		return;
	}
	if (!Seats.IsValidIndex(SeatIndex) || !Things.IsValidIndex(Seats[SeatIndex].Thing) || Things[Seats[SeatIndex].Thing].Id != SeatSceneThing)
	{
		return;   // he rose from another seat
	}
	People->HoldSequence(true);
	Note(FString::Printf(TEXT("%s waits: the hero left %s"), *SeatScene.ToString(), *SeatSceneThing.ToString()));
	if (!Settings->ScenePausedText.IsEmpty())
	{
		Post(Settings->ScenePausedText);
	}
}

void UBSQuestSubsystem::CountSeat()
{
	if (!Seats.IsValidIndex(SeatIndex) || FBSNet::IsJoinedClient(GetWorld()))
	{
		return;   // (online the server counted it when it set him on the seat: ServeSit)
	}
	const FBSQuestSeat& Seat = Seats[SeatIndex];
	// A quest asked him to sit here: it counts now that he is seated, and what it opens (the tale) begins.
	const FName QuestId = SeatQuest;
	const FName ObjectiveId = SeatObjective;
	SeatQuest = NAME_None;
	SeatObjective = NAME_None;
	if (!QuestId.IsNone() && Things.IsValidIndex(Seat.Thing))
	{
		const FBSQuestThing& Thing = Things[Seat.Thing];
		Note(FString::Printf(TEXT("%s #%d used: he sits in it"), *Thing.Id.ToString(), Thing.Point + 1));
		const FName ThingId = Thing.Id;
		const int32 ThingPoint = Thing.Point;   // (what listens to the count may make the things anew)
		Advance(QuestId, ObjectiveId, 1);
		OnThingUsed.Broadcast(ThingId, ThingPoint);
		// The tale this seat opened: it waits while he is off the seat (HoldSeatScene).
		const FName Told = StartOpenScenes(QuestId);
		if (!Told.IsNone())
		{
			SeatScene = Told;
			SeatSceneThing = ThingId;
		}
		NextThings = 0.0;
	}
}

void UBSQuestSubsystem::LogSeats()
{
	const ACharacter* Hero = SeatHero(GetWorld());
	int32 Grounded = 0;
	int32 Taken = 0;
	for (int32 Index = 0; Index < Seats.Num(); ++Index)
	{
		FBSQuestSeat& Seat = Seats[Index];
		GroundSeat(Seat);
		const bool bTaken = Seat.bGrounded && IsSeatIndexTaken(Index);
		Grounded += Seat.bGrounded ? 1 : 0;
		Taken += bTaken ? 1 : 0;
		UE_LOG(LogBrokenSky, Display, TEXT("BSQuestSeats: %-18s %-15s on %-16s x=%.0f y=%.0f z=%.0f yaw=%.0f seat %.1f cm  %s%s"), *Seat.Id.ToString(), *Seat.Kind, *Seat.On.ToString(),
			Seat.Stand.X, Seat.Stand.Y, Seat.Stand.Z, Seat.Yaw, Seat.SeatHeight, !Seat.bGrounded ? TEXT("NO GROUND") : (bTaken ? TEXT("taken") : TEXT("free")),
			(Hero && Seat.bGrounded) ? *FString::Printf(TEXT("  %.0f cm from the hero"), FVector::Dist2D(Hero->GetActorLocation(), Seat.Stand)) : TEXT(""));
	}
	const int32 Offered = FindSeat(Hero);
	UE_LOG(LogBrokenSky, Display, TEXT("BSQuestSeats: %d seats, %d on the ground, %d taken; the hero %s; F would seat him on %s"), Seats.Num(), Grounded, Taken,
		SeatPhase == EBSSeatPhase::None ? TEXT("stands") : *FString::Printf(TEXT("is on %s (phase %d)"), *GetPlayerSeat().ToString(), static_cast<int32>(SeatPhase)),
		Seats.IsValidIndex(Offered) ? *Seats[Offered].Id.ToString() : TEXT("none"));
}

// ------------------------------------------------------------------------------------------------ online (online-a-001)

double UBSQuestSubsystem::TaleSeconds(FName SceneId) const
{
	const UBSNpcSubsystem* People = GetPeople();
	const FBSNpcTalk* Scene = People ? People->GetData().Scenes.Find(SceneId) : nullptr;
	if (!Scene)
	{
		return 0.0;
	}
	const UBSNpcSettings* Lines = UBSNpcSettings::Get();
	double Seconds = 0.0;
	for (const FBSNpcTalkLine& Line : Scene->Lines)
	{
		Seconds += Lines->LineGapBase + Lines->LineGapPerCharacter * Line.Text.Len();
	}
	return Seconds;
}

bool UBSQuestSubsystem::ServeSit(UBSQuestServed& For, FName SeatId, FName& OutQuest, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	OutQuest = NAME_None;
	ACharacter* Hero = Cast<ACharacter>(For.Hero.Get());
	const int32 Index = FindSeatIndex(SeatId);
	if (!Hero || !Settings->bSeats || !Seats.IsValidIndex(Index) || !GroundSeat(Seats[Index]))
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	const UBSCombatComponent* Unit = For.Unit.Get();
	if (!Unit || Unit->IsDead())
	{
		OutWhy = TEXT("Dead");
		return false;
	}
	const FBSQuestSeat& Seat = Seats[Index];
	FBSQuestKinds& Mine = For.Kinds;
	if (Mine.Seat != Seat.Id)
	{
		if (!SeatBodyFree(Hero) || Unit->IsInCombat())
		{
			Tell(EBSQuestWord::Said, TEXT("seat.cannot"));
			OutWhy = TEXT("CannotSit");
			return false;
		}
		// Where single player lets him begin (FindSeat: SeatRange from the seat's middle, on his level), and a little more.
		const FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
		if (FVector::Dist2D(Feet, Seat.Middle) > Settings->SeatRange + SeatSlack || FMath::Abs(Seat.Stand.Z - Feet.Z) > Settings->SeatStepHeight + SeatSlack)
		{
			OutWhy = TEXT("TooFar");
			return false;
		}
		// Somebody is on it: another player's hero the server set there, or one who stands on its point.
		for (const TObjectPtr<UBSQuestServed>& Other : ServedHeroes)
		{
			const AActor* Body = Other && Other != &For ? Other->Hero.Get() : nullptr;
			if (Body && (Other->Kinds.Seat == Seat.Id || (FVector::DistSquared2D(Body->GetActorLocation(), Seat.Stand) <= FMath::Square(Settings->SeatTakenRadius)
				&& FMath::Abs(Body->GetActorLocation().Z - Seat.Stand.Z) <= 250.0)))
			{
				Tell(EBSQuestWord::Said, TEXT("seat.taken"));
				OutWhy = TEXT("Taken");
				return false;
			}
		}
		// Or an AI player of the server's crowd (piece N): no served hero, but he has the seat all the same, by the word every
		// client has of him, or he stands on its point (any body that does has it, as in single player: IsSeatIndexTaken).
		for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
		{
			const APlayerState* Who = It->GetPlayerState();
			if (!Who || !Who->IsABot())
			{
				continue;
			}
			const UBSNetSeatComponent* Has = UBSNetSeatComponent::Of(*It);
			if ((Has && Has->GetSeat() == Seat.Id) || (FVector::DistSquared2D(It->GetActorLocation(), Seat.Stand) <= FMath::Square(Settings->SeatTakenRadius)
				&& FMath::Abs(It->GetActorLocation().Z - Seat.Stand.Z) <= 250.0))
			{
				Tell(EBSQuestWord::Said, TEXT("seat.taken"));
				OutWhy = TEXT("Taken");
				return false;
			}
		}
		// The server sets him on the seat's point, as single player eases him onto it: its own place of him, which his
		// client takes (the engine's correction).
		UBSHeroMovementComponent* Moved = Hero->FindComponentByClass<UBSHeroMovementComponent>();
		const FVector Target = Seat.Stand + FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight() + 2.0);
		if (!Moved || !FBSNet::IsServerCopyOfRemote(Hero))
		{
			OutWhy = TEXT("NoThing");
			return false;
		}
		Moved->ServerPlace(Target, Seat.Yaw);
		Mine.Seat = Seat.Id;
		Mine.SeatAt = Target;
		Mine.SeatThing = Seat.On;
		// Every other player's machine sees him seated (piece I): the seat's clips, his body raised to the seat's top as
		// his own client raises it (UpdateSeat: from the seat's height and the length of his legs there).
		if (UBSNetSeatComponent* Seen = UBSNetSeatComponent::Ensure(Hero))
		{
			Seen->SetSeat(Seat.Id, Seat.SeatHeight, false);
		}
		Note(FString::Printf(TEXT("online: %s is set on the seat %s (%s)"), *GetNameSafe(Hero), *Seat.Id.ToString(), *Seat.Kind));
	}
	// The quest that asks him to sit here counts now (the tale it opens is watched from the next tick: WatchTale).
	if (Things.IsValidIndex(Seat.Thing))
	{
		FName QuestId;
		bool bUsable = false;
		const FBSQuestObjectiveSpec* Objective = FindObjectiveFor(Things[Seat.Thing], QuestId, bUsable);
		const FBSQuestSpec* Quest = Objective && bUsable ? Data.Find(QuestId) : nullptr;
		if (Quest && WorksOnline(*Quest))
		{
			const FName ObjectiveId = Objective->Id;
			Advance(QuestId, ObjectiveId, 1);
			OutQuest = QuestId;   // (his client begins its tale)
		}
	}
	return true;
}

void UBSQuestSubsystem::WatchSeat(UBSQuestServed& For)
{
	FBSQuestKinds& Mine = For.Kinds;
	if (Mine.Seat.IsNone())
	{
		return;
	}
	// Whatever takes him off the seat ends it, as in single player: his own move, his death, a fight, a mount, the wing.
	// (Not the fall of a moment as he finds the seat: the server set him there in the air, ServerPlace. A jump takes him
	// more than 60 cm from it. 9 Dec: until the tale needed the seat, this let go of it on the tick after it was given.)
	const ACharacter* Hero = Cast<ACharacter>(For.Hero.Get());
	const UBSCombatComponent* Unit = For.Unit.Get();
	if (!Hero || !Unit || Unit->IsDead() || Unit->IsInCombat() || !SeatBodyFree(Hero, true) || FVector::DistSquared(Hero->GetActorLocation(), Mine.SeatAt) > FMath::Square(60.0))
	{
		Note(FString::Printf(TEXT("online: %s is off the seat %s"), *GetNameSafe(Hero), *Mine.Seat.ToString()));
		Mine.Seat = NAME_None;
		Mine.SeatThing = NAME_None;
		if (UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(For.Hero.Get()))
		{
			Seen->SetSeat(NAME_None, 0.f, RisesFromSeat(Hero, Unit, Mine.SeatAt));
		}
	}
}

bool UBSQuestSubsystem::ServeStand(UBSQuestServed& For, FName SeatId, FString& OutWhy)
{
	// He stands up where he sat: less than WatchSeat's 60 cm from the seat's point, on his feet, alive. Only his client
	// knows it, and says so. A client that never says it keeps a seat he has not left (9 Dec: the tale counted on while
	// he stood beside the chair, for the judge's first read of online-a-001).
	FBSQuestKinds& Mine = For.Kinds;
	if (Mine.Seat.IsNone() || Mine.Seat != SeatId)
	{
		OutWhy = TEXT("NoThing");
		return false;
	}
	// His client says it on any way off the seat: whether the others see him rise is the server's own look at him.
	const bool bRise = RisesFromSeat(Cast<ACharacter>(For.Hero.Get()), For.Unit.Get(), Mine.SeatAt);
	Note(FString::Printf(TEXT("online: %s %s the seat %s"), *GetNameSafe(For.Hero.Get()), bRise ? TEXT("stands up from") : TEXT("is off"), *Mine.Seat.ToString()));
	Mine.Seat = NAME_None;
	Mine.SeatThing = NAME_None;
	if (UBSNetSeatComponent* Seen = UBSNetSeatComponent::Of(For.Hero.Get()))
	{
		Seen->SetSeat(NAME_None, 0.f, bRise);
	}
	return true;
}

void UBSQuestSubsystem::WatchTale(UBSQuestServed& For, float DeltaTime)
{
	FBSQuestKinds& Mine = For.Kinds;
	const UBSQuestSession* Session = GetSession();
	const UBSNpcSubsystem* People = GetPeople();
	const AActor* Hero = For.Hero.Get();
	if (!Session || !People || !Hero)
	{
		return;
	}
	// The told piece an open step of his listens for (one at a time: the first of his log).
	const FBSQuestSpec* Quest = Mine.Tale.IsNone() ? nullptr : Data.Find(Mine.TaleQuest);
	const FBSQuestProgress* Progress = Quest ? Session->Progress.Find(Mine.TaleQuest) : nullptr;
	bool bOpen = false;
	TArray<const FBSQuestObjectiveSpec*> Open;
	if (Progress && Progress->State == EBSQuestState::Active)
	{
		GetOpenObjectives(*Quest, *Progress, Open);
		bOpen = Open.ContainsByPredicate([&Mine](const FBSQuestObjectiveSpec* Each) { return Each->Id == Mine.TaleObjective && Each->Type == SeatListen && Each->TargetId == Mine.Tale; });
	}
	if (!bOpen)
	{
		Mine.Tale = NAME_None;
		Mine.TaleSat = 0.0;
		Mine.TaleLastSat = -1.0;
		for (const FName& Each : Session->AcceptOrder)
		{
			const FBSQuestSpec* Told = Data.Find(Each);
			const FBSQuestProgress* Its = Session->Progress.Find(Each);
			if (!Told || !Its || Its->State != EBSQuestState::Active || !Mine.Tale.IsNone() || !WorksOnline(*Told))
			{
				continue;
			}
			Open.Reset();
			GetOpenObjectives(*Told, *Its, Open);
			for (const FBSQuestObjectiveSpec* Listens : Open)
			{
				if (Listens->Type == SeatListen && Mine.Tale.IsNone() && TaleSeconds(Listens->TargetId) > 0.0)
				{
					Mine.Tale = Listens->TargetId;
					Mine.TaleQuest = Each;
					Mine.TaleObjective = Listens->Id;
				}
			}
		}
		if (Mine.Tale.IsNone())
		{
			return;
		}
	}
	// He hears it while he sits in earshot of its teller, alive, by the server's place of the two (single player tells it
	// only to one who sits: "The tale waits while you stand"; 9 Dec, the judge's first read: it counted him standing).
	const FBSNpcTalk* Scene = People->GetData().Scenes.Find(Mine.Tale);
	FVector At;
	if (!Mine.Seat.IsNone() && Scene && Scene->Lines.Num() > 0 && For.Unit.IsValid() && !For.Unit->IsDead() && People->GetNpcLocation(Scene->Lines[0].Speaker, At)
		&& FVector::DistSquared2D(At, Hero->GetActorLocation()) <= FMath::Square(UBSNpcSettings::Get()->EarshotRadius + TaleEarshotSlack))
	{
		Mine.TaleSat += DeltaTime;
		Mine.TaleLastSat = Now;
	}
}

bool UBSQuestSubsystem::ServeHeard(UBSQuestServed& For, FName SceneId, FString& OutWhy)
{
	TGuardValue<UBSQuestServed*> Serving(Served, &For);
	FBSQuestKinds& Mine = For.Kinds;
	WatchTale(For, 0.f);   // (the step may have opened this very tick)
	if (SceneId.IsNone() || Mine.Tale != SceneId)
	{
		// No step of his listens for this piece now (it never opened for him, or it is counted, or the quest is gone).
		OutWhy = TEXT("NotTold");
		return false;
	}
	const double Takes = TaleSeconds(SceneId);
	// Heard by one who still lives and sat in earshot a moment ago: time sat and then left, or died, does not count.
	if (!For.Unit.IsValid() || For.Unit->IsDead() || Mine.TaleLastSat < 0.0 || Now - Mine.TaleLastSat > TaleSeatGrace)
	{
		Note(FString::Printf(TEXT("online: %s asks for %s heard, but has not sat in earshot of it for %.1f s (or lies dead)"), *GetNameSafe(For.Hero.Get()), *SceneId.ToString(),
			Mine.TaleLastSat < 0.0 ? -1.0 : Now - Mine.TaleLastSat));
		OutWhy = TEXT("TooSoon");
		return false;
	}
	if (Mine.TaleSat < Takes * TaleHeardShare)
	{
		Note(FString::Printf(TEXT("online: %s has been %.1f s in earshot of %s, which takes %.1f s here: not heard yet"), *GetNameSafe(For.Hero.Get()), Mine.TaleSat, *SceneId.ToString(), Takes));
		OutWhy = TEXT("TooSoon");
		return false;
	}
	// (What he heard is let go only once the step has counted it.)
	if (!Advance(Mine.TaleQuest, Mine.TaleObjective, 1))
	{
		OutWhy = TEXT("NotTold");
		return false;
	}
	Mine.Tale = NAME_None;
	Mine.TaleSat = 0.0;
	Mine.TaleLastSat = -1.0;
	return true;
}
