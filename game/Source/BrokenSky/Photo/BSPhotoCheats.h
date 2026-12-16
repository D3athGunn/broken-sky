#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSPhotoCheats.generated.h"

class ADirectionalLight;
class UBSPhotoSubsystem;

/**
 * The photo camera's commands, on the console and in test scripts (Tools/Tests/photo_*.txt). A cheat manager
 * extension: there in development builds, gone in shipping (the key Alt+Z is in every build). Results go to
 * LogBrokenSky. Pass every parameter in a test script except for BSPhotoSun, which also supplies its defaults in packaged builds.
 * The guide for whoever takes pictures is agents/reports/PHOTO.md.
 *
 * Places are centimetres of the world; yaw 0 looks east and 90 south, pitch up is positive. A place of the picture
 * is a share of it: 0 0 is the top left corner, 0.5 0.5 the middle, 0.333 0.6 the left third a little under the middle.
 */
UCLASS()
class BROKENSKY_API UBSPhotoCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();
	virtual bool ProcessConsoleExec(const TCHAR* Cmd, FOutputDevice& Ar, UObject* Executor) override;

	// ------------------------------------------------------------------ the camera's place

	/** The camera leaves the hero and stands at a place, turned so. Fov 0: as it was (50 at first). */
	UFUNCTION(Exec)
	void BSPhotoCam(float X, float Y, float Z, float Yaw = 0.f, float Pitch = 0.f, float Roll = 0.f, float Fov = 0.f);

	/** The same, Up centimetres over whatever is solid at X, Y (the ground, a roof, a bridge's deck). */
	UFUNCTION(Exec)
	void BSPhotoCamOver(float X, float Y, float Up = 170.f, float Yaw = 0.f, float Pitch = 0.f, float Roll = 0.f, float Fov = 0.f);

	/**
	 * The camera stands Distance from the hero, Around degrees round from his front (0 before him, 90 at his left,
	 * 180 behind him, -90 at his right), Up centimetres over the middle of his body, and looks at him. It stays there
	 * when he moves on.
	 */
	UFUNCTION(Exec)
	void BSPhotoCamHero(float Distance = 400.f, float Around = 30.f, float Up = 20.f, float Fov = 0.f);

	/**
	 * The camera looks at the hero along a way of the world: Yaw and Pitch are the way it looks (yaw 67 with the sun in
	 * the west-south-west gives a side light from the right, pitch -10 looks down on him), Distance how far it stands
	 * from him. Ahead moves what it looks at so many centimetres before him the way he faces (the middle of a fight).
	 */
	UFUNCTION(Exec)
	void BSPhotoCamLooking(float Yaw = 0.f, float Pitch = -5.f, float Distance = 500.f, float Fov = 0.f, float Ahead = 0.f);

	/** The photo camera takes the place and the turn of the picture as it is now: the player's own camera, or the engine's free one (ToggleDebugCamera). */
	UFUNCTION(Exec)
	void BSPhotoCamHere();

	/** Move the camera in its own directions: forward, to its right, up. */
	UFUNCTION(Exec)
	void BSPhotoMove(float Forward = 0.f, float Right = 0.f, float Up = 0.f);

	// ------------------------------------------------------------------ where it looks

	/** Turn the camera so that a point of the world is seen at a place of the picture. */
	UFUNCTION(Exec)
	void BSPhotoLookAt(float X, float Y, float Z, float ScreenX = 0.5f, float ScreenY = 0.5f);

	/** The same for a point Up centimetres over whatever is solid at X, Y. */
	UFUNCTION(Exec)
	void BSPhotoLookAtOver(float X, float Y, float Up = 0.f, float ScreenX = 0.5f, float ScreenY = 0.5f);

	/** Turn the camera so that the hero (Up centimetres over the middle of his body) is seen at a place of the picture. */
	UFUNCTION(Exec)
	void BSPhotoLookAtHero(float Up = 0.f, float ScreenX = 0.5f, float ScreenY = 0.5f);

	/** The field of view across the picture, degrees: 20 is a long lens, 50 a plain one, 80 a wide one. */
	UFUNCTION(Exec)
	void BSPhotoFov(float Fov = 50.f);

	/** Tilt the picture about its middle, degrees. */
	UFUNCTION(Exec)
	void BSPhotoRoll(float Roll = 0.f);

	/**
	 * The depth of field. FocusCm: how far away the picture is sharp; -1 takes the distance to what the camera was last
	 * turned to (or to the hero); 0 switches the depth of field off. Fstop: the lens opening, smaller blurs more (1.4 a
	 * lot, 2.8 some, 8 hardly). SensorMm: the sensor's width, wider blurs more (36 by default). A long lens (a small
	 * field of view) blurs more than a wide one at the same numbers.
	 */
	UFUNCTION(Exec)
	void BSPhotoDof(float FocusCm = -1.f, float Fstop = 2.8f, float SensorMm = 36.f);

	/** The sun for a still: degrees over the horizon (under 0: below it), the way its light travels (the level's own is
	 *  -22.5), its colour in sRGB (0 0 0 keeps it), lux (0 keeps it), stops of exposure added to the photo camera's
	 *  picture. BSPhotoSun alone, or BSPhotoOff, gives the level its own sun back. */
	UFUNCTION(Exec)
	void BSPhotoSun(float Elevation = -999.f, float TravelYaw = -22.5f, float R = 0.f, float G = 0.f, float B = 0.f,
		float Intensity = 0.f, float ExposureBias = 0.f);

	// ------------------------------------------------------------------ time and the hero's pose

	/** Time stands still (1) or runs again (0): people, creatures, effects, water and grass hold; the camera and a test script go on. */
	UFUNCTION(Exec)
	void BSPhotoFreeze(int32 On = 1);

	/** Time stands still after so many seconds of game time from now: the moment of a skill or of a gallop. */
	UFUNCTION(Exec)
	void BSPhotoFreezeIn(float Seconds = 0.5f);

	/** The hero plays a clip of his own (Wave, Cheer, Salute, Look, Point, Bow, Dance, Attack2H, Cast ...) and time stands still Seconds into it (0: it plays through). */
	UFUNCTION(Exec)
	void BSPhotoPose(FName Clip = NAME_None, float Seconds = 0.f);

	/** The hero's head turns to a point of the world (his body does not); BSPhotoHeroLook 0 0 0 gives it back. */
	UFUNCTION(Exec)
	void BSPhotoHeroLook(float X = 0.f, float Y = 0.f, float Z = 0.f);

	// ------------------------------------------------------------------ the picture

	/**
	 * A still at 3840 x 2160 (the settings' size) to Saved/Photo/<Name>.png, with no interface in it. The textures
	 * and the grass come in first (SettleSeconds of real time; -1: the settings' 2.5), then the engine draws the
	 * picture at its full size for some frames before it keeps one. A line "BSPhotoShot <Name>: written ..." says
	 * when the file is there; one still at a time. Width other than 0 gives a still that wide in the same shape
	 * (1920: a quick look at a framing, with everything a full still has but its size).
	 */
	UFUNCTION(Exec)
	void BSPhotoShot(const FString& Name, float SettleSeconds = -1.f, int32 Width = 0);

	/** The view goes back to the hero's own camera, time runs, the photo camera is gone. */
	UFUNCTION(Exec)
	void BSPhotoOff();

	/** One line that puts the camera where it is now: paste it into a script. */
	UFUNCTION(Exec)
	void BSPhotoWhere();

	// ------------------------------------------------------------------ the interface

	/** Hide the whole interface (1), show it (0), or the other of the two (-1), as Alt+Z does. */
	UFUNCTION(Exec)
	void BSPhotoHide(int32 On = -1);

	/** Press Alt+Z through the game's input, as the keyboard would. */
	UFUNCTION(Exec)
	void BSPhotoKey();

	/** The interface, the camera, time and the still in a few lines. */
	UFUNCTION(Exec)
	void BSPhotoState();

	/**
	 * A check that logs yes, or NO as an error: `interface hidden` (nothing of it is drawn), `interface shown`,
	 * `interface back` (everything that was drawn before it was hidden is drawn again), `hint 1` (the chat holds
	 * the line that says how to bring it back, so many times), `camera on|off`, `time still|runs`, `stills 12`
	 * (at least so many written), `sun before|back` (remember or compare the level's light), `sun <elevation>`,
	 * `clean yes` (nothing of the photo camera is left behind).
	 */
	UFUNCTION(Exec)
	void BSPhotoExpect(const FString& What, const FString& Value);

private:
	UBSPhotoSubsystem* GetPhoto() const;
	/** A place for a camera near the hero, lifted if it would stand in the ground. */
	FVector OverGround(const UBSPhotoSubsystem* Photo, const FVector& Eye) const;

	// BSPhotoExpect's own reading, taken before the first override.
	TWeakObjectPtr<ADirectionalLight> MeasuredSun;
	FRotator MeasuredSunRotation = FRotator::ZeroRotator;
	FColor MeasuredSunColour = FColor::White;
	float MeasuredSunIntensity = 0.f;
};
