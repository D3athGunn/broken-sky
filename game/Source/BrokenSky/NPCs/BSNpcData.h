#pragma once

#include "CoreMinimal.h"
#include "BSNpcTypes.h"

class FJsonObject;

/** One prepared line of a person, a race or a role. */
struct FBSNpcLine
{
	FName Id;
	EBSNpcLineKind Kind = EBSNpcLineKind::Greeting;
	FString Text;
	/** The world's state it needs (beacon_dark, beacon_lit, lamb_missing, lamb_home, hero_arrives, player_flew_home);
	 *  none or "always" fits any. */
	FName When;
	/** What it answers (purchase, glider_overhead, ...), for a react line. */
	FName Trigger;
};

struct FBSNpcTalkLine
{
	FName Speaker;
	FString Text;
};

/** Two people talking to each other (lines.json "talks"), or a told piece (its "scenes"). */
struct FBSNpcTalk
{
	FName Id;
	FName Place;
	FName When;
	TArray<FBSNpcTalkLine> Lines;
	double LastPlayed = -1.e9;
};

/** A place of the design: what the people's readers need of it. */
struct FBSNpcPlace
{
	FName Id;
	FString Name;
	FName Region;
	FVector2D Pos = FVector2D::ZeroVector;
	float Radius = 0.f;
};

/** Where the level's layout stands a person, when it differs from the design (a door instead of an interior). */
struct FBSNpcSpot
{
	FVector2D Pos = FVector2D::ZeroVector;
	float Yaw = 0.f;
	bool bHasYaw = false;
	/** The height of the floor they stand on, when the ground under the open sky is not it (a bridge, a wall walk). */
	float Height = 0.f;
	bool bHasHeight = false;
};

/** A body of a person's own (npc_bodies.json): the mesh to wear in place of the hero's body of their race and sex. */
struct FBSNpcBody
{
	FSoftObjectPath Mesh;
	float Scale = 1.f;
	/** -1: for any body of the person; 0: for a man's body; 1: for a woman's (a role with several bodies has a row for each). */
	int32 Sex = -1;
	/** None: for a body of any people; else only for one of this people (a role anyone fills: quests-002's onlookers). */
	FName Race;
};

/**
 * Everything the people need, read at start from Content/BrokenSky/Data: the design's npcs.json, lines.json
 * (its "npc" list, "talks" and "scenes") and places.json as they are written, and npc_spots.json, the
 * standing places of the level's layout (Tools/Quests/sync_data.py writes it from the village lane's layout).
 */
struct BROKENSKY_API FBSNpcData
{
	bool bLoaded = false;

	TArray<FBSNpcSpec> Npcs;
	TMap<FName, int32> NpcIndex;
	TMap<FName, FBSNpcSpot> Spots;
	/** Places for a role's second and further bodies, in order (the second gate guard). */
	TMap<FName, TArray<FBSNpcSpot>> SpotsAlso;
	TMap<FName, FBSNpcPlace> Places;
	/** By person's id; empty until the hero lane's npc_bodies.json is there. */
	TMap<FName, TArray<FBSNpcBody>> Bodies;

	/** The body of their own for a person: the row for their sex if there is one, else the row for any. Null: the hero's body of the race and sex. */
	const FBSNpcBody* FindBody(FName NpcId, bool bFemale, FName RaceId = NAME_None) const;

	TMap<FName, TArray<FBSNpcLine>> LinesByNpc;
	TMap<FName, TArray<FBSNpcLine>> LinesByRace;
	TMap<FName, TArray<FBSNpcLine>> LinesByRole;

	TArray<FBSNpcTalk> Talks;
	TMap<FName, FBSNpcTalk> Scenes;

	/** What was read, for the log. */
	FString Summary;

	/** Read everything. False if npcs.json is missing or empty; the other files may be missing (people then stand silent). */
	bool Load(FString& OutError);

	const FBSNpcSpec* FindNpc(FName Id) const;

	static FString DataPath(const FString& File);
	static TSharedPtr<FJsonObject> LoadJson(const FString& Path, FString& OutError);
	static bool ParseKind(const FString& Word, EBSNpcLineKind& OutKind);
	static const TCHAR* KindWord(EBSNpcLineKind Kind);
};
