#pragma once

#include "CoreMinimal.h"
#include "BSAIPlayerTypes.h"

class FBSRouteGraph;
class FJsonObject;
class FJsonValue;

/** Everything the population needs to know about its heroes, read from the design data at start. */
struct BROKENSKY_API FBSAIPlayerData
{
	TArray<FBSAIRosterEntry> Roster;
	TMap<FName, FBSAIArchetype> Archetypes;
	/** Place id to share of the population, if the design names them (else the settings' PlaceShares). */
	TMap<FName, float> PlaceShares;
	/** How many are online at once, if the design says (population.concurrent); 0 if not. */
	int32 Concurrent = 0;
	TArray<FBSAIGroupBehaviour> Groups;
	TMap<FName, FBSAIReactionTuning> Reactions;
	/** Where the roster came from, for the log. */
	FString RosterSource;
	bool bTestRoster = false;

	const FBSAIArchetype* FindArchetype(FName Id) const;
};

/** A guild of the design (ai_players.json "guilds"), as the Bannerhouse's ledger lists it. */
struct FBSAIGuildSpec
{
	FName Id;
	FString Name;
	FString Motto;
	/** Its colours and its emblem in the design's words ("green and cream", "five hands round a bowl"). */
	FString Colour;
	FString Emblem;
	/** How many of the roster carry it. */
	int32 Members = 0;
};

/**
 * Readers of the JSON the game takes at start (Content/BrokenSky/Data, filled by Tools/AIPlayers/sync_data.py)
 * and the builders of what stands in for it on a test level. The readers take the design files as they are.
 */
namespace BSAIPlayerDataIO
{
	/** Content/<DataFolder>/<File>, absolute. */
	BROKENSKY_API FString DataPath(const FString& File);

	BROKENSKY_API TSharedPtr<FJsonObject> LoadJsonObject(const FString& Path, FString& OutError);

	/** design/ai_players.json: archetypes, routines and the roster. False if the file is missing or has no roster. */
	BROKENSKY_API bool LoadRoster(const FString& Path, FBSAIPlayerData& OutData, FString& OutError);

	/** The roster's names with a space in them ("Sir Loaf"). The file is read once, at the first question, in any world:
	 *  a client joined to a server runs no crowd, and its player can still whisper to one of them. */
	BROKENSKY_API const TArray<FString>& NamesOfSeveralWords();

	/** design/ai_players.json "guilds": each guild's name, motto, colours in words, emblem in words and how many of the roster are in it. */
	BROKENSKY_API void LoadGuilds(const FString& Path, TArray<FBSAIGuildSpec>& OutGuilds);

	/** The built-in kinds of player. They also stand in for an archetype the design names but does not describe. */
	BROKENSKY_API void AddDefaultArchetypes(FBSAIPlayerData& InOutData);

	/** TEST DATA: the six names of the kit's list and "Tester ..." heroes, for a level without the design files. */
	BROKENSKY_API void BuildTestRoster(FBSAIPlayerData& OutData, int32 Count);

	/**
	 * The zone's routes from Tools/Zone/zone_plan.json (roads, places, cliff edges), with the terrain's own
	 * road points and ground heights from zone_data.json when that file is there, and the design's
	 * places.json for the spots. False if the zone plan cannot be read.
	 */
	BROKENSKY_API bool BuildZoneGraph(FBSRouteGraph& OutGraph, const FString& ZonePlanPath, const FString& ZoneDataPath, const FString& PlacesPath, FRandomStream& Random, FString& OutError);

	/**
	 * TEST DATA: a village square, a stable, a road loop past a camp and a watchtower post to a far court, on
	 * L_Dev's flat floor. The places carry the design's ids, names and named spots when places.json is there,
	 * and every design place the floor has no room for stands in for by its region, so the design's routines run.
	 */
	BROKENSKY_API void BuildTestGraph(FBSRouteGraph& OutGraph, const FString& PlacesPath, FRandomStream& Random);

	/** Spots to stand at for a place that has none in the data: a loose ring of idle spots and a talking circle or two. */
	BROKENSKY_API void AddGeneratedSpots(FBSRouteGraph& InOutGraph, int32 PlaceIndex, int32 IdleCount, int32 GatherCount, FRandomStream& Random);

	/** A mount id of the design (riding_horse) as the stable names it (RidingHorse). */
	BROKENSKY_API FName MountIdFromDesign(const FString& Word);

	BROKENSKY_API bool ParseActivity(const FString& Word, EBSAIActivity& OutActivity);
}
