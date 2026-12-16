#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSUIEmoteCheats.generated.h"

class UBSEmoteComponent;
class UBSUISubsystem;

/**
 * The test commands of the emotes, the emote wheel and the cursor (design points 6 and 7, 3 Dec 2026), on the console
 * and in test scripts (Tools/Tests/ui_emote_wheel.txt, ui_cursor_sword.txt, online_emotes_a/b.txt). An extension of
 * the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky; a check that fails is
 * an Error line ("NO"), as BSUIExpect's are.
 */
UCLASS()
class BROKENSKY_API UBSUIEmoteCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call every frame. */
	static void RegisterWithCheatManagers();

	/** The player's hero plays an emote as the chat's /dance does (none ends the one that plays). */
	UFUNCTION(Exec)
	void BSEmote(FName Id = NAME_None);

	/** The server's own check: the request goes to the server without the client's check first (online tests). */
	UFUNCTION(Exec)
	void BSEmoteAskServer(FName Id = NAME_None);

	/** The hero's emote (wanted, shown, its phase and clip, rounds, the seat lock, refusals), the wheel and the cursor. */
	UFUNCTION(Exec)
	void BSEmoteState();

	/**
	 * An Error line unless it is so. What: wanted, shown, phase (none once loop sitdown sit situp), refusal (riding,
	 * moving, ...), wheel (open closed), hover (an emote, none), chosen (the wheel's last choice), rounds_over (a number:
	 * rounds of the clip shown so far), refusals_over (a number), pointer (free: the camera holds no button).
	 */
	UFUNCTION(Exec)
	void BSEmoteExpect(const FString& What, const FString& Value);

	/** A test's pointer on the open wheel: on an emote's sector (dance), the middle (centre), past the ring (outside); off gives it back. */
	UFUNCTION(Exec)
	void BSEmoteWheelPoint(FName Where = NAME_None);

	/** A left click through Slate, as a hand's, on an emote's sector of the open wheel (or centre, outside). */
	UFUNCTION(Exec)
	void BSEmoteWheelClick(FName Where = NAME_None);

	/** Every emote of the wheel has its clip on the hero's body (the three of the sit too), and what is left off and why; an Error line for each that has not. */
	UFUNCTION(Exec)
	void BSEmoteCheck();

	/** A test's pointer on the world: foe (the nearest living unit the hero may attack), dead (the nearest dead one),
	 *  ground (the ground before the hero where no body stands in the picture), a name over somebody's head (Ossenka), off (the mouse again). */
	UFUNCTION(Exec)
	void BSCursorOn(const FString& What = TEXT("foe"));

	/** An Error line unless the cursor is this one now (sword, gauntlet); says why and where the pointer is, as shares
	 *  of the picture (for Tools/UI/cursor_proof.py). */
	UFUNCTION(Exec)
	void BSCursorExpect(FName Shape = NAME_None);

private:
	UBSUISubsystem* GetSubsystem() const;
	UBSEmoteComponent* GetEmote() const;
	/** A world point as a desktop point through the player's camera (false behind it). */
	bool WorldToAbsolute(const FVector& World, FVector2f& OutAbsolute) const;
};
