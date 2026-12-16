#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSLoadingCheats.generated.h"

class ACameraActor;
class UBSLoadingSubsystem;

/**
 * The loading screen's test commands, on the console and in test scripts (Tools/Tests/ui_loading*.txt).
 * An extension of the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky.
 */
UCLASS()
class BROKENSKY_API UBSLoadingCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/** Whether the screen is on in this run and up now, the engine's lines, and every time it was up so far. */
	UFUNCTION(Exec)
	void BSLoadingState();

	/** Every line the screen may show, numbered, with where it comes from. */
	UFUNCTION(Exec)
	void BSLoadingLines();

	/** Only show the screen: still and line by number from 1 (0: the next ones), for so many seconds. For pictures of the screen itself. */
	UFUNCTION(Exec)
	void BSLoadingShow(int32 Still = 0, int32 Line = 0, float Seconds = 3.f);

	/** Name a place over the plate of the screen that is up (words with underscores; `none` takes it away). For pictures of a shown screen. */
	UFUNCTION(Exec)
	void BSLoadingPlace(const FString& Name = TEXT("none"), const FString& Region = TEXT(""));

	/** The screen comes as the game would bring it and lifts when the world is ready, although the run has it switched off. */
	UFUNCTION(Exec)
	void BSLoadingCover();

	/** Move the hero as the game would move him far at once: the screen comes, he is moved behind it, it lifts when his surroundings are ready. */
	UFUNCTION(Exec)
	void BSLoadingMove(float X = 0.f, float Y = 0.f, float Z = 0.f, float Yaw = 0.f);

	/** 1: a far move that nobody announced is covered too, even a test's own teleport (in a test's run it is 0 until asked). */
	UFUNCTION(Exec)
	void BSLoadingFarMoves(int32 On = 1);

	/** The hero falls (a blow that takes all his health), so that he stands again at the nearest safe place. */
	UFUNCTION(Exec)
	void BSLoadingFell();

	/** A still's camera: from a point towards a point, with a field of view. BSLoadingViewOff gives the hero's camera back. */
	UFUNCTION(Exec)
	void BSLoadingView(float X = 0.f, float Y = 0.f, float Z = 0.f, float ToX = 0.f, float ToY = 0.f, float ToZ = 0.f, float FieldOfView = 70.f);

	UFUNCTION(Exec)
	void BSLoadingViewOff();

	/**
	 * A key or a mouse button goes down (1) or up (0) as if a hand did it: the event goes through the application's own
	 * input (so the loading screen's guard sees it first), at the middle of the game's picture. Names are the engine's:
	 * LeftMouseButton, RightMouseButton, W. `BSLoadingExpect held none|some` then says what the game holds for down.
	 */
	UFUNCTION(Exec)
	void BSLoadingPress(const FString& Key, int32 Down = 1);

	/**
	 * A check that says yes, or NO as an error line: `up yes|no`; `covers <n>` (how often the screen was up);
	 * `ready.<n> yes|no` (the n-th time it lifted because the world was ready; `ready.last`); `reason.<n> <words_with_underscores>`;
	 * `minimum yes` (never whole for less than the settings' MinSeconds); `messages off|on` (the engine's own lines);
	 * `lines <at least>`; `stills <at least>` (found on disk); `norepeat yes` (never the same line or still twice running);
	 * `movie yes|no` (the engine's loading thread drew the screen while a level loaded); `held none|some` (the keys and
	 * mouse buttons the game takes for down: the camera's and the movement's own question, IsInputKeyDown);
	 * `guard on|off` (the screen's guard that swallows keys and clicks: on while the screen hides the world, off from
	 * the moment it begins to lift); `lifting yes|no` (it fades out now); `place.<n> <Name_with_underscores>|some|none`
	 * (the place the n-th screen named over its plate; `place.last`); `clock <seconds>|settings` (the bar's clock while a
	 * level loads; settings: the one the settings give this kind of game, cooked or not).
	 */
	UFUNCTION(Exec)
	void BSLoadingExpect(const FString& What, const FString& Value = TEXT(""));

private:
	UBSLoadingSubsystem* GetLoading() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<ACameraActor> ViewCamera;
};
