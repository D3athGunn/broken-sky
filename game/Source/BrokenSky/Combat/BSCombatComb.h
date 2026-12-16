#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Tickable.h"
#include "BSCombatTypes.h"
#include "BSCombatComb.generated.h"

class UBSCombatComponent;
class ABSCreature;
class AActor;
class FBSCombLogCatch;
class FJsonObject;

/**
 * The comb (22 Nov 2026): every skill of the player's class, slot after slot, used once by the player's hero on
 * creatures of one kind, on every body the class can be (five races, two sexes), each use checked against the
 * design's numbers in classes.json: the range and the minimum range, facing, the cast time, the cooldown and the
 * global pause, the damage or the heal at the hero's level, the stun, root or slow it puts on its target, the move,
 * the throw, the guard and the ward; then the plain attack by itself. What the effects and the sound made of each
 * use is read from their own log lines (the test switches them on with BSVfxLog 1 and BSAudioLog 1): every moment
 * of the skill's row in effects.json, its hit stop, its tremble and its state's look, and a sound for a blow, a shot
 * and a heal (audio.json's word for the class). Every check is a line "BSCombatComb ...: yes" or an error line
 * "... NO"; a line "BSCombatComb ... done" counts them. Started by the test command BSCombatComb (Tools/Tests/
 * combat_comb_<class>.txt, written by make_combat_comb.py); nothing in play uses it.
 */
UCLASS()
class BROKENSKY_API UBSCombatComb : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/**
	 * Begin. Class: the hero's class; Level: his level (4 knows every slot); Kind: the creature the skills are used on;
	 * Bodies: "all" or one race and sex ("orc_f"); Pictures: the beginning of the pictures' names (the test's name),
	 * none for no pictures; bQuit: the game ends three seconds after the last line.
	 */
	void Start(UWorld* InWorld, FName InClass, int32 InLevel, FName InKind, const FString& InBodies, const FString& InPictures, bool bInQuit);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatComb, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return World.Get(); }
	virtual void BeginDestroy() override;

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);
	UFUNCTION()
	void HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);
	UFUNCTION()
	void HandleShot(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile);
	UFUNCTION()
	void HandleGround(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds);
	UFUNCTION()
	void HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds);
	UFUNCTION()
	void HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted);

private:
	enum class EPhase : uint8 { Body, Setup, Bodies, Use, Watch, Done };

	/** One use: a slot (0 is the plain attack: the first skill by itself), its creatures and where they stand. */
	struct FStep
	{
		int32 Slot = 0;
		FBSSkillSpec Skill;
		int32 Count = 1;
		float Gap = 200.f;
		float Watch = 3.f;
		bool bHolds = false;
	};

	/** What a step saw. */
	struct FSeen
	{
		TArray<float> Hits;
		TArray<bool> Crits;
		TArray<bool> Kills;
		TArray<TWeakObjectPtr<UBSCombatComponent>> Struck;
		TArray<float> HitTimes;
		TArray<float> Heals;
		TArray<float> HealTimes;
		TArray<float> Singes;
		int32 Shots = 0;
		int32 Grounds = 0;
		float GroundRadius = 0.f;
		float GroundSeconds = 0.f;
		float CastSeconds = -1.f;
		double CastBegan = -1.0;
		double CastEnded = -1.0;
		bool bCastDone = false;
		bool bCastBroken = false;
	};

	/** What a row of effects.json has: its moments, its hit stop, its tremble. */
	struct FLook
	{
		TArray<FString> Moments;
		int32 HitStopMs = 0;
		FString Shake;
	};

	void BeginBody();
	void BeginStep();
	void FindBodies();
	void CheckRules();
	void Use();
	void PlaceForUse();
	void WatchTick(double Now);
	void Verdict();
	void Finish();
	void Say(bool bYes, const FString& What, const FString& Text);
	void Info(const FString& Text) const;
	void PlaceAtGap(UBSCombatComponent* Unit, const FVector& Way, float Gap, float Side = 0.f) const;
	void PutHeroHome() const;
	void Picture(const FString& What);
	UBSCombatComponent* GetPlayer() const;
	float Power() const;
	void ReadData();
	TArray<FString> CaughtSince(int64 From) const;

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	FName ClassId;
	int32 Level = 4;
	FName Kind;
	FString Pictures;
	TArray<FString> Bodies;
	int32 BodyIndex = -1;
	TArray<FStep> Steps;
	int32 StepIndex = -1;
	EPhase Phase = EPhase::Body;
	double PhaseBegan = 0.0;
	double UsedAt = 0.0;
	/** The log catcher's line number at the use: what came after it is the use's. */
	int64 UsedMark = 0;
	double QuitAt = -1.0;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	FVector HeroFrom = FVector::ZeroVector;
	TArray<TWeakObjectPtr<UBSCombatComponent>> Targets;
	TArray<FVector> TargetsFrom;
	FSeen Seen;
	bool bPictured = false;
	/** When the hold of a skill that holds showed on its target, and when it was gone again. */
	double HoldBegan = -1.0;
	double HoldEnded = -1.0;
	bool bGuardTried = false;
	float GuardTaken = -1.f;
	float WardBefore = -1.f;
	float WardAfter = -1.f;
	float HealthBeforeWard = -1.f;
	float HealthAfterWard = -1.f;
	bool bGuardOffLooked = false;
	bool bGuardOff = false;
	float LongestFrame = 0.f;
	TMap<FName, FLook> Looks;
	TMap<FName, FString> SoundWords;
	/** classes.json as written: the class, each skill and its power, the levels' numbers. */
	TSharedPtr<FJsonObject> JClass;
	TMap<FName, TSharedPtr<FJsonObject>> JSkills;
	TMap<FName, TSharedPtr<FJsonObject>> JPowers;
	float JGcd = 1.f;
	float JHealth1 = 100.f;
	float JHealthPer = 20.f;
	float JPowerPer = 0.08f;
	int32 Yes = 0;
	int32 No = 0;
	int32 BodyYes = 0;
	int32 BodyNo = 0;
	TArray<FString> Faults;
	FString BodyName;
	FBSCombLogCatch* Catch = nullptr;
};

/**
 * The comb of the creatures (22 Nov 2026): every kind of creatures.json, one after another, met by a knight of its own
 * level on the test level and checked against the design: its level and health, its blow's numbers; how it notices
 * (outside its aggro radius it does not fight, inside it does; a territorial kind warns first); its blows on a hero
 * who stands (each within the design's damage, one every interval_s) and the abilities it begins; that it gives up
 * when he is far, evades on its way home and is whole there; and its death: it lies dead, the hero gains its xp, what
 * it drops is of its drops, and its voice is heard. A kind that does not fight runs when struck. Every check is a
 * line "BSCombatCombKinds ...: yes" or an error line "NO". Started by the test command BSCombatCombKinds
 * (Tools/Tests/combat_comb_kinds.txt); nothing in play uses it.
 */
UCLASS()
class BROKENSKY_API UBSCombatCombKinds : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/** Kinds: "all" or one id; Pictures: the pictures' first word or none; bQuit: the game ends three seconds after the last line. */
	void Start(UWorld* InWorld, const FString& InKinds, const FString& InPictures, bool bInQuit);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatCombKinds, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return World.Get(); }
	virtual void BeginDestroy() override;

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical);
	UFUNCTION()
	void HandleXp(UBSCombatComponent* Unit, int32 Amount, int32 Experience, int32 NewLevel);
	UFUNCTION()
	void HandleLoot(UBSCombatComponent* Unit, FName ItemId, int32 Count);
	UFUNCTION()
	void HandleCast(UBSCombatComponent* Unit, FName SkillId, float Seconds);

private:
	enum class EPart : uint8 { Make, Calm, Notice, Fight, Leash, Kill, Lie };

	void BeginKind();
	void NextPart(EPart Part);
	void Finish();
	void Say(bool bYes, const FString& What, const FString& Text);
	void Info(const FString& Text) const;
	void Place(float CentreDistance) const;
	void Picture(const FString& What) const;
	UBSCombatComponent* GetPlayer() const;
	class AActor* GetBody() const;

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	FString Pictures;
	TArray<TSharedPtr<FJsonObject>> Kinds;
	int32 KindIndex = -1;
	TSharedPtr<FJsonObject> Json;
	FName KindId;
	TWeakObjectPtr<UBSCombatComponent> Unit;
	EPart Part = EPart::Make;
	double PartBegan = 0.0;
	double QuitAt = -1.0;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	float Aggro = 0.f;
	float Warn = 0.f;
	bool bFights = false;
	bool bWarned = false;
	bool bReturned = false;
	bool bEvaded = false;
	bool bEvadeTried = false;
	TArray<float> Bites;
	TArray<double> BiteTimes;
	TArray<FString> Tells;
	TArray<FName> TellIds;
	int32 Gained = -1;
	TArray<FName> Loot;
	double KilledAt = -1.0;
	int64 KilledMark = 0;
	int32 Yes = 0;
	int32 No = 0;
	TArray<FString> Faults;
	TMap<FName, FString> Voices;
	FBSCombLogCatch* Catch = nullptr;
};
