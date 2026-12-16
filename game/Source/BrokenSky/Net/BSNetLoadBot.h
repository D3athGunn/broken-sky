#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "UObject/Object.h"
#include "BSNetLoadBot.generated.h"

class ACharacter;
class APlayerController;
class IBSHeroPawn;
class UBSCombatComponent;
class UBSCombatSubsystem;
class UBSNetLoadGround;

/**
 * The play of one light client of the load test (BSNetLoadEngine): what a player's hands would do, by script.
 *
 * It is the player, not the game. It steers the hero with the movement input a player's keys give, and does
 * everything else through what a player's keys and clicks call on his own machine: the target and the plain attack
 * (UBSCombatComponent::SetTarget, SetAutoAttack), a slot of the action bar (UBSCombatSubsystem::UsePlayerSkill), a
 * trader's window (UBSItemSubsystem::Buy and Sell), the bag (UBSInventoryComponent::UseSlot), a line of chat
 * (UBSChatSubsystem::PostFromPlayer) and the release after a death (UBSCombatSubsystem::ReleasePlayer). On a joined
 * client each of these asks the server, which checks and answers it as it does a player's. It reads the world as the
 * server sent it to this client and nothing else.
 *
 * What it does (-BSLoadPlay=<words>; none or "all": everything; "stand": nothing):
 *   walk    walks: to the map's camps and traders along its roads, or about where it began on a map with no routes
 *   fight   fights the creatures it meets that are not far over its level: target, plain attack, its skills by slot
 *   trade   after a few kills goes to a trader, sells what it took and buys something it can pay for; eats it when hurt
 *   chat    says a line in Zone chat now and then
 *
 * Where its hero stands when the play begins (-BSLoadAt=<word>; none: where the server's own start put him, and he
 * walks from there). Both ask the server by a test's word (-BSNetTests), also again after a death:
 *   crowd   in a ring round the routes' first camp, and he stays at that camp: every client in one fight
 *   spread  at a camp of his own, the client number n at the n-th camp of the routes that has ground (round again when
 *           there are more clients than camps), and he stays there: a player near every camp of the map
 *
 * Where it goes it finds on the ground the host read from the true map (BSNetLoadGround: FBSNetLoadWalk), by the
 * map's routes file (roads, camps, traders). Where the server's world stops its hero although that ground lets him
 * through, it marks the place for every client of its host and goes round.
 */
UCLASS()
class BROKENSKY_API UBSNetLoadBot : public UObject
{
	GENERATED_BODY()

public:
	/** Number: the client's number among the test's. HeroLine: Name,race,sex,class. Play: the words of -BSLoadPlay.
	 *  Lines: what it may say in Zone chat. */
	void Setup(int32 InNumber, const FString& InHeroLine, const FString& InPlay, UBSNetLoadGround* InGround, const TArray<FString>& InLines);

	/** Where its hero stands when the play begins (-BSLoadAt: crowd, spread or nothing), and the level he is made at
	 *  (-BSLoadLevel; 0: as a new hero. Spread: one over his camp's level where that is more). When: the file he waits
	 *  for at the server's start before he goes there (-BSLoadStandWhen; empty: he does not wait). */
	void SetStand(const FString& At, int32 Level, const FString& When);

	/** Each frame of the client's world, after the server's packets were read and before anything of the world ticks:
	 *  says who the hero is as soon as the server can hear it. */
	void AfterPackets(UWorld* World);

	/** Each frame of the client's world, before it ticks: what the player does in this frame. */
	void Steer(UWorld* World, float DeltaSeconds);

	/** The hero's body on this client, once the server sent it. */
	ACharacter* Body(const UWorld* World) const;

	/** One line of what it does now and has done, for the read-out. */
	FString Describe(const UWorld* World) const;

	bool HasHero() const { return bHeroTaken; }

	/** The client has a new world (it joined again, or lost its server): it forgets the last one's hero, way and fight. */
	void ForgetWorld();

private:
	enum class EDo : uint8
	{
		Begin,     // chooses where to go
		Walk,      // goes there
		AtCamp,    // stands at a camp and looks about
		Trade,     // at a trader's
		Dead
	};
	enum class EAim : uint8
	{
		None,
		Camp,
		Trader,
		About      // a place near where it is: a camp's ground, or round where it began
	};

	int32 Number = 0;
	FString HeroLine;
	FString Play;
	bool bWalk = true;
	bool bFight = true;
	bool bTrade = true;
	bool bChat = true;
	TArray<FString> Lines;
	FRandomStream Random;

	/** The ground of the server's map as the host has it, with its routes, or null. */
	UPROPERTY()
	TObjectPtr<UBSNetLoadGround> Ground;

	/** The hero: asked for (how often, and when last), and taken by the server (its player state says so). */
	int32 HeroAsks = 0;
	double HeroAskedAt = -1.0e9;
	bool bHeroTaken = false;

	// ---- where the test puts it
	enum class EStand : uint8 { Start, Crowd, Spread };
	EStand Stand = EStand::Start;
	/** It takes its stand, and plays, only once this file is there (-BSLoadStandWhen; none: at once). */
	FString StandWhen;
	int32 MadeLevel = 0;
	bool bMade = false;
	bool bStands = false;

	// ---- where it is and where it goes
	bool bHomeSet = false;
	FVector2D Home = FVector2D::ZeroVector;
	FVector LastPlace = FVector::ZeroVector;
	EDo Do = EDo::Begin;
	EAim Aim = EAim::None;
	double NextThinkAt = 0.0;
	/** The way it walks: places in order, and the next one. */
	TArray<FVector2D> Path;
	int32 PathAt = 0;
	FVector2D GoalPlace = FVector2D::ZeroVector;
	/** Where it was when it last looked whether it gets on, and how often it did not on this way. */
	double ProgressAt = 0.0;
	FVector2D ProgressFrom = FVector2D::ZeroVector;
	FVector2D LastStuckAt = FVector2D::ZeroVector;
	int32 StuckOnWay = 0;

	// ---- the routes of the map, as this client takes them
	bool bRoutesRead = false;
	/** Indices into the ground's routes. */
	TArray<int32> Camps;
	TArray<int32> Traders;
	TArray<int32> Roads;
	int32 CampAt = 0;
	/** How often it found no way to a camp (by the camp's index among the routes). */
	TMap<int32, int32> CampFails;
	int32 TraderAt = INDEX_NONE;
	double AtCampSince = 0.0;
	double LastFightAt = 0.0;
	double WaitUntil = 0.0;

	// ---- the fight
	TWeakObjectPtr<UBSCombatComponent> Foe;
	double FoeSince = 0.0;
	float WantGap = 120.f;
	double NextKeyAt = 0.0;
	double NextFoeWayAt = 0.0;
	int32 LastSlot = 0;
	TWeakObjectPtr<UBSCombatComponent> Avoid;
	double AvoidUntil = 0.0;
	/** Since when the foe stands beyond the edge of the ground the host has (0: it does not). */
	double EdgeSince = 0.0;

	// ---- the trade
	int32 KillsThisTrip = 0;
	int32 KillsATrip = 3;
	int32 TradeSteps = 0;
	int32 BoughtHere = 0;
	double NextTradeAt = 0.0;
	double LastTradeAt = 0.0;
	TSet<FName> Bought;
	/** What it bought that heals when eaten or drunk: what it eats when hurt. */
	TSet<FName> Food;
	double NextEatAt = 0.0;
	/** Its last ask to eat, until the bag shows it eaten or 3 s pass. */
	FName EatItem;
	int32 EatCountBefore = 0;
	double EatAskedAt = 0.0;

	// ---- the dead
	double NextReleaseAt = 0.0;

	// ---- chat
	double NextSayAt = 0.0;

	// ---- what it has done, for the read-out
	double Walked = 0.0;
	int32 Jumps = 0;
	int32 Stucks = 0;
	int32 NoWays = 0;
	int32 OffGround = 0;
	int32 Fights = 0;
	int32 Kills = 0;
	int32 LostFoes = 0;
	int32 Deaths = 0;
	int32 SkillsUsed = 0;
	int32 SkillsNot = 0;
	int32 SellAsks = 0;
	int32 BuyAsks = 0;
	int32 EatAsks = 0;
	int32 Eaten = 0;
	int32 EatNot = 0;
	int32 TradeVisits = 0;
	int32 Said = 0;

	void Think(UWorld* World, UBSCombatSubsystem& Combat, UBSCombatComponent& Player, ACharacter* Hero, double Now);
	void Move(UWorld* World, UBSCombatSubsystem& Combat, UBSCombatComponent& Player, ACharacter* Hero, IBSHeroPawn& HeroBody, double Now);
	void ReadRoutes(const UBSCombatComponent& Player);
	void TakeStand(UWorld* World, const UBSCombatComponent& Player, const ACharacter* Hero, double Now);
	void Plan(UWorld* World, const UBSCombatComponent& Player, const FVector2D& Here, double Now);
	bool GoTo(const FVector2D& Here, const FVector2D& Place, EAim InAim, double Now);
	void Arrived(UWorld* World, const FVector2D& Here, double Now);
	void TradeStep(UWorld* World, const FVector2D& Here, double Now);
	bool TradeIsDue(UWorld* World, double Now) const;
	void LookForFoe(UBSCombatSubsystem& Combat, UBSCombatComponent& Player, const FVector2D& Here, double Now);
	void PressSkill(UBSCombatSubsystem& Combat, UBSCombatComponent& Player, double Now);
	void Stuck(const FVector2D& Here, const FVector2D& To, double Now);
	bool HasWalk() const;
	static int32 CountInBag(UWorld* World, FName ItemId);
};
