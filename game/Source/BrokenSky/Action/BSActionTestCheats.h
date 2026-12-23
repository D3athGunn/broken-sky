#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSActionTestCheats.generated.h"

/** Words only the action combat's own test uses (Tools/Tests/action_combat.txt); play uses UBSActionCheats. */
UCLASS(NotBlueprintable)
class UBSActionTestCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** The nearest foe strikes the player now. */
	UFUNCTION(Exec)
	void BSActStruck(float Factor = 1.f);
	/** Write where his toes and he are at every frame, for so many seconds (the log's "Feet:" lines). */
	UFUNCTION(Exec)
	void BSActFeet(float Seconds);
	/** Turn the camera so many degrees from where it looks. */
	UFUNCTION(Exec)
	void BSActTurn(float Degrees);
	/** Turn the nearest foe to face the player: one just spawned may stand with his back to him. */
	UFUNCTION(Exec)
	void BSActFace();
	/** Take the first (1) or the second (2) weapon in hand, if it is not there. */
	UFUNCTION(Exec)
	void BSActSlot(int32 Place);
	/** Put a learned skill on a key, 1 to 5; "none" clears it. */
	UFUNCTION(Exec)
	void BSActKey(int32 Key, FName SkillId);
	/** Learn every active of the weapon in his hands. */
	UFUNCTION(Exec)
	void BSActSkills();
	/** What a light attack comes to on average with what is learned: "none" keeps it, "more" fails unless it is a tenth more than what was kept, and a number (1.08) unless it is so many times that. */
	UFUNCTION(Exec)
	void BSActPower(const FString& What);
	/** The rules for a hundred against a hundred. whole N: so many of the foes round him are not hurt (a blow may have killed the others). holds: each hold on him is half
	 *  as long as the last, and after the third none takes. grit 0/1: a stun does not take / does. */
	UFUNCTION(Exec)
	void BSActRule(const FString& What, int32 Number = 0);
	/** Move the mouse so many counts, through the game's own input, and keep where he looks (BSActCheck turned). */
	UFUNCTION(Exec)
	void BSActMouse(float Right, float Up = 0.f);
	/** Fail unless: turned, he looks at least Value degrees from where he did at BSActMouse; held, the nearest foe cannot move; skill <id> is learned; key <1-6> waits; head, the last blow met the head; tally, counts it if it did, and heads, at least Value were counted; part, less than Value of his health is gone since BSActMark but some is. */
	UFUNCTION(Exec)
	/** Look at him from outside, his own aim unchanged: degrees round from his front to his left, and how far, cm; 0 far: his own camera again; under 0: that far from his hands. */
	void BSActView(float Degrees = 0.f, float Far = 0.f, float Up = 0.f, float Wide = 40.f);

	UFUNCTION(Exec)
	void BSActCheck(const FString& What, const FString& Value = TEXT(""));

private:
	double KeptPower = 0.0;
	float KeptYaw = 0.f;
	int32 KeptHeads = 0;
};
