#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSTravelCheats.generated.h"

class APawn;
class UBSTravelSubsystem;

/**
 * The test commands of fast travel (travel-001; Tools/Tests/travel_*.txt), on the console and in test scripts, in
 * development builds (a packaged one too; a joined client after EnableCheats). Checks write a line that ends in PASS, or
 * an Error line that ends in FAIL. The player's own hero is the one asked.
 */
UCLASS()
class BROKENSKY_API UBSTravelCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call every frame. */
	static void RegisterWithCheatManagers();

	/** Every destination: its sign, its arrival, whether its sign is in the level, unlocked for him, how far. */
	UFUNCTION(Exec)
	void BSTravelList();

	/** Stand Metres from the sign's post on the side of its board (the way), facing the post; Turn walks round it. On a
	 *  joined client the server puts him there (BSNetPlace). */
	UFUNCTION(Exec)
	void BSTravelGo(FName DestinationId, float Metres = 2.f, float Turn = 0.f);

	/** As F at the sign in his reach: the map opens with every destination. */
	UFUNCTION(Exec)
	void BSTravelOpen();

	/** As a click on the destination's mark on the open map (the map of a sign); with no map of a sign open, the trip is
	 *  asked for as the click would (checked on his machine first). */
	UFUNCTION(Exec)
	void BSTravelTo(FName DestinationId);

	/** What a cheater could send: the request straight to the server (no check of his client's). */
	UFUNCTION(Exec)
	void BSTravelAsk(FName DestinationId);

	/** 1: a trip brings the loading screen although the run has it switched off (the online test's clients). */
	UFUNCTION(Exec)
	void BSTravelForceCover(int32 On = 1);

	/** Unlock it for him (all: every one), where the rules run. */
	UFUNCTION(Exec)
	void BSTravelUnlock(FName DestinationId);

	/** Every destination locked again but the open ones (where the rules run and on his machine). */
	UFUNCTION(Exec)
	void BSTravelLock();

	/** One line about him: unlocked, the sign in reach, the last trip and refusal. */
	UFUNCTION(Exec)
	void BSTravelStatus();

	/** The script's later lines wait until he has arrived so many times in all and no trip of his is under way, and the
	 *  loading screen is gone, at most Most seconds; an Error line with FAIL when it gives up. */
	UFUNCTION(Exec)
	void BSTravelWait(int32 Arrivals = 1, float Most = 30.f);

	/** The script's later lines wait until this machine has shown so many trips' vanishing and arriving (another player's
	 *  trip), at most Most seconds. */
	UFUNCTION(Exec)
	void BSTravelWaitFlashes(int32 Count = 1, float Most = 30.f);

	/**
	 * A PASS line if it is so, else an Error line with FAIL. What:
	 *  at (a destination: his feet within 2 m of its arrival point, across, and 1.5 m up or down),
	 *  facing (a destination: his body, his facing and the camera within 10 degrees of its arrival's yaw),
	 *  refused (the last refusal: none nohero nosign dead fight far locked here busy air; "fight,2": and it was his second),
	 *  arrivals (exactly so many trips ended where he arrived), last ("from,to": the last trip's sign and destination),
	 *  unlocked (so many destinations open to him, the ones open from the start too), has / lacks (a destination),
	 *  map (1: the map is open at a sign; 0: it is not), prompt (1: the prompt is "Fast travel"),
	 *  marks (so many signs on his map), dim (so many of them faded: not reached), inlevel (so many signs in the level),
	 *  painted (so many boards painted with their name), words ("travel_x,Words": the words on its board),
	 *  mounted (0 1), travelling (0 1), loading (0 1: the loading screen is up), flashes (exactly so many shown here),
	 *  gotoff (0 1: he got off a mount on the last trip).
	 */
	UFUNCTION(Exec)
	void BSTravelExpect(const FString& What, const FString& Value);

private:
	APawn* GetHero() const;
	UBSTravelSubsystem* GetTravel() const;
	void Verdict(const FString& Line, bool bPass) const;
};
