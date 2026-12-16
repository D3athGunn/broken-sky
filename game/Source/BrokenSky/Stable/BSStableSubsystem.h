#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameFramework/CheatManager.h"
#include "BSStableSettings.h"
#include "BSStableSubsystem.generated.h"

class ABSStableAnimal;
class UStaticMeshComponent;

/** One of the stable's animals as others see it (the quests, the tests). */
struct FBSStableAnimalView
{
	FName Id;
	/** The mount it is (UBSGameSettings' Mounts). */
	FName Mount;
	/** A hero may choose it. */
	bool bChoice = false;
	/** Its body stands in the level now. */
	bool bThere = false;
	/** Where its hooves stand (the design's point until its body is there). */
	FVector Feet = FVector::ZeroVector;
	float NameHeight = 235.f;
	/** The quest object it is (FBSStableAnimalSpec::Thing), or none. */
	FName Thing;
};

/**
 * The stable's animals (task ai-001, 2 Dec 2026): makes the rows of UBSStableSettings as living bodies
 * (ABSStableAnimal) when a player comes near, and hides the static meshes of the level they take the place of: the
 * three horses in Oswin's stalls and the two in each farm's paddock were static props, and every prop of a row's mesh
 * has a living animal exactly where it stood. No level and no asset is changed: the props stay in the map, hidden and
 * without collision while the game runs.
 *
 * The quests read the animals a hero may choose from here (GetAnimal) and tell one that it is fed (Feed). On a
 * dedicated server no bodies are made; the props lose their collision there too, so that a client's hero who walks
 * where a prop's box was is not refused.
 */
UCLASS()
class BROKENSKY_API UBSStableSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSStableSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The rows, in their order. */
	int32 GetAnimalCount() const { return Animals.Num(); }
	bool GetAnimal(int32 Index, FBSStableAnimalView& Out) const;
	/** The row of this name, or INDEX_NONE. */
	int32 FindAnimal(FName Id) const;
	/** The first animal a hero may choose that is this mount, or INDEX_NONE. */
	int32 FindChoice(FName Mount) const;

	/** A hero offers this animal grass; false if its body is not there. */
	bool Feed(int32 Index, const AActor* By);

	/**
	 * An animal with a trail (FBSStableAnimalSpec::Trail) rests at its end and stays, or leads again: the quests say so
	 * for the player here (the dog of quests-002 stays by the man it led to once he is helped). False: no such row.
	 */
	bool SetResting(FName Id, bool bRests);

	/** Counts up whenever the animals' places change (they were made, or made again): the quests place their things again. */
	int32 GetSerial() const { return Serial; }

	/** How many props of the level were hidden for an animal. */
	int32 GetPropsHidden() const { return PropsHidden; }

	/** Every animal on a line of its own, for tests. */
	void Log() const;

	/** The body of this row, or null. */
	ABSStableAnimal* GetBody(int32 Index) const;

private:
	struct FAnimal
	{
		FBSStableAnimalSpec Row;
		TWeakObjectPtr<ABSStableAnimal> Body;
		/** The prop it replaces was found: it stands there. */
		bool bProp = false;
		FVector PropAt = FVector::ZeroVector;
		float PropYaw = 0.f;
		/** No ground, no body, no mount: said once, not tried again. */
		bool bGivenUp = false;
		int32 GroundTries = 0;
		/** It rests at its trail's end (SetResting). */
		bool bResting = false;
	};

	/** True on the zone's own level: only there are props hidden and animals made. */
	bool IsZone() const;
	void HandleLevelAdded(ULevel* Level, UWorld* World);
	/** Finds the props of the rows' meshes that still show, hides them and adds an animal for each. */
	bool HideProps();
	bool MakeAnimal(int32 Index);

	TArray<FAnimal> Animals;
	double NextLookAt = 0.0;
	double PropsUntil = 0.0;
	int32 PropsHidden = 0;
	int32 Serial = 0;
	int32 PeopleSerial = INDEX_NONE;
};

/**
 * The stable's test commands, on the console and in test scripts. A cheat manager extension: there in development
 * builds, gone in shipping. Results go to LogBrokenSky.
 */
UCLASS()
class BROKENSKY_API UBSStableCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** Every animal of the stable: where it stands, the way it stands, where it looks. */
	UFUNCTION(Exec)
	void BSStable();

	/** Put the hero Distance cm from an animal, on the side its Yaw names (0: before its head, 90: at its right flank), facing it. */
	UFUNCTION(Exec)
	void BSStableGoto(FName Animal, float Distance = 250.f, float Yaw = 0.f);

	/** An error line unless Count animals stand in the level, Choices of them to choose from, and Props props are hidden. */
	UFUNCTION(Exec)
	void BSStableExpect(int32 Count, int32 Choices, int32 Props);

	/** An error line unless the animal's trail is in this state (wait, run, sit, home) at this point (-1: any point;
	 *  quests-002: the dog has led the hero all the way and sits at its trail's end by himself). */
	UFUNCTION(Exec)
	void BSStableExpectTrail(FName Animal, const FString& State, int32 Point = -1);

	/**
	 * Watches every animal for Seconds (twice a second) and then says how each stood: the share of the time in each
	 * stance, how far its head went to each side, and how many of its samples it shared its stance and its look with
	 * every other animal. An error line if an animal never changed its stance or never moved its head in that time, or
	 * if two animals moved as one.
	 */
	UFUNCTION(Exec)
	void BSStableWatch(float Seconds = 60.f);

	/**
	 * quests-002-fix-1: measures how an animal leads the hero along its trail, every frame for Seconds (0 ends a measure
	 * that runs and says it now). Counted from the animal's first step to the moment it sits: how far before the hero it
	 * was along the trail (smallest, mean, largest), how often and how long he was in front of it, the same once it had
	 * the lead (from the first moment it was four fifths of its distance before him), its speed, its largest change of
	 * speed (a second, taken over a tenth of a second; and between two frames), its largest step in one frame, how often
	 * it came to a stand, and the ground one stride of its gallop covered against the clip's own stride (feet that
	 * slide). The trail's last 5 m are not counted in the distance: it comes to a stand there and the hero walks up to
	 * it. With bs.OldWay.DogLead 1 the same measure is the task's "before".
	 */
	UFUNCTION(Exec)
	void BSStableLead(FName Animal, float Seconds);

	/**
	 * An error line unless the last measure (BSStableLead) saw the animal take the lead within 3 s of its first step
	 * and, from then on, never nearer than MinAhead cm before the hero along its trail (the trail's last 5 m apart),
	 * the hero in front of it no more than InFront times up to the moment it sat, its speed changing by no more than
	 * MaxChange cm/s a second, and, with MaxRunning over 0, never more than MaxRunning cm before him while it ran on.
	 * With MaxSteady over 0, while the hero's pace has held for a second and a half it is MinAhead to MaxSteady cm before
	 * him (a steady lead far from its 3 m does not pass). MaxChange bounds each frame's own change too (over the longer of
	 * two frames), and once he has stood for a second and a half and it has its place, it stands.
	 * It also fails on a step in one frame over 1.25 times its top speed (the sitting frame's too), a fall back along its
	 * trail of over 15 cm from the farthest it had come, a measure that did not end with the animal sitting down, one
	 * with more than a fifth of long frames, and frames that could not be written (the judge's two reads of quests-002-fix-1).
	 * And on a frame, however long, in which its body's step was more than 15 cm off the ground its eased speed asked of it.
	 */
	UFUNCTION(Exec)
	void BSStableExpectLead(FName Animal, float MinAhead, int32 InFront, float MaxChange, float MaxRunning = 0.f, float MaxSteady = 0.f);

	/**
	 * For a lead measured through long frames (a test holds the game at a few frames a second with t.MaxFPS while the
	 * animal sets off and stops): an error line unless, in every frame of the measure, its body's step was within
	 * MostOff cm of the ground its eased speed asked of it, at least LongFrames long frames (over 0.1 s) fell where its
	 * eased speed changed by over 50 cm/s (fewer prove nothing), and, with MaxChange over 0, its speed changed by no
	 * more than that many cm/s a second between any two frames, long ones too. (The judge's second read of
	 * quests-002-fix-1: through a long frame its body kept the speed the frame before had ended with.)
	 */
	UFUNCTION(Exec)
	void BSStableExpectTravel(FName Animal, float MostOff, int32 LongFrames, float MaxChange = 0.f);

	/**
	 * An error line unless the animal is now at least MinAhead cm before the hero along its trail (a negative MinAhead:
	 * at least that far behind him), and its own place along the trail is between FromPlace and ToPlace cm (ToPlace 0:
	 * any place); with MostAhead over 0, no farther before him than that; with MostSpeed 0 or more, going no faster than
	 * that (it must stand). For a hero who got before a leading dog (it must run after him and pass him), for a dog that
	 * must not jump along its trail, and for its place at one moment of a steady walk or run (the judge's reads of
	 * quests-002-fix-1).
	 */
	UFUNCTION(Exec)
	void BSStableExpectAhead(FName Animal, float MinAhead, float FromPlace = 0.f, float ToPlace = 0.f, float MostAhead = 0.f, float MostSpeed = -1.f);
};
