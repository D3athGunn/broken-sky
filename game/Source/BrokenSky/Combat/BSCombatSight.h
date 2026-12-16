#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Tickable.h"
#include "BSCombatTypes.h"
#include "BSCombatSight.generated.h"

class UBSCombatComponent;
class AActor;
class AStaticMeshActor;

/**
 * The line of sight (22 Nov 2026, the main chat's word on the comb's question): the player's own ranged skills and
 * spells are refused at their start while solid world stands between his eyes and the target
 * (UBSCombatComponent::HasLineOfSight); thin and living things do not stand in the way. This test plays it for one
 * class or all five on the test level. Two Cliff Wyrmlings are stunned where it puts them, the hero one gap from the
 * first; between them in turn: nothing, a house, a rock, a wall of stone, the ground itself (the target under the
 * floor), a tree, a bush, a fence, the other wyrmling, and the house again with the hero not the player's (an AI
 * player's rule is unchanged). Each of the class's ranged skills is asked in each case (CanUseSkill). Then the first
 * is used: refused with the house between (the red line is in the picture); loosed past a tree (the hit is seen);
 * loosed in open air with a wall put up while the shot flies (it is not stopped); a cast begun in the open with the
 * wall put up during it (it ends and strikes); and the plain attack waits behind the house and goes on once it is
 * gone. Every check is a line "BSCombatSight ...: yes" or an error line "NO"; the last line counts them. Started by
 * the test command BSCombatSight (Tools/Tests/combat_sight.txt); nothing in play uses it.
 */
UCLASS()
class BROKENSKY_API UBSCombatSight : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/** Classes: "all" or one class id; Pictures: the pictures' first word, or none; bQuit: the game ends three seconds after the last line. */
	void Start(UWorld* InWorld, const FString& InClasses, const FString& InPictures, bool bInQuit);
	bool IsOn() const { return bOn; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBSCombatSight, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return bOn; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return World.Get(); }

	UFUNCTION()
	void HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Struck, float Amount, FName SkillId, bool bKilled, bool bCritical);
	UFUNCTION()
	void HandleShot(UBSCombatComponent* Source, UBSCombatComponent* Aimed, FName SkillId, AActor* Projectile);

private:
	enum class EBlock : uint8 { None, House, Rock, Wall, Ground, Tree, Bush, Fence, Creature, NotPlayer };

	/** What comes next, so long after the step before it. */
	void Then(float Seconds, TFunction<void()> Step);
	void BeginClass();
	void FindBodies();
	void Block(EBlock What, float Side = 0.f);
	void Unblock();
	void CheckCase(EBlock What);
	void UseRefused();
	void UsePastTree();
	void UseInFlight();
	void UseCastThrough();
	void PlainBehind();
	void Finish();
	void Say(bool bYes, const FString& What, const FString& Text);
	void Picture(const FString& What) const;
	void PlaceTarget(float Down = 0.f) const;
	AStaticMeshActor* PutMesh(const TCHAR* Path, const FVector& At, float Yaw, const FVector& Scale, float WantHeight, bool bAcross, bool bCentre);
	UBSCombatComponent* GetPlayer() const;
	FVector Middle() const;
	static const TCHAR* BlockWord(EBlock What);

	TWeakObjectPtr<UWorld> World;
	bool bOn = false;
	bool bQuit = false;
	FString Pictures;
	TArray<FName> Classes;
	int32 ClassIndex = -1;
	FName ClassId;
	/** The class's skills that ask for a clear line (a reach beyond SightFromRange, aimed at a foe or the ground). */
	TArray<FBSSkillSpec> Asking;
	/** The first of them that strikes (the uses), and the first with a cast time that strikes. */
	int32 UseSlot = 0;
	int32 CastSlot = 0;
	float Gap = 1500.f;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	float Floor = 0.f;
	/** Where the target's middle is when it stands on the floor. */
	float TargetZ = 0.f;
	double UsedAt = 0.0;
	TWeakObjectPtr<UBSCombatComponent> Target;
	TWeakObjectPtr<UBSCombatComponent> Other;
	TWeakObjectPtr<AStaticMeshActor> Blocker;
	/** The steps still to come and when each is due. */
	TArray<TPair<double, TFunction<void()>>> Steps;
	double LastDue = 0.0;
	/** What the use being watched saw. */
	FName Watched;
	int32 Hits = 0;
	int32 Shots = 0;
	double WallUpAt = -1.0;
	double FirstHitAt = -1.0;
	bool bWallOnShot = false;
	int32 Yes = 0;
	int32 No = 0;
	TArray<FString> Faults;
	double QuitAt = -1.0;
	double NoPlayerSince = -1.0;
};
