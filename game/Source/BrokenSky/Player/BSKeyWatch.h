// Lets go the keys that nobody holds.
//
// The engine lets every key go at the moment the picture loses the keyboard. That is not enough: in a long frame a press
// may be taken after that moment, and the key's release may never come (it went to another program, an overlay took it, or
// Windows had given the window up as hung). The key is then down for the game until it is pressed again.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;
enum class EBSKey : uint8;

class FBSKeyWatch
{
public:
	/** Once a frame, after the engine has taken the frame's keys. bTest: a test script presses the keys, not a person. */
	void Tick(APlayerController& Controller, float DeltaTime, bool bTest);

	/** A test's own hands instead of Windows, for that test's player alone: is this key held? With them the watch works in a test too. */
	struct FHands
	{
		TWeakObjectPtr<const APlayerController> Whose;
		TFunction<bool(const FKey&)> Holds;
	};
	static FHands Hands;

	/** bs.OldWay.Keys 1: a key held by nobody goes on, as before 14 Dec 2026 (a "before" from the same build). */
	static bool IsOldWay();

private:
	/** The keyboard's keys (no mouse button, they have their own watch: BSMouseWatch.h). */
	static const TArray<FKey>& Keys();
	/** A line for every action that is still "on" with its keys up (UBSKeyMap::IsDown says no to it). bWrite false: none, the
	 *  watch has just written a line of its own for them. */
	void TellLeftOn(const APlayerController& Controller, bool bWrite);
	/** Lets go what is down, with one line for each key. */
	void TellLetGo(const APlayerController& Controller, const FKey& Key, const TCHAR* Way);
	/** Does Windows say that the key is up? False also where it cannot be asked, or has never known this key. */
	bool IsUpForWindows(const FKey& Key);

	float SinceAsked = 0.f;
	/** The keys let go and still down: their line is written already. */
	TSet<FKey> Told;
	/** Keys that were up at the last question although the game has them down: the second such answer in a row lets them go. */
	TSet<FKey> Doubted;
	/** The keys Windows has called down while the game had them down. Its "up" for any other key proves nothing: another kind of
	 *  keyboard, or a program that sends the game its keys by itself. */
	TSet<FKey> WindowsKnows;
	/** The actions already told of: one line each time it happens, not one a frame. */
	TSet<EBSKey> LeftOn;
};
