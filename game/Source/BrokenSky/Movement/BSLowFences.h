#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameFramework/CheatManager.h"
#include "Subsystems/WorldSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "BSLowFences.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
struct FHitResult;

/**
 * Low fences a hero jumps over.
 *
 * Why he jerked: the paddock's fence is one box of collision 1.25 m high and 15 cm thick, and a hero's jump lifts his
 * feet 1.02 m. He never cleared it: at the top of his jump the round underside of his capsule caught the box's upper
 * edge, the engine took that edge for a floor (it was "walkable"), stood him on a ledge narrower than he is, lost the
 * floor again a frame later, and so on, walking and falling in turn.
 *
 * What is done: the meshes named here are low fences. Nobody can stand on one (its top is no floor: a body that comes
 * down on it slides off), and a hero in the air whose feet are within VaultSlack of a fence's top passes it (he
 * vaults: the fence does not stop him until he is on the ground and clear of it). The slack is wide (105 cm of a
 * fence of 125): a jump at a fence from downhill (the paddock's west rail stands 40 cm over the ground a hero runs
 * at it from), at an angle or a step too early all take him over. On the ground it stops him as
 * before. A mount jumps higher than the fence and clears it by itself; the same rule takes it over if it does not.
 * No mesh and no level is changed: the fences are found by their meshes' names when the level begins.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: low fences"))
class BROKENSKY_API UBSFenceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSFenceSettings* Get() { return GetDefault<UBSFenceSettings>(); }

	/** The static meshes that are low fences and rails, by name. */
	UPROPERTY(EditAnywhere, Config, Category = "Fences")
	TArray<FName> LowFences = { TEXT("SM_Dawnglade_Fence"), TEXT("SM_Dawnglade_FencePost"), TEXT("SM_Dawnglade_FenceGate"), TEXT("SM_Dawnglade_HitchingRail") };

	/** A hero in the air passes a low fence while his feet are no further than this under its top. */
	UPROPERTY(EditAnywhere, Config, Category = "Fences", meta = (ClampMin = "0", Units = "cm"))
	float VaultSlack = 105.f;

	/** How far ahead of him a fence is looked for, as seconds of his own speed over the ground. */
	UPROPERTY(EditAnywhere, Config, Category = "Fences", meta = (ClampMin = "0.02", Units = "s"))
	float VaultLookSeconds = 0.2f;

	/** Off: the fences are as the level has them (a floor on top, a wall in the air): for a test's "before". */
	UPROPERTY(EditAnywhere, Config, Category = "Fences")
	bool bOn = true;
};

struct BROKENSKY_API FBSLowFence
{
	/** The tag a low fence's component carries while the rule is on. */
	static const FName Tag;

	static bool Is(const UPrimitiveComponent* Component);

	/** The height of the top of the fence a hit names (the hit instance of a component that holds many). False if it is no low fence. */
	static bool TopOf(const FHitResult& Hit, double& OutTopZ);
};

/** Marks the level's low fences when it begins, and measures a jump for the tests (BSJumpWatch). */
UCLASS()
class BROKENSKY_API UBSFenceSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSFenceSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Marks the fences (true) or leaves them as the level has them (false). Returns how many components are low fences. */
	int32 SetOn(bool bOn);
	bool IsOn() const { return bMarked; }
	int32 GetCount() const { return Count; }

	/** Watches the player's hero for Seconds, every frame; the line is printed when it ends (and kept for ExpectJump). */
	void WatchJump(float Seconds);
	/** The last watch's numbers: where he ended, how many times he was in the air, how high his feet rose, how long he stood high. */
	bool GetLastJump(FVector& OutEnd, int32& OutStretches, float& OutRise, float& OutOnTop, int32& OutTurns) const;
	/** True if he stood on the ground when the last watch ended. */
	bool LastJumpEndedOnGround() const;

private:
	void HandleLevelAdded(ULevel* Level, UWorld* World);

	bool bMarked = false;
	int32 Count = 0;
	/** What the level gave each fence (may a character step up on it; its walkable slope), put back when the rule is switched off. */
	TMap<TWeakObjectPtr<UStaticMeshComponent>, TPair<TEnumAsByte<ECanBeCharacterBase>, FWalkableSlopeOverride>> Authored;
	bool bWatchEndedOnGround = false;

	bool bWatching = false;
	bool bWatched = false;
	double WatchUntil = 0.0;
	double WatchBegan = 0.0;
	FVector WatchStart = FVector::ZeroVector;
	FVector WatchEnd = FVector::ZeroVector;
	float WatchTop = 0.f;
	float WatchAir = 0.f;
	float WatchOnTop = 0.f;
	float WatchLastZ = 0.f;
	int32 WatchWay = 0;
	int32 WatchTurns = 0;
	int32 WatchStretches = 0;
	int32 WatchFrames = 0;
	bool bWatchWasInAir = false;
};

/** The fences' test commands, on the console and in test scripts. Gone in shipping builds. Results go to LogBrokenSky. */
UCLASS()
class BROKENSKY_API UBSFenceCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/** The rule on (1) or off (0: the fences as the level has them, for a "before"); says how many components are low fences. */
	UFUNCTION(Exec)
	void BSFences(int32 On = 1);

	/** Watch the hero's jump for Seconds: his feet's height every frame, the times he is in the air, where he ends. */
	UFUNCTION(Exec)
	void BSJumpWatch(float Seconds = 2.f);

	/**
	 * An error line unless the last watched jump ended beyond a line (Axis x or y; Side over or under; Value in level
	 * centimetres), on the ground, having been in the air at least once and in no more than MaxStretches stretches (a
	 * clean jump is one), with no more than MaxOnTopMs milliseconds standing on a low fence.
	 */
	UFUNCTION(Exec)
	void BSJumpExpect(FName Axis, FName Side, float Value, int32 MaxStretches = 1, int32 MaxOnTopMs = 0);

	/** An error line unless the last watch (a walk at a fence with no jump) ended on the near side of the line and never left the ground: the fence still stops one who walks. */
	UFUNCTION(Exec)
	void BSFenceExpectBlocked(FName Axis, FName Side, float Value);
};
