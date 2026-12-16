#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSGlideComponent.h"
#include "BSWaterTypes.h"
#include "BSMoveSubsystem.generated.h"

class AActor;

/**
 * The world's side of gliding and swimming: one place to hear of every hero's glides and of what happens between
 * heroes and water, the answer to "which place of the design is this point in", and the water itself.
 *
 * The water is data, not volumes: the zone's streams (zone_data.json: a middle line with the water's level every
 * 5 m) and, on a test level, pools and straight streams a test command makes. A water is level across and ends at
 * the first bank on either side, found from the middle outwards against the ground, as the water's surfaces
 * themselves were built (Tools/Look/gen_water.py): what the game feels is what the player sees.
 *
 * The quests bind OnGlideEnded to count "glided from here and landed there"; the sound and the effects bind
 * OnWaterEvent; a hero's own components have the same events for whoever follows one hero only.
 */
UCLASS()
class BROKENSKY_API UBSMoveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBSMoveSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** A wing opened: who, where (the capsule's middle), the design's place there or None. */
	FBSGlideBeganEvent OnGlideBegan;

	/** A glide is over: who, from where to where with both places, why, how long, how far, how much height. */
	FBSGlideEndedEvent OnGlideEnded;

	/** Something happened between a hero and the water: a splash in, a stroke, a ripple, afloat, on his feet again. */
	FBSWaterEventDelegate OnWaterEvent;

	/**
	 * The place of the design a point of this level is in (pl_landing_green): inside its radius, and of several the
	 * one whose middle is nearest. None outside every place. OutName: the place's name ("Landing Green").
	 */
	FName PlaceAt(const FVector& LevelPoint, FString* OutName = nullptr) const;

	// ------------------------------------------------------------------ the water

	/**
	 * The water at this X, Y (the point's height is not looked at): true, with its level, its run and its lip, when
	 * the point lies between a water's banks. Hint: Out.Hint of the last call near here, or -1.
	 */
	bool WaterAt(const FVector& Point, FBSWaterSample& Out, int32 Hint = -1) const;

	/** Centimetres of water over the ground at this X, Y; 0 where there is none. */
	float DepthAt(const FVector& Point) const;

	/** Is there at least this much water over the ground at this X, Y (a creature's next step, a wander point). */
	bool IsDeepAt(const FVector& Point, float Depth = 100.f) const { return DepthAt(Point) >= Depth; }

	/** The same every Step centimetres along a straight leg from A to B (an AI player's way across open ground). */
	bool IsDeepBetween(const FVector& A, const FVector& B, float Depth = 100.f, float Step = 400.f) const;

	/** The ground under an X, Y, looked for from TopZ down to MaxDepth under it: the terrain where the level has one, else anything that stands still. */
	bool GroundUnder(double X, double Y, double TopZ, double MaxDepth, double& OutZ) const;

	/** For tests: a round pool of still water with its level, and a straight stream that runs from A to B at a level
	 *  (the heights of A and B are not used) with a current and, if asked, a lip at B. Shown as plain blue shapes. */
	void AddTestPool(const FVector& Centre, float Radius, float SurfaceZ);
	void AddTestStream(const FVector& A, const FVector& B, float HalfWidth, float SurfaceZ, float Current, bool bLipAtEnd);
	void ClearTestWaters();

	/**
	 * Is this point down in the rift: between the rims by the zone's own line of it (zone_data.json, lines.rift_centre,
	 * with half the rim's width every 25 m), and no more than AboveFloor over the rift's floor there. False on a level
	 * with no such line (a test level). The quests ask it for a hero who fell in on the glide home.
	 */
	bool IsInRift(const FVector& Point, float AboveFloor) const;

	/** The pool at the foot of the level's fall (zone_data.json, falls: pool_cm and pool_water_m): its middle at the
	 *  water's level. False on a level with no fall. One carried over the lip is thrown out towards it. */
	bool GetFallPool(FVector& OutPool) const;

	/** One line: the waters of this level. */
	FString DescribeWaters() const;

	/** One line: the water at a point, its banks there, the ground and the depth. */
	FString DescribeWaterAt(const FVector& Point) const;

	/** Called by a hero's glide component. */
	void NotifyGlideBegan(ACharacter* Hero, const FVector& Location, FName PlaceId);
	void NotifyGlideEnded(const FBSGlideReport& Report);

	/** Called by a hero's swim component. Why: a word for the log (waded in, fell in, stood). */
	void NotifyWater(const FBSWaterReport& Report, const TCHAR* Why = nullptr);

	/** How many glides began and ended in this world, and how many of the endings were landings (for tests). */
	int32 GlidesBegun = 0;
	int32 GlidesEnded = 0;
	int32 GlidesLanded = 0;

	/** How many times a hero went afloat and stood again, and the splashes in, in this world (for tests). */
	int32 SwimsBegun = 0;
	int32 SwimsEnded = 0;
	int32 WaterEntries = 0;

	/** Log every hero's water events, and the ripples and strokes too (a test command sets it). */
	bool bLogAllWater = false;

private:
	struct FPlace
	{
		FName Id;
		FString Name;
		FVector2D Pos = FVector2D::ZeroVector;
		float Radius = 0.f;
	};

	/** One water: a stream (Points: the middle line, Z the water's level) or a round pool (no points). */
	struct FWaterBody
	{
		FName Name;
		TArray<FVector> Points;
		TArray<float> Along;
		float Reach = 3000.f;
		float NominalHalf = 1300.f;
		float Current = 0.f;
		bool bLipAtEnd = false;
		bool bTest = false;
		bool bRound = false;
		FVector Centre = FVector::ZeroVector;
		float Radius = 0.f;
		FBox2D Bounds = FBox2D(ForceInit);
		/** For every point: how far the water reaches from the middle to the right bank (X) and to the left bank (Y),
		 *  looking the way it runs; X below 0: not looked for yet. */
		mutable TArray<FVector2f> Banks;
	};

	void EnsurePlaces() const;
	void EnsureWaters() const;
	FVector2f BanksAt(const FWaterBody& Body, int32 Index) const;
	void FinishBody(FWaterBody& Body) const;
	void ShowTestWater(const FVector& Middle, const FVector& Scale, float Yaw, bool bRound);

	mutable TArray<FPlace> Places;
	mutable bool bPlacesLoaded = false;

	mutable TArray<FWaterBody> Waters;
	mutable bool bWatersLoaded = false;
	mutable FVector FallPool = FVector::ZeroVector;
	mutable bool bHasFallPool = false;
	mutable bool bTerrainOnly = false;

	/** The rift's middle line (Z: its floor) and half its width at each point, in centimetres. */
	mutable TArray<FVector> RiftLine;
	mutable TArray<float> RiftHalf;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> TestWaterActors;
};
