#include "BSMouseWatch.h"
#include "BSCameraSettings.h"
#include "BSPlayCamera.h"
#include "BSPlayerKeys.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Misc/CoreDelegates.h"
#include "BrokenSky.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/IConsoleManager.h"
#include "Layout/WidgetPath.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

int32 FBSMouseWatch::DoubleClicksAsPresses = 0;
bool FBSMouseWatch::bInsideDoubleClick = false;
int32 FBSMouseWatch::MouseLetGo = 0;
FIntPoint FBSMouseWatch::HoldPressAt = FIntPoint::ZeroValue;
double FBSMouseWatch::HoldPressSeconds = -1000.0;
int32 FBSMouseWatch::CameraReleases = 0;
bool FBSMouseWatch::bProbe = false;

namespace
{
	TSharedPtr<FBSMouseWatch> TheWatch;

	// A console command of the game itself, not of the cheat manager: it is there in every build that has a console.
#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	FAutoConsoleCommand CameraLogCommand(TEXT("BSCameraLog"),
		TEXT("BSCameraLog 1: one log line for every press and release of a mouse button (\"Mouse: ...\" as Slate hands it over, \"Camera: ...\" as the game takes it). BSCameraLog 0: off."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const bool bOn = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
			GetMutableDefault<UBSCameraSettings>()->bLog = bOn;
			UE_LOG(LogBrokenSky, Display, TEXT("BSCameraLog %d: the mouse's log is %s"), bOn ? 1 : 0, bOn ? TEXT("on") : TEXT("off"));
		}));

	FAutoConsoleCommand CameraRemoteCommand(TEXT("BSCameraRemote"),
		TEXT("How a hold takes the mouse. BSCameraRemote -1: as Windows says (0 at the machine, the setting RemoteMouse in a remote desktop session). 0: the engine hides the pointer and pins it. 1: the pointer stays shown and moves. 2: the pointer is not pinned and the game hides it once a hold is a drag."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const int32 Mode = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), -1, 2) : -1;
			GetMutableDefault<UBSCameraSettings>()->ForceMouseMode = Mode;
			UE_LOG(LogBrokenSky, Display, TEXT("BSCameraRemote %d: from the next hold on"), Mode);
		}));

	FAutoConsoleCommand CameraProbeCommand(TEXT("BSCameraProbe"),
		TEXT("BSCameraProbe 1: one log line \"Probe: ...\" with what the game holds of the mouse at every press, release and double click, half a second into every hold and at the click's reach. BSCameraProbe 0: off."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			FBSMouseWatch::bProbe = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0;
			UE_LOG(LogBrokenSky, Display, TEXT("BSCameraProbe %d"), FBSMouseWatch::bProbe ? 1 : 0);
		}));
#endif

	/** The player's controller, if it has the player's keys (IBSPlayerKeys: the play camera). */
	APlayerController* PlayController()
	{
		const UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
		const UWorld* World = Client ? Client->GetWorld() : nullptr;
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Cast<IBSPlayerKeys>(Controller) ? Controller : nullptr;
	}

	IBSPlayerKeys* PlayKeys()
	{
		return Cast<IBSPlayerKeys>(PlayController());
	}

	const TCHAR* ButtonName(const FKey& Button)
	{
		return Button == EKeys::LeftMouseButton ? TEXT("LEFT") : (Button == EKeys::RightMouseButton ? TEXT("RIGHT")
			: (Button == EKeys::MiddleMouseButton ? TEXT("MIDDLE") : TEXT("ANOTHER")));
	}

	TSharedPtr<SViewport> GamePicture()
	{
		return (GEngine && GEngine->GameViewport) ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
	}
}

void FBSMouseWatch::Install()
{
	if (!TheWatch.IsValid() && FSlateApplication::IsInitialized())
	{
		TheWatch = MakeShared<FBSMouseWatch>();
		TheWatch->bWasActive = FSlateApplication::Get().IsActive();
		FSlateApplication::Get().RegisterInputPreProcessor(TheWatch);
		TheWatch->ActivationHandle = FSlateApplication::Get().OnApplicationActivationStateChanged().AddStatic(&FBSMouseWatch::OnActivation);
		TheWatch->FocusHandle = FSlateApplication::Get().OnFocusChanging().AddStatic(&FBSMouseWatch::OnFocusChanging);
		FCoreDelegates::OnEnginePreExit.AddStatic(&FBSMouseWatch::Remove);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("BSCameraLog")))
	{
		GetMutableDefault<UBSCameraSettings>()->bLog = true;
	}
}

void FBSMouseWatch::Remove()
{
	if (TheWatch.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(TheWatch);
		FSlateApplication::Get().OnApplicationActivationStateChanged().Remove(TheWatch->ActivationHandle);
		FSlateApplication::Get().OnFocusChanging().Remove(TheWatch->FocusHandle);
	}
	TheWatch.Reset();
}

bool FBSMouseWatch::GetHoldPress(FIntPoint& OutAt, double MaxAgeSeconds)
{
	OutAt = HoldPressAt;
	return FPlatformTime::Seconds() - HoldPressSeconds <= MaxAgeSeconds;
}

namespace
{
	/** The camera's own way of holding the mouse: while a button is down (the controller's input mode). Another
	 *  system that holds the mouse for good (a stills camera, a menu) is not the watch's to mend. */
	bool CaptureIsTheCameras()
	{
		UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
		return Client && Client->GetMouseCaptureMode() == EMouseCaptureMode::CaptureDuringMouseDown;
	}
}

void FBSMouseWatch::NoteRelease(const FKey& Button)
{
	CameraReleases += (Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton) ? 1 : 0;
}

void FBSMouseWatch::Probe(const TCHAR* Label)
{
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (!bProbe || !Client || !Client->Viewport || !FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const APlayerController* Controller = PlayController();
	const IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(Controller);
	const EMouseCaptureMode Capture = Client->GetMouseCaptureMode();
	const TSharedPtr<ICursor> Cursor = Slate.GetPlatformCursor();
	FString Down;
	for (const FKey& Key : Slate.GetPressedMouseButtons())
	{
		Down += (Down.IsEmpty() ? TEXT("") : TEXT("+")) + FString(ButtonName(Key));
	}
	const FVector2D At = Slate.GetCursorPos();
	UE_LOG(LogBrokenSky, Display, TEXT("Probe: %s: mouse mode %d; capture mode %s; hide during capture %s; the mouse is held by %s; high precision %s; the game %s the pointer; the pointer's shape is %s; the pointer at %.0f %.0f; the camera: left %d right %d took_mouse %d steering %d; buttons down: %s; the window is %s"),
		Label, FBSPlayCamera::MouseMode(),
		Capture == EMouseCaptureMode::CaptureDuringMouseDown ? TEXT("CaptureDuringMouseDown") : (Capture == EMouseCaptureMode::NoCapture ? TEXT("NoCapture")
			: (Capture == EMouseCaptureMode::CaptureDuringRightMouseDown ? TEXT("CaptureDuringRightMouseDown") : TEXT("CapturePermanently (one of the two)"))),
		Client->HideCursorDuringCapture() ? TEXT("yes") : TEXT("no"), *WhoHoldsTheMouse(Slate), Slate.IsUsingHighPrecisionMouseMovment() ? TEXT("yes") : TEXT("no"),
		(Controller && Controller->ShouldShowMouseCursor()) ? TEXT("shows") : TEXT("hides"),
		(Cursor.IsValid() && Cursor->GetType() == EMouseCursor::None) ? TEXT("None (hidden)") : TEXT("a shown one"), At.X, At.Y,
		(Keys && Keys->GetPlayCamera().IsLeftHeld()) ? 1 : 0, (Keys && Keys->GetPlayCamera().IsRightHeld()) ? 1 : 0,
		(Keys && Keys->GetPlayCamera().TookMouse()) ? 1 : 0, (Keys && Keys->GetPlayCamera().IsSteering()) ? 1 : 0,
		Down.IsEmpty() ? TEXT("none") : *Down, Slate.IsActive() ? TEXT("the active one") : TEXT("NOT the active one"));
}

void FBSMouseWatch::QueueProbe(const FString& Label)
{
	if (!bProbe)
	{
		return;
	}
	if (QueuedProbeTicks > 0)
	{
		Probe(*(QueuedProbe + TEXT(" (at the next event)")));
	}
	QueuedProbe = Label;
	QueuedProbeTicks = 2;
}

FString FBSMouseWatch::WhatIsUnder(FSlateApplication& Slate, const FVector2f& Absolute, int32 UserIndex, bool& bOutOverPicture, bool& bOutText)
{
	bOutOverPicture = false;
	bOutText = false;
	const FWidgetPath Path = Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false, UserIndex);
	if (!Path.IsValid() || Path.Widgets.Num() == 0)
	{
		return TEXT("nothing of the game");
	}
	const TSharedPtr<SViewport> Picture = GamePicture();
	for (int32 At = 0; At < Path.Widgets.Num(); ++At)
	{
		const TSharedRef<SWidget>& Widget = Path.Widgets[At].Widget;
		bOutOverPicture = bOutOverPicture || (Picture.IsValid() && &Widget.Get() == static_cast<const SWidget*>(Picture.Get()));
		bOutText = bOutText || Widget->GetTypeAsString().Contains(TEXT("EditableText"));
	}
	return Path.Widgets.Last().Widget->GetTypeAsString();
}

FString FBSMouseWatch::WhoHoldsTheMouse(FSlateApplication& Slate)
{
	const TSharedPtr<FSlateUser> User = Slate.GetCursorUser();
	const TSharedPtr<SWidget> Captor = User.IsValid() ? User->GetCursorCaptor() : nullptr;
	if (!Captor.IsValid())
	{
		return TEXT("nobody");
	}
	return Captor.Get() == static_cast<const SWidget*>(GamePicture().Get()) ? FString(TEXT("the game's picture")) : Captor->GetTypeAsString();
}

void FBSMouseWatch::LogButton(FSlateApplication& Slate, const FPointerEvent& MouseEvent, const TCHAR* What, const TCHAR* Note) const
{
	if (!UBSCameraSettings::Get()->bLog)
	{
		return;
	}
	bool bOverPicture = false;
	bool bText = false;
	const FVector2f At(MouseEvent.GetScreenSpacePosition());
	const FString Under = WhatIsUnder(Slate, At, MouseEvent.GetUserIndex(), bOverPicture, bText);
	FString Down;
	for (const FKey& Key : Slate.GetPressedMouseButtons())
	{
		Down += (Down.IsEmpty() ? TEXT("") : TEXT("+")) + FString(ButtonName(Key));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Mouse: %s %s at %.0f %.0f of the screen, on %s (%s); the window is %s; the mouse is held by %s; buttons down: %s%s"),
		ButtonName(MouseEvent.GetEffectingButton()), What, At.X, At.Y, *Under, bOverPicture ? TEXT("over the game's picture") : TEXT("NOT over the game's picture"),
		Slate.IsActive() ? TEXT("the active one") : TEXT("NOT the active one"), *WhoHoldsTheMouse(Slate), Down.IsEmpty() ? TEXT("none") : *Down, Note);
}

bool FBSMouseWatch::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	// The first of the camera's two buttons to go down begins a hold: its own place on the screen is kept.
	const FKey Button = MouseEvent.GetEffectingButton();
	const FKey Other = Button == EKeys::LeftMouseButton ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
	if ((Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton) && !SlateApp.GetPressedMouseButtons().Contains(Other))
	{
		const FVector2f At(MouseEvent.GetScreenSpacePosition());
		HoldPressAt = FIntPoint(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y));
		HoldPressSeconds = FPlatformTime::Seconds();
	}
	if (SlateApp.GetPressedMouseButtons().Num() == 0)
	{
		ProbePressSeconds = FPlatformTime::Seconds();
		bHalfSecondProbed = false;
	}
	LogButton(SlateApp, MouseEvent, TEXT("press"), bInsideDoubleClick ? TEXT(" (the double click, handed on as a press)") : TEXT(""));
	QueueProbe(FString::Printf(TEXT("two frames after the %s press%s"), ButtonName(Button), bInsideDoubleClick ? TEXT(" that came as a double click and was handed on as a press") : TEXT("")));
	return false;
}

bool FBSMouseWatch::HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	NoteRelease(MouseEvent.GetEffectingButton());
	LogButton(SlateApp, MouseEvent, TEXT("release"), TEXT(""));
	QueueProbe(FString::Printf(TEXT("two frames after the %s release"), ButtonName(MouseEvent.GetEffectingButton())));
	return false;
}

bool FBSMouseWatch::HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const FKey Button = MouseEvent.GetEffectingButton();
	bool bOverPicture = false;
	bool bText = false;
	WhatIsUnder(SlateApp, FVector2f(MouseEvent.GetScreenSpacePosition()), MouseEvent.GetUserIndex(), bOverPicture, bText);
	// The camera's own two buttons only.
	const bool bButton = Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton;
	if (!Settings->bDoubleClickIsAPress || bInsideDoubleClick || !bButton || !bOverPicture || bText)
	{
		LogButton(SlateApp, MouseEvent, TEXT("DOUBLE CLICK (Windows: a second press within half a second at the same place)"),
			!Settings->bDoubleClickIsAPress ? TEXT("; left as a double click (bDoubleClickIsAPress is off): the engine's viewport takes no mouse for it")
			: (!bButton ? TEXT("; left as a double click: this button is not the camera's")
			: (bText ? TEXT("; left as a double click: a text field is under the pointer") : TEXT("; left as a double click: not over the game's picture"))));
		if (!bInsideDoubleClick)
		{
			if (SlateApp.GetPressedMouseButtons().Num() == 0)
			{
				ProbePressSeconds = FPlatformTime::Seconds();
				bHalfSecondProbed = false;
			}
			QueueProbe(FString::Printf(TEXT("two frames after the %s double click, left as a double click"), ButtonName(Button)));
		}
		return false;
	}
	LogButton(SlateApp, MouseEvent, TEXT("DOUBLE CLICK (Windows: a second press within half a second at the same place)"), TEXT("; handed on as a press"));
	++DoubleClicksAsPresses;
	// Slate has already told Windows which window holds the mouse and noted the button as down; without a window the
	// press's own entry leaves both as they are.
	TGuardValue<bool> Inside(bInsideDoubleClick, true);
	SlateApp.ProcessMouseButtonDownEvent(nullptr, MouseEvent);
	return true;
}

void FBSMouseWatch::ForgetHold(const TCHAR* Why, bool bViewportToo)
{
	UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
	FSceneViewport* Picture = Client ? Client->GetGameViewport() : nullptr;
	if (!Picture || !FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	IBSPlayerKeys* Controller = PlayKeys();
	const bool bCamerasHold = Controller && (Controller->GetPlayCamera().IsLeftHeld() || Controller->GetPlayCamera().IsRightHeld() || Controller->GetPlayCamera().TookMouse());
	const bool bCamerasCapture = CaptureIsTheCameras();
	if (!bCamerasCapture && !bCamerasHold)
	{
		return;   // another system holds the mouse its own way, and no hold of the camera's is on: not the watch's
	}
	// The viewport's own "a hold is over": it shows the pointer again, no longer pins it, will not take the mouse by
	// itself when the window is active again, and lets every key go. Only while the capture is the camera's kind: if
	// another system changed it in mid-hold, the viewport is that system's now.
	if (bViewportToo && bCamerasCapture)
	{
		Picture->OnFocusLost(FFocusEvent(EFocusCause::WindowActivate, Slate.GetUserIndexForKeyboard()));
	}
	// And the play camera's own hold, at once (its controller may not tick now): the pointer is shown again where
	// it is, nothing is warped, nothing is steered, no name plate waits, and a fresh press is needed.
	if (Controller)
	{
		Controller->CancelCameraHold();
	}
	// The picture's own grab of the mouse and the engine's high precision go now, not at a later tick: with no
	// button down (Slate has just forgotten them: the window lost the machine's attention) nothing will release them.
	const bool bLetGo = bCamerasCapture && Slate.GetPressedMouseButtons().Num() == 0 && WhoHoldsTheMouse(Slate) == TEXT("the game's picture");
	if (bLetGo)
	{
		Slate.ResetToDefaultPointerInputSettings();
	}
	if (TheWatch.IsValid())
	{
		TheWatch->bHoldHadCapture = false;
		TheWatch->CaptureLostTicks = 0;
		TheWatch->NoCaptureTicks = 0;
	}
	if (UBSCameraSettings::Get()->bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Mouse: %s: the hold is forgotten (the pointer is shown where it is, a fresh press is needed%s%s)"), Why,
			(bViewportToo && bCamerasCapture) ? TEXT("; the picture lets the keys go") : TEXT(""), bLetGo ? TEXT("; the picture lets the mouse go") : TEXT(""));
	}
}

void FBSMouseWatch::OnActivation(bool bActive)
{
	if (!TheWatch.IsValid() || TheWatch->bWasActive == bActive || !FSlateApplication::IsInitialized() || !GamePicture().IsValid())
	{
		return;
	}
	TheWatch->bWasActive = bActive;
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	if (Settings->bLog)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Mouse: the game's window is %s; the mouse is held by %s"),
			bActive ? TEXT("the active one again") : TEXT("no longer the active one (Alt+Tab, another program's window)"), *WhoHoldsTheMouse(FSlateApplication::Get()));
	}
	if (!bActive && Settings->bForgetMouseWhenAway)
	{
		ForgetHold(TEXT("the window is no longer the active one"));
	}
	Probe(bActive ? TEXT("the window is the active one again") : TEXT("the window is no longer the active one, the hold forgotten"));
}

void FBSMouseWatch::OnFocusChanging(const FFocusEvent& Event, const FWeakWidgetPath& OldPath, const TSharedPtr<SWidget>& Old, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& New)
{
	// The picture loses the keyboard to another widget (the chat's line) while a hold of the camera's is on: the
	// engine lets every button go right after this (FSceneViewport::OnFocusLost), so the hold ends here. The camera
	// forgets it now, before its next tick could take the buttons' going up for a release from the hand.
	const TSharedPtr<SViewport> Picture = GamePicture();
	if (!TheWatch.IsValid() || !Picture.IsValid() || !FSlateApplication::IsInitialized() || !UBSCameraSettings::Get()->bForgetMouseWhenAway
		|| Old.Get() != static_cast<const SWidget*>(Picture.Get()) || New.Get() == Old.Get() || Event.GetUser() != FSlateApplication::Get().GetUserIndexForKeyboard())
	{
		return;
	}
	const IBSPlayerKeys* Controller = PlayKeys();
	if (Controller && (Controller->GetPlayCamera().IsLeftHeld() || Controller->GetPlayCamera().IsRightHeld() || Controller->GetPlayCamera().TookMouse()))
	{
		ForgetHold(TEXT("the picture lost the keyboard in mid-hold"), false);
	}
}

void FBSMouseWatch::Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	const TSharedPtr<SViewport> Picture = GamePicture();
	if (!Picture.IsValid())
	{
		return;
	}
	const bool bActive = SlateApp.IsActive();
	if (bActive != bWasActive)
	{
		OnActivation(bActive);   // the application's own event says it first; this is the net under it
	}
	const bool bPictureHolds = WhoHoldsTheMouse(SlateApp) == TEXT("the game's picture");
	// A hold of the camera's that had the mouse and has lost it, or whose capture another system has changed, while
	// Slate still has its button down (so it is no release): after three ticks of that the hold is forgotten.
	const IBSPlayerKeys* Controller = PlayKeys();
	const bool bCamerasHold = Controller && !Controller->GetPlayCamera().bTestMouse && (Controller->GetPlayCamera().IsLeftHeld() || Controller->GetPlayCamera().IsRightHeld());
	const bool bButtonDown = SlateApp.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton) || SlateApp.GetPressedMouseButtons().Contains(EKeys::RightMouseButton);
	bHoldHadCapture = bCamerasHold && (bHoldHadCapture || (bPictureHolds && CaptureIsTheCameras()));
	CaptureLostTicks = (bActive && bHoldHadCapture && bButtonDown && (!bPictureHolds || !CaptureIsTheCameras())) ? CaptureLostTicks + 1 : 0;
	// And a hold of the camera's that has no mouse at all, whatever went before: the picture lost it before the watch
	// had once seen it there (in the press's own frame), or Slate forgot the buttons with it. In this game a press
	// that reaches the camera has the picture holding the mouse from the press event on (the engine's viewport takes
	// it there, the window being the active one), so three ticks without it are a hold that will never see its
	// release: forgotten the same way.
	NoCaptureTicks = (bActive && bCamerasHold && CaptureIsTheCameras() && !bPictureHolds) ? NoCaptureTicks + 1 : 0;
	if (Settings->bForgetMouseWhenAway && (CaptureLostTicks >= 3 || NoCaptureTicks >= 3))
	{
		ForgetHold(bPictureHolds ? TEXT("another system changed how the mouse is captured in mid-hold") : TEXT("the picture lost the mouse in mid-hold"));
	}
	if (bProbe)
	{
		if (QueuedProbeTicks > 0 && --QueuedProbeTicks == 0)
		{
			Probe(*QueuedProbe);
		}
		if (!bHalfSecondProbed && SlateApp.GetPressedMouseButtons().Num() > 0 && FPlatformTime::Seconds() - ProbePressSeconds > 0.5)
		{
			bHalfSecondProbed = true;
			Probe(TEXT("half a second into the hold"));
		}
	}
	// The net: in this game the picture holds the mouse only while a button is down.
	HeldWithNoButton = (bActive && bPictureHolds && CaptureIsTheCameras() && SlateApp.GetPressedMouseButtons().Num() == 0) ? HeldWithNoButton + DeltaTime : 0.f;
	if (Settings->bForgetMouseWhenAway && HeldWithNoButton > 0.33f)
	{
		HeldWithNoButton = 0.f;
		++MouseLetGo;
		SlateApp.ResetToDefaultPointerInputSettings();
		ForgetHold(TEXT("the picture held the mouse with no button down"));
	}
}
