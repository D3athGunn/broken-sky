#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Tickable.h"
#include "BSCombatTypes.h"
#include "BSCombatCircle.generated.h"

class UBSCombatComponent;
class ACharacter;

/**
 * Attacks go on while the hero moves, and his skills stay on his foe.
 *
 * This test plays it for one class or all five, at level 4, against a Furrow Boar with a second boar close by. The
 * hero begins the fight with his first skill and then, with the keys' own drive:
 *
 *   stand   stands for a moment (the plain attack as it always was)
 *   turn    a turn key held for 0.6 s (he turns 114 degrees), then no key
 *   step    a side-step key held for 0.4 s, then no key
 *   round   runs round the boar for Seconds with the boar at his side, jumping, and presses slots 2, 3, 4 and 1
 *   stop    lets go of the keys
 *   away    runs straight away from the boar, runs back and stands
 *
 * It counts the plain attack's swings begun, the skills pressed and how each was answered, the blows that landed on
 * the boar and on anybody else, the longest time in reach with no attack begun, the swings begun out of reach and with
 * his back to the boar, and whether the target or the plain attack was ever lost. Both boars and the hero are kept
 * alive. Every check is a line "BSCombatCircle <class> <part>: yes" or an error line "NO"; with OldWay the rules of
 * before the task are switched on (bs.OldWay.Fight 1) and a failed check is a plain line "no (the old way)".
 *
 * And the server's side (FBSNetSkill): every attack begun is judged once more LagSeconds later, as a server would
 * judge a client's ask: the hero where he was when he asked (or a tenth of a second before, the worse of the two), the
 * boar where it is by then. It counts what a server with no room and one with the chosen room would have refused.
 *
 * Started by the test command BSCombatCircle (Tools/Tests/combat_circle*.txt); nothing in play uses it.
 */
UCLASS()
class BROKENSKY_API UBSCombatCircle : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	void Start(UWorld* InWorld, const FString& InClasses, float InSeconds, const FString& InPictures, bool bInQuit, bool bInOldWay, float InLagSeconds);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatCircle, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return World.Get(); }

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Struck, float Amount, FName SkillId, bool bKilled, bool bCritical);
	UFUNCTION()
	void HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds);
	UFUNCTION()
	void HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted);
	UFUNCTION()
	void HandleTargetChanged(UBSCombatComponent* Unit, UBSCombatComponent* NewTarget);

private:
	enum class EDrive : uint8 { None, Round, Away, Back };

	/** What one part of a class's fight saw. */
	struct FPart
	{
		FString Name;
		double Began = 0.0;
		/** When the keys were let go in a part that moves first and then stands (turn, step, away); under zero: not yet. */
		double KeysOff = -1.0;
		int32 Swings = 0;
		int32 SwingsAfterKeys = 0;
		int32 SwingsMoving = 0;
		int32 SwingsBackTurned = 0;
		int32 SwingsOutOfReach = 0;
		int32 Pressed = 0;
		int32 PressedStarted = 0;
		TArray<FString> PressedSaid;
		int32 BadRefusals = 0;
		int32 HitsOnFoe = 0;
		int32 HitsOnOthersArea = 0;
		int32 HitsOnOthersSingle = 0;
		int32 CastsBroken = 0;
		int32 Jumps = 0;
		int32 TargetChanges = 0;
		int32 AttackLost = 0;
		float LongestQuiet = 0.f;
		float FirstAfterKeys = -1.f;
		float MostAngle = 0.f;
		float MostGap = 0.f;
		bool bWaitedForMoving = false;
		bool bWaitedForReach = false;
	};

	/** An attack begun, to be judged again as a server would. */
	struct FAsk
	{
		double Due = 0.0;
		FVector HeroAt = FVector::ZeroVector;
		FVector HeroBefore = FVector::ZeroVector;
		float HeroSpeed = 0.f;
		float Range = 0.f;
		float MinRange = 0.f;
	};

	void Then(float Seconds, TFunction<void()> Step);
	void BeginClass();
	void BeginFight();
	void BeginPart(const TCHAR* Name);
	void EndPart();
	void Press(int32 Slot);
	void Drive(float Forward, float Right, float Turn, float Seconds) const;
	void Finish();
	void Say(bool bYes, const FString& What, const FString& Text);
	void Picture(const FString& What) const;
	UBSCombatComponent* GetPlayer() const;
	ACharacter* GetHero() const;
	const FBSSkillSpec* FindSkill(FName SkillId) const;
	/** Degrees between where the hero faces and where the foe is, 0 to 180. */
	float AngleToFoe() const;
	void TickDrive(ACharacter& Hero, UBSCombatComponent& Player, UBSCombatComponent& Foe);
	void TickWatch(float DeltaTime, ACharacter& Hero, UBSCombatComponent& Player, UBSCombatComponent& Foe);
	void TickAsks(UBSCombatComponent& Player, UBSCombatComponent& Foe);

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	bool bOldWay = false;
	bool bFighting = false;
	bool bPressing = false;
	bool bWasInAir = false;
	bool bHadAttack = true;
	float Seconds = 10.f;
	float LagSeconds = 0.3f;
	FString Pictures;
	TArray<FName> Classes;
	int32 ClassIndex = -1;
	FName ClassId;
	TArray<FBSSkillSpec> Skills;
	FBSSkillSpec First;
	/** How far from the boar's middle he runs round it. */
	float Radius = 230.f;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	TWeakObjectPtr<UBSCombatComponent> Foe;
	TWeakObjectPtr<UBSCombatComponent> Other;
	EDrive Driving = EDrive::None;
	double NextJump = -1.0;
	/** The time in reach, and free to attack, since an attack was last begun. */
	float Quiet = 0.f;
	FPart Part;
	bool bInPart = false;
	TArray<FString> Lines;
	/** Where the hero was in the last moments (the newest last), for the server's worse guess of his place. */
	TArray<TPair<double, FVector>> Trail;
	TArray<FAsk> Asks;
	int32 AsksJudged = 0;
	int32 RefusedNoRoom = 0;
	int32 RefusedWithRoom = 0;
	float MostOver = -1.e9f;
	float MostRoom = 0.f;
	/** The steps still to come and when each is due. */
	TArray<TPair<double, TFunction<void()>>> Steps;
	double LastDue = 0.0;
	int32 Yes = 0;
	int32 No = 0;
	TArray<FString> Faults;
	double QuitAt = -1.0;
	double NoPlayerSince = -1.0;
};
