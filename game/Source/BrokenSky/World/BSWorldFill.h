#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSWorldFill.generated.h"

class AActor;
class AGameModeBase;
class APlayerController;
class UMaterial;
class UHierarchicalInstancedStaticMeshComponent;

/** One blocker as a machine placed it (world-fill-repair-001): its mesh (its index in the file), its row in the file and
 *  the transform it was given, in full: placed again from these very numbers, an instance reads back the same. */
struct FBSWorldFillBlocker
{
	int32 Mesh = INDEX_NONE;
	int32 Row = INDEX_NONE;
	FTransform Given;
};

/** One mesh of the file, how it is drawn, and what this machine placed of it. */
struct FBSWorldFillMesh
{
	FString Name;
	FString Kind;
	FString Path;
	int32 CullStart = 0;
	int32 CullEnd = 0;
	bool bShadow = true;
	bool bBlocks = false;
	bool bSkipped = false;               // not made on this machine (a server makes only what blocks)
	int32 WindCm = 0;
	bool bDistanceField = false;
	float SinkCm = 0.f;
	float Tilt = 0.f;
	float MaxSlopeDeg = 35.f;
	/** The transforms given to its part and each one's row in the file, in row order (kept for what blocks only). */
	TArray<FTransform> Transforms;
	TArray<int32> Rows;
	/** Its part (an index in the placer's parts), or none. */
	int32 Part = INDEX_NONE;
};

/** What a machine's blocking parts hold, read back from them: the count, the sign (to 10 cm, as the join compares), the
 *  exact sign (every bit of every placement, for a test's check on one machine), whether a part does not hold its rows
 *  (broken), and, where asked, each band's sign, count and index (mesh, its row's place) in row order. */
struct FBSWorldFillReading
{
	int32 Blocking = 0;
	uint32 Sign = 0;
	uint32 Exact = 0;
	bool bBroken = false;
	TArray<uint32> BandSign;
	TArray<int32> BandCount;
	TArray<TArray<FIntPoint>> BandAt;
};

/**
 * The zone's fill: bushes, big and lone rocks, lone trees, haystacks and the long grass along the roads' edges, over
 * the open land of the whole zone.
 *
 * Nothing of it is in a level. Tools/Fill/plan_fill.py decides every place outside the editor from the zone's data
 * (the roads, the water, the villages and their people, the quests' spots, what the flora already planted) and writes
 * Content/BrokenSky/Data/world_fill.json. When L_Zone begins play, on every machine alike (single player, the
 * dedicated server, every client), this subsystem reads it and puts each thing on the ground a trace finds under it:
 * the ground of the level as it is now, so a later change of the terrain does not leave a bush in the air. A place
 * whose trace meets anything but the Landscape (a house, a wall, a tree's trunk, a rock) or ground steeper than the
 * mesh allows is left out, and the log says how many. The same file and the same traces give the same places
 * everywhere, so what blocks (the big rocks, the haystacks, the lone trees) blocks the same on the server and on its
 * clients. A dedicated server makes only what blocks, and draws nothing. The World fill line ends what blocks with a
 * sign (a hash of every blocking mesh's place, to 10 cm), so a test can see that a server and its clients hold the same.
 *
 * Every mesh is one hierarchical instanced component of a transient actor (BSWorldFill), with the draw distances,
 * shadows, wind and collision the file gives it (the flora's own rules, Tools/Flora/flora_ue.py). Why not in a
 * level: L_Zone is lane light's, and a level of its own would be one more binary file two lanes could save; the data
 * file merges like text and the game places it the same way every time.
 *
 * Commands: BSWorldFill (what was placed and left out), BSWorldFillProbe [<fewest share blocked>] (a hero's capsule and
 * the navigation mesh against a few of each blocking mesh's places), BSWorldFillShow 0|1 (draws it or not, for a before and after
 * in the same run: what blocks keeps blocking), BSWorldFillExpect <fewest placed> [<fewest blocking>] (a test's check:
 * an error line when fewer were placed). The variable BS.WorldFill 0, or -BSNoWorldFill on the command line (a test's
 * head: `#! -Extra -BSNoWorldFill`, for a frame rate without it), makes none at all in single player (read when the zone
 * begins play). In a game with a server it only hides: what blocks still stands, unseen, so that a client and its
 * server never disagree about where a hero can walk.
 *
 * At the join (rounds 4 and 5, the judge's fourth and fifth reads): on each visit to the zone a client, as soon as it can
 * send, asks its server (the request fill.ask, with this visit's number, its blocking count and its sign), again every
 * few seconds until it is answered. The server compares them with its own for the world that player is in, logs its
 * verdict for him once a visit and answers (the notice fill.sign); the client logs the same verdict, or an error line
 * when no answer came in time. So no order of joins and travels can leave a visit unchecked.
 *
 * A client that differs is repaired, never punished. The file's rows fall in Bands bands by their row
 * number, and each machine signs each band's blockers as well. When they differ, the server's answer carries its bands'
 * signs and counts; the client asks for the rows of each band that differs, a page at a time (the request fill.rows, the
 * notice fill.page: each row its mesh, its row and the very transform the server placed it with), again later while an
 * answer does not come, for as long as the visit lasts. It checks every row as it comes, then takes its own blockers of
 * those bands out and the server's in, only in the meshes where they are not already the server's, in row order, and
 * reads them back: it then holds exactly the server's count and sign, or its own rows are put back. It logs one warning
 * with the count and the zone, and goes on. The hero is never held and the player never turned away over the scenery; a
 * repair that cannot be made (another file than the server's, a page that cannot be read, the zone ended first) is an
 * error line and the game goes on all the same, the server's guard of movement deciding where a hero can walk.
 * BSWorldFillJoin <word>|held is a test's check of the client's word at the join; -BSWorldFillDrop=<n> (not in a
 * shipping build) leaves n blockers out on this machine, to see one that differs and is repaired.
 */
UCLASS()
class BROKENSKY_API UBSWorldFillSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** One line: placed per kind, left out and why, the time it took. */
	FString Describe() const;

	/** Draw the fill or not (collision is not changed). */
	void Show(bool bShow);

	/** A few of each blocking mesh's places, checked: a hero's capsule swept through it stops on it, and (where this
	 * machine has a navigation mesh) its middle is cut out of the mesh. One line; a dedicated server logs it by itself
	 * 30 s after the zone begins play. */
	FString Probe(float& OutShareBlocked) const;

	int32 PlacedCount() const;
	int32 BlockingCount() const;

	/** Only what blocks is placed here, and nothing is drawn (a dedicated server, or the switch in a game with a server). */
	bool IsHidden() const;

	/** A client: its server's answer to this visit's ask (fill.sign). Compared with this machine's own fill; where they
	 *  differ, the repair begins (ServerFile and ServerRows: the server's file; ServerBands: its bands' signs). ServerVerdict
	 *  is the server's own verdict on this visit, given once at its first ask (1 the same, 2 not; 0 none given): the
	 *  client follows it, so a reading that changed between two asks asks for no page the server will not send.
	 *  ServerNumber: this player's number, as the server's own line names him (-1: not told). */
	void HearServer(int32 Ask, int32 ServerBlocking, uint32 ServerSign, bool bServerSignBroken, uint32 ServerFile, int32 ServerRows,
		uint32 ServerExact, const FString& ServerBands, int32 ServerVerdict, int32 ServerNumber);

	/** The server: a client's ask (fill.ask). Compared with this world's own fill, logged once a visit, and answered. */
	void HearClient(APlayerController* From, int32 Ask, int32 ClientBlocking, uint32 ClientSign, bool bClientSignBroken);

	/** The server: a client's request for one page of one band's rows (fill.rows), answered for his visit being judged. */
	void HearRowsAsked(APlayerController* From, int32 Ask, int32 Band, int32 Page);

	/** A client: one page of the server's rows of a band (fill.page). */
	void HearRows(int32 Ask, int32 Band, int32 Page, int32 Pages, int32 BandBlocking, const FString& Text);

	/** A client's word at the join: "not heard" before its server's answer, "same", "repairing" while it takes the
	 *  server's rows, then "repaired" or "not repaired"; "no answer" after its patience. */
	const FString& JoinState() const { return Join; }

	/** A client: its player's number as the server's answer told it, for a join so quick that the answer comes before his
	 *  player state (every packaged client, 13 Dec 2026); -1 before the answer. */
	int32 NumberTold() const { return OwnNumberTold; }

	/** A test's check (BSWorldFillJoin held): this client's parts, read back now, hold exactly what its server said it
	 *  holds, as they must: "same" with no row taken and no part written again, on a machine not made to differ, or
	 *  "repaired" on one made to differ (-BSWorldFillDrop), the rows it left out standing again. */
	bool HoldsTheServers(FString& OutSaid) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<class UBSWorldFillPlacer> Placer;

	/** The client: sends this visit's ask when it can, until it is answered or its patience ends. */
	void AskServer();

	/** The client: asks for the next page it needs, again (each time later) when an answer is late, until the repair is
	 *  made or the visit ends. */
	void RepairStep();

	/** The client: puts the server's rows in, signs again, and logs the one line of the repair. */
	void FinishRepair();

	/** The client: the repair is not made (why): an error line, and the game goes on as it is. */
	void RepairFailed(const FString& Why);

	/** The client: the server's numbers it was told (for the repair's line and the test's check). */
	int32 ServerBlockingHeard = 0;
	uint32 ServerSignHeard = 0;
	uint32 ServerExactHeard = 0;
	int32 OwnNumberTold = -1;
	bool bServerSignBrokenHeard = false;
	/** The client's repair: the bands to take, the band and page asked for, the band's blockers (pinned at its first
	 *  page; -1: not yet), the server's count for each band (empty when its table could not be read), the rows taken so
	 *  far and their numbers, when the last page was asked for and how long it waits before it asks again. */
	TArray<int32> RepairBands;
	TSet<int32> RepairBandSet;
	int32 RepairBandAt = 0;
	int32 RepairPage = 0;
	int32 RepairBandBlocking = -1;
	TArray<int32> ServerBandCounts;
	TArray<FBSWorldFillBlocker> RepairRows;
	TSet<int32> RepairRowsTaken;
	double RepairAskedAt = 0.0;
	double RepairRetry = 0.0;
	FTimerHandle RepairTimer;
	/** The client's repair, for the test's check: pages asked for (again included), taken, and answers dropped (to an ask
	 *  made again, after the first answer came). */
	int32 RepairAsks = 0;
	int32 RepairPagesTaken = 0;
	int32 RepairPagesDropped = 0;

	FString Off;
	FTimerHandle ServerProbe;
	FTimerHandle AskTimer;
	/** The client: this visit's number (each visit to the zone in this process has its own); when its first ask was sent,
	 *  which its patience counts from (0 until then: an answer before it is not taken); and its first call, at the
	 *  world's first tick after the zone's load (a test's hold of the first ask counts from it). */
	int32 AskId = 0;
	double AskSince = 0.0;
	double FirstCallAt = 0.0;
	/** The client: this visit's ask is closed (answered, or its patience ended): a later answer is not taken. */
	bool bAnswered = false;
	FString Join = TEXT("not heard");
	/** The server: the world time the zone began play, and whether its own probe has been made. */
	double BeganAt = 0.0;
	bool bProbed = false;
};

/** What places the fill in one world and keeps it: the subsystem's in the game, the editor's for the map's render. */
UCLASS(Transient)
class BROKENSKY_API UBSWorldFillPlacer : public UObject
{
	GENERATED_BODY()

public:
	/** Reads the file and places it all in this world (a dedicated server, or bOnlyWhatBlocks, only what blocks, hidden). */
	void Fill(UWorld& World, bool bOnlyWhatBlocks = false);

	/** Takes the fill out of its world again (bDestroy false: only lets go of it, when its world is going away). */
	void Clear(bool bDestroy = true);

	FString Describe() const;
	void Show(bool bShow);
	int32 PlacedCount() const { return Total; }
	int32 BlockingCount() const { return Blocking; }
	uint32 Sign() const { return BlockingSign; }
	uint32 ExactSign() const { return BlockingExact; }
	bool IsSignBroken() const { return bSignBroken; }
	bool IsHidden() const { return bHidden; }
	int32 DroppedOnPurpose() const { return Dropped; }

	/** The world the fill stands in (none once cleared). */
	UWorld* FillWorld() const;

	/** See UBSWorldFillSubsystem::Probe. Five places of each blocking mesh; a capsule swept level from four sides must stop
	 * on that very instance. OutShareBlocked is the share of the kind that did worst of the rocks, trees and haystacks (0
	 * when a kind that was placed could not be probed); small stones a hero steps over are listed, not counted. */
	FString Probe(float& OutShareBlocked) const;

	/** The file's rows fall in this many bands by their row number; each band's blockers are signed on their own too. */
	static constexpr int32 Bands = 64;

	/** The band of a row of the file (0 when the file has no rows). */
	int32 BandOf(int32 Row) const;

	/** Each band's sign and blocking count, as "<sign, 8 hex><count, 6 hex>" for each band in order (what the server
	 *  sends a client that differs); FromBandText reads one back (false when it is not that shape). */
	FString BandText() const;
	static bool FromBandText(const FString& Text, TArray<uint32>& OutSigns, TArray<int32>& OutCounts);
	const TArray<uint32>& BandSigns() const { return BandSign; }
	const TArray<int32>& BandCounts() const { return BandCount; }

	/** The file this machine read: a hash of its text and its number of rows (a repair needs the server's own file). */
	uint32 FileHash() const { return FileCrc; }
	int32 FileRows() const { return RowCount; }

	/** This machine's blockers in one band (from the index the last sign made), and Most of them from First, in row order:
	 *  the pages the server sends. */
	int32 BandBlockingCount(int32 Band) const;
	void BandPage(int32 Band, int32 First, int32 Most, TArray<FBSWorldFillBlocker>& Out) const;

	/** The file's rows in a band, of every kind: no band can hold more blockers. */
	int32 BandCapacity(int32 Band) const;

	/** A row of the server's for a repair: a mesh this file blocks with, a row of this band, and numbers that are a
	 *  placement. False, with why, when not. */
	bool IsServerRowFit(int32 Band, const FBSWorldFillBlocker& Row, FString& OutWhy) const;

	/** The client's repair: its blockers in RepairBands are replaced by FromServer (the server's rows of exactly those
	 *  bands), in the meshes where they are not already exactly the server's, each such part written again in row order,
	 *  and the counts and signs worked out again from the parts. Nothing is changed and it is false, with why, when the
	 *  server's rows cannot be placed here (IsServerRowFit, a row outside those bands or given twice, a mesh that cannot
	 *  be loaded); when the parts then do not read back as ServerBlocking and ServerSign, this machine's own rows are put
	 *  back and it is false. OutAdded and OutRemoved count the rows that were not already here as the server has them,
	 *  and this machine's own it took away, against the instances its parts held (a row whose instance was missing is
	 *  added). The old parts are destroyed only after the last read of the new ones (every new part holds its rows, on
	 *  the file's own mesh, and the whole read gives the server's count and sign): OutRead is that read (the judge's
	 *  third read). */
	bool Repair(const TSet<int32>& RepairBands, const TArray<FBSWorldFillBlocker>& FromServer, int32 ServerBlocking, uint32 ServerSign,
		int32& OutAdded, int32& OutRemoved, FBSWorldFillReading& OutRead, FString& OutWhy);

	/** What the blocking parts hold now, read back from them (the signs as SignBlockers makes them); each band's sign,
	 *  count and index too with bBands. */
	void ReadBlockers(FBSWorldFillReading& Out, bool bBands) const;

	/** A machine made to differ (-BSWorldFillDrop): the rows it left out are in their parts again, and one part was
	 *  written again for each mesh they belong to (where they stand is the exact sign's to say, against the server's). */
	bool DroppedAreBack(FString& OutSaid) const;

	/** The rows a repair put right on this machine (added and taken away), 0 when none was made; the parts it wrote. */
	int32 RepairedRows() const { return Repaired; }
	int32 PartsRewritten() const { return Rewritten; }

private:
	UPROPERTY(Transient)
	TObjectPtr<AActor> Holder;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Parts;

	TArray<FString> PartKinds;         // each part's kind (rock, tree, hay ...), in the order of Parts

	/** A part for one mesh of the file, with its transforms (the mesh's own; the static mesh already loaded); bKeep: it
	 *  becomes the mesh's part (a repair keeps its new parts apart until they read back as the server's). */
	UHierarchicalInstancedStaticMeshComponent* MakePart(int32 MeshIndex, class UStaticMesh* Static, bool bKeep);

	/** A mesh's part holds its rows: there when it has rows, on the file's own mesh, one instance for each, each read back
	 *  where it was given (within 1 cm, a thousandth of a turn, a thousandth of a size). */
	bool PartHoldsItsRows(int32 MeshIndex) const;

	/** Counts what blocks again, reading each blocker back, and works out the sign and each band's sign, count and index. */
	void SignBlockers();

	/** A mesh's part, or none (none made, or its component gone). */
	UHierarchicalInstancedStaticMeshComponent* PartOf(int32 MeshIndex) const;


	TArray<FBSWorldFillMesh> Meshes;   // the file's meshes, in its order (a blocking one keeps its rows and transforms)
	TArray<uint32> BandSign;
	TArray<int32> BandCount;
	TArray<TArray<FIntPoint>> BandAt;  // each band's blockers (mesh, index in its rows), in row order
	TArray<FBSWorldFillBlocker> DroppedRows;   // what -BSWorldFillDrop left out, where this machine would have put it
	TArray<int32> RowMesh;             // each row's mesh, as the file gives it (INDEX_NONE: a row that cannot be read)
	uint32 BlockingExact = 0;          // every bit of every blocker's placement (a test's check on one machine)
	uint32 FileCrc = 0;
	int32 RowCount = 0;
	int32 Repaired = 0;
	int32 Rewritten = 0;
	TMap<int32, int32> RewrittenByMesh;   // the parts a repair wrote again, for each mesh

	TMap<FString, int32> PlacedByKind;
	TMap<FString, int32> LeftOut;
	int32 Total = 0;
	int32 Blocking = 0;                // what blocks: a dedicated server places these alone, so its count matches its clients'
	uint32 BlockingSign = 0;           // a hash of where each of them stands (10 cm): the same on the server and its clients
	bool bHidden = false;              // only what blocks, drawn nowhere (a server, or the switch in a game with a server)
	bool bSignBroken = false;          // a blocking part took fewer instances than it was given: no sign (an error line)
	int32 Dropped = 0;                 // blockers left out on purpose by -BSWorldFillDrop (a test of the join's check)
	double Seconds = 0.0;
	FString Problem;
};

/**
 * The fill in the editor's world, for the final render of the game's map (Tools/Map/render_map.py takes its tiles from
 * the editor's level, where the game's fill is not): Tools/Fill/ue_fill_editor.py calls these. The actor is transient:
 * a save of the level never writes it. Only in L_Zone; the preview goes again when its world is cleaned up (another
 * level opened, the editor closed) and before Play in the editor starts.
 */
UCLASS()
class BROKENSKY_API UBSWorldFillLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Places the fill in the editor's world (any earlier preview is taken out first). Returns the World fill line. */
	UFUNCTION(BlueprintCallable, Category = "BrokenSky|World")
	static FString PlaceFillInEditorWorld();

	/** Takes the editor's preview out again. Returns how many it held. */
	UFUNCTION(BlueprintCallable, Category = "BrokenSky|World")
	static int32 ClearFillInEditorWorld();

	/** The editor: each grass output slot of a material and its link, "<grass output>|<slot index>|<slot>|<node>|<output
	 * index>" (an unlinked slot: no node and -1), which the engine's Python cannot read (a protected property). Tools/Look/ue_update_road_node.py compares them before and after it
	 * changes the road node, so a swap of two outputs of one node shows. Empty in a cooked game. */
	UFUNCTION(BlueprintCallable, Category = "BrokenSky|World")
	static TArray<FString> GrassSlotLinks(UMaterial* Material);

	/** The editor: lets go of the file a loaded asset's package was read from (its loader keeps it open), as a save does
	 * before it writes, so Tools/Look/ue_update_road_node.py can put its kept copy of the file back. False in a game. */
	UFUNCTION(BlueprintCallable, Category = "BrokenSky|World")
	static bool LetGoOfPackageFile(UObject* Asset);

	/** The game module's shutdown: lets go of the preview (its world is going or gone) and takes the editor callbacks off
	 * while the engine's delegates still exist. */
	static void ForgetEditorFillAtShutdown();
};
