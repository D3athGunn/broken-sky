#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "BSNet.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

void UBSCombatComponent::StartPush(const UBSCombatComponent& Source, float Distance)
{
	if (!FBSNet::RunsWorldRules(GetWorld()) || bDashing || IsEvading() || !bCreature || Creature.bNamed || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	PushDirection = (GetUnitLocation() - Source.GetUnitLocation()).GetSafeNormal2D();
	PushRemaining = PushDirection.IsNearlyZero() ? 0.f : Distance;
	PushClock = FMath::Max(UBSCombatSettings::Get()->KnockbackSeconds, .1f);
}

void UBSCombatComponent::TickPush(float DeltaTime)
{
	ACharacter* Body = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Move = Body ? Body->GetCharacterMovement() : nullptr;
	UCapsuleComponent* Capsule = Body ? Body->GetCapsuleComponent() : nullptr;
	UWorld* World = GetWorld();
	const UBSCombatSubsystem* Combat = GetCombat();
	if (!Capsule || !Move || !World || !Combat || bDashing || IsEvading() || !Move->IsMovingOnGround())
	{
		PushRemaining = 0.f;
		return;
	}

	// Ease out without ever accumulating a deferred launch. Test every substep, even after a slow frame.
	const float NextClock = FMath::Max(0.f, PushClock - DeltaTime);
	float Travel = PushRemaining * (1.f - FMath::Square(NextClock / FMath::Max(PushClock, UE_SMALL_NUMBER)));
	PushRemaining -= Travel;
	PushClock = NextClock;
	const float Half = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Step = FMath::Min(24.f, FMath::Max(Move->MaxStepHeight, 1.f));
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BSContactFloor), false, Body);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();

	while (Travel > .01f)
	{
		const float Length = FMath::Min(Travel, 15.f);
		const FVector From = Body->GetActorLocation();
		FVector To = From + Length * PushDirection;
		double Room = Length;
		FHitResult Floor;
		const FVector Foot = To - FVector::UpVector * Half;
		const FVector Height = FVector::UpVector * (Step + 3.f);
		if (Combat->CrossesDashFence(From, To, Radius, Half, Room)
			|| !World->LineTraceSingleByChannel(Floor, Foot + Height, Foot - Height, Channel, Query, Responses)
			|| !Move->IsWalkable(Floor) || FMath::Abs(Floor.ImpactPoint.Z - Foot.Z) > Step)
		{
			PushRemaining = 0.f;
			break;
		}
		To.Z = Floor.ImpactPoint.Z + Half + 2.;
		FFindFloorResult Support;
		Move->FindFloor(To, Support, false);
		if (!Support.IsWalkableFloor() || !IsPlaceFree(To, nullptr))
		{
			PushRemaining = 0.f;
			break;
		}
		// A partial sweep may be over unsupported floor. Commit only the tested endpoint.
		FScopedMovementUpdate Piece(Capsule, EScopedUpdate::DeferredUpdates);
		FHitResult Wall;
		Body->SetActorLocation(To, true, &Wall);
		if (Wall.bBlockingHit || !Body->GetActorLocation().Equals(To, .01))
		{
			Piece.RevertMove();
			PushRemaining = 0.f;
			break;
		}
		Travel -= Length;
	}
}
