#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSPhotoSubsystem.generated.h"

class ACameraActor;
class ADirectionalLight;
class APlayerController;
class UInputComponent;

/** What of the interface is drawn now, counted from the interface's own widgets (BSPhotoExpect, BSPhotoState). */
struct FBSPhotoInterfaceCount
{
	/** False while the level has no HUD. */
	bool bHasHud = false;
	/** The HUD's groups (frames, bars, windows, news) and how many of them are drawn. */
	int32 Parts = 0;
	int32 PartsDrawn = 0;
	/** The layers that fill the picture (the world's, the map, the title, the menu, the tooltips) that are drawn. */
	int32 LayersDrawn = 0;
	/** Name plates drawn on the last frame, speech bubbles and floating numbers that would be drawn now. */
	int32 Plates = 0;
	int32 Bubbles = 0;
	int32 Floating = 0;
	/** The names of everything drawn, in a fixed order, for comparing before and after. */
	FString Drawn;

	int32 Total() const { return PartsDrawn + LayersDrawn + Plates + Bubbles + Floating; }
};

/**
 * Pictures of the game: the key that hides the interface, a camera that leaves the hero, time that stands still,
 * and a still at 3840 x 2160 from any window (agents/reports/PHOTO.md is the guide).
 *
 * Nothing here ticks. The key is a binding on the player's input, the camera is one actor that exists only while
 * it is on, and a still's wait is a ticker that is there only while the still is being made.
 */
UCLASS()
class BROKENSKY_API UBSPhotoSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSPhotoSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// ------------------------------------------------------------------ the interface

	/** Alt+Z: hide the whole interface, or show it again. Nothing while the title is up. */
	void ToggleInterface();
	void SetInterfaceHidden(bool bHidden);
	bool IsInterfaceHidden() const;
	bool CountInterface(FBSPhotoInterfaceCount& Out) const;
	/** What was drawn when the interface was last hidden by this subsystem (to compare with what is back). */
	const FString& GetDrawnBeforeHiding() const { return DrawnBeforeHiding; }

	// ------------------------------------------------------------------ the camera

	bool IsCameraOn() const { return Camera.IsValid(); }
	/** Put the photo camera somewhere (it leaves the hero if it has not yet). Field of view 0: keep it, or the default. */
	void PlaceCamera(const FVector& Location, const FRotator& Rotation, float FieldOfView);
	/** Turn the camera so that a point of the world is seen at a place of the picture (0,0 top left, 1,1 bottom right). */
	bool AimCamera(const FVector& Point, float ScreenX, float ScreenY);
	void SetCameraRoll(float Roll);
	void SetFieldOfView(float FieldOfView);
	/** A depth of field: sharp at FocusCm, the lens opening (smaller blurs more), the sensor's width in mm (wider blurs more). */
	void SetDepthOfField(float FocusCm, float Fstop, float SensorMm);
	/** No depth of field at all in the photo camera's picture, whatever the level asks for. */
	void SwitchDepthOfFieldOff();
	/** The level's atmosphere sun, if it has one. */
	ADirectionalLight* FindSun() const;
	bool SetSun(float Elevation, float TravelYaw, const FLinearColor& Colour, float Intensity, float ExposureBias);
	void RestoreSun();
	/** The view goes back to the hero's own camera; time runs again. */
	void CameraOff();
	/** Where the picture is seen from now: the photo camera, or the player's own. */
	bool GetView(FVector& OutLocation, FRotator& OutRotation, float& OutFieldOfView) const;
	/** The top of what is solid at a point of the map. */
	bool GroundAt(float X, float Y, float& OutZ) const;
	/** The top of what is solid under a point (or just over it: a camera that would stand in the ground). */
	bool GroundUnder(const FVector& Point, float& OutZ) const;
	/** The player's hero: the middle of his body (in the saddle too), and the way he faces. */
	bool GetHero(FVector& OutMiddle, float& OutFacingYaw) const;
	/** What the camera was last aimed at (the hero's middle if it never was). */
	FVector GetAimPoint() const;

	// ------------------------------------------------------------------ time

	/** Time stands still (1) or runs (0): the game is paused, the camera and the test script go on. */
	void SetFrozen(bool bFrozen);
	bool IsFrozen() const;
	/** Time stands still after so many seconds of game time: an emote's or a skill's moment. */
	void FreezeIn(float Seconds);

	// ------------------------------------------------------------------ the still

	/** A still at the settings' size to Saved/Photo/<Name>.png; the log says when it is written. False if one is being made. */
	bool TakeStill(const FString& Name, float SettleSeconds = -1.f, int32 Width = 0);
	bool IsStillPending() const { return StillPhase != 0; }
	int32 GetStillsWritten() const { return StillsWritten; }

	/** One block of lines: the interface, the camera, time, the still, and what is left behind when all is off. */
	void LogState() const;
	/** True when nothing of the photo camera is left: no camera, time runs, no ticker, the console variables as they were. */
	bool IsAllOff() const;

private:
	void BindInput();
	void OnKeyToggle();
	void OnKeyEscape();
	APlayerController* GetController() const;
	ACameraActor* EnsureCamera();
	void ApplyExposure(ACameraActor* Made) const;
	bool TickStill(float DeltaSeconds);
	void BeginCapture();
	void OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Bitmap);
	void EndStill();
	void SetStillVariables(bool bForStill);

	// The key.
	UPROPERTY()
	TObjectPtr<UInputComponent> InputComponent;
	TWeakObjectPtr<APlayerController> BoundController;
	FTimerHandle BindTimer;
	bool bHintGiven = false;
	bool bInterfaceHidden = false;
	FString DrawnBeforeHiding;

	// The camera.
	TWeakObjectPtr<ACameraActor> Camera;
	FVector AimPoint = FVector::ZeroVector;
	bool bHasAimPoint = false;
	float CameraRoll = 0.f;

	// The level's light before its first override, and the bias for the photo camera alone.
	TWeakObjectPtr<ADirectionalLight> Sun;
	FRotator SunRotationBefore = FRotator::ZeroRotator;
	FLinearColor SunColourBefore = FLinearColor::White;
	float SunIntensityBefore = 0.f;
	float SunExposureBias = 0.f;

	// Time.
	bool bFrozenByUs = false;
	bool bFullTickBefore = false;
	bool bCameraMoveableBefore = false;
	FTimerHandle FreezeTimer;

	// The still: 0 none, 1 waiting for the textures, 2 asked of the engine, 3 written (cleaning up).
	int32 StillPhase = 0;
	FString StillName;
	FString StillFile;
	FIntPoint StillSize = FIntPoint::ZeroValue;
	double StillAsked = 0.0;
	double StillDue = 0.0;
	double StillCaptureAsked = 0.0;
	int32 StillsWritten = 0;
	FTSTicker::FDelegateHandle StillTicker;
	FDelegateHandle CaptureHandle;
	/** The console variables a still changes, as they were before it. */
	TMap<FString, FString> VariablesBefore;
};
