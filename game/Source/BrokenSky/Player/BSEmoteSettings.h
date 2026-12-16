#pragma once

#include "CoreMinimal.h"
#include "BSText.h"
#include "Engine/DeveloperSettings.h"
#include "BSEmoteSettings.generated.h"

/**
 * A hero's emotes (BSEmoteComponent): when one may begin, what ends it, and the short red lines of a refusal. Text in
 * Config/DefaultGame.ini, [/Script/BrokenSky.BSEmoteSettings]. Speeds are centimetres a second, times seconds.
 *
 * Which emotes there are comes from the design: Content/BrokenSky/Data/lines.json, "emotes" (the chat's /wave), and
 * the clip each plays from hero_clips.json (A_Hero_Wave; whether it loops and how long it lasts). The wheel's own list
 * is the interface's (BSUISettings, EmoteWheel).
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: emotes"))
class BROKENSKY_API UBSEmoteSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSEmoteSettings* Get() { return GetDefault<UBSEmoteSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// ---------------------------------------------------------------- when one begins and ends

	/** On the machine that moves the hero, an emote is refused over this speed, and one that plays ends when he goes
	 *  faster than this or is told to move at all (a key, a test's drive). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm/s"))
	float MoveStopSpeed = 20.f;

	/** The server's own check of another machine's hero (online): his speed there comes from the moves his client sent
	 *  and lags them a little, so it is allowed more before it refuses an emote or ends one. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "cm/s"))
	float ServerMoveStopSpeed = 100.f;

	/** An emote that plays once is ended by the server this long after its clip's own length (the clip's end on the
	 *  machines that draw it comes first; a dedicated server draws nothing and counts the clip's seconds). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float OnceSlackSeconds = 0.1f;

	/** For this long after a clip begins, the check that it still plays is not made (the clip is still blending in). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float ClipGraceSeconds = 0.25f;

	/** Online, on a machine that only watches him: an emote that loops lost his body to another clip while the server still
	 *  has him in it. It is shown again after this long, and each further time after twice as long (at most 8 s). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0.1", Units = "s"))
	float ShowAgainSeconds = 0.5f;

	/** A wish to move this strong (of 1, the stick or the keys' full push) is a move: it refuses an emote and ends one. */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", ClampMax = "1"))
	float MoveIntentLeast = 0.1f;

	/** The emote wheel: for this long after X opens it, a released X is not yet read (the press is still arriving). */
	UPROPERTY(EditAnywhere, Config, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float WheelReleaseGraceSeconds = 0.3f;

	// ---------------------------------------------------------------- the clips

	/** The emote that sits down on the ground: SitDown, then Sit until he moves, then SitUp (the seat locks him for the
	 *  three, as a quest's seat does; a move key while he sits stands him up first). */
	UPROPERTY(EditAnywhere, Config, Category = "Clips")
	FName SitEmote = TEXT("sit");

	UPROPERTY(EditAnywhere, Config, Category = "Clips")
	FName SitDownClip = TEXT("SitDown");

	UPROPERTY(EditAnywhere, Config, Category = "Clips")
	FName SitLoopClip = TEXT("Sit");

	UPROPERTY(EditAnywhere, Config, Category = "Clips")
	FName SitUpClip = TEXT("SitUp");

	/** Seconds an emote's clip takes to come in and to let go. */
	UPROPERTY(EditAnywhere, Config, Category = "Clips", meta = (ClampMin = "0", Units = "s"))
	float BlendInSeconds = 0.15f;

	UPROPERTY(EditAnywhere, Config, Category = "Clips", meta = (ClampMin = "0", Units = "s"))
	float BlendOutSeconds = 0.2f;

	/** The sit's own joins: SitDown hands over to the Sit loop this long before its end, blending for this long, and
	 *  SitUp comes in over the loop as fast. */
	UPROPERTY(EditAnywhere, Config, Category = "Clips", meta = (ClampMin = "0", Units = "s"))
	float SitJoinSeconds = 0.1f;

	// ---------------------------------------------------------------- the red line of a refusal

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString RidingText = BSLOC("You cannot do that while riding");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString GlidingText = BSLOC("You cannot do that while gliding");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString SwimmingText = BSLOC("You cannot do that while swimming");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString SeatedText = BSLOC("You cannot do that while seated");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString DeadText = BSLOC("You are dead");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString CastingText = BSLOC("You are busy");

	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString MovingText = BSLOC("You cannot do that while moving");

	/** In the air, an emote the game does not know, a body with no such clip. */
	UPROPERTY(EditAnywhere, Config, Category = "Refusals")
	FString CannotText = BSLOC("You cannot do that now");
};
