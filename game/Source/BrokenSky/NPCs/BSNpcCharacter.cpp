#include "BSNpcCharacter.h"
#include "BSAnimCost.h"
#include "BSGameSettings.h"
#include "BSMountComponent.h"
#include "BSNpcSettings.h"
#include "BSNpcSubsystem.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "BSNpcTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

ABSNpcCharacter::ABSNpcCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.DoNotCreateDefaultSubobject(ABSHeroCharacter::CameraBoomName).DoNotCreateDefaultSubobject(ABSHeroCharacter::FollowCameraName))
{
	AutoPossessAI = EAutoPossessAI::Disabled;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;

	// A person turns like a person, not like a hero under the keys.
	TurnSmoothing = UBSNpcSettings::Get()->TurnRate;

	// Nobody is stopped by a person: the player and the AI players walk through, as in every classic MMO, and the
	// camera does not jump in front of one. Clicks find a person by where they stand on the screen.
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->SetCanEverAffectNavigation(false);

	// The pose is worked out only while someone can see it, and less often the smaller the person is on the screen
	// (the engine's update rate optimisation, as the AI players and the creatures have it).
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	FBSAnimCost::Apply(GetMesh(), true);
}

void ABSNpcCharacter::InitNpc(const FBSNpcSpec& Spec, int32 InPersonIndex, FName RaceId, bool bInFemale)
{
	NpcId = Spec.Id;
	Title = Spec.Title;
	PersonIndex = InPersonIndex;
	Identity.Name = Spec.Name;
	Identity.RaceId = RaceId;
	Identity.bFemale = bInFemale;
	Identity.Level = 0;
	Identity.bIsPlayer = false;
	static const FName NpcTag(TEXT("NPC"));
	Tags.AddUnique(NpcTag);
	Tags.AddUnique(Spec.Id);
}

void ABSNpcCharacter::BeginPlay()
{
	Super::BeginPlay();
	// The hero's BeginPlay gave the body of the race and sex. A mesh of their own (a reeve's coat, an apron) takes its place.
	if (OwnMesh.IsValid())
	{
		if (USkeletalMesh* Worn = Cast<USkeletalMesh>(OwnMesh.TryLoad()))
		{
			const UBSGameSettings* Game = UBSGameSettings::Get();
			GetMesh()->SetSkeletalMesh(Worn);
			GetMesh()->SetRelativeLocation(Game->HeroMeshLocation);
			GetMesh()->SetRelativeRotation(Game->HeroMeshRotation);
			GetMesh()->SetRelativeScale3D(FVector(Game->HeroMeshScale * OwnScale));
			if (!GetMesh()->GetAnimInstance())
			{
				if (UClass* AnimClass = Game->HeroAnimClass.TryLoadClass<UAnimInstance>())
				{
					GetMesh()->SetAnimInstanceClass(AnimClass);
				}
			}
			StandInBody->SetVisibility(false);
			StandInNose->SetVisibility(false);
			bWearsOwnBody = true;
		}
		else
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("People: %s's own body %s cannot be loaded: the body of the race and sex is worn"), *Identity.Name, *OwnMesh.ToString());
		}
	}
	// It stands where it was put: no controller, no gravity, no walking.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->DisableMovement();
		Move->SetComponentTickEnabled(false);
	}
}

bool ABSNpcCharacter::GetNameplateInfo(FBSNameplateInfo& Out) const
{
	if (NpcId.IsNone())
	{
		return false;
	}
	Out.Name = Identity.Name;
	Out.SubLine = Title;
	Out.bSubLineIsGuild = false;
	Out.Level = 0;
	Out.Relation = EBSUnitRelation::Npc;
	// Use the actual worn mesh. One role can have multiple bodies and ages.
	if (bWearsOwnBody && GetMesh()->GetSkeletalMeshAsset())
	{
		Out.PortraitModel = GetMesh()->GetSkeletalMeshAsset()->GetFName();
	}
	Out.WorldLocation = GetActorLocation() + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + PlateLift
		+ (bWearsOwnBody ? 2.0 * GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * FMath::Max(OwnScale - 1.f, 0.f) : 0.0));
	Out.Marker = Marker;
	Out.VisibleDistance = Marker.IsNone() ? 0.f : MarkerVisibleDistance;
	const UBSNpcSubsystem* People = UBSNpcSubsystem::Get(this);
	Out.bStands = People && People->IsOnFeet(PersonIndex) && !(GetMountComponent() && GetMountComponent()->HasMount());
	return true;
}

void ABSNpcCharacter::WakeIfTurning()
{
	if (!IsActorTickEnabled() && (FMath::Abs(FRotator::NormalizeAxis(GetFacingYaw() - static_cast<float>(GetActorRotation().Yaw))) >= 0.5f || IsGearInMotion()
		|| !GetVelocity().IsNearlyZero(1.0)))
	{
		SetActorTickEnabled(true);
	}
}

void ABSNpcCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// A person stands: once it faces where it was told, has stopped turning and nothing of its gear is on the way,
	// it needs no tick until its facing changes again (WakeIfTurning). Its pose is the animation's, which ticks on its
	// own while it is seen.
	const float Off = FMath::Abs(FRotator::NormalizeAxis(GetFacingYaw() - static_cast<float>(GetActorRotation().Yaw)));
	if (Off < 0.5f && FMath::Abs(GetTurnRate()) < 1.f && GetVelocity().IsNearlyZero(1.0) && !IsGearInMotion())
	{
		ResetTurnRate();
		SetActorTickEnabled(false);
	}
}
