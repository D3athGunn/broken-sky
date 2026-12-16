#include "BSEffectsShake.h"
#include "BSEffectsSettings.h"
#include "BSCombatComponent.h"
#include "BSEffectsSubsystem.h"
#include "BSPhotoSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void UBSEffectsShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	OutInfo.Duration = FCameraShakeDuration(UBSEffectsSettings::Get()->ShakeSeconds);
}

void UBSEffectsShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	Age = 0.f;
	Seconds = FMath::Max(Settings->ShakeSeconds, 0.02f);
	Hertz = Settings->ShakeHertz;
	// Down first, as a blow would push it; the side it leans to changes from one to the next.
	PhasePitch = 0.f;
	PhaseYaw = FMath::FRandRange(0.f, UE_TWO_PI);
}

void UBSEffectsShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	Age += Params.DeltaTime;
	const float Share = FMath::Clamp(Age / Seconds, 0.f, 1.f);
	const float Envelope = FMath::Square(1.f - Share);
	const float Degrees = Params.GetTotalScale() * Envelope;
	const float Turn = Age * Hertz * UE_TWO_PI;
	const float Pitch = -FMath::Sin(Turn + PhasePitch) * Degrees;
	const float Yaw = FMath::Sin(Turn * 1.31f + PhaseYaw) * Degrees * 0.6f;
	const float Centimetres = UBSEffectsSettings::Get()->ShakeCentimetresPerDegree;
	OutResult.Rotation = FRotator(Pitch, Yaw, Yaw * 0.25f);
	OutResult.Location = FVector(0.f, Yaw * Centimetres, Pitch * Centimetres);
	OutResult.FOV = 0.f;
}

bool UBSEffectsShakePattern::IsFinishedImpl() const
{
	return Age >= Seconds;
}

UBSEffectsShake::UBSEffectsShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UBSEffectsShakePattern>(TEXT("Tremble")));
}

UBSChargeView::UBSChargeView(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = true;
	SetRootShakePattern(CreateDefaultSubobject<UBSChargeViewPattern>(TEXT("ChargeView")));
}

void UBSChargeViewPattern::Begin(UBSCombatComponent* InCaster, FName Skill)
{
	Caster = InCaster;
	SkillId = Skill;
	Degrees = 0.f;
	Fade = 0.f;
}

void UBSChargeViewPattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	OutInfo.Duration = FCameraShakeDuration(3.6f);
}

void UBSChargeViewPattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	const UBSCombatComponent* Unit = Caster.Get();
	const UBSPhotoSubsystem* Photo = Unit ? UBSPhotoSubsystem::Get(Unit) : nullptr;
	const APlayerController* Viewer = Unit && Unit->GetWorld() ? Unit->GetWorld()->GetFirstPlayerController() : nullptr;
	if (!Viewer || Viewer->GetPawn() != Unit->GetOwner() || Viewer->GetViewTarget() != Unit->GetOwner()
		|| !UBSEffectsSubsystem::IsCameraShakeOn() || (Photo && Photo->IsCameraOn()))
	{
		Fade = 1.f;
		return;
	}
	if (Fade <= 0.f && !Unit->IsDead() && Unit->GetCastSkillId() == SkillId)
	{
		const float Share = FMath::Clamp(Unit->GetCastShare(), 0.f, 1.f);
		Degrees = FMath::SmoothStep(0.f, .86f, Share) * 4.3f + Unit->GetExtraDrawShare() * .9f;
	}
	else
	{
		Fade = FMath::Min(1.f, Fade + Params.DeltaTime / .52f);
	}
	OutResult.FOV = Degrees * (1.f - FMath::SmoothStep(0.f, 1.f, Fade));
}

bool UBSChargeViewPattern::IsFinishedImpl() const
{
	return Fade >= 1.f;
}
