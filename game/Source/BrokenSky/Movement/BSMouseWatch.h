#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"
#include "InputCoreTypes.h"

class FWeakWidgetPath;
class FWidgetPath;
class SWidget;
struct FFocusEvent;

/**
 * The play camera's watch on the real mouse (decision D029, the second step, 21 Nov 2026). It sits before Slate's own
 * routing (an input preprocessor: it sees every button of the mouse first) and does three things, all of them for a
 * real hand, none of them for a test's mouse (BSCameraCheats goes in below Slate):
 *
 *   A double click is a press. Windows hands a press that follows another within half a second at the same place as
 *   WM_LBUTTONDBLCLK / WM_RBUTTONDBLCLK, and Slate routes that to the widgets as a different event, for which the
 *   engine's viewport gives the game the button but takes no mouse (FSceneViewport::OnMouseButtonDoubleClick): the
 *   pointer stays shown and free, and the stroke turns nothing. The pointer comes back to where a stroke began, so
 *   EVERY quick second stroke is such a press. Over the game's picture the watch hands the event back to Slate as a
 *   plain press (FSlateApplication::ProcessMouseButtonDownEvent), so the second stroke goes exactly the way of the
 *   first: the windows of the interface answer it as a press, a name plate keeps it, and the viewport takes the
 *   mouse, hides the pointer and puts it back. A text field under the pointer keeps its double click (it selects a
 *   word). UBSCameraSettings::bDoubleClickIsAPress.
 *
 *   The game's window loses the machine's attention during a hold (Alt+Tab, a window of another program). The engine
 *   lets every key go (the camera stops), but its viewport remembers "the pointer is hidden for a hold" and "take the
 *   mouse again when the window is active again": back in the game by Alt+Tab the pointer would be gone, pinned to
 *   the picture's middle, until the next click. The watch tells the viewport that the hold is over
 *   (FSceneViewport::OnFocusLost), and, as a net under everything, lets the mouse go whenever the picture holds it
 *   with no button down for longer than a third of a second. UBSCameraSettings::bForgetMouseWhenAway.
 *
 *   The same for every other way a hold can lose its mouse, each handled where it happens and not at the next tick:
 *   the application's own activation event (so a loss shorter than a frame is not missed), the picture losing the
 *   keyboard's focus to another widget, the picture losing the mouse or the capture mode changing while a button of
 *   the camera's is down. Each time the camera's hold is cancelled (FBSPlayCamera::CancelHold): the pointer is shown
 *   where it is, nothing is warped, and a fresh press is needed.
 *
 *   The log (UBSCameraSettings::bLog; the console command BSCameraLog 1, or -BSCameraLog on the command line): one
 *   line for every press, release and double click as Slate hands them over ("Mouse: ..."), before anybody has
 *   answered, with what is under the pointer, who holds the mouse and whether the window is the active one; the play
 *   camera adds what the game made of it ("Camera: ...").
 */
class BROKENSKY_API FBSMouseWatch : public IInputProcessor
{
public:
	/** Once, when play begins (it stays for the life of the program and asks each time whether a game is on). */
	static void Install();

	/** Double clicks handed on as presses since the program began (for the checks). */
	static int32 GetDoubleClicksAsPresses() { return DoubleClicksAsPresses; }
	/** True while a press goes through Slate that is the second one of a double click. A widget gets it in
	 *  OnMouseButtonDown, never in OnMouseButtonDoubleClick, so this is how it can tell. */
	static bool IsDoubleClick() { return bInsideDoubleClick; }
	/** Times the watch let the mouse go because the picture held it with no button down. */
	static int32 GetMouseLetGo() { return MouseLetGo; }

	/** Where on the screen the first button of the hold now on went down, by the press event itself (the pointer may
	 *  have moved by the time the controller ticks). False if no such press came within MaxAgeSeconds. */
	static bool GetHoldPress(FIntPoint& OutAt, double MaxAgeSeconds);

	/** When the engine ends: the watch leaves Slate. */
	static void Remove();

	/** A mouse button's release as it comes from the hand (Slate was given it by Windows): the watch's own handler
	 *  says it here, and so does a test's mouse, which goes in below Slate (BSCameraCheats). Buttons that the engine
	 *  lets go by itself (a lost focus) make no such event. */
	static void NoteRelease(const FKey& Button);
	/** Releases of the camera's own two buttons from the hand since the program began. */
	static int32 GetCameraReleases() { return CameraReleases; }

	/** The console command BSCameraProbe 1: one line "Probe: ..." with what the game holds of the mouse (the mouse
	 *  mode, the viewport's capture mode and hide flag, who holds the mouse, high precision, the pointer's
	 *  visibility), two frames after every press, release and double click of any button, half a second into every
	 *  hold, when a hold goes beyond the click's reach, and when the window loses or gets the machine's attention. */
	static bool bProbe;
	static void Probe(const TCHAR* Label);

	/** The type of the widget on top under this point of the screen, and whether the game's picture is under it. */
	static FString WhatIsUnder(FSlateApplication& Slate, const FVector2f& Absolute, int32 UserIndex, bool& bOutOverPicture, bool& bOutText);

	/** Who holds the mouse (Slate's captor of the cursor), in a word: "nobody", "the game's picture" or the widget's type. */
	static FString WhoHoldsTheMouse(FSlateApplication& Slate);

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("BSMouseWatch"); }
	/** The viewport and the camera forget a hold that will never see its release. bViewportToo false: the engine
	 *  tells its viewport itself (a focus change). Public for a window that wants the pointer as it opens (the admin
	 *  panel, D043), as the chat's focus does. */
	static void ForgetHold(const TCHAR* Why, bool bViewportToo = true);

private:
	void LogButton(FSlateApplication& Slate, const FPointerEvent& MouseEvent, const TCHAR* What, const TCHAR* Note) const;
	static void OnActivation(bool bActive);
	static void OnFocusChanging(const FFocusEvent& Event, const FWeakWidgetPath& OldPath, const TSharedPtr<SWidget>& Old, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& New);
	void QueueProbe(const FString& Label);

	static int32 DoubleClicksAsPresses;
	static int32 MouseLetGo;
	static FIntPoint HoldPressAt;
	static double HoldPressSeconds;
	static int32 CameraReleases;

	static bool bInsideDoubleClick;
	bool bWasActive = true;
	/** Seconds the picture has held the mouse with no button down. */
	float HeldWithNoButton = 0.f;
	/** The camera's hold now on had the picture holding the mouse; and for how many ticks it has lost it since. */
	bool bHoldHadCapture = false;
	int32 CaptureLostTicks = 0;
	/** For how many ticks a hold of the camera's has had no mouse at all (the picture does not hold it). */
	int32 NoCaptureTicks = 0;
	FDelegateHandle ActivationHandle;
	FDelegateHandle FocusHandle;
	FString QueuedProbe;
	int32 QueuedProbeTicks = 0;
	double ProbePressSeconds = 0.0;
	bool bHalfSecondProbed = true;
};
