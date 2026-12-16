#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSText.h"
#include "InputCoreTypes.h"
#include "BSPhotoSettings.generated.h"

/**
 * The photo camera's numbers and the key that hides the interface: [/Script/BrokenSky.BSPhotoSettings] in
 * Config/DefaultGame.ini. Everything has a default here, so the section may be missing.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Broken Sky: Photo"))
class BROKENSKY_API UBSPhotoSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSPhotoSettings* Get() { return GetDefault<UBSPhotoSettings>(); }

	// ------------------------------------------------------------------ the interface's key

	/** Alt and this key hide the whole interface and show it again. */
	UPROPERTY(EditAnywhere, Config, Category = "Interface")
	FKey HideInterfaceKey = EKeys::Z;

	/** With the interface hidden, Escape brings it back before it does anything else. */
	UPROPERTY(EditAnywhere, Config, Category = "Interface")
	bool bEscapeShowsInterface = true;

	/** The chat's line the first time the interface is hidden in a session. */
	UPROPERTY(EditAnywhere, Config, Category = "Interface")
	FString HiddenHint = BSLOC("The interface is hidden. Alt+Z brings it back.");

	// ------------------------------------------------------------------ the still

	/** The still's size in pixels, whatever the window's. */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "320", ClampMax = "8192"))
	int32 StillWidth = 3840;

	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "180", ClampMax = "8192"))
	int32 StillHeight = 2160;

	/** Real seconds between the command and the picture: textures stream in for the still's size meanwhile. */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "0", Units = "s"))
	float SettleSeconds = 2.5f;

	/** Frames the engine draws at the still's size before the one it keeps: the anti-aliasing, the shadows and the
	 *  bounced light settle in them. The world does not move meanwhile. */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "1", ClampMax = "256"))
	int32 RunUpFrames = 48;

	/** The share of the still's size the scene is drawn at, in percent (100: every pixel its own). */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "25", ClampMax = "200"))
	float StillScreenPercentage = 100.f;

	/** How much nearer the texture streaming thinks the camera is while a still is made (1: as in play). The still
	 *  is twice the window's size, so the textures it shows must be a step finer than the window asks for. */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "1", ClampMax = "16"))
	float StreamingBoost = 4.f;

	/** The longest a still waits, after its settle time, for textures that are still on their way, real seconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Still", meta = (ClampMin = "0", Units = "s"))
	float StreamingWaitSeconds = 3.f;

	/** The folder under Saved the stills go to. */
	UPROPERTY(EditAnywhere, Config, Category = "Still")
	FString StillFolder = TEXT("Photo");

	// ------------------------------------------------------------------ the camera

	/** The photo camera's field of view when a command gives none (or 0), degrees across the picture. */
	UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "5", ClampMax = "150", Units = "deg"))
	float DefaultFieldOfView = 50.f;

	/** The lens opening when a depth of field is asked for with none given: smaller blurs more. */
	UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0.7", ClampMax = "32"))
	float DefaultFstop = 2.8f;

	/** The sensor's width in millimetres when none is given: wider blurs more at the same opening. */
	UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "5", ClampMax = "200"))
	float DefaultSensorWidth = 36.f;

	/** A camera placed by the hero never stands lower than this over what is solid under it, centimetres. */
	UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "0", Units = "cm"))
	float LeastCameraHeight = 25.f;

	/** How far up and down a camera placed "over the ground" looks for what is solid, centimetres. */
	UPROPERTY(EditAnywhere, Config, Category = "Camera", meta = (ClampMin = "1000", Units = "cm"))
	float GroundTraceReach = 200000.f;
};
