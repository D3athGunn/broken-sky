// The question before the player leaves the game: "Quit the game" in the pause menu puts the menu away
// and opens this window, "Really quit the game?", with Yes and No. No, its cross and Escape go back to the menu.
#pragma once

#include "CoreMinimal.h"

class UBSUISubsystem;

namespace BSQuitWindow
{
	/** Its size on the sheet (1920 x 1080), in the middle of the picture. */
	inline const FVector2f Size(440.f, 212.f);

	bool IsOpen(const UBSUISubsystem* UI);
	/** The pause menu must be open: the window takes its place. ClickedAt: where on the screen the player clicked. */
	void Open(UBSUISubsystem* UI, const FVector2f& ClickedAt);
	/** Is this click, there and now, the second one of a double click on the menu's button? It is no answer. */
	bool IsSameClick(const UBSUISubsystem* UI, const FVector2f& ClickedAt);
	/** The player stays: the pause menu is there again. */
	void Close(UBSUISubsystem* UI);
	/** The menu or the settings open or close: no question from before stands in them. */
	void Forget(const UBSUISubsystem* UI);
	/** 0 to 1 while the window, or the menu after it, comes up. */
	float Shown(const UBSUISubsystem* UI);
}
