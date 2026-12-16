#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstancedStaticMeshDelegates.h"
#include "BSFarTrees.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class ULevel;

/** One kind of tree: the level's own foliage component, and this actor's copy of it that draws where that one has ended. */
USTRUCT()
struct FBSFarTreeKind
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> Near;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Far;

	/** What the foliage component looked like when the copy was made (StampOf); another stamp now: the copy is made again. */
	uint32 Stamp = 0;

	/** The foliage component said that its trees changed (an instance added, taken away or moved to another index). */
	bool bChanged = false;

	/** A copy could not be made (a tree could not be read): tried again at the next slow look or when the trees change, not every frame. */
	bool bFailed = false;
};

/**
 * The zone's trees seen from far, at every quality level (lane light, task light-003, 2 Dec 2026).
 *
 * The trees are the level's placed foliage. Below Epic the graphics settings give every foliage component an end
 * distance (600 m at Low), so a long view lost its woods: empty grass where Epic has trees. This actor puts them
 * back as cheaply as the engine allows. For every foliage component of a tree that has an end distance it makes a
 * copy of the same mesh with the same trees, and tells the copy to begin drawing at that very distance
 * (InstanceMinDrawDistance): the level's tree is drawn up to it, the copy from it. Both tests take the distance
 * from the tree's middle to the main view and both count the distance itself in, so a tree that stands at exactly
 * that distance, to the last bit of a float, is drawn by both: the same mesh in the same place, which shows as one
 * tree. That overlap is accepted; a gap would show.
 * The copy is simpler: it casts no shadow, does not sway, has no collision and is no part of the lit scene's
 * distance fields. It is the same Nanite mesh, which far away is a few triangles. It keeps the tree's own tint: the
 * copy takes the component's random seed and its trees in the same order, and the engine draws the per-instance
 * random number from those two.
 *
 * Nothing is saved in the map but this actor itself: the copies are made in the running game from the foliage as it
 * stands, and only while they are needed. At Epic the trees have no end distance and there is no copy at all. A
 * dedicated server makes none. Which tree stands where, and that it blocks, is the foliage's alone: a quality level
 * changes how far a tree is drawn in full, never whether it is there.
 *
 * It does not know the settings' levels: it looks at the foliage components themselves, so it follows whatever
 * gives them an end distance (the settings window, a console command, the map's own foliage types).
 *   every frame, also while the game is paused (the settings window may be open then): each known tree component:
 *                    is it still there, registered and a tree's, has it an end distance, is the copy there,
 *                    registered and beginning at that distance (a few dozen numbers compared). A change of the
 *                    settings is followed in the frame after it at the latest. A component that is unregistered for
 *                    a while keeps its entry and gets its copy back in the frame it is registered again.
 *   every CheckSeconds, and when a level comes or goes: which foliage components of trees there are, whether a
 *                    known one's trees are still the ones copied (its stamp: the count, the mesh, the seeds, the
 *                    materials and eight of its trees' places, turns and sizes), and a copy that could not be made
 *                    is tried again. The engine also says when instances are added or taken away
 *                    (FInstancedStaticMeshDelegates); the copy is then made again in the next frame.
 *   Not noticed: a tree moved or turned in its place that is none of the eight looked at. Nothing in this game
 *   moves foliage while it runs.
 * A foliage component is known by its owner's class name, not by a cast: the game does not link the foliage module.
 * Only one such actor works in a world. Another one rests while one works (whichever came first), says so in the
 * log once, and takes the work over at its next slow look when the working one is gone.
 *
 * Tools/Flora/ue_scatter_zone.py places one in the zone (tag FloraZone). Commands: BSFarTrees, BSFarTreesExpect
 * (BSLightCheats.h): they only look, they change nothing.
 */
UCLASS()
class BROKENSKY_API ABSFarTrees : public AActor
{
	GENERATED_BODY()

public:
	ABSFarTrees();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * In numbers, as things stand (nothing is changed): the kinds of tree in the level's foliage and their trees, the
	 * kinds that have a copy and the copies' trees, the nearest and the farthest distance (cm) at which a copy begins
	 * (0 when there is none), and how many kinds are not as they should be: a tree component with an end distance
	 * and no registered copy; a copy that begins elsewhere than its foliage ends, has another count of trees, another
	 * mesh or another stamp, whose eight sampled trees do not stand where the foliage's stand, or that waits to be
	 * made again; a copy whose foliage has no end distance or is gone.
	 */
	void Count(int32& OutKinds, int32& OutTrees, int32& OutCopies, int32& OutCopied, int32& OutNearestStart, int32& OutFarthestStart, int32& OutWrong) const;

	/** The same in words, for the log. */
	FString Describe() const;

	/** The far trees of a world: the actor that works, or else the first one found, or none. */
	static ABSFarTrees* Find(const UWorld* World);

	/** True for the one actor of its world that draws the far trees. */
	bool IsWorking() const { return bWorking; }

	/** A foliage component is a tree's when its mesh's name begins with one of these. */
	UPROPERTY(EditAnywhere, Category = "Far trees")
	TArray<FString> MeshNameStarts;

	/** How often the level's foliage is looked through for tree components and changed trees, in seconds. */
	UPROPERTY(EditAnywhere, Category = "Far trees", meta = (ClampMin = "0.1"))
	float CheckSeconds = 1.f;

	/** Where a copy ends (cm): farther than any view of the zone. The engine cuts by distance only what has an end. */
	UPROPERTY(EditAnywhere, Category = "Far trees", meta = (ClampMin = "1"))
	int32 EndCm = 3000000;

private:
	bool IsTreeMesh(const UHierarchicalInstancedStaticMeshComponent* Component) const;
	bool IsTree(const UHierarchicalInstancedStaticMeshComponent* Component) const;
	bool Wanted(const UHierarchicalInstancedStaticMeshComponent* Near) const;
	uint32 StampOf(const UHierarchicalInstancedStaticMeshComponent* Near) const;
	bool SameSamples(const UHierarchicalInstancedStaticMeshComponent* Near, const UInstancedStaticMeshComponent* Far) const;
	UInstancedStaticMeshComponent* MakeCopy(UHierarchicalInstancedStaticMeshComponent* Near, int32 StartCm);
	void DropCopy(FBSFarTreeKind& Kind);

	/** Begins to work unless another actor of this world works already. True when this one works afterwards. */
	bool TryToWork();
	/** The slow look: takes the work over if nobody has it; which tree components there are; whether the known ones' trees changed. */
	void LookThrough();
	/** Every known tree component against its copy (the look of every frame). Returns how many copies were made, moved or taken away. */
	int32 Follow();

	void OnLevelChanged(ULevel* Level, UWorld* World);
	void OnInstancesChanged(UInstancedStaticMeshComponent* Component, TArrayView<const FInstancedStaticMeshDelegates::FInstanceIndexUpdateData> Updates);

	UPROPERTY(Transient)
	TArray<FBSFarTreeKind> Kinds;

	/** Whether a mesh of this name is a tree's, as MeshNameStarts said when it was first asked. */
	mutable TMap<FName, bool> TreeNames;

	FTimerHandle LookTimer;
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;
	FDelegateHandle InstancesHandle;
	bool bWorking = false;
	bool bSaidResting = false;
};
