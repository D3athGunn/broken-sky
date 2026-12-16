#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSKeyCheats.generated.h"

/**
 * The player's keys' test commands (task controls-001; Tools/Tests/controls_*.txt). An extension of the cheat manager:
 * there in development builds, gone in shipping. An action is named by its id (Bag, Slot3, MoveForward: BSKeysList
 * prints them all), a key by the engine's name (I, F7, NumLock, ThumbMouseButton). A line that begins "Error:" fails
 * the test.
 */
UCLASS()
class BROKENSKY_API UBSKeyCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** Every action and its keys to the log. */
	UFUNCTION(Exec)
	void BSKeysList();

	/** Every key as the game ships them, and the mouse as it is made, without the window: a test's start and end. */
	UFUNCTION(Exec)
	void BSKeysDefaults();

	/**
	 * Click an action's key button in the open Controls tab, through Slate, as a player does (Place 1 or 2; Right 1:
	 * the right button, which empties it). The list is scrolled to its row first.
	 */
	UFUNCTION(Exec)
	void BSKeysClick(const FString& Action = TEXT(""), int32 Place = 1, int32 Right = 0);

	/** Click "Reset to defaults" in the open Controls tab, through Slate (the second click within four seconds resets). */
	UFUNCTION(Exec)
	void BSKeysClickReset();

	/** An Error unless the action's key in that place (1 or 2) is Key ("None": empty). */
	UFUNCTION(Exec)
	void BSKeysExpect(const FString& Action = TEXT(""), const FString& Key = TEXT(""), int32 Place = 1);

	/** An Error unless the game waits for a key for this action ("none": it waits for none). */
	UFUNCTION(Exec)
	void BSKeysExpectWaiting(const FString& Action = TEXT("none"));

	/** An Error unless the last line refused a key and named the action that has it ("none": the last line refused nothing). */
	UFUNCTION(Exec)
	void BSKeysExpectRefused(const FString& Action = TEXT("none"));

	/** An Error unless every key is as the game ships it (1), or one is not (0). */
	UFUNCTION(Exec)
	void BSKeysExpectDefaults(int32 Defaults = 1);

	/** From now on, count each start of every action on the player's controller (BSKeysExpectFired reads the counts). */
	UFUNCTION(Exec)
	void BSKeysWatch();

	/** An Error unless the action started Count times since BSKeysWatch (-1: at least once). */
	UFUNCTION(Exec)
	void BSKeysExpectFired(const FString& Action = TEXT(""), int32 Count = -1);

	/** TEST ONLY: the game's window loses (0) or gains (1) the keyboard, as Slate says when another program comes in front. */
	UFUNCTION(Exec)
	void BSKeysAppActive(int32 Active = 1);

	/** Remember where the hero stands, for BSKeysExpectMoved: what the game itself did with a key, not a test's count. */
	UFUNCTION(Exec)
	void BSKeysMark();

	/** An Error unless the hero moved at least MinCm over the ground since BSKeysMark (and, MaxCm 0 or more, at most MaxCm). */
	UFUNCTION(Exec)
	void BSKeysExpectMoved(float MinCm = 100.f, float MaxCm = -1.f);

	/**
	 * An Error unless the interface shows the key there: bar.N (the action bar's place 1..12), mount, glider (their
	 * icons' corners), prompt (the key a prompt names), help (the first-time help line standing now names it),
	 * glidertip (the glider's tooltip names it), fill.<Id> (a loading tip's {Id}). Underscores for spaces.
	 */
	UFUNCTION(Exec)
	void BSKeysExpectShown(const FString& Where = TEXT(""), const FString& Words = TEXT(""));

	/** An Error unless the window is open or closed: bag, map, character, log, skills, vendor, settings, menu, chat (its input line), emotes (the wheel). */
	UFUNCTION(Exec)
	void BSKeysExpectWindow(const FString& Window = TEXT(""), const FString& State = TEXT("open"));

	/** The mouse's speed (0.25 to 2) and its up and down (1: inverted), as the tab's slider and tick box set them. */
	UFUNCTION(Exec)
	void BSKeysMouse(float Speed = 1.f, int32 Invert = 0);

	/** An Error unless the mouse's speed and its up and down are these. */
	UFUNCTION(Exec)
	void BSKeysExpectMouse(float Speed = 1.f, int32 Invert = 0);

	/** The Controls tab's words in the game's language, to Saved/Loc/<File>: how a language's words are checked. */
	UFUNCTION(Exec)
	void BSKeysTextList(const FString& File = TEXT("controls_text.txt"));
};
