#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSHandWorkCheats.generated.h"

/**
 * Test commands for the hero's hands at work in the world (AN; BSHandWork.h). On the console and in test scripts; a cheat
 * manager extension: there in development builds, gone in shipping. Results go to LogBrokenSky; a check that fails is an
 * Error line. (BSHandsDo and its like are another thing: the player's own hands on his keys, hands_free.txt.)
 */
UCLASS()
class BROKENSKY_API UBSHandWorkCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/**
	 * Every thing a quest names, every creature a quest has the hero find, and every step of a quest where something goes
	 * from hand to hand, with its clip; an Error line for one the hero uses and no row of hand_work.json covers, and for a
	 * row whose clip his body does not have.
	 */
	UFUNCTION(Exec)
	void BSHandWorkList();

	/** The hero's last work was for this row: it was played to its end, the hand was there (within MaxCm of the place),
	 *  his boots did not slide, no finger went into the ground, and the clip took no more than a second. */
	UFUNCTION(Exec)
	void BSHandWorkExpect(FName Row, float MaxCm = 3.f);

	/** Remember how often his hands have begun so far... */
	UFUNCTION(Exec)
	void BSHandWorkMark();

	/** ...and an Error line if they have begun again since, or work now. */
	UFUNCTION(Exec)
	void BSHandWorkExpectNone();

	/** His last work was cut short, and by this: moved, hit, taken, again. It is over within half a second of the cut. */
	UFUNCTION(Exec)
	void BSHandWorkExpectCut(FName Why);

	/** He works now (1), or not (0). */
	UFUNCTION(Exec)
	void BSHandWorkBusy(int32 Working = 1);

	/** This machine saw another hero (underscores for spaces) play this clip, with his hand at the place, and end it so (done;
	 *  moved: it was cut short there too; "moved,done": either, where the word of the cut may come too late). None: it saw no clip of his since BSHandWorkMark. */
	UFUNCTION(Exec)
	void BSHandWorkExpectSeen(const FString& Hero, FName Clip, float MaxCm = 4.f, FName Ended = TEXT("done"));

	/** Asked for this row now, his hands do not begin, and nothing else of his changes (on a mount, in a glide, in the water). */
	UFUNCTION(Exec)
	void BSHandWorkExpectRefused(FName Row);

	/** A row's clip with nothing there: its place is so far ahead of him (0: as far as the clip goes). For films. */
	UFUNCTION(Exec)
	void BSHandWorkPlay(FName Row, float Forward = 0.f);

	/** 1: the clips alone, without the hands brought to the place (to see what that does); 0: as the game is. */
	UFUNCTION(Exec)
	void BSHandWorkNoReach(int32 On = 1);

	/** 1: the heroes' bones are posed although nothing draws them (a test with no graphics, -nullrhi, measures the hands all
	 *  the same); 0: the body's own way. The hero's here, and every hero's who is near him now. */
	UFUNCTION(Exec)
	void BSHandWorkPose(int32 On = 1);

	/** The last work of his hands and why the last press played nothing, in the log. */
	UFUNCTION(Exec)
	void BSHandWorkReport();

private:
	int32 Marked = 0;
	double MarkedAt = 0.0;
	/** Each hero's clip that a BSHandWorkExpectSeen has looked at last (its report's clock). */
	TMap<FString, double> SeenChecked;
	/** Each body's update-rate optimisation and when its pose is ticked, as they were before BSHandWorkPose 1. */
	TMap<TWeakObjectPtr<class USkeletalMeshComponent>, TPair<bool, uint8>> PoseBefore;
};
