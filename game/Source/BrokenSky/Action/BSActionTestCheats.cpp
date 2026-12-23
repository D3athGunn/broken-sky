#include "BSActionTestCheats.h"
#include "Containers/Ticker.h"
#include "Gear/BSGearSettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "BrokenSky.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "BSActionAnimator.h"
#include "BSActionSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroPawn.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	UBSCombatComponent* TestPlayer(const UObject* Context)
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(Context);
		return Combat ? Combat->GetPlayerCombat() : nullptr;
	}
	UBSCombatComponent* TestFoe(const UObject* Context)
	{
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(Context);
		TArray<UBSCombatComponent*> Near;
		if (UBSCombatComponent* Player = TestPlayer(Context))
		{
			Combat->GetHostilesNear(Player, 9000.f, Near);
		}
		return Near.Num() > 0 ? Near[0] : nullptr;
	}
	void Say(bool bYes, const FString& Line)
	{
		if (bYes) { UE_LOG(LogBrokenSky, Display, TEXT("%s: yes"), *Line); }
		else { UE_LOG(LogBrokenSky, Error, TEXT("%s: NO"), *Line); }
	}
}

void UBSActionTestCheats::BSActStruck(float Factor)
{
	UBSCombatComponent* Foe = TestFoe(GetPlayerController());
	UBSCombatComponent* Player = TestPlayer(GetPlayerController());
	if (!Foe || !Player)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActStruck: nobody to strike"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSActStruck: %.0f taken, %.0f left"), Foe->StrikeFor(Player, Factor, TEXT("test_blow")), Player->GetHealth());
}

void UBSActionTestCheats::BSActFeet(float Seconds)
{
	const TWeakObjectPtr<APlayerController> Mine = GetPlayerController();
	const double Until = Mine.IsValid() ? Mine->GetWorld()->GetTimeSeconds() + Seconds : 0.0;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Mine, Until](float)
	{
		const ACharacter* Body = Mine.IsValid() ? Cast<ACharacter>(Mine->GetPawn()) : nullptr;
		if (!Body || Body->GetWorld()->GetTimeSeconds() > Until) { return false; }
		FName Clip;
		const IBSActionAnimator* Anim = Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance());
		const float At = Anim ? Anim->ActionAt(Clip) : -1.f;
		const FVector L = Body->GetMesh()->GetBoneLocation(TEXT("LeftToeBase")), R = Body->GetMesh()->GetBoneLocation(TEXT("RightToeBase")), H = Body->GetActorLocation();
		UE_LOG(LogBrokenSky, Display, TEXT("Feet: %.3f %s %.3f L %.1f %.1f %.1f R %.1f %.1f %.1f H %.1f %.1f %.1f"), Body->GetWorld()->GetTimeSeconds(), *Clip.ToString(), At, L.X, L.Y, L.Z, R.X, R.Y, R.Z, H.X, H.Y, H.Z);
		return true;
	}));
}

void UBSActionTestCheats::BSActTurn(float Degrees)
{
	if (APlayerController* Controller = GetPlayerController())
	{
		Controller->SetControlRotation(Controller->GetControlRotation() + FRotator(0.f, Degrees, 0.f));
	}
}

void UBSActionTestCheats::BSActFace()
{
	const UBSCombatComponent* Player = TestPlayer(GetPlayerController());
	const UBSCombatComponent* Foe = TestFoe(GetPlayerController());
	if (Player && Foe)
	{
		const FVector To = Player->GetUnitLocation() - Foe->GetUnitLocation();
		Foe->GetOwner()->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	}
}

void UBSActionTestCheats::BSActMouse(float Right, float Up)
{
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (!Client || !Client->Viewport)
	{
		return;
	}
	KeptYaw = GetPlayerController()->GetControlRotation().Yaw;
	const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
	Client->InputAxis(FInputKeyEventArgs(Client->Viewport, Device, EKeys::MouseX, Right, 1.f / 60.f, 1, 0u));
	Client->InputAxis(FInputKeyEventArgs(Client->Viewport, Device, EKeys::MouseY, Up, 1.f / 60.f, 1, 0u));
}

void UBSActionTestCheats::BSActSlot(int32 Place)
{
	UBSActionSubsystem* On = UBSActionSubsystem::Get(GetPlayerController());
	if (On && On->GetActiveSlot() != Place - 1)
	{
		On->Ask(EBSActAsk::Swap);
	}
}

void UBSActionTestCheats::BSActSkills()
{
	UBSActionSubsystem* On = UBSActionSubsystem::Get(GetPlayerController());
	const FBSActWeapon* Weapon = On ? On->GetActive() : nullptr;
	if (!Weapon)
	{
		return;
	}
	for (const FName& Skill : Weapon->SkillIds)
	{
		On->Learn(Weapon->Id, Skill);
		Say(On->IsLearned(Weapon->Id, Skill), FString::Printf(TEXT("BSActSkills %s learned"), *Skill.ToString()));
	}
}

void UBSActionTestCheats::BSActKey(int32 Key, FName SkillId)
{
	UBSActionSubsystem* On = UBSActionSubsystem::Get(GetPlayerController());
	const FBSActWeapon* Weapon = On ? On->GetActive() : nullptr;
	FString Why;
	Say(Weapon && On->SetKey(Weapon->Id, Key - 1, SkillId, &Why, true), FString::Printf(TEXT("BSActKey %d %s %s"), Key, *SkillId.ToString(), *Why));
}

void UBSActionTestCheats::BSActRule(const FString& What, int32 Number)
{
	UBSCombatComponent* Player = TestPlayer(GetPlayerController());
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(GetPlayerController());
	if (!Player || !Combat)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActRule: nobody plays"));
		return;
	}
	if (What == TEXT("whole"))
	{
		TArray<UBSCombatComponent*> Near;
		Combat->GetHostilesNear(Player, 3000.f, Near);
		int32 Whole = 0;
		for (const UBSCombatComponent* Unit : Near) { Whole += Unit->GetHealth() >= Unit->GetMaxHealth() ? 1 : 0; }
		Say(Whole == Number, FString::Printf(TEXT("BSActRule whole %d: %d of %d living foes"), Number, Whole, Near.Num()));
	}
	else if (What == TEXT("holds"))
	{
		const float First = Player->TakeHoldShare(), Second = Player->TakeHoldShare(), Third = Player->TakeHoldShare(), Fourth = Player->TakeHoldShare();
		Say(First == 1.f && Second == .5f && Third == .25f && Fourth == 0.f, FString::Printf(TEXT("BSActRule holds: %.2f, %.2f, %.2f, %.2f of its time"), First, Second, Third, Fourth));
	}
	else if (What == TEXT("grit"))
	{
		Say(Player->HasGrit() == (Number > 0), FString::Printf(TEXT("BSActRule grit %d"), Number));
	}
	else if (What == TEXT("fist"))
	{
		// Where each piece in his right hand points (its +Z, seen from him: ahead, left, up), and its turn in the fist.
		const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
		for (const USceneComponent* Child : Body ? Body->GetMesh()->GetAttachChildren() : TArray<TObjectPtr<USceneComponent>>())
		{
			if (Child && Child->GetAttachSocketName() == TEXT("Gear_StaffR"))
			{
				const FVector Way = Body->GetActorTransform().InverseTransformVectorNoScale(Child->GetComponentQuat().GetAxisZ());
				const FQuat Turn = Child->GetRelativeRotation().Quaternion();
				UE_LOG(LogBrokenSky, Display, TEXT("BSActRule fist: %s seen=%d points %.2f %.2f %.2f, turn %.3f %.3f %.3f %.3f"), *Child->GetName(), Child->IsVisible() ? 1 : 0, Way.X, -Way.Y, Way.Z, Turn.X, Turn.Y, Turn.Z, Turn.W);
			}
		}
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActRule: %s is no rule"), *What);
	}
}

void UBSActionTestCheats::BSActPower(const FString& What)
{
	UBSActionSubsystem* On = UBSActionSubsystem::Get(GetPlayerController());
	UBSCombatComponent* Foe = TestFoe(GetPlayerController());
	UBSCombatComponent* Player = TestPlayer(GetPlayerController());
	const FBSActWeapon* Weapon = On ? On->GetActive() : nullptr;
	const FBSSkillSpec* Basic = Weapon && Player ? Player->FindSkillById(Weapon->BasicId) : nullptr;
	if (!Basic || !Foe)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSActPower: no weapon or no foe"));
		return;
	}
	double Sum = 0.0;
	for (int32 Index = 0; Index < 4000; ++Index)
	{
		FBSPendingHit Hit;
		Hit.Skill = *Basic;
		Hit.Damage = 1000.f;
		Hit.ActionBlow = static_cast<uint8>(EBSActBlow::Light);
		On->ShapeHit(Hit, *Foe);
		Sum += Hit.Damage;
	}
	Sum /= 4000.0;
	if (What.IsNumeric())
	{
		// So many times as strong as at "none", to a hundredth.
		const double Times = KeptPower > 0.0 ? Sum / KeptPower : 0.0;
		Say(FMath::Abs(Times - FCString::Atod(*What)) <= .01, FString::Printf(TEXT("BSActPower %s: %.3f times"), *What, Times));
		return;
	}
	if (What == TEXT("more"))
	{
		Say(Sum >= KeptPower * 1.1, FString::Printf(TEXT("BSActPower more: %.0f against %.0f"), Sum, KeptPower));
		return;
	}
	KeptPower = Sum;
}

/** The weapon in his fist, by its own piece. */
static FTransform HeldNow(const ACharacter& Body)
{
	FBSCarriedPiece Piece;
	const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(&Body);
	const FBSWeaponLook* Look = Pawn && Pawn->GetCarriedPiece(EBSGearSlot::MainHand, Piece) ? UBSGearSettings::LookOf(Piece.ItemId) : nullptr;
	return FTransform(Look ? Look->DrawnTurn.Quaternion() : FQuat::Identity) * Body.GetMesh()->GetSocketTransform(TEXT("Gear_StaffR"));
}

void UBSActionTestCheats::BSActView(float Degrees, float Far, float Up, float Wide)
{
	APlayerController* Controller = GetPlayerController();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	AActor* Old = Controller->GetViewTarget();
	if (Far != 0.f)
	{
		FVector Chest = Pawn->GetActorLocation() + FVector(0.f, 0.f, 45.f);
		const ACharacter* Body = Cast<ACharacter>(Pawn);
		if (Far < 0.f && Body)
		{
			Far = -Far;
			Chest = (Body->GetMesh()->GetSocketLocation(TEXT("LeftHandMiddle1")) + Body->GetMesh()->GetSocketLocation(TEXT("RightHandMiddle1"))) * .5;
		}
		const FVector From = Chest + FRotator(0.f, Pawn->GetActorRotation().Yaw - Degrees, 0.f).Vector() * Far + FVector(0.f, 0.f, Up);
		if (ACameraActor* Camera = Pawn->GetWorld()->SpawnActor<ACameraActor>(From, (Chest - From).Rotation()))
		{
			Camera->GetCameraComponent()->SetFieldOfView(Wide);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			Controller->SetViewTarget(Camera);
		}
	}
	else
	{
		Controller->SetViewTarget(Pawn);
	}
	if (ACameraActor* Was = Cast<ACameraActor>(Old))   // Cast kept: only a camera this put there goes
	{
		Was->Destroy();
	}
}

void UBSActionTestCheats::BSActCheck(const FString& What, const FString& Value)
{
	const UBSActionSubsystem* On = UBSActionSubsystem::Get(GetPlayerController());
	const UBSCombatComponent* Player = TestPlayer(GetPlayerController());
	const FBSActWeapon* Weapon = On ? On->GetActive() : nullptr;
	bool bYes = false;
	if (Weapon && Player)
	{
		if (What == TEXT("hands"))
		{
			// Both thumbs towards the muzzle or the guard: how far the forefinger's root lies ahead of the little finger's, along the weapon.
			if (const ACharacter* Body = Cast<ACharacter>(GetPlayerController()->GetPawn()))
			{
				const FVector Ahead = HeldNow(*Body).GetUnitAxis(EAxis::Z);
				const auto Lead = [&](const TCHAR* Side)
				{
					const FVector From = Body->GetMesh()->GetSocketLocation(FName(*FString::Printf(TEXT("%sHandPinky1"), Side)));
					const FVector To = Body->GetMesh()->GetSocketLocation(FName(*FString::Printf(TEXT("%sHandIndex1"), Side)));
					return (To - From).GetSafeNormal() | Ahead;
				};
				const double Right = Lead(TEXT("Right")), Left = Lead(TEXT("Left"));
				for (const TCHAR* Bone : { TEXT("LeftHand"), TEXT("LeftHandIndex1"), TEXT("LeftHandMiddle1"), TEXT("LeftHandMiddle2"), TEXT("LeftHandMiddle3"), TEXT("LeftHandPinky1"), TEXT("RightHand"), TEXT("RightHandMiddle1"), TEXT("RightHandMiddle3") })
				{
					const FVector Spot = HeldNow(*Body).InverseTransformPositionNoScale(Body->GetMesh()->GetSocketLocation(FName(Bone)));
					UE_LOG(LogBrokenSky, Display, TEXT("Action: %s on the weapon (%.1f %.1f %.1f)"), Bone, Spot.X, Spot.Y, Spot.Z);
				}
				UE_LOG(LogBrokenSky, Display, TEXT("Action: forefinger ahead of the little finger: right %.2f, left %.2f"), Right, Left);
				bYes = Right > FCString::Atof(*Value) && Left > FCString::Atof(*Value);
			}
		}
		else if (What == TEXT("skill")) { bYes = On->IsLearned(Weapon->Id, FName(*Value)); }
		else if (What == TEXT("key")) { bYes = Player->GetOwnCooldownLeft(On->GetSkillOnKey(FCString::Atoi(*Value) - 1)) > 0.f; }
		else if (What == TEXT("on_key")) { bYes = On->GetKeyOf(Weapon->Id, FName(*Value)) != INDEX_NONE; }
		else if (What == TEXT("off_key")) { bYes = On->GetKeyOf(Weapon->Id, FName(*Value)) == INDEX_NONE; }
		else if (What == TEXT("charge")) { bYes = On->GetDrawShare() >= FCString::Atof(*Value); }
		else if (What == TEXT("sprint")) { bYes = On->IsSprinting() && Player->GetOwner()->GetVelocity().Size2D() > FCString::Atof(*Value); }
		else if (What == TEXT("pose"))
		{
			// This clip shows on his body now.
			const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
			const IBSActionAnimator* Anim = Body && Body->GetMesh() ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr;
			bYes = Anim && Anim->IsActionPlaying(FName(*Value));
		}
		else if (What == TEXT("placing")) { bYes = On->IsPlacing() == (Value != TEXT("0")); }
		else if (What == TEXT("planted")) { bYes = On->IsPlanted() == (Value != TEXT("0")); }
		else if (What == TEXT("drawn")) { const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Player->GetOwner()); bYes = Body && Body->AreWeaponsDrawn(); }
		else if (What == TEXT("zoom")) { bYes = FMath::IsNearlyEqual(On->GetSightZoom(), FCString::Atof(*Value), 0.01f); }
		else if (What == TEXT("shoulder"))
		{
			// The gun's butt is this near his right shoulder joint (cm), and its barrel lies along his view.
			const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
			if (Body && Body->GetMesh())
			{
				const FTransform Held = HeldNow(*Body);
				const float Size = Held.GetScale3D().X;
				const float Off = FVector::Dist(Held.TransformPositionNoScale(FVector(0.f, 0.f, -36.f * Size)), Body->GetMesh()->GetBoneLocation(TEXT("RightArm"))) / Size;
				const float Left = FVector::Dist(Held.TransformPositionNoScale(FVector(0.f, 0.f, 26.f * Size)), Body->GetMesh()->GetSocketTransform(TEXT("LeftHand")).TransformPosition(FVector(3.15f, -10.f, 1.f))) / Size;
				const float Turned = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Held.GetUnitAxis(EAxis::Z), Body->GetControlRotation().Vector()), -1.0, 1.0)));
				UE_LOG(LogBrokenSky, Display, TEXT("Action: butt %.1f cm from the shoulder joint, barrel %.1f degrees off his view, left palm %.1f cm off"), Off, Turned, Left);
				bYes = Off <= FCString::Atof(*Value) && Turned <= 6.f && Left <= 3.f;
			}
		}
		else if (What == TEXT("grip"))
		{
			// His left palm is on the weapon he carries in both hands, this near its place (cm).
			const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
			if (Body && Body->GetMesh() && Weapon->HoldLeftCm != 0.f)
			{
				const FTransform Held = HeldNow(*Body);
				const float Off = FVector::Dist(Body->GetMesh()->GetSocketTransform(TEXT("LeftHand")).TransformPosition(FVector(3.15f, -10.f, 1.f)), Held.TransformPositionNoScale(FVector(0.f, 0.f, Weapon->HoldLeftCm * Held.GetScale3D().X)));
				UE_LOG(LogBrokenSky, Display, TEXT("Action: left palm %.1f cm from its place"), Off);
				bYes = Off <= FCString::Atof(*Value);
			}
		}
		else if (What == TEXT("sheathed") || What == TEXT("unsheathed") || What == TEXT("onhilt"))
		{
			// How far the blade is out of its scabbard, and how far each palm is from its place on hilt and mouth (cm).
			const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
			const USceneComponent* Blade = nullptr;
			const USceneComponent* Sheath = nullptr;
			if (Body && Body->GetMesh())
			{
				for (const USceneComponent* Child : Body->GetMesh()->GetAttachChildren())
				{
					const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
					const FString Name = Part && Part->GetStaticMesh() && Part->IsVisible() ? Part->GetStaticMesh()->GetName() : FString();
					if (Name.Contains(TEXT("Saya"))) { Sheath = Part; }
					else if (Name.Contains(TEXT("Katana"))) { Blade = Part; }
				}
			}
			if (Blade && Sheath)
			{
				const float Out = FVector::Dist(Blade->GetComponentLocation(), Sheath->GetComponentLocation());
				const float Right = FVector::Dist(Body->GetMesh()->GetSocketLocation(TEXT("Gear_StaffR")), Blade->GetComponentLocation());
				const float Left = FVector::Dist(Body->GetMesh()->GetSocketLocation(TEXT("Gear_HandL")), Sheath->GetComponentTransform().TransformPositionNoScale(FVector(0.f, 0.f, 11.f)));
				UE_LOG(LogBrokenSky, Display, TEXT("Action: blade %.1f cm out of its scabbard, right palm %.1f cm from the hilt, left palm %.1f cm from the mouth"), Out, Right, Left);
				const float Most = FCString::Atof(*Value);
				bYes = What == TEXT("onhilt") ? Right <= Most : What == TEXT("sheathed") ? Out <= Most && Right <= Most && Left <= Most : Out > Most && Right <= 3.f;
			}
		}
		else if (What == TEXT("turned")) { bYes = FMath::Abs(FMath::FindDeltaAngleDegrees(KeptYaw, static_cast<float>(GetPlayerController()->GetControlRotation().Yaw))) >= FCString::Atof(*Value); }
		else if (What == TEXT("held")) { const UBSCombatComponent* Foe = TestFoe(GetPlayerController()); bYes = Foe && Foe->IsRooted(); }
		else if (What == TEXT("head")) { bYes = On->WasHead(); }
		else if (What == TEXT("tally")) { KeptHeads += On->WasHead() ? 1 : 0; bYes = true; }
		else if (What == TEXT("heads")) { bYes = KeptHeads >= FCString::Atoi(*Value); KeptHeads = 0; }
		else if (What == TEXT("part")) { bYes = Player->GetHealthShare() < 1.f && 1.f - Player->GetHealthShare() < FCString::Atof(*Value); }
	}
	Say(bYes, FString::Printf(TEXT("BSActCheck %s %s"), *What, *Value));
}
