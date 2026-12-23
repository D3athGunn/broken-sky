#pragma once

#include "CoreMinimal.h"
#include "BSCombatTypes.h"
#include "GameFramework/CheatManager.h"
#include "BSSaveSection.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSActionData.h"
#include "BSActionSubsystem.generated.h"

class ABSPlayerController;
class ACharacter;
class APlayerController;
class IBSHeroPawn;
class UBSCombatComponent;
class UBSCombatSubsystem;
struct FBSPendingHit;

/** What the hero is in the middle of. */
enum class EBSActPhase : uint8 { Idle, Windup, Recover, Draw, Dodge, Swap };

/** What was asked for and waits, for a moment, until he is free to do it. */
enum class EBSActAsk : uint8 { None, Light, Heavy, Dodge, Swap, Skill };

/** One weapon's progress. */
struct FBSActProgress
{
	int32 Mastery = 0;
	float Xp = 0.f;
	TSet<FName> Learned;
	/** The skills on his keys 1 to 5 with this weapon, out of those he has learned; none: an empty key. */
	FName Keys[FBSActionData::KeyCount];
	/** The pieces he holds with it, kept while the other weapon is out. */
	FName Main;
	FName Off;
	bool bHasPieces = false;
};

/**
 * World Reborn Online: the player's action combat. Over-the-shoulder camera, a crosshair that aims every blow, two weapons
 * swapped in the fight, light and heavy attacks, a dodge that cannot be hit, a block, and for each weapon a tree of ten
 * active skills, five of them on his keys, and sixteen passives. The player has no class: what he holds decides how he fights; his race stays.
 *
 * Single player only. Creatures and AI adventurers fight by the old rules, and all damage goes through UBSCombatComponent.
 * The old combat is one setting away: Config/DefaultGame.ini, or BSAction 0 in the console. A test script begins in the old
 * combat unless it says BSAction 1, so the tests written for it stay true.
 */
UCLASS(Config = Game, DefaultConfig)
class BROKENSKY_API UBSActionSubsystem : public UTickableWorldSubsystem, public IBSSaveSection
{
	GENERATED_BODY()

public:
	static UBSActionSubsystem* Get(const UObject* WorldContext);
	/** The action combat, if this unit is the player and it is on; null otherwise. What the old rules ask at each hook. */
	static UBSActionSubsystem* For(const UBSCombatComponent* Unit);
	/** Is it on in this world (the title asks too, before there is a hero)? */
	static bool IsOnIn(const UObject* WorldContext);
	/** The weapon's name for what the game calls a class inside; empty when the action combat is off or has no such weapon. */
	static FString WeaponWord(const UObject* WorldContext, FName ClassId);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// The controller's part: true when it has moved the hero and the camera itself.
	bool TickControl(ABSPlayerController& Controller, ACharacter& Hero, IBSHeroPawn& Body, float DeltaTime, float Forward, float Right);
	void Wheel(int32 Notches = 1);
	/** Aiming down a gun's sights, where the wheel zooms: how many times nearer it looks; 0 when he is not. */
	float GetSightZoom() const;
	/** The camera's width that shows it this many times nearer. */
	float ViewAt(float Times) const { return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(ShoulderView * 0.5f)) / FMath::Max(Times, 1.f))); }
	/** The mouse belongs to the fight: it is hidden, and clicks are blows. */
	bool HasMouse() const { return bHasMouse; }
	bool IsApplied() const { return bApplied; }
	/** The crosshair is on a foe now. */
	bool IsOnFoe() const { return bOnFoe; }
	/** A window, the chat or Alt has the pointer. */
	bool IsPointerFree() const { return bPointerFree; }

	// What he asks for.
	void Ask(EBSActAsk What, int32 SkillIndex = INDEX_NONE);
	void HoldAttack(bool bDown);
	void HoldRight(bool bDown);
	/** A skill for a place on the ground: its key shows the circle under the crosshair, a click casts it there (or its key again);
	 *  the right button, Escape, a dodge or a swap puts it away, and nothing is spent. */
	bool IsPlacing() const { return Placing != INDEX_NONE; }
	/** Where the circle lies now and how wide it is; false while there is none. */
	bool GetPlacing(FVector& OutAt, float& OutRadius) const;
	void ConfirmPlace();
	bool CancelPlace();
	/** He is planted in a blow of the whole body. */
	bool IsPlanted() const { return bPlanted; }
	void HoldSprint(bool bDown) { bSprintHeld = bDown; }
	/** A heavy attack held till it is full, then struck (the console). */
	void ChargeFull();

	// The two weapons.
	const FBSActWeapon* GetWeapon(int32 Slot) const;
	const FBSActWeapon* GetActive() const { return GetWeapon(ActiveSlot); }
	int32 GetActiveSlot() const { return ActiveSlot; }
	bool SetWeapon(int32 Slot, FName WeaponId, FString* OutWhy = nullptr);

	// The trees.
	const FBSActProgress& GetProgress(FName WeaponId) const;
	int32 GetPoints(FName WeaponId) const;
	bool IsLearned(FName WeaponId, FName NodeId) const { return GetProgress(WeaponId).Learned.Contains(NodeId); }
	bool CanLearn(FName WeaponId, FName NodeId, FString* OutWhy = nullptr) const;
	bool Learn(FName WeaponId, FName NodeId, FString* OutWhy = nullptr);
	bool Respec(FName WeaponId, FString* OutWhy = nullptr);
	/** Put a learned skill on a key, 0 to 4 (it changes places with the one there if it has a key already); none clears the key. Not in a fight. */
	bool SetKey(FName WeaponId, int32 Key, FName SkillId, FString* OutWhy = nullptr, bool bEvenInAFight = false);
	int32 GetKeyOf(FName WeaponId, FName SkillId) const;
	void GiveXp(FName WeaponId, float Xp);
	/** The skill on a key: 0 to 4 those he chose of the weapon's actives, 5 the race's own. */
	FName GetSkillOnKey(int32 Index) const;
	bool KnowsSkill(const FBSSkillSpec& Skill) const;
	bool FindSkillSpec(FName SkillId, FBSSkillSpec& Out) const;

	// What the interface shows.
	float GetStamina() const { return Stamina; }
	float GetMaxStamina() const;
	bool IsBlocking() const { return bBlocking; }
	bool IsAiming() const { return bAiming; }
	/** How far the heavy attack is charged, 0 to 1; 0 while none is. */
	float GetDrawShare() const;
	bool IsSprinting() const { return bSprinting; }
	float GetSpreadPixels() const;
	UBSCombatComponent* GetHovered() const { return Hovered.Get(); }
	double GetHitTime() const { return HitTime; }
	int32 GetHitKind() const { return HitKind; }
	float GetSwapWait() const { return SwapWaitLeft; }
	EBSActPhase GetPhase() const { return Phase; }
	/** He strikes, draws, aims or guards at this moment: his weapon stays in his hands, whoever is or is not near. */
	bool IsWeaponBusy(const UBSCombatComponent* Who) const { return Who && Bound.Get() == Who && (Phase != EBSActPhase::Idle || bAiming || bBlocking); }
	const FVector& GetAimPoint() const { return AimPoint; }

	// The old rules' hooks (UBSCombatComponent).
	void ShapeSkills(TArray<FBSSkillSpec>& Skills) const;
	float GetHealthShare() const;
	/** A blow of his is about to land: its strength with the weapon's passives. */
	void ShapeHit(FBSPendingHit& Hit, UBSCombatComponent& Struck);
	void AfterHit(const FBSPendingHit& Hit, UBSCombatComponent& Struck, float Dealt, float Healed, bool bKilled);
	/** A blow is about to land on him: true when it finds nothing (he dodges, or has stepped out of its reach). */
	bool Avoids(UBSCombatComponent* Source, const FBSSkillSpec& Skill);
	float MeetDamage(float Amount, UBSCombatComponent* Source, FName SkillId);
	bool JustBlocked() const { return BlockedFrame == GFrameCounter; }

	/** The nearest unit a line passes through, before the world stops it. */
	UBSCombatComponent* SweepUnits(UBSCombatComponent& Source, const FVector& From, const FVector& To, float Radius, bool bFriends, FVector& OutAt, bool& bOutHead, bool& bOutWorld, float SkipFirst = 0.f) const;
	/** A shot of his has met a unit, or the world (Struck null). */
	void ShotLanded(UBSCombatComponent* Struck, const FBSSkillSpec& Skill, float Factor, uint8 Blow, bool bHead, const FVector& At, float Burst);

	// IBSSaveSection
	virtual FName GetSaveName() const override { return TEXT("action"); }
	virtual int32 GetSaveVersion() const override { return 1; }
	virtual void WriteSave(FJsonObject& Out) const override;
	virtual void ReadSave(const FJsonObject& In, int32 SavedVersion) override;
	virtual void ResetSave() override;

	// Tests and the console.
	void SetOnForSession(int32 Mode);
	FString Describe() const;
	void FillStamina() { Stamina = GetMaxStamina(); }
	void ClearWaits();
	void SetMasteryForTest(int32 Mastery);
	void SetHoldsForTest(bool bBlockOrAim) { bRightHeld = bBlockOrAim; }
	float SumFor(EBSActStat Stat, FName WeaponId, FName SkillId = NAME_None, const UBSCombatComponent* Target = nullptr) const;
	int32 GetSwings() const { return Swings; }
	/** Which blow of the row came last, from 1; 0 once the row has run out. */
	int32 GetChainBlow() const { return ComboLeft > 0.f ? Combo + 1 : 0; }
	bool WasHead() const { return bLastHead; }

	/** The action combat is what a new game plays with. */
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	bool bActionCombat = true;

	/** The shoulder camera: how far behind, how far to the right, how far up, how wide; and the same while aiming. */
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	FVector ShoulderCamera = FVector(290.0, 62.0, 22.0);
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	FVector AimCamera = FVector(170.0, 58.0, 16.0);
	/** Seconds both bodies stand still as the last blow of a row, or a heavy one, lands. */
	UPROPERTY(Config)
	float FinishHold = 0.09f;
	/** The same for the other blows of a row, for a skill's blow, and for a heavy one. Each times the weapon's weight. */
	UPROPERTY(Config)
	float LightHold = 0.05f;
	UPROPERTY(Config)
	float SkillHold = 0.07f;
	UPROPERTY(Config)
	float HeavyHoldStill = 0.11f;
	/** While he rolls: back and down, so that he stays in the picture when he goes low. */
	UPROPERTY(Config)
	FVector RollCamera = FVector(440.0, 40.0, -45.0);
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	float ShoulderView = 82.f;
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	float AimView = 58.f;
	/** Down a gun's sights: the camera at the least and at the most zoom, the least zoom, and what a notch of the wheel adds. */
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	FVector SightCamera = FVector(105.0, 44.0, 14.0);
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	FVector SightCameraNear = FVector(55.0, 30.0, 14.0);
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	float SightZoomLeast = 1.5f;
	UPROPERTY(Config, EditAnywhere, Category = "Action combat")
	float SightZoomStep = 0.5f;

private:
	struct FMoveNow
	{
		FBSActMove Move;
		FBSSkillSpec Skill;
		EBSActBlow Blow = EBSActBlow::Light;
		float Factor = 1.f;
		float Windup = 0.f;
		float Total = 0.f;
		float Time = 0.f;
		bool bReleased = false;
		bool bTold = false;
		/** The clip behind the blow (Move.After) is still to begin. */
		bool bAfter = false;
		int32 Cuts = 0;
		bool bShotAfter = false;
		/** The place on the ground he chose with the circle. */
		bool bHasPlace = false;
		FVector Place = FVector::ZeroVector;
	};
	struct FBuff
	{
		EBSActStat Stat = EBSActStat::Damage;
		float Add = 0.f;
		float Left = 0.f;
		FName From;
	};
	struct FFall
	{
		FBSSkillSpec Skill;
		FVector At = FVector::ZeroVector;
		float Radius = 0.f;
		float Left = 0.f;
	};

	bool WantsOn() const;
	UBSCombatComponent* GetPlayer() const;
	const FBSActWeapon* WeaponOfSkill(FName SkillId) const;
	void Begin(UBSCombatComponent& Player);
	void End();
	void UseWeapon(UBSCombatComponent& Player, int32 Slot, bool bStore);
	void Refresh();
	void NewProgress(const FBSActWeapon& Weapon);
	void FillKeys(const FBSActWeapon& Weapon, FBSActProgress& Mine) const;
	bool MakeOwn(FName SkillId, FBSSkillSpec& Out) const;
	void FreshWeapons(FName ClassId);

	bool MayFight(const UBSCombatComponent& Player) const;
	bool TryAsk(UBSCombatComponent& Player);
	bool StartLight(UBSCombatComponent& Player);
	/** A light attack's own step toward the aim, unless something is close before him or he walks another way. */
	void StepIn(UBSCombatComponent& Player, float Far, float Seconds);
	/** The lunge goes as the clip's own feet do. */
	void TickStep(UBSCombatComponent& Player, float DeltaTime);
	/** A blow of his has landed: both bodies stop on it and the picture shakes, by its kind and the weapon's weight. */
	void Bite(UBSCombatComponent& Player, UBSCombatComponent& Target, const FBSActWeapon& Weapon, EBSActBlow Blow);
	void StopStep();
	/** Does this blow take the whole body, so that he stands into it and does not run on? */
	bool TakesWholeBody(const UBSCombatComponent& Player, const FBSActMove& Move, EBSActBlow Blow) const;
	/** He is let go of the blow as soon as he wants to walk and the worst of it is over. */
	void TickPlanted(UBSCombatComponent& Player, float DeltaTime);
	static bool IsForGround(const FBSActMove& Move) { return Move.How == TEXT("ground") || Move.How == TEXT("burst"); }
	/** The ground under the crosshair, no farther than the skill reaches. */
	FVector FindPlace(const UBSCombatComponent& Player, const FBSSkillSpec& Skill) const;
	void TickPlace(UBSCombatComponent& Player);
	bool StartHeavy(UBSCombatComponent& Player);
	bool StartSkill(UBSCombatComponent& Player, int32 Index);
	bool StartDodge(UBSCombatComponent& Player);
	bool StartSwap(UBSCombatComponent& Player);
	void StartMove(UBSCombatComponent& Player, const FBSActMove& Move, const FBSSkillSpec& Skill, EBSActBlow Blow, float Factor, bool bGoesOn = false);
	void ReleaseMove(UBSCombatComponent& Player);
	void LooseDraw(UBSCombatComponent& Player);
	void EndMove(bool bBroken);
	void TickMove(UBSCombatComponent& Player, float DeltaTime);
	void TickRush(UBSCombatComponent& Player);
	void TickAim(UBSCombatComponent& Player);
	int32 Swing(UBSCombatComponent& Player, const FBSSkillSpec& Skill, float Factor, float Arc, float Reach, EBSActBlow Blow, int32 Most);
	void Shoot(UBSCombatComponent& Player, const FBSActMove& Move, const FBSSkillSpec& Skill, float Factor, EBSActBlow Blow);
	void Burst(UBSCombatComponent& Player, const FBSSkillSpec& Skill, const FVector& At, float Radius, float Factor, EBSActBlow Blow, UBSCombatComponent* Except);
	void FaceAim(UBSCombatComponent& Player);
	void PlayTimed(UBSCombatComponent& Player, FName Clip, float HitAt) const;
	void Spend(float Amount);
	void FireRules(EBSActEvent Event, const FBSActWeapon& Weapon, FName SkillId, UBSCombatComponent* Target);
	void AddBuff(EBSActStat Stat, float Add, float Seconds, FName From);
	void StartWait(UBSCombatComponent& Player, const FBSSkillSpec& Skill);
	bool ReadPointerFree(const ABSPlayerController& Controller) const;
	void GiveMouse(APlayerController* Controller, bool bToFight);
	void Toast(const FString& Title, const FString& Line) const;

	TWeakObjectPtr<UBSCombatComponent> Bound;
	bool bApplied = false;
	bool bSectionRegistered = false;
	bool bReapply = false;
	bool bFresh = true;
	/** -1: as the settings say; 0 off, 1 on, 2 on and a test may take the mouse. */
	int32 SessionMode = -1;

	FName Slots[2];
	int32 ActiveSlot = 0;
	TMap<FName, FBSActProgress> Progress;

	EBSActPhase Phase = EBSActPhase::Idle;
	float PhaseTime = 0.f;
	FMoveNow Now;
	EBSActAsk Asked = EBSActAsk::None;
	int32 AskedSkill = INDEX_NONE;
	float AskedLeft = 0.f;
	int32 Combo = 0;
	float ComboLeft = 0.f;
	uint16 StepId = 0;
	/** The clip whose feet the lunge follows, the share of its way there is room for, how far he has gone and how fast he goes. */
	FName StepClip;
	FVector StepWay = FVector::ForwardVector;
	float StepShare = 1.f;
	float StepGone = 0.f;
	float StepSpeed = 0.f;
	float StepFrom = 0.f;
	double BitAt = -1000.0;
	bool bPlanted = false;
	/** The clip of the last whole-body blow may still show for so long. */
	float PlantedLeft = 0.f;
	/** The key whose circle is on the ground, where it lies, and the place he clicked. */
	int32 Placing = INDEX_NONE;
	FVector PlacingAt = FVector::ZeroVector;
	float PlacingRadius = 0.f;
	bool bPlaced = false;
	FVector PlacedAt = FVector::ZeroVector;
	int32 Swings = 0;

	float Stamina = 100.f;
	float StaminaWaitLeft = 0.f;
	float SwapWaitLeft = 0.f;
	float NoBlockLeft = 0.f;
	bool bAttackHeld = false;
	bool bHeavyAsked = false;
	float AttackHeldFor = 0.f;
	bool bRightHeld = false;
	/** How long the heavy attack has been charged by the hand, and whether it lets go by itself when full. */
	float ChargeTime = 0.f;
	bool bLooseWhenFull = false;
	bool bSprintHeld = false;
	bool bSprinting = false;
	bool bSprintTired = false;
	float DodgeYaw = 0.f;
	bool bBlocking = false;
	bool bAiming = false;
	bool bAimPose = false;
	float SightZoom = 0.f;
	float BlockTime = 0.f;
	uint64 BlockedFrame = 0;
	float ReadyLeft = 0.f;
	double DodgedAt = -1000.0;
	double SwappedAt = -1000.0;
	FVector2D MoveKeys = FVector2D::ZeroVector;

	bool bRushing = false;
	bool bRushSawDash = false;
	float RushTime = 0.f;
	FBSSkillSpec RushSkill;
	bool bRushThrough = false;
	TArray<TWeakObjectPtr<UBSCombatComponent>> RushStruck;
	/** He waits for a blow to turn aside: for how long yet, and what answers it. */
	float CounterLeft = 0.f;
	FBSSkillSpec CounterSkill;
	FName CounterClip;
	/** The blow that lands now is a splash: it is never critical. */
	bool bSplash = false;

	TArray<FBuff> Buffs;
	TArray<FFall> Falls;
	TMap<FName, double> RuleTimes;
	bool bInRules = false;
	bool bHealingBack = false;

	FVector AimFrom = FVector::ZeroVector;
	FVector AimWay = FVector::ForwardVector;
	FVector AimPoint = FVector::ZeroVector;
	bool bHasAim = false;
	bool bOnFoe = false;
	TWeakObjectPtr<UBSCombatComponent> Hovered;
	TWeakObjectPtr<UBSCombatComponent> HoveredFriend;
	float HoverLeft = 0.f;
	double HitTime = -1000.0;
	int32 HitKind = 0;
	bool bLastHead = false;

	bool bHasMouse = false;
	bool bPointerFree = true;
	bool bLeftWas = true;
	bool bRightWas = true;
	bool bDodgeWas = false;
	bool bSwapWas = false;
	float FreeRunTurn = 0.f;
};

/** The console's words for the action combat; test scripts use them for the player's hands. */
UCLASS(NotBlueprintable)
class UBSActionCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** 1 the action combat, 0 the old one, 2 the action combat with the mouse taken in a test too. */
	UFUNCTION(Exec)
	void BSAction(int32 Mode = 1);
	/** light, heavy, draw (hold the attack), loose (let it go), dodge, swap, block, aim, down (let the right button go), skill <1-6>. */
	UFUNCTION(Exec)
	void BSAct(const FString& What, int32 Number = 0);
	/** Put a weapon in a place: BSWeapon 2 wp_bow. */
	UFUNCTION(Exec)
	void BSWeapon(int32 Place, FName WeaponId);
	/** The active weapon's mastery level. */
	UFUNCTION(Exec)
	void BSMastery(int32 Level);
	/** Learn a node of the active weapon: an id, "all" (as far as the points go) or "none" (respec). */
	UFUNCTION(Exec)
	void BSLearn(const FString& Node);
	/** Full health and stamina, no waits. */
	UFUNCTION(Exec)
	void BSActReset();
	UFUNCTION(Exec)
	void BSActStatus();
	/** Turn the camera onto the nearest foe (its head with 1). */
	UFUNCTION(Exec)
	void BSActAim(int32 Head = 0);
	/** Fail the test unless this holds: phase, weapon, class, swings, stamina_below, foe_hurt, foe_whole, hurt, whole, learned, points, on, sum. */
	UFUNCTION(Exec)
	void BSActExpect(const FString& What, const FString& Value = TEXT(""), const FString& More = TEXT(""));
	/** Remember the player's and the nearest foe's health, for foe_hurt and hurt. */
	UFUNCTION(Exec)
	void BSActMark();

private:
	UBSActionSubsystem* Action() const;
	UBSCombatComponent* Foe() const;
	TWeakObjectPtr<UBSCombatComponent> MarkedFoe;
	float MarkedFoeHealth = 0.f;
	float MarkedHealth = 0.f;
	int32 MarkedSwings = 0;
};
