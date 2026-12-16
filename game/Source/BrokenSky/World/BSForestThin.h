#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSForestThin.generated.h"

class APlayerController;
class ULevel;
class UHierarchicalInstancedStaticMeshComponent;

/**
 * The woods thinned to about a third of their trees.
 *
 * The woods' trees are the level's foliage, and L_Zone is lane light's and not in Git, so the level does not change:
 * Tools/Fill/plan_thin.py decides outside the editor which trees go (clumps and gaps, the outline seen from the roads and
 * the village kept, lone trees, rows and small groups kept), and plan_fill.py writes the list into
 * Content/BrokenSky/Data/world_fill.json as "thin": the trees' mesh names, and a row [mesh index, x cm, y cm] per tree.
 * When L_Zone begins play, on every machine alike (single player, the dedicated server, every client), this subsystem
 * takes those trees out of the level's foliage components (an instance of a listed mesh standing within MatchCm of a
 * listed place), and does the same for a level added later (a level removed gives its trees back to the list, so they
 * go again when it comes back). Trees block, so the server and its clients must take away
 * the same: at the join a client asks its server (the request thin.ask, with this visit's number, its count and its
 * sign: a hash of the rows it found), every few seconds until it is answered; the server logs its verdict once a visit
 * (an error line when they differ) and answers (the notice thin.sign); the client logs the same verdict, or an error line
 * when no answer came. The far trees (ABSFarTrees) follow the foliage by themselves.
 *
 * Commands: BSForestThin (one line: what was taken away, what was not found), BSForestThinExpect <fewest taken> | all |
 * none (a test's check: an error line when fewer were taken; all: unless every listed tree was; none: unless this is the
 * zone with the thinning off). BS.ForestThin 0, or -BSNoForestThin on
 * the command line (a test's head, for the before), takes none away in single player; in a game with a server it cannot
 * be off, since a client must block where its server does.
 */
UCLASS()
class BROKENSKY_API UBSForestThinSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** One line: listed, taken away, not found, the components, the time. */
	FString Describe() const;

	int32 TakenCount() const { return Taken; }
	int32 ListedCount() const { return Rows.Num(); }

	/** L_Zone began play in this world (whether or not the thinning is on). */
	bool IsZone() const { return bZone; }

	/** The thinning is on here and its list was read. */
	bool IsActive() const { return bActive; }

	/** A hash of what was taken away, in the file's order: each row found, its mesh, and where the instance taken away
	 *  stood (10 cm). */
	uint32 Sign() const;

	/** The client's verdict at the join: "same", "differs", "no answer", "waiting" or "" (not asked here). */
	const FString& JoinState() const { return Join; }

	/** The server: a client's word (the request thin.ask). */
	void HearClient(APlayerController* From, int32 Ask, int32 ClientTaken, uint32 ClientSign);

	/** The client: the server's word (the notice thin.sign). */
	void HearServer(int32 Ask, int32 ServerTaken, uint32 ServerSign);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FRow
	{
		int32 Mesh = INDEX_NONE;
		FVector2D At = FVector2D::ZeroVector;
		bool bFound = false;
		int32 Part = INDEX_NONE;                    // into Parts: the component its instance was taken from
		FVector Removed = FVector::ZeroVector;      // where that instance stood
	};

	bool LoadList();
	void ThinLevel(ULevel* Level);
	void OnLevelAdded(ULevel* Level, UWorld* World);
	void OnLevelRemoved(ULevel* Level, UWorld* World);
	void AskServer();

	TArray<FString> MeshNames;
	TMap<FName, int32> MeshIndex;
	TArray<FRow> Rows;
	TArray<TMap<FIntPoint, TArray<int32>>> Cells;   // per mesh: cell of CellCm -> rows standing in it
	TArray<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Parts;   // every component thinned, as long as it lives
	TArray<TWeakObjectPtr<ULevel>> PartLevels;
	int32 Taken = 0;
	int32 Components = 0;
	double WorkSeconds = 0.0;
	bool bZone = false;
	bool bActive = false;
	FString Off;                                    // why none is taken away (empty: some is)
	FDelegateHandle LevelAddedHandle;
	FDelegateHandle LevelRemovedHandle;

	// the join (a client)
	FTimerHandle AskTimer;
	int32 AskId = 0;
	double AskSince = 0.0;
	bool bAnswered = false;
	FString Join;
};
