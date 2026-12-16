#include "BSEffectsSubsystem.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

FLinearColor UBSEffectsSubsystem::CombatColour(FName SkillId) const
{
	const FBSFxRowColour* Found = RowColours.Find(SkillId);
	return Found ? Found->Light : FLinearColor(FColor(255, 178, 97));
}

void UBSEffectsSubsystem::Contact(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, bool bKilled, bool bCritical, bool bLast)
{
	const ACharacter* Body = Cast<ACharacter>(Target->GetOwner());
	if (!Body || !GetWorld() || (!Target->IsPlayer() && FVector::DistSquared(Body->GetActorLocation(), CameraPlace) > FMath::Square(4500.)))
	{
		return;
	}
	const FBSFxRow* Row = GetData().Find(SkillId);
	const bool bHeavy = (Row && Row->HoldSeconds >= .08f) || (bLast && SkillId == TEXT("sk_six_cuts"));
	const FVector Away = Source && Source != Target ? Target->GetUnitLocation() - Source->GetUnitLocation() : FVector::ZeroVector;
	FBSFxUnitWatch& W = Watches.FindOrAdd(Target);
	W.ImpactAt = GetWorld()->GetTimeSeconds();
	W.ImpactDirection = Away.GetSafeNormal2D(UE_SMALL_NUMBER, -Body->GetActorForwardVector());
	W.ImpactWeight = (bHeavy || bKilled) ? 1.f : bCritical ? .78f : .49f;
	W.ImpactColour = CombatColour(SkillId);
	if (IBSActionAnimator* Action = Body->GetMesh() ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr)
	{
		Action->ReactToContact(W.ImpactDirection, W.ImpactWeight, bKilled);
	}
}

void UBSEffectsSubsystem::DrawCombatFeedback()
{
	// Use the bounded combat sheet. No attached components, dynamic materials or independent effect clocks.
	FBSFxCell Mote, Flare, Streak, Glyph, Mark, Shard;
	if (!Atlas.FindCell(TEXT("mote"), Mote) || !Atlas.FindCell(TEXT("spark"), Flare)
		|| !Atlas.FindCell(TEXT("streak"), Streak) || !Atlas.FindCell(TEXT("rune_a"), Glyph)
		|| !Atlas.FindCell(TEXT("rune_c"), Mark) || !Atlas.FindCell(TEXT("shard"), Shard))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const float Time = static_cast<float>(FMath::Fmod(Now, 1000.));
	for (const auto& Entry : Watches)
	{
		const FBSFxUnitWatch& W = Entry.Value;
		const float Age = Now - W.ImpactAt;
		if (Age < 0.f || Age > .32f)
		{
			continue;
		}
		const UBSCombatComponent* Unit = Entry.Key.Get();
		if (!Unit || !Unit->GetOwner() || Unit->GetOwner()->IsHidden())
		{
			continue;
		}
		const float Reach = FMath::Clamp(Unit->GetBodyReach(), 32.f, 165.f);
		const FVector Point = Unit->GetUnitLocation() - W.ImpactDirection * (.55f * Reach) + FVector::UpVector * 10.;
		const float Size = W.ImpactWeight * 35.f + 16.f;
		FBSFxStyle Style;
		Style.Tint = W.ImpactColour;
		Style.Core = .62f;
		Style.Glow = 3.4f;
		Style.Alpha = FMath::Clamp(1.f - Age / .155f, 0.f, 1.f);
		if (Style.Alpha > 0.f)
		{
			Sheet.AddBillboard(Point, Size, Size, 0.f, Mote, Style);
			Sheet.AddBillboard(Point, .56f * Size, .56f * Size, .48f, Flare, Style);
		}
		Style.Alpha = FMath::Square(1.f - Age / .32f);
		Style.Core = .38f;
		const FVector Across = FVector::CrossProduct(FVector::UpVector, W.ImpactDirection);
		for (int32 Index = 0; Index < (W.ImpactWeight > .9f ? 8 : 4); ++Index)
		{
			const float A = Index * 2.4f + .2f;
			const FVector V = (W.ImpactDirection * .34 + Across * FMath::Cos(A) + FVector::UpVector * (.35 + FMath::Sin(A))) * (Size * 6.f);
			const FVector Head = Point + V * Age - FVector::UpVector * (490.f * Age * Age);
			Sheet.AddAxisQuad(Head - V * .046, Head, 2.6f, Streak, Style);
		}
	}

	// Existing Niagara loops show the guard, shell and holds. Keep their colour and add a small moving
	// sign for effects without a loop. All symbols disappear as soon as the rule no longer lists them.
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : BoundUnits)
	{
		UBSCombatComponent* Unit = Weak.Get();
		const ACharacter* Body = Unit ? Cast<ACharacter>(Unit->GetOwner()) : nullptr;
		if (!Body || Unit->IsDead() || Body->IsHidden() || FVector::DistSquared(Body->GetActorLocation(), CameraPlace) > FMath::Square(2400.))
		{
			continue;
		}
		const float Half = Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Radius = Body->GetCapsuleComponent()->GetScaledCapsuleRadius() + 11.f;
		const FVector Middle = Body->GetActorLocation();
		// Look up the translated names and populated cells at most ten times a second, only near the camera.
		FBSFxUnitWatch& W = Watches.FindOrAdd(Unit);
		FVector Hand = Middle + Body->GetActorForwardVector() * 45. + FVector::UpVector * (Half * .48f);
		if (!Unit->GetCreatureSpec())
		{
			DrawCombatGear(Unit, W, Now, Hand);
		}
		if (W.bWinding || (W.WindSeconds > 0.f && Now - W.ReleaseAt < .64))
		{
			DrawCast(Unit, W, Hand, Now);
		}
		if (Now >= W.NextMarksAt)
		{
			Unit->GetStatuses(W.Marks);
			W.NextMarksAt = Now + .1;
		}
		int32 Index = 0;
		for (const FBSCombatStatusView& Row : W.Marks)
		{
			const bool bBind = Row.Kind == TEXT("slow") || Row.Kind == TEXT("root") || Row.Kind == TEXT("immune");
			const bool bHigh = Row.Kind == TEXT("stun") || Row.Kind == TEXT("mark");
			const bool bLife = Row.Kind == TEXT("healing") || Row.Kind == TEXT("burn");
			const float Size = Row.bBlessing ? 14.f : bLife ? 7.f : 10.f;
			FBSFxStyle Style;
			Style.Tint = Row.SkillId.IsNone() ? Row.Colour : CombatColour(Row.SkillId);
			Style.Core = .18f;
			Style.Solid = .36f;
			Style.Glow = 2.1f;
			Style.Alpha = Row.bBlessing ? .8f : .61f;
			const float Angle = Time * (Row.bHarmful ? -1.9f : 1.45f) + Index++ * 2.4f;
			const float Height = bBind ? -.7f : bHigh ? 1.1f : bLife ? FMath::Frac(Time * 1.5f) * 1.7f - .85f : .22f;
			const FVector Centre = Middle + FVector(0., 0., Half * Height + 5.f * FMath::Sin(Time * 4.f + Angle));
			for (int32 I = 0; I < 3; ++I)
			{
				const float A = Angle + I * UE_TWO_PI / 3.f;
				const FVector At = Centre + FVector(FMath::Cos(A), FMath::Sin(A), 0.) * Radius * (bHigh ? .54 : 1.);
				const float R = I == 0 ? Size : Size * .46f;
				Sheet.AddBillboard(At, R, R, .14f * FMath::Sin(A), I > 0 || bLife ? Mote : Row.bBlessing ? Glyph : bBind ? Shard : Mark, Style);
			}
		}
	}
}
