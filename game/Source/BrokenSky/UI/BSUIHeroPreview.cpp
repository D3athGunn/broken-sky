// New Hero shows the class's own skills on the stage double. No target, ability request or saved gear.
#include "BSUISubsystem.h"
#include "BSUISettings.h"
#include "BSUIStyle.h"
#include "BSText.h"
#include "BSGameSettings.h"
#include "Gear/BSWeaponFit.h"
#include "Gear/BSGearSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCombatData.h"
#include "BSEffectsSubsystem.h"
#include "BSActionAnimator.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "BrokenSky.h"

namespace
{
	const FBSSkillSpec* StageSkillOf(const UObject* Context, FName ClassId, int32 Index)
	{
		UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(Context);
		const FBSClassSpec* Row = Combat ? Combat->GetData().FindClass(ClassId) : nullptr;
		return Row ? Row->Skills.FindByPredicate([Index](const FBSSkillSpec& Skill) { return Skill.Slot == Index + 1; }) : nullptr;
	}

	// A single moment from effects_niagara.json that reads without an enemy or a projectile crossing the menu.
	enum class EStageAnchor { Body, Feet, Grip, Staff, Shield, Ahead };
	struct FStageMoment
	{
		FName Skill;
		const TCHAR* System;
		EStageAnchor At;
		FName Pose = NAME_None;
	};

	const FStageMoment* MomentOnStage(FName Id)
	{
		static const FStageMoment Moments[] = {
			{ TEXT("sk_hew"), TEXT("Knight/NS_Hew_Arc"), EStageAnchor::Body, TEXT("Attack1HShield") },
			{ TEXT("sk_shield_rush"), TEXT("Knight/NS_ShieldRush_Rush"), EStageAnchor::Shield },
			{ TEXT("sk_ringing_blow"), TEXT("Knight/NS_RingingBlow_Arc"), EStageAnchor::Body },
			{ TEXT("sk_stand_fast"), TEXT("Knight/NS_StandFast_Raise"), EStageAnchor::Feet, TEXT("StandFast") },
			{ TEXT("sk_quick_shot"), TEXT("Archer/NS_QuickShot_Loose"), EStageAnchor::Grip },
			{ TEXT("sk_drawn_shot"), TEXT("Archer/NS_DrawnShot_Draw"), EStageAnchor::Grip, TEXT("ShootHeld") },
			{ TEXT("sk_splitting_volley"), TEXT("Archer/NS_Volley_Loose"), EStageAnchor::Grip },
			{ TEXT("sk_leap_back"), TEXT("Archer/NS_LeapBack_Kick"), EStageAnchor::Feet, TEXT("LeapBack") },
			{ TEXT("sk_rune_bolt"), TEXT("Mage/NS_RuneBolt_Gather"), EStageAnchor::Staff },
			{ TEXT("sk_falling_shard"), TEXT("Mage/NS_FallingShard_Fall"), EStageAnchor::Ahead },
			{ TEXT("sk_rune_ring"), TEXT("Mage/NS_RuneRing_Burst"), EStageAnchor::Feet },
			{ TEXT("sk_stonehold"), TEXT("Mage/NS_Stonehold_Rise"), EStageAnchor::Ahead },
			{ TEXT("sk_dawn_spark"), TEXT("Mender/NS_DawnSpark_Release"), EStageAnchor::Staff },
			{ TEXT("sk_mending_light"), TEXT("Mender/NS_MendingLight_Gather"), EStageAnchor::Staff },
			{ TEXT("sk_quiet_ground"), TEXT("Mender/NS_QuietGround_Circle"), EStageAnchor::Feet },
			{ TEXT("sk_warding_glow"), TEXT("Mender/NS_Mender_Flick"), EStageAnchor::Staff },
			{ TEXT("sk_twin_cut"), TEXT("Skirmisher/NS_TwinCut_Arcs"), EStageAnchor::Body, TEXT("Attack1HTwin") },
			{ TEXT("sk_slip_step"), TEXT("Skirmisher/NS_SlipStep_Blur"), EStageAnchor::Body },
			{ TEXT("sk_low_cut"), TEXT("Skirmisher/NS_LowCut_Arc"), EStageAnchor::Body },
			{ TEXT("sk_six_cuts"), TEXT("Skirmisher/NS_SixCuts_Stance"), EStageAnchor::Feet, TEXT("Attack1HTwin") },
		};
		for (const FStageMoment& Moment : Moments)
		{
			if (Moment.Skill == Id)
			{
				return &Moment;
			}
		}
		return nullptr;
	}

	// Match the game's grip, upper end and outward face even when the item has a different shape.
	FVector StageEffectPoint(UStaticMeshComponent* Piece, EStageAnchor At)
	{
		const FBox Box = Piece->GetStaticMesh()->GetBoundingBox();
		FVector Point = Box.GetCenter();
		if (At == EStageAnchor::Shield)
		{
			Point.X = Box.Max.X;
		}
		else
		{
			const FVector Size = Box.GetSize();
			const int32 Axis = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : (Size.Y >= Size.Z ? 1 : 2);
			Point[Axis] = 0.;
			if (At == EStageAnchor::Staff)
			{
				FVector High = Point;
				High[Axis] = Box.Max[Axis];
				Point[Axis] = Box.Min[Axis];
				const FTransform& World = Piece->GetComponentTransform();
				if (World.TransformPosition(High).Z >= World.TransformPosition(Point).Z)
				{
					Point = High;
				}
			}
		}
		return Point;
	}
}

bool UBSUISubsystem::GetStageSkill(int32 Index, FName& Icon, FString& Label) const
{
	const FBSSkillSpec* Skill = StageSkillOf(this, Model.TitleChoice.ClassId, Index);
	const FName* Picture = Skill ? UBSUISettings::Get()->SkillIcons.Find(Skill->Id) : nullptr;
	if (!Picture)
	{
		return false;
	}
	Icon = *Picture;
	Label = FBSText::Tr(Skill->Name);
	return true;
}

void UBSUISubsystem::DrawStageGear(USkeletalMeshComponent* Body, bool bDraw)
{
	const FBSClassGear* Gear = UBSGameSettings::Get()->FindGear(Model.TitleChoice.ClassId);
	for (const auto& Pair : StageGear)
	{
		const UMeshComponent* Source = Pair.Key.Get();
		UMeshComponent* Piece = Pair.Value.Get();
		if (!Source || !Piece || Piece->GetOwner() != Body->GetOwner())
		{
			continue;
		}
		const FName Stowed = Source->GetAttachSocketName();
		if (!bDraw)
		{
			if (Piece->GetAttachSocketName() != Stowed && Body->DoesSocketExist(Stowed))
			{
				Piece->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, Stowed);
				Piece->SetRelativeTransform(Source->GetRelativeTransform());
			}
			continue;
		}
		if (!Gear || StageShowcaseBody.Num() < 2)
		{
			continue;
		}
		const UStaticMeshComponent* Worn = Cast<UStaticMeshComponent>(Source);
		if (Worn && Worn->GetStaticMesh() && FSoftObjectPath(Worn->GetStaticMesh()) == Gear->Worn.Mesh)
		{
			continue;   // a quiver or a scabbard stays where it is worn
		}
		const bool bMain = Gear->MainHand.StowedSocket == Stowed;
		const FBSGearPiece& Hand = bMain ? Gear->MainHand : Gear->OffHand;
		if (Hand.StowedSocket != Stowed || Hand.DrawnSocket.IsNone() || !Body->DoesSocketExist(Hand.DrawnSocket))
		{
			continue;
		}
		const FBSWeaponLook* Look = UBSGearSettings::LookOf(StageShowcaseBody.Last(bMain ? 1 : 0));
		const float Roll = Look && Look->bOffHand ? Look->DrawnRoll : 0.f;
		FVector Scale = Source->GetRelativeScale3D() / (Look && Look->StowedScale > 0.f ? Look->StowedScale : 1.f);
		// Restore the body row's hand dimensions directly, even if the character
		// just switched jackets or has only the original fallback sockets.
		if (Stowed == TEXT("Gear_BackShield") && Body->GetSkeletalMeshAsset())
		{
			const FBSHeroBody* Row = UBSGameSettings::Get()->HeroBodies.FindByPredicate([Body](const FBSHeroBody& Candidate)
			{
				return Candidate.Mesh.ResolveObject() == Body->GetSkeletalMeshAsset();
			});
			if (Row)
			{
				Scale = UBSGearSettings::BodyPieceScale(Stowed, Row->GearScale);
			}
		}
		Piece->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, Hand.DrawnSocket);
		const FQuat Grip = Look && Look->Sockets == TEXT("cl_skirmisher")
			? FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(BSWeaponFit::DaggerTurn(bMain, false)))
			: Look && !Look->DrawnTurn.IsZero() ? Look->DrawnTurn.Quaternion() : FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Roll));
		Piece->SetRelativeTransform(FTransform(Grip, FVector::ZeroVector, Scale));
	}
}

void UBSUISubsystem::PointAtStageSkill(int32 Index, bool bClick)
{
	// The next title tick consumes a click even if the mouse has moved in the meantime.
	// Another explicit selection (including leaving this choice) takes precedence.
	if (bStageSkillClick && !bClick)
	{
		return;
	}
	if (Index != StagePointedSkill || bClick)
	{
		StagePointedSkill = Index;
		bStageSkillClick = bClick && Index != INDEX_NONE;
		StagePlayAt = Model.Now + (bClick ? 0.0 : .35);
	}
}

void UBSUISubsystem::StopStageSkill()
{
	if (UNiagaraComponent* Effect = StageSkillEffect.Get())
	{
		Effect->DeactivateImmediate();
		Effect->DestroyComponent();
	}
	if (USkeletalMeshComponent* Body = StageSkillBody.Get())
	{
		if (IBSActionAnimator* Anim = Cast<IBSActionAnimator>(Body->GetAnimInstance()))
		{
			Anim->StopAction(.12f);
		}
		DrawStageGear(Body, false);
	}
	StageSkillEffect.Reset();
	StageSkillBody.Reset();
	StagePlayingSkill = INDEX_NONE;
}

void UBSUISubsystem::TickStageSkill()
{
	AActor* Double = StageDouble.Get();
	if (Model.TitlePage != 1 || Model.bSettingsOpen || bStageDragging)
	{
		PointAtStageSkill(INDEX_NONE, true);
		StopStageSkill();
		return;
	}
	if (StagePlayingSkill != INDEX_NONE && (Model.Now >= StageStopAt || !Double || StageNext.IsValid()))
	{
		StopStageSkill();
	}
	if (!Double || StageNext.IsValid() || !bStageShowcaseWorn || StagePointedSkill == INDEX_NONE || Model.Now < StagePlayAt)
	{
		return;
	}
	if (!bStageSkillClick && StagePlayingSkill == StagePointedSkill)
	{
		return;
	}
	bStageSkillClick = false;
	StagePlayAt = Model.Now + 3.8;
	const FBSSkillSpec* Skill = StageSkillOf(this, Model.TitleChoice.ClassId, StagePointedSkill);
	const FStageMoment* Moment = Skill ? MomentOnStage(Skill->Id) : nullptr;
	if (!Moment)
	{
		return;
	}
	StopStageSkill();
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Double);
	for (USkeletalMeshComponent* Body : Parts)
	{
		IBSActionAnimator* Anim = Cast<IBSActionAnimator>(Body->GetAnimInstance());
		if (!Anim)
		{
			continue;
		}
		FName Pose = !Moment->Pose.IsNone() && Anim->HasNamedClip(Moment->Pose) ? Moment->Pose : Skill->Clip;
		// Some installations have no named LeapBack clip. Keep the kick effect and
		// show the archer's shot on stage only. A leap in combat is still a leap.
		if (Skill->Id == TEXT("sk_leap_back") && (Pose.IsNone() || !Anim->HasNamedClip(Pose)))
		{
			Pose = TEXT("Shoot");
		}
		Body->ComponentTags.AddUnique(TEXT("BSHeroPreview"));
		const float Length = Anim->PlayAction(Pose, .88f, .12f, .18f);
		if (Length <= 0.f)
		{
			continue;
		}
		StagePlayingSkill = StagePointedSkill;
		StageSkillBody = Body;
		StageStopAt = Model.Now + FMath::Max(Length + .22f, 1.25f);
		DrawStageGear(Body, true);
		const UBSEffectsSubsystem* Fx = UBSEffectsSubsystem::Get(this);
		if (Fx && Fx->IsEnabled() && Fx->IsNiagaraOn())
		{
			const FString Path = FString(TEXT("/Game/BrokenSky/VFX/Skills/")) + Moment->System;
			UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, *(Path + TEXT(".") + FPaths::GetCleanFilename(Path)));
			if (System)
			{
				USceneComponent* Parent = Double->GetRootComponent();
				FVector Offset = FVector::ZeroVector;
				if (Moment->At == EStageAnchor::Feet || Moment->At == EStageAnchor::Ahead)
				{
					Offset.Z = StageGround.Z + StageRaise + 3. - Double->GetActorLocation().Z;
					Offset.X = Moment->At == EStageAnchor::Ahead ? 95. : 0.;
				}
				else if (Moment->At != EStageAnchor::Body)
				{
					const FName Socket = Moment->At == EStageAnchor::Staff ? TEXT("Gear_StaffR")
						: Moment->At == EStageAnchor::Grip ? TEXT("Gear_BowL") : TEXT("Gear_ForearmL");
					for (const auto& Pair : StageGear)
					{
						UStaticMeshComponent* Piece = Cast<UStaticMeshComponent>(Pair.Value.Get());
						if (Piece && Piece->GetOwner() == Double && Piece->GetAttachSocketName() == Socket && Piece->GetStaticMesh())
						{
							Parent = Piece;
							Offset = StageEffectPoint(Piece, Moment->At);
							break;
						}
					}
				}
				UNiagaraComponent* Effect = NewObject<UNiagaraComponent>(Double);
				Effect->SetAutoActivate(false);
				Effect->SetAsset(System);
				Effect->SetupAttachment(Parent);
				Effect->SetRelativeLocation(Offset);
				Effect->SetAbsolute(false, Parent != Double->GetRootComponent(), true);
				Effect->RegisterComponent();
				Effect->SetVariableFloat(TEXT("User.Alpha"), 1.f);
				Effect->SetVariableFloat(TEXT("User.Strength"), 1.f);
				Effect->SetVariableFloat(TEXT("User.Radius"), 105.f);
				Effect->SetVariableFloat(TEXT("User.Duration"), Length);
				Effect->Activate(true);
				StageSkillEffect = Effect;
			}
		}
		UE_LOG(LogBrokenSky, Display, TEXT("New Hero demo %s, %s %.2fs, %s"), *Skill->Id.ToString(), *Pose.ToString(), Length,
			StageSkillEffect.IsValid() ? *GetNameSafe(StageSkillEffect->GetAsset()) : TEXT("no effect"));
		break;
	}
}
