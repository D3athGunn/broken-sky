#pragma once

#include "CoreMinimal.h"

class AActor;
class APawn;
class APlayerState;
class UWorld;

/** The party rules single player and online share. */
struct BROKENSKY_API FBSPartyRules
{
	/** At most this many in single player's party, the player among them (his own frame and the four under it,
	 *  ui_layout.json "hud.party"). */
	static constexpr int32 MostMembers = 5;

	/** At most this many in a group of players online, its leader and the AI players who fill it among them. */
	static constexpr int32 MostOnline = 6;
};

/**
 * What other systems ask of the parties of real players online, with no tie to the party code's classes (the rule of
 * no Casts): the server's party subsystem (Party/BSPartySubsystem.h) answers it for its world. Single player has no
 * answers: every question there is answered "no" or "none".
 */
class IBSPartyAnswers
{
public:
	virtual ~IBSPartyAnswers() = default;

	/** Are A and B of one party? Each is a player's controller or the hero he plays. */
	virtual bool AreTogether(const AActor* A, const AActor* B) const = 0;

	/** The heroes of the party of the one given (a controller or a hero), in the party's order, his own among them,
	 *  each this near Where. None if he is in no party. */
	virtual void MembersNear(const AActor* Of, const FVector& Where, float Radius, TArray<AActor*>& OutHeroes) const = 0;

	/** Who of Takers (heroes of Of's party who share a kill) takes its loot: the first of them in the party's order from
	 *  its turn on, after whom the turn goes on. An index into Takers; 0 if Of is in no party. */
	virtual int32 PickLooter(const AActor* Of, const TArray<AActor*>& Takers) = 0;

	/** Is this the hero of one of the server's AI players, who fill places in players' parties and take nothing from a
	 *  kill? Whether he is in a party at this moment or not: between his leaving one and the crowd's taking his unit back
	 *  he still strikes. (MembersNear knows the party he is in, and names its players only.) */
	virtual bool IsFiller(const AActor* Hero) const = 0;
};

/** One party of players and the AI players who fill it, as the server's parties tell it to the crowd (IBSPartyFillers). */
struct FBSFilledParty
{
	/** The party's number on the server (above 0). */
	int32 Id = 0;

	/** The heroes of its players on the server, the leader's first (a player with no hero now: null). */
	TArray<TWeakObjectPtr<APawn>> Heroes;

	/** Its fillers, by the crowd's numbers for them. */
	TArray<int32> Fillers;
};

/** What a party's frame shows of a filler. */
struct FBSFillerState
{
	FString Name;
	FName RaceId;
	FName ClassId;
	bool bFemale = false;
	int32 Level = 1;
	float Health = 0.f;
	float MaxHealth = 0.f;
	bool bDead = false;
	FVector Place = FVector::ZeroVector;
	/** His hero's player state (a bot's); none while he has no body. */
	APlayerState* State = nullptr;
};

/**
 * Who fills a party's free places on a server (piece Z): the crowd of AI players (UBSAIPlayerSubsystem) answers it for
 * its world; the server's parties ask, with no tie to its class. Who is in which party is the parties' to say alone:
 * the crowd is told (SetParties), and has its AI players follow and fight there. Game thread only.
 */
class IBSPartyFillers
{
public:
	virtual ~IBSPartyFillers() = default;

	/** The number of the AI player whose hero this is, or of that name (letters' case aside); INDEX_NONE: none. */
	virtual int32 FindFiller(const AActor* Hero, const FString& Name) const = 0;

	/** He may join a player's party now (in the realm, not on his way out of it, not in the air). */
	virtual bool MayFill(int32 Filler) const = 0;

	/** He is in the realm and stays (a filler for whom this is no longer so leaves his party). */
	virtual bool StaysHere(int32 Filler) const = 0;

	/** The one nearest to this hero who may fill a place; INDEX_NONE: nobody. */
	virtual int32 PickFiller(const APawn* Near) const = 0;

	/** Every party that has fillers, as it is now: the crowd's AI players follow and fight by it from here on. False: not
	 *  now (the crowd is at work for one of them); to be told again. */
	virtual bool SetParties(const TArray<FBSFilledParty>& Parties) = 0;

	/** He follows and fights in that party now (after SetParties: one who could not is not in it). */
	virtual bool Fills(int32 Filler, int32 PartyId) const = 0;

	virtual bool DescribeFiller(int32 Filler, FBSFillerState& Out) const = 0;
};

/** Asking the parties of a world (see IBSPartyAnswers). Game thread only. */
struct BROKENSKY_API FBSPartyQuestion
{
	/** The party code of that world answers from now on (null: nobody does). */
	static void SetAnswers(const UWorld* World, IBSPartyAnswers* Answers);

	/** The crowd of that world fills its parties' places from now on (null: nobody does). */
	static void SetFillers(const UWorld* World, IBSPartyFillers* Fillers);
	static IBSPartyFillers* GetFillers(const UWorld* World);

	static bool AreTogether(const UWorld* World, const AActor* A, const AActor* B);
	static void MembersNear(const UWorld* World, const AActor* Of, const FVector& Where, float Radius, TArray<AActor*>& OutHeroes);
	static int32 PickLooter(const UWorld* World, const AActor* Of, const TArray<AActor*>& Takers);
	static bool IsFiller(const UWorld* World, const AActor* Hero);

	/** UBSPartySettings::KillShareRadius: how near a creature a member must be to share its kill. */
	static float KillShareRadius();
};
