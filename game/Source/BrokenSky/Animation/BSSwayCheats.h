#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/CheatManager.h"
#include "BSSwayCheats.generated.h"

class ACameraActor;
class UBSSwayAnimInstance;
class USkeletalMeshComponent;

/**
 * The test commands of the sway (BSSway.h), on the console and in test scripts (Tools/Tests/anim_sway_*.txt).
 * A cheat manager extension: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults.
 *
 * A chain is named as in sway.json ("cloak", "hair", "tail"); "mount.tail" is the chain of the mount under the hero.
 */
UCLASS()
class BROKENSKY_API UBSSwayCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers(UWorld* World);

	/** 0: the clips alone. 1: the sway. 2: the engine's trail nodes of the graph, as before D028. */
	UFUNCTION(Exec)
	void BSSway(int32 Mode = 1);

	/** Reads Content/BrokenSky/Data/sway.json again; every body takes its profile anew. */
	UFUNCTION(Exec)
	void BSSwayReload();

	/** The debug lines on or off (a line per body when it takes its profile). */
	UFUNCTION(Exec)
	void BSSwayLog(int32 On = 1);

	/** From now: the widest lag, the farthest tip and the deepest joint are counted afresh, for the hero and his mount. */
	UFUNCTION(Exec)
	void BSSwayMark();

	/** The hero's and his mount's profile and every chain's numbers. */
	UFUNCTION(Exec)
	void BSSwayStatus();

	/**
	 * A check line that says yes or NO. What: live (1 if the mesh has skin on the chain), lag and lag_max (degrees
	 * between the chain's line in the clip and as it swings), offset and offset_max (centimetres from the tip to its
	 * place in the clip), deep_max (centimetres a joint was inside a capsule of the body), rest (seconds from the body's
	 * last movement to the part's last swing; NO while it still swings), limit_share (0 to 1: frames at a limit),
	 * under, under_min and under_max (degrees under level of the line from the chain's root to its tip: 90 hangs
	 * straight down, 0 is level; the least and the most since the mark), stream (0 to 1: how much of the stream is in),
	 * tip_up (centimetres from the level of the body's feet up to the tip).
	 * A chain is the hero's; "mount." before it is his mount's, "watched." the body BSSwayWatch found.
	 */
	UFUNCTION(Exec)
	void BSSwayExpect(const FString& Chain, const FString& What, float Min = 0.f, float Max = 0.f);

	/** How many solves a frame and what they cost, since the last call. */
	UFUNCTION(Exec)
	void BSSwayCost();

	/** How many bodies of the world have a profile, skin on a chain, and sway now. */
	UFUNCTION(Exec)
	void BSSwayWho();

	/**
	 * A camera that goes with the hero: Yaw round from his front (90 his right side, 180 behind), Distance from him,
	 * Up over his feet, looking at AtUp over his feet. Distance 0: the game's own camera again.
	 */
	UFUNCTION(Exec)
	void BSSwayCam(float Yaw = 90.f, float Distance = 420.f, float Up = 110.f, float AtUp = 100.f);

	/** The hero's body is this mesh of the heroes' skeleton (a townsman's, a warden's): /Game/... or a name under Characters. */
	UFUNCTION(Exec)
	void BSSwayMesh(const FString& Mesh);

	/** The hero is put Forward centimetres ahead in one frame (a teleport in the middle of a run). */
	UFUNCTION(Exec)
	void BSSwayJolt(float Forward = 2000.f);

	/**
	 * For tuning in a running game: one number (or a pair, first bone and last) of a chain, by the data file's own
	 * names: BSSwaySet Hero cloak* travel 0.08, BSSwaySet Hero cloak* stream.under_deg 40 32. A chain name that ends
	 * in a star takes every chain that begins so. Nothing is written to the file; BSSwayReload brings the file back.
	 */
	UFUNCTION(Exec)
	void BSSwaySet(const FString& Profile, const FString& Chain, const FString& Field, float First, float Last = -99999.f);

	/**
	 * The camera of BSSwayCam goes with somebody else: the body nearest the hero (not his own, not his mount) whose
	 * mesh's name has MeshPart in it (* for any) and whose mesh has skin on Chain (* for any). Moving 1: only one who
	 * moves; 2: one who moves if there is one. Who moves is told by where each body was at the last BSSwaySeen (call
	 * it a second before). The log says who, how far and how fast. BSSwayStatus, BSSwayMark and BSSwayExpect reach that body as
	 * "watched." (BSSwayExpect watched.cloak rest 0 1.5). BSSwayCam with distance 0 ends it.
	 */
	UFUNCTION(Exec)
	void BSSwayWatch(const FString& MeshPart, const FString& Chain, float Yaw = 90.f, float Distance = 420.f, float Up = 110.f, float AtUp = 100.f, int32 Moving = 0);

	/** Notes where every body with a sway is now: BSSwayWatch then knows who has moved since, and how fast. */
	UFUNCTION(Exec)
	void BSSwaySeen();

	/** A line in the log that says where a long test is (Tools/Tests/anim_sway_all.txt names each test as it begins). */
	UFUNCTION(Exec)
	void BSSwayNote(const FString& Text);

	virtual void BeginDestroy() override;

private:
	UBSSwayAnimInstance* FindBody(const FString& Chain, FString& OutChain, FString& OutWho) const;
	bool TickCamera(float DeltaSeconds);
	void StartCamera();

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;

	/** The body BSSwayWatch found; none: the camera goes with the hero. */
	TWeakObjectPtr<USkeletalMeshComponent> Watched;

	/** Where each body was at BSSwaySeen, and when (the world's seconds). */
	TMap<TWeakObjectPtr<const AActor>, FVector> SeenAt;
	double SeenWhen = 0.0;

	FTSTicker::FDelegateHandle CameraTicker;
	float CamYaw = 90.f;
	float CamDistance = 420.f;
	float CamUp = 110.f;
	float CamAtUp = 100.f;
	int64 CostFrame = 0;
};
