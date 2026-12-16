#include "BSAnimCost.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"

float FBSAnimCost::FactorAt(float Distance)
{
	// The engine's own: (half the picture's larger projection scale times the bounds' radius, over the distance) squared.
	const UBSAnimCostSettings* Settings = UBSAnimCostSettings::Get();
	const float Side = 1.f / FMath::Tan(FMath::DegreesToRadians(Settings->FieldOfView * 0.5f));
	const float Multiple = 0.5f * Side * (16.f / 9.f);
	return FMath::Square(Multiple * Settings->BodyRadius / FMath::Max(Distance, 1.f));
}

void FBSAnimCost::Apply(USkeletalMeshComponent* Mesh, bool bLowerWhenFar)
{
	if (!Mesh)
	{
		return;
	}
	Mesh->bEnableUpdateRateOptimizations = bLowerWhenFar;
	if (!bLowerWhenFar)
	{
		// (The game binds this callback nowhere else: with the saving off it has nothing to set.)
		Mesh->OnAnimUpdateRateParamsCreated.Unbind();
		return;
	}
	auto Set = [](FAnimUpdateRateParameters* Params)
	{
		if (!Params)
		{
			return;
		}
		const UBSAnimCostSettings* Settings = UBSAnimCostSettings::Get();
		Params->bShouldUseLodMap = false;
		Params->BaseVisibleDistanceFactorThesholds.Reset();
		Params->BaseVisibleDistanceFactorThesholds.Add(FBSAnimCost::FactorAt(Settings->EveryFrameWithin));
		Params->BaseVisibleDistanceFactorThesholds.Add(FBSAnimCost::FactorAt(FMath::Max(Settings->SecondFrameWithin, Settings->EveryFrameWithin + 1.f)));
		// The engine fills the skipped frames in between two poses by itself (it asks for it on every visible body and
		// overwrites bInterpolateSkippedFrames each frame), while the pose rate is under this number. 1: never.
		Params->MaxEvalRateForInterpolation = Settings->bFillSkippedFrames ? 4 : 1;
		Params->BaseNonRenderedUpdateRate = Settings->UnseenFrames;
	};
	// The numbers belong to the actor's own tracker, made when its first mesh is registered: set now if it is there, and when it is made.
	Mesh->OnAnimUpdateRateParamsCreated.BindLambda(Set);
	Set(Mesh->AnimUpdateRateParams);
}

void FBSAnimCost::SaveOnOthersHero(ACharacter* Hero, bool bSave)
{
	if (!Hero)
	{
		return;
	}
	if (USpringArmComponent* Boom = Hero->FindComponentByClass<USpringArmComponent>())
	{
		Boom->SetComponentTickEnabled(!bSave);
	}
	if (UCameraComponent* Camera = Hero->FindComponentByClass<UCameraComponent>())
	{
		Camera->SetActive(!bSave);
	}
	if (USkeletalMeshComponent* Body = Hero->GetMesh())
	{
		Body->VisibilityBasedAnimTickOption = bSave ? EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered
			: Hero->GetClass()->GetDefaultObject<ACharacter>()->GetMesh()->VisibilityBasedAnimTickOption;
		Apply(Body, bSave);
	}
}

FString FBSAnimCost::Describe(const USkeletalMeshComponent* Mesh)
{
	if (!Mesh)
	{
		return TEXT("no mesh");
	}
	const FAnimUpdateRateParameters* Params = Mesh->AnimUpdateRateParams;
	if (!Mesh->bEnableUpdateRateOptimizations || !Params)
	{
		return FString::Printf(TEXT("factor=%.6f every frame (no saving on it)"), Mesh->MaxDistanceFactor);
	}
	return FString::Printf(TEXT("factor=%.6f posed_every=%d fills=%d thresholds=%s"), Mesh->MaxDistanceFactor, Params->EvaluationRate, Params->DoEvaluationRateOptimizations() && Params->ShouldInterpolateSkippedFrames() ? 1 : 0,
		*FString::JoinBy(Params->BaseVisibleDistanceFactorThesholds, TEXT("/"), [](float Value) { return FString::Printf(TEXT("%.6f"), Value); }));
}
