#include "BSPlayCamera.h"
#include "BSCameraBoom.h"
#include "BSCameraSettings.h"
#include "BSGlideComponent.h"
#include "BSActionAnimator.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMouseWatch.h"
#include "BSPlayerController.h"
#include "BSSwimComponent.h"
#include "BSUISubsystem.h"
#include "SBSHud.h"
#include "Camera/PlayerCameraManager.h"
#include "BrokenSky.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "KeyState.h"
#include "Widgets/SViewport.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "BSKeyMap.h"

namespace
{
	/** True if the engine was given a press of this button among this frame's events (a double click counts). */
	bool PressedThisFrame(const ABSPlayerController& Controller, const FKey& Button)
	{
		const FKeyState* State = Controller.PlayerInput ? Controller.PlayerInput->GetKeyState(Button) : nullptr;
		return State && State->EventCounts[IE_Pressed].Num() > 0;
	}

	/** What one count of the mouse is in the units the controller reads (the engine's axis sensitivity, 0.07). */
	float MouseUnitsACount(const ABSPlayerController& Controller)
	{
		const float Sensitivity = Controller.PlayerInput ? Controller.PlayerInput->GetMouseSensitivityX() : 0.07f;
		return Sensitivity > KINDA_SMALL_NUMBER ? Sensitivity : 0.07f;
	}
}

float FBSPlayCamera::DegreesACount(const ABSPlayerController& Controller)
{
	return FMath::Max(MouseUnitsACount(Controller) * Controller.MouseTurnRate, KINDA_SMALL_NUMBER);
}

void FBSPlayCamera::BeginTestDrag(const ABSPlayerController& Controller, const FVector2f& Degrees, float Seconds)
{
	TestDrag = FTestDrag();
	TestDrag.bActive = true;
	TestDrag.Degrees = Degrees;
	TestDrag.TurnedAtStart = MouseTurned;
	TestDrag.CountsBudget = 2.f * (FMath::Abs(Degrees.X) + FMath::Abs(Degrees.Y)) / DegreesACount(Controller) + 100.f;
	TestDrag.SecondsLeft = FMath::Max(Seconds, 0.01f);
	TestDrag.SettleFrames = 6;
}

void FBSPlayCamera::BeginTestDragCounts(const FVector2f& Counts, float Seconds)
{
	TestDrag = FTestDrag();
	TestDrag.bActive = true;
	TestDrag.bByCounts = true;
	TestDrag.CountsLeft = Counts;
	TestDrag.SecondsLeft = FMath::Max(Seconds, 0.01f);
}

void FBSPlayCamera::TickTestDrag(ABSPlayerController& Controller, float DeltaTime)
{
	if (!TestDrag.bActive)
	{
		return;
	}
	const float Share = DeltaTime >= TestDrag.SecondsLeft ? 1.f : DeltaTime / TestDrag.SecondsLeft;
	FVector2f Counts = FVector2f::ZeroVector;
	if (TestDrag.bByCounts)
	{
		Counts = TestDrag.CountsLeft * Share;
		TestDrag.CountsLeft -= Counts;
		TestDrag.SecondsLeft -= DeltaTime;
		TestDrag.bActive = Share < 1.f;
	}
	else
	{
		// What is left to turn, by what the mouse has turned so far (the last frame's movement has been read above).
		// The engine smooths the mouse, so a count does not always turn the same: the hand corrects as it goes.
		const FVector2f Left = TestDrag.Degrees - (MouseTurned - TestDrag.TurnedAtStart);
		Counts = Left * Share / DegreesACount(Controller);
		const float Size = FMath::Abs(Counts.X) + FMath::Abs(Counts.Y);
		if (Size > TestDrag.CountsBudget)
		{
			Counts *= Size > KINDA_SMALL_NUMBER ? TestDrag.CountsBudget / Size : 0.f;
		}
		TestDrag.CountsBudget -= FMath::Min(Size, TestDrag.CountsBudget);
		TestDrag.SecondsLeft -= DeltaTime;
		if (TestDrag.SecondsLeft <= 0.f)
		{
			--TestDrag.SettleFrames;
		}
		TestDrag.bActive = TestDrag.CountsBudget > 0.f && TestDrag.SettleFrames > 0
			&& (TestDrag.SecondsLeft > 0.f || FMath::Abs(Left.X) + FMath::Abs(Left.Y) > 0.25f);
	}
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (Client && Client->Viewport)
	{
		// The default input device (IPlatformInputDeviceMapper::GetDefaultInputDevice).
		const FInputDeviceId Device = FInputDeviceId::CreateFromInternalId(0);
		if (Counts.X != 0.f)
		{
			Client->InputAxis(FInputKeyEventArgs(Client->Viewport, Device, EKeys::MouseX, Counts.X, DeltaTime, 1, 0u));
		}
		if (Counts.Y != 0.f)
		{
			Client->InputAxis(FInputKeyEventArgs(Client->Viewport, Device, EKeys::MouseY, Counts.Y, DeltaTime, 1, 0u));
		}
	}
}

void FBSPlayCamera::Begin(ABSPlayerController& Controller)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	Controller.CameraFollowRate = Settings->bFollowWhenMoving ? Settings->FollowRate : 0.f;
	Controller.MouseTurnRate = Settings->MouseTurnRate;
	FBSMouseWatch::Install();
}

int32 FBSPlayCamera::MouseMode()
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	return ResolveMouseMode(Settings->ForceMouseMode, Settings->RemoteMouse, FPlatformMisc::IsRemoteSession(), UE_BUILD_SHIPPING != 0);
}

int32 FBSPlayCamera::ResolveMouseMode(int32 Forced, int32 RemoteSetting, bool bRemote, bool bShipping)
{
	const int32 Mode = FMath::Clamp(Forced >= 0 ? Forced : (bRemote ? RemoteSetting : 0), 0, 2);
	// A Shipping build has no remote simulation of the mouse's movement (FWindowsApplication: compiled out): in a
	// remote session only the shown pointer's own movement turns the camera there, whatever is forced. The cap comes
	// after the override, so that nothing can choose the hidden pointer where it cannot work.
	return (bShipping && bRemote && Mode == 2) ? 1 : Mode;
}

void FBSPlayCamera::CancelHold(ABSPlayerController& Controller)
{
	const bool bHadMouse = bTookMouse;
	if (bTookMouse)
	{
		bTookMouse = false;
		if (!bTestMouse)
		{
			Controller.bShowMouseCursor = bPointerWasShown;
		}
	}
	// Whatever the engine still says of the buttons: this hold is forgotten, and a fresh press is needed.
	const bool bHadHold = bHadMouse || bLeftHeld || bRightHeld;
	bNeedFreshPress = bNeedFreshPress || bLeftHeld || bRightHeld;
	bLeftHeld = false;
	bRightHeld = false;
	Trace.HoldsCancelled += bHadHold ? 1 : 0;
	bSteering = false;
	HoldMovedCounts = 0.f;
	bPlateSeenHeld = false;
	if (UBSUISubsystem* Interface = UBSUISubsystem::Get(&Controller); Interface && Interface->GetRoot().IsValid() && Interface->GetRoot()->GetWorldLayer().IsValid())
	{
		Interface->GetRoot()->GetWorldLayer()->ClearPressedPlate();
	}
	if (UBSCameraSettings::Get()->bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Camera: the hold is cancelled%s"), bHadMouse ? TEXT(": the pointer is shown again where it is") : TEXT(""));
	}
}

void FBSPlayCamera::TakeMouse(ABSPlayerController& Controller, const FIntPoint& At, const TCHAR* Why)
{
	UGameViewportClient* Client = Controller.GetWorld() ? Controller.GetWorld()->GetGameViewport() : nullptr;
	ULocalPlayer* Player = Controller.GetLocalPlayer();
	if (!Client || !Player || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const TSharedPtr<SViewport> Widget = Client->GetGameViewportWidget();
	if (!bTestMouse && (!Widget.IsValid() || !FSlateApplication::Get().IsActive()))
	{
		// Nothing can be taken (the window is not the active one): the game does not say it holds the mouse.
		if (UBSCameraSettings::Get()->bLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Camera: %s, but the window is not the active one: the mouse is not taken"), Why);
		}
		return;
	}
	bTookMouse = true;
	bPointerWasShown = Controller.bShowMouseCursor;
	PointerAt = At;
	if (!bTestMouse)
	{
		Controller.bShowMouseCursor = false;
		Player->GetSlateOperations().UseHighPrecisionMouseMovement(Widget.ToSharedRef());
	}
	if (UBSCameraSettings::Get()->bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Camera: %s: the game takes the mouse itself (the pointer is hidden; it was at %d %d)%s"), Why, At.X, At.Y,
			bTestMouse ? TEXT(" (a test's press: the real pointer is left alone)") : TEXT(""));
	}
}

void FBSPlayCamera::GiveMouseBack(ABSPlayerController& Controller)
{
	// The engine let the mouse go with the last button; the pointer is shown again, where it was hidden.
	bTookMouse = false;
	ULocalPlayer* Player = Controller.GetLocalPlayer();
	// Only into the game's own window, and only after a release that came from the hand: one of the camera's own
	// two buttons went up, as Slate was given it by Windows, since the hold was last seen held (a count, not a clock:
	// a long frame cannot outrun it, and another button's release is not this hold's end). Buttons that went up
	// because the engine let them go (the picture lost the keyboard, the window lost the machine's attention) leave
	// the pointer where it is, which may be over another window by now.
	// A test's press decides the same way and touches nothing (the machine has one real pointer).
	const bool bFromHand = FBSMouseWatch::GetCameraReleases() != ReleasesSeenHeld;
	const bool bPutBack = bFromHand && (bTestMouse || (FSlateApplication::IsInitialized() && FSlateApplication::Get().IsActive()));
	Trace.PointerReturns += bPutBack ? 1 : 0;
	if (!bTestMouse && Player)
	{
		Controller.bShowMouseCursor = bPointerWasShown;
		if (bPutBack)
		{
			Player->GetSlateOperations().SetMousePos(PointerAt);
		}
	}
	if (UBSCameraSettings::Get()->bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Camera: the buttons are up, %s %d %d"), bTestMouse
			? (bPutBack ? TEXT("a test's press, the real pointer is left alone; it would be put back at") : TEXT("a test's press with no release from the hand: the pointer would stay where it is; it was pressed at"))
			: (bPutBack ? TEXT("the pointer is back at") : TEXT("with no release from the hand: the pointer stays where it is; it was pressed at")), PointerAt.X, PointerAt.Y);
	}
}

void FBSPlayCamera::TickRemote(ABSPlayerController& Controller, bool bLeftMouse, bool bRightMouse)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	UGameViewportClient* Client = Controller.GetWorld() ? Controller.GetWorld()->GetGameViewport() : nullptr;
	if (!Client || !Client->Viewport || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const int32 Mode = MouseMode();
	const bool bHeld = bLeftMouse || bRightMouse;
	if (Mode != LastMouseMode)
	{
		LastMouseMode = Mode;
		UE_LOG(LogBrokenSky, Display, TEXT("Camera: the mouse is read %s (mode %d; this session is %s; BSCameraRemote 0, 1, 2 or -1 changes it)"),
			Mode == 0 ? TEXT("as a mouse at the machine: the engine hides the pointer during a hold and pins it")
			: (Mode == 1 ? TEXT("as at a remote desktop, the pointer shown: it moves during a hold and the camera turns by its movement")
			: TEXT("as at a remote desktop: the pointer is not pinned; once a hold is a drag the game hides it, and shows it where it was pressed at the release")),
			Mode, FPlatformMisc::IsRemoteSession() ? TEXT("a remote desktop session") : TEXT("at the machine"));
	}
	// The engine's viewport pins the pointer only when it hides it for a hold itself. Between holds only, and only
	// what this camera switched off does it switch on again (a mouse at the machine is left as somebody set it).
	if (!bHeld && !bTookMouse)
	{
		if (Mode != 0 && Client->HideCursorDuringCapture())
		{
			Client->SetHideCursorDuringCapture(false);
			bHideSwitchedOff = true;
		}
		else if (Mode == 0 && bHideSwitchedOff)
		{
			Client->SetHideCursorDuringCapture(true);
			bHideSwitchedOff = false;
		}
	}
	// The mode a hold began with is its mode to the release. Mode 2 takes the mouse once the hold is no click any
	// more: the mouse went beyond the click's reach, or the button has been down longer than a click lasts (a drag
	// that begins at the screen's edge cannot move the shown pointer outwards, and would never get there by counts).
	if (HoldMouseMode == 2 && bHeld && !bTookMouse && !bTestMouse
		&& (HoldMovedCounts > Settings->ClickPixels || FPlatformTime::Seconds() - HoldBeganReal > Settings->ClickSeconds)
		&& Client->Viewport->HasMouseCapture() && FSlateApplication::Get().IsActive())
	{
		TakeMouse(Controller, HoldPointerAt, TEXT("a hold in a remote desktop session is no click any more"));
	}
}

void FBSPlayCamera::LogPress(const ABSPlayerController& Controller, int32 Button)
{
	FHold& Hold = Holds[Button];
	Hold = FHold();
	Hold.PressedReal = FPlatformTime::Seconds();
	Hold.TurnedAtPress = MouseTurned;
	const bool bSlate = FSlateApplication::IsInitialized();
	if (bSlate)
	{
		Hold.PointerAtPress = FVector2f(FSlateApplication::Get().GetCursorPos());
	}
	if (!UBSCameraSettings::Get()->bLog)
	{
		return;
	}
	const FKeyState* State = Controller.PlayerInput ? Controller.PlayerInput->GetKeyState(Button == 1 ? EKeys::RightMouseButton : EKeys::LeftMouseButton) : nullptr;
	const bool bDoubleClick = State && State->EventCounts[IE_DoubleClick].Num() > 0;
	const UGameViewportClient* Client = Controller.GetWorld() ? Controller.GetWorld()->GetGameViewport() : nullptr;
	const bool bPictureHolds = Client && Client->Viewport && Client->Viewport->HasMouseCapture();
	const bool bActive = bSlate && FSlateApplication::Get().IsActive();
	const TCHAR* Verdict = bTestMouse ? TEXT("; a test's press (the real pointer is left alone)")
		: ((bPictureHolds || bTookMouse) ? TEXT("")
		: (!bActive ? TEXT("; THIS HOLD WILL TURN NOTHING: the window is not the active one, so the picture could not take the mouse")
		: TEXT("; THIS HOLD WILL TURN NOTHING unless the game takes the mouse: the picture does not hold it, so no movement comes")));
	UE_LOG(LogBrokenSky, Display, TEXT("Camera: the game has the %s press%s; mouse mode %d; the picture holds the mouse: %s; the window is the active one: %s; the pointer is %s at %.0f %.0f; the camera's yaw %.1f pitch %.1f, his facing %.1f%s"),
		Button == 1 ? TEXT("RIGHT") : TEXT("LEFT"), bDoubleClick ? TEXT(" (a second press within the engine's double-click time)") : TEXT(""),
		MouseMode(), bPictureHolds ? TEXT("yes") : TEXT("NO"), bActive ? TEXT("yes") : TEXT("NO"), Controller.ShouldShowMouseCursor() ? TEXT("shown by the game") : TEXT("hidden by the game"),
		Hold.PointerAtPress.X, Hold.PointerAtPress.Y, FRotator::NormalizeAxis(Controller.GetControlRotation().Yaw), FRotator::NormalizeAxis(Controller.GetControlRotation().Pitch),
		Controller.GetPawn() ? Controller.GetPawn()->GetActorRotation().Yaw : 0.0, Verdict);
}

void FBSPlayCamera::LogRelease(const ABSPlayerController& Controller, int32 Button)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	if (!Settings->bLog)
	{
		return;
	}
	const FHold& Hold = Holds[Button];
	const float Seconds = static_cast<float>(FPlatformTime::Seconds() - Hold.PressedReal);
	const FVector2f Turned = MouseTurned - Hold.TurnedAtPress;
	const bool bSlate = FSlateApplication::IsInitialized();
	const FVector2f Pointer = bSlate ? FVector2f(FSlateApplication::Get().GetCursorPos()) : FVector2f::ZeroVector;
	const bool bActive = bSlate && FSlateApplication::Get().IsActive();
	const UGameViewportClient* Client = Controller.GetWorld() ? Controller.GetWorld()->GetGameViewport() : nullptr;
	const bool bPictureHolds = Client && Client->Viewport && Client->Viewport->HasMouseCapture();
	UE_LOG(LogBrokenSky, Display, TEXT("Camera: the %s release: held %.2f s, the mouse went %.0f counts (sideways: right in %d frames, %.0f counts; left in %d frames, %.0f counts; still in %d frames) and turned the camera %.1f and %.1f degrees%s; the pointer is at %.0f %.0f, it was pressed at %.0f %.0f; the picture holds the mouse: %s%s"),
		Button == 1 ? TEXT("RIGHT") : TEXT("LEFT"), Seconds, Hold.Counts, Hold.FramesRight, Hold.CountsRight, Hold.FramesLeft, Hold.CountsLeft, Hold.FramesStill, Turned.X, Turned.Y,
		(Seconds <= Settings->ClickSeconds && Hold.Counts <= Settings->ClickPixels) ? TEXT(": a click") : (Hold.Counts <= Settings->ClickPixels ? TEXT(": a hold with the mouse still") : TEXT(": a drag")),
		Pointer.X, Pointer.Y, Hold.PointerAtPress.X, Hold.PointerAtPress.Y, bPictureHolds ? TEXT("still yes (another button is down)") : TEXT("no"),
		(bActive || bTestMouse) ? TEXT("") : TEXT("; the window is not the active one: the engine let the button go, not the hand"));
}

void FBSPlayCameraParts::Refresh(const AActor& Hero)
{
	if (Of.Get() == &Hero)
	{
		return;
	}
	Of = &Hero;
	Glide = Hero.FindComponentByClass<UBSGlideComponent>();
	Mount = Hero.FindComponentByClass<UBSMountComponent>();
	Swim = Hero.FindComponentByClass<UBSSwimComponent>();
	Boom = Hero.FindComponentByClass<UBSCameraBoom>();
}

float FBSPlayCamera::SteerRateOf(const ABSPlayerController& Controller, const FBSPlayCameraParts& Hero)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const UBSGlideComponent* Glide = Hero.Glide.Get();
	const UBSMountComponent* Mount = Hero.Mount.Get();
	const UBSSwimComponent* Swim = Hero.Swim.Get();
	if (Glide && Glide->IsGliding())
	{
		return Glide->GetMaxTurnRate();
	}
	if (Mount && Mount->HasMount())
	{
		const FBSMountSpec& Spec = Mount->GetSpec();
		const float ByKeys = Controller.KeyTurnRate * Spec.TurnRateShare * Settings->MountSteerOverKeys;
		return Spec.TurnSmoothing > 0.f ? FMath::Min(ByKeys, Spec.TurnSmoothing) : ByKeys;
	}
	if (Swim && Swim->IsSwimming())
	{
		const float ByKeys = Controller.KeyTurnRate * Swim->GetTurnRateShare() * Settings->SwimSteerOverKeys;
		const float Body = Swim->GetTurnSmoothing();
		return Body > 0.f ? FMath::Min(ByKeys, Body) : ByKeys;
	}
	return Settings->FootSteerRate;
}

void FBSPlayCamera::TickLook(ABSPlayerController& Controller, bool& bLeftMouse, bool& bRightMouse, float DeltaTime)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const UWorld* World = Controller.GetWorld();

	// After a cancelled hold the buttons count as up until both have been up once: a fresh press is needed.
	if (bNeedFreshPress)
	{
		bNeedFreshPress = bLeftMouse || bRightMouse;
		bLeftMouse = false;
		bRightMouse = false;
	}

	// A release and a fresh press of a held button between two ticks (a quick second stroke in a long frame): the
	// engine has the button down in both ticks, with a press among this frame's events (a held button gets no press
	// unless it went up first). For the camera it was up in between: the old press ends here and the new one begins
	// below like any other, with its own distance and clock, and, if no other button was held through, as a new hold
	// (the twelve counts of a click are each hold's own). What the game took for the old hold (TookMouse) it keeps:
	// the pointer is hidden still and goes back where the stroke before began, as a second stroke's does at the machine.
	const bool bLeftAgain = bLeftMouse && bLeftHeld && PressedThisFrame(Controller, EKeys::LeftMouseButton);
	const bool bRightAgain = bRightMouse && bRightHeld && PressedThisFrame(Controller, EKeys::RightMouseButton);
	if (bLeftAgain)
	{
		LogRelease(Controller, 0);
		bLeftHeld = false;
	}
	if (bRightAgain)
	{
		LogRelease(Controller, 1);
		bRightHeld = false;
		bSteering = false;
	}
	if ((bLeftAgain || bRightAgain) && !bLeftHeld && !bRightHeld)
	{
		HoldMovedCounts = 0.f;
	}

	// Whenever a hold begins or one of its two buttons changes while the other is held: how many of the camera's
	// buttons the hand has let go so far (GiveMouseBack asks whether one more has gone up by the time both are up).
	// At the change, not at every held tick: a release may be noted a frame before the game has the button as up (a
	// test's release is; Slate's own comes with it), and it must still count as this hold's end.
	if ((bLeftMouse || bRightMouse) && (bLeftMouse != bLeftHeld || bRightMouse != bRightHeld))
	{
		ReleasesSeenHeld = FBSMouseWatch::GetCameraReleases();
	}

	TickDoubleClick(Controller, bLeftMouse, bRightMouse);

	float MouseX = 0.f;
	float MouseY = 0.f;
	Controller.GetInputMouseDelta(MouseX, MouseY);
	if (bLeftAgain || bRightAgain)
	{
		// This frame's movement lies on both sides of the release: it is neither press's, and turns nothing.
		MouseX = 0.f;
		MouseY = 0.f;
	}
	// Each axis by its own sensitivity (they are the same unless somebody changes one).
	const float SensitivityY = Controller.PlayerInput ? Controller.PlayerInput->GetMouseSensitivityY() : 0.f;
	const float Counts = FMath::Abs(MouseX) / MouseUnitsACount(Controller)
		+ FMath::Abs(MouseY) / (SensitivityY > KINDA_SMALL_NUMBER ? SensitivityY : MouseUnitsACount(Controller));

	// The mouse turns the camera while a button is held, and only then. Straight into the control rotation, through
	// the camera manager's limits (the pitch's ends, the water's rule). NOT AddYawInput and AddPitchInput: the engine
	// uses a frame's rotation input inside APlayerController::PlayerTick and clears it when the controller's tick is
	// over (APlayerController::TickActor), so input added here, after Super::PlayerTick, turns nothing. Until
	// 21 Nov 2026 the controller did add it here, and the mouse never turned the camera.
	// And only once the press is no click any more: the first ClickPixels counts of a hold turn nothing, so a click
	// with a hand's wobble in it leaves the camera exactly where it was, and what was clicked is still under the pointer.
	HoldMovedCounts = (bLeftMouse || bRightMouse) ? HoldMovedCounts + Counts : 0.f;
	if ((bLeftMouse || bRightMouse) && !bLeftHeld && !bRightHeld && FSlateApplication::IsInitialized())
	{
		// The hold begins: its mode, its time, and where the pointer was pressed, by the press event itself if the
		// watch saw it (by now the pointer may have moved), else where the pointer is.
		HoldMouseMode = MouseMode();
		HoldBeganReal = FPlatformTime::Seconds();
		if (bTestMouse || !FBSMouseWatch::GetHoldPress(HoldPointerAt, 1.0))
		{
			const FVector2D At = FSlateApplication::Get().GetCursorPos();
			HoldPointerAt = FIntPoint(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y));
		}
	}
	TickRemote(Controller, bLeftMouse, bRightMouse);
	if (bLeftMouse || bRightMouse)
	{
		if (HoldMovedCounts > Settings->ClickPixels && !Controller.IsLookInputIgnored())
		{
			// Only what lies beyond the click's reach turns: the frame that crosses it turns its share, so that
			// thirteen counts in one frame turn one count's worth, as twelve and one in two frames do.
			if (HoldMovedCounts - Counts <= Settings->ClickPixels)
			{
				FBSMouseWatch::Probe(TEXT("the hold has just gone beyond the click's reach"));
			}
			const float Beyond = FMath::Min(HoldMovedCounts - Settings->ClickPixels, Counts);
			const float Share = Counts > KINDA_SMALL_NUMBER ? FMath::Clamp(Beyond / Counts, 0.f, 1.f) : 0.f;
			// The player's own mouse speed and up and down (the Controls tab, controls-001: 1 and not inverted as made).
			const float Speed = UBSKeyMap::GetMouseSpeed();
			const float Upward = UBSKeyMap::IsMouseYInverted() ? -1.f : 1.f;
			FRotator Turn(MouseY * Controller.MouseTurnRate * Share * Speed * Upward, MouseX * Controller.MouseTurnRate * Share * Speed, 0.f);
			Trace.PeakFrameTurn = FMath::Max(Trace.PeakFrameTurn, FMath::Abs(static_cast<float>(Turn.Yaw)));
			MouseTurned += FVector2f(static_cast<float>(Turn.Yaw), static_cast<float>(Turn.Pitch));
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
		Trace.CountsHeld += Counts;
	}
	else
	{
		Trace.CountsFree += Counts;
	}

	// A test's drag: after the last frame's movement was read, so that it knows what is left to turn.
	TickTestDrag(Controller, DeltaTime);

	// The left press: how long, and how far the mouse went, for a name plate it may have begun on.
	if (bLeftMouse && !bLeftHeld)
	{
		LeftPressedReal = FPlatformTime::Seconds();
		LeftMovedCounts = 0.f;
	}
	if (bLeftMouse)
	{
		LeftLastHeldReal = FPlatformTime::Seconds();
		LeftMovedCounts += Counts;
	}
	TickPlate(Controller, bLeftMouse, Counts);

	// The right press: a click until it has been held too long or the mouse has gone too far (TickSteer).
	if (bRightMouse && !bRightHeld)
	{
		RightPressedReal = World ? World->GetRealTimeSeconds() : 0.0;
		RightPressedGame = World ? World->GetTimeSeconds() : 0.0;
		RightMovedCounts = 0.f;
		bSteering = false;
		Trace.SteerSeconds = -1.f;
		Trace.SteerBeganAfter = -1.f;
		Trace.SteerRate = 0.f;
		if (const APawn* Body = Controller.GetPawn())
		{
			Trace.SteerFrom = FMath::Abs(FRotator::NormalizeAxis(Controller.GetControlRotation().Yaw - Body->GetActorRotation().Yaw));
		}
	}
	if (bRightMouse)
	{
		RightMovedCounts += Counts;
	}
	else
	{
		bSteering = false;
	}
	// One line for every press and release as the game has it (the log's switch: BSCameraLog 1).
	const bool bNow[2] = { bLeftMouse, bRightMouse };
	const bool bWas[2] = { bLeftHeld, bRightHeld };
	for (int32 Button = 0; Button < 2; ++Button)
	{
		if (bNow[Button] && !bWas[Button])
		{
			LogPress(Controller, Button);
		}
		else if (!bNow[Button] && bWas[Button])
		{
			LogRelease(Controller, Button);
		}
		else if (bNow[Button])
		{
			FHold& Hold = Holds[Button];
			const float Sideways = MouseX / MouseUnitsACount(Controller);
			Hold.Counts += Counts;
			Hold.FramesRight += Sideways > 0.f ? 1 : 0;
			Hold.FramesLeft += Sideways < 0.f ? 1 : 0;
			Hold.FramesStill += Sideways == 0.f ? 1 : 0;
			Hold.CountsRight += FMath::Max(Sideways, 0.f);
			Hold.CountsLeft += FMath::Max(-Sideways, 0.f);
		}
	}
	bLeftHeld = bLeftMouse;
	bRightHeld = bRightMouse;
}

void FBSPlayCamera::TickPlate(ABSPlayerController& Controller, bool bLeftMouse, float FrameCounts)
{
	UBSUISubsystem* Interface = UBSUISubsystem::Get(&Controller);
	const TSharedPtr<SBSWorldLayer> Layer = (Interface && Interface->GetRoot().IsValid()) ? Interface->GetRoot()->GetWorldLayer() : nullptr;
	if (!Layer.IsValid() || !Layer->HasPressedPlate())
	{
		bPlateSeenHeld = false;
		return;
	}
	if (bLeftMouse)
	{
		bPlateSeenHeld = true;
		return;
	}
	// The button is up. The press has ended if the game saw it held, or saw its release in this frame (a press and
	// a release that came within one frame); until then the game has not been given it yet.
	const FKeyState* State = Controller.PlayerInput ? Controller.PlayerInput->GetKeyState(EKeys::LeftMouseButton) : nullptr;
	const bool bReleasedNow = State && State->EventCounts[IE_Released].Num() > 0;
	if (bPlateSeenHeld || bReleasedNow)
	{
		const UBSCameraSettings* Settings = UBSCameraSettings::Get();
		// One decision, from the press's time and the mouse's way. A press and a release within one frame never came
		// here as "held": then this frame's own counts say whether the mouse stood. A hold that ended because the
		// window lost the machine's attention (the engine let the button go, not the hand) selects nothing.
		const bool bLetGoByHand = bTestMouse || !FSlateApplication::IsInitialized() || FSlateApplication::Get().IsActive();
		const bool bClick = bLetGoByHand && (bPlateSeenHeld
			? (LeftMovedCounts <= Settings->ClickPixels && LeftLastHeldReal - LeftPressedReal <= Settings->ClickSeconds)
			: FrameCounts <= Settings->ClickPixels);
		AActor* Unit = Layer->GetPressedPlate();
		// After combat's and the people's own click handlers, which ran with the input: the plate is what was clicked,
		// not a body that stands behind it.
		if (bClick && Unit)
		{
			Interface->SetTarget(Unit);
		}
		if (Settings->bLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Camera: the left press that began on the name plate of %s was %s"), *GetNameSafe(Unit),
				bClick ? TEXT("a click: it is the target") : TEXT("a drag: the camera's, nothing is selected"));
		}
		Layer->ClearPressedPlate();
		bPlateSeenHeld = false;
	}
	else if (FPlatformTime::Seconds() - Layer->GetPressedPlateSeconds() > 1.0)
	{
		Layer->ClearPressedPlate();   // the game was never given that press
	}
}

void FBSPlayCamera::TickDoubleClick(ABSPlayerController& Controller, bool bLeftMouse, bool bRightMouse)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	UGameViewportClient* Client = Controller.GetWorld() ? Controller.GetWorld()->GetGameViewport() : nullptr;
	ULocalPlayer* Player = Controller.GetLocalPlayer();
	if (!Client || !Client->Viewport || !Player || !Controller.PlayerInput || !FSlateApplication::IsInitialized())
	{
		return;
	}
	if (bTookMouse)
	{
		if (!bLeftMouse && !bRightMouse)
		{
			GiveMouseBack(Controller);
		}
		return;
	}
	if (!Settings->bTakeMouseOnDoubleClick)
	{
		return;
	}
	bool bDoubleClick = false;
	if (bLeftMouse)
	{
		const FKeyState* State = Controller.PlayerInput->GetKeyState(EKeys::LeftMouseButton);
		bDoubleClick = bDoubleClick || (State && State->EventCounts[IE_DoubleClick].Num() > 0);
	}
	if (bRightMouse)
	{
		const FKeyState* State = Controller.PlayerInput->GetKeyState(EKeys::RightMouseButton);
		bDoubleClick = bDoubleClick || (State && State->EventCounts[IE_DoubleClick].Num() > 0);
	}
	if (!bDoubleClick || Client->Viewport->HasMouseCapture())
	{
		return;
	}
	const FVector2D At = FSlateApplication::Get().GetCursorPos();
	TakeMouse(Controller, FIntPoint(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y)), TEXT("this press came as a double click, for which the engine's viewport takes no mouse"));
}

void FBSPlayCamera::TickSteer(ABSPlayerController& Controller, ACharacter& Hero, IBSHeroPawn& Body, float Forward, float Right, float Turn, float DeltaTime)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const UWorld* World = Controller.GetWorld();
	const double NowGame = World ? World->GetTimeSeconds() : 0.0;
	const float CameraYaw = Controller.GetControlRotation().Yaw;
	Parts.Refresh(Hero);
	const UBSGlideComponent* Glide = Parts.Glide.Get();
	const UBSMountComponent* Mount = Parts.Mount.Get();
	float Facing = Body.GetFacingYaw();

	// The right button steers once its press is no click any more. Only looking (the left button, or no button) never
	// comes here: the facing below is the one he had.
	if (bRightHeld && !bSteering)
	{
		const double Held = (World ? World->GetRealTimeSeconds() : 0.0) - RightPressedReal;
		if (bLeftHeld || RightMovedCounts > Settings->ClickPixels || Held >= Settings->ClickSeconds)
		{
			bSteering = true;
			Trace.SteerBeganAfter = static_cast<float>(NowGame - RightPressedGame);
			Trace.SteerRate = SteerRateOf(Controller, Parts);
			if (Settings->bLog)
			{
				UE_LOG(LogBrokenSky, Display, TEXT("Camera: the right button steers, %.2f s after its press: his facing %.1f goes to the camera's %.1f at %.0f degrees a second"),
					Trace.SteerBeganAfter, Facing, FRotator::NormalizeAxis(CameraYaw), Trace.SteerRate);
			}
		}
	}

	if (bSteering)
	{
		// To the camera's heading at the body's own rate, then with it: a mount wheels, a wing banks, nobody snaps.
		const float Rate = SteerRateOf(Controller, Parts);
		Facing = Rate > 0.f ? FMath::FixedTurn(Facing, CameraYaw, Rate * DeltaTime) : CameraYaw;
	}
	else if (Turn != 0.f)
	{
		const float Step = FMath::Clamp(Turn, -1.f, 1.f) * Controller.KeyTurnRate * Body.GetTurnRateShare() * DeltaTime;
		Facing += Step;
		if (!bLeftHeld)
		{
			// The camera turns with the hero, so it keeps its place round him.
			FRotator Control = Controller.GetControlRotation();
			Control.Yaw += Step;
			Controller.SetControlRotation(Control);
		}
	}
	Body.SetFacingYaw(Facing);

	// The slow return: only after he has moved for a moment with no button held, never while one is down.
	const bool bMoving = Forward != 0.f || Right != 0.f || (Glide && Glide->IsGliding());
	FreeMovingSeconds = (bMoving && !bLeftHeld && !bRightHeld) ? FreeMovingSeconds + DeltaTime : 0.f;
	if (Controller.CameraFollowRate > 0.f && FreeMovingSeconds > Settings->FollowDelaySeconds)
	{
		const float Gathered = Settings->FollowEaseSeconds > 0.f
			? FMath::Clamp((FreeMovingSeconds - Settings->FollowDelaySeconds) / Settings->FollowEaseSeconds, 0.f, 1.f) : 1.f;
		FRotator Control = Controller.GetControlRotation();
		Control.Yaw = FMath::FixedTurn(Control.Yaw, Body.GetFacingYaw(), Controller.CameraFollowRate * Gathered * DeltaTime);
		Controller.SetControlRotation(Control);
	}

	// For the checks: how fast the body turned, how far it bent into the turn, when it reached the camera's heading.
	const float BodyYaw = Hero.GetActorRotation().Yaw;
	// The hero ticks after his controller: the step seen here was made in the last frame, with that frame's time.
	if (bHasLastYaw && LastDeltaTime > KINDA_SMALL_NUMBER)
	{
		Trace.PeakBodyRate = FMath::Max(Trace.PeakBodyRate, FMath::Abs(FRotator::NormalizeAxis(BodyYaw - LastBodyYaw)) / LastDeltaTime);
	}
	// The camera's arm, for the checks: how far its probe holds the camera in, and how fast it lets it out again
	// (the arm moves with the hero, after his controller: the step seen here was made with the last frame's time).
	if (const UBSCameraBoom* Boom = Parts.Boom.Get())
	{
		const float ArmPull = Boom->GetPull();
		Trace.ArmPeakPull = FMath::Max(Trace.ArmPeakPull, ArmPull);
		Trace.ArmPassedFrames += Boom->PassedNow() ? 1 : 0;
		if (bHasLastYaw && LastDeltaTime > KINDA_SMALL_NUMBER)
		{
			Trace.ArmPeakOutRate = FMath::Max(Trace.ArmPeakOutRate, (LastArmPull - ArmPull) / LastDeltaTime);
		}
		LastArmPull = ArmPull;
	}
	bHasLastYaw = true;
	LastBodyYaw = BodyYaw;
	LastDeltaTime = DeltaTime;
	float Bend = 0.f;
	if (Glide && Glide->IsGliding())
	{
		Bend = Glide->GetBankShare();
	}
	else if (Mount && Mount->HasMount())
	{
		const USkeletalMeshComponent* MountMesh = Mount->GetMountMesh();
		const IBSActionAnimator* Anim = MountMesh ? Cast<IBSActionAnimator>(MountMesh->GetAnimInstance()) : nullptr;
		Bend = Anim ? Anim->GetTurnBendShare() : 0.f;
	}
	else if (const IBSActionAnimator* Anim = Cast<IBSActionAnimator>(Hero.GetMesh()->GetAnimInstance()))
	{
		Bend = Anim->GetTurnBendShare();
	}
	Trace.PeakBend = FMath::Max(Trace.PeakBend, FMath::Abs(Bend));
	if (bSteering && Trace.SteerSeconds < 0.f && FMath::Abs(FRotator::NormalizeAxis(BodyYaw - CameraYaw)) <= 2.f)
	{
		Trace.SteerSeconds = static_cast<float>(NowGame - RightPressedGame);
		if (Settings->bLog)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Camera: his body is at the camera's heading %.2f s after the right press (it was %.0f degrees away)"), Trace.SteerSeconds, Trace.SteerFrom);
		}
	}
}
