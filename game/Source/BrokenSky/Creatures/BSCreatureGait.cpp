// A walk that starts and stops with clips of its own. The demon has the designer's WalkStart (out of his stance into the
// walk's first frame) and WalkStop (two steps to a stand, or its second step alone). A body with both clips and their
// ground in mount_clips.json ("ground_cm": how far over the floor the body comes by each frame, so that the foot that
// stands in the clip stands on the floor) walks like this in a fight:
//
//   Still -> Start (the start's clip) -> Walk (the walk, by its stride) -> Stop (the stop's clip) -> Still
//
// One number decides everything: the ground the body has covered in the piece. The rules move the body at the speed the
// clip has at that place (TickGait, where the rules run), and every machine with a picture puts the legs where the
// same number says (ShowGait: IBSActionAnimator::HoldGait). So the feet hold the floor whatever the frame rate, a
// snare or a long frame does, and a client's picture needs only the piece from the server: it counts the ground itself
// from what it sees.
//
// A stop begins only where a foot lands: the left at the stride's start (the whole stop, two steps), the right at its
// middle (the stop's second step alone). So he cannot stop anywhere: his brain says how far it still is to where he
// means to stand and how far short of it he may end, and he takes the first landing whose stop ends within that.
// Nothing else begins on him while he walks or settles (IsGaitBusy): an ability that is due asks for a stop first.

#include "BSCreature.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	/** Standing into the start's clip; the start's last frame into the walk's first and the walk into the stop (the same
	 *  pose on both sides); the stop's last frame into standing. Seconds. */
	const float GaitStartBlend = 0.25f;
	const float GaitJoinBlend = 0.1f;
	const float GaitRestBlend = 0.4f;
	/** It steps off once it faces its way within 20 degrees: until then it turns where it stands. */
	const float GaitFacingCos = 0.94f;
	/** A piece is never slower than this, cm a second (a clip's first and last frames hardly move). */
	const float GaitSlowest = 12.f;
}

float FBSGaitFacts::SecondsAt(const TArray<float>& Way, float Fps, float Cm)
{
	if (Way.Num() < 2 || Cm <= Way[0])
	{
		return 0.f;
	}
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		if (Cm <= Way[Index])
		{
			const float Span = Way[Index] - Way[Index - 1];
			const float Share = Span > UE_KINDA_SMALL_NUMBER ? (Cm - Way[Index - 1]) / Span : 1.f;
			return (static_cast<float>(Index - 1) + Share) / FMath::Max(Fps, 1.f);
		}
	}
	return static_cast<float>(Way.Num() - 1) / FMath::Max(Fps, 1.f);
}

float FBSGaitFacts::SpeedAt(const TArray<float>& Way, float Fps, float Cm)
{
	if (Way.Num() < 2)
	{
		return 0.f;
	}
	int32 Index = 1;
	while (Index < Way.Num() - 1 && Cm > Way[Index])
	{
		++Index;
	}
	return FMath::Max(Way[Index] - Way[Index - 1], 0.f) * Fps;
}

float FBSGaitFacts::SideSlopeAt(const TArray<float>& Way, const TArray<float>& Side, float Cm)
{
	if (Way.Num() < 2 || Side.Num() != Way.Num())
	{
		return 0.f;
	}
	int32 Index = 1;
	while (Index < Way.Num() - 1 && Cm > Way[Index])
	{
		++Index;
	}
	const float Forward = Way[Index] - Way[Index - 1];
	return Forward > 0.05f ? FMath::Clamp((Side[Index] - Side[Index - 1]) / Forward, -2.f, 2.f) : 0.f;
}

void ABSCreature::SetGaitPiece(EBSGaitPiece Piece, float Cm, float FromCm)
{
	static const TCHAR* Words[] = {TEXT("still"), TEXT("start"), TEXT("walk"), TEXT("stop")};
	UE_LOG(LogBrokenSky, Log, TEXT("Creatures: %s's walk: %s after %.1f cm -> %s at %.1f cm (from %.1f cm of its clip); %.0f cm to go, %.0f cm of slack"), *Spec.Id.ToString(),
		Words[static_cast<uint8>(GaitPiece)], GaitCm, Words[static_cast<uint8>(Piece)], Cm, FromCm, GaitLeftCm, GaitSlackCm);
	GaitPiece = Piece;
	GaitCm = Cm;
	GaitFromCm = FromCm;
	GaitStalledFor = 0.f;
	// (Where the piece began: a piece entered a little way in, past a landing, began that far behind where it stands.)
	GaitAt = GetActorLocation() - GetActorForwardVector() * (Cm * FMath::Max(static_cast<float>(GetMesh()->GetComponentScale().Z), 0.01f));
	if (++GaitSerial == 0)
	{
		GaitSerial = 1;   // (0 is "it has never walked": whoever joins then has nothing to show)
	}
}

void ABSCreature::EndGait()
{
	bGaitWanted = false;
	bGaitStopAsked = false;
	if (GaitPiece != EBSGaitPiece::Still)
	{
		SetGaitPiece(EBSGaitPiece::Still, 0.f, 0.f);
	}
}

void ABSCreature::GaitTowards(const FVector& Point, float LeftCm, float SlackCm, float DeltaSeconds)
{
	const FVector To = Point - GetActorLocation();
	TurnTowards(Point, DeltaSeconds);
	bGaitWanted = true;
	GaitLeftCm = LeftCm;
	GaitSlackCm = SlackCm;
	bGaitFacing = To.SizeSquared2D() < 1.0 || FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) >= GaitFacingCos;
}

void ABSCreature::TickGait(float DeltaSeconds)
{
	if (!Gait.bHas)
	{
		return;
	}
	const bool bWanted = bGaitWanted;
	const bool bStopAsked = bGaitStopAsked;
	bGaitWanted = false;
	bGaitStopAsked = false;
	const float Scale = FMath::Max(static_cast<float>(GetMesh()->GetComponentScale().Z), 0.01f);
	const FVector Here = GetActorLocation();
	const FVector Ahead = GetActorForwardVector();
	// (The ground it has covered is the way it has gone ahead: a stop that settles it to one side goes aside as well.)
	const float Moved = bGaitLastKnown ? FMath::Max(static_cast<float>(FVector::DotProduct(Here - GaitLast, Ahead)), 0.f) / Scale : 0.f;
	GaitLast = Here;
	bGaitLastKnown = true;
	if (State != EBSCreatureState::Fight || bScriptHeld || Combat->IsDead())
	{
		EndGait();   // a death, a script's hold, the way home: no stop is played
		GaitRestLeft = 0.f;
		return;
	}
	const float Half = FMath::Max(Gait.StrideCm * 0.5f, 1.f);
	// A landing: does it stop here? When its brain asks for a stand or no longer wants to walk; else when this stop
	// ends near enough to where it means to stand (the first such landing: the next one's stop ends a stride further).
	auto StopsHere = [&](bool bRightFoot, float Over)
	{
		const float StopCm = Gait.StopLength() - (bRightFoot ? Gait.StopShortCm : Gait.StopLongCm) - Over;
		return bStopAsked || !bWanted || GaitLeftCm / Scale - StopCm <= GaitSlackCm / Scale;
	};
	switch (GaitPiece)
	{
	case EBSGaitPiece::Still:
		GaitRestLeft = FMath::Max(GaitRestLeft - DeltaSeconds, 0.f);
		// (Not while its brain asks for a stand: an ability is due and begins on the next frame. Without this it walked
		// on in the very frame its rest ended, and the ability that had stopped it never began: the demon went a start
		// and a stop at a time towards a hero far away and threw no fireball.)
		if (bWanted && !bStopAsked && bGaitFacing && GaitRestLeft <= 0.f && !Combat->IsCasting() && !Combat->IsRooted())
		{
			SetGaitPiece(EBSGaitPiece::Start, 0.f, 0.f);
		}
		break;
	case EBSGaitPiece::Start:
		GaitCm += Moved;
		if (GaitCm >= Gait.StartLength())
		{
			// The start's last frame is the walk's first: its left foot has landed, and it may stop from there already.
			const float Over = GaitCm - Gait.StartLength();
			const bool bStops = StopsHere(false, Over);
			SetGaitPiece(bStops ? EBSGaitPiece::Stop : EBSGaitPiece::Walk, Over, bStops ? Gait.StopLongCm : 0.f);
		}
		break;
	case EBSGaitPiece::Walk:
	{
		const int32 Before = FMath::FloorToInt32(GaitCm / Half);
		GaitCm += Moved;
		const int32 Landed = FMath::FloorToInt32(GaitCm / Half);
		if (Landed != Before)
		{
			const bool bRightFoot = (Landed % 2) != 0;
			const float Over = GaitCm - static_cast<float>(Landed) * Half;
			if (StopsHere(bRightFoot, Over))
			{
				SetGaitPiece(EBSGaitPiece::Stop, Over, bRightFoot ? Gait.StopShortCm : Gait.StopLongCm);
			}
		}
		break;
	}
	case EBSGaitPiece::Stop:
		GaitCm += Moved;
		if (GaitFromCm + GaitCm >= Gait.StopLength() - 0.5f)
		{
			GetCharacterMovement()->StopMovementImmediately();
			SetGaitPiece(EBSGaitPiece::Still, 0.f, 0.f);
			GaitRestLeft = GaitRestBlend;
		}
		break;
	}
	if (GaitPiece == EBSGaitPiece::Still)
	{
		return;
	}
	// The body goes the way it faces at the speed its piece has where it is, and as far aside as its clip settles it
	// there (the stop sets the demon 9 cm to his left over his standing feet).
	const float Speed = GaitPiece == EBSGaitPiece::Start ? FBSGaitFacts::SpeedAt(Gait.StartCm, Gait.Fps, GaitCm)
		: GaitPiece == EBSGaitPiece::Stop ? FBSGaitFacts::SpeedAt(Gait.StopCm, Gait.Fps, GaitFromCm + GaitCm) : Gait.WalkSpeed;
	const float Aside = GaitPiece == EBSGaitPiece::Start ? FBSGaitFacts::SideSlopeAt(Gait.StartCm, Gait.StartSide, GaitCm)
		: GaitPiece == EBSGaitPiece::Stop ? FBSGaitFacts::SideSlopeAt(Gait.StopCm, Gait.StopSide, GaitFromCm + GaitCm) : 0.f;
	const bool bRooted = Combat->IsRooted();
	if (!bRooted)
	{
		// Its speed over the ground is its clips' own, whatever its scale (creatures.json: walk_cm_s is the kind's speed
		// on the ground). Its legs are placed by the ground it has covered in its clips' units (the ground by its scale),
		// so a body half as big again plays its walk at two thirds of the clip's rate and takes steps half as long again:
		// its feet stand still on the floor (8 Dec 2026: the demon one and a half times bigger; before, a scaled
		// body went faster by its scale).
		GetCharacterMovement()->MaxWalkSpeed = FMath::Max(Speed, GaitSlowest) * FMath::Sqrt(1.f + Aside * Aside) * Combat->GetSpeedShare();
		AddMovementInput((Ahead + GetActorRightVector() * Aside).GetSafeNormal2D(), 1.f);
	}
	// Held up by something that is not a root (a body in its way): it stands where it is, its legs settle.
	GaitStalledFor = (!bRooted && Moved < 2.f * DeltaSeconds) ? GaitStalledFor + DeltaSeconds : 0.f;
	if (GaitStalledFor > 0.6f)
	{
		EndGait();
		GaitRestLeft = GaitRestBlend;
	}
}

FVector ABSCreature::GetShownPlace() const
{
	// A client's capsule jumps to each of the server's words of its place, and the engine draws its mesh gliding from
	// the old place to the new one (the movement's smoothing: the mesh's offset in the world, which runs out to zero).
	// The legs go by the mesh. Counted by the capsule they stepped back and forth under a body that glides: 367 cm of
	// slide in a 247 cm walk on a joined client, 0.3 cm where the rules run (demon-001-fix-1).
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!HasAuthority() && Move && Move->HasPredictionData_Client())
	{
		if (const FNetworkPredictionData_Client_Character* Data = Move->GetPredictionData_Client_Character())
		{
			return GetActorLocation() + Data->MeshTranslationOffset;
		}
	}
	return GetActorLocation();
}

void ABSCreature::TakeGaitPiece(EBSGaitPiece Piece, const FVector& At, bool bShort)
{
	const float Scale = FMath::Max(static_cast<float>(GetMesh()->GetComponentScale().Z), 0.01f);
	GaitCm = Piece == EBSGaitPiece::Still ? 0.f : FMath::Max(static_cast<float>(FVector::DotProduct(GetShownPlace() - At, GetActorForwardVector())), 0.f) / Scale;
	GaitFromCm = Piece != EBSGaitPiece::Stop ? 0.f : bShort ? Gait.StopShortCm : Gait.StopLongCm;
	GaitPiece = Piece;
	GaitStalledFor = 0.f;
}

void ABSCreature::ShowGait(float DeltaSeconds)
{
	if (!Gait.bHas || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (!HasAuthority())
	{
		// A client: the piece is the server's word (OnRep_NetShow); the ground is counted from what the body drawn here
		// does (GetShownPlace: its mesh, not its capsule).
		const float Scale = FMath::Max(static_cast<float>(GetMesh()->GetComponentScale().Z), 0.01f);
		const FVector Here = GetShownPlace();
		const FVector Ahead = GetActorForwardVector();
		float Moved = bGaitLastKnown ? FMath::Max(static_cast<float>(FVector::DotProduct(Here - GaitLast, Ahead)), 0.f) / Scale : 0.f;
		GaitLast = Here;
		bGaitLastKnown = true;
		// The body stands already and the stop's clip is not over: it is finished at its own pace. Only once it has stood
		// for a moment: a body that waits one frame for the server's next word of its place has not stopped, and what it
		// then moves would be counted on top of the guess.
		GaitStalledFor = (GaitPiece == EBSGaitPiece::Stop && Moved < 2.f * DeltaSeconds) ? GaitStalledFor + DeltaSeconds : 0.f;
		if (GaitStalledFor > 0.15f)
		{
			Moved = FMath::Max(FBSGaitFacts::SpeedAt(Gait.StopCm, Gait.Fps, GaitFromCm + GaitCm), GaitSlowest) * DeltaSeconds / Scale;   // (the clip's units)
		}
		GaitCm += Moved;
		// The server's next piece, once the body drawn here is where the server's began it (or half a second on: a
		// body held up short of that place).
		if (bGaitNextDue && Combat->IsDead())
		{
			bGaitNextDue = false;   // (it fell on its way: the piece that waited is not played over its death)
		}
		if (bGaitNextDue)
		{
			GaitNextFor -= DeltaSeconds;
			if (FVector::DotProduct(Here - GaitNextAt, Ahead) >= 0.0 || GaitNextFor <= 0.f)
			{
				bGaitNextDue = false;
				TakeGaitPiece(GaitNext, GaitNextAt, bGaitNextShort);
			}
		}
	}
	UAnimInstance* Instance = GetMesh()->GetAnimInstance();
	IBSActionAnimator* Beast = Cast<IBSActionAnimator>(Instance);
	if (!Beast)
	{
		return;
	}
	// Its standing feet hold the floor while it lives (its clips stand differently from each other: BSActionAnimator.h).
	if (GaitFeetGivenTo.Get() != Instance)
	{
		GaitFeetGivenTo = Instance;
		Beast->SetStandingFeet(Gait.Feet, Gait.ToeRestCm);
	}
	Beast->HoldFeet(!Combat->IsDead());
	switch (GaitPiece)
	{
	case EBSGaitPiece::Still:
		if (bGaitShown)
		{
			Beast->HoldGait(NAME_None, 0.f, -1.f, GaitStartBlend, GaitRestBlend);
			bGaitShown = false;
		}
		return;
	case EBSGaitPiece::Start:
		if (GaitCm < Gait.StartLength())
		{
			Beast->HoldGait(Gait.StartClip, FBSGaitFacts::SecondsAt(Gait.StartCm, Gait.Fps, GaitCm), 0.f, GaitStartBlend, GaitJoinBlend);
		}
		else
		{
			// (A client whose body is past the start before the server's word of the walk has come: it walks on.)
			Beast->HoldGait(NAME_None, 0.f, FMath::Frac((GaitCm - Gait.StartLength()) / FMath::Max(Gait.StrideCm, 1.f)), GaitJoinBlend, GaitJoinBlend);
		}
		break;
	case EBSGaitPiece::Walk:
		Beast->HoldGait(NAME_None, 0.f, FMath::Frac(GaitCm / FMath::Max(Gait.StrideCm, 1.f)), GaitJoinBlend, GaitJoinBlend);
		break;
	case EBSGaitPiece::Stop:
		Beast->HoldGait(Gait.StopClip, FBSGaitFacts::SecondsAt(Gait.StopCm, Gait.Fps, GaitFromCm + GaitCm), -1.f, GaitJoinBlend, GaitRestBlend);
		break;
	}
	bGaitShown = true;
}
