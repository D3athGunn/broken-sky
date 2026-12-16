#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "Containers/Ticker.h"
#include "BSFeetCheats.generated.h"

class ABSCreature;
class ACameraActor;

/**
 * The creature feet test's commands (Tools/Tests/creature_feet.txt): a camera at hoof height beside a creature,
 * held on its own heading, its stance shown on demand, and how high its lowest points are over the floor.
 * A cheat manager extension (development builds only), registered after the engine starts; results go to LogBrokenSky.
 */
UCLASS()
class BROKENSKY_API UBSFeetCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	static void RegisterWithCheatManagers();

	/**
	 * A camera held beside the nearest creature of the kind, every frame, in its own frame: Side 90 looks at its left
	 * flank, 270 at its right, 0 from behind. Distance cm from the aim point, which is Along cm ahead of its middle
	 * (minus: behind) and Height cm over its feet; the camera stands at that height too, level.
	 */
	UFUNCTION(Exec)
	void BSFeetWatch(FName CreatureId = NAME_None, float Distance = 200.f, float Side = 90.f, float Height = 5.f, float Along = 0.f);

	/** The player's view again; the held camera stops. */
	UFUNCTION(Exec)
	void BSFeetWatchOff();

	/** The nearest of the kind shows a stance (Idle, Graze, Alert) on its animation until its own state changes. */
	UFUNCTION(Exec)
	void BSFeetStance(FName CreatureId = NAME_None, FName Stance = NAME_None);

	/**
	 * Logs the lowest point of the nearest one's skinned body over the floor under it, in each quarter of its own frame
	 * (fore and hind, left and right), cm (minus: under the floor). Label names the moment in the line.
	 */
	UFUNCTION(Exec)
	void BSFeetLow(FName CreatureId = NAME_None, FName Label = NAME_None);

	/** For Seconds (real time), every frame: the body's lowest point over the floor; then a line with its least and most. */
	UFUNCTION(Exec)
	void BSFeetTrack(FName CreatureId = NAME_None, float Seconds = 3.f);

private:
	ABSCreature* FindCreature(FName CreatureId) const;
	bool Tick(float DeltaSeconds);

	TWeakObjectPtr<ABSCreature> Watched;
	TWeakObjectPtr<ACameraActor> Camera;
	float WatchDistance = 200.f;
	float WatchSide = 90.f;
	float WatchHeight = 5.f;
	float WatchAlong = 0.f;

	TWeakObjectPtr<ABSCreature> Tracked;
	float TrackLeft = 0.f;
	float TrackLeast = 0.f;
	float TrackMost = 0.f;
	int32 TrackFrames = 0;
	FName TrackLeastBone;
	FName TrackMostBone;

	FTSTicker::FDelegateHandle TickHandle;

	virtual void BeginDestroy() override;
};
