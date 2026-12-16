// People a quest moves (task quests-002, 6 Dec 2026, the swindler in Highcrown): the swindler jumps up from his stool
// and runs off across Gate Court when the hero calls him a cheat, and stands panting where he gives out; the watchman
// walks over from his post when the hero hands him in; the swindler who paid the hero off goes back to his table and
// will not be talked to again. The quests say where and when (Quests/BSQuestSwindle.cpp); this file moves the bodies
// the way a patrol's riders are moved (UpdatePatrols): the body is put along the way each frame and given the speed,
// which the animation reads to walk or run.

#include "BSNpcSubsystem.h"
#include "BSActionAnimator.h"
#include "BSNpcCharacter.h"
#include "BSNpcData.h"
#include "BSNpcSettings.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	const FName GoPoseHeld(TEXT("held"));
	const FName GoPoseSitSeat(TEXT("sit_seat"));
	/** One who sits gets up before setting off: the seat's clip SitSeatUp takes about this long. */
	constexpr double GoUpSeconds = 1.15;
}

int32 UBSNpcSubsystem::FindPersonIndex(FName NpcId) const
{
	for (int32 Index = 0; Index < People.Num(); ++Index)
	{
		if (Data.Npcs.IsValidIndex(People[Index].Spec) && Data.Npcs[People[Index].Spec].Id == NpcId && People[Index].Copy == 0)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool UBSNpcSubsystem::SendPerson(FName NpcId, const TArray<FVector2D>& Way, float Speed, float EndYaw, bool bAtOnce)
{
	const int32 Index = FindPersonIndex(NpcId);
	if (Index == INDEX_NONE || Way.Num() == 0)
	{
		return false;
	}
	FBSNpcPerson& Person = People[Index];
	Person.GoWay.Reset();
	// The way begins where they stand now.
	Person.GoWay.Add(FVector2D(Person.Pos.X, Person.Pos.Y));
	for (const FVector2D& Point : Way)
	{
		if (FVector2D::Distance(Point, Person.GoWay.Last()) > 1.0)
		{
			Person.GoWay.Add(Point);
		}
	}
	Person.GoLength = 0.0;
	for (int32 Point = 1; Point < Person.GoWay.Num(); ++Point)
	{
		Person.GoLength += FVector2D::Distance(Person.GoWay[Point - 1], Person.GoWay[Point]);
	}
	Person.GoAt = 0.0;
	Person.GoSpeed = FMath::Max(Speed, 50.f);
	Person.GoEndYaw = EndYaw;
	Person.HeldClip = NAME_None;
	const bool bWasSeated = Person.Pose == GoPoseSitSeat;
	const bool bHeld = Person.Pose == GoPoseHeld;
	Person.Pose = NAME_None;
	ABSNpcCharacter* Body = Person.Body.Get();
	if (bAtOnce || Person.GoLength < 1.0 || !Body)
	{
		// Put at the end now: a save restored, or nobody near to see it (no body: the point moves alone).
		const FVector2D End = Person.GoWay.Last();
		Person.bGoing = false;
		Person.GoWay.Reset();
		Person.Pos = FVector(End.X, End.Y, Person.Pos.Z);
		Person.bGrounded = false;
		Person.SpotYaw = EndYaw;
		if (Body)
		{
			FVector Ground;
			if (FindGround(Person, Ground))
			{
				Person.Pos.Z = Ground.Z;
				Person.bGrounded = true;
			}
			const double Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Body->SetActorLocationAndRotation(Person.Pos + FVector(0.0, 0.0, Half + 1.0), FRotator(0.f, EndYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Body->SetFacingYaw(EndYaw);
			// Put there standing: a walk he was in leaves no speed behind for the animation to read.
			if (UCharacterMovementComponent* Move = Body->GetCharacterMovement())
			{
				Move->Velocity = FVector::ZeroVector;
			}
			// On his feet at once: whatever loop the body held (the seat, the panting) stops now.
			if (!Person.PoseShown.IsNone())
			{
				if (IBSActionAnimator* Anim = Body->GetMesh() ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr)
				{
					Anim->StopAction(0.f);
				}
				Person.PoseShown = NAME_None;
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("People: %s is put at x=%.0f y=%.0f, facing %.0f"), *NpcId.ToString(), End.X, End.Y, EndYaw);
		return true;
	}
	ShowPose(Person, false);   // gets up from the seat, or drops the loop he held
	Person.bGoing = true;
	Person.GoStartAt = Now + (bWasSeated ? GoUpSeconds : (bHeld ? 0.2 : 0.0));
	Person.bFacingPlayer = false;
	UE_LOG(LogBrokenSky, Display, TEXT("People: %s sets off along a way of %.0f m at %.0f cm/s%s"), *NpcId.ToString(), Person.GoLength / 100.0, Person.GoSpeed,
		bWasSeated ? TEXT(", getting up first") : TEXT(""));
	return true;
}

bool UBSNpcSubsystem::IsPersonGoing(FName NpcId) const
{
	const int32 Index = FindPersonIndex(NpcId);
	return Index != INDEX_NONE && People[Index].bGoing;
}

void UBSNpcSubsystem::UpdateGoing(float DeltaTime)
{
	for (int32 Index = 0; Index < People.Num(); ++Index)
	{
		FBSNpcPerson& Person = People[Index];
		if (!Person.bGoing || Now < Person.GoStartAt)
		{
			continue;
		}
		Person.GoAt = FMath::Min(Person.GoAt + static_cast<double>(Person.GoSpeed) * DeltaTime, Person.GoLength);
		// Where along the way, and which way it runs there.
		double Left = Person.GoAt;
		FVector2D At = Person.GoWay.Last();
		FVector2D Heading2D(1.0, 0.0);
		for (int32 Point = 1; Point < Person.GoWay.Num(); ++Point)
		{
			const FVector2D From = Person.GoWay[Point - 1];
			const FVector2D To = Person.GoWay[Point];
			const double Length = FVector2D::Distance(From, To);
			Heading2D = Length > 0.0 ? (To - From) / Length : Heading2D;
			if (Left <= Length || Point == Person.GoWay.Num() - 1)
			{
				At = From + Heading2D * FMath::Min(Left, Length);
				break;
			}
			Left -= Length;
		}
		const bool bArrived = Person.GoAt >= Person.GoLength - 0.5;
		Person.Pos = FVector(At.X, At.Y, Person.Pos.Z);
		FVector Ground;
		if (FindGround(Person, Ground))
		{
			Person.Pos.Z = Ground.Z;
			Person.bGrounded = true;
		}
		const float Yaw = bArrived ? Person.GoEndYaw : static_cast<float>(FVector(Heading2D, 0.0).Rotation().Yaw);
		Person.SpotYaw = Yaw;
		if (ABSNpcCharacter* Body = Person.Body.Get())
		{
			const double Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			Body->SetActorLocationAndRotation(Person.Pos + FVector(0.0, 0.0, Half + 1.0), FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			Body->SetFacingYaw(Yaw);
			if (UCharacterMovementComponent* Move = Body->GetCharacterMovement())
			{
				Move->Velocity = bArrived ? FVector::ZeroVector : FVector(Heading2D, 0.0) * static_cast<double>(Person.GoSpeed);
			}
		}
		if (bArrived)
		{
			Person.bGoing = false;
			Person.GoWay.Reset();
			UE_LOG(LogBrokenSky, Display, TEXT("People: %s has come to the end of the way at x=%.0f y=%.0f"), *Data.Npcs[Person.Spec].Id.ToString(), At.X, At.Y);
		}
	}
}

bool UBSNpcSubsystem::SetHeldClip(FName NpcId, FName Clip)
{
	const int32 Index = FindPersonIndex(NpcId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	FBSNpcPerson& Person = People[Index];
	const FName Wanted = Clip.IsNone() ? NAME_None : GoPoseHeld;
	if (Person.Pose == Wanted && Person.HeldClip == Clip)
	{
		return true;
	}
	Person.HeldClip = Clip;
	Person.Pose = Wanted;
	// A held loop shown again from its start (one loop for another).
	if (Person.PoseShown == GoPoseHeld && !Clip.IsNone())
	{
		Person.PoseShown = NAME_None;
	}
	ShowPose(Person, false);
	UE_LOG(LogBrokenSky, Display, TEXT("People: %s %s"), *NpcId.ToString(), Clip.IsNone() ? TEXT("stands as before") : *FString::Printf(TEXT("holds %s"), *Clip.ToString()));
	return true;
}

bool UBSNpcSubsystem::PlayClip(FName NpcId, FName Clip)
{
	const int32 Index = FindPersonIndex(NpcId);
	ABSNpcCharacter* Body = Index != INDEX_NONE ? People[Index].Body.Get() : nullptr;
	IBSActionAnimator* Anim = Body && Body->GetMesh() ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr;
	return Anim && Anim->PlayAction(Clip) > 0.f;
}

bool UBSNpcSubsystem::FacePointFor(FName NpcId, const FVector& Point, float Seconds)
{
	const int32 Index = FindPersonIndex(NpcId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	People[Index].FacePoint = Point;
	People[Index].FacePointUntil = Now + Seconds;
	return true;
}

void UBSNpcSubsystem::SetTalkable(FName NpcId, bool bTalkable)
{
	const int32 Index = FindPersonIndex(NpcId);
	if (Index == INDEX_NONE || People[Index].bNoTalk == !bTalkable)
	{
		return;
	}
	People[Index].bNoTalk = !bTalkable;
	if (!bTalkable && TalkPerson == Index)
	{
		EndTalk(false);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("People: %s %s"), *NpcId.ToString(), bTalkable ? TEXT("may be talked to again") : TEXT("will not be talked to"));
}

bool UBSNpcSubsystem::IsTalkable(FName NpcId) const
{
	const int32 Index = FindPersonIndex(NpcId);
	return Index == INDEX_NONE || !People[Index].bNoTalk;
}

void UBSNpcSubsystem::SetBarks(FName NpcId, bool bBarks)
{
	const int32 Index = FindPersonIndex(NpcId);
	if (Index == INDEX_NONE || People[Index].bNoBarks == !bBarks)
	{
		return;
	}
	People[Index].bNoBarks = !bBarks;
	UE_LOG(LogBrokenSky, Display, TEXT("People: %s %s"), *NpcId.ToString(), bBarks ? TEXT("barks again") : TEXT("barks no more"));
}
