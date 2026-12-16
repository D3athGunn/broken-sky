#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "Engine/EngineBaseTypes.h"
#include "Layout/Geometry.h"
#include "BSCameraCheats.generated.h"

class ACharacter;
class APlayerController;
class IBSPlayerKeys;
class ABSPlayerController;
class SWidget;

/**
 * The tests' mouse for the play camera (FBSPlayCamera, decision D029), and its checks.
 *
 * A press goes where a real one goes, by the test's own walk: the widgets under the point are asked from the top one
 * down to the game's viewport, each with its own OnMouseButtonDown (so a window of the interface takes the press as
 * it takes a real one), and if none takes it the press is given to the game's viewport client, where the engine's
 * viewport gives it real buttons (UGameViewportClient::InputKey). Movement is given there too (InputAxis), spread over
 * frames. From there on it is the real path: the player's input, the keys' state, the click handlers of combat and of
 * the people, the controller's PlayerTick.
 * WHAT GOES ROUND THE REAL INPUT: Windows and Slate's own router (the walk above stands in for its bubbling; nothing
 * tunnels), and the engine viewport's capture of the mouse, which hides the pointer and puts it back: Slate's router
 * would do that to the machine's one real pointer, which the tests share with everybody at the screen. For the same
 * reason a press tells the game's viewport widget itself where the pointer is; the real pointer stays where it is.
 */
UCLASS()
class BROKENSKY_API UBSCameraCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers(UWorld* World);

	/** Press a mouse button (left, right) at a point of the picture, in pixels. Logs who took it. */
	UFUNCTION(Exec)
	void BSCamPress(FName Button, float X = -1.f, float Y = -1.f);

	/** Press it there as the second press of a double click: the engine hands the game such a press as a double
	 *  click and takes no mouse for it; the play camera then takes the mouse itself. */
	UFUNCTION(Exec)
	void BSCamPressAgain(FName Button, float X = -1.f, float Y = -1.f);

	/** Press it on the body of the creature nearest to the hero. */
	UFUNCTION(Exec)
	void BSCamPressCreature(FName Button);

	/** Press it on the nearest body in the picture that is not the hero's: a person, an AI player, a creature. */
	UFUNCTION(Exec)
	void BSCamPressBody(FName Button);

	/** Press it on the name plate of the nearest unit whose plate is in the picture. */
	UFUNCTION(Exec)
	void BSCamPressPlate(FName Button);

	/** Press it on a seat of the zone (bench_1_a, ob_sixth_chair), where the seats' own click test presses. */
	UFUNCTION(Exec)
	void BSCamPressSeat(FName Button, FName Seat);

	/** Press it on a part of the interface (BSUIClick's names: bag, character, actionbar, ...), at a share of its size. */
	UFUNCTION(Exec)
	void BSCamPressPart(FName Button, FName Part, float ShareX = 0.5f, float ShareY = 0.5f);

	/** Let the button go, where it was pressed. */
	UFUNCTION(Exec)
	void BSCamRelease(FName Button);

	/** Move the mouse until it has turned the camera by these degrees (right and up positive), over the seconds given:
	 *  the engine smooths the mouse, so the test's hand corrects as a hand does. With no button held nothing turns, and
	 *  it gives up after twice the counts that should have done it. */
	UFUNCTION(Exec)
	void BSCamDrag(float Yaw, float Pitch = 0.f, float Seconds = 1.f);

	/** Move the mouse by so many counts (pixels at the desktop's own pointer speed), over the seconds given. */
	UFUNCTION(Exec)
	void BSCamDragPixels(float X, float Y = 0.f, float Seconds = 0.1f);

	/** Turn the mouse wheel so many notches (positive: towards the screen, which zooms in), where the engine's
	 *  viewport gives the game the wheel (a press and a release of the scroll key for each notch). */
	UFUNCTION(Exec)
	void BSCamWheel(int32 Notches = 1);

	/** Remember the hero's heading and place and the camera's look, and begin the peaks anew: what the checks compare with. */
	UFUNCTION(Exec)
	void BSCamMark();

	/** The player has no target. */
	UFUNCTION(Exec)
	void BSCamUntarget();

	/**
	 * A check, logged "yes" or "NO" (NO is an error line):
	 *   offset_near <deg> <tol>     the camera's heading is so far round from the hero's (180: it looks at his face)
	 *   heading_near <deg> <tol>    the hero's heading
	 *   heading_kept <tol>          the hero's heading is the marked one
	 *   camera_kept <tol>           the camera's yaw and pitch are the marked ones
	 *   camera_moved <deg>          the camera's yaw is at least so far from the marked one
	 *   runs_own_way <tol>          he moves, along his own heading, and that is the marked one
	 *   heading_at_camera <tol>     the hero's heading is the camera's
	 *   pitch_near <deg> <tol>      the camera's pitch (negative looks down on him)
	 *   boom_near <cm> <tol>        the camera's boom is so long (the wheel's zoom, times the mount's or the glide's share)
	 *   steered <0|1>               the last right press steered him, or was let go while it was still a click
	 *   steer_began <min> <max>     seconds from the last right press until steering began
	 *   steer_seconds <min> <max>   seconds from the last right press until his body was at the camera's heading
	 *   peak_turn_under <deg/s>     the fastest his body turned since the mark
	 *   peak_turn_over <deg/s>
	 *   peak_bend_over <0..1>       the most the mount bent, the wing banked or the runner leaned since the mark
	 *   target <part of a name|any|none>
	 *   press <world|widget>        who took the last press
	 *   took_mouse <0|1>            the game itself holds the mouse (for a press that came as a double click)
	 *   hold_forgotten <n>          at least n holds were cancelled since the mark, and now no button counts as held
	 *   mode_rule                   FBSPlayCamera::ResolveMouseMode's six cases (a Shipping build in a remote session never gets mode 2)
	 *   steering <0|1>
	 *   moved_free_over <counts>    mouse movement reached the game while no button was held, since the mark
	 *   hold_counts <min> <max>     counts the mouse has gone on the hold now on (the click's reach is twelve of them)
	 *   pointer_returns <n>         the pointer was put back where a hold began exactly n times since the mark
	 *   arm_pull_under <cm>         the arm's probe never pulled the camera in further than this since the mark
	 *   arm_pull_over <cm>          ... it did pull it in at least so far
	 *   arm_out_under <cm/s>        the camera never went back out faster than this
	 *   arm_out_over <cm/s>
	 *   arm_passed_over <frames>    the probe went through something (a post, a rail) in at least so many frames
	 */
	UFUNCTION(Exec)
	void BSCamExpect(const FString& What, const FString& A, const FString& B);

	/** One line: the buttons, the steering, the headings, the trace since the mark. */
	UFUNCTION(Exec)
	void BSCamStatus();

	/** The camera's slow return behind a moving hero on (1) or off (0), until the level changes. */
	UFUNCTION(Exec)
	void BSCamFollow(int32 On = 1);

	/** Log every press, release and steering (1) or not (0). */
	UFUNCTION(Exec)
	void BSCamLog(int32 On = 1);

	/** The camera behind him: the control rotation's yaw to his heading (plus YawOffset degrees), the pitch as given. */
	UFUNCTION(Exec)
	void BSCamBehind(float Pitch = -10.f, float YawOffset = 0.f);

	/**
	 * The camera's place beside the hero (items-001: the camera after getting off). It waits until the camera has
	 * settled (BSCameraSettings' Place* values: the hero still, and the reading moving less than PlaceSettleMove a frame
	 * for PlaceSettleFrames frames running; at most PlaceTimeoutSeconds of game time), then reads where the camera
	 * stands in the hero's own frame (forward, right and up from his capsule's middle), where the player's view really
	 * is (the camera manager's), the boom's length, the height of its pivot, its turn about him and whether he is on
	 * foot. Actions:
	 *   mark         keep that reading (one that does not settle is an error and is not kept);
	 *   expect       compare it with the mark, each within Tolerance (cm): the boom's end before its probe pulls it in,
	 *                its length and pivot, and the camera itself where the probe pulled in neither reading;
	 *   expect_open  the same on open ground, stricter: he must be on foot, neither reading may be pulled in, and the
	 *                player's real view (place and turn, within PlaceTurnTolerance degrees) must match the mark too;
	 *   differ       the reading must differ from the mark by more than Tolerance (the boom's end or its length): a
	 *                ride really changed the camera. It waits until he sits in the saddle (the mount's state Mounted)
	 *                before it counts the still frames, and is NO if he does not sit within the settle time;
	 *   results      Tolerance is a count: an error unless that many readings since the mark finished and all said yes.
	 * Yes or NO (an error line) each. Put the camera behind him (BSCamBehind) at both readings unless the test means to
	 * keep another turn: its place depends on its turn about him. Label: a word for the log.
	 */
	UFUNCTION(Exec)
	void BSCamPlace(const FString& Action, float Tolerance, const FString& Label);

	/** A double click through Slate's OWN entry (FSlateApplication::ProcessMouseButtonDoubleClickEvent), the one
	 *  place where a test goes the real mouse's way: the watch (FBSMouseWatch) must hand it on as a press, Slate's
	 *  router and the widgets answer it, the engine's viewport gives the game the button. X, Y: a point of the
	 *  picture (the default: its middle, a third down). While the game's window is the machine's active one the
	 *  viewport takes the real mouse for it and puts the pointer back where it was pressed: then the press is made
	 *  where the real pointer is (so nothing moves it), and if that is not over the picture it is not tried.
	 *  BSCamSlateRelease lets it go the same way. The checks: BSCamExpect slate_double, slate_released. */
	UFUNCTION(Exec)
	void BSCamSlateDoubleClick(FName Button, float X = -1.f, float Y = -1.f);

	UFUNCTION(Exec)
	void BSCamSlateRelease(FName Button);

	/** The game hands the machine's foreground to the desktop itself, as Alt+Tab does (a real WM_ACTIVATEAPP): for the
	 *  real-pointer test of a hold that loses its window (Tools/Tests/move_camera_local.txt). A click on the game's
	 *  window brings it back. */
	UFUNCTION(Exec)
	void BSCamLoseWindow();

	/** The game's picture loses the mouse in mid-hold, the button still down and the window still in front, as when
	 *  another widget or Windows takes it: Slate lets every pointer's capture go (ReleaseAllPointerCapture). For the
	 *  real-pointer test of a hold that loses its capture (Tools/Tests/move_camera_local.txt, stage 9). */
	UFUNCTION(Exec)
	void BSCamLoseCapture();

	/** The same, at the start of the world's tick that follows the next real press on the picture: before the camera
	 *  has seen the hold and before the watch has once seen the picture hold the mouse (the real-pointer test, stage 10). */
	UFUNCTION(Exec)
	void BSCamLoseCaptureAtPress();

	/** A release and a fresh press of a button the game has, at the same point, between two ticks of the game: the
	 *  engine then has the button down in both ticks, with a press in the second one's events. */
	UFUNCTION(Exec)
	void BSCamRePress(FName Button);

	/** The engine lets every key and button go by itself, as its viewport does when it loses the keyboard
	 *  (FlushPressedKeys), and nobody tells the watch: no release comes from the hand. */
	UFUNCTION(Exec)
	void BSCamLetGo();

	/** The watch is told of a release from the hand of a button the game does not have (left, right or middle), as
	 *  Slate tells it when such a button goes up anywhere. */
	UFUNCTION(Exec)
	void BSCamNoteRelease(FName Button);

	/** The camera's arm (UBSCameraSettings, "Probe"): BySize 1 the probe goes through poles, low things and thin low
	 *  panels, 0 everything pulls the camera (the engine's own arm); OutSpeed: centimetres a second the camera goes
	 *  back out, 0 at once (the engine's own arm), below 0 the setting is left. Until the game ends. */
	UFUNCTION(Exec)
	void BSCamProbe(int32 BySize = 1, float OutSpeed = -1.f);

	/** A test's thing with collision on the ground, so far ahead of the hero and to his right (centimetres), turned
	 *  as he stands: post (20 x 20 x 250), rail (400 long, 10 thick, 200 tall), crate (150 x 150 x 125), wall (400
	 *  long, 50 thick, 300 tall), trunk (150 x 150 x 600). The engine's cube, scaled; BSCamThingsClear removes them. */
	UFUNCTION(Exec)
	void BSCamThing(FName Kind, float Forward, float Right);

	UFUNCTION(Exec)
	void BSCamThingsClear();

private:
	/** The player's controller, if it has the player's keys (IBSPlayerKeys), and his hero as a character. */
	APlayerController* GetController(const TCHAR* Command) const;
	ACharacter* GetHero(const TCHAR* Command) const;
	static IBSPlayerKeys* KeysOf(const APlayerController* Controller);
	bool PictureToAbsolute(float X, float Y, FVector2f& OutAbsolute) const;
	void PressAt(const TCHAR* Command, FName Button, const FVector2f& Absolute, const FString& Where, bool bDoubleClick = false);
	bool PicturePoint(const TCHAR* Command, float& X, float& Y, FVector2f& OutAbsolute) const;

	/** One button's press: who took it. */
	struct FPress
	{
		bool bDown = false;
		bool bWorld = false;
		TWeakPtr<SWidget> Widget;
		FGeometry Geometry;
		FVector2f Absolute = FVector2f::ZeroVector;
	};
	FPress Presses[2];
	FString LastPressTaker;

	/** The tests' pointer. The game's click handlers read where the pointer is from the engine's viewport when they
	 *  are given the press, a frame after the test made it, and in between Slate tells the viewport again where the
	 *  machine's real pointer is (or that it has left). So the test's point is told to the viewport at the press and
	 *  again at the start of the next world ticks, before the controller reads its input. */
	void KeepPointer(const FVector2f& Absolute);
	void TellPointer() const;
	void OnWorldTickStart(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	FVector2f PointerAt = FVector2f::ZeroVector;
	int32 PointerTicks = 0;
	FDelegateHandle PointerHandle;

	/** BSCamSlateDoubleClick: the button it pressed (-1: none), where, and why it was not tried. */
	int32 SlateButton = INDEX_NONE;
	FVector2f SlateAt = FVector2f::ZeroVector;
	int32 SlateWatchCount = 0;
	FString SlateNotTried;

	void OnTickLoseCapture(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	bool bLoseCaptureAtPress = false;
	FDelegateHandle LoseCaptureHandle;
	TArray<TWeakObjectPtr<AActor>> Things;

	float MarkBodyYaw = 0.f;
	float MarkCameraYaw = 0.f;
	float MarkCameraPitch = 0.f;
	FVector MarkLocation = FVector::ZeroVector;

	/** BSCamPlace: one reading of the camera beside the hero, in his own frame. */
	struct FPlaceReading
	{
		FVector Unpulled = FVector::ZeroVector;   // the boom's end before the probe
		FVector Seen = FVector::ZeroVector;       // the camera itself
		float Arm = 0.f;
		float Pivot = 0.f;
		float Pull = 0.f;
		float Speed = 0.f;
		float Yaw = 0.f;                          // the camera's yaw from his heading
		float Pitch = 0.f;
		FVector View = FVector::ZeroVector;       // the player's real view (the camera manager's), in his frame
		float ViewYaw = 0.f;                      // its turn from his heading
		float ViewPitch = 0.f;
		bool bOnFoot = true;                      // his mount's state says on foot (or he has none)
		bool bSeated = false;                     // his mount's state says mounted: he sits in the saddle
	};
	bool ReadPlace(FPlaceReading& Out) const;
	void OnTickPlace(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	void FinishPlace(bool bSettled, double Waited);
	FDelegateHandle PlaceHandle;
	FString PlaceAction;
	FString PlaceLabel;
	float PlaceTolerance = 1.f;
	double PlaceAsked = 0.0;
	int32 PlaceStillFrames = 0;
	bool bPlaceHasLast = false;
	FPlaceReading PlaceLast;
	bool bPlaceMarked = false;
	FPlaceReading PlaceMark;
	FString PlaceMarkLabel;
	/** Readings compared since the mark: finished, and those that said yes (BSCamPlace results). */
	int32 PlaceFinished = 0;
	int32 PlaceYes = 0;
};
