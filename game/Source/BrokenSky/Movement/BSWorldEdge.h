#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSText.h"
#include "BSWorldEdge.generated.h"

class AActor;
class APawn;
class UBoxComponent;

/**
 * The world's edge. The playable land is the big map's frame (UBSUISettings: MapPlanSize,
 * MapPlanOrigin, MapCmPerPlanPixel) less InsetCm on every side. The values are the defaults below; one written in
 * Config/DefaultGame.ini under [/Script/BrokenSky.BSWorldEdgeSettings] takes their place (none is written there now).
 * Distances are centimetres.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: the world's edge"))
class BROKENSKY_API UBSWorldEdgeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UBSWorldEdgeSettings* Get() { return GetDefault<UBSWorldEdgeSettings>(); }

	/** Off: no wall, no notice, no clamp (a test of the land beyond). */
	UPROPERTY(EditAnywhere, Config, Category = "Edge")
	bool bEnabled = true;

	/** How far inside the big map's frame the wall's inner face stands: the hero's arrow always stays on the map. */
	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (ClampMin = "0", Units = "cm"))
	float InsetCm = 4000.f;

	/** The wall's thickness outward: nothing that moves in one frame passes it. */
	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (ClampMin = "100", Units = "cm"))
	float ThicknessCm = 5000.f;

	/** The wall's foot and top (world Z): under the deepest water and over the highest glide. */
	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (Units = "cm"))
	float BottomCm = -200000.f;

	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (Units = "cm"))
	float TopCm = 500000.f;

	/** The notice shows when the player's hero comes within this of the wall's inner face... */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "0", Units = "cm"))
	float NoticeDistanceCm = 500.f;

	/** ...once, until he has gone back further than this from it. When he turns back a metre past where it came, a
	 *  notice still on the screen goes at once. A hero in the air heading at the wall gets it at GlideTurnCm. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice", meta = (ClampMin = "0", Units = "cm"))
	float NoticeRearmCm = 1500.f;

	/** The notice at each edge: the northern mountains, the
	 *  southern plain, the east, the west. Their names are in design/names.json among the creatures. */
	UPROPERTY(EditAnywhere, Config, Category = "Notice")
	FString NoticeNorth = BSLOC("You cannot go further: scree stalkers hunt in the mountains beyond.");

	UPROPERTY(EditAnywhere, Config, Category = "Notice")
	FString NoticeSouth = BSLOC("You cannot go further: tallgrass shriekers roam the plain beyond.");

	UPROPERTY(EditAnywhere, Config, Category = "Notice")
	FString NoticeEast = BSLOC("You cannot go further: briarhide wolves hunt in the wilds beyond.");

	UPROPERTY(EditAnywhere, Config, Category = "Notice")
	FString NoticeWest = BSLOC("You cannot go further: mossjaw crawlers lurk in the woods beyond.");

	/** A glide that heads at the wall within this of it turns along it (a wall met head on closes the wing and drops
	 *  the hero): at GlideTurnRate far off, three times that at the wall; into a corner it turns back out. */
	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (ClampMin = "0", Units = "cm"))
	float GlideTurnCm = 1200.f;

	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (ClampMin = "0"))
	float GlideTurnRate = 120.f;

	/** Any pawn found beyond the wall (moved without a sweep, or loaded there) is set down inside, this far in. */
	UPROPERTY(EditAnywhere, Config, Category = "Edge", meta = (ClampMin = "0", Units = "cm"))
	float SetBackInCm = 300.f;
};

/**
 * Four invisible boxes along the playable land's edges, made in every game world (a dedicated server's too, so its
 * movement checks enforce them): they block pawns only (a hero walking, riding, gliding or swimming, the AI players,
 * the creatures) and nothing else (no camera, no trace by channel); nothing is drawn. The player's hero gets a notice
 * at NoticeDistanceCm, once per approach. A pawn found beyond the wall is set down inside on the authority.
 */
UCLASS()
class BROKENSKY_API UBSWorldEdgeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSWorldEdgeSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bReady; }

	/** The playable land (world cm, X and Y): the wall's inner faces. */
	FBox2D GetPlayable() const { return Playable; }
	/** Whether the edge is up in this world. */
	bool IsReady() const { return bReady; }
	/** The nearest point at least InsetIn inside the playable land (the point itself when it is that far in). */
	FVector2D ClampInside(const FVector2D& At, float InsetIn) const;
	/** How far At is inside the playable land (negative beyond it), and which side is nearest: 0 N, 1 S, 2 E, 3 W. */
	float DistanceInside(const FVector2D& At, int32& OutSide) const;
	/** How far At is inside one side's wall (0 N, 1 S, 2 E, 3 W; negative beyond it). */
	float DistanceToSide(const FVector2D& At, int32 Side) const;
	/** A glide's heading (degrees) at At, turned along a wall it heads at within GlideTurnCm (UBSGlideComponent). */
	float TurnGlideAlong(const FVector& At, float HeadingDeg, float DeltaTime) const;
	/** The playable land from the settings alone (no world): for a save read before the world plays. */
	static FBox2D PlayableFromSettings();

	/** The notices shown so far in this world (a test counts them). */
	int32 GetNoticesShown() const { return NoticesShown; }
	/** Notices taken down while they still showed, because the hero turned back. */
	int32 GetNoticesTakenDown() const { return NoticesTakenDown; }
	/** Of those, the ones seen off the screen when their fade was over, sooner than their own two seconds. */
	int32 GetNoticesGoneEarly() const { return NoticesGoneEarly; }
	/** Pawns set back inside so far, and the last of them (null when it is gone). */
	int32 GetSetBacks() const { return SetBacks; }
	APawn* GetLastSetBack() const { return LastSetBack.Get(); }
	/** The text of the last notice ("" before any). */
	const FString& GetLastNotice() const { return LastNotice; }

private:
	/** The four boxes; false when they could not all be made (then there is no edge in this world). */
	bool MakeWalls(UWorld& World);
	void SetBackPawns();
	/** The Landscape's height at At (world cm), passing trees, rocks and roofs above it; false where there is none. */
	bool LandscapeHeight(const FVector2D& At, double& OutZ, const AActor* Ignore) const;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Walls;

	FBox2D Playable = FBox2D(ForceInit);
	bool bReady = false;
	bool bWarned = false;
	bool bNoticeUp = false;
	float NoticeShownAt = 0.f;
	int32 NoticesShown = 0;
	int32 NoticesTakenDown = 0;
	int32 NoticesGoneEarly = 0;
	double NoticeCameAt = 0.0;      // the interface's clock (FBSUIModel::Now) when the last notice came
	double GoneCheckAt = -1.0;      // when a notice taken down is looked at again (the same clock); -1: none waiting
	int32 SetBacks = 0;
	TWeakObjectPtr<APawn> LastSetBack;
	FString LastNotice;
	double NextSetBack = 0.0;
};
