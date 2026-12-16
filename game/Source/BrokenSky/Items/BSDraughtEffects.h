#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSDraughtEffects.generated.h"

class ACharacter;
class APawn;
class UCameraComponent;
class UMaterialInstanceDynamic;

/**
 * The Dreamer's Draught's swimming head. While a hero has a blessing of the stat "haze" (draughts.json; the
 * rune subsystem gives and times it where the rules run, and tells his client):
 *
 *  - his own screen swims: M_DreamerHaze on his camera, its Strength eased in over HazeEaseIn and out over HazeEaseOut
 *    (UBSItemSettings), a slow wave and sway, a soft double image and a pink tint, nothing that flashes;
 *  - his steps drift a little sideways while he walks (DriftFor: ABSPlayerController adds it to his sideways input), so
 *    that he walks crooked and can steer against it;
 *  - his body sways from the feet, to the sides and to and fro.
 *
 * The screen and the drift are his own client's alone. Other players see the sway and the crooked path he walks: where
 * the rules run every hero's haze is known; a joined client is told of another player's by the notice "draught.sway"
 * (TellSway, sent by the server when he drinks).
 */
UCLASS()
class BROKENSKY_API UBSDraughtEffects : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSDraughtEffects* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Where the rules run, after a draught was drunk: every other player's client is told how long this hero sways. */
	void TellSway(APawn* Hero);

	/** The haze on this hero now, 0 to 1, eased in and out: his blessing where it is known (where the rules run; his own
	 *  client), else what the server told of it. */
	float HazeOf(const APawn* Hero) const;

	/** The sideways drift of the local player's hero now, as a share of a full sidestep (0 without haze or input). */
	float DriftFor(const APawn* Hero, float Forward, float Right) const;

	/** For the tests: the screen's Strength now, and the last sway's lean of this hero (degrees). */
	float GetScreenStrength() const { return ScreenStrength; }
	FVector2D GetSwayOf(const APawn* Hero) const;

private:
	static void RegisterOnce();
	void TickScreen(APawn* Own);
	void TickSway();
	void ClearScreen();

	/** A hero whose body sways now, and its mesh's turn before the sway (put back when it ends). */
	struct FSwaying
	{
		TWeakObjectPtr<ACharacter> Body;
		FQuat Base = FQuat::Identity;
		FVector2D Lean = FVector2D::ZeroVector;
		float Phase = 0.f;
	};
	TArray<FSwaying> Swaying;

	/** Another player's haze as the server told it (world seconds it began and ends). */
	struct FTold
	{
		double Begins = 0.0;
		double Ends = 0.0;
	};
	TMap<TWeakObjectPtr<APawn>, FTold> Told;
	/** When a hero's own haze (his blessing) was first seen this time (X), and when it was to end as last seen (Y): a
	 *  second swig while it lasts starts its time anew but does not ease the screen in a second time (the judge's read of
	 *  6 Dec). Gone when the haze is; a haze seen after the last one's end begins anew, even with no frame between. */
	mutable TMap<TWeakObjectPtr<const APawn>, FVector2D> HazeSince;

	TWeakObjectPtr<UCameraComponent> HazeCamera;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HazeMaterial;
	float ScreenStrength = 0.f;
	bool bMaterialMissing = false;
};
