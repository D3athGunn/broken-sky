#pragma once

#include "CoreMinimal.h"

class ABSPlayerController;
class ACharacter;
class AActor;
class IBSHeroPawn;
class UBSCameraBoom;
class UBSGlideComponent;
class UBSMountComponent;
class UBSSwimComponent;

/** The parts of the hero the play camera reads every frame (his glide, mount, swim and camera arm), found once for each hero. */
struct FBSPlayCameraParts
{
	TWeakObjectPtr<const AActor> Of;
	TWeakObjectPtr<const UBSGlideComponent> Glide;
	TWeakObjectPtr<const UBSMountComponent> Mount;
	TWeakObjectPtr<const UBSSwimComponent> Swim;
	TWeakObjectPtr<const UBSCameraBoom> Boom;

	/** Find them on Hero, unless they were found on him already. */
	void Refresh(const AActor& Hero);
};

/**
 * What the mouse does to the play camera and to the hero (decision D029, 21 Nov 2026): the classic scheme.
 *
 *   A click             a press let go within ClickSeconds, the mouse no further than ClickPixels counts away. It
 *                       turns nothing: the first ClickPixels counts of any hold do not move the camera.
 *   Left button held    the mouse orbits the camera round the hero, in yaw and pitch. He keeps his facing, and the
 *                       keys go on moving him by HIS facing. Released, the camera stays where it was put. A press that
 *                       began on a name plate orbits too; let go while it is still a click, it selects the plate's unit.
 *   Right button held   the same orbit, and the hero turns with it: from the moment the press can no longer be a
 *                       click (UBSCameraSettings::ClickSeconds / ClickPixels, or the left button held too)
 *                       his facing comes to the camera's heading at his body's rate (on foot FootSteerRate, on a mount
 *                       and afloat a multiple of the rate by the keys, in a glide the wing's own) and then follows it.
 *                       Released, he keeps the facing he has.
 *   No button           nothing turns by the mouse. A hero who has moved for FollowDelaySeconds gets the camera back
 *                       behind him, slowly (ABSPlayerController::CameraFollowRate; bFollowWhenMoving off: never).
 *
 * A member of ABSPlayerController, called from its PlayerTick: nothing here runs for AI players, and whoever sets the
 * control rotation itself (BSLook, BSCombatWatch, the tour, the title's stage) is not asked. The numbers are in
 * UBSCameraSettings. The tests' mouse (BSCameraCheats) goes in at the game's viewport client, where the engine's
 * own viewport hands real buttons and mouse movement to the game.
 *
 * THE REAL MOUSE, which no test drives (what each step relies on; FBSMouseWatch guards and logs it):
 *   The press        WM_LBUTTONDOWN / WM_RBUTTONDOWN to the game's window, Slate's router, the widgets under the
 *                    pointer, then the engine's viewport (FSceneViewport::OnMouseButtonDown): it gives the game the
 *                    button, and, the window being the active one, takes the mouse (SetCapture), hides the pointer
 *                    and asks for raw movement (WM_INPUT). All of it is the engine's, switched on by the controller's
 *                    input mode (hide the pointer during capture; capture while a button is down).
 *   The drag         WM_INPUT, relative counts; the viewport puts the hidden pointer back where it was pressed at
 *                    every move (SetCursorPos), so a drag cannot leave the window, and gives the game the counts.
 *   The release      WM_LBUTTONUP / WM_RBUTTONUP (Windows sends it to the window that holds the mouse, wherever the
 *                    pointer is): the last button up lets the mouse go and shows the pointer where it was pressed.
 *   A second stroke  WM_LBUTTONDBLCLK instead of a press (within half a second, within four pixels: always, because
 *                    the pointer came back): FBSMouseWatch hands it on as a press. If that is switched off, or
 *                    something else hands the game a double click, TickDoubleClick takes the mouse itself.
 *   Alt+Tab          WM_ACTIVATE / WM_ACTIVATEAPP: the engine lets every key and button go (the hold ends, the
 *                    camera stays) and Slate lets the mouse go; FBSMouseWatch makes the viewport forget the hold.
 *   A REMOTE DESKTOP the mouse arrives as absolute positions (WM_INPUT with MOUSE_MOVE_ABSOLUTE) and the engine makes
 *                    movement from their differences; the viewport's pinning of the hidden pointer breaks that sum.
 *                    So there the pointer is not pinned (TickRemote; UBSCameraSettings::RemoteMouse).
 *   A window opens   during a hold the picture holds the mouse, so the new window gets nothing of this drag; if it
 *                    takes the keyboard (the chat's line) the viewport loses the focus and the engine lets the
 *                    buttons go: the drag ends there, the pointer is shown, the next press begins a new one.
 */
struct BROKENSKY_API FBSPlayCamera
{
	/** When play begins: the return's rate from the settings into the controller's own number. */
	void Begin(ABSPlayerController& Controller);

	/** Every frame, first: while a button is held the mouse turns the camera, whatever becomes of the hero.
	 *  The two buttons come as the engine has them and go back as the camera has them: after a hold that was
	 *  cancelled (CancelHold) both read false until both have been up once, so that a fresh press is needed. */
	void TickLook(ABSPlayerController& Controller, bool& bLeftMouse, bool& bRightMouse, float DeltaTime);

	/** Every frame, after the keys were read (each -1 to 1): the hero's facing, by the right button or else by the
	 *  turn keys, and the camera's slow return behind a hero who moves. */
	void TickSteer(ABSPlayerController& Controller, ACharacter& Hero, IBSHeroPawn& Body, float Forward, float Right, float Turn, float DeltaTime);

	/** True while the game itself holds the mouse: for a press that came as a double click (TickDoubleClick), or for
	 *  a drag in a remote desktop session (TickRemote). */
	bool TookMouse() const { return bTookMouse; }

	/** How a hold takes the mouse now (UBSCameraSettings::RemoteMouse says what 0, 1 and 2 are): 0 with a mouse at
	 *  the machine, the setting in a remote desktop session, or what ForceMouseMode says. */
	static int32 MouseMode();

	/** The rule of MouseMode, by itself (for the checks): what is forced (-1: nothing), the setting for a remote
	 *  session, whether the session is remote, whether the build is a Shipping one. A Shipping build has no remote
	 *  simulation of the mouse's movement, so in a remote session it never gets mode 2, forced or not. */
	static int32 ResolveMouseMode(int32 Forced, int32 RemoteSetting, bool bRemote, bool bShipping);

	/** The hold is over without a release from the hand (the window lost the machine's attention, the picture lost
	 *  the keyboard or the mouse): the pointer is shown again WHERE IT IS (it may be another program's by now),
	 *  nothing is warped, nothing steers, no name plate waits, the buttons count as up, and a fresh press is needed. */
	void CancelHold(ABSPlayerController& Controller);

	/** Set by the tests' mouse: nothing here touches the machine's real pointer. */
	bool bTestMouse = false;

	bool IsSteering() const { return bSteering; }
	/** Counts the mouse has gone since the first button of the hold now on went down (the click's reach is measured in it). */
	float GetHoldMovedCounts() const { return HoldMovedCounts; }
	bool IsLeftHeld() const { return bLeftHeld; }
	bool IsRightHeld() const { return bRightHeld; }

	/** Degrees a second his facing comes to the camera's heading under the right button now. 0: at once. */
	static float SteerRateOf(const ABSPlayerController& Controller, const FBSPlayCameraParts& Hero);

	/** The hero's parts as TickSteer found them last. */
	FBSPlayCameraParts Parts;

	// ------------------------------------------------------------------------------------------ for the tests

	/** Degrees the camera turns for one count of the mouse (the engine's axis sensitivity times MouseTurnRate). */
	static float DegreesACount(const ABSPlayerController& Controller);

	/** A test's drag (BSCamDrag): the mouse goes on until it has turned the camera by these degrees (yaw, pitch), as a
	 *  hand does, over the seconds given; it gives up after twice the counts that should have done it. */
	void BeginTestDrag(const ABSPlayerController& Controller, const FVector2f& Degrees, float Seconds);

	/** A test's drag by so many counts of the mouse, whatever they turn (BSCamDragPixels). */
	void BeginTestDragCounts(const FVector2f& Counts, float Seconds);

	/** What happened since the last BSCamMark, for the checks. */
	struct FTrace
	{
		/** The fastest the body turned, degrees a second. */
		float PeakBodyRate = 0.f;
		/** The most the body bent or leaned into a turn, 0 to 1: the mount's bend, the wing's bank, the runner's lean. */
		float PeakBend = 0.f;
		/** Game seconds from the last right press until the body was within 2 degrees of the camera's heading; below 0: not yet. */
		float SteerSeconds = -1.f;
		/** How far the body was from the camera's heading at that press, degrees. */
		float SteerFrom = 0.f;
		/** Game seconds from that press until steering began. */
		float SteerBeganAfter = -1.f;
		/** The rate that press was steered at (SteerRateOf when it began). */
		float SteerRate = 0.f;
		/** Mouse counts the game was given while a button was held, and while none was. */
		float CountsHeld = 0.f;
		float CountsFree = 0.f;
		/** The most the mouse turned the camera's yaw in one frame, degrees. */
		float PeakFrameTurn = 0.f;
		/** Holds that were cancelled (CancelHold) while a button was held or the game held the mouse. */
		int32 HoldsCancelled = 0;
		/** Times the pointer was put back where a hold began (for a test's press: would have been). */
		int32 PointerReturns = 0;
		/** The camera's arm (UBSCameraBoom): the most its probe pulled the camera in, centimetres; the fastest it let
		 *  it out again, centimetres a second; the frames in which the probe went through something. */
		float ArmPeakPull = 0.f;
		float ArmPeakOutRate = 0.f;
		int32 ArmPassedFrames = 0;
	};
	FTrace Trace;
	void ResetTrace() { Trace = FTrace(); bHasLastYaw = false; }

private:
	/** This frame's share of a test's drag, given to the game where the engine's viewport gives it real movement. */
	void TickTestDrag(ABSPlayerController& Controller, float DeltaTime);

	struct FTestDrag
	{
		bool bActive = false;
		/** By counts (true), or until the camera has turned by Degrees (false). */
		bool bByCounts = false;
		FVector2f Degrees = FVector2f::ZeroVector;
		FVector2f TurnedAtStart = FVector2f::ZeroVector;
		FVector2f CountsLeft = FVector2f::ZeroVector;
		float CountsBudget = 0.f;
		float SecondsLeft = 0.f;
		int32 SettleFrames = 0;
	};
	FTestDrag TestDrag;

	/** Degrees the mouse has turned the camera since play began: yaw, pitch. */
	FVector2f MouseTurned = FVector2f::ZeroVector;

	/**
	 * The second press of a double click. Windows hands a press that follows another within half a second at the same
	 * place as a double click, and the engine's viewport gives the game that button but does not take the mouse for it
	 * (FSceneViewport::OnMouseButtonDoubleClick): the stroke would turn nothing and the pointer would wander. It happens
	 * on a quick second stroke, because the pointer comes back to where the first one began. So the game takes the
	 * mouse itself for such a press, hides the pointer, and puts it back when the buttons are up.
	 */
	void TickDoubleClick(ABSPlayerController& Controller, bool bLeftMouse, bool bRightMouse);

	/** A left press that began on a name plate (SBSWorldLayer keeps which): a click selects its unit, a drag is the camera's. */
	void TickPlate(ABSPlayerController& Controller, bool bLeftMouse, float FrameCounts);

	/** The left press: when it began and when it was last seen held (real seconds), and how far the mouse went. */
	double LeftPressedReal = 0.0;
	double LeftLastHeldReal = 0.0;
	float LeftMovedCounts = 0.f;
	bool bPlateSeenHeld = false;

	/** A remote desktop session (MouseMode 1 and 2): the engine's viewport must not pin the pointer, and in mode 2
	 *  the game hides it itself once a hold is a drag. */
	void TickRemote(ABSPlayerController& Controller, bool bLeftMouse, bool bRightMouse);
	/** The game takes the mouse itself: the pointer is hidden and the engine is asked for the mouse's own movement. */
	void TakeMouse(ABSPlayerController& Controller, const FIntPoint& At, const TCHAR* Why);
	void GiveMouseBack(ABSPlayerController& Controller);

	bool bTookMouse = false;
	bool bPointerWasShown = true;
	FIntPoint PointerAt = FIntPoint::ZeroValue;
	/** FBSMouseWatch::GetCameraReleases() when a button was last seen held. */
	int32 ReleasesSeenHeld = 0;
	/** Where the pointer was when the first button of this hold went down. */
	FIntPoint HoldPointerAt = FIntPoint::ZeroValue;
	int32 LastMouseMode = -2;
	/** The mode this hold began with: it keeps it to its release. */
	int32 HoldMouseMode = 0;
	double HoldBeganReal = 0.0;
	/** True while this camera has switched the viewport's "hide the pointer during a hold" off (modes 1 and 2). */
	bool bHideSwitchedOff = false;

	/** For the log (UBSCameraSettings::bLog): one button's hold as the game saw it. 0 the left button, 1 the right. */
	struct FHold
	{
		double PressedReal = 0.0;
		float Counts = 0.f;
		/** Sideways, frame by frame: in how many frames the mouse went right, left, or stood, and how far each way.
		 *  An even drag to the right is all "right"; a mouse whose movement is summed wrongly (a pinned pointer in a
		 *  remote desktop session) goes right, stands and goes left in turn. */
		int32 FramesRight = 0;
		int32 FramesLeft = 0;
		int32 FramesStill = 0;
		float CountsRight = 0.f;
		float CountsLeft = 0.f;
		FVector2f TurnedAtPress = FVector2f::ZeroVector;
		FVector2f PointerAtPress = FVector2f::ZeroVector;
	};
	FHold Holds[2];
	void LogPress(const ABSPlayerController& Controller, int32 Button);
	void LogRelease(const ABSPlayerController& Controller, int32 Button);

	bool bLeftHeld = false;
	bool bRightHeld = false;
	/** After a cancelled hold: the buttons count as up until both have been up once. */
	bool bNeedFreshPress = false;
	bool bSteering = false;
	/** The right press: when (real seconds for the click's rule, game seconds for the trace) and how far the mouse went since. */
	double RightPressedReal = 0.0;
	double RightPressedGame = 0.0;
	float RightMovedCounts = 0.f;
	/** How far the mouse has gone since the first button of this hold went down, counts. */
	float HoldMovedCounts = 0.f;
	/** Seconds he has moved with no button held. */
	float FreeMovingSeconds = 0.f;
	bool bHasLastYaw = false;
	float LastBodyYaw = 0.f;
	float LastDeltaTime = 0.f;
	float LastArmPull = 0.f;
};
