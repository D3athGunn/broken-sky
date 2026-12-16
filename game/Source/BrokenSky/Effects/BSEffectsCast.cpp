#include "BSEffectsSubsystem.h"

#include "BSCombatComponent.h"
#include "BSEffectsShake.h"
#include "BSPhotoSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

void UBSEffectsSubsystem::FrameCast(UBSCombatComponent* Unit, FName SkillId)
{
	APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const UBSPhotoSubsystem* Photo = UBSPhotoSubsystem::Get(this);
	if (!Controller || !Controller->PlayerCameraManager || !IsCameraShakeOn() || (Photo && Photo->IsCameraOn())
		|| Controller->GetPawn() != Unit->GetOwner() || Controller->GetViewTarget() != Unit->GetOwner())
	{
		return;
	}
	if (UCameraShakeBase* View = Controller->PlayerCameraManager->StartCameraShake(UBSChargeView::StaticClass()))
	{
		// Only this shake constructs this root pattern.
		static_cast<UBSChargeViewPattern*>(View->GetRootShakePattern())->Begin(Unit, SkillId);
	}
}

void UBSEffectsSubsystem::DrawCast(UBSCombatComponent* Unit, const FBSFxUnitWatch& Watch, const FVector& Hand, double Now)
{
	const ACharacter* Owner = Cast<ACharacter>(Unit->GetOwner());
	if (!Owner || (Watch.bWinding && Unit->GetCastSkillId() != Watch.ActiveSkill))
	{
		return;
	}
	const FVector Middle = Owner->GetActorLocation();
	const float Half = Owner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Base = Middle - FVector::UpVector * Half;
	const float Age = FMath::Max(0.f, static_cast<float>(Now - Watch.OwnAt));
	const float After = FMath::Max(0.f, static_cast<float>(Now - Watch.ReleaseAt));
	const float Power = Watch.bWinding ? FMath::Clamp(Unit->GetCastShare(), 0.f, 1.f) : 1.f;
	const float Fade = Watch.bWinding ? 1.f : FMath::Square(FMath::Max(0.f, 1.f - After / .64f));
	const bool bBig = Watch.bSignature;
	const bool bNear = Unit->IsPlayer() || FVector::DistSquared(Middle, CameraPlace) < FMath::Square(1450.);
	const bool bCreature = Unit->GetCreatureSpec() != nullptr;
	FBSFxCell Mote, Line, Puff;
	if (!Atlas.FindCell(TEXT("mote"), Mote) || !Atlas.FindCell(TEXT("streak"), Line) || !Atlas.FindCell(TEXT("puff"), Puff))
	{
		return;
	}
	FBSFxStyle Style;
	if (bCreature)
	{
		// Two scuffs pulling back from the front feet during the creature's actual tell. Leave the
		// red lane or circle unobstructed. Stopping the tell also stops the dirt.
		if (!Watch.bWinding || !bNear || Half < 25.f)
		{
			return;
		}
		Style.Tint = FLinearColor(FColor(213, 158, 93));
		Style.Core = .02f;
		Style.Solid = .64f;
		Style.Glow = .72f;
		const float Reach = FMath::Clamp(Unit->GetBodyReach(), 38.f, 126.f);
		for (int32 I = 0; I < 6; ++I)
		{
			const float Along = FMath::Frac(Age * 1.9f + I * .37f);
			const FVector Spot = Base + Owner->GetActorForwardVector() * (Reach * (.73f - 1.12f * Along))
				+ Owner->GetActorRightVector() * (I % 2 ? 1. : -1.) * (22. + 24. * Along) + FVector::UpVector * (4. + 21. * Along);
			Style.Alpha = (.32f + Power * .42f) * FMath::Sin(UE_PI * Along);
			Sheet.AddBillboard(Spot, 12.f + Along * 14.f, 8.f + Along * 12.f, Along * 1.5f, Puff, Style);
		}
		return;
	}

	FBSFxCell Ground;
	const FName Cell = bBig ? FName(TEXT("runering")) : FName(TEXT("rim"));
	if (!Atlas.FindCell(Cell, Ground))
	{
		return;
	}
	FVector Foot, Normal;
	const float Heat = FMath::SmoothStep(0.f, 1.f, Power);
	const float Reach = bBig ? 118.f : 74.f;
	const float Radius = Reach * (.58f + .42f * Heat) + (Watch.bWinding ? 0.f : FMath::Min(After * 230.f, 87.f));
	Style.Tint = CombatColour(Watch.ActiveSkill);
	Style.Core = .16f + Heat * .1f;
	Style.Glow = 1.7f + Heat * 1.6f;
	Style.Shade = .26f;
	Style.Solid = .4f;
	Style.Alpha = (bBig ? .9f : .48f) * Fade * FMath::SmoothStep(0.f, .12f, Age);
	if (bNear && FindGround(Base, Foot, Normal) && FMath::Abs(Foot.Z - Base.Z) < 45.)
	{
		AddGroundPicture(Foot, Normal, Radius, Age * .61f, Ground, Style, Reach + 87.f);
	}
	if (!Watch.bWinding && !bBig)
	{
		return;
	}

	// Motes turn inward, rise in a shallow arc, then run to the point actually carried in the hand.
	// At release the force reverses and travels out along the floor, leaving the centre open.
	const int32 Count = !bNear ? 4 : bBig ? 16 : 7;
	const float Spin = FMath::Frac(Age * .18f) * UE_TWO_PI;
	Style.Solid = .26f;
	Style.Shade = .04f;
	for (int32 I = 0; I < Count; ++I)
	{
		const float Angle = I * 2.4f + Spin;
		const float Part = FMath::Frac(Age * (1.14f + (I % 3) * .23f) + I * .618f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
		const float Size = 3.5f + 3.f * Heat;
		if (Watch.bWinding)
		{
			const float Rise = Part * Part;
			const FVector At = FMath::Lerp(Base + Out * (Radius * .84f), Hand, Rise)
				+ FVector::UpVector * (9.f + 42.f * FMath::Sin(UE_PI * Part));
			Style.Alpha = FMath::Sin(UE_PI * Part) * (.36f + Heat * .62f);
			Sheet.AddBillboard(At, Size, Size, 0.f, Mote, Style);
			if (bBig && bNear)
			{
				const FVector ToHand = (Hand - At).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				Sheet.AddAxisQuad(At - ToHand * (10.f + 15.f * Rise), At, 1.8f, Line, Style);
			}
		}
		else
		{
			const FVector End = Base + Out * (37.f + After * (305.f + 24.f * (I % 4)))
				+ FVector::UpVector * (8.f + FMath::Sin(After * 4.8f) * (24.f + 11.f * (I % 3)));
			Style.Alpha = Fade;
			Sheet.AddAxisQuad(End - Out * (15.f + 50.f * After), End, 3.6f, Line, Style);
			Sheet.AddBillboard(End, Size, Size, 0.f, Mote, Style);
		}
	}
}
