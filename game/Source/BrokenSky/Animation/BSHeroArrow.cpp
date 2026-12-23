// The preview double and the player's body evaluate the same shot. Only the preview needs
// its own short flight. In play the existing shot effect takes over at the combat hit key.
#include "BSHeroAnimInstance.h"
#include "BSCombatSubsystem.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// Average X of the last centimetre of each bow limb, with Z along the bow.
	// Asymmetric bows need two different endpoints.
	FVector2D LimbEnds(FName Name)
	{
		static const TMap<FName, FVector2D> Ends = {
			{ TEXT("SM_Bow_Common_1"), {-20.3, -20.3} }, { TEXT("SM_Bow_Common_2"), {-15.9, -15.9} },
			{ TEXT("SM_Bow_Common_3"), {-14.8, -16.3} }, { TEXT("SM_Bow_Common_4"), {-27.6, -27.6} },
			{ TEXT("SM_Bow_Common_5"), {-18.2, -18.2} }, { TEXT("SM_Bow_Boss"), {-12.6, -12.6} },
			{ TEXT("SM_Bow_Unique_1"), {-15., -27.8} }, { TEXT("SM_Bow_Unique_2"), {-26.4, -26.4} },
			{ TEXT("SM_Bow_Unique_3"), {-19.5, -20.3} }, { TEXT("SM_Bow_Unique_4"), {-20., -20.} },
			{ TEXT("SM_Bow_Unique_5"), {-22.6, -22.6} }
		};
		const FVector2D* Pair = Ends.Find(Name);
		return Pair ? *Pair : FVector2D(-20., -20.);
	}

	UStaticMeshComponent* DrawPart(USkeletalMeshComponent* Body, bool bString, bool bStage)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, bString
			? TEXT("/Game/BrokenSky/VFX/Meshes/SM_VFX_Tube.SM_VFX_Tube")
			: TEXT("/Game/BrokenSky/VFX/Meshes/SM_VFX_Arrow.SM_VFX_Arrow"));
		UMaterialInterface* Surface = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/BrokenSky/VFX/Materials/MI_VFX_Stone.MI_VFX_Stone"));
		if (!Mesh || !Surface)
		{
			return nullptr;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Body->GetOwner(), NAME_None, RF_Transient);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetLightingChannels(!bStage, bStage, false);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Surface);
		Part->SetupAttachment(Body);
		Part->SetVisibility(false);
		Part->RegisterComponent();
		return Part;
	}

	void Strand(UStaticMeshComponent* Part, const FVector& Start, const FVector& End)
	{
		const FVector Span = End - Start;
		// SM_VFX_Tube extends along +Z from 0 to 100, diameter 100.
		Part->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Span).ToQuat(), Start,
			FVector(.0045, .0045, Span.Size() * .01)));
		Part->SetVisibility(true);
	}
}

void UBSHeroAnimInstance::HideArrow()
{
	for (const auto& Weak : ArrowPieces)
	{
		if (UStaticMeshComponent* Part = Weak.Get())
		{
			Part->SetVisibility(false);
		}
	}
}

void UBSHeroAnimInstance::ClearArrow()
{
	ShotMontage.Reset();
	bArrowLoose = false;
	HideArrow();
}

void UBSHeroAnimInstance::NativeUninitializeAnimation()
{
	ClearArrow();
	for (auto& Weak : ArrowPieces)
	{
		if (UStaticMeshComponent* Part = Weak.Get())
		{
			Part->DestroyComponent();
		}
		Weak.Reset();
	}
	Super::NativeUninitializeAnimation();
}

void UBSHeroAnimInstance::FollowShot(FName Clip, UAnimMontage* Montage)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	FString Whole = Clip.ToString();
	Whole.RemoveFromEnd(TEXT("Upper"));
	const FVector2f* Arrow = Combat ? Combat->GetData().ClipArrowSeconds.Find(FName(*Whole)) : nullptr;
	if (IsRunningDedicatedServer() || (!Arrow && Clip != TEXT("Shoot") && Clip != TEXT("ShootHeld") && Clip != TEXT("ShootUpper")))
	{
		// Another slot can start playing while the archer still holds the draw.
		return;
	}
	ClearArrow();
	const float* Hit = Combat ? Combat->GetData().ClipHitSeconds.Find(Clip) : nullptr;
	NockAt = Arrow ? Arrow->X : .19f;
	ReleaseAt = Arrow ? Arrow->Y : Hit ? *Hit : (Clip == TEXT("ShootHeld") ? 1.5f : .5667f);
	ShotMontage = Montage;
}

void UBSHeroAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	// A blade that lies in a scabbard is placed from the frame's own bones, which are not out yet (BonesDone).
	if (!bSheathed) { TurnInFist(); }
	if (ShotMontage.IsExplicitlyNull())
	{
		return;
	}
	UAnimMontage* Shot = ShotMontage.Get();
	USkeletalMeshComponent* Body = GetOwningComponent();
	if (!Body || !Shot || !Montage_IsActive(Shot))
	{
		ClearArrow();
		return;
	}
	const float Time = Montage_GetPosition(Shot);
	const bool bStage = Body->ComponentHasTag(TEXT("BSHeroPreview"));
	if (Time >= ReleaseAt + (bStage ? .095f : 0.f))
	{
		ClearArrow();
		return;
	}
	// The first frames are the transition from rest. The bow is still at the side.
	if (Time < NockAt)
	{
		HideArrow();
		return;
	}
	static const FName Grip(TEXT("Gear_BowL"));
	const UStaticMeshComponent* Bow = nullptr;
	for (const USceneComponent* Child : Body->GetAttachChildren())
	{
		if (Child && Child->GetAttachSocketName() == Grip)
		{
			const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
			if (Part && Part->GetStaticMesh() && Part->IsVisible())
			{
				Bow = Part;
				break;
			}
		}
	}
	if (!Bow)
	{
		// A draw may still be blending into the hand. Keep following the montage.
		HideArrow();
		return;
	}
	const FTransform Hold = Bow->GetRelativeTransform() * Body->GetSocketTransform(Grip, RTS_Component);
	const FVector Rest = Hold.TransformPosition(FVector(0., -3., 6.));
	const FVector Fingers = (Body->GetSocketTransform(TEXT("RightHandIndex2"), RTS_Component).GetLocation()
		+ Body->GetSocketTransform(TEXT("RightHandThumb3"), RTS_Component).GetLocation()) * .5;
	const FVector Span = Rest - Fingers;
	if (Span.SizeSquared() < 1.)
	{
		HideArrow();
		return;
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (!ArrowPieces[Index].IsValid())
		{
			ArrowPieces[Index] = DrawPart(Body, Index > 0, bStage);
			if (!ArrowPieces[Index].IsValid())
			{
				ClearArrow();
				return;
			}
		}
	}
	// The arrow is authored from X=-40 at the nock to +48 at the point.
	// Use a fixed length through the draw, even as the distance between the hands changes.
	const double Length = 103. + (Hold.GetScale3D().Z - 1.) * 135.;
	const double X = Length / 88.;
	FVector Axis = Span.GetSafeNormal();
	FVector Tail = Fingers;
	if (Time >= ReleaseAt)
	{
		// The preview has no combat projectile. Once released, neither recoil nor
		// a mouse drag on the stage should keep steering the arrow.
		const FTransform& World = Body->GetComponentTransform();
		if (!bArrowLoose)
		{
			ReleasePoint = World.TransformPosition(Fingers);
			ReleaseAxis = World.TransformVectorNoScale(Axis);
			bArrowLoose = true;
		}
		Axis = World.InverseTransformVectorNoScale(ReleaseAxis);
		Tail = World.InverseTransformPosition(ReleasePoint + ReleaseAxis * ((Time - ReleaseAt) * 2450.));
	}
	ArrowPieces[0]->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromX(Axis).ToQuat(), Tail + Axis * (40. * X),
		FVector(X, 1.35, 1.35)));
	ArrowPieces[0]->SetVisibility(true);
	const FVector2D Tips = LimbEnds(Bow->GetStaticMesh()->GetFName());
	const FVector High = Hold.TransformPosition(FVector(Tips.X, 0., 69.5));
	const FVector Low = Hold.TransformPosition(FVector(Tips.Y, 0., -69.5));
	const FVector Nock = FMath::Lerp(Fingers, (High + Low)*.5, FMath::Clamp((Time - ReleaseAt)/.032f, 0.f, 1.f));
	Strand(ArrowPieces[1].Get(), High, Nock);
	Strand(ArrowPieces[2].Get(), Low, Nock);
}
