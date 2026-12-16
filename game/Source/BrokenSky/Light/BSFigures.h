#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSFigures.generated.h"

class AActor;
class APawn;
class UMeshComponent;

/**
 * The figures' mark (lane light, task light-004, 2 Dec 2026).
 *
 * Since 2 Dec 2026 the world's shade is darker again, and people, heroes, creatures and mounts keep a lighter
 * shade of their own so that they stand out from the wall or the grass behind them. For that the picture has to know
 * which of its pixels are a figure. This subsystem marks them: every mesh of every pawn in the world (and of what is
 * attached to it: a weapon, a mount's tack) is drawn into the engine's custom depth with the stencil value Stencil.
 * The shade lift's post-process material (Tools/Light/ue_build_shade_lift.py, M_ShadeLift) reads that value and gives
 * a figure its own floor, tint and rim; the numbers are in Content/BrokenSky/Data/light.json with the lift's others.
 *
 * It knows no class of the game: a figure is a pawn (the engine's class). Its meshes are the skinned and static mesh
 * components of the pawn and of the actors attached to it that move with it. Not a figure's mesh: a name plate (a
 * widget), a mesh that keeps a place of its own in the world (a creature's aim line), a mesh that is no longer
 * attached to its actor's root (a weapon let go of), and any mesh that carries the component tag NoFigureTag.
 *
 * The custom stencil is shared by the whole game, so this is the rule for everybody: **the values 128 to 255 mean
 * "a figure"** (the material reads "Stencil or more"). Whoever wants an outline on a figure and the mark too gives a
 * value of Stencil or more; a value under Stencil on a figure's mesh takes the figure's own shade from it for as long
 * as it is there. A mesh that somebody else already draws into the custom depth, or whose stencil write mask somebody
 * has set, is left alone whatever its value, and counted: only what this subsystem wrote is ever taken off by it, from
 * a mesh that still carries exactly Stencil, and the stencil value it had before comes back (also when the world ends).
 *
 * How it follows the world: a new pawn is marked in the frame after it is spawned, and every CheckSeconds one look
 * goes through every pawn (gear put on since, a body built late) and through everything it marked (a weapon let go
 * of loses the mark). So a piece of gear put on between two looks is unmarked for at most that long. Nothing is saved
 * anywhere. A dedicated server has none. `bs.Light.Figures 0` takes the mark off again (for a before and an after,
 * and for measuring what the custom depth costs); commands: BSFigures, BSFiguresExpect (BSLightCheats.h).
 */
UCLASS()
class BROKENSKY_API UBSFigureSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The custom depth stencil value of a figure. The material reads this value or more as a figure. */
	static constexpr int32 Stencil = 128;

	/** How often every pawn is looked through, in seconds. */
	static constexpr float CheckSeconds = 0.5f;

	/** How many steps of attachment are followed down from a pawn (a quiver on a saddle on a mount). */
	static constexpr int32 AttachDepth = 4;

	/** A mesh component on a pawn that is no part of the figure carries this component tag ("BSNoFigure"). */
	static const FName NoFigureTag;

	static UBSFigureSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/**
	 * As things stand (nothing is changed): the pawns of the world, their meshes that carry the mark, their meshes
	 * that could and do not (hidden ones are not counted), and the meshes left to somebody else's stencil value.
	 * Each mesh is counted once.
	 */
	void Count(int32& OutPawns, int32& OutMarked, int32& OutUnmarked, int32& OutOthers) const;

	/** The same in words, for the log. */
	FString Describe() const;

	/** Looks through every pawn and every marked mesh now. Returns how many meshes were marked or unmarked by it. */
	int32 Look();

	/** How many meshes were marked in the frame after their pawn was spawned, since this world began. */
	int32 GetMarkedWhenNew() const { return MarkedWhenNew; }

private:
	static bool IsFigureMesh(const UMeshComponent* Mesh);
	static bool Wanted();
	static bool SlowLookWanted();

	/** Every mesh of one figure: the pawn's own and those of the actors attached to it, each once. */
	static void Gather(const AActor* Pawn, TArray<UMeshComponent*>& Out);

	/** Whether the mesh's actor is a pawn or is still attached to one. */
	static bool BelongsToPawn(const UMeshComponent* Mesh);

	int32 MarkPawn(APawn* Pawn);
	static bool Unmark(UMeshComponent* Mesh, int32 ValueBefore);
	void OnActorSpawned(AActor* Actor);
	void LookAtNew();
	void SlowLook();

	/** The meshes this subsystem marked, each with the stencil value it had before: only these are ever unmarked by it. */
	TMap<TWeakObjectPtr<UMeshComponent>, int32> Marked;

	/** The pawns spawned in this frame: marked in the next. */
	TArray<TWeakObjectPtr<APawn>> NewPawns;

	FTimerHandle LookTimer;
	FTimerHandle NewTimer;
	FDelegateHandle SpawnedHandle;
	bool bWasWanted = true;
	int32 MarkedWhenNew = 0;
};
