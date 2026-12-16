#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSEmblemCheats.generated.h"

/**
 * A test command for the guild emblem. On the console and in test scripts; a cheat manager
 * extension: there in development builds, gone in shipping. Results go to LogBrokenSky; a check that fails is an
 * Error line.
 */
UCLASS()
class BROKENSKY_API UBSEmblemCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/**
	 * An Error line for each of these that is not so:
	 *  - the hero's bag holds exactly one Guild Emblem, in one slot;
	 *  - it cannot be worn (it has no place on the body and wearing it is refused); he has Tabards guild tabards, worn
	 *    or in the bag (0 for a hero who did the quest now, 1 for one who had his before), and nothing else is in the
	 *    tabard's place;
	 *  - no trader gives anything for it;
	 *  - a try to throw it out of its slot is refused, and it lies there afterwards;
	 *  - its tooltip, as the interface builds it, says whose banner the hero stands under, word for word ("You are a
	 *    member of <guild>.", or "You are in no guild now."), and that it is kept; the line holds the asked guild's own
	 *    name between its marks, put together here from the name the test gave (a formatter that lost the name would
	 *    agree with itself); and when the pointer is on the emblem, the tooltip on the screen says the same. With
	 *    Shown 1 the emblem's tooltip MUST be on the screen (none, or another's, is an Error: the judge's second read).
	 *    Guild is the guild's name with underscores for its spaces ("none": he is in no guild).
	 */
	UFUNCTION(Exec)
	void BSEmblemExpect(const FString& Guild, int32 Tabards = 0, int32 Shown = 0);

	/**
	 * What the hero wears, in every place of his body: "remember" keeps it, "same" is an Error line unless he wears
	 * the same things in the same places now (the quest must give no clothing: neither into the bag nor straight onto
	 * him, in the tabard's place or in any other. The judge's second read).
	 */
	UFUNCTION(Exec)
	void BSEmblemWorn(FName What);
};
