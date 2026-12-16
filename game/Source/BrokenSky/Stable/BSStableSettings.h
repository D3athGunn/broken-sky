#pragma once

#include "CoreMinimal.h"
#include "BSText.h"
#include "Engine/DeveloperSettings.h"
#include "BSStableSettings.generated.h"

/**
 * One animal that stands at a stable, alive: a row +Animals=(...) under [/Script/BrokenSky.BSStableSettings] of
 * Config/DefaultGame.ini. The rows are the one place that says where the animals stand.
 */
USTRUCT(BlueprintType)
struct FBSStableAnimalSpec
{
	GENERATED_BODY()

	/** Its own word: "paddock_white_stag", "stall_2". */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName Id;

	/**
	 * The mount it is (a row of UBSGameSettings' Mounts): its mesh and size, and what a hero who chooses it rides. None
	 * for an animal no hero rides (the granny's pigs): Mesh and AnimClass are then its own, set as a mount's would be.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName Mount;

	/**
	 * A quest object of the design (design/places.json) this animal is (task quests-002, 6 Dec 2026: the granny's five
	 * pigs): the object's points are where the animals of that object stand, in the order of these rows; F on one is the
	 * object's use (fed by the hero), and its name over it is the object's. None: an animal of the stable.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName Thing;

	/** Another mesh on the mount's skeleton (a horse with no tack for a stall). Empty: the mount's own. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (AllowedClasses = "/Script/Engine.SkeletalMesh"))
	FSoftObjectPath Mesh;

	/** Another coat for the mesh's first material. Empty: the mesh's own. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (AllowedClasses = "/Script/Engine.MaterialInterface"))
	FSoftObjectPath Coat;

	/** The body's animation as an animal that stands free: a child of UBSMountAnimInstance with the stances Graze and Alert (the mount's creature Blueprint). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (MetaClass = "/Script/Engine.AnimInstance"))
	FSoftClassPath AnimClass;

	/** Where it stands, zone centimetres (the design's), and the way it faces. Not used where Replaces finds a prop. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D At = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "deg"))
	float Yaw = 0.f;

	/**
	 * The name of a static mesh of the level this row takes the place of ("SM_Dawnglade_StableHorse_A"): every prop of
	 * that mesh is hidden and loses its collision, and an animal of this row stands exactly where each stood. The one
	 * nearest At has the row's own Id, the others a number after it ("stall_2_2"). Empty: one animal, at At.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName Replaces;

	/** Turned by this much against the prop it replaces (a prop modelled facing another way than the mount's mesh). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "deg"))
	float ReplacesYaw = 0.f;

	/** A hero may offer it sweetgrass and so choose its kind as his mount (the quest's step, and afterwards to change). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	bool bChoice = false;

	/** It has a manger or grass before it and lowers its head to it more often than the others. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (ClampMin = "0", ClampMax = "1"))
	float Hungry = 0.35f;

	/** Its size against the mount's own. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (ClampMin = "0.1"))
	float Scale = 1.f;

	/** How high over its feet its name stands. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float NameHeight = 235.f;

	/** The body that stops a hero: a standing capsule round its trunk. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float BodyRadius = 48.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float BodyHalfHeight = 85.f;

	/**
	 * quests-002 (6 Dec 2026, the dog in the wood): the points (the design's, cm) it leads a hero along after At; empty:
	 * it stands where it was put. With a trail its body walks.
	 *
	 * It leads from in front (quests-002-fix-1, 7 Dec 2026). With the nearest hero farther than LeadNear it stands,
	 * turns to him and plays its clip "Bark" every few seconds (within CallRadius). Once he is within LeadNear it keeps
	 * LeadAhead before him along the trail, whatever his pace: it runs as fast as he goes along the trail, faster while
	 * he is too near or in front (LeadTopSpeed at the most), slower while he falls back, and its speed is eased, never
	 * set. When he stops it stops before him, half turned, and looks back; when he comes on it goes on. At the trail's
	 * end it sits ("SitDown", then "Sit" again and again) and stays. With nobody within CallRadius for ReturnSeconds it
	 * trots back to At, unless it rests (UBSStableSubsystem::SetResting: the quest it leads to is done).
	 *
	 * TrailSpeed is the old way's only (bs.OldWay.DogLead 1, the task's "before": it ran from point to point at this
	 * speed, and stopped and barked at each until the hero was within LeadNear).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	TArray<FVector2D> Trail;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm/s"))
	float TrailSpeed = 470.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float LeadNear = 900.f;

	/** How far before the hero it keeps along its trail while it leads him. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float LeadAhead = 300.f;

	/** The fastest it runs to get before the hero and to stay there. A hero on foot runs 600; the mounts gallop 830 and more, and pass it. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm/s"))
	float LeadTopSpeed = 800.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float CallRadius = 3500.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "s"))
	float ReturnSeconds = 90.f;

	/** How long its clips "SitDown" and "Sit" run (the sit is played again just before it ends). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "s"))
	float SitDownSeconds = 1.f;

	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "s"))
	float SitSeconds = 4.f;

	/**
	 * Sounds (events of Content/BrokenSky/Data/audio.json), none for silence: each call of a leading animal (the dog's
	 * bark, quests-002), and an animal fed by the hero (the granny's pigs' grunt).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName CallSound;

	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FName FedSound;
};

/**
 * The animals that stand at Oswin's stable, alive (task ai-001, 2 Dec 2026): the six mounts of the paddock, one of each
 * kind a hero may choose, and the horses in the stalls. Until then the paddock was empty and the stalls held three
 * static meshes. UBSStableSubsystem makes them; the quests offer the choice at each animal that has bChoice.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the stable's animals"))
class BROKENSKY_API UBSStableSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSStableSettings* Get() { return GetDefault<UBSStableSettings>(); }

	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	TArray<FBSStableAnimalSpec> Animals;

	/** The animals are made when a player comes this near to the middle of their places, and stay. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float MakeRadius = 40000.f;

	/** Farther than this from every player an animal's own thinking stands still (its pose is the engine's to save). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float AwakeRadius = 9000.f;

	/** How long an animal keeps one way of standing before it chooses again, seconds: plain standing, head down, head up. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D StandSeconds = FVector2D(5.0, 14.0);

	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D GrazeSeconds = FVector2D(6.0, 16.0);

	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D AlertSeconds = FVector2D(2.5, 5.0);

	/** How often a new way of standing is the head up, watching (the rest is shared by Hungry). */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (ClampMin = "0", ClampMax = "1"))
	float AlertShare = 0.12f;

	/** How long it holds its head to one side or straight before it looks elsewhere, seconds. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D LookSeconds = FVector2D(3.0, 9.0);

	/** How far its head and neck go to the side at the most, as a share of the body's full bend. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (ClampMin = "0", ClampMax = "1"))
	float LookBend = 0.75f;

	/** A hero nearer than this is looked at. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "cm"))
	float CuriousRadius = 650.f;

	/** Each animal's clips run at a pace of its own between these, so that no two stay in step. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FVector2D Pace = FVector2D(0.86, 1.12);

	/** Fed from a hand: it lowers its head for so long, then lifts it and looks at the hero. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "s"))
	float FeedSeconds = 2.6f;

	/** How long after F the animal has taken the grass and is his. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable", meta = (Units = "s"))
	float OfferSeconds = 1.8f;

	/** What F offers at an animal while the quest's step asks for the choice, and afterwards. */
	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FString OfferPrompt = BSLOC("Offer sweetgrass");

	UPROPERTY(EditAnywhere, Config, Category = "Stable")
	FString TakePrompt = BSLOC("Take this mount");
};
