#include "BSProjectile.h"
#include "BSActionSubsystem.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABSProjectile::ABSProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCastShadow(false);
	// A short dart: 60 cm long, 8 cm thick.
	Body->SetRelativeScale3D(FVector(0.6f, 0.08f, 0.08f));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}
	if (Plain.Succeeded())
	{
		Body->SetMaterial(0, Plain.Object);
	}
}

void ABSProjectile::Launch(UBSCombatComponent* InSource, const FBSPendingHit& InHit, float InSpeed)
{
	Source = InSource;
	Hit = InHit;
	Speed = FMath::Max(InSpeed, 100.f);
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	Body->SetRelativeScale3D(FVector(Settings->ProjectileLength, Settings->ProjectileThickness, Settings->ProjectileThickness) / 100.f);
	if (UMaterialInstanceDynamic* Material = Body->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), Settings->ProjectileColour);
	}
}

void ABSProjectile::LaunchAimed(UBSCombatComponent* InSource, UBSCombatComponent* InMeant, FName SkillId, const FVector& Aim, float InSpeed, float Range, float InFactor)
{
	FBSPendingHit Thrown;
	Thrown.Skill.Id = SkillId;
	Thrown.Target = InMeant;
	Launch(InSource, Thrown, InSpeed);
	bAimed = true;
	AimDirection = (Aim - GetActorLocation()).GetSafeNormal();
	if (AimDirection.IsNearlyZero())
	{
		AimDirection = GetActorForwardVector();
	}
	RangeLeft = FMath::Max(Range, 100.f);
	Factor = InFactor;
	SetActorRotation(AimDirection.Rotation());
}

void ABSProjectile::LaunchFree(UBSCombatComponent* InSource, const FBSSkillSpec& Skill, const FVector& Way, float InSpeed, float Range, float InFactor, uint8 InBlow, float InBurst,
	const TSharedPtr<TMap<TWeakObjectPtr<UBSCombatComponent>, int32>>& InShared)
{
	FBSPendingHit Sent;
	Sent.Skill = Skill;
	Launch(InSource, Sent, InSpeed);
	bFree = true;
	AimDirection = Way.GetSafeNormal();
	RangeLeft = FMath::Max(Range, 100.f);
	Factor = InFactor;
	Blow = InBlow;
	Burst = InBurst;
	Shared = InShared;
	SetActorRotation(AimDirection.Rotation());
}

void ABSProjectile::TickFree(float DeltaSeconds)
{
	UBSCombatComponent* From = Source.Get();
	UBSActionSubsystem* Action = UBSActionSubsystem::Get(this);
	if (!From || !Action || Age > 8.f)
	{
		Destroy();
		return;
	}
	const float Stretch = FMath::Min(Speed * DeltaSeconds, RangeLeft);
	const FVector Begin = GetActorLocation();
	const FVector End = Begin + AimDirection * Stretch;
	FVector At;
	bool bHead = false;
	bool bWorld = false;
	UBSCombatComponent* Struck = Action->SweepUnits(*From, Begin, End, 14.f, false, At, bHead, bWorld);
	if (Struck && Shared.IsValid())
	{
		int32& Met = Shared->FindOrAdd(Struck);
		if (Met >= 2)
		{
			Destroy();   // of one volley no foe takes more than two
			return;
		}
		++Met;
	}
	if (Struck || bWorld)
	{
		SetActorLocation(At);
		const FBSSkillSpec Skill = Hit.Skill;
		Destroy();
		Action->ShotLanded(Struck, Skill, Factor, Blow, bHead, At, Burst);
		return;
	}
	RangeLeft -= Stretch;
	SetActorLocation(End);
	if (RangeLeft <= 0.f)
	{
		Destroy();
	}
}

void ABSProjectile::LaunchShown(UBSCombatComponent* InSource, UBSCombatComponent* InTarget, FName SkillId, float InSpeed)
{
	FBSPendingHit Shown;
	Shown.Skill.Id = SkillId;
	Shown.Target = InTarget;
	Launch(InSource, Shown, InSpeed);
	bShownOnly = true;
}

void ABSProjectile::LaunchAimedShown(UBSCombatComponent* InSource, UBSCombatComponent* InMeant, FName SkillId, const FVector& Aim, float InSpeed, float Range)
{
	LaunchAimed(InSource, InMeant, SkillId, Aim, InSpeed, Range, 0.f);
	bShownOnly = true;
}

void ABSProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (bFree)
	{
		TickFree(DeltaSeconds);
		return;
	}
	if (bShownOnly && bAimed)
	{
		// A client's copy of a thrown one: along its line to its end; the server says whom it struck.
		const float Stretch = FMath::Min(Speed * DeltaSeconds, RangeLeft);
		RangeLeft -= Stretch;
		SetActorLocation(GetActorLocation() + AimDirection * Stretch);
		if (RangeLeft <= 0.f || Age > 8.f)
		{
			Destroy();
		}
		return;
	}
	if (bAimed)
	{
		UBSCombatComponent* Thrower = Source.Get();
		UBSCombatSubsystem* System = UBSCombatSubsystem::Get(this);
		if (!Thrower || Thrower->IsDead() || !System || Age > 8.f)
		{
			Destroy();
			return;
		}
		// This frame's stretch of its line: the first hero whose body it passes through is struck.
		const float Stretch = FMath::Min(Speed * DeltaSeconds, RangeLeft);
		const FVector Begin = GetActorLocation();
		const FVector End = Begin + AimDirection * Stretch;
		TArray<UBSCombatComponent*> Near;
		System->GetHostilesNear(Thrower, 4000.f, Near);
		UBSCombatComponent* Struck = nullptr;
		double First = 1.e12;
		for (UBSCombatComponent* Unit : Near)
		{
			// Heroes, and whatever it was thrown at (a Driftstone's stone at the Lost Lamb).
			if (Unit->GetFaction() != EBSFaction::Heroes && Unit != Hit.Target.Get())
			{
				continue;
			}
			const FVector There = Unit->GetUnitLocation();
			const FVector On = FMath::ClosestPointOnSegment(There, Begin, End);
			if (FVector::DistSquared2D(On, There) <= FMath::Square(UBSCombatSettings::Get()->ProjectileHitRadius + Unit->GetBodyReach()) && FMath::Abs(On.Z - There.Z) <= 160.0
				&& FVector::DistSquared(Begin, On) < First)
			{
				First = FVector::DistSquared(Begin, On);
				Struck = Unit;
			}
		}
		if (Struck)
		{
			Thrower->StrikeFor(Struck, Factor, Hit.Skill.Id);
			Destroy();
			return;
		}
		RangeLeft -= Stretch;
		SetActorLocation(End);
		if (RangeLeft <= 0.f)
		{
			System->Note(FString::Printf(TEXT("%s's %s lands where nobody stands"), *Thrower->GetUnitName(), *Hit.Skill.Id.ToString()));
			System->NoteMiss(Thrower, Hit.Target.Get(), Hit.Skill.Id, EBSMissKind::Miss);
			Destroy();
		}
		return;
	}
	UBSCombatComponent* Target = Hit.Target.Get();
	UBSCombatComponent* From = Source.Get();
	if (!Target || !From || Target->IsDead() || Age > 8.f)
	{
		Destroy();
		return;
	}
	const FVector Goal = Target->GetUnitLocation();
	const FVector To = Goal - GetActorLocation();
	const float Distance = static_cast<float>(To.Size());
	const float Step = Speed * DeltaSeconds;
	if (Distance <= Step + UBSCombatSettings::Get()->ProjectileHitRadius)
	{
		if (!bShownOnly)
		{
			From->LandHit(Hit);
		}
		Destroy();
		return;
	}
	const FVector Direction = To / Distance;
	SetActorLocationAndRotation(GetActorLocation() + Direction * Step, Direction.Rotation());
}
