#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSCameraSettings.generated.h"

/**
 * The play camera and the mouse (decision D029, 21 Nov 2026): the numbers of FBSPlayCamera, as text in
 * Config/DefaultGame.ini under [/Script/BrokenSky.BSCameraSettings]. The turn keys' rate stays on ABSPlayerController.
 * Angles are degrees, times seconds.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the play camera and the mouse"))
class BROKENSKY_API UBSCameraSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSCameraSettings* Get() { return GetDefault<UBSCameraSettings>(); }

	// ------------------------------------------------------------------------------------------ the mouse

	/** Degrees the camera turns for one unit of mouse movement; a count of the mouse (a pixel at the desktop's own
	 *  pointer speed) is 0.07 units, so 2.5 is 0.175 degrees a count: half a turn in 1029 counts.
	 *  ABSPlayerController::MouseTurnRate takes this when play begins. */
	UPROPERTY(EditAnywhere, Config, Category = "Mouse", meta = (ClampMin = "0"))
	float MouseTurnRate = 2.5f;

	// ------------------------------------------------------------------------------------------ the slow return

	/** The camera comes back behind a hero who moves with no mouse button held. Off: it stays where it was put. */
	UPROPERTY(EditAnywhere, Config, Category = "Follow")
	bool bFollowWhenMoving = true;

	/** He must have moved this long, with no mouse button held, before the camera begins to come back. */
	UPROPERTY(EditAnywhere, Config, Category = "Follow", meta = (ClampMin = "0", Units = "s"))
	float FollowDelaySeconds = 1.f;

	/** How fast it comes back, degrees a second (ABSPlayerController::CameraFollowRate takes this when play begins). */
	UPROPERTY(EditAnywhere, Config, Category = "Follow", meta = (ClampMin = "0"))
	float FollowRate = 70.f;

	/** The return gathers its rate over this long, so it does not start with a jerk. */
	UPROPERTY(EditAnywhere, Config, Category = "Follow", meta = (ClampMin = "0", Units = "s"))
	float FollowEaseSeconds = 0.6f;

	// ------------------------------------------------------------------------------------------ a click or a drag

	/** A press is a click while it has been held no longer than this ... */
	UPROPERTY(EditAnywhere, Config, Category = "Click", meta = (ClampMin = "0", Units = "s"))
	float ClickSeconds = 0.3f;

	/** ... and the mouse has moved no further than this many counts (pixels at the desktop's own pointer speed).
	 *  The first so many counts of a hold do not turn the camera: a click leaves it where it was.
	 *  Once it is no click any more the right button steers (at once if the left button is held too), and a left press
	 *  that began on a name plate no longer selects its unit. Both 0: he takes the camera's heading at the press itself. */
	UPROPERTY(EditAnywhere, Config, Category = "Click", meta = (ClampMin = "0"))
	float ClickPixels = 12.f;

	// ------------------------------------------------------------------------------------------ the right button

	/** On foot his facing comes to the camera's heading at this rate, degrees a second (his body's own turn rate is
	 *  ABSHeroCharacter::TurnSmoothing, 900). 0: at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Steer", meta = (ClampMin = "0"))
	float FootSteerRate = 900.f;

	/** On a mount his facing comes to the camera's heading at the mount's rate by the keys times this, and never
	 *  faster than the mount's own TurnSmoothing: the horse, 190 x 0.7 x 1.5 = 200 degrees a second. */
	UPROPERTY(EditAnywhere, Config, Category = "Steer", meta = (ClampMin = "0.1"))
	float MountSteerOverKeys = 1.5f;

	/** Afloat, the same against the swimmer's rate by the keys: 190 x 0.75 x 1.5 = 214 degrees a second. */
	UPROPERTY(EditAnywhere, Config, Category = "Steer", meta = (ClampMin = "0.1"))
	float SwimSteerOverKeys = 1.5f;

	// In a glide the wing's own UBSGlideComponent::MaxTurnRate is the rate: the right drag banks it as the keys do.

	// ------------------------------------------------------------------------------------------ the double click

	/** A press that Windows hands over as a double click (the second of two within half a second at one place) gets
	 *  the mouse from the game itself: the engine's viewport takes none for it, and the stroke would turn nothing. */
	UPROPERTY(EditAnywhere, Config, Category = "Mouse")
	bool bTakeMouseOnDoubleClick = true;

	/** How a hold takes the mouse in a REMOTE DESKTOP session. There the mouse arrives as absolute positions, and the
	 *  engine makes its movement from the difference to the last position (FWindowsApplication::ProcessRawMouseInput);
	 *  the viewport's putting the hidden pointer back where it was pressed at every move is not told to that sum, so
	 *  the camera would jerk forward and back.
	 *  0: as with a mouse at the machine (the engine hides the pointer and pins it).
	 *  1: the pointer stays shown and moves; the camera turns by its movement, as far as the screen's edge.
	 *  2: the pointer is not pinned; once a hold is a drag (ClickPixels) the game hides it and asks for the engine's
	 *     own remote simulation, which wraps the pointer at the screen's edges, and shows it where it was pressed
	 *     when the buttons are up. A click never touches the pointer. */
	UPROPERTY(EditAnywhere, Config, Category = "Remote", meta = (ClampMin = "0", ClampMax = "2"))
	int32 RemoteMouse = 2;

	/** -1: Windows says whether the session is a remote one (0 at the machine, RemoteMouse in a remote session).
	 *  0, 1, 2: that way whatever the session is (the console command BSCameraRemote sets this while the game runs). */
	UPROPERTY(EditAnywhere, Config, Category = "Remote", meta = (ClampMin = "-1", ClampMax = "2"))
	int32 ForceMouseMode = -1;

	/** A double click over the game's picture is handed on as a plain press (FBSMouseWatch): a quick second stroke
	 *  then goes exactly the way of the first one. Off: the engine's own way (the viewport takes no mouse for it)
	 *  with bTakeMouseOnDoubleClick as the only help. */
	UPROPERTY(EditAnywhere, Config, Category = "Mouse")
	bool bDoubleClickIsAPress = true;

	/** When the game's window stops being the active one (Alt+Tab) the engine's viewport is told that any hold is
	 *  over, and the mouse is let go whenever the picture holds it with no button down (FBSMouseWatch): without it
	 *  the pointer is gone after Alt+Tab during a drag, until the next click. */
	UPROPERTY(EditAnywhere, Config, Category = "Mouse")
	bool bForgetMouseWhenAway = true;

	// ------------------------------------------------------------------------------------------ the arm's probe

	/** What comes between the camera and the hero pulls the camera in front of it (UBSCameraBoom; the engine's arm
	 *  sweeps a ball of 14 cm from his head to the camera's place on the Camera channel). On: a thing pulls it only
	 *  if it is big enough to hide him, judged by the box of the one collision hull the probe met (the mesh's own
	 *  UCX hull or box, scaled as the thing stands): a pole, a thin low panel and a thing lower than his head are
	 *  passed through (the numbers below), and so is a mesh named in ProbeIgnoreMeshes. What he stands on always
	 *  pulls, and so does everything that is no static mesh or collides by its triangles (the ground, the paving).
	 *  Off: everything that blocks the Camera channel pulls, as the engine's arm does by itself. */
	UPROPERTY(EditAnywhere, Config, Category = "Probe")
	bool bProbeBySize = true;

	/** A pole or a beam: the hull's second longest side is under this (a post, a rail, a banner's staff, a lamp
	 *  post with its arm, a standing stone, a young trunk; a great trunk is thicker). */
	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (ClampMin = "0", Units = "cm"))
	float ProbePoleWidth = 120.f;

	/** A low thing: the hull's top is no higher than this above his head, the arm's root (a hurdle, a trough, a
	 *  crate, a low wall, a cart's bed, a boulder he can see over). 0: his head's height; on a mount that is higher. */
	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (Units = "cm"))
	float ProbeLowAboveHead = 0.f;

	/** A thin low panel: the hull is under ProbePanelThickness across (the thinner of its two level sides) and no
	 *  taller than ProbePanelHeight (a fence's run, a gate, a hitching rail, net poles). A house's wall, a palisade
	 *  and a roof are thicker or taller; a ceiling or an awning overhead is thin upwards, not across, and pulls. */
	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (ClampMin = "0", Units = "cm"))
	float ProbePanelThickness = 40.f;

	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (ClampMin = "0", Units = "cm"))
	float ProbePanelHeight = 220.f;

	/** How many such things one look of the probe goes through before it takes the next one as a wall. */
	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (ClampMin = "0", ClampMax = "8"))
	int32 ProbePasses = 4;

	/** Static meshes that never pull the camera, whatever their size: a part of the mesh's name is enough
	 *  (+ProbeIgnoreMeshes=SM_Highcrown_Banner). */
	UPROPERTY(EditAnywhere, Config, Category = "Probe")
	TArray<FString> ProbeIgnoreMeshes;

	/** Static meshes that always pull it (a low thing that must hide nothing behind it). */
	UPROPERTY(EditAnywhere, Config, Category = "Probe")
	TArray<FString> ProbePullMeshes;

	/** Pulled in, the camera is in front of the thing at once (nothing may stand between it and him); when the way is
	 *  free again it goes back out at this speed, centimetres a second. 0: at once, as the engine's arm does. */
	UPROPERTY(EditAnywhere, Config, Category = "Probe", meta = (ClampMin = "0"))
	float ProbeOutSpeed = 1200.f;

	/** Log every press and release of a mouse button, as Slate hands it over ("Mouse: ...") and as the game takes it
	 *  ("Camera: ..."), the moment steering begins and the heading's arrival (LogBrokenSky). Off by default; the
	 *  console command BSCameraLog 1, or -BSCameraLog on the command line, switches it on. */
	UPROPERTY(EditAnywhere, Config, Category = "Debug")
	bool bLog = false;

	// ---------------------------------------------------------------- the camera's place, read by a test (BSCamPlace)

	/** A reading has settled when, for PlaceSettleFrames frames running, nothing of it moved more than this a frame
	 *  and the hero moves slower than PlaceSettleSpeed. */
	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0", Units = "cm"))
	float PlaceSettleMove = 0.005f;

	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0", Units = "cm/s"))
	float PlaceSettleSpeed = 5.f;

	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "1"))
	int32 PlaceSettleFrames = 20;

	/** A reading not settled by then is a failure (game seconds). */
	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0.5", Units = "s"))
	float PlaceTimeoutSeconds = 8.f;

	/** The probe counts as pulling the camera in from this much (cm): a reading pulled in is not compared as seen. */
	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0", Units = "cm"))
	float PlacePullCounts = 0.5f;

	/** The camera's turn about him (yaw and pitch from his heading), compared by expect_open within this. */
	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0", Units = "deg"))
	float PlaceTurnTolerance = 0.5f;
};
