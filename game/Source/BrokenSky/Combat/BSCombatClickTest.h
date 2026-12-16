#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Tickable.h"
#include "BSCombatClickTest.generated.h"

class UBSCombatComponent;
class ACharacter;
class APlayerController;

/**
 * A left click in a fight. The rule is written at UBSCombatSubsystem::OnClickReleased.
 *
 * A Knight at level 4 fights a Furrow Boar with a second boar close by. Before each case the fight begins anew (the boar
 * is his target, the plain attack on); then the case, through the mouse's own way into the game (the camera's test
 * presses, BSCamPress and its kin: the interface's widgets take what is theirs, the rest reaches the game):
 *
 *   ground, wall, sky   a left click there                       the attack ends, the target is let go
 *   the foe             a left click on its body                 the fight goes on
 *   its name plate      a left click on the foe's plate          the fight goes on
 *   another boar        a left click on its body                 the attack ends, the other boar is the target, and
 *                                                                 the hero strikes it no blow in the next 2.5 s
 *   a thing of a quest  a left click on one, when one is there   the attack ends, the target is let go
 *   the action bar      a left click on an empty slot            the fight goes on
 *   the target frame    a left click on it                       the fight goes on
 *   a right click       on the ground                            the fight goes on
 *   a cast by a key     a click on the ground in the Knight's Ringing Blow: the cast ends as it began, the attack
 *                       ends, the target is let go
 *   the plain attack's  the Mage's Rune Bolt begun by the plain attack, a click on the ground in it: the cast is
 *   cast                given up with the attack
 *   a left drag         the camera's: the fight goes on
 *   a right drag        steering: the fight goes on
 *
 * The points of the ground, the wall and the sky are found in the picture by the test itself, away from every body and
 * name plate and inside the interface's free middle. Every check is a line "BSCombatClickTest <case>: yes" or an error
 * line "NO"; with OldWay the click of before the last point is switched on (bs.OldWay.Click 1) and a failed check is a
 * plain line "no (the old way)". The hero and both boars are kept alive, and the other boar where it was put.
 *
 * Started by the test command BSCombatClickTest (Tools/Tests/combat_click*.txt); nothing in play uses it.
 */
UCLASS()
class BROKENSKY_API UBSCombatClickTest : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	void Start(UWorld* InWorld, const FString& InPictures, bool bInQuit, bool bInOldWay);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatClickTest, STATGROUP_Tickables); }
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
	void HandleLaunched(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile);

private:
	/** What the target is to be after a case. */
	enum class EWant : uint8 { Foe, Other, None };

	/** A point of the picture for a click, and what lies under it. */
	struct FSpot
	{
		bool bFound = false;
		FVector2D At = FVector2D::ZeroVector;
		FString What;
	};

	/** A step after the last one; one in some seconds from now, among the steps already due (for a case's own act). */
	void Then(float Seconds, TFunction<void()> Step);
	void Soon(float Seconds, TFunction<void()> Step);
	void SetupClass(FName ClassId);
	void FindBoars();
	void Fight(int32 Slot = 1);
	/** Each case: a new fight, the act, the check a little later (Wait seconds), a picture. */
	void Case(const FString& Name, TFunction<void()> Act, bool bAttackAfter, EWant TargetAfter, bool bGameClick, float Wait = 0.8f);
	void Check(const FString& Name, bool bAttackAfter, EWant TargetAfter, bool bGameClick);
	/** Find the ground, a wall, the sky and a thing of a quest in the picture as it is now. */
	void FindSpots();
	bool UnitSpot(const UBSCombatComponent* Unit, FSpot& Out) const;
	void Click(const FSpot& Spot, const TCHAR* Button = TEXT("left"), float HoldSeconds = 0.1f);
	/** Let the button go (the camera's test release), and remember the frame: a case is checked some frames after it. */
	void Release(const FString& Button);
	void ReleaseLater(const FString& Button, float Seconds);
	/** The Mage's case's check (it waits for its click's frames, as Check does); the cases after it. */
	void CheckMageCast();
	void StartDrags();
	void StartOthers();
	void Console(const FString& Line) const;
	void Finish();
	void Say(bool bYes, const FString& What, const FString& Text);
	void Picture(const FString& What);
	UBSCombatComponent* GetPlayer() const;
	ACharacter* GetHero() const;
	APlayerController* GetController() const;
	uint64 GetClickFrame() const;
	FString TargetName() const;

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	bool bOldWay = false;
	FString Pictures;
	int32 PictureCount = 0;
	FName ClassId;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	FRotator HomeLook = FRotator::ZeroRotator;
	TWeakObjectPtr<UBSCombatComponent> Foe;
	TWeakObjectPtr<UBSCombatComponent> Other;
	FSpot Ground;
	FSpot Wall;
	FSpot Sky;
	FSpot Thing;
	/** The game's last left click (UBSCombatSubsystem::GetLastClickFrame) when a case began. */
	uint64 ClickFrameBefore = 0;
	/** What a case's act did, and why it could not, for its line. */
	FString ActWhat;
	FString ActFault;
	/** The fight was on (the plain attack on the foe) just before the act; the camera's look then; whether the act
	 *  must turn the camera (a drag); the frame of the act's release; how often the check has waited for it. */
	bool bFightBefore = false;
	float YawBefore = 0.f;
	bool bWantTurn = false;
	uint64 ReleaseFrame = 0;
	int32 CheckWaits = 0;
	/** The blows of the watched cast on the foe. */
	int32 CastBlowsOnFoe = 0;
	/** Whether the watched cast still ran when the click was let go. */
	bool bCastAtRelease = false;
	/** A release still to come (the button, when), and a check that waits for its click's frames and runs alone. */
	FString PendingRelease;
	double ReleaseDue = 0.0;
	TFunction<void()> PendingCheck;
	/** Shots launched at the other boar since the Archer's click. */
	int32 LaunchesAtOther = 0;
	/** The other boar is held where it stands (a stun, again and again) so that it stays apart from the foe. */
	double NextStun = 0.0;
	FVector OtherSpot = FVector::ZeroVector;
	/** The hero's blows on the other boar since the case of the other boar. */
	int32 BlowsOnOther = 0;
	bool bCountBlows = false;
	/** A cast watched by a case: its skill, whether it began by a key, and how it ended. */
	bool bPressing = false;
	bool bWatchCast = false;
	bool bWantAutoCast = false;
	FName CastSkill;
	bool bCastByKey = false;
	int32 CastEnded = 0;
	bool bCastCompleted = false;
	double AutoCastClickAt = -1.0;
	/** The steps still to come and when each is due. */
	TArray<TPair<double, TFunction<void()>>> Steps;
	double LastDue = 0.0;
	int32 Yes = 0;
	int32 No = 0;
	TArray<FString> Faults;
	double QuitAt = -1.0;
};
