#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSTravelSettings.generated.h"

/**
 * Fast travel between the settlements' signs (task travel-001, 2 Dec 2026). Text in Config/DefaultGame.ini,
 * [/Script/BrokenSky.BSTravelSettings]; the rules are in UBSTravelSubsystem, the destinations and their signs in
 * TravelFile (written by Tools/Travel/make_travel.py, with the reach and the unlocking distance). These are how a trip
 * looks and sounds, and the server's slack.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: fast travel"))
class BROKENSKY_API UBSTravelSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSTravelSettings* Get() { return GetDefault<UBSTravelSettings>(); }

	/** The destinations, in the combat's data folder. */
	UPROPERTY(EditAnywhere, Config, Category = "Data")
	FString TravelFile = TEXT("travel.json");

	// ------------------------------------------------------------------ the sign's painted name

	/** The board's material slot (the sign's mesh, SourceArt/Travel): it takes NameMaterial with the place's name. */
	UPROPERTY(EditAnywhere, Config, Category = "Sign")
	FName NameSlot = TEXT("M_Village_TravelName");

	/** The board's material: wood with the name painted over it where its texture NameParameter is light. */
	UPROPERTY(EditAnywhere, Config, Category = "Sign")
	FSoftObjectPath NameMaterial = FSoftObjectPath(TEXT("/Game/BrokenSky/Environment/Travel/M_Travel_SignName.M_Travel_SignName"));

	UPROPERTY(EditAnywhere, Config, Category = "Sign")
	FName NameParameter = TEXT("Name");

	/** The name's picture, in pixels: the board's shape (1.2 by 0.4 m). */
	UPROPERTY(EditAnywhere, Config, Category = "Sign", meta = (ClampMin = "64"))
	FIntPoint NameSize = FIntPoint(960, 320);

	/** The interface's type whose face paints the name (Cinzel, with the second alphabet's face where it has none of its own). */
	UPROPERTY(EditAnywhere, Config, Category = "Sign")
	FName NameType = TEXT("banner.zone");

	/** The name's letters at most this share of the picture's height, and the share of its width they may fill (a long
	 *  name in another language is made smaller, never cut). */
	UPROPERTY(EditAnywhere, Config, Category = "Sign", meta = (ClampMin = "0.1", ClampMax = "1"))
	float NameHeightShare = 0.44f;

	UPROPERTY(EditAnywhere, Config, Category = "Sign", meta = (ClampMin = "0.1", ClampMax = "1"))
	float NameWidthShare = 0.86f;

	// ------------------------------------------------------------------ the trip

	/** The screen goes dark over this long before the loading screen's picture comes; the loading screen's own fade-in follows, and its fade-out when he has arrived. */
	UPROPERTY(EditAnywhere, Config, Category = "Trip", meta = (ClampMin = "0", Units = "s"))
	float DarkSeconds = 0.45f;

	/** The longest the loading screen waits for the world at the destination before it lifts anyway. */
	UPROPERTY(EditAnywhere, Config, Category = "Trip", meta = (ClampMin = "1", Units = "s"))
	float MaxWaitSeconds = 20.f;

	/** A trip of a joined client that the server has not answered after this long is given up (the screen lifts). */
	UPROPERTY(EditAnywhere, Config, Category = "Trip", meta = (ClampMin = "1", Units = "s"))
	float AnswerSeconds = 8.f;

	/** The effect where a traveller leaves and where he arrives, seen by everybody (a row of effects.json; a stand-in
	 *  until lane fx makes the trip's own), and its strength. None: no effect. */
	UPROPERTY(EditAnywhere, Config, Category = "Trip")
	FName VanishEffectRow = TEXT("level_up_column");

	UPROPERTY(EditAnywhere, Config, Category = "Trip")
	FName AppearEffectRow = TEXT("level_up_column");

	UPROPERTY(EditAnywhere, Config, Category = "Trip", meta = (ClampMin = "0"))
	float EffectStrength = 0.6f;

	/** A traveller stands on open ground within this of his destination's point, clear of everybody. */
	UPROPERTY(EditAnywhere, Config, Category = "Trip", meta = (ClampMin = "0", Units = "cm"))
	float ArriveSearchCm = 600.f;

	// ------------------------------------------------------------------ sounds

	/** The interface's sounds: the map opened at a sign, a destination unlocked, a trip begun, a refusal. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName OpenSound = TEXT("window_open");

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName UnlockSound = TEXT("quest_objective");

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName TravelSound = TEXT("click");

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FName RefuseSound = TEXT("error");

	// ------------------------------------------------------------------ the rules' slack

	/** How often every hero is looked at for a sign he comes near the first time (it unlocks). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0.05", Units = "s"))
	float FoundCheckSeconds = 0.25f;

	/** The server takes a trip from a hero whose feet are this much farther from a sign than the data's reach (his
	 *  position on the server lags a little behind his own screen). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float ServerReachSlack = 150.f;

	/** A hero's feet within this height of the sign's foot may use it. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float ReachHeight = 300.f;

	/** The map opened at a sign closes when he walks this much farther from it than the reach. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm"))
	float LeaveSlack = 250.f;
};
