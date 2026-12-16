#pragma once

#include "CoreMinimal.h"
#include "BSTypes.h"
#include "BSAIPlayerTypes.generated.h"

class ABSHeroCharacter;

/** How much of an AI player is simulated. */
UENUM(BlueprintType)
enum class EBSAISimLevel : uint8
{
	/** Near the player: a body with physics, steering among others, reactions. */
	Full,
	/** In sight but far: a body that slides along its route, no physics, no reactions. */
	Cheap,
	/** Out of sight: no body. Its place on its route is still counted, for the map and the head counts. */
	Abstract,
	/** Not in the zone. */
	Offline
};

/** What an AI player is doing. */
UENUM(BlueprintType)
enum class EBSAIActivity : uint8
{
	None,
	/** Stands at a spot and looks at something. */
	Idle,
	/** Strolls to another spot of the same place. */
	Wander,
	/** At the vendor. */
	Vendor,
	/** At the stable. */
	Stable,
	/** Waits at the inn. */
	Inn,
	/** Sits (by the fountain, on a bench). */
	Sit,
	/** Stands in a circle of three to five and talks. */
	Gather,
	/** Rides out to a far place, looks around and comes back. */
	RideOut,
	/** Goes to another place and stays. */
	Travel,
	/** Keeps its place in a party's formation. */
	Follow,
	/** Stands still before it leaves the zone. */
	LoggingOut,
	/** Moves about a place from point to point: a field where it quests, a market it browses. */
	Roam,
	/** Glides down the glide path from the city wall to the landing green. */
	Glide
};

/** What the body shows while it stands: the animation lanes read it from the AI player's controller. */
UENUM(BlueprintType)
enum class EBSAIPose : uint8
{
	Standing,
	Sitting,
	Talking
};

/** One step of a routine: where to go, what to do there and for how long. */
struct FBSAIRoutineStep
{
	EBSAIActivity Activity = EBSAIActivity::Idle;
	/** A place id; none means the place the hero is at. "home" is the hero's home place. */
	FName Place;
	/** The kind of spot wanted there; none takes the activity's own (vendor for Vendor, ...). */
	FName SpotKind;
	float MinSeconds = 15.f;
	float MaxSeconds = 45.f;
	/** A line situation said on arriving, if any (heard only near). */
	FName Situation;
	/** Line situations the hero speaks from now and then while it is there (the design's "says"). */
	TArray<FName> Says;
	/** May get on its mount on the way (the design's travel "ride"); false walks the whole way. */
	bool bMayRide = true;
	/** Sits on its mount while it is there (the design's "sit_mounted"). */
	bool bStayMounted = false;
	/** The design's own word for what the hero does there (dance, train, fight, look, sell, ...), for the animation. */
	FName Word;
};

/** A routine: a few steps in a row, picked by weight. */
struct FBSAIRoutine
{
	FName Id;
	float Weight = 1.f;
	TArray<FBSAIRoutineStep> Steps;
};

/** A kind of player: what it does with its hour and how much it talks. */
struct FBSAIArchetype
{
	FName Id;
	TArray<FBSAIRoutine> Routines;
	/** 0 never speaks in the zone channel, 1 speaks as often as anyone. */
	float Chattiness = 0.5f;
	/** Share of trips on foot that are walked; negative takes the settings' value. */
	float WalkChance = -1.f;
	/** May whisper a group invite to the player. */
	bool bInvites = true;
	/** The zone-channel situations this kind speaks in, by weight (lfg, selling, recruiting, banter). */
	TMap<FName, float> ZoneTopics;
	/** After one pass of its routine the hero becomes this archetype (a new arrival turns quester). */
	FName Then;
	/** How many of the roster the design gives this kind: the online crowd keeps these proportions. */
	int32 Count = 0;
};

/** A thing heroes do together (the design's group_behaviours): a party that travels, or a scene at one place. */
struct FBSAIGroupBehaviour
{
	FName Id;
	int32 MinSize = 2;
	int32 MaxSize = 4;
	TArray<FName> Who;
	FName Where;
	TArray<FName> Says;
};

/** A reaction's numbers from the design; negative means the settings' own. */
struct FBSAIReactionTuning
{
	float Chance = -1.f;
	float Cooldown = -1.f;
};

/** One hero of the roster. */
struct FBSAIRosterEntry
{
	FBSHeroIdentity Identity;
	FName Archetype;
	/** A mount id of the stable (RidingHorse); none takes the default mount. */
	FName MountId;
	/** The place it starts at and comes back to. */
	FName HomePlace;
	/** How it writes in chat (plain, proper, keen, ...): lines are chosen by it. */
	FName Voice;
	/** The guild's id in the design (g_five_hands); the identity holds its name. */
	FName GuildId;
	/** The hero's id in the design (ai_dugga). */
	FName DesignId;
};

/** A hero near the player, for name plates. */
USTRUCT(BlueprintType)
struct FBSNearbyHero
{
	GENERATED_BODY()

	/** The AI player's id in the population. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	int32 Id = -1;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	FBSHeroIdentity Identity;

	/** The body's centre (the capsule's). */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	FVector Location = FVector::ZeroVector;

	/** Where a name plate goes: above the head, mount included. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	FVector PlateLocation = FVector::ZeroVector;

	/** AI players are other players: never hostile. Kept so plates treat every hero alike. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bHostile = false;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bInPlayerParty = false;

	/** In the player's guild. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bGuildMate = false;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bMounted = false;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	EBSAISimLevel Level = EBSAISimLevel::Abstract;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	EBSAIActivity Activity = EBSAIActivity::None;

	/** Distance to the point asked about. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	float Distance = 0.f;

	/** The body; null for a hero that is only counted. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	TObjectPtr<ABSHeroCharacter> Hero = nullptr;
};

/** A dot on the minimap. */
USTRUCT(BlueprintType)
struct FBSMinimapPoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	int32 Id = -1;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	FVector Location = FVector::ZeroVector;

	/** Degrees, the way it faces or travels. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	float Yaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bInPlayerParty = false;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bGuildMate = false;

	UPROPERTY(BlueprintReadOnly, Category = "AI Players")
	bool bMounted = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBSAIEmoteEvent, int32, AIPlayerId, ABSHeroCharacter*, Hero, FName, Emote, AActor*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSAIPresenceEvent, int32, AIPlayerId, bool, bOnline);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSAIInviteEvent, int32, AIPlayerId, const FString&, Text);
