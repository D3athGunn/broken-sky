// The action combat's hands: the mouse that aims and strikes, the keys, how the hero walks and faces.
#include "BSActionSubsystem.h"
#include "BSCombatComponent.h"
#include "BSHeroPawn.h"
#include "BSKeyMap.h"
#include "BSMountComponent.h"
#include "BSPlayerController.h"
#include "BSQuitWindow.h"
#include "BSShelter.h"
#include "BSUIGroupPanel.h"
#include "BSUISubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"

namespace
{
	bool IsTestRun()
	{
		static const bool bTest = []() { FString File; return FParse::Value(FCommandLine::Get(), TEXT("BSTest="), File); }();
		return bTest;
	}
}

/** Something on the screen needs the pointer: a window, a question, the chat's line, or he holds Alt. */
bool UBSActionSubsystem::ReadPointerFree(const ABSPlayerController& Controller) const
{
	const UBSUISubsystem* UI = UBSUISubsystem::Get(this);
	if (FBSShelter::IsUp(this) || !UI)
	{
		return true;
	}
	const FBSUIModel& Model = UI->GetModel();
	const UBSUIGroupPanel* Group = UBSUIGroupPanel::Get(this);
	if (Model.bTitle || Model.bMapOpen || Model.bMenuOpen || Model.bSettingsOpen || Model.bBagOpen || Model.bCharacterOpen || Model.bLogOpen || Model.bSkillsOpen
		|| Model.bQuestDialog || Model.bMountChoice || Model.bBoardOpen || Model.bGuildOpen || Model.bVendorOpen || Model.bTrainerOpen || Model.bDemonOpen
		|| !Model.PicturesItem.IsNone() || UI->IsEmoteWheelOpen() || BSQuitWindow::IsOpen(UI) || (Group && (Group->HoldsAsk() || Group->HoldsMenu())))
	{
		return true;
	}
	if (Controller.IsInputKeyDown(EKeys::LeftAlt) || Controller.IsInputKeyDown(EKeys::RightAlt))
	{
		return true;
	}
	// The chat's line is being written in.
	if (FSlateApplication::IsInitialized())
	{
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
		if (Focused.IsValid() && Focused->GetType().ToString().Contains(TEXT("Edit")))
		{
			return true;
		}
	}
	return false;
}

void UBSActionSubsystem::GiveMouse(APlayerController* Controller, bool bToFight)
{
	if (!Controller || bHasMouse == bToFight)
	{
		return;
	}
	bHasMouse = bToFight;
	Controller->bShowMouseCursor = !bToFight;
	if (bToFight)
	{
		FInputModeGameOnly Mode;
		Controller->SetInputMode(Mode);
	}
	else
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(true);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
		// The pointer comes back in the middle, where he was looking.
		int32 X = 0;
		int32 Y = 0;
		Controller->GetViewportSize(X, Y);
		if (X > 0 && Y > 0) { Controller->SetMouseLocation(X / 2, Y / 2); }
	}
	// A button already down belongs to what had the mouse before.
	bLeftWas = bRightWas = true;
}

bool UBSActionSubsystem::TickControl(ABSPlayerController& Controller, ACharacter& Hero, IBSHeroPawn& Body, float DeltaTime, float Forward, float Right)
{
	UBSCombatComponent* Player = Bound.Get();
	if (!bApplied || !Player || Player->GetOwner() != &Hero)
	{
		return false;
	}
	// (A test's script is the player's hands: the machine's own mouse and keys are left alone, unless it says BSAction 2.)
	const bool bHands = !IsTestRun() || SessionMode == 2;
	bPointerFree = ReadPointerFree(Controller);
	if (bHands)
	{
		GiveMouse(&Controller, !bPointerFree);
	}

	const bool bDead = Player->IsDead();
	if (bHands && bHasMouse)
	{
		float X = 0.f;
		float Y = 0.f;
		Controller.GetInputMouseDelta(X, Y);
		if (!Controller.IsLookInputIgnored() && (X != 0.f || Y != 0.f))
		{
			// Aiming is slower by as much as the picture is closer.
			const float Rate = Controller.MouseTurnRate * UBSKeyMap::GetMouseSpeed() * (GetSightZoom() > 0.f ? 1.f / GetSightZoom() : bAiming ? AimView / FMath::Max(ShoulderView, 1.f) : 1.f);
			FRotator Turn(Y * Rate * (UBSKeyMap::IsMouseYInverted() ? -1.f : 1.f), X * Rate, 0.f);
			FRotator View = Controller.GetControlRotation();
			if (Controller.PlayerCameraManager)
			{
				Controller.PlayerCameraManager->ProcessViewRotation(DeltaTime, View, Turn);
			}
			else
			{
				View += Turn;
			}
			Controller.SetControlRotation(View);
		}
		const bool bLeft = Controller.IsInputKeyDown(EKeys::LeftMouseButton);
		const bool bRight = Controller.IsInputKeyDown(EKeys::RightMouseButton);
		if (bLeft != bLeftWas) { HoldAttack(bLeft); }
		if (bRight != bRightWas) { HoldRight(bRight); }
		bLeftWas = bLeft;
		bRightWas = bRight;
		HoldSprint(Controller.IsInputKeyDown(EKeys::LeftShift));
		const bool bDodge = Controller.IsInputKeyDown(EKeys::LeftControl);
		if (bDodge && !bDodgeWas) { Ask(EBSActAsk::Dodge); }
		bDodgeWas = bDodge;
		const bool bSwap = Controller.IsInputKeyDown(EKeys::Q);
		if (bSwap && !bSwapWas) { Ask(EBSActAsk::Swap); }
		bSwapWas = bSwap;
	}
	else if (bHands)
	{
		// The pointer is elsewhere: nothing stays held.
		if (bAttackHeld)
		{
			bHeavyAsked = true;
			HoldAttack(false);
		}
		bRightHeld = false;
		bSprintHeld = false;
		CancelPlace();
	}

	MoveKeys = FVector2D(FMath::Clamp(Forward, -1.f, 1.f), FMath::Clamp(Right, -1.f, 1.f));
	if (bDead)
	{
		bSprinting = false;
		return true;
	}
	const float ViewYaw = static_cast<float>(Controller.GetControlRotation().Yaw);
	const float Facing = Body.GetFacingYaw();
	const bool bMoves = !MoveKeys.IsNearlyZero();
	if (Body.IsOffHisFeet())
	{
		bSprinting = false;
		// Riding, gliding, swimming: as before, but the camera leads and he comes round to it.
		if (bMoves)
		{
			Body.SetFacingYaw(FMath::FixedTurn(Facing, ViewYaw, Controller.GetKeyTurnRate() * Body.GetTurnRateShare() * DeltaTime));
		}
		Body.MoveByFacing(static_cast<float>(MoveKeys.X), static_cast<float>(MoveKeys.Y));
		return true;
	}
	// Sprinting: ahead or slantwise, with nothing else in hand. An attack, a guard or a careful aim ends it.
	bSprinting = bSprintHeld && !bSprintTired && MoveKeys.X > 0.1 && Phase == EBSActPhase::Idle && !bBlocking && !bAiming && !Player->IsRooted() && !Player->IsStunned() && !Player->IsDashing();
	const bool bFaces = !bSprinting && (ReadyLeft > 0.f || Phase != EBSActPhase::Idle || bBlocking || bAiming);
	float Share = 1.f;
	if (const FBSActWeapon* Weapon = GetActive())
	{
		Share += SumFor(EBSActStat::Move, Weapon->Id);
	}
	Share *= bBlocking ? 0.5f : bAiming ? 0.6f : 1.f;
	Share *= Phase == EBSActPhase::Windup ? 0.6f : Phase == EBSActPhase::Draw ? 0.55f : Phase == EBSActPhase::Recover ? 0.8f : 1.f;
	Share *= bSprinting ? FBSActionData::Get().Rules.SprintShare : 1.f;
	Share *= Player->GetSpeedShare();
	if (Player->IsRooted())
	{
		Body.MoveByFacing(0.f, 0.f);
		return true;
	}
	if (Phase == EBSActPhase::Dodge)
	{
		// He comes round to the way he rolls; the push itself carries him.
		Body.SetFacingYaw(FMath::FixedTurn(Facing, DodgeYaw, 1600.f * DeltaTime));
		Body.MoveByFacing(1.f, 0.f);
	}
	else if (bPlanted && (Phase == EBSActPhase::Windup || Phase == EBSActPhase::Recover))
	{
		// In a blow of the whole body the keys do not walk him: his own step carries him. He may still turn it till it lands.
		if (Phase == EBSActPhase::Windup && !Player->IsDashing())
		{
			Body.SetFacingYaw(FMath::FixedTurn(Facing, ViewYaw, 900.f * DeltaTime));
		}
		Body.MoveByFacing(0.f, 0.f);
	}
	else if (bFaces)
	{
		if (!Player->IsDashing())
		{
			Body.SetFacingYaw(FMath::FixedTurn(Facing, ViewYaw, 900.f * DeltaTime));
		}
		Body.MoveByFacing(static_cast<float>(MoveKeys.X), static_cast<float>(MoveKeys.Y));
	}
	else if (bMoves)
	{
		// At peace he runs where the keys point, seen from the camera, and turns his whole body that way.
		const float Wanted = ViewYaw + FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(MoveKeys.Y), static_cast<float>(MoveKeys.X)));
		Body.SetFacingYaw(FMath::FixedTurn(Facing, Wanted, 720.f * DeltaTime));
		Body.MoveByFacing(1.f, 0.f);
	}
	else
	{
		Body.MoveByFacing(0.f, 0.f);
	}
	Hero.GetCharacterMovement()->MaxWalkSpeed *= Share;
	return true;
}
