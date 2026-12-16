#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BSPartySettings.generated.h"

/**
 * Parties of real players online (stage 7's parties, piece G). Text in Config/DefaultGame.ini,
 * [/Script/BrokenSky.BSPartySettings]; nothing there yet, these are the values. Distances are centimetres, times
 * seconds. Single player's party of AI players reads none of it.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: parties online"))
class BROKENSKY_API UBSPartySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSPartySettings* Get() { return GetDefault<UBSPartySettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** A creature's kill is shared by the members of its owner's party alive and this near it when it dies (the
	 *  rule of 3 Dec 2026, its first value 100 m). The owner himself always has his share. */
	UPROPERTY(EditAnywhere, Config, Category = "Kills", meta = (ClampMin = "0", Units = "cm"))
	float KillShareRadius = 10000.f;

	/** How often the server sends each member the numbers of his party's frames (level, health, place). */
	UPROPERTY(EditAnywhere, Config, Category = "Frames", meta = (ClampMin = "0.05", Units = "s"))
	float FrameSendSeconds = 0.25f;

	/** At most this many party requests a player may send in a second, after a burst of PartyRequestBurst. */
	UPROPERTY(EditAnywhere, Config, Category = "Requests", meta = (ClampMin = "0.1"))
	float PartyRequestsPerSecond = 2.f;

	UPROPERTY(EditAnywhere, Config, Category = "Requests", meta = (ClampMin = "1"))
	int32 PartyRequestBurst = 6;

	/** After a "no", or after the leader put him out, a player can ask the same one again only so much later: nobody fills
	 *  another's screen with questions (14 Dec 2026). 0: at once. */
	UPROPERTY(EditAnywhere, Config, Category = "Requests", meta = (ClampMin = "0", Units = "s"))
	float AskAgainSeconds = 30.f;

	/** A party whose places are not all taken is filled with AI players by the server itself, one at a time,
	 *  FillAfterSeconds after the last player joined or left it (a player in no party is left alone). Off: an AI player comes only when the leader
	 *  asks him (by his target, or by name), as one asks a player. (Piece Z, 12 Dec 2026: AI players fill the places.) */
	UPROPERTY(EditAnywhere, Config, Category = "Fillers")
	bool bFillByItself = false;

	UPROPERTY(EditAnywhere, Config, Category = "Fillers", meta = (ClampMin = "0", Units = "s"))
	float FillAfterSeconds = 20.f;

	/** On a server started for tests only (-BSNetTests): a party holds at most this many, from 2 to one under the
	 *  rule's (a test of two players can fill one). 0, or anything else: the rule's own, FBSPartyRules::MostOnline. */
	UPROPERTY(EditAnywhere, Config, Category = "Tests", meta = (ClampMin = "0", ClampMax = "6"))
	int32 MostMembersForTests = 0;
};
