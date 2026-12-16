#pragma once

#include "CoreMinimal.h"
#include "Tickable.h"
#include "BSCombatTypes.h"
#include "BSCombatTrees.generated.h"

class UBSCombatComponent;

/**
 * The trees' test (task skills-001, design/skill_trees.md, step 12): every skill of a class's bar, old and new, slots
 * 1 to 7 (the class's four, the tree's two, the race's ability), used once by the player's hero through the player's
 * own path (UBSCombatSubsystem::UsePlayerSkill, as a key does) on Furrow Boars that stand still, in classic aiming
 * (a chosen target) and in mixed aiming (none chosen: the skill finds its aim). Each use is judged by what it did:
 * who was hit or healed by it, the guard, shell, burst or hold it laid, how far it moved the hero; in mixed aiming also
 * whom the game picked. Two more uses in mixed aiming: a blow with nobody in the soft target's angle swings freely and
 * lands on the boar in its arc; a dash with nobody to cut goes straight ahead.
 *
 * With Races set, it runs the races' test instead: for each race the hero takes it (a stand-in body for the War Pigs),
 * his trait is measured (UBSCombatComponent::CheckTraitForTest) and his racial ability is used and judged.
 *
 * Every check is a line "BSCombatTrees ...: yes" or an error line "... NO"; "BSCombatTrees: done" counts them.
 * Started by the test command BSCombatTrees (Tools/Tests/skills_trees_*.txt, skills_races.txt).
 */
UCLASS()
class BROKENSKY_API UBSCombatTrees : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/**
	 * Classes: "all" or a list ("cl_knight,cl_mage"); Aims: "classic", "mixed" or both; Level: the hero's level (his
	 * tree up to it is taught, on branch "a" in classic aiming and "b" in mixed); Races: none for the trees' test, else
	 * "all" or a list of race ids for the races' test; bQuit: the game ends when it is done.
	 */
	void Start(UWorld* InWorld, const FString& InClasses, const FString& InAims, int32 InLevel, const FString& InRaces, bool bInQuit);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatTrees, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return World.Get(); }

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);
	UFUNCTION()
	void HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);
	UFUNCTION()
	void HandleGround(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds);
	/** A boar the player provoked: a hold with no damage (Stonehold) reaches its boar with no blow to tell of it. */
	/** A hold of the watched skill reached a boar (it took, or a root was refused: the boar was reached all the same). */
	void HandleHeld(UBSCombatComponent* By, FName SkillId, bool bTook, TWeakObjectPtr<UBSCombatComponent> Who);

private:
	/** Held: mixed aiming's circle on the ground, its key held down (the ring shown) until the release. */
	enum class EPhase : uint8 { Run, Bodies, Use, Held, Watch, Done };
	/**
	 * What a use is for: the plain use, a free swing (mixed: the boar outside the soft angle), a dash ahead (mixed: the
	 * boar behind); or no use: the races' test measures how fast his health comes back out of a fight (the War Pigs' trait).
	 */
	enum class EUse : uint8 { Plain, FreeSwing, Ahead, Regen };

	struct FRun
	{
		FName ClassId;
		bool bMixed = false;
		FName RaceId;
	};

	struct FStep
	{
		int32 Slot = 1;
		FBSSkillSpec Skill;
		EUse Mode = EUse::Plain;
		/** The boars: how many, how far before the hero (edge to edge), how far to his side. */
		int32 Count = 1;
		float Gap = 200.f;
		/** The way to the first boar, in degrees from the way the hero stands (90: at his side, 180: behind him). */
		float Side = 0.f;
		float Watch = 2.5f;
		/** Mixed aiming: the pointer stands on the boar (else it is off the world and the soft target finds it). */
		bool bPointer = false;
	};

	UBSCombatComponent* GetPlayer() const;
	void BeginRun();
	void SetUpRun();
	void AddSteps(int32 Slot, const FBSSkillSpec& Skill, bool bMixed);
	void BeginStep();
	void FindBodies();
	void PlaceAt(UBSCombatComponent* Unit, float Yaw, float Gap) const;
	void Use();
	void WatchTick();
	void Verdict();
	void Finish();
	void PutHeroHome() const;
	FString StepName() const;
	void Say(bool bYes, const FString& What, const FString& Text);

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	/** The player's own choice of aiming, given back at the end. */
	bool bWasMixed = false;
	double QuitAt = 0.0;
	int32 Level = 10;
	TArray<FRun> Runs;
	int32 RunIndex = -1;
	TArray<FStep> Steps;
	int32 StepIndex = -1;
	EPhase Phase = EPhase::Done;
	double PhaseBegan = 0.0;
	double UsedAt = 0.0;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	FName Kind = TEXT("cr_furrow_boar");
	TArray<TWeakObjectPtr<UBSCombatComponent>> Targets;
	FString RunName;

	// What the watched use did.
	EBSSkillResult Result = EBSSkillResult::Started;
	int32 Hits = 0;
	int32 Struck = 0;
	int32 Heals = 0;
	int32 Grounds = 0;
	float Damage = 0.f;
	float HealedBy = 0.f;
	float MostAbsorb = 0.f;
	bool bGuarded = false;
	bool bBurst = false;
	float BurstShare = 1.f;
	bool bHeld = false;
	bool bPicked = false;
	FString PickedName;
	FVector GroundAt = FVector::ZeroVector;
	FVector UseFrom = FVector::ZeroVector;
	FVector UseFacing = FVector::ForwardVector;
	float Moved = 0.f;
	float MovedAhead = 0.f;
	float Thrown = 0.f;
	TArray<FVector> TargetsFrom;
	double RegenBegan = -1.0;
	float RegenFrom = 0.f;
	TSet<TWeakObjectPtr<UBSCombatComponent>> StruckUnits;
	/** The boars the skill reached at any amount (StruckUnits: only those it hurt). */
	TSet<TWeakObjectPtr<UBSCombatComponent>> ReachedUnits;
	/** Holds of the step's skill that took (a stun, a root or a slow laid), on a boar put out for the step. */
	int32 HoldsTook = 0;
	/** Hits of the skill on anybody but the boars put out for it, and heals of it on a boar: both must be none. */
	int32 Strays = 0;
	int32 BoarHeals = 0;
	/** The first boar took a blow of the skill (kept here: a boar killed by it may be gone before the verdict). */
	bool bMainStruck = false;
	/** Mixed aiming's pointer step: what is wrong with the second boar's place or the soft target before the press (empty: nothing). */
	FString DecoyFault;
	/** The keys (the judge's read, 3 Dec 2026): did the press use the skill, did the release; for a held circle, the ring
	 *  shown before the release, where it was, and how many circles fell before the release. */
	bool bUsedOnPress = false;
	bool bUsedOnRelease = false;
	bool bRingShown = false;
	FVector RingAt = FVector::ZeroVector;
	int32 GroundsBeforeRelease = 0;
	double HeldAt = 0.0;
	void ReleaseHeld();

	int32 Yes = 0;
	int32 No = 0;
	TArray<FString> Faults;
	/** Races asked for that are not in the data: each is a NO when the test begins. */
	TArray<FString> MissingRaces;
};
