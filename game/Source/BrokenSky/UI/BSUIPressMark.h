#pragma once

#include "CoreMinimal.h"

/**
 * A moment of the mouse by the real clock. (Not the interface's Model.Now: that is the game's time of the frame before, and after
 * a slow one a press stamped with it is old at once; the hold of a double click's second press then ended too early, 15 Dec 2026.)
 */
struct FBSUIPressMark
{
	double At = -1000.0;
	void Note() { At = FPlatformTime::Seconds(); }
	void Clear() { At = -1000.0; }
	double Seconds() const { return FPlatformTime::Seconds() - At; }
	/** Within so many seconds by the real clock, or the frame before this one began within them: a frame handles the presses that
	 *  came in since the one before it, so after a slow frame a press handled late may have been made in time. */
	bool Within(double Most) const;

	/** The machine's own time for a double click (Windows: 0.2 to 5 s, half a second unless the player changed it), and a
	 *  little more: so long a layer keeps a double click's second press. */
	static double DoubleClickSeconds();
};
