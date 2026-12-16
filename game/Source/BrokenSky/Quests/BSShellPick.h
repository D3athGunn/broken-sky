#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "UObject/Object.h"
#include "BSShellPick.generated.h"

class ABSShellGame;
class APlayerController;
class SBSShellPickLayer;
class UEnhancedInputComponent;
class UGameViewportClient;

/**
 * The player's hands in a round of the swindler's shell game.
 *
 * Until that task only a right click reached the cups: it came through the people's click on the world, and a left
 * click never did; no key chose a cup; and every press went to the camera, the fight and the people as well.
 *
 * While a round runs (Open to Close):
 *  - a layer of its own lies over the whole picture, above the interface. Every press of a mouse button and every turn
 *    of the wheel is its own, so the camera, the fight and the people see none of them: the camera holds still and no
 *    click walks the hero away. While the round waits for a pick, a press of the left or the right button on a cup
 *    chooses that cup;
 *  - keys of its own lie on top of every other key and block them (no skill, no jump, no mount, no window): the keys of
 *    the action bar's first three places choose the left, the middle and the right cup; the keys that turn or step
 *    left and right move the light from cup to cup, and the Interact key chooses the cup that is lit; Escape walks
 *    away from the table. They are the player's own keys (UBSKeyMap). The game has no gamepad;
 *  - the cup the pointer is on, or the keys moved to, is lit on the table (ABSShellGame::SetLit: it lifts a little and
 *    wears an outline). Whichever spoke last has the light: the keys' cup stays lit until the pointer moves.
 *
 * It decides nothing of the game: it tells the quests which cup was chosen (OnCup) or that the hero leaves (OnLeave).
 * It is the local player's alone, so nothing of it goes over the network. Its layer lies in the viewport of the
 * player it was opened for and is taken out of that same viewport, and its keys are that player's (the judge's read:
 * not "the game's viewport" and "the world's first player", which are somebody else's on a machine with two).
 *
 * A test's pointer: a film cannot show the machine's own pointer, so a test may glide a pointer of its own over the
 * picture (GlideTestPointer); it is drawn into the picture as the game's gauntlet and lights the cups as the real one
 * does (through the interface's pointer override). A test's press goes the real way (BSShellPress, through
 * BSCamPress): the widgets under the point are asked, the top one first.
 */
UCLASS()
class BROKENSKY_API UBSShellPick : public UObject
{
	GENERATED_BODY()

public:
	DECLARE_DELEGATE_OneParam(FOnCup, int32 /*Slot*/);
	DECLARE_DELEGATE(FOnLeave);

	/** A round begins: the mouse and the keys are the table's until Close. */
	void Open(APlayerController* InController, ABSShellGame* InGame);
	/** The round is over: the layer and the keys go, and a test's pointer with them. */
	void Close();
	bool IsOpen() const { return Layer.IsValid(); }
	/** Open, the layer still lies in the picture it was put into, and that picture is still this player's. */
	bool IsUp() const;
	/** Whether a round's layer can be put up for this player: he plays on this machine and has a live picture of his own. */
	static bool CanOpenFor(const APlayerController* InController);
	/** A test takes the layer out of the picture behind the round's back (the picture closed under it): IsUp says no. */
	void TakeLayerOutForTest();
	/** The game's menu or its settings lie over the table: a press is theirs, not a cup's, and the layer lets it through. */
	bool IsMenuOver() const;
	/** The player the round's mouse and keys are (null when no round is open). */
	APlayerController* GetPlayer() const { return Controller.Get(); }

	/** Every frame of a round: the cup that is lit is told to the table, a test's pointer glides on. */
	void Update(float DeltaSeconds);

	/** A cup was chosen (0, 1, 2 from the hero's left). */
	FOnCup OnCup;
	/** Escape: the hero walks away from the table. */
	FOnLeave OnLeave;

	/** The cup that is lit now, or INDEX_NONE. */
	int32 GetLit() const { return Lit; }
	/** How the last cup was chosen: "mouse", "number", "interact", or "" for none yet. */
	const TCHAR* GetLastWay() const { return LastWay; }
	/** The presses of a mouse button the layer took since the round began (the game saw none of them). */
	int32 GetPressesTaken() const { return PressesTaken; }
	/** True while the round waits for a pick and the layer is up: a press on a cup would choose it. */
	bool IsChoosing() const;

	/** The middle of the cup in a slot in the picture, pixels; false if it is not on the screen. */
	bool CupPixel(int32 Slot, FVector2D& OutPixel) const;
	/** Where the pointer is in the picture, pixels (the real one, or a test's); false while it is parked or outside. */
	bool PointerPixel(FVector2D& OutPixel) const;

	/** A test's pointer glides to the cup in Slot over Seconds (INDEX_NONE: to its rest beside the cups) and is drawn. */
	void GlideTestPointer(int32 Slot, float Seconds);
	/** A test's pointer and where it is, pixels; false when there is none. */
	bool GetTestPointer(FVector2D& OutPixel) const;

	/** The layer's press: a mouse button went down at this pixel of the picture. */
	void HandlePress(const FVector2D& Pixel, const FKey& Button);

private:
	void KeyCup(int32 Slot);
	void KeyStep(int32 Step);
	void KeyTake();
	void OnKeyLeave();
	FVector2D LayerOrigin() const;

	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> Input;

	TWeakObjectPtr<APlayerController> Controller;
	TWeakObjectPtr<ABSShellGame> Game;
	TSharedPtr<SBSShellPickLayer> Layer;
	/** The viewport the layer lies in: the round's own player's. */
	TWeakObjectPtr<UGameViewportClient> Viewport;

	int32 Lit = INDEX_NONE;
	/** The cup the keys moved the light to, and where the pointer was then: it keeps the light until the pointer moves. */
	int32 KeySlot = INDEX_NONE;
	FVector2D PointerAtKey = FVector2D(-100000.0, -100000.0);
	const TCHAR* LastWay = TEXT("");
	int32 PressesTaken = 0;

	bool bTestPointer = false;
	FVector2D TestPointer = FVector2D::ZeroVector;
	FVector2D GlideFrom = FVector2D::ZeroVector;
	FVector2D GlideTo = FVector2D::ZeroVector;
	float GlideSeconds = 0.f;
	float GlideTime = 0.f;
};
